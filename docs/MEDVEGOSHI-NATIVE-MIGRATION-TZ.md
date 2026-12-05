# MedveGoshi Native — ТЗ на полный переход с MicroPython на ESP-IDF/C/C++

**Статус:** утверждённое архитектурное направление; это план, **не готовая прошивка**.  
**Дата:** 2026-12-06.  
**Первый аппаратный таргет:** LCDWIKI ES3C28P (ESP32-S3, ILI9341 240×320, FT6336, ES8311).  
**Цель:** одна **нативная прошивка MedveGoshi** с Zoo, Pip, CatWalk и русским интерфейсом **без MicroPython и Python-интерпретатора на устройстве**. Существующую ветку `feature/russian-game-ui` и её образы сохраняем как совместимый эталон/путь отката до приёмки.

## 0. Решение и неизменяемые условия

1. **ESP-IDF 5.5.x, C17 + C++17**. C++ применяется для LVGL-адаптеров, CatWalk и компонентов, где он нужен; термин «на C» означает скомпилированный нативный C/C++ **без Python runtime**.
2. **Одна система, три приложения:** «Zoo», «Пип», «Котик» (CatWalk — только после юридической проверки). Общие интерфейс, таймеры, периферия, аудиосистема, настройки; **разные жизненные циклы и сохранения**.
3. **LVGL 9.x** — меню, шторка, русские шрифты, формы и события. Native RGB565 blit/clip/dirty rectangles и кэширование — для ресурсоёмких сцен Zoo, если измерения покажут преимущество. LVGL не должен принудительно перерисовывать экран целиком.
4. **Никакого прямого импорта оригинального приложения CatWalk** в общий бинарник до проверки PolyForm Noncommercial 1.0.0, согласования лицензирования и NOTICE. Вариант clean-room механик/собственной графики разрешён; источник требований — `CATWALK-C-NATIVE-ES3C28P-TZ.md`.
5. **Аудио P0:** построить нативный ES8311/I2S TX, сначала проверяемый playback; RX-микрофон и Xiaozhi — позже. Не объявлять устранение хрипов по результатам только CI.
6. **Никакой полной замены работающей MicroPython-прошивки до паритета.** Нативный эксперимент — отдельный target, разделы/сохранения не переписываются автоматически. Factory BIN только после backup и явного согласия пользователя.

## 1. Матрица текущих исходников → цель

| Сегодня | Нативная замена | Особенности |
|---|---|---|
| `main.py`, `vida.py` | `components/zoo_engine/` C/C++ | режимы «Забота», «Сам», «Гуляшки», возраст, сон/время, болезни, эмоции, подарки |
| `desenho.py`, `sprites.py`, `zoo/animals/` | `components/zoo_render/` | геометрия, atlas/asset pipeline, RGB565, взрослые позы, масштаб питомца **1.0** |
| `zoo/registry.py`, `zoo/pet_slots.py`, `zoo/recovery.py` | `components/pets/`, `components/storage/` | каталог/ABI животных, разные слоты, версионирование/миграция/защита от потери данных |
| нейросеть Zoo в Python | `components/zoo_brain/` | сохранить архитектуру 107/96/100 и семантику обучающих действий, тест на детерминированных входах |
| `ports/es3c28p_home.py`, `es3c28p_typography.py` | `components/ui/` (LVGL) | русский язык, touch-down подсветка, кнопка «Назад», шторка, настройка громкости |
| `ports/es3c28p.py` | `components/board_es3c28p/` | SPI display, FT6336, яркость, кнопка, PSRAM, I2C bus arbiter |
| `ports/es3c28p_audio.py`, `audio_feeder.py` | `components/audio/` | ES8311, MCLK4/BCLK5/WS7/DOUT8, GPIO1 active-low PA, I2S DMA TX, 16kHz, bounded queues |
| `ports/pip_native/`, `zoo/upstream/pip/ui/` | `components/pip/` | использовать оригинальный C/LVGL UI и pet/voice; **убрать MicroPython ABI-обвязку** |
| CatWalk C/C++ (новый) | `components/catwalk/` | изолировать артефакты и данные; 20 клипов, внешность, мини-игры — после лицензирования/размерного гейта |
| Wi-Fi, NTP, ESP-NOW, portal | `components/connectivity/` | native ESP-IDF, без регрессии офлайнового режима |
| `ports/package_es3c28p_app.py`, MicroPython build | `native/CMakeLists.txt`, ESP-IDF CI | версионированный BIN/manifest; без Python в прошивке (Python на ПК разрешён для ассетов/тестов) |

