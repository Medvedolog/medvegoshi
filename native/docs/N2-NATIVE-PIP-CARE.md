# N2 — source-faithful Pip care and bedtime

Status: ESP-IDF compilation and host regression pending CI, hardware
not yet tested. This is part of phase N2 in
[`docs/MEDVEGOSHI-NATIVE-MIGRATION-TZ.md`](../../docs/MEDVEGOSHI-NATIVE-MIGRATION-TZ.md).
**No changes to CatWalk, SNN architecture, partition table or original
upstream Pip sources.**

The new `pip_care_native.c` adapts genuine `pet_event()` return
values from `zoo/upstream/pip/ui/pet.c` into screen reactions and
the existing `voice.c` sound catalog:

- Feeding when already full returns `PIP_NAUSEOUS`, repeatedly overfed
  `PIP_DISGUSTED`, both with original `VOICE_BURP`, not fake happiness.
- Exhausted Pip responds `PIP_NO` to play; there is no reward event
  or needless dirty-state save.
- Touch, stroke and accepted play use the unmodified model, actual
  needs and original audio cues.
- New on-screen `Спать/Будить` toggles `PET_SLEEP/PET_WAKE`, changing
  `pet_t.asleep` and `pet_t.bedded`. Sleep remains true while bedded,
  even as energy recovers. A wake adds the source's ten-minute
  `up_until` guard. The control is not a painted-only expression.
- Like standalone Pip-KeyPet, tapping the face of sleeping Pip wakes
  him once, with the original 2.5-second wake reaction, and is not
  counted as a poke or its explicit `TOQUE` event. Awake taps and the
  separate bed button retain their existing behavior. A release must
  be under 300 ms and travel less than 25 source pixels (normalized
  from the native face dimensions). A hold, drag, lost press or page
  change does not dispatch a poke or wake. On an awake Pip, holding a
  finger on the face directs his gaze without changing care. For a slow
  rub the original gates are more than 450 ms and 80 normalized pixels;
  strokes earn real affection only with recent movement, at roughly
  half-second intervals. After 2.5 seconds of active petting the love
  face replaces the happy face. The native speaker profile queues at
  most one purr per contact so the audio cannot pile up. Changing pages,
  opening the drawer, losing touch, sleeping, or letting go stops the
  gesture. Native navigation still uses buttons rather than the upstream
  app swipe. The «Ласка» button is unchanged.
- Sleep/wake triggers a checkpoint using **existing** MGP1/CRC NVS
  path, only on the already approved fresh profile; corrupt or
  unreadable records continue to refuse writes. The portable
  `pip_save` codec and NVS namespace are unchanged.

`native/tests/test_pip_care_native.c` compiles against the actual MIT
Pip-KeyPet `pet.c` and tests exhausted play refusal, overfeeding,
sound choice, malformed requests, sleep and wake, one-hour sleeping
update and MGP1 save/decode/restore. Host tests are not physical proof
of button hitboxes or ES8311 audio quality.

Remaining N2 gate: the complete upstream Pip GUI, physical LCD/FT6336
touch and audio acceptance, trusted cold-boot UTC recovery, time sync/RTC, and full-source behavioral parity.

## Режим дня Пипа

После ручной настройки «Часы» в каталоге Пип использует местные часы
для сна, пробуждения и выбора настроения. Дата/часовой пояс не
прибавляют Пипу возраст: время симуляции остаётся монотонным и
отсчитывается от последнего MGP1. На экране сначала обновляется
состояние, потом обрабатывается кормление, касание, сон или награда
за лабиринт. При неизвестных часах остаётся прежний относительный
режим; время фактического выключения не выдумывается. Сохранения
MGP1 и разделы не меняются.

Проверка хостом: 122 400 сочетаний исходной минуты и местного времени,
ночь после исправления часов, защита от обратного времени и повторного
шага. Реальный RTC, автосинхронизация и фактическое холодное старение
пока отдельно.
