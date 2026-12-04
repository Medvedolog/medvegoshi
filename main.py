# main.py - Capigoshi (bichinho virtual) para Waveshare ESP32-S3-Touch-LCD-1.83 em MicroPython
#
# Modos (menu puxado do topo):
#   Cuidar  (pet)       voce cuida: comer, brincar, banho, remedio.
#   Olhar   (companion) o bichinho vive sozinho seguindo a rotina do dia.
#   Passear (explore)   side-scroller: segure um lado da tela para andar, toque curto pula.
# Hora Real segue o relogio; Simulada comeca da hora real e passa o dia em 30/15/10 min.
# Sacudir a placa ou gritar perto: acordado ele adora, dormindo leva um susto.
# No Cuidar e no Olhar ele "vive" (vida.py): 21 movimentos, falas, reacoes a toque, colo,
# sacudida e barulho, e chora se ficar 10 min sem atencao.
# Internet e amigos (rede.py): com Wi-Fi ele acerta a hora e o ceu mostra o tempo de verdade;
# duas placas encostadas fazem festa e trocam presentes. BOOT segurado 3 s (ou BOOT + PWR, os
# dois botoes da lateral) abre a configuracao do Wi-Fi pelo celular (portal.py).
# Direcao visual: design_handoff_capigoshi_1c (desenho.py).

import time, math, json, random, gc
from machine import I2C, Pin
import hw
import desenho as d
import vida as V
from zoo import recovery as zoo_recovery, pet_slots, switch_pet, registry
import rede
from hw import W, H

# ------------------------------------------------------------ ajustes
TICK_PET_SEG = 60           # no Pet, os status mudam a cada 1 minuto (de hora do jogo)
LIMIAR_GRITO = 12000        # barulho minimo (maior = menos sensivel); tambem se adapta ao ambiente
PISO_MULT = 8               # barulho = volume passa 8x o ruido de fundo
BARULHO_SEGUIDOS = 3        # leituras seguidas acima do limite (ignora estalo, batida e clique)
LIMIAR_SACUDIDA = 0.9       # sensibilidade a sacudida, em g
MOSTRAR_VOLUME = False      # True imprime o volume do microfone (para calibrar)
PINO_BOTAO = 0              # botao fisico (BOOT): fecha o menu e volta do Passear
DORME, ACORDA = 22, 6       # o bichinho dorme das 22:00 as 6:00 (em todos os modos)
ACORDADO_MS = 60000         # grito ou sacudida enquanto dorme: acorda por 1 minuto
V.ACORDA_MS = ACORDADO_MS
BATERIA_FRACA = 10          # % da bateria em que a tela pisca o aviso
SEGURAR_WIFI_MS = 3000      # BOOT segurado esse tempo abre a configuracao do Wi-Fi
TRES_TOQUES_MS = 600        # 3 toques no BOOT, com ate esse intervalo entre eles: liga/desliga o modo offline
PRESENTE_HORAS = 3          # presente de amigo fica no gramado por 3 horas
PRESENTES_MAX = 6           # quantos cabem no gramado

# Ritmo do Pet, por minuto de jogo (de 100 a 30 de fome leva umas 4 horas)
FOME_MIN, ALEGRIA_MIN, ENERGIA_MIN = 0.25, 0.2, 0.15
FOME_DORMINDO, ENERGIA_DORMINDO = 0.1, 1.2
CHANCE_COCO, CHANCE_DOENCA = 0.012, 0.015
# O que cada botao do Pet da. Toda barra tem um botao que enche: comida da fome e um pouco de
# energia, brincar da alegria (e cansa), banho da saude e energia, remedio cura.
COMER_FOME, COMER_ENERGIA = 25, 6
BRINCAR_ALEGRIA, BRINCAR_CANSA = 20, 8
BANHO_SAUDE, BANHO_ENERGIA = 10, 10

# ------------------------------------------------------------ hardware
try:
    from ports.runtime_handoff import take as _take_profile
except ImportError:
    _v1_handoff = None  # normal IPS deploy has no V1 modules
else:
    _v1_handoff = _take_profile()

if _v1_handoff is None:
    if __name__ in ('v1_game_app', 'es3_game_app'):
        raise RuntimeError('use the explicit AMOLED V1 launcher')
    runtime_profile_id = 'ips'
    runtime_clock_write, runtime_allow_wifi = True, True
    i2c = I2C(0, scl=Pin(14), sda=Pin(15), freq=400000)
    tela = hw.Tela()
    d.usar(tela.fb)
    toque = hw.Toque(i2c)
    mov = hw.Movimento(i2c)
    relogio = hw.Relogio(i2c)
    som = hw.Som(i2c)
    bateria = hw.Bateria(i2c)
    try:
        botao = Pin(PINO_BOTAO, Pin.IN, Pin.PULL_UP)
    except Exception:
        botao = None
else:
    profile, runtime_allow_wifi = _v1_handoff
    if profile.profile_id not in ('amoled_1_8_v1', 'ips-28-es3c28p'):
        raise RuntimeError('unsupported hardware profile')
    runtime_profile_id = profile.profile_id
    runtime_clock_write = profile.capabilities['rtc_write']
    i2c, tela, toque = profile.i2c, profile.tela, profile.toque
    mov, relogio, som = profile.mov, profile.relogio, profile.som
    bateria, botao = profile.bateria, profile.botao
    d.usar(tela.fb)
if runtime_profile_id == 'ips-28-es3c28p':
    d.usar_fonte_porta(tela.typography)
    d.usar_escala_porta(1.0)  # Original pet size only; menu, fonts and UI stay unchanged
gc.collect()


# ------------------------------------------------------------ arquivos
def carregar(nome, padrao):
    try:
        with open(nome) as f:
            padrao.update(json.load(f))
    except Exception:
        pass
    return padrao


def salvar(nome, dados):
    try:
        if nome.startswith('pet_saves/'):
            pet_slots.save_pet(cfg['personagem'], dados)
        elif nome == 'config.json':
            pet_slots.save_json(nome, dados)
        else:
            # Unlike config and pet data, presentes.json is a JSON array.
            with open(nome, 'w') as f:
                json.dump(dados, f)
        return True
    except (OSError, ValueError, TypeError, MemoryError, zoo_recovery.RecoveryRequired) as e:
        print('Erro ao salvar', nome, e)
        return False


# A missing optional Zoo animal must NEVER silently become Capi:
# the shared capi.json would be overwritten with a different pet.
# Stop boot with a visible USB recovery message and NO save writes.
cfg = zoo_recovery.require_config(
    'config.json', {'modo': 'pet', 'som': True, 'personagem': 'capi',
                    'hora': 'real', 'vel': 2, 'casa': 'pet'},
    d.ELENCO, tela, d, retired=registry.RETIRED)
if cfg['modo'] not in ('pet', 'companion', 'explore'):
    cfg['modo'] = 'pet'
if cfg['vel'] not in (1, 2, 3):
    cfg['vel'] = 2

PET_PADRAO = {'fome': 80, 'alegria': 80, 'energia': 80, 'saude': 100, 'cocos': 0,
              'doente': False, 'dormindo': False, 'cochilo': False, 'epoch': 0,
              'idade_min': 0.0, 'vida_adulto': 15, 'morto': False}

# Ciclo de vida, em dias do jogo (com hora Real sao dias de verdade)
DIA_MIN = 1440
DIAS_OVO, DIAS_FILHOTE, DIAS_IDOSO = 1, 3, 5
VIDA_TOTAL = (23, 40)       # dias de vida, sorteados quando o ovo aparece (filhote + adulto + idoso)
VIDA_ADULTO = (VIDA_TOTAL[0] - DIAS_FILHOTE - DIAS_IDOSO, VIDA_TOTAL[1] - DIAS_FILHOTE - DIAS_IDOSO)
OVO_MINUTOS = 10            # o ovo choca em 10 minutos de verdade (com hora Real ou Simulada)
AQUECER_SEG = 20            # cada toque no ovo adianta 20 s
FATOR_OVO = DIAS_OVO * DIA_MIN / OVO_MINUTOS
AQUECER_MIN = AQUECER_SEG / 60 * FATOR_OVO


def arquivo_pet(id):
    return pet_slots.pet_path(id)


# A legacy save is copied exactly once, to the recorded active pet only.
# Boot must stop if its owner or the active slot cannot be verified.
try:
    pet = pet_slots.load_selection(cfg, PET_PADRAO, retired=registry.RETIRED)
except zoo_recovery.RecoveryRequired as exc:
    try:
        zoo_recovery.show_recovery(tela, d, exc)
    except Exception as show_error:
        print('Zoo recovery screen unavailable:', show_error)
    print('Zoo slot recovery:', exc.reason)
    raise RuntimeError('MedveGoshi data protected: ' + exc.reason)
vt = 0                      # relogio continuo da vida (ms); nao da a volta como ticks_ms
L = V.nova(cfg['personagem'], vt)
vida_out = None             # pose do quadro devolvida por V.passo
toque_vida = None           # [x, y, no_corpo, arrastou] do toque em andamento


def lim(v):
    return 0 if v < 0 else (100 if v > 100 else v)


def nome():
    return d.NOMES[cfg['personagem']]


# ------------------------------------------------------------ hora real e simulada
SILENCIO_DE, SILENCIO_ATE = 22, 8       # das 22:00 as 8:00 fica mudo sozinho


def hora_real():
    t = relogio.ler()
    return (t[3] + t[4] / 60 + t[5] / 3600) if t else 12.0


sim_h0, sim_t0 = 12.0, 0


def iniciar_sim(h):
    global sim_h0, sim_t0
    sim_h0, sim_t0 = h, time.ticks_ms()


def hora_atual():
    global sim_h0, sim_t0
    if cfg['hora'] != 'sim':
        return hora_real()
    seg = time.ticks_diff(time.ticks_ms(), sim_t0) / 1000
    h = (sim_h0 + seg * 24 / (d.VEL_MIN[cfg['vel']] * 60)) % 24
    if seg > 3600:                       # reancora: ticks_ms da volta em alguns dias
        sim_h0, sim_t0 = h, time.ticks_ms()
    return h


def fator_tempo():
    """Quantas vezes o tempo do jogo corre mais rapido que o real."""
    return 1440 / d.VEL_MIN[cfg['vel']] if cfg['hora'] == 'sim' else 1


def hora_de_silencio():
    """No silent-night assumption when ES3C28P has no synchronized RTC."""
    if globals().get('runtime_profile_id') == 'ips-28-es3c28p':
        # ES3C28P is a hardware bring-up device with an explicit sound
        # toggle. Do not silently disable the loudspeaker after NTP.
        return False
    t = relogio.ler()
    if t is None:
        # V1 cannot prove that it is daytime when the read-only RTC is lost.
        return not runtime_clock_write
    return t[3] >= SILENCIO_DE or t[3] < SILENCIO_ATE


def acertar_som():
    som.ligado = cfg['som'] and not hora_de_silencio()


def relogio_txt(h):
    return '%02d:%02d' % (int(h), int(h * 60) % 60)


