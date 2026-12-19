"""Reviewed MedveGosher hardware profiles.

A silicon family is NOT a flashable board. Only a reviewed board profile
with a matching CI-generated SHA256-checked bundle enables automatic factory
writes and save migration. All profiles permit deliberate expert-mode
single-BIN flashing with explicit offset and chip/Flash safeguards.
"""
from dataclasses import dataclass

ESP_CHIPS = (
    "esp32", "esp32s2", "esp32s3", "esp32c2", "esp32c3",
    "esp32c6", "esp32h2", "esp32p4",
)


@dataclass(frozen=True)
class BoardProfile:
    id: str
    label: str
    chip: str
    description: str
    flash_bytes: int = 0
    factory_offset: int = 0
    factory_file: str = ""
    native_file: str = ""
    app_file: str = ""
    board_tag: str = ""
    data_format: str = ""
    wifi_supported: bool = False
    update_supported: bool = False
    target: bool = False

    @property
    def flash_enabled(self):
        return bool(self.factory_file and self.native_file and
                    self.app_file and self.flash_bytes and self.board_tag and
                    self.data_format)

    @property
    def curated_firmware_unavailable(self):
        return not self.flash_enabled


PROFILES = (
    BoardProfile(
        id="lcdwiki-es3c28p",
        label="LCDWIKI ES3C28P · IPS 2,8\" · прошивка",
        chip="esp32s3",
        description="240x320 ILI9341 / FT6336G / ES8311, 16 MiB Flash, "
                    "8 MiB PSRAM; экспериментальная прошивка MedveGoshi.",
        flash_bytes=16 * 1024 * 1024,
        factory_offset=0,
        factory_file="medvegoshi-es3c28p-FACTORY-UNTESTED.bin",
        native_file="medvegoshi-es3c28p-experimental.bin",
        app_file="medvegoshi-es3c28p-app-UNTESTED.zip",
        board_tag="ES3C28P",
        data_format="raw LittleFS2 in vfs partition at 0x200000",
        wifi_supported=True,
        update_supported=True,
        target=True,
    ),
    BoardProfile(
        id="waveshare-lcd-183",
        label="Waveshare Touch LCD 1,83\" · ожидает комплект",
        chip="esp32s3",
        description="ESP32-S3 / ST7789 / CST816D. Целевая IPS-платформа "
                    "MedveGoshi; требуется отдельный проверенный комплект.",
        target=True,
    ),
    BoardProfile(
        id="waveshare-amoled-18-v1",
        label="Waveshare Touch AMOLED 1,8\" V1 · Native",
        chip="esp32s3",
        description="ESP32-S3 / SH8601 / FT3168, 16 МиБ Flash. "
                    "Чистая установка из отдельного встроенного комплекта; V2 несовместима.",
        flash_bytes=16 * 1024 * 1024,
        target=True,
    ),
    BoardProfile(
        id="waveshare-amoled-18-v2",
        label='Waveshare Touch AMOLED 1,8" V2 · Native',
        chip="esp32s3",
        description="ESP32-S3 / CO5300 / CST820, 16 МиБ Flash. "
                    "Чистая установка из отдельного комплекта V2; V1 несовместима.",
        flash_bytes=16 * 1024 * 1024,
        target=True,
    ),
    BoardProfile(
        id="esp32-generic", label="ESP32 / WROOM / WROVER (диагностика)",
        chip="esp32", description="Требуется прошивка под конкретную плату и её Flash.",
    ),
    BoardProfile(
        id="esp32s2-generic", label="ESP32-S2 (диагностика)",
        chip="esp32s2", description="Только определение чипа и параметров Flash.",
    ),
    BoardProfile(
        id="esp32s3-generic", label="ESP32-S3, другие платы (диагностика)",
        chip="esp32s3", description="Нельзя использовать ES3C28P factory только "
                                  "на основании совпадения ESP32-S3.",
    ),
    BoardProfile(
        id="esp32c2-generic", label="ESP32-C2 (диагностика)",
        chip="esp32c2", description="Только определение чипа и Flash.",
    ),
    BoardProfile(
        id="esp32c3-generic", label="ESP32-C3 (диагностика)",
        chip="esp32c3", description="Только определение чипа и Flash.",
    ),
    BoardProfile(
        id="esp32c6-generic", label="ESP32-C6 (диагностика)",
        chip="esp32c6", description="Только определение чипа и Flash.",
    ),
    BoardProfile(
        id="esp32h2-generic", label="ESP32-H2 (диагностика)",
        chip="esp32h2", description="Без встроенного Wi-Fi. Только чип и Flash.",
    ),
    BoardProfile(
        id="esp32p4-generic", label="ESP32-P4 (диагностика)",
        chip="esp32p4", description="Без встроенного Wi-Fi. Только чип и Flash.",
    ),
)

BY_ID = {p.id: p for p in PROFILES}
assert len(BY_ID) == len(PROFILES)
assert all(p.chip in ESP_CHIPS for p in PROFILES)
DEFAULT_PROFILE = BY_ID["lcdwiki-es3c28p"]


def get_profile(profile):
    if isinstance(profile, BoardProfile) and BY_ID.get(profile.id) is profile:
        return profile
    if isinstance(profile, str) and profile in BY_ID:
        return BY_ID[profile]
    raise ValueError("Неизвестный либо неподтверждённый профиль платы")


def require_flashable(profile):
    profile = get_profile(profile)
    if not profile.flash_enabled:
        raise ValueError(
            "Для %s пока нет проверенного factory-комплекта. "
            "Доступна только диагностика." % profile.label)
    return profile


TARGET_PROFILES = tuple(p for p in PROFILES if p.target)
OTHER_PROFILES = tuple(p for p in PROFILES if not p.target)
assert len(TARGET_PROFILES) == 4
