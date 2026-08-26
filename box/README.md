# Box firmware

This folder contains the software ("firmware") that runs on each game box. See `docs/build_a_box.md` in the main project for the full build guide — this file covers the technical setup details.

## Board

Adafruit Feather ESP32 V2 (8MB flash)

## Before uploading

1. Copy `config.example.h` to a new file named `config.h`.
2. Open `config.h` and change:
   ```cpp
   #define BOX_ID       "BOX_01"          // must be different for every box
   #define LORA_ADDRESS 1                  // must be different for every box
   #define PI_HOST      "192.168.x.x"     // your Raspberry Pi's address
   #define HMAC_SECRET  "your-secret"      // must match cb_config.py on the Pi
   ```
`config.h` is intentionally left out of version control (see `.gitignore`) — it holds settings unique to your setup.

## Arduino IDE setup

1. Install the free Arduino IDE from `arduino.cc`.
2. Add ESP32 board support: **File → Preferences → Additional Board Manager URLs**, paste:
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. **Tools → Board → Boards Manager**, search `esp32`, install **esp32 by Espressif Systems** (version 3.x).
4. **Tools → Board**, select **Adafruit Feather ESP32 V2**.

## Required libraries

Install these through **Sketch → Include Library → Manage Libraries**:

| Library | Author |
|---|---|
| Adafruit NeoPixel | Adafruit |
| Adafruit PN532 | Adafruit |
| LoRa | Sandeep Mistry |
| ArduinoJson | Benoit Blanchon |
| DFRobotDFPlayerMini | DFRobot |
| WiFiManager | tzapu |

## SD card sound files

All sound files live in a single folder called `mp3` on the memory card, split into two number ranges:

- **0001–0040** — game sound effects, 10 per team (claim, capture, lose, rescan, first scan)
- **0050–0066** — spoken instructions (how to play, team selection, error messages)

See the "Game sounds" section of the main build guide for the full numbering table.

## First boot

The first time a box turns on, it creates its own temporary WiFi network so you can give it your home WiFi details. Look for a network named `CaptureBox-<your box id>` and connect to it — a setup page should open automatically.

To reset the WiFi settings later, hold down the board's built-in button while it powers on.
