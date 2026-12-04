"""Two original compact touchscreen reflex mini-games for MedveGoshi ES3C28P.
One uses falling targets; the other is timed tap-the-target. No new animal.
"""
import time
try:
    import urandom as random
except ImportError:
    import random

def run(profile, which=0, clock=time):
    from ports.es3c28p_home import _text, PAPER, INK, ACCENT, RED, GREEN
    fb, screen, touch=profile.tela.fb, profile.tela, profile.toque
    points, missed, last=0, 0, clock.ticks_ms()
    x, y, speed, target=(random.getrandbits(8)%184)+24, 45, 3, 0
    down=False
    start=last
    while True:
        now=clock.ticks_ms()
        if clock.ticks_diff(now,last)>=80:
            last=now
            fb.fill(PAPER)
            _text(fb, "ЛОВИ ЗВЁЗДЫ" if which==0 else "ЛОВКИЕ ЛАПЫ", 18, 12, INK)
            _text(fb, "Очки: %d" % points, 18, 35, INK)
            _text(fb, "BOOT: назад", 16, 263, INK)
            if which == 0:
                y+=speed
                if y>=250:
                    y=50
                    x=24+(random.getrandbits(8)%184)
                    missed+=1
                fb.fill_rect(x-10,y-10,20,20,ACCENT)
            else:
                if clock.ticks_diff(now,start)>3500:
                    start=now
                    x=24+(random.getrandbits(8)%184)
                    y=65+(random.getrandbits(8)%155)
                fb.fill_rect(x-13,y-13,26,26,GREEN)
            screen.mostrar()
        p=touch.ler()
        if p is not None and not down:
            down=True
            a,b=p
            if abs(a-x)<=20 and abs(b-y)<=20:
                points+=1
                y=50
                x=24+(random.getrandbits(8)%184)
                start=now
        elif p is None:
            down=False
        if profile.botao.value()==0:
            while profile.botao.value()==0:
                clock.sleep_ms(20)
            return points
        clock.sleep_ms(15)
