#!/bin/bash
# File version: 1
# CaptureBox — nightly database backup (7 rotating daily copies)
# Install: crontab -e   →   0 3 * * * /home/pi_game/capturebox/backup_db.sh
sqlite3 /home/pi_game/capturebox/capturebox.db \
  ".backup /home/pi_game/capturebox/backup_$(date +%a).db"