# ------------------------------------------------------------ estado
anim, anim_ini = '', 0
tocando = False
toque_ini = (0, 0, 0)
toque_ult = (0, 0)
ultimo_toque = 0
ultima_reacao = 0
ultimo_urgente = 0
ultimo_save = time.ticks_ms()
acc_pet = 0
pip_session = pip_snapshot = None
pip_reaction, pip_reaction_at = None, 0
pip_tried = False
pip_last_poll = -1000
grito_seguidos = 0
botao_antes = 1
piso_mic = 2000.0           # ruido de fundo do microfone (se adapta)
toque_visto = 0             # ultimo quadro em que o dedo estava na tela
bat_pct, bat_carregando, bat_lida, bat_avisou = None, False, -60000, False

botao_desde, botao_usado = 0, True
botao_toques = []           # horas dos ultimos toques curtos no BOOT
reancorar = False           # depois de uma parada longa (portal do Wi-Fi), nao conta o tempo parado

# internet e amigos
wx_agora = None             # clima de verdade para desenhar (rede.wx) ou None
amigo_perto = None          # personagem da placa encostada na nossa, ou None
prox_fala_clima = 20000     # no relogio da vida (vt)
limpou_presentes = 0

# menu
menu_borda, menu_alvo, menu_arrasta = 0.0, 0, False
menu_pend = None                       # personagem escolhido nas setas, ainda sem confirmar
menu_conf = None                       # 'trocar' ou 'zerar': acoes distintas
menu_flash = None                      # (action, value, until) transient tap feedback

# baloes: um por personagem ('p' principal, 'v' vizinho)
PRIOR = {'urgente': 5, 'grito': 4, 'fala': 3, 'chamado': 2, 'pensa': 1}
baloes = {}
# The current visitor line and Pip greeting can be dismissed independently.
speech_dismissed_visit = None
speech_dismissed_intro_time = None
sis_txt, sis_ate = '', 0

# companion
capi_x, alvo_x = 110.0, 110.0
capi_modo, proximo_modo_t = 'anda', 0
visita, visita_ini, visita_x, visita_falou = '', 0, 0, False
proxima_visita = time.ticks_add(time.ticks_ms(), 20000)
viz_x = 172
viz_turno = -1              # ultima fala da conversa que ja tocou a voz

# passear
ex_off, ex_moedas, ex_pulo, ex_passo = 0, 0, -10000, 0
ex_auto = 0                 # 1 = anda sozinho para a direita, -1 para a esquerda
ex_toques = []              # toques curtos recentes (tempo, lado)
TOQUE_JANELA = 350          # ms entre toques para contar como sequencia
ex_mundo = [180 + n * 70 + (n % 3) * 22 for n in range(12)]


def iniciar_anim(n):
    global anim, anim_ini
    anim, anim_ini = n, time.ticks_ms()


def balao(quem, tipo, conteudo, ms=None):
    agora = time.ticks_ms()
    if ms is None:
        n = len(conteudo.replace('|', ''))
        ms = 2600 if tipo == 'grito' else max(5200, 900 + 150 * n)
    atual = baloes.get(quem)
    if atual and time.ticks_diff(atual[2], agora) > 0 and PRIOR[atual[0]] > PRIOR[tipo]:
        return
    baloes[quem] = [tipo, conteudo, time.ticks_add(agora, ms)]


def falar(texto):
    if vida_ativa():
        V.falar(L, vt, texto)
    else:
        balao('p', 'fala', texto)
        tocar_voz()


def tocar_voz():
    """Voz de 'minion' quando ele fala: sorteia uma das amostras sons/fala1..4.raw."""
    som.tocar('fala%d' % random.randint(1, 4))


def vida_ativa():
    """O bichinho 'vive' (movimentos sorteados e reacoes) no Cuidar e no passeio/sono do Olhar."""
    if cfg['modo'] == 'explore' or anim or fase_vida() in ('ovo', 'estrela'):
        return False
    if cfg['modo'] == 'companion':
        return visita not in d.ELENCO and atividade_companion() in ('passeando', 'dormindo')
    return True


def sono_vida():
    if cfg['modo'] == 'pet':
        return pet['dormindo']
    return atividade_companion() == 'dormindo' or (cerebro_ativo() and ponte.dormindo())


def sistema(texto, ms=2500):
    global sis_txt, sis_ate
    sis_txt, sis_ate = texto, time.ticks_add(time.ticks_ms(), ms)


def hora_de_dormir(h):
    return h >= DORME or h < ACORDA


def dormindo():
    if fase_vida() in ('ovo', 'estrela'):
        return False
    if vt < L['awakeUntil']:
        return False                          # acordou com grito/sacudida/toque: fica 1 min de pe
    if cfg['modo'] == 'companion':
        return atividade_companion() == 'dormindo' or (cerebro_ativo() and ponte.dormindo())
    if cfg['modo'] == 'pet':
        return pet['dormindo']
    return hora_de_dormir(hora_atual())


# ------------------------------------------------------------ modo PET
def noite_pet():
    return hora_de_dormir(hora_atual())


def pip_life_nonstandard():
    """Native Pip's *visual* lifecycle never shows a Capigoshi egg,
    even while its C brain is paused in the other modes or accelerated time."""
    return (runtime_profile_id == 'ips-28-es3c28p' and
            cfg['personagem'] == 'pip' and cfg.get('pip_native') is True)


def pip_em_uso():
    # Experimental opt-in, real-time Care only. The legacy implementation
    # remains the fallback for an unavailable clock, module, or state.
    return (cfg['personagem'] == 'pip' and cfg.get('pip_native') is True and
            cfg['modo'] == 'pet' and cfg['hora'] == 'real')


def pip_atualizar(agora):
    global pip_session, pip_snapshot, pip_tried, pip_last_poll
    if not pip_em_uso() or fase_vida() in ('ovo', 'estrela'):
        return
    if time.ticks_diff(agora, pip_last_poll) < 1000:
        return
    pip_last_poll = agora
    if pip_session is None and pip_tried:
        return
    try:
        epoch = relogio.epoch()
        if not epoch:
            pip_snapshot = None
            return
        if pip_session is None:
            from zoo.pip.game import open_pip
            pip_tried = True
            pip_session = open_pip('pip', epoch, enabled=True,
                                   seed=random.randint(1, 0x7fffffff))
        if pip_session is not None:
            pip_snapshot = pip_session.tick(epoch)
            pip_copiar_painel()
    except (OSError, ValueError, RuntimeError, TypeError, ImportError, MemoryError) as exc:
        pip_snapshot, pip_tried = None, True
        print('Pip native inactive:', exc)


def pip_copiar_painel():
    if not pip_snapshot:
        return
    necessidades = pip_snapshot['needs']
    pet['fome'] = lim(necessidades['food'] * 100)
    pet['alegria'] = lim(necessidades['fun'] * 100)
    pet['energia'] = lim(necessidades['energy'] * 100)
    pet['dormindo'] = pip_snapshot['asleep']


def pip_evento(name):
    global pip_snapshot, pip_reaction, pip_reaction_at
    if not pip_em_uso() or pip_session is None or not pip_snapshot:
        return False, None
    try:
        reaction = pip_session.event(name)
        if reaction:
            pip_reaction, pip_reaction_at = reaction, time.ticks_ms()
        pip_snapshot = pip_session.status()
        if pip_snapshot is None:
            return False, None
        pip_copiar_painel()
        return True, reaction
    except (OSError, ValueError, RuntimeError, TypeError, MemoryError) as exc:
        pip_snapshot = None
        print('Pip native event unavailable:', exc)
        return False, None


def pip_som(nome, alternativo):
    if pip_em_uso() and som.ligado:
        player = getattr(som, 'play_pip', None)
        if callable(player):
            try:
                if player(nome):
                    return
            except (OSError, ValueError, RuntimeError, TypeError, MemoryError) as exc:
                print('Pip voice unavailable:', exc)
    if alternativo:
        som.tocar(alternativo)


def pip_salvar():
    global pip_session, pip_snapshot, pip_tried
    if pip_session is None:
        return True
    # Native integrity failure closes the adapter; don't trap the selected
    # pet forever. Fail the first unsaved write, then keep the sidecar intact.
    valid = pip_session.status() is not None
    if valid and pip_session.flush():
        return True
    pip_session.close()
    pip_session = pip_snapshot = None
    pip_tried = True
    return not valid


_PIP_STATES = {
    'happy': ('feliz', 'sorriso'), 'love': ('feliz', 'sorriso'),
    'smug': ('feliz', 'sorriso'), 'content': ('feliz', 'sorriso'),
    'surprised': ('susto', 'o'), 'afraid': ('susto', 'o'),
    'sad': ('sono', 'triste'), 'gloomy': ('sono', 'triste'),
    'lonely': ('sono', 'triste'), 'sick': ('sono', 'triste'),
    'sleepy': ('sono', 'o'), 'tired': ('sono', 'o'),
    'asleep': ('fechados', 'dormindo'), 'nauseous': ('sono', 'triste'),
    'disgusted': ('susto', 'triste'), 'no': ('sono', 'triste'),
}


def pip_expressao(agora, olhos, boca, usa_pose=False):
    if not pip_em_uso() or not pip_snapshot:
        return olhos, boca
    if pip_reaction and 0 <= time.ticks_diff(agora, pip_reaction_at) < 1500:
        return _PIP_STATES.get(pip_reaction, (olhos, boca))
    if usa_pose:
        return olhos, boca
    return _PIP_STATES.get(pip_snapshot['mood'], (olhos, boca))


def tick_pet(offline=False):
    if fase_vida() in ('ovo', 'estrela'):
        return
    if not offline and pip_em_uso() and pip_snapshot:
        return  # no second needs model while native Pip owns Care
    noite = noite_pet()
    if pet['dormindo']:
        pet['fome'] -= FOME_DORMINDO
        pet['energia'] += ENERGIA_DORMINDO
        acordar = (not noite and not pet['cochilo']) or (pet['cochilo'] and pet['energia'] >= 60)
        if acordar and not offline:
            pet['dormindo'] = pet['cochilo'] = False
            falar('Доброе утро!')
            som.tocar('feliz')
    else:
        pet['fome'] -= FOME_MIN
        pet['alegria'] -= ALEGRIA_MIN
        pet['energia'] -= ENERGIA_MIN
        if pet['cocos'] < 3 and random.random() < CHANCE_COCO:
            pet['cocos'] += 1
        if noite or pet['energia'] < 8:
            pet['dormindo'] = True
            pet['cochilo'] = not noite
            if not offline:
                falar('Доброй ночи!' if noite else 'Вздремну...')
                som.tocar('bocejo')
    if not pet['doente'] and (pet['cocos'] >= 2 or pet['fome'] < 15) and random.random() < CHANCE_DOENCA:
        pet['doente'] = True
        if not offline:
            falar('Я заболел...')
            som.tocar('triste')
    perda = pet['cocos'] * 0.2 + (0.6 if pet['fome'] < 15 else 0) + (0.6 if pet['doente'] else 0)
    pet['saude'] += -perda if perda else 0.3
    if offline:
        pet['saude'] = max(pet['saude'], 15)     # nada de ruim acontece com a placa desligada
    for k in ('fome', 'alegria', 'energia', 'saude'):
        pet[k] = lim(pet[k])