Пути `native/components/...` — **планируемые**, не утверждение, что файлы уже существуют.

## 2. Слой платформ и API

```text
ESP-IDF application / app router
  ├─ Zoo (engine, brain, renderer)
  ├─ Pip (upstream portable C + LVGL)
  └─ CatWalk (C/C++ after legal gate)
        ↓ stable interfaces (events, state, draw, audio)
LVGL UI + scene compositor + audio mixer/queue + storage + Wi-Fi
        ↓ board HAL
ES3C28P: ILI9341 SPI DMA | FT6336 I2C | ES8311 I2S DMA | GPIO PA
```

- **Единственный владелец LCD/SPI**; другие задачи посылают frame commands/surfaces, не вызывают параллельно транзакции.
- FreeRTOS: screen/UI task, audio I/O task (высокий приоритет/буферы), simulation task (фиксированный тик), network task; IPC через ограниченные очереди. Никаких блокирующих операций/записи Flash внутри audio callback.
- ESP-IDF IDF component ABI/интерфейсы `PetApp.init(), on_event(), tick(dt), render(surface), serialize(), restore(), suspend(), deinit()`; интерфейсы могут быть C opaque handles / C++ wrappers, с тестами и documented ownership.
- Экран 240×320, логический layout согласовать, сохранить неизменённый масштаб питомцев 1.0; интерфейс не масштабировать вместе с Zoo.
- Русская типографика: единый font atlas/kerning, шрифты с разрешённой лицензией, контроль переполнения; не возвращать расплывчатое сглаживание.

## 3. Размеры Flash и PSRAM — критический гейт

Существующая MicroPython-разметка: factory `0x10000..0x1FFFFF` (~1.94 МиБ) и LittleFS `0x200000..0xFFFFFF` (14 МиБ). Она **не является допустимой по умолчанию** для ESP-IDF/LVGL/CatWalk: CatWalk в оригинале использует ~8-МБ приложение / 5.5-МБ rig и собственную partition table.

До утверждения разметки:
1. Собрать минимальный ESP-IDF boot+LVGL+ES8311 и получить app `.bin`, `.map`, heap/PSRAM peaks и список больших .rodata/.bss.
2. Вынести графические пакеты из прошивки в версионированный раздел данных, если это нужно; считать реальный свободный запас NVS, settings, assets, saves, crash logs.
3. Определить OTA/dual-slot vs factory-only и процедуру backup/restore; **не переиспользовать старую `0x200000` VFS как пустое место**.
4. Контролировать 16-МиБ лимит и memory peak при загрузке CatWalk/трёх приложений (пакеты не обязаны быть в RAM одновременно).

## 4. Миграция без потери прогресса

- **Zoo:** считать текущие `config.json`, `pet_saves/<id>/...`, `brain.bin`; подготовить настольный parser/migrator с golden fixtures; ID персонажа и семантика возраста/режима/часов сохраняются. Миграция копирует данные, не удаляет оригинальные файлы.
- **Pip:** исходный C pet-state и `pip-native-v1.json`; версионировать ABI и сценарий round-trip.
- **CatWalk:** отдельный save namespace, никогда не перезаписывать Zoo/Pip.
- Сохранения обновлять атомарно, checksum/version, двойной слот или журнал; проверять сбой питания на каждом этапе.
- До доказанной совместимости **MedveGosher показывает MicroPython и Native как два разных образа**, с явным предупреждением о перепрошивке разделов и резервном копировании. Не делать автоматическое «обновление» через несовместимый factory BIN.

## 5. Фазы работ и чёткие критерии

### N0 — baseline и CI
- [ ] Зафиксировать исходные golden screenshots, реплеи состояний, сериализацию и показатели FPS/аудио у текущей версии; не забывать физический звук и 5–12 FPS Zoo.
- [ ] Пиновать ESP-IDF, LVGL, upstream Pip и тестовые компиляторы; документировать лицензии.
- [ ] Создать отдельный `native/` проект без изменений существующего boot/runtime.

### N1 — ES3C28P native HAL + чистый звук (первый аппаратный результат)
- [ ] Поднять ILI9341/FT6336, boot, русский LVGL HOME и кнопку «Назад».
- [ ] Реализовать ES8311 TX через ESP-IDF `esp_codec_dev`, MCLK GPIO4, BCLK5, WS7, DOUT8, PA GPIO1 active-low.
- [ ] Синус 880Hz/800ms, C voice, PCM-клип; физический тест попов/хрипов/Home vs активный рендер, LRCK/BCLK/MCLK измерение, без starvation.
- **Gate N1:** устройство стартует, screen/touch/audio взаимодействуют; аппаратно слышен чистый звук (CI не засчитывается вместо платы).

