# File version: 2
"""
CaptureBox — alerts.py
Works out what needs attention (low battery, box offline, weak signal,
stolen box, Pi disk / temperature). Used by the banner and pop-ups on
every dashboard page.
"""
import os
import shutil
import time

from database import get_all_boxes, get_setting

# Thresholds (change here if you like)
BATTERY_WARN     = 20      # %
BATTERY_CRITICAL = 10      # %
WIFI_WEAK_DBM    = -85
DISK_WARN_PCT    = 10      # free space %
TEMP_WARN_C      = 75

SEV_ORDER = {'critical': 0, 'warning': 1, 'info': 2}


# Boxes whose messages are refused because their secret code is wrong: {box_id: (time, ip)}
_refused = {}
REFUSED_SHOW_SEC = 300


def note_refused(box_id, ip):
    if len(_refused) < 50 or box_id in _refused:
        _refused[str(box_id)[:20]] = (time.time(), ip)


def clear_refused(box_id):
    _refused.pop(str(box_id)[:20], None)


def ago(sec):
    """45 -> '45 s ago', 7200 -> '2 h ago', 604800 -> '7 days ago'"""
    if sec < 60:
        return f"{sec} s ago"
    if sec < 3600:
        return f"{sec // 60} min ago"
    if sec < 86400:
        return f"{sec // 3600} h ago"
    days = sec // 86400
    return f"{days} day{'s' if days != 1 else ''} ago"


def get_alerts():
    alerts = []

    def add(key, sev, title, detail, box_id=None):
        alerts.append({'key': key, 'severity': sev, 'title': title,
                       'detail': detail, 'box_id': box_id})

    game_on = get_setting('game_status', 'stopped') == 'active'
    boxes = [b for b in get_all_boxes() if b.get('active')]

    for bid, (when, ip) in list(_refused.items()):
        if time.time() - when > REFUSED_SHOW_SEC:
            _refused.pop(bid, None)
            continue
        add(f"refused:{bid}", 'critical', f"{bid} is refused: wrong secret code",
            f"A box at {ip} calls itself {bid}, but its HMAC_SECRET (config.h) is not the "
            "one in cb_config.py on the Pi. Correct it and upload the firmware again.", bid)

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

        if b['status'] == 'down':
            add(f"offline:{bid}", 'critical' if game_on else 'warning',
                f"{name} is down",
                f"Missed {b['missed']} check-ins in a row, last heard from {ago(b['seen_sec'])}. "
                "Check power, WiFi/LoRa range or the battery.", bid)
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
