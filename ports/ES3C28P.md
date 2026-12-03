# MedveGoshi on LCDWIKI ES3C28P, experimental

Board assumed as ES3C28P by user instruction; no identity preflight.
This does not constitute a hardware test. SPI ILI9341V 240x320;
legacy viewport 240x284 centered at Y=18. Touch FT6336G at I2C 0x38.
No independent RTC or IMU: virtual time runs after a cold boot with
epoch()=0 until the ESP32 internal clock is valid; no fake motion events.

Wiring: LCD SCK12 MOSI11 CS10 DC46 BL45; I2C SCL15 SDA16;
touch RST18 IRQ17. ES8311 0x18: I2S BCLK5 WS7 speaker DOUT8,
microphone DIN6, MCLK4; amplifier enable GPIO1 active low.
SDMMC CLK38 CMD40 D0=39 D1=41 D2=48 D3=47.
WS2812 GPIO42; battery ADC GPIO9 with x2 divider; BOOT GPIO0.
GPIO45/46 are strapping pins, never touched before ESP32 boot.

Build: GitHub Actions build-es3c28p.yml; output native
MicroPython with pip_native and a matching full game ZIP. The archive
uses es3_game_app.py rather than main.py and contains no boot.py.
This is NOT a one-click flasher. Back up the factory flash first.

Once manually flashed and the paired app sources are staged, use REPL:

    from ports.es3c28p_launch import run
    run(enabled=True)

Optional experimental ES8311 speaker/Pip output:

    run(enabled=True, audio=True)

The microphone ADC is NOT yet implemented; no false microphone values.
SDMMC read-only sector probe and WS2812 are explicit methods in
ports.es3c28p. Battery percentages/charging states are deliberately
unavailable; raw ADC voltage can be inspected. All peripheral pinouts
and behavior still need physical testing, particularly LCD inversion,
I2S clocks, touch, SDMMC and real power consumption.

References:
https://www.lcdwiki.com/2.8inch_ESP32-S3_Display
https://github.com/ngttai/esp32_s3_es3c28p
