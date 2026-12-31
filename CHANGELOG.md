# CaptureBox change log

How this works: every source file starts with a line `File version: N`. When you change a file,
raise its number by 1 (`python3 tools/versions.py bump <file>` or `python3 tools/versions.py changed`)
and add a line below. The box firmware version is in `box/version.h`, the Pi version in `pi/version.py`.
Newest entry on top.

## Pi 1.3.0 — 2026-12-31

- **Card Reader page is back in the menu.** Hold a card on the RC522 reader of the Pi to register it, change its team or player name, block or remove it. After saving, it waits for the next card. (`nfc_admin.html`, `app.py`, `base.html`, `cards.html`, `style.css`)
- **The Pi reader now gives the full card ID, the same as the boxes.** That was why the page was hidden before. Bank cards and phones are refused, as on the boxes. The `mfrc522` package is no longer needed. (`card_reader.py`, `nfc_admin.py`, `requirements.txt`)
- The menu shows all its items on smaller screens. (`style.css`)
- A fresh install also copies the alert script. (`install.sh`)

## Box 1.0.7 — 2026-12-31

- **Removed cards stay removed.** When the last card was removed on the Pi, the empty list was not saved on the box and the old cards were back after a restart. Boxes ask the Pi once for the full card list after this update. (`cards.h`)

## Box 1.0.6 — 2026-12-31

- **A box that loses WiFi reconnects by itself.** It tries again every 30 seconds (every minute when LoRa takes over) without stopping the game, and checks in as soon as it is back. Also when WiFi was not there at start-up. Before, it stayed offline until a restart. (`wifi_comms.h`, `capturebox_firmware.ino`)
- **No switch to LoRa without a working LoRa radio**, whatever the signal or the WiFi mode setting. (`wifi_comms.h`)
- "WiFi only" no longer switches to LoRa on a weak signal, and "forced LoRa" can be switched back over LoRa. (`wifi_comms.h`)
- The start-up log shows what answers on the card reader wires and the chip number of the LoRa radio. (`nfc.h`, `lora_comms.h`)
- The card reader no longer gets SDA/SCL as its IRQ/RESET pins. (`nfc.h`)

## Pi 1.2.0 / Box 1.0.5 — 2026-12-30

### Pi
- **Box status:** Online, No answer (1-3 of 4), Down (4 check-ins missed in a row) or Never connected. Uses the heartbeat interval of the box, updates every 15 s without reloading, and a box that checks in again is online at once. (`database.py`, `app.py`, `alerts.py`, `alerts.js`, `_signal.html`, `dashboard.html`, `boxes.html`, `box_events.html`)
- **Dates and times** are shown in full, in the Pi's own time zone instead of UTC, with how long ago a box was last seen. (all templates)
- **Warning when a box is refused** because its `HMAC_SECRET` is not the one on the Pi (WiFi). (`app.py`, `alerts.py`)

### Box
- New cards are offered a different team each time. (`capturebox_firmware.ino`)

## Pi 1.1.0 / Box 1.0.4 — 2026-12-23

1.0.0 merged with the changes made directly on the Pi and on BOX_01.

### Pi
- **Every capture, event and player belongs to one game** (`game_id`), so one game can be removed on its own: only the details, or the result too. Replaces the time-window scores and the `game_results` table of 1.0.0; results are in `games.stats`. (`database.py`, `app.py`, `game_detail.html`, `game_control.html`)
- **Stored result has more in it:** cards played and registered, time per team, captures, scans, boxes.
- **Maintenance page** uses the same clean-up code, is also locked while a game is paused, and makes a backup on the Pi before every action. The downloaded backup no longer leaves a copy in `/tmp`. (`maintenance.html`)
- **Box commands over WiFi:** at most 4 per check-in, no outdated start/stop, settings per box. (`app.py`)
- **Time per team fixed:** a box that times out over WiFi, a quick recapture and a takeover over LoRa now count correctly. (`app.py`, `lora_receiver.py`)
- **Boxes page** shows WiFi or LoRa with the signal, and the box firmware version. (`_signal.html`, `boxes.html`, `box_events.html`, `dashboard.html`)
- Horizontal menu, coloured leaderboard podium, and readable links, buttons and input fields. (`style.css`, `leaderboard.html`)

### Box
- The WiFi heartbeat also sends the firmware version, connection and signal. (`wifi_comms.h`)
- Colour changes no longer cancelled by an older clock value; blue takes 4 s, red blinks 5 times. (`leds.h`)
- Contains the 1.0.0 fix that skips LoRa resends without a LoRa radio. (`lora_comms.h`)

## 1.0.0 — 2026-12-23  (first versioned release; all files start at File version 1)

This release collects all work since the first public upload (August 2026).

### Box
- **Cards are identified by their ID only.** Nothing is written to cards any more. The Pi keeps the master list, every box keeps a copy (up to 250 cards) and the Pi syncs changes over WiFi and LoRa. New cards are registered on any box: tap, press the button to choose a team, tap again. (`cards.h`, `nfc.h`, `comms.h`, `wifi_comms.h`, `capturebox_firmware.ino`)
- **Bank cards, phones and other ISO 14443-4 cards are rejected** (SAK check); random 4-byte IDs too. (`nfc.h`)
- **LED ring:** stays full for 30 s after a scan, then drains slowly with a smooth fade. (`capturebox_firmware.ino`, `leds.h`)
- **Capture colour changes** (non-blocking): blue wipes in 2 s, red blinks 3 times, yellow fades over 20 s, green swaps LEDs one by one over 20 s. (`leds.h`)
- **Sound and light are synchronised:** blue/red start the light with the "captured" line; yellow/green speak the "captured" line when their 20 s change is complete. (`capturebox_firmware.ino`, `leds.h`, `audio.h`)
- **Sound queue:** lines can be queued behind the current one; system tracks play by file name (`playMp3Folder`). (`audio.h`)
- **WiFi:** commands from the Pi (game start/stop, reboot, settings...) now reach boxes on WiFi; game flag accepts "on" and "active"; non-blocking setup portal. (`wifi_comms.h`, `settings.h`)
- **Registration fixes:** timeout bug that cancelled registration at once; button picks the team. (`capturebox_firmware.ino`)
- **Button LED** (optional, `BTN_LED_PIN`). (`capturebox_firmware.ino`)
- **ESP32-C6 support**, own HMAC without mbedtls helper, LoRa resend spam fixed. (`config_esp32c6.example.h`, `comms.h`, `lora_comms.h`)

### Pi
- **Scores per game**, saved results when a game ends, game detail page, only one game active at a time. (`database.py`, `app.py`, templates)
- **Maintenance page:** clean for a new game, remove all cards, clear events, delete game history, download a database backup. (`app.py`, `database.py`, `templates/maintenance.html`)
- **Alerts:** banner and pop-ups for offline boxes, low battery, weak signal, stolen box, Pi disk/temperature. (`alerts.py`, `static/js/alerts.js`, `templates/base.html`)
- **Card table sync** to the boxes (change log, WiFi and LoRa). Pi decides the team of a card. (`database.py`, `app.py`, `lora_receiver.py`)
- Fixes: scenario seed crash on a fresh install, box foreign-key crash when a new box registers a card first, registration no longer starts the rescan cooldown, signature check on card registration.
- The Pi's own RC522 scanner page is hidden (it shows a different ID than the boxes).

### Docs
- Wiring: button LED, corrected PN532 DIP switches; new `docs/game_management.md`; this change log; `CLAUDE.md` working rules.
