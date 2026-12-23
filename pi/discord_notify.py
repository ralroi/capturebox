# File version: 1
"""CaptureBox — Discord Notifications (optional, non-blocking)"""
import requests, logging, threading
from database import get_setting
log = logging.getLogger(__name__)

def _send(webhook, message):
    try:
        requests.post(webhook, json={'content': message}, timeout=5)
    except Exception as e:
        log.warning(f'Discord notify failed: {e}')

def notify_discord(message: str, event: str = 'general'):
    """Send Discord notification in a background thread so a slow
    webhook never delays a box checkin or game action."""
    if get_setting('discord_enabled','0') != '1': return
    allowed = get_setting('discord_events','capture,lost,game_start,game_end')
    if event != 'general' and event not in allowed.split(','): return
    webhook = get_setting('discord_webhook','')
    if not webhook: return
    threading.Thread(target=_send, args=(webhook, message), daemon=True).start()