### N2 — Pip full native
- [ ] Добавить переносимое оригинальное C/LVGL UI и движок `pet.c`/`face.c`/`voice.c`; никакой MicroPython-оболочки.
- [ ] Эмоции, сон, уход, звуки, сохранение, переключение HOME ↔ Pip, русские строки.
- **Gate N2:** UI Pip действительно отрисован исходным портом C/LVGL, а не переименованная Python-страница.

### N3 — Zoo native engine и графика
- [ ] Перенести поведение `vida.py` и `main.py` в native state machine с тестами временных шагов.
- [ ] Портировать 14 питомцев и манифесты, сохранения, мозг, заботу/автономию/прогулки, родной размер персонажей.
- [ ] Native RGB565 renderer/спрайт-кэш, измерения draw/transfer/FPS, без смены FPS на слух/по оценке.
- [ ] Сравнить сцены, события, прогресс и переключение с эталонным MicroPython на Golden fixtures.
- **Gate N3:** поддержаны все существенные поведения и сохранения; цель ≥25 FPS при полном кадре **проверяется на железе**, не гарантируется SPI 40 МГц (предел только на передачу ~32.6 FPS).

### N4 — CatWalk
- [ ] Лицензионный гейт (PolyForm Noncommercial), независимый namespace, пакет ресурсов, учёт памяти/Flash.
- [ ] Только законный собственный или лицензированный код/графика; вылупление, внешний вид, уход, 20 клипов, рендер/кэш, русификация.
- [ ] Степ-каунтер необязателен: у ES3C28P нет доступного IMU в текущем профиле, не имитировать реальные шаги.
- **Gate N4:** CatWalk не ухудшает аудио, FPS Zoo, сохранения и загрузку двух других игр.

### N5 — сеть/AI и мультиплатформенность
- [ ] Восстановить Wi-Fi, погоду, ESP-NOW и существующие функции; проверить offline fallback.
- [ ] Затем опционально Xiaozhi/локальный AI и микрофон I2S RX, UX приватности/индикатор захвата.
- [ ] Портировать дополнительные платы через board HAL: исходная IPS 1.83, Waveshare AMOLED V1; отдельные профили и hardware acceptance.

### N6 — релиз и безопасный отказ от MicroPython
- [ ] Reproducible CI сборка/тесты, firmware manifest, бинарники и полные backup/rollback комплекты.
- [ ] Проверка 60+ минут игры со звуком, переключением приложений, старением, снами и сбоями сети; power-failure scenarios.
- [ ] **Только после паритета** переключить recommended build на Native; старую прошивку оставить как архивную поддерживаемую recovery-опцию.

## 6. Что принципиально НЕ делаем

- Не удаляем `main.py`, `vida.py`, `desenho.py` и текущие релизы до N6.
- Не выдаём промежуточный C-модуль для MicroPython за «MedveGoshi Native».
- Не объединяем три отдельных factory-прошивки вместо общего HOME, если технически влезает одна.
- Не переносим бездумно исходную разметку CatWalk или Xiaozhi на пользовательский ESP32-S3.
- Не используем отсутствие GIL как гарантию правильной настройки ES8311 — нужны реальные измерения.
- Не включаем ограниченный CatWalk-контент в общий публичный релиз без лицензии.
- Не объявляем FPS/звук/микрофон «исправлено» по одним CI-тестам.

## 7. Ссылки на параллельные ТЗ

- [ES8311 P0 audit](ES3C28P-ES8311-XIAOZHI-AUDIO-AUDIT.md)
- [CatWalk standalone module draft](CATWALK-C-NATIVE-ES3C28P-TZ.md) — **исторический MicroPython-сценарий заменён данным Native-ТЗ**
- [MedvePip AI roadmap](MEDVEPIP-AI-ROADMAP.md) — AI теперь планируется как **опциональная функция общего Native**, а не обязательная отдельная прошивка
- [Zoo handoff](../zoo/HANDOFF.md)
- [Xiaozhi board reference](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8)
- [Original Pip-KeyPet](https://github.com/NovikovVisuals/Pip-KeyPet)
- [Original CatWalk](https://github.com/bryanlin850/tamagotchi-step-counter)