def acao_pet(i):
    f = fase_vida()
    if f == 'estrela':
        return
    if f == 'ovo':
        falar('Я в яйце!|Согрей меня!')
        return
    if dormindo():
        falar('Тс-с... хр-р')
        return
    som.tocar('clique')
    if i in (0, 1):
        native, reaction = pip_evento('feed' if i == 0 else 'stroke')
        if native:
            if i == 0:
                if reaction in ('nauseous', 'disgusted'):
                    falar('Я уже сыт!')
                    pip_som('oh', None)
                else:
                    iniciar_anim('comer')
                    pip_som('nom', 'comer')
            else:
                iniciar_anim('carinho')
                pip_som('love', 'amor')
            pip_salvar()
            salvar(arquivo_pet(cfg['personagem']), pet)
            return
    if i == 0:
        if pet['fome'] >= 99.5:
            falar('Я уже сыт!')
        else:
            pet['fome'] = lim(pet['fome'] + COMER_FOME)
            pet['energia'] = lim(pet['energia'] + COMER_ENERGIA)
            iniciar_anim('comer')
            som.tocar('comer')
    elif i == 1:
        # The heart button is affection, not a ball/play button.
        pet['alegria'] = lim(pet['alegria'] + BRINCAR_ALEGRIA)
        iniciar_anim('carinho')
        som.tocar('amor')
    elif i == 2:
        pet['cocos'] = 0
        pet['saude'] = lim(pet['saude'] + BANHO_SAUDE)
        pet['energia'] = lim(pet['energia'] + BANHO_ENERGIA)
        iniciar_anim('banho')
        falar('Как приятно!')
        som.tocar('banho')
    elif i == 3:
        if pet['doente']:
            pet['doente'] = False
            pet['saude'] = lim(pet['saude'] + 35)
            iniciar_anim('remedio')
            falar('Мне лучше!')
            som.tocar('remedio')
        else:
            falar('Я не болею!')
    salvar(arquivo_pet(cfg['personagem']), pet)


def chamado_pet():
    """O que o bichinho esta pedindo agora: (tipo, icone) ou None."""
    if cfg['modo'] != 'pet' or dormindo() or fase_vida() in ('ovo', 'estrela'):
        return None
    if pet['doente'] or pet['saude'] < 25:
        return ('urgente', 'remedio')
    if pet['fome'] < 30:
        return ('chamado', 'capim')
    if pet['cocos'] >= 2:
        return ('chamado', 'banho')
    if pet['alegria'] < 30:
        return ('chamado', 'bola')
    if pet['energia'] < 20:
        return ('pensa', 'zzz')
    return None


def recuperar_tempo_desligado():
    # The native C state advances from its own persisted RTC snapshot.
    # Do not simulate Capigoshi offline hunger/egg ageing on top of it.
    if pip_life_nonstandard():
        return
    agora = relogio.epoch()
    if agora and pet['epoch'] and agora > pet['epoch']:
        total = (agora - pet['epoch']) // 60
        if fase_vida() == 'ovo':               # ovo continua chocando no ritmo de 10 min
            pet['idade_min'] = min(pet['idade_min'] + total * FATOR_OVO, DIAS_OVO * DIA_MIN)
        elif not pet['morto']:                 # envelhece desligado, mas nunca se despede desligado
            pet['idade_min'] = min(pet['idade_min'] + total, fim_da_vida() - 1)
        minutos = min(total, 8 * 60)
        for _ in range(minutos):
            tick_pet(offline=True)
        if minutos > 10:
            falar('Я скучал!')
        pet['dormindo'] = noite_pet()
        pet['cochilo'] = False


# ------------------------------------------------------------ ciclo de vida
def fim_da_vida():
    return (DIAS_OVO + DIAS_FILHOTE + pet['vida_adulto'] + DIAS_IDOSO) * DIA_MIN


def fase_vida():
    # Native Pip-KeyPet has no egg / toddler / old-age / death lifecycle.
    # This is presentation-only: the original Zoo slot is preserved intact
    # so opting out still restores the original legacy state unchanged.
    if pip_life_nonstandard():
        return 'adulto'
    if pet['morto']:
        return 'estrela'
    dias = pet['idade_min'] / DIA_MIN
    if dias < DIAS_OVO:
        return 'ovo'
    if dias < DIAS_OVO + DIAS_FILHOTE:
        return 'filhote'
    if dias < DIAS_OVO + DIAS_FILHOTE + pet['vida_adulto']:
        return 'adulto'
    return 'idoso'


