# Fresh install test checklist

Use this while re-installing the Pi from the GitHub repository, to verify
everything works exactly as it should from a clean start.

## Before wiping the Pi

- [ ] Confirm the GitHub repo is fully up to date (docs, pi/, box/)
- [ ] Note down your Pi's current static IP setting on the router (so you
      can reassign the same one, or update box config.h if it changes)
- [ ] Note your HMAC secret (needed again in cb_config.py)

## Fresh install steps

- [ ] Flash Raspberry Pi OS, set username to pi_game
- [ ] Boot from SSD (recommended)
- [ ] Enable SPI, I2C, and Serial in raspi-config
- [ ] Wire RC522 and DS3231 as per docs/build_the_pi.md
- [ ] Clone the repo onto the Pi:
      git clone https://github.com/ralroi/capturebox.git
      cd capturebox/pi
- [ ] Copy cb_config.example.py to cb_config.py and set your real secret
- [ ] Run: chmod +x install.sh && sudo ./install.sh
- [ ] Confirm both services are running:
      sudo systemctl status capturebox
      sudo systemctl status capturebox-lora

## Verify the dashboard

- [ ] Open http://<pi-ip>:5000 — dashboard loads
- [ ] /boxes page loads with no errors
- [ ] /game page shows all 8 scenarios
- [ ] /settings page loads and saves correctly
- [ ] sqlite3 capturebox.db ".schema boxes" shows comms_mode and
      wifi_rssi columns (confirms database.py is the current version)

## Verify a box connects

- [ ] Flash a box with box/capturebox_firmware.ino
- [ ] Copy config.example.h to config.h, set BOX_ID, PI_HOST, HMAC_SECRET
      (must match cb_config.py exactly)
- [ ] Box appears on /boxes page within 30 seconds
- [ ] Box shows "Online" badge
- [ ] Tap a new card — registration works (button picks the team, second tap confirms), sounds play, LEDs react
- [ ] Tap the same card on a second box — it is recognised with the same team (WiFi: immediately; LoRa: after a heartbeat or two)
- [ ] Start a game from /game — box receives the start command

## If something fails

Check docs/troubleshooting.md first. Most first-install issues are:
- wrong Pi IP in the box's config.h
- HMAC_SECRET mismatch between box and Pi
- SPI/I2C not enabled before wiring RC522/DS3231
- missing Python packages (re-run install.sh, or pip install -r requirements.txt)

## Optional — set up remote access

- [ ] Follow docs/tailscale_setup.md if you want access away from home WiFi
- [ ] Add the public leaderboard routes from docs/app_public_routes.py
      if you want a safe, read-only page players can check on their phones
