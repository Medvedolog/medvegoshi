"""Host-only checks: ES3C28P pins and N0 partitions match the legacy layout.

Run from repository root: python3 native/tools/check_board_contract.py
This is a static contract test, not proof of correct physical wiring.
"""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
header = (root / "native/main/board_es3c28p.h").read_text()
program = (root / "native/main/main.c").read_text()
table = (root / "native/partitions.csv").read_text()

pins = {
    "BOARD_LCD_SCK": "GPIO_NUM_12",
    "BOARD_LCD_MOSI": "GPIO_NUM_11",
    "BOARD_LCD_MISO": "GPIO_NUM_13",
    "BOARD_LCD_CS": "GPIO_NUM_10",
    "BOARD_LCD_DC": "GPIO_NUM_46",
    "BOARD_LCD_BACKLIGHT": "GPIO_NUM_45",
    "BOARD_I2C_SCL": "GPIO_NUM_15",
    "BOARD_I2C_SDA": "GPIO_NUM_16",
    "BOARD_TOUCH_RST": "GPIO_NUM_18",
    "BOARD_TOUCH_INT": "GPIO_NUM_17",
    "BOARD_AUDIO_PA": "GPIO_NUM_1",
    "BOARD_I2S_MCLK": "GPIO_NUM_4",
    "BOARD_I2S_BCLK": "GPIO_NUM_5",
    "BOARD_I2S_WS": "GPIO_NUM_7",
    "BOARD_I2S_DOUT": "GPIO_NUM_8",
    "BOARD_I2S_DIN": "GPIO_NUM_6",
    "BOARD_BATTERY_ADC_GPIO": "GPIO_NUM_9",
}
for key, value in pins.items():
    assert re.search(r"^#define\s+" + key + r"\s+" + value + r"$", header, re.M), (key, value)

assert re.search(r"^#define\s+BOARD_AUDIO_PA_OFF\s+1\b", header, re.M)
assert re.search(r"^#define\s+BOARD_CODEC_ADDR\s+0x18\b", header, re.M)
assert re.search(r"^#define\s+BOARD_TOUCH_ADDR\s+0x38\b", header, re.M)
adc=(root / "native/main/board_battery.c").read_text()
assert "ADC_UNIT_1" in adc and "ADC_CHANNEL_8" in adc
assert "adc_cali_create_scheme_curve_fitting(" in adc
assert "adc_oneshot_get_calibrated_result(" in adc
assert "adc_oneshot_read(" not in adc
assert "codec_probe_read_only(bus)" in program
assert "gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF)" in program

entries = [tuple(x.strip() for x in line.split(",")[:5])
           for line in table.splitlines()
           if line.strip() and not line.lstrip().startswith("#")]
assert entries == [
    ("nvs", "data", "nvs", "0x9000", "0x6000"),
    ("phy_init", "data", "phy", "0xf000", "0x1000"),
    ("factory", "app", "factory", "0x10000", "0x1F0000"),
    ("vfs", "data", "fat", "0x200000", "0xE00000"),
], entries
assert int(entries[-1][-2], 16) + int(entries[-1][-1], 16) == 16 * 1024 * 1024

# Never auto-flash from a checkout, format saves, or auto-mount old VFS.
assert "nvs_flash_init(" not in program
assert "esp_vfs_" not in program
assert "i2c_master_transmit(" not in program
print("OK: ES3C28P N0 board pins, safe PA and 16MiB partition contract")