def legenda_vida():
    f = fase_vida()
    if f == 'ovo':
        return '%s: яйцо' % nome()
    if f == 'estrela':
        return '%s: звезда' % nome()
    dias = int(pet['idade_min'] // DIA_MIN)
    return '%s: %d дн.' % (nome(), dias)


def preparar_ovo(epoch):
    estado = dict(PET_PADRAO)
    estado['vida_adulto'] = random.randint(VIDA_ADULTO[0], VIDA_ADULTO[1])
    estado['epoch'] = epoch
    return estado


def novo_ovo():
    """Reset the current lifecycle only; selecting another pet is not a reset."""
    estado = preparar_ovo(relogio.epoch())
    vida = V.nova(cfg['personagem'], vt)
    try:
        pet_slots.save_pet(cfg['personagem'], estado)
    except (OSError, zoo_recovery.RecoveryRequired) as exc:
        print('Zoo egg save:', exc)
        return False
    pet.clear()
    pet.update(estado)
    L.clear()
    L.update(vida)
    baloes.clear()
    return True


def trocar_pet(id):
    global ponte, cer_seg, cer_lido, cer_ativ, vida_out, toque_vida
    global anim, anim_ini, acc_pet, ultimo_save
    global pip_session, pip_snapshot, pip_tried, pip_last_poll, pip_reaction
    if id not in d.ELENCO or id == cfg['personagem']:
        raise ValueError('pet selection')
    epoch = relogio.epoch()
    vida = V.nova(id, vt)

    def guardar_cerebro(pasta):
        if ponte is not None:
            # Ponte.salvar swallows I/O failures; switching must abort on one.
            from companion.placa import gravar
            gravar(ponte.cer, epoch or cer_seg, pasta)

    if not pip_salvar():
        raise OSError('Pip native save not committed')
    estado, novo = switch_pet.activate(
        cfg, pet, id, PET_PADRAO, epoch, lambda: preparar_ovo(epoch),
        guardar_cerebro)
    if pip_session is not None:
        pip_session.close()
    pip_session = pip_snapshot = pip_reaction = None
    pip_tried, pip_last_poll = False, -1000
    cfg['personagem'] = id
    pet.clear()
    pet.update(estado)
    L.clear()
    L.update(vida)
    ponte = V.OCIOSO = None
    cer_seg, cer_lido, cer_ativ = 0, -1000, ''
    vida_out = toque_vida = None
    anim, anim_ini, acc_pet = '', 0, 0
    ultimo_save = time.ticks_ms()
    baloes.clear()
    if runtime_profile_id == 'ips-28-es3c28p' and pip_em_uso():
        iniciar_anim('pip_entrada')
    return novo


def envelhecer(dt):
    # The C Pip is age-less; its own engine manages sleep, needs and moods.
    if pip_life_nonstandard():
        return
    antes = fase_vida()
    if antes == 'estrela':
        if not hora_de_dormir(hora_atual()):         # de manha aparece um ovo novo
            if novo_ovo():
                sistema('Новое яйцо!')
                som.tocar('feliz')
        return
    pet['idade_min'] += dt / 60000 * (FATOR_OVO if antes == 'ovo' else fator_tempo())
    if antes == 'idoso' and pet['idade_min'] >= fim_da_vida() and hora_de_dormir(hora_atual()):
        pet['morto'] = True                          # despedida a noite: vira estrela no ceu
        cfg['estrelas'] = (cfg.get('estrelas') or [])[-11:] + [nome()]
        salvar(arquivo_pet(cfg['personagem']), pet)
        salvar('config.json', cfg)
        som.tocar('triste')
        return
    agora = fase_vida()
    if agora != antes:
        if agora == 'filhote':
            L.update(V.nova(cfg['personagem'], vt))
            V.tocar(L, vt, 'comemorar', say='Ура! Я родился!')
            som.tocar('feliz')
        elif agora == 'adulto':
            falar('Я вырос!')
            som.tocar('feliz')
        elif agora == 'idoso':
            falar('Я старенький!')
        salvar(arquivo_pet(cfg['personagem']), pet)


# ------------------------------------------------------------ modo COMPANION
# Rotina do Olhar. As atividades "quietas" (espreguicar, comer, nadar, ver o por do sol) duram
# no maximo 30 min; no resto do dia ele passeia, que e quando vive, se mexe e fala.
ROTINA = ((0, 'dormindo'), (ACORDA, 'espreguicando'), (6.5, 'passeando'),
          (7, 'comendo'), (7.5, 'passeando'),
          (12, 'comendo'), (12.5, 'passeando'),
          (13, 'banho'), (13.5, 'passeando'),
          (17.5, 'por do sol'), (18, 'passeando'),      # o sol se poe as 18h
          (DORME, 'dormindo'))
AMIGOS_DIA = ('passarinho', 'tartaruga', 'borboleta', 'sapo', 'vizinho', 'vizinho')
FALAS = {'passarinho': 'Чик-чирик!', 'tartaruga': 'Привет, Тата!',
         'borboleta': 'Как красиво!', 'sapo': 'Привет, Ква!'}
PENSAMENTOS = ('capim', 'bola', 'nota', 'coracao', 'peixe')
VIZ_TURNO = 4500                       # leave time to read each visitor line


def atividade_companion():
    h = hora_atual()
    atual = ROTINA[0][1]
    for inicio, n in ROTINA:
        if h >= inicio:
            atual = n
    return atual


def conversa():
    """Falas da visita de um vizinho, alternando visitante (v) e principal (p)."""
    return (('v', 'Привет, %s!' % nome()), ('p', 'Привет!|Как дела?'),
            ('v', 'Поиграем?'), ('p', 'Ура!'))


def atualizar_companion(dt, agora):
    global capi_x, alvo_x, visita, visita_ini, visita_x, proxima_visita, visita_falou
    global capi_modo, proximo_modo_t, viz_x
    if fase_vida() in ('ovo', 'estrela'):
        capi_x = alvo_x = 110.0
        return
    ativ = atividade_companion()
    if vida_ativa():
        capi_x = alvo_x = L['x']
        capi_modo = 'anda'
        atualizar_visitas(dt, agora, ativ)
        return
    L['x'] = capi_x
    na_agua = ativ == 'banho' and abs(capi_x - 200) < 32
    em_conversa = visita in d.ELENCO

    if em_conversa:
        alvo_x = capi_x                       # para para conversar
    elif ativ == 'banho':
        if not na_agua:
            alvo_x = 200
            if capi_modo == 'para':
                capi_modo = 'anda'
    elif ativ == 'comendo':
        alvo_x = 60
        if capi_modo == 'para' and abs(capi_x - 60) > 8:
            capi_modo = 'anda'
    elif ativ in ('dormindo', 'por do sol', 'espreguicando'):
        alvo_x = 110
        if capi_modo == 'para' and abs(capi_x - 110) > 8:
            capi_modo = 'anda'
    elif ativ == 'passeando':
        chegou = abs(capi_x - alvo_x) < 3
        if chegou or time.ticks_diff(agora, proximo_modo_t) > 0:
            r = random.random()
            if r < 0.22:                        # para e olha ao redor (as vezes pensando em algo)
                capi_modo = 'para'
                dur = random.randint(1500, 3500)
                proximo_modo_t = time.ticks_add(agora, dur)
                if random.random() < 0.5:
                    balao('p', 'pensa', random.choice(PENSAMENTOS), dur)
            elif r < 0.48:                      # corre!
                capi_modo = 'corre'
                alvo_x = random.randint(44, 200)
                proximo_modo_t = time.ticks_add(agora, random.randint(600, 1800))
            else:                               # caminha devagar
                capi_modo = 'anda'
                alvo_x = random.randint(44, 200)
                proximo_modo_t = time.ticks_add(agora, random.randint(2000, 5500))

    if na_agua:
        if abs(capi_x - alvo_x) < 3 and time.ticks_diff(agora, proximo_modo_t) > 0:
            alvo_x = random.randint(176, 200)   # nada de la pra ca no lago, sem sair da tela
            proximo_modo_t = time.ticks_add(agora, random.randint(1800, 4200))
        passo = dt * 0.014
    elif capi_modo == 'corre':
        passo = dt * 0.060
    elif capi_modo == 'para':
        passo = 0
    else:
        passo = dt * 0.028
    if fase_vida() == 'idoso':
        passo *= 0.5
    if abs(alvo_x - capi_x) > passo:
        capi_x += passo if alvo_x > capi_x else -passo
    atualizar_visitas(dt, agora, ativ)


def atualizar_visitas(dt, agora, ativ):
    global visita, visita_ini, visita_x, proxima_visita, visita_falou, capi_modo, viz_x, viz_turno
    if not visita and time.ticks_diff(agora, proxima_visita) > 0:
        if d.e_noite(hora_atual()):
            visita = 'vagalumes'
        else:
            visita = random.choice(AMIGOS_DIA)
            if visita == 'vizinho':
                if ativ != 'passeando':
                    visita = 'borboleta'
                else:
                    outros = [c for c in d.ELENCO if c != cfg['personagem']]
                    visita = random.choice(outros)
                    viz_x = 52 if capi_x > 110 else 172
                    capi_modo = 'para'
        visita_ini = agora
        visita_falou = False
        viz_turno = -1
        visita_x = 250 if visita == 'tartaruga' else -10
    if visita:
        dur = time.ticks_diff(agora, visita_ini)
        if visita in d.ELENCO:
            i = dur // VIZ_TURNO
            if i != viz_turno and i < len(conversa()):
                viz_turno = i
                tocar_voz()                       # cada fala da conversa tem voz, dos dois lados
            fim = len(conversa()) * VIZ_TURNO + 800
            if dur > fim or dormindo():
                visita = ''
                capi_modo = 'anda'
                proxima_visita = time.ticks_add(agora, random.randint(25000, 60000))
            return
        if visita == 'tartaruga':
            visita_x -= dt * 0.02
        pronta = {'tartaruga': abs(visita_x - capi_x) < 35, 'borboleta': dur > 1500,
                  'sapo': dur > 800, 'passarinho': dur > 3000}.get(visita, False)
        if pronta and not visita_falou and not dormindo():
            visita_falou = True
            falar(FALAS[visita])
            som.tocar('piu' if visita == 'passarinho' else 'feliz')
        if dur > 14000 or visita_x < -30:
            visita = ''
            proxima_visita = time.ticks_add(agora, random.randint(25000, 60000))


def desenhar_visita(agora, cx, topo, ph, na_agua):
    dur = time.ticks_diff(agora, visita_ini)
    if visita == 'passarinho':
        if dur < 3000:
            f = dur / 3000
            x, y = -10 + (cx + 10) * f, 70 + (topo - 76) * f + math.sin(dur / 150) * 5
        elif dur < 10000:
            x, y = cx, topo - 6
        else:
            f = (dur - 10000) / 4000
            x, y = cx + 150 * f, topo - 6 - 90 * f
        d.passarinho(d.ri(x), d.ri(y), agora)
    elif visita == 'tartaruga':
        d.tartaruga(d.ri(visita_x), 208, agora)
    elif visita == 'borboleta':
        d.borboleta(d.ri(cx + 45 * math.sin(dur / 900)), d.ri(topo + 8 + 15 * math.sin(dur / 450)), agora)
    elif visita == 'sapo' and not na_agua:
        d.sapo(196, 208, agora)
    elif visita == 'vagalumes':
        d.vagalumes(agora)

# ------------------------------------------------------------ cerebro (companion/, modo Olhar)
# A rede neural decide o que o bichinho faz no passeio e aprende com o dono (fonte: sdd/ISSUE_2/00-fonte.md).
# Toque curto no corpo = carinho; segurar parado no corpo = estrela (elogio); segurar parado no fundo = shh
# (bronca); sacudir = ralhar. O que ela aprende fica em brain.bin (a cada 10 min e quando dorme).
SEGURAR_MS = 900            # toque parado por esse tempo vira estrela (no corpo) ou shh (no fundo)
ponte = None                # companion.placa.Ponte, criada ao entrar no Olhar
cer_seg, cer_lido = 0, -1000           # segundo do relogio local e ticks_ms em que foi lido
cer_ativ = ''               # atividade da rotina no ultimo quadro (comida chega ao entrar em 'comendo')
ultimo_vol = 0              # volume do microfone do ultimo quadro (sentido som_nivel)


def cerebro_ativo():
    return ponte is not None and cfg['modo'] == 'companion' and fase_vida() not in ('ovo', 'estrela')


def cerebro_evento(nome):
    if pip_em_uso() and pip_snapshot:
        name = {'carinho': 'stroke', 'toque': 'poke', 'barulho': 'fright',
                'sacudida_forte': 'shake', 'sacudida_leve': 'shake'}.get(nome)
        if name:
            pip_evento(name)
    if cerebro_ativo():
        ponte.evento(nome, cer_seg)


def texto_clima():
    w = rede.wx(cer_seg)
    if w is None:
        return ''
    g = rede.clima.get('temp')
    return NOME_TEMPO.get(rede.tipo_de(w), 'Погода') + ('|%d C' % g if g is not None else '')


def leitura_sentidos():
    t = relogio.ler() or (2026, 1, 1, 12, 0, 0)
    w = rede.wx(cer_seg)
    g = rede.clima.get('temp')
    return {'minuto': t[3] * 60 + t[4], 'fim_semana': time.localtime(cer_seg)[6] >= 5,
            'noite': t[3] < 6 or t[3] >= 18, 'bateria': bat_pct if bat_pct is not None else 80,
            'carregando': 1 if bat_carregando else 0, 'som_nivel': min(100, int(ultimo_vol) * 100 // LIMIAR_GRITO),
            'tempo': rede.tipo_de(w) if w is not None else None, 'graus': int(g) if (w is not None and g is not None) else None,
            'outra': 2 if amigo_perto else 0}


def ocioso_cerebro(L, agora, per):
    """No lugar do sorteio do vida.py: parada, ela passeia devagar; nas outras acoes, espera a proxima decisao."""
    if ponte.atual in ponte.QUIETAS:
        r = random.random()
        if r < 0.35:
            V.tocar(L, agora, 'andar')
            return
        if r < 0.5:
            V.tocar(L, agora, 'olhar')
            return
    L['nextIdle'] = agora + 2000


def expressar(acao):
    """Mostra a acao que o cerebro acabou de escolher: movimento, fala e som."""
    if not vida_ativa() or L['grab'] or L['fall'] or vt < L['shakeUntil']:
        return
    if acao == ponte.ACORDAR:
        V.acordar(L, vt)
    elif L['asleep'] or L['goingSleep']:
        return
    mov, fala, nome_som = ponte.expressao(acao, relogio_txt(hora_real()), texto_clima())
    if mov:
        V.tocar(L, vt, mov, say=fala)
    elif fala:
        V.falar(L, vt, fala)
    if nome_som:
        som.tocar(nome_som)


def atualizar_cerebro(agora):
    global ponte, cer_seg, cer_lido, cer_ativ
    if cfg['modo'] != 'companion' or fase_vida() in ('ovo', 'estrela'):
        if ponte is not None and V.OCIOSO is not None:
            V.OCIOSO = None
            ponte.salvar(cer_seg)                   # saiu do Olhar: guarda o que aprendeu
        return
    if time.ticks_diff(agora, cer_lido) >= 250:
        cer_lido = agora
        cer_seg = relogio.epoch()
    if ponte is None:
        from companion.placa import Ponte
        gc.collect()
        ponte = Ponte(cer_seg, pasta=pet_slots.brain_dir(cfg['personagem']))
        print('cerebro: semente', ponte.cer.semente, 'idade', ponte.cer.idade_s // 3600, 'h')
    V.OCIOSO = ocioso_cerebro
    ativ = atividade_companion()
    if ativ == 'comendo' and cer_ativ != 'comendo':
        ponte.evento('comida', cer_seg)
    cer_ativ = ativ
    if ponte.atrasada(cer_seg):                     # le os sensores so quando vira o segundo
        for acao in ponte.passo(cer_seg, leitura_sentidos()):
            expressar(acao)


# ------------------------------------------------------------ internet, clima e amigos (rede.py)
# (movimento, fala) que ele sorteia de vez em quando conforme o tempo la fora
FALAS_CLIMA = {
    'chuva': (('olhar', 'Дождик!'), ('tremer', 'Я промок!'), ('pular', 'Люблю дождь!')),
    'tempestade': (('susto', 'Гром!'), ('tremer', 'Ой, молния!')),
    'neve': (('tremer', 'Идёт снег!'), ('comemorar', 'Снежок!')),
    'neblina': (('olhar', 'Туман!'),),
    'vento': (('tonto', 'Ух, ветер!'), ('olhar', 'Чуть|не улетел!')),
    'nublado': (('olhar', 'Будет дождь?'),),
    'sol': (('dancar', 'Какое|солнце!'), ('espreguicar', 'Хороший день!')),
    'noite': (('olhar', 'Звёздное|небо!'),),
    'calor': (('bocejar', 'Как жарко!'), ('olhar', 'Хочу|мороженое!')),
    'frio': (('tremer', 'Как холодно!'), ('tremer', 'Где куртка?')),
}
NOME_TEMPO = {'chuva': 'Дождь', 'tempestade': 'Гроза', 'neve': 'Снег', 'neblina': 'Туман',
              'vento': 'Ветер', 'nublado': 'Облачно', 'sol': 'Ясно'}


def ler_presentes():
    try:
        with open('presentes.json') as f:
            return [p for p in json.load(f) if len(p) == 2][-PRESENTES_MAX:]
    except Exception:
        return []


presentes = ler_presentes()         # [tipo, epoch em que some]


def vida_livre():
    """Vivo e sem nada para fazer agora: pode comecar um movimento novo."""
    return (vida_ativa() and not (L['move'] or L['queue'] or L['grab'] or L['fall'])
            and vt >= L['shakeUntil'])


def chegou_amigo(char):
    V.acordar(L, vt)
    pet['alegria'] = lim(pet['alegria'] + 10)
    som.tocar('festa')
    if vida_ativa():
        L['queue'] = []
        V.tocar(L, vt, 'comemorar', say='Привет, %s!' % d.NOMES.get(char, 'друг'))
    else:
        iniciar_anim('festa')
        balao('p', 'grito', 'ДРУГ!', 2200)


def ganhar_presente(tipo):
    presentes.append([tipo, relogio.epoch() + PRESENTE_HORAS * 3600])
    del presentes[:-PRESENTES_MAX]
    salvar('presentes.json', presentes)
    pet['alegria'] = lim(pet['alegria'] + 8)
    som.tocar('amor')
    if vida_ativa():
        V.falar(L, vt, 'Подарок!', 'shout')
    else:
        balao('p', 'grito', 'УРА!', 2200)


def limpar_presentes():
    """Os presentes somem depois de algumas horas."""
    e = relogio.epoch()
    n = len(presentes)
    presentes[:] = [p for p in presentes if e < p[1] <= e + PRESENTE_HORAS * 3600]
    if len(presentes) != n:
        salvar('presentes.json', presentes)


def falar_do_tempo():
    global prox_fala_clima
    prox_fala_clima = vt + random.randint(60000, 150000)
    tipo = rede.tipo_de(wx_agora)
    graus = rede.clima['temp']
    if tipo in ('sol', 'nublado'):
        if graus is not None and graus >= 30:
            tipo = 'calor'
        elif graus is not None and graus <= 14:
            tipo = 'frio'
        elif tipo == 'sol' and d.e_noite(hora_atual()):
            tipo = 'noite'
    mov, frase = random.choice(FALAS_CLIMA[tipo])
    V.tocar(L, vt, mov, say=frase)


def atualizar_rede(agora):
    global wx_agora, amigo_perto, limpou_presentes
    if time.ticks_diff(agora, limpou_presentes) > 10000:
        limpou_presentes = agora
        limpar_presentes()
    if not runtime_allow_wifi:
        return
    vivo = fase_vida() not in ('ovo', 'estrela')
    epoch = relogio.epoch()
    for ev in rede.passo(agora, epoch, cfg['personagem'], vivo):
        k = ev[0]
        if k == 'hora':
            if runtime_clock_write:
                relogio.acertar(*ev[1])
                sistema('Время точное!')
        elif k == 'clima':
            sistema('%s, %dC' % (NOME_TEMPO[ev[2]], d.ri(ev[1])), 4000)
        elif k == 'sem_wifi':
            sistema('Нет интернета')
        elif not vivo:
            pass                                          # ovo e estrela nao fazem festa
        elif k == 'chegou':
            chegou_amigo(ev[1])
        elif k == 'mandei':
            falar('Тебе подарок!')
            som.tocar('amor')
        elif k == 'presente':
            ganhar_presente(ev[1])
    amigo_perto = rede.amigo() if vivo else None
    wx_agora = rede.wx(epoch)
    if amigo_perto:                                       # pertinho do amigo: pula de felicidade sem parar
        V.acordar(L, vt, 5000)
        L['lastTouch'] = vt
        if vida_livre():
            V.tocar(L, vt, random.choice(('pular', 'pular', 'comemorar', 'dancar', 'girar')), auto=True)
        elif not vida_ativa() and not anim and cfg['modo'] != 'explore':
            iniciar_anim('festa')
    elif wx_agora and vt >= prox_fala_clima and vida_livre() and not L['asleep'] and not sono_vida():
        falar_do_tempo()



def trocar_offline():
    if not runtime_allow_wifi:
        sistema('Радио выкл.', 3000)
        return
    cfg['offline'] = not cfg.get('offline')
    rede.ficar_offline(cfg['offline'])
    salvar('config.json', cfg)
    sistema('Радио выкл.' if cfg['offline'] else 'Радио вкл.', 3000)
    som.tocar('bocejo' if cfg['offline'] else 'feliz')


def abrir_wifi():
    """Para o jogo e abre a configuracao do Wi-Fi pelo celular (portal.py)."""
    global reancorar
    if not runtime_allow_wifi:
        sistema('Радио выкл.', 3000)
        return
    if not runtime_clock_write and globals().get('runtime_profile_id') != 'ips-28-es3c28p':
        # The existing open provisioning AP targets the stock IPS boot path
        # and calls machine.reset() on save. V1 is not an autoboot app.
        sistema('Wi-Fi: через ПК', 3000)
        return
    epoch = relogio.epoch()
    if epoch:
        pet['epoch'] = epoch
    salvar(arquivo_pet(cfg['personagem']), pet)
    salvar('config.json', cfg)
    pip_salvar()
    som.tocar('feliz')
    try:
        import portal
        if globals().get('runtime_profile_id') == 'ips-28-es3c28p':
            from ports.es3c28p_home import configure_wifi_portal
            configure_wifi_portal(portal)
        if cfg.get('offline'):
            trocar_offline()                             # configurar o Wi-Fi tira do offline
        rede.desligar_wifi()
        resumo = None
        if cerebro_ativo():
            ponte.salvar(cer_seg)
            resumo = ponte.cer.resumo()                  # o raio-X no celular: /raiox
        gravou = portal.abrir(tela, botao, resumo)
    except Exception as e:
        print('Wi-Fi indisponivel:', e)
        gravou = False
    if gravou:
        import machine
        machine.reset()
    rede.ler_wifi()
    sistema('Wi-Fi: позже!')
    reancorar = True
    gc.collect()


def rotulo_hora(hora):
    if wx_agora and rede.clima['temp'] is not None:
        return '%s %dC' % (relogio_txt(hora), d.ri(rede.clima['temp']))
    return relogio_txt(hora)


def desenhar_amigo(agora):
    """O amigo da outra placa espia pelo cantinho da tela, pulando junto."""
    if not amigo_perto:
        return
    id = amigo_perto if amigo_perto in d.ELENCO else 'capi'
    d.personagem(id, 12, d.FEET - int(abs(math.sin(agora / 160)) * 12), 'feliz',
                 'aberta' if (agora // 300) % 2 else 'sorriso', s=0.8)


def desenhar_tempo_e_presentes(agora, modo):
    for i, p in enumerate(presentes):
        d.presente(p[0], 48 + i * 22, 220, agora)
    if wx_agora:
        d.tempo(wx_agora, agora, 224 if modo == 'pet' else H)


# ------------------------------------------------------------ reacoes: grito e sacudida
def verificar_sensores(agora):
    global ultima_reacao, piso_mic, grito_seguidos, ultimo_vol
    g = mov.forca_g()
    vol = ultimo_vol = som.volume_mic()
    if MOSTRAR_VOLUME:
        print('volume do microfone:', vol, 'ruido de fundo:', int(piso_mic))
    sacudiu = abs(g - 1.0) > LIMIAR_SACUDIDA
    alto = vol > max(PISO_MULT * piso_mic, LIMIAR_GRITO)
    if not alto:
        piso_mic = piso_mic * 0.98 + vol * 0.02          # o piso acompanha o ambiente
    grito_seguidos = grito_seguidos + 1 if alto else 0
    barulhou = grito_seguidos >= BARULHO_SEGUIDOS
    if barulhou:
        grito_seguidos = 0
    if not (sacudiu or barulhou) or fase_vida() in ('ovo', 'estrela'):
        return
    if vida_ativa():
        if sacudiu:
            primeiro = vt >= L['shakeUntil']
            era_sono = L['asleep']
            V.sacudir(L, vt, min(1.5, 0.6 + abs(g - 1.0) / 2), 500)
            if primeiro:
                cerebro_evento('sacudida_forte' if abs(g - 1.0) > 1.6 else 'sacudida_leve')
                som.tocar('susto' if era_sono else 'feliz')
                pet['alegria'] = lim(pet['alegria'] + (-5 if era_sono else 10))
        else:
            if vt - L['lastNoise'] >= 1500 and vt >= L['shakeUntil']:
                som.tocar('susto')
                cerebro_evento('barulho')
            V.barulho(L, vt)
        return
    if time.ticks_diff(agora, ultima_reacao) < 3000:
        return
    ultima_reacao = agora
    cerebro_evento(('sacudida_forte' if abs(g - 1.0) > 1.6 else 'sacudida_leve') if sacudiu else 'barulho')
    if dormindo():
        iniciar_anim('susto')
        falar('Ой, напугал!')
        som.tocar('susto')
        pet['alegria'] = lim(pet['alegria'] - 5)
        V.acordar(L, vt)                                  # fica 1 min acordado e volta a dormir
    else:
        iniciar_anim('festa')
        balao('p', 'grito', 'УРА!' if sacudiu else 'ОГО!', 2200)
        som.tocar('feliz')
        pet['alegria'] = lim(pet['alegria'] + 10)


# ------------------------------------------------------------ passear
def resolver_toques(agora):
    """Toques curtos em sequencia: 1 ou 2 = pula; 3 no mesmo lado = liga/desliga o andar sozinho."""
    global ex_pulo, ex_auto
    if not ex_toques or time.ticks_diff(agora, ex_toques[-1][0]) < TOQUE_JANELA:
        return
    lados = [l for _, l in ex_toques]
    n = len(lados)
    ex_toques.clear()
    if dormindo() or fase_vida() in ('ovo', 'estrela'):
        return
    if n >= 3 and lados.count(lados[-1]) >= 3:
        ex_auto = 0 if ex_auto else lados[-1]
        som.tocar('clique')
    else:
        ex_pulo = agora
        som.tocar('pulo')


def atualizar_passeio(agora):
    global ex_off, ex_moedas, ex_passo, ex_auto
    resolver_toques(agora)
    if dormindo() or fase_vida() in ('ovo', 'estrela'):
        ex_auto = 0
        return
    segurando = tocando and menu_borda < 1 and time.ticks_diff(agora, toque_ini[2]) > 200
    direcao = (1 if toque_ult[0] >= W // 2 else -1) if segurando else ex_auto
    if not direcao:
        ex_passo = agora
    else:
        passos = time.ticks_diff(agora, ex_passo) // 80      # anda em passos de 8 px a cada 80 ms
        if passos > 0:
            ex_passo = time.ticks_add(ex_passo, passos * 80) if passos < 5 else agora
            ex_off = max(0, ex_off + 8 * direcao * min(passos, 4))
            if ex_off == 0 and ex_auto < 0:
                ex_auto = 0                                   # chegou no comeco do campo
    for wx in ex_mundo:
        if abs(wx - ex_off - 110) < 10:
            ex_mundo.remove(wx)
            ex_moedas += 1
            som.tocar('moeda')
            break
    if ex_mundo[-1] - ex_off < 600:
        ex_mundo.append(ex_mundo[-1] + random.randint(50, 110))
    while ex_mundo and ex_mundo[0] < ex_off - 200:
        ex_mundo.pop(0)


def desenhar_passeio(agora, ph):
    dorme = dormindo()
    f = time.ticks_diff(agora, ex_pulo) / 600
    andando = (ex_auto or (tocando and time.ticks_diff(agora, toque_ini[2]) > 200 and menu_borda < 1)) and not dorme
    pe = d.FEET
    if dorme:
        olhos, boca = 'fechados', 'dormindo'
        pe += int(math.sin(agora / 900))
    else:
        olhos, boca = 'feliz', 'sorriso'
        if anim == 'susto' and time.ticks_diff(agora, anim_ini) < 2200:
            olhos, boca = 'susto', 'o'
        if 0 <= f < 1:
            pe -= int(math.sin(math.pi * f) * 40)
        elif andando:
            pe -= int(abs(math.sin(agora / 90)) * 6)
    motion = None
    if d.uses_pose_animation(cfg['personagem']):
        if dorme:
            motion = ('asleep', agora)
        elif 0 <= f < 1:
            motion = ('jump', int(f * 600))
        elif andando:
            held = tocando and menu_borda < 1 and time.ticks_diff(agora, toque_ini[2]) > 200
            step = (1 if toque_ult[0] >= W // 2 else -1) if held else ex_auto
            motion = ('walk-right' if step > 0 else 'walk-left', agora)
        else:
            motion = ('idle', agora)
    d.passeio(ph, ex_off, agora, cfg['personagem'], pe, ex_moedas, ex_off // (W * 4) + 1, ex_mundo,
              olhos, boca, ex_auto, fase_vida(), motion=motion)
    if dorme:
        z = (agora // 450) % 3
        d.texto_jogo('z', 136 + z * 4, pe - 76 - z * 7, d.CREME, 2)
    atual = baloes.get('p')
    if atual and time.ticks_diff(atual[2], agora) > 0 and atual[0] in ('fala', 'grito'):
        topo = pe - 75
        if atual[0] == 'fala':
            d.fala(atual[1], 110, topo)
        else:
            d.grito(atual[1], 110, topo, agora)


# ------------------------------------------------------------ desenho do jogo
def desenhar_baloes(agora, cx, topo, meia):
    atual = baloes.get('p')
    if atual and time.ticks_diff(atual[2], agora) <= 0:
        atual = None
    if vida_out and vida_ativa():
        if vida_out['shout']:
            atual = ['grito', vida_out['shout'], 0]
        elif vida_out['say'] and (not atual or PRIOR[atual[0]] <= PRIOR['fala']):
            atual = ['fala', vida_out['say'], 0]
    pedido = chamado_pet()
    if pedido and (not atual or PRIOR[pedido[0]] >= PRIOR[atual[0]]):
        atual = [pedido[0], pedido[1], 0]
    if not atual:
        return
    tipo, c = atual[0], atual[1]
    if tipo == 'fala':
        d.fala(c, cx, topo)
    elif tipo == 'grito':
        d.grito(c, cx, topo, agora)
    elif tipo == 'pensa':
        d.pensamento(c, cx, topo, agora)
    else:
        d.chamado(c, cx, topo, meia, agora, tipo == 'urgente')


def desenhar_pip_entrada(agora, ph):
    """A native-Pip-only arrival, distinct from eggs and generic hatching."""
    from ports.es3c28p_pip_entry import pose
    elapsed = time.ticks_diff(agora, anim_ini)
    height, scale, eyes, mouth = pose(elapsed)
    x = int(L['x'])
    y = d.FEET + height
    d.sombra(x, ph, 18)
    _, top, _ = d.personagem(
        'pip', x, y, eyes, mouth, fase='adulto',
        s=scale, pip_state=('happy', agora))
    if 300 <= elapsed < 1250:
        # A tiny sparkle is much cheaper than the legacy egg fragments.
        d.coracao(x-34, top+15, d.STAT['alegria'])
        d.coracao(x+35, top+20, d.STAT['alegria'])
    if elapsed >= 600 and speech_dismissed_intro_time != anim_ini:
        d.fala('Привет! Я Пип!', x, top)
    d.hud_pet(pet)


def desenhar_jogo(agora):
    global anim
    # Do not keep clickable rectangles from a bubble that vanished this frame.
    d.iniciar_frame_baloes()
    modo = cfg['modo']
    hora = hora_atual()
    ph = d.fase_de(hora)
    fast_bg = getattr(tela, 'draw_cached_background', None)
    if fast_bg is not None:
        fast_bg(d, ph, hora, agora, wx_agora, with_ground=modo != 'explore')
    else:
        d.ceu(ph, hora, agora, wx_agora)
    vida = fase_vida()
    if ph['estrelas'] and cfg.get('estrelas'):
        d.estrelas_antigas(len(cfg['estrelas']) - (1 if vida == 'estrela' else 0), agora)
    if vida == 'estrela':
        d.estrela_nome(nome())
    if modo == 'explore':
        desenhar_passeio(agora, ph)
        if wx_agora:
            d.tempo(wx_agora, agora, H)
        return
    if fast_bg is None:
        d.chao(ph, agora)
    da = time.ticks_diff(agora, anim_ini)
    if anim and da > 2200:
        anim = ''
    if (runtime_profile_id == 'ips-28-es3c28p' and pip_em_uso()
            and modo == 'pet' and anim == 'pip_entrada'
            and da < 1600):
        desenhar_pip_entrada(agora, ph)
        return
    if vida == 'estrela':                              # noite de despedida: so o ceu
        if modo == 'companion':
            d.etiqueta(rotulo_hora(hora), 8, 2)
        return
    dorme = dormindo()
    if vida != 'ovo':
        desenhar_amigo(agora)
    if vida_ativa() and vida_out is not None:
        desenhar_vivo(agora, ph, hora, modo)
        return

    cx = int(capi_x) if modo == 'companion' else int(L['x'])
    ativ = atividade_companion() if modo == 'companion' else ''
    na_agua = modo == 'companion' and ativ == 'banho' and abs(capi_x - 200) < 32
    correndo = modo == 'companion' and capi_modo == 'corre' and abs(alvo_x - capi_x) > 2
    andando = modo == 'companion' and abs(alvo_x - capi_x) > 1 and not correndo and not na_agua

    pe = d.FEET
    if dorme:
        pe += int(math.sin(agora / 900))
    elif na_agua:
        pe = 211 + d.ri(math.sin(agora / 700) * 4)   # boia no lago
    else:
        pe += int(math.sin(agora / 300) * 1.5)
    if anim in ('pular', 'festa'):
        pe -= int(abs(math.sin(da / 120)) * 22)
    elif correndo:
        pe -= int(abs(math.sin(agora / 72)) * 6)
    if anim == 'susto':
        pe -= int(max(0, 18 - da / 25))
    if andando:
        pe -= int(abs(math.sin(agora / 110)) * 3)

    olhos, boca = 'normal', 'sorriso'
    doente = pet['doente'] and modo == 'pet'
    triste = modo == 'pet' and (pet['alegria'] < 30 or pet['fome'] < 25)
    comendo = vida != 'ovo' and (anim == 'comer' or (ativ == 'comendo' and not andando))
    if anim == 'susto':
        olhos, boca = 'susto', 'o'
    elif dorme:
        olhos, boca = 'fechados', 'dormindo'
    elif na_agua or correndo:
        olhos, boca = 'feliz', 'sorriso'
    elif modo == 'companion' and capi_modo == 'para' and not anim and visita not in d.ELENCO:
        olhos, boca = 'normal', 'o'
    elif anim in ('festa', 'pular', 'carinho', 'remedio') or ativ == 'por do sol':
        olhos, boca = 'feliz', 'sorriso'
    elif comendo:
        boca = 'aberta' if (agora // 220) % 2 else 'meia'
    elif ativ == 'espreguicando':
        olhos, boca = 'sono', 'o'
    elif doente:
        olhos, boca = 'sono', 'triste'
    elif triste:
        boca = 'triste'

    # conversa com vizinho: quem fala mexe a boca
    viz = visita if (modo == 'companion' and visita in d.ELENCO) else ''
    turno = None
    if viz:
        i = time.ticks_diff(agora, visita_ini) // VIZ_TURNO
        linhas = conversa()
        if 0 <= i < len(linhas) and speech_dismissed_visit != (visita_ini, i):
            turno = linhas[i]
            if turno[0] == 'p':
                boca = 'aberta' if (agora // 180) % 2 else 'sorriso'
    if olhos == 'normal' and (agora % 3800) < 150:
        olhos = 'fechados'                               # piscadinha

    if vida == 'ovo':
        pe = d.FEET
        if anim == 'aquece' and da < 600:              # tremidinha quando aquece
            cx += int(math.sin(da / 40) * 3)
    elif not na_agua:
        d.sombra(cx, ph, 12 if vida == 'filhote' else 20)
    motion = None
    if d.uses_pose_animation(cfg['personagem']):
        action, tick = 'idle', agora
        if comendo:
            action = 'eating'
        elif anim in ('festa', 'pular'):
            action, tick = 'jump', da
        elif anim == 'carinho':
            action = 'greeting'
        elif correndo or andando:
            action = 'walk-right' if alvo_x > capi_x else 'walk-left'
        elif modo == 'pet' and pet['fome'] < 25:
            action = 'hungry'
        elif modo == 'companion' and not dorme and not viz:
            action = 'typing'
        motion = (action, tick)
    # Only a successfully opened native C session authorizes native Pip eyes.
    # Otherwise use the existing Zoo renderer (including its original eyes).
    native_pip_state = ((pip_snapshot['mood'], agora)
                        if cfg['personagem'] == 'pip' and pip_em_uso() and pip_snapshot
                        else None)
    cab_y, topo, meia = d.personagem(cfg['personagem'], cx, pe, olhos, boca, doente, fase=vida,
                                     racha=pet['idade_min'] >= DIA_MIN * DIAS_OVO / 2, grama=ph['grama'],
                                     pip_state=native_pip_state, motion=motion)
    if anim == 'aquece' and da < 900:
        for i in range(2):
            d.coracao(cx - 14 + i * 28, topo - 4 - (da // 30) % 30, d.STAT['fome'])
    if correndo and not dorme:
        d.rastro(cx, 1 if alvo_x > capi_x else -1)
    if na_agua:
        d.agua_nado(cx, meia, ph, agora)
    elif anim == 'banho':
        d.ell(cx, 207, 40, 7, ph['lago'])
        d.bolhas(cx, cab_y + 10, agora, ph['lago'])
    if modo == 'pet':
        d.cocos(pet['cocos'])
    if comendo:
        n = 3 - min(3, da // 500) if anim == 'comer' else 3
        for i in range(n):
            d.capim(cx + meia + 2 + i * 6, d.FEET - 4, ph['grama_e'])
    if anim in ('carinho', 'festa'):
        for i in range(3):
            d.coracao(cx - 28 + i * 28, topo - 4 - (da // 30) % 30)
    if anim == 'remedio' and da < 800:
        d.pilula(cx + 20, cab_y + 15 - da // 60)
    if anim == 'susto':
        d.texto_jogo('!', cx + 30, topo - 6, d.VERMELHO, 2)
    if dorme and anim != 'susto':
        z = (agora // 450) % 3
        d.texto_jogo('z', cx + meia + z * 4, topo - 4 - z * 7, d.CREME, 2)

    vtopo = None
    if viz:
        d.sombra(viz_x, ph, 16)
        _, vtopo, _ = d.personagem(viz, viz_x, d.FEET + int(math.sin(agora / 260 + 1) * 1.5), 'feliz',
                                   'aberta' if turno and turno[0] == 'v' and (agora // 180) % 2 else 'sorriso',
                                   s=0.9)
    elif modo == 'companion' and visita:
        desenhar_visita(agora, cx, topo, ph, na_agua)

    desenhar_tempo_e_presentes(agora, modo)
    if turno:
        if turno[0] == 'v':
            d.fala(turno[1], viz_x, vtopo)
        else:
            d.fala(turno[1], cx, topo)
    else:
        desenhar_baloes(agora, cx, topo, meia)

    if modo == 'pet' and vida != 'ovo':
        d.hud_pet(pet)
    elif modo == 'companion':
        d.etiqueta(rotulo_hora(hora), 8, 2)


def verificar_bateria(agora):
    global bat_pct, bat_carregando, bat_lida, bat_avisou
    if time.ticks_diff(agora, bat_lida) < 10000:      # le a cada 10 s
        return
    bat_lida = agora
    bat_pct, bat_carregando = bateria.porcentagem(), bateria.carregando()
    fraca = bat_pct is not None and bat_pct <= BATERIA_FRACA and not bat_carregando
    if fraca and not bat_avisou:
        sistema('Заряди меня!', 4000)
        som.tocar('triste')
    bat_avisou = fraca


def desenhar_vivo(agora, ph, hora, modo):
    """Bichinho vivo: pose do movimento sorteado ou da reacao (vida.py)."""
    lp = vida_out['lp'] or {}
    dorme = vida_out['asleep']
    doente = pet['doente'] and modo == 'pet'
    triste = modo == 'pet' and (pet['alegria'] < 30 or pet['fome'] < 25)
    if dorme:
        olhos, boca = 'fechados', 'dormindo'
    elif doente:
        olhos, boca = 'sono', 'triste'
    else:
        olhos, boca = 'normal', 'triste' if triste else 'sorriso'
    olhos = lp.get('eyes') or olhos
    boca = lp.get('mouth') or boca
    olhos, boca = pip_expressao(agora, olhos, boca, bool(lp.get('eyes') or lp.get('mouth')))
    if olhos == 'normal' and (agora % 3800) < 150:
        olhos = 'fechados'                               # piscadinha
    pe = d.FEET + (int(math.sin(agora / 900)) if dorme else 0)
    if modo == 'pet':
        d.cocos(pet['cocos'])
    pip_state = None
    if pip_em_uso() and pip_snapshot:
        mood = pip_snapshot['mood']
        if pip_reaction and 0 <= time.ticks_diff(agora, pip_reaction_at) < 1500:
            mood = pip_reaction
        pip_state = (mood, agora)
    motion = None
    if d.uses_pose_animation(cfg['personagem']):
        move = vida_out.get('move')
        action, tick = 'idle', agora
        if not dorme and move == 'andar':
            action = 'walk-left' if lp.get('flip', 1) < 0 else 'walk-right'
        elif move in ('pular', 'comemorar'):
            action, tick = 'jump', lp.get('ms', 0) % 820
        elif move in ('chegarPerto', 'rir'):
            action = 'greeting'
        elif move == 'olhar':
            action = 'thinking'
        elif modo == 'pet' and pet['fome'] < 25:
            action = 'hungry'
        elif modo == 'companion' and not dorme and not move:
            action = 'typing'
        motion = (action, tick)
    r = d.personagem_vivo(cfg['personagem'], L['x'], pe, lp, ph, agora, olhos, boca, doente,
                        fase_vida(), pip_state=pip_state, motion=motion)
    cx, topo, meia = r['cx'], r['top'], r['half']
    if dorme:
        z = (agora // 450) % 3
        d.texto_jogo('z', cx + meia + z * 4, topo - 4 - z * 7, d.CREME, 2)
    if modo == 'companion' and visita:
        desenhar_visita(agora, int(cx), topo, ph, False)
    desenhar_tempo_e_presentes(agora, modo)
    desenhar_baloes(agora, cx, topo, meia)
    if modo == 'pet':
        d.hud_pet(pet)
    else:
        d.etiqueta(rotulo_hora(hora), 8, 2)


def _menu_flash_at(agora):
    """Return only the still-visible action, without keeping stale highlights."""
    if menu_flash and time.ticks_diff(menu_flash[2], agora) > 0:
        return (menu_flash[0], menu_flash[1])
    return None


def desenhar_sobreposicoes(agora):
    if bat_avisou:
        d.bateria_fraca(agora)
    aviso_visivel = sis_txt and time.ticks_diff(sis_ate, agora) > 0
    if menu_borda >= 1:
        menu_text = getattr(tela, 'menu_text', None)
        args = (int(menu_borda), cfg['modo'], cfg['personagem'], cfg['hora'], cfg['vel'],
                relogio_txt(hora_real()), cfg['som'], menu_pend, menu_conf, legenda_vida(), fase_vida(),
                rede.situacao() if runtime_allow_wifi else 0, runtime_clock_write, menu_text)
        if globals().get('runtime_profile_id') == 'ips-28-es3c28p':
            d.menu(*args, home_enabled=True, pressed=_menu_flash_at(agora))
        else:
            d.menu(*args)
    else:
        d.alca()
    # Show save/switch results above the settings panel, not behind it.
    if aviso_visivel:
        d.sistema(sis_txt, getattr(tela, 'menu_notice', None))


# ------------------------------------------------------------ menu de ajustes
def fechar_menu():
    global menu_alvo, menu_pend, menu_conf, menu_flash
    menu_alvo = 0
    menu_pend = menu_conf = menu_flash = None
    if not salvar('config.json', cfg):
        sistema('Не удалось сохранить')


def acao_menu(x, y, hit=None):
    global menu_pend, menu_conf, menu_flash
    r = hit or d.menu_toque(x, y, cfg['hora'], menu_conf, runtime_clock_write,
                            globals().get('runtime_profile_id') == 'ips-28-es3c28p')
    if not r:
        return
    k, v = r
    if (runtime_profile_id == 'ips-28-es3c28p' and
            k in ('modo', 'personagem', 'cartao', 'hora', 'vel', 'som')):
        menu_flash = (k, v, time.ticks_add(time.ticks_ms(), 350))
    som.tocar('clique')
    if k == 'som':
        cfg['som'] = not cfg['som']
        acertar_som()
    elif k == 'modo' and v != cfg['modo']:
        cfg['modo'] = v
        if v != 'explore':
            cfg['casa'] = v
        baloes.clear()
    elif k == 'personagem':
        atual = menu_pend or cfg['personagem']
        prox = d.ELENCO[(d.ELENCO.index(atual) + v) % len(d.ELENCO)]
        menu_pend = None if prox == cfg['personagem'] else prox
        menu_conf = 'trocar' if menu_pend else None      # confirm without resetting either pet
    elif k == 'zerar':
        menu_pend, menu_conf = None, 'zerar'
    elif k == 'sim':
        alvo, confirma = menu_pend, menu_conf
        menu_pend = menu_conf = None
        try:
            if confirma == 'trocar' and alvo:
                novo = trocar_pet(alvo)
                sistema('Новое яйцо!' if novo else 'Друг вернулся!')
            elif confirma == 'zerar':
                sistema('Новое яйцо!' if novo_ovo() else 'Ошибка сохранения')
        except (OSError, ValueError, TypeError, MemoryError, zoo_recovery.RecoveryRequired) as exc:
            print('Zoo switch:', exc)
            sistema('Не удалось сменить' if confirma == 'trocar' else 'Ошибка сохранения')
    elif k == 'nao':
        menu_pend = menu_conf = None
    elif k == 'hora' and v != cfg['hora']:
        if v == 'sim':
            iniciar_sim(hora_real())
        cfg['hora'] = v
    elif k == 'ajuste' and runtime_clock_write:
        relogio.somar_minutos(v)
    elif k == 'vel' and v != cfg['vel']:
        iniciar_sim(hora_atual())
        cfg['vel'] = v
    elif k == 'home' and globals().get('runtime_profile_id') == 'ips-28-es3c28p':
        if not salvar('config.json', cfg) or not salvar(arquivo_pet(cfg['personagem']), pet):
            sistema('Ошибка сохранения')
            return
        if not pip_salvar():
            sistema('Пип: ошибка сохранения')
            return
        # A reused game module must reopen at the *game*, not with a
        # stale full-screen drawer still covering its framebuffer.
        global menu_borda, menu_arrasta
        menu_borda, menu_arrasta = 0.0, False
        fechar_menu()
        tela.release_game_menu_backdrop()
        from ports.es3c28p_launch import BackToHome
        raise BackToHome()
    elif k == 'wifi':
        fechar_menu()
        abrir_wifi()
    elif k == 'fechar':
        fechar_menu()


def animar_menu():
    global menu_borda
    if menu_arrasta:
        return
    menu_borda += (menu_alvo - menu_borda) * 0.35
    if abs(menu_alvo - menu_borda) < 1:
        menu_borda = float(menu_alvo)


# ------------------------------------------------------------ toque
def dispensar_fala(x, y, agora):
    """Dismiss just the visible text balloon, consuming its touch event."""
    global speech_dismissed_visit, speech_dismissed_intro_time, vida_out
    if not d.balao_toque(x, y):
        return False
    # The base and the autonomous life engine keep separate speech states.
    baloes.pop('p', None)
    if L.get('bubble') is not None:
        L['bubble'] = None
    if vida_out is not None:
        vida_out['say'] = None
        vida_out['shout'] = None
    # Visitor dialogue is regenerated from the clock on every frame.
    if cfg['modo'] == 'companion' and visita in d.ELENCO:
        turn = time.ticks_diff(agora, visita_ini) // VIZ_TURNO
        if 0 <= turn < len(conversa()):
            speech_dismissed_visit = (visita_ini, turn)
    # The native-Pip greeting is also drawn anew until the intro ends.
    if anim == 'pip_entrada':
        speech_dismissed_intro_time = anim_ini
    d.iniciar_frame_baloes()
    return True


def pressionar(x, y, agora):
    global menu_arrasta, menu_borda, ultimo_toque, toque_vida
    if menu_alvo == 0 and menu_borda < 1 and dispensar_fala(x, y, agora):
        ultimo_toque = agora
        return
    if menu_alvo == 0 and menu_borda < 1:
        if y < 48:                                    # puxar o menu de cima
            menu_arrasta = True
            menu_borda = float(y + 14)
            return
    elif menu_alvo:
        # Drawn positions shift with the slide animation. Match the hit
        # coordinate system to where the controls are on this frame.
        if y < int(menu_borda):
            local_y = y + d.MENU_FUNDO - int(menu_borda)
            hit = d.menu_toque(x, local_y, cfg['hora'], menu_conf,
                                runtime_clock_write, globals().get('runtime_profile_id') == 'ips-28-es3c28p')
            if hit and hit[0] == 'fechar' and globals().get('runtime_profile_id') != 'ips-28-es3c28p':
                menu_arrasta = True  # legacy IPS swipe handle
            elif hit:
                # The ES3C28P "В игру" button is an immediate action, not
                # a drag handle. No second tap or release is required.
                acao_menu(x, local_y, hit)
        return
    if time.ticks_diff(agora, ultimo_toque) < 250:
        return
    ultimo_toque = agora
    if cfg['modo'] == 'pet':
        b = d.botao_pet(x, y)
        if b is not None:
            acao_pet(b)
            return
    if cfg['modo'] == 'explore':
        return
    cx = int(capi_x) if cfg['modo'] == 'companion' else int(L['x'])
    if fase_vida() == 'ovo':
        if abs(x - cx) < 34 and 140 < y < 212:          # toque aquece o ovo
            pet['idade_min'] += AQUECER_MIN
            iniciar_anim('aquece')
            som.tocar('amor')
        return
    if vida_ativa():
        lp = (vida_out or {}).get('lp') or {}
        alt = d.HTOP.get(cfg['personagem'], 75) * (0.62 if fase_vida() == 'filhote' else 1) * lp.get('sy', 1)
        ccx = L['x'] + lp.get('dx', 0)
        pe = d.FEET + lp.get('dy', 0)
        toque_vida = [x, y, abs(x - ccx) < 34 and pe - alt - 8 < y < pe + 8, False, agora]
        return                                         # decide no soltar: carinho, toque fora ou colo
    if abs(x - cx) < 40 and 120 < y < 212 and not dormindo() and fase_vida() != 'estrela':
        cerebro_evento('carinho')
        pet['alegria'] = lim(pet['alegria'] + 3)
        iniciar_anim('carinho')
        som.tocar('amor')


def arrastar(x, y):
    global menu_borda
    if menu_arrasta:
        menu_borda = float(min(d.MENU_FUNDO, max(0, y + 14)))
    if toque_vida:
        if not toque_vida[3] and abs(x - toque_vida[0]) + abs(y - toque_vida[1]) > 5:
            toque_vida[3] = True
        if toque_vida[2] and toque_vida[3] and not L['grab'] and vida_ativa():
            V.pegar(L, vt, toque_vida[0], toque_vida[1])     # segurar e arrastar = colo
            cerebro_evento('colo')
        if L['grab']:
            V.arrastar(L, vt, x, y)


def soltar(agora):
    global menu_arrasta, menu_alvo, toque_vida
    if toque_vida:
        t, toque_vida = toque_vida, None
        if L['grab']:
            V.soltar(L, vt)
        elif not t[3] and vida_ativa():
            if cerebro_ativo() and time.ticks_diff(agora, t[4]) >= SEGURAR_MS:
                if t[2]:                               # estrela: elogio para o que ela acabou de fazer
                    cerebro_evento('estrela')
                    V.acordar(L, vt)
                    V.tocar(L, vt, 'comemorar', say='Звёздочка!|Ура!')
                    som.tocar('moeda')
                else:                                  # shh: bronca
                    cerebro_evento('shh')
                    V.tocar(L, vt, 'esconder', say='Ладно...|тс-с')
                return
            V.toque(L, vt, t[2])
            cerebro_evento('carinho' if t[2] else 'toque')
            if t[2]:
                pet['alegria'] = lim(pet['alegria'] + 3)
                som.tocar('amor')
        return
    if menu_arrasta:
        menu_arrasta = False
        parado = abs(toque_ult[1] - toque_ini[1]) < 6
        if menu_alvo and parado:
            fechar_menu()                             # toque na alca fecha
        elif menu_borda > 130:
            menu_alvo = d.MENU_FUNDO
        else:
            fechar_menu()
        return
    if cfg['modo'] == 'explore' and menu_borda < 1 and time.ticks_diff(agora, toque_ini[2]) < 200:
        ex_toques.append((agora, 1 if toque_ult[0] >= W // 2 else -1))   # resolvido em resolver_toques


def processar_toque(agora):
    global tocando, toque_ini, toque_ult, toque_visto
    p = toque.ler()
    if p is None:
        # o chip de toque as vezes falha uma leitura com o dedo ainda na tela:
        # so considera que soltou depois de 60 ms sem toque (senao o Passear "engasga")
        if tocando and time.ticks_diff(agora, toque_visto) > 60:
            tocando = False
            soltar(agora)
        return
    toque_visto = agora
    x, y = p
    toque_ult = (x, y)
    if not tocando:
        tocando = True
        toque_ini = (x, y, agora)
        pressionar(x, y, agora)
    else:
        arrastar(x, y)


def verificar_botao(agora):
    """BOOT: toque curto fecha o menu e volta do Passear; 3 toques seguidos ligam e desligam o
    modo offline; segurado 3 s, ou junto com o PWR (os dois botoes da lateral), abre o Wi-Fi."""
    global botao_antes, botao_desde, botao_usado
    if botao is None:
        return
    v = botao.value()
    if v == 0 and botao_antes == 1:
        botao_desde, botao_usado = agora, False
        bateria.tecla()                                # esquece apertos antigos do PWR
    elif v == 0 and not botao_usado:
        if time.ticks_diff(agora, botao_desde) >= SEGURAR_WIFI_MS or bateria.tecla():
            botao_usado = True
            abrir_wifi()
    elif v == 1 and botao_antes == 0 and not botao_usado:
        if botao_toques and time.ticks_diff(agora, botao_toques[-1]) > TRES_TOQUES_MS:
            botao_toques.clear()
        botao_toques.append(agora)
        if len(botao_toques) >= 3:
            botao_toques.clear()
            trocar_offline()
            botao_antes = v
            return
        if menu_alvo or menu_borda >= 1:
            fechar_menu()
        elif cfg['modo'] == 'explore':
            cfg['modo'] = cfg.get('casa', 'pet')
            salvar('config.json', cfg)
        som.tocar('clique')
    botao_antes = v


# ------------------------------------------------------------ laco principal
def passo(agora, dt):
    global acc_pet, ultimo_save, ultimo_urgente, vt, vida_out
    vt += dt
    acertar_som()
    som.atualizar()
    processar_toque(agora)
    verificar_botao(agora)
    animar_menu()
    verificar_bateria(agora)
    pip_atualizar(agora)
    envelhecer(dt)
    verificar_sensores(agora)
    atualizar_rede(agora)
    if cfg['modo'] == 'pet':
        acc_pet += dt * fator_tempo()
        while acc_pet >= TICK_PET_SEG * 1000:
            acc_pet -= TICK_PET_SEG * 1000
            tick_pet()
        pedido = chamado_pet()
        if pedido and pedido[0] == 'urgente' and time.ticks_diff(agora, ultimo_urgente) > 30000:
            ultimo_urgente = agora
            som.tocar('triste')
    elif cfg['modo'] == 'companion':
        atualizar_companion(dt, agora)
    else:
        atualizar_passeio(agora)
    atualizar_cerebro(agora)
    if vida_ativa():
        L['lento'] = fase_vida() == 'idoso'
        antes = L['bubble']
        vida_out = V.passo(L, vt, sono_vida(), V.periodo(hora_atual()))
        b = L['bubble']
        if b and b is not antes and b[0] == 'say':          # comecou uma fala nova
            tocar_voz()
    else:
        vida_out = None
    if time.ticks_diff(agora, ultimo_save) > 60000:
        ultimo_save = agora
        epoch = relogio.epoch()
        if epoch:
            pet['epoch'] = epoch
        pip_salvar()
        salvar(arquivo_pet(cfg['personagem']), pet)
    # Frozen ES3C28P settings have no animation to render. Their
    # state is still simulated and touch-polled at the normal cadence.
    if runtime_profile_id == 'ips-28-es3c28p' and menu_borda >= 1:
        key = (cfg['modo'], cfg['personagem'], cfg['hora'], cfg['vel'],
               cfg['som'], menu_pend, menu_conf, _menu_flash_at(agora),
               legenda_vida(), fase_vida(), relogio_txt(hora_real()), sis_txt,
               bool(sis_txt and time.ticks_diff(sis_ate, agora) > 0),
               rede.situacao() if runtime_allow_wifi else 0)
        if not tela.game_menu_frame_needed(
                int(menu_borda), int(menu_alvo), menu_arrasta, agora, key):
            return False
    if runtime_profile_id == 'ips-28-es3c28p':
        # Separate Python game/AI/update overhead from pure scene drawing.
        # The OSD must not blame the SPI bus for slow pet calculations.
        tela.logic_ms = time.ticks_diff(time.ticks_ms(), agora)
    put = getattr(tela, 'scene_text', None)
    if put is None:
        desenhar_jogo(agora)  # IPS and V1 diagnostic 1:1 retain original geometry
        desenhar_sobreposicoes(agora)
        return
    begin = getattr(tela, 'begin_native_frame', None)
    canvas = begin() if begin is not None else None
    complete = False
    if canvas is not None:
        d.usar(canvas)
    try:
        d.usar_texto_jogo(put, tela.scene_metrics)
        try:
            # A sliding ES3C28P sheet reuses the previously completed game
            # frame; no procedural pets or sky are redrawn underneath it.
            if (runtime_profile_id == 'ips-28-es3c28p' and
                    menu_borda >= 1):
                tela.draw_game_menu_backdrop(int(menu_borda))
            else:
                if runtime_profile_id == 'ips-28-es3c28p':
                    tela.release_game_menu_backdrop()
                desenhar_jogo(agora)
        finally:
            d.usar_texto_jogo()
        tela.scene_cover(int(menu_borda) if menu_borda >= 1 else 0)
        desenhar_sobreposicoes(agora)
        complete = True
    finally:
        if canvas is not None:
            d.usar(tela.fb)
            tela.end_native_frame(complete)


def principal():
    global reancorar, pip_intro_pending
    if relogio.ler() is None:
        if not runtime_clock_write:
            raise RuntimeError('AMOLED V1 RTC stopped or unreadable; refusing game loop')
        relogio.acertar(2026, 1, 1, 12, 0, 0)
    try:
        if runtime_allow_wifi:
            rede.iniciar(sync_clock=runtime_clock_write, start_radio=not bool(cfg.get('offline')))
        iniciar_sim(hora_real())
        recuperar_tempo_desligado()
        if globals().get('pip_intro_pending', False):
            pip_intro_pending = False
            if runtime_profile_id == 'ips-28-es3c28p' and pip_em_uso():
                iniciar_anim('pip_entrada')
                pip_som('happy', 'feliz')
        anterior = ultimo_gc = time.ticks_ms()
        while True:
            agora = time.ticks_ms()
            if reancorar:
                reancorar, anterior = False, agora
            dt = time.ticks_diff(agora, anterior)
            anterior = agora
            rendered = passo(agora, dt)
            if rendered is not False:
                if runtime_profile_id == 'ips-28-es3c28p':
                    total_before_tx = time.ticks_diff(time.ticks_ms(), agora)
                    tela.draw_ms = max(0, total_before_tx -
                                       getattr(tela, 'logic_ms', 0))
                tela.mostrar()
            elif runtime_profile_id == 'ips-28-es3c28p':
                # Idle settings: keep touch responsive without busy-looping
                # on I2C at hundreds of polls/s while LCD stays static.
                time.sleep_ms(10)
            gc_age = time.ticks_diff(agora, ultimo_gc)
            if gc_age > 1000:
                # The mandatory 1Hz full-heap sweep causes visible frame
                # hitches. On ES3C28P collect immediately under memory pressure,
                # otherwise no more often than once every five seconds.
                # Other profiles retain their original one-second cadence.
                low_heap = (runtime_profile_id == 'ips-28-es3c28p' and
                            gc.mem_free() < 384 * 1024)
                if (runtime_profile_id != 'ips-28-es3c28p' or
                        gc_age > 5000 or low_heap):
                    ultimo_gc = agora
                    gc_started = time.ticks_ms()
                    gc.collect()
                    if runtime_profile_id == 'ips-28-es3c28p':
                        tela.gc_ms = time.ticks_diff(time.ticks_ms(), gc_started)
    finally:
        if runtime_allow_wifi and not runtime_clock_write:
            rede.ficar_offline(True)


if __name__ == '__main__':
    principal()
