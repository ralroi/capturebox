# File version: 1
"""
CaptureBox — alerts.py
Works out what needs attention (low battery, box offline, weak signal,
stolen box, Pi disk / temperature). Used by the banner and pop-ups on
every dashboard page.
"""
import os
import shutil
from datetime import datetime

from database import get_all_boxes, get_setting

# Thresholds (change here if you like)
BATTERY_WARN     = 20      # %
BATTERY_CRITICAL = 10      # %
WIFI_WEAK_DBM    = -85
DISK_WARN_PCT    = 10      # free space %
TEMP_WARN_C      = 75

SEV_ORDER = {'critical': 0, 'warning': 1, 'info': 2}


def _minutes_ago(ts):
    try:
        t = datetime.fromisoformat(ts)
    except Exception:
        return None
    return int((datetime.utcnow() - t).total_seconds() // 60)


def get_alerts():
    alerts = []

    def add(key, sev, title, detail, box_id=None):
        alerts.append({'key': key, 'severity': sev, 'title': title,
                       'detail': detail, 'box_id': box_id})

    game_on = get_setting('game_status', 'stopped') == 'active'
    try:
        hb = int(get_setting('heartbeat_sec', 30))
    except (TypeError, ValueError):
        hb = 30
    boxes = [b for b in get_all_boxes(offline_after_sec=max(90, 3 * hb + 15))
             if b.get('active')]

    for b in boxes:
        name = b.get('name') or b['box_id']
        bid = b['box_id']

        if b.get('stolen'):
            add(f"stolen:{bid}", 'critical', f"{name} marked as stolen",
                "This box was reported stolen.", bid)

        if not b.get('last_heartbeat'):
            if game_on:
                add(f"never:{bid}", 'warning', f"{name} has never reported in",
                    "No heartbeat received yet. Is it switched on and in range?", bid)
            continue

        if not b.get('online'):
            mins = _minutes_ago(b['last_heartbeat'])
            ago = f"{mins} min ago" if mins is not None else "a while ago"
            add(f"offline:{bid}", 'critical' if game_on else 'warning',
                f"{name} is offline",
                f"Last heard from it {ago}. Check power, WiFi/LoRa range or the battery.", bid)
            continue

        bat = b.get('battery_pct')
        if bat is not None and bat < BATTERY_CRITICAL:
            add(f"battery:{bid}", 'critical', f"{name} battery very low ({bat}%)",
                "Swap or charge the batteries now.", bid)
        elif bat is not None and bat < BATTERY_WARN:
            add(f"battery:{bid}", 'warning', f"{name} battery low ({bat}%)",
                "Plan to swap or charge the batteries soon.", bid)

        wr = b.get('wifi_rssi')
        if wr is not None and wr < WIFI_WEAK_DBM and b.get('comms_mode') in ('w', 'WiFi', 'wifi'):
            add(f"signal:{bid}", 'warning', f"{name} has a weak WiFi signal ({wr} dBm)",
                "It may fall back to LoRa. Move the box or the access point closer.", bid)

    if game_on and boxes and not any(b.get('online') for b in boxes):
        add("no-boxes-online", 'critical', "No boxes are online",
            "A game is running but no box has reported in recently.")

    # Raspberry Pi health
    try:
        du = shutil.disk_usage('/')
        free_pct = du.free * 100 / du.total
        if free_pct < DISK_WARN_PCT:
            add("pi-disk", 'warning', f"Pi disk almost full ({free_pct:.0f}% free)",
                "Download a backup, then clean old data on the Maintenance page.")
    except Exception:
        pass
    try:
        with open('/sys/class/thermal/thermal_zone0/temp') as f:
            temp = int(f.read().strip()) / 1000.0
        if temp > TEMP_WARN_C:
            add("pi-temp", 'warning', f"Pi is hot ({temp:.0f} °C)",
                "Check ventilation and the case.")
    except Exception:
        pass

    alerts.sort(key=lambda a: (SEV_ORDER.get(a['severity'], 9), a['title']))
    return alerts
