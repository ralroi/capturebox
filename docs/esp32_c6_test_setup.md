# Test setup with the Waveshare ESP32-C6

The box firmware is made for the Adafruit Feather ESP32 V2. You can also test it on a Waveshare ESP32-C6 DevKit. The C6 uses different pins, so it has its own settings file.

## Arduino IDE settings

| Setting | Value |
|---|---|
| Board | ESP32C6 Dev Module |
| USB CDC On Boot | Enabled |
| Partition Scheme | Huge APP (3MB No OTA/1MB SPIFFS) |
| Flash Size | match your board (4MB or 8MB) |

## Settings file

Copy `config_esp32c6.example.h` to `config.h` (instead of `config.example.h`) and fill in `BOX_ID`, `PI_HOST` and `HMAC_SECRET`.

## Wiring

| Part and pin | C6 pin |
|---|---|
| LoRa SCK | GPIO 21 |
| LoRa MISO | GPIO 20 |
| LoRa MOSI | GPIO 19 |
| LoRa NSS / CS | GPIO 18 |
| LoRa RST | GPIO 23 |
| LoRa DIO0 | GPIO 22 |
| NFC SDA | GPIO 6 |
| NFC SCL | GPIO 7 |
| DFPlayer TX | GPIO 10 |
| DFPlayer RX (via 1 kΩ) | GPIO 11 |
| LED ring DIN (via 470 Ω) | GPIO 2 |
| LED strip DIN (via 470 Ω) | GPIO 3 |
| Push button (other leg to GND) | GPIO 1 |
| Battery divider middle point (optional) | GPIO 0 |

Power, ground, the speaker and the 5V rail are wired exactly as in `wiring.md`.

## Differences from the Feather V2

- **No battery meter by default.** The C6 board has no built-in divider, so the dashboard shows 100%. To measure the battery, put two equal resistors (100 kΩ each) in series from battery + to GND, connect their middle point to GPIO 0, and set `BATTERY_ENABLED` to 1.
- **Power the C6 from its 5V pin** (from the MT3608 rail) or over USB. Power the LEDs and the DFPlayer from the 5V rail, never from the board's 3V3 pin.
- **Pins avoided on purpose:** GPIO 4, 5, 8, 9, 15 (boot), 12, 13 (USB), 16, 17 (serial).
