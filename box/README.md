# Box firmware

This folder contains the software ("firmware") that runs on each game box. See `docs/build_a_box.md` in the main project for the full build guide — this file covers the technical setup details.

## Board

Adafruit Feather ESP32 V2 (8MB flash). For a test setup on a Waveshare ESP32-C6, see `docs/esp32_c6_test_setup.md` (uses `config_esp32c6.example.h`).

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
5. **Tools → Partition Scheme**, select **8M with spiffs (3MB APP/1.5MB SPIFFS)** or **Huge APP**. The default scheme is too small and gives "Sketch too big".
6. **Tools → USB CDC On Boot**, select **Enabled** (otherwise the Serial Monitor stays empty).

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

## Button (BTN_2, GPIO 4)

| Press | What happens |
|---|---|
| Short press (under 1 s) | Box speaks the "how to play" instructions. While a blank card is being registered, it picks the next faction instead |
| Hold 2.5–6.5 s, then release | Opens the setup WiFi network `CaptureBox-<id>` for 2 minutes. The box keeps running meanwhile. A short press closes it early |
| Hold 8 s, release, wait ~2 s, hold 4 s | Restarts the box (nothing is erased). Timing has a tolerance, so it does not need to be exact |

Timing values can be changed in `config.h` (`BTN_*` constants).

**Button LED (optional):** set `BTN_LED_PIN` in `config.h` and wire it as in `docs/wiring.md`. It blinks slowly while a card is being registered and is on while the button is pressed.

## Important before going outside

`config.example.h` uses WiFi thresholds of -65 / -80 dBm. If you relaxed them for bench testing, set them back before outdoor use.

## How cards work

**Cards are never written to.** A card is recognised only by its ID. The Pi keeps the master list (card ID → team). Every box keeps its own copy of that list, so scanning also works with no connection. The Pi sends changes to the boxes over WiFi or LoRa (a few cards per heartbeat; a new box catches up automatically).

Any NFC card or tag works, including locked ones, as long as it has a fixed ID. Bank cards, and anything else that talks the "ISO 14443-4" protocol (most phones, DESFire), are recognised and ignored. If you really want to use such cards, set `#define REJECT_ISO14443_4 0` in `config.h`. Most phones cannot be used, because they show a random ID every time.

### Registering a new card (on any box)

1. Tap the new card on a box. The box says the card is new and offers the first team (Blue).
2. Press the button briefly to go to the next team. Each press shows and says the next one.
3. Tap the same card again to confirm.

The box can use the card straight away, and the Pi shares it with all other boxes. You can also add cards on the Pi dashboard (Cards page) by typing the ID, for example `04-D4-C6-A8-8C-26-81`. The ID is shown in the box's serial log when the card is scanned.

### Changing a card's team

- On the Pi dashboard: Cards page, register the same ID again with the new team. It reaches the boxes within a heartbeat or two.
- On a box: with **no game running**, hold the button while tapping the card, then choose the team as above.
