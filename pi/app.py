# File version: 3
"""
CaptureBox — app.py
Complete Flask web application — all routes
"""
from flask import Flask, render_template, jsonify, request, redirect, url_for, flash, send_file
import json
import sqlite3
import hmac
import hashlib
from datetime import datetime, timezone
from cb_config import HMAC_SECRET, HEARTBEAT_SEC
from database import (
    init_db, get_db, get_setting, set_setting,
    get_factions, get_faction_player_counts, get_blocked_factions,
    get_all_boxes, get_box, upsert_box, mark_box_stolen,
    get_card, get_all_cards, register_card, reset_card, block_card,
    card_sync_chunk, norm_uid,
    get_faction_scores, get_player_leaderboard, get_box_usage_stats,
    get_recent_events, log_event, queue_command, ack_command,
    get_current_owner, end_ownership, start_ownership,
    update_box_heartbeat, update_card_seen, check_cooldown,
    trim_box_events, get_pending_commands,
    finish_active_game, clean_game_data, start_game, active_game_id, box_lost,
    get_games, get_game_details, remove_game, get_scoreboard_game,
    count_data, remove_all_cards, delete_game_history,
    get_box_cfg, set_box_cfg, clear_box_cfgs, all_box_cfg_keys
)
from alerts import get_alerts, note_refused, clear_refused, ago
from version import APP_VERSION
from discord_notify import notify_discord

app = Flask(__name__)
app.secret_key = 'capturebox-secret-change-me'

# =============================================================
#  HELPERS
# =============================================================
def game_status():
    return get_setting('game_status', 'stopped')

def verify_sig(data):
    """Verify HMAC signature on box packets (same scheme as LoRa)."""
    msg = (f"{data.get('b','')}{data.get('e','')}"
           f"{data.get('f','N')}{data.get('u','')}{data.get('seq',0)}")
    expected = hmac.new(HMAC_SECRET, msg.encode(), hashlib.sha256).hexdigest()[:8]
    return hmac.compare_digest(str(data.get('sig','')), expected)

def build_cfg_payload(box_id=None):
    """Compact settings payload pushed to boxes, with the box's own settings if given."""
    cfg = {
        'vol':      int(get_setting('volume_default',   20)),
        'sil_f':    int(get_setting('silent_from',      22)),
        'sil_u':    int(get_setting('silent_until',      8)),
        'bri_a':    int(get_setting('bri_active',       80)),
        'bri_i':    int(get_setting('bri_idle',         20)),
        'bri_s':    int(get_setting('bri_sleep',         5)),
        'dim_i':    int(get_setting('dim_idle_sec',    120)),
        'dim_s':    int(get_setting('dim_sleep_sec',   600)),
        'lora_pwr': int(get_setting('lora_tx_power',   14)),
        'hb':       int(get_setting('heartbeat_sec',   30)),
        'rssi_g':   int(get_setting('rssi_good',       -65)),
        'rssi_p':   int(get_setting('rssi_poor',       -80)),
        'wifi_m':   int(get_setting('wifi_mode',        0)),
        'game':     'on' if game_status() == 'active' else 'off',
    }
    if box_id:
        cfg.update(get_box_cfg(box_id))
    return cfg

WIFI_CMD_MAX = 4      # WIFI_CMD_Q in the firmware: a box drops anything beyond this

def take_wifi_commands(box_id):
    """Next pending commands for a check-in reply, in the format the firmware reads:
    {"b": box, "c": command, ...values}. Only what is really sent is acked."""
    out, cfg_sent = [], False
    for row in get_pending_commands(box_id) + get_pending_commands('ALL'):
        cmd = row['command']
        # The reply itself already tells the box whether the game runs, so an old
        # start/stop would only confuse it. Settings are sent once, up to date.
        if (cmd == 'goff' or (cmd == 'gon' and game_status() != 'active')
                or (cmd == 'cfg' and cfg_sent)):
            ack_command(row['id'])
            continue
        if len(out) >= WIFI_CMD_MAX:
            break
        if cmd == 'cfg':
            values = build_cfg_payload(box_id)
            values.pop('game')
            cfg_sent = True
        else:
            values = json.loads(row['payload'] or '{}')
        out.append({**values, 'b': box_id, 'c': cmd})
        ack_command(row['id'])
        if cmd == 'rbt':
            break                 # the box restarts: send the rest next time
    return out

@app.template_filter('lt')
def local_time(ts, fmt='%d %b %Y %H:%M:%S'):
    """The database keeps UTC; pages show the Pi's own time zone, with the date."""
    if not ts:
        return '—'
    return datetime.fromisoformat(ts).replace(tzinfo=timezone.utc).astimezone().strftime(fmt)

def box_texts(b):
    """Status and last check-in as text, for the page and for its live updates."""
    label = {'online':  '● Online',
             'missing': f"◐ No answer ({b['missed']} of 4)",
             'down':    '○ Down',
             'never':   '○ Never connected'}[b['status']]
    seen = 'Never'
    if b['last_heartbeat']:
        seen = f"{local_time(b['last_heartbeat'])} ({ago(b['seen_sec'])})"
    return {'box_id': b['box_id'], 'status': b['status'], 'label': label, 'seen': seen}

app.jinja_env.globals['box_texts'] = box_texts

@app.context_processor
def inject_globals():
    return {
        'game_status': game_status(),
        'current_game': get_scoreboard_game(),
        'app_version': APP_VERSION,
        'factions': get_factions(),
        'now': datetime.now().strftime('%d %b %H:%M:%S')
    }

# =============================================================
#  DASHBOARD
# =============================================================
@app.route('/')
def dashboard():
    return render_template('dashboard.html',
        scores=get_faction_scores(),
        boxes=get_all_boxes(),
        events=get_recent_events(30),
        players=get_faction_player_counts())

# =============================================================
#  LEADERBOARD
# =============================================================
@app.route('/leaderboard')
def leaderboard():
    return render_template('leaderboard.html', game=get_scoreboard_game(),
        scores=get_faction_scores(),
        players=get_player_leaderboard(),
        usage=get_box_usage_stats())

# =============================================================
#  BOX MANAGEMENT
# =============================================================
@app.route('/boxes')
def boxes():
    return render_template('boxes.html', boxes=get_all_boxes())

@app.route('/boxes/add', methods=['GET','POST'])
def box_add():
    if request.method == 'POST':
        box_id = request.form.get('box_id','').strip().upper()
        if not box_id:
            flash('Box ID is required','error')
            return redirect(url_for('box_add'))
        upsert_box(box_id,
            name=request.form.get('name','').strip(),
            location_desc=request.form.get('location_desc','').strip(),
            lat=request.form.get('lat') or None,
            lng=request.form.get('lng') or None,
            notes=request.form.get('notes','').strip())
        flash(f'Box {box_id} added','success')
        return redirect(url_for('boxes'))
    return render_template('box_form.html', box=None, title='Add Box')

@app.route('/boxes/<box_id>/edit', methods=['GET','POST'])
def box_edit(box_id):
    box = get_box(box_id)
    if not box:
        flash('Box not found','error')
        return redirect(url_for('boxes'))
    if request.method == 'POST':
        upsert_box(box_id,
            name=request.form.get('name','').strip(),
            location_desc=request.form.get('location_desc','').strip(),
            lat=request.form.get('lat') or None,
            lng=request.form.get('lng') or None,
            active=int(request.form.get('active',1)),
            notes=request.form.get('notes','').strip())
        flash(f'Box {box_id} updated','success')
        return redirect(url_for('boxes'))
    return render_template('box_form.html', box=box, title=f'Edit {box_id}')

@app.route('/boxes/<box_id>/command', methods=['POST'])
def box_command(box_id):
    cmd = request.form.get('command')
    targets = [b['box_id'] for b in get_all_boxes()] if box_id == 'ALL' else [box_id]
    for t in targets:
        if cmd == 'set_volume':
            values = {'vol': int(request.form.get('volume',20))}
            set_box_cfg(t, values)
            queue_command(t, 'cfg', values)
        elif cmd == 'set_brightness':
            values = {'bri_a': int(request.form.get('brightness',80))}
            set_box_cfg(t, values)
            queue_command(t, 'cfg', values)
        elif cmd == 'activate':
            upsert_box(t, active=1)
            queue_command(t, 'act')
        elif cmd == 'deactivate':
            upsert_box(t, active=0)
            queue_command(t, 'dact')
        elif cmd == 'reboot':
            queue_command(t, 'rbt')
        elif cmd == 'reset_ownership':
            end_ownership(t)
            log_event(t, None, None, 'admin_reset', 'Reset by admin')
            queue_command(t, 'rst')
            if game_status() != 'active':
                queue_command(t, 'dact')     # back to idle: no game is running
        elif cmd in ('mark_stolen', 'clear_stolen'):
            # Only registered on the Pi: the firmware has no command for it.
            mark_box_stolen(t, cmd == 'mark_stolen')
        else:
            flash(f'Unknown command "{cmd}"','error')
            return redirect(url_for('boxes'))
    if cmd in ('mark_stolen', 'clear_stolen'):
        flash(f'{box_id} updated','success')
    else:
        flash(f'Command "{cmd}" queued for {box_id}','success')
    return redirect(url_for('game_control' if box_id == 'ALL' else 'boxes'))

@app.route('/boxes/<box_id>/events')
def box_events(box_id):
    return render_template('box_events.html',
        box=get_box(box_id),
        events=get_recent_events(100, box_id=box_id))

# =============================================================
#  POWER MANAGEMENT
# =============================================================
@app.route('/boxes/<box_id>/power', methods=['POST'])
def box_power_settings(box_id):
    payload = {
        'bri_a':    int(request.form.get('bri_active',   80)),
        'bri_i':    int(request.form.get('bri_idle',     20)),
        'bri_s':    int(request.form.get('bri_sleep',      5)),
        'dim_i':    int(request.form.get('dim_idle_sec', 120)),
        'dim_s':    int(request.form.get('dim_sleep_sec',600)),
        'lora_pwr': int(request.form.get('lora_power',   14)),
        'hb':       int(request.form.get('heartbeat_sec', 30)),
        'wifi_m':   int(request.form.get('wifi_mode',      0)),
    }
    set_box_cfg(box_id, payload)
    queue_command(box_id, 'cfg', payload)
    flash(f'Power settings queued for {box_id}','success')
    return redirect(url_for('boxes'))

@app.route('/boxes/<box_id>/wifi_cred', methods=['POST'])
def box_wifi_credentials(box_id):
    ssid     = request.form.get('ssid','').strip()
    password = request.form.get('password','').strip()
    pi_ip    = request.form.get('pi_ip','').strip()
    if not ssid and not pi_ip:
        flash('Provide at least SSID or Pi IP','error')
        return redirect(url_for('boxes'))
    payload = {}
    if ssid:     payload['ssid'] = ssid
    if password: payload['pass'] = password
    if pi_ip:    payload['ip']   = pi_ip
    queue_command(box_id, 'wcred', payload)
    flash(f'WiFi credentials queued for {box_id} — sent via LoRa on next heartbeat','success')
    return redirect(url_for('boxes'))

@app.route('/boxes/<box_id>/wifi_mode', methods=['POST'])
def box_wifi_mode(box_id):
    mode = int(request.form.get('mode', 0))
    set_box_cfg(box_id, {'wifi_m': mode})
    queue_command(box_id, 'wmode', {'m': mode})
    labels = {0:'Auto',1:'WiFi forced',2:'LoRa forced'}
    flash(f'{box_id} → {labels.get(mode,"?")} mode queued','success')
    return redirect(url_for('boxes'))

@app.route('/boxes/broadcast_power', methods=['POST'])
def broadcast_power():
    payload = {
        'bri_a':    int(request.form.get('bri_active',   80)),
        'bri_i':    int(request.form.get('bri_idle',     20)),
        'bri_s':    int(request.form.get('bri_sleep',      5)),
        'dim_i':    int(request.form.get('dim_idle_sec', 120)),
        'dim_s':    int(request.form.get('dim_sleep_sec',600)),
        'lora_pwr': int(request.form.get('lora_power',   14)),
        'hb':       int(request.form.get('heartbeat_sec', 30)),
        'wifi_m':   int(request.form.get('wifi_mode',      0)),
        'vol':      int(request.form.get('volume',        20)),
    }
    clear_box_cfgs()
    queue_command('ALL','cfg',payload)
    for k,v in [('bri_active',payload['bri_a']),('bri_idle',payload['bri_i']),
                ('bri_sleep',payload['bri_s']),('dim_idle_sec',payload['dim_i']),
                ('dim_sleep_sec',payload['dim_s']),('lora_tx_power',payload['lora_pwr']),
                ('heartbeat_sec',payload['hb']),('wifi_mode',payload['wifi_m']),
                ('volume_default',payload['vol'])]:
        set_setting(k,str(v))
    flash('Power settings broadcast to all boxes','success')
    return redirect(url_for('settings'))

# =============================================================
#  CARD MANAGEMENT
# =============================================================
@app.route('/cards')
def cards():
    return render_template('cards.html',
        cards=get_all_cards(), factions=get_factions())

@app.route('/cards/register', methods=['POST'])
def card_register():
    uid     = request.form.get('uid','').strip()
    faction = request.form.get('faction_id')
    name    = request.form.get('player_name','').strip()
    if not uid or not faction:
        flash('UID and faction are required','error')
        return redirect(url_for('cards'))
    register_card(uid, int(faction), player_name=name or None, card_type='manual')
    flash(f'Card {uid} registered','success')
    return redirect(url_for('cards'))

@app.route('/cards/<uid>/reset', methods=['POST'])
def card_reset(uid):
    reset_card(uid)
    flash(f'Card {uid} reset','success')
    return redirect(url_for('cards'))

@app.route('/cards/<uid>/block', methods=['POST'])
def card_block(uid):
    block_card(uid, True)
    flash(f'Card {uid} blocked','warning')
    return redirect(url_for('cards'))

@app.route('/cards/<uid>/unblock', methods=['POST'])
def card_unblock(uid):
    block_card(uid, False)
    flash(f'Card {uid} unblocked','success')
    return redirect(url_for('cards'))

# =============================================================
#  NFC ADMIN
# =============================================================
@app.route('/nfc')
def nfc_admin():
    return render_template('nfc_admin.html', factions=get_factions())

_nfc_reader = None

def get_nfc_reader():
    global _nfc_reader
    if _nfc_reader is None:
        try:
            import RPi.GPIO as GPIO
            GPIO.setwarnings(False)
            import mfrc522
            _nfc_reader = mfrc522.SimpleMFRC522()
        except Exception as e:
            return None, str(e)
    return _nfc_reader, None

@app.route('/api/nfc/scan')
def api_nfc_scan():
    try:
        reader, err = get_nfc_reader()
        if err:
            return jsonify({'error': err}), 500
        uid, text = reader.read_no_block()
        if not uid:
            return jsonify({'uid': None})
        uid_str   = str(uid)
        card_type = 'ntag' if uid > 0xFFFFFFFFFF else 'mifare'
        card = get_card(uid_str)
        if card:
            faction = next((f for f in get_factions() if f['id']==card['faction_id']),None)
            return jsonify({
                'uid': uid_str, 'card_type': card_type, 'registered': True,
                'faction_id': card['faction_id'],
                'faction_name': faction['name'] if faction else '?',
                'color_hex': faction['color_hex'] if faction else '#888',
                'player_name': card['player_name'],
                'scan_count': card['scan_count'],
                'blocked': bool(card['blocked']),
            })
        return jsonify({'uid': uid_str, 'card_type': card_type, 'registered': False})
    except Exception as e:
        return jsonify({'error': str(e)}), 500

@app.route('/api/nfc/status')
def api_nfc_status():
    try:
        import mfrc522
        reader, err = get_nfc_reader()
        return jsonify({'available': err is None, 'error': err})
    except ImportError:
        return jsonify({'available': False, 'error': 'mfrc522 not installed'})

# =============================================================
#  GAME CONTROL
# =============================================================
@app.route('/game')
def game_control():
    with get_db() as con:
        scenarios = [dict(r) for r in
            con.execute("SELECT * FROM scenarios ORDER BY id").fetchall()]
    return render_template('game_control.html',
        scenarios=scenarios, games=get_games(), current_status=game_status())

@app.route('/game/start', methods=['POST'])
def game_start():
    scenario_id = int(request.form.get('scenario_id',1))
    game_name   = request.form.get('game_name',
                  f'Game {datetime.utcnow().strftime("%Y%m%d")}')
    if active_game_id():
        finish_active_game()            # e.g. a paused game: store its result first
    start_game(scenario_id, game_name)
    set_setting('game_status','active')
    cfg = build_cfg_payload()
    cfg['game'] = 'on'
    queue_command('ALL','cfg',cfg)
    queue_command('ALL','gon',{})
    notify_discord(f'🎮 Game started: **{game_name}**')
    flash('Game started!','success')
    return redirect(url_for('game_control'))

@app.route('/game/stop', methods=['POST'])
def game_stop():
    winner = finish_active_game() or 'Nobody'
    set_setting('game_status','stopped')
    notify_discord(f'🏁 Game ended! Winner: **{winner}**')
    flash(f'Game ended. Winner: {winner}. The result is stored in the game history.','warning')
    return redirect(url_for('game_control'))

@app.route('/game/clean', methods=['POST'])
def game_clean():
    try:
        r = clean_game_data(remove_cards=request.form.get('remove_cards') == '1')
    except ValueError as e:
        flash(str(e),'error')
        return redirect(url_for('game_control'))
    msg = f"Game data cleaned: {r['captures']} captures and {r['events']} events removed"
    if r['cards']:
        msg += f", {r['cards']} cards removed"
    flash(f"{msg}. Backup: {r['backup']}",'success')
    return redirect(url_for('game_control'))

@app.route('/games/<int:game_id>')
def game_detail(game_id):
    game = next((g for g in get_games() if g['id'] == game_id), None)
    if not game:
        flash('Game not found','error')
        return redirect(url_for('game_control'))
    players, periods = get_game_details(game_id)
    return render_template('game_detail.html', game=game, players=players, periods=periods,
                           scores=get_faction_scores(game_id))

@app.route('/games/<int:game_id>/remove', methods=['POST'])
def game_remove(game_id):
    what = request.form.get('what')
    if what not in ('details', 'all'):
        flash('Choose what to remove','error')
        return redirect(url_for('game_control'))
    try:
        name, backup = remove_game(game_id, keep_result=(what == 'details'))
    except ValueError as e:
        flash(str(e),'error')
        return redirect(url_for('game_control'))
    text = 'Details removed, result kept' if what == 'details' else 'Game and result removed'
    flash(f'{name}: {text}. Backup: {backup}','success')
    return redirect(url_for('game_control'))

@app.route('/game/pause', methods=['POST'])
def game_pause():
    set_setting('game_status','paused')
    queue_command('ALL','gpause',{})
    flash('Game paused','warning')
    return redirect(url_for('game_control'))

# =============================================================
#  MAINTENANCE — clean up between games
# =============================================================
def _confirmed():
    return request.form.get('confirm','').strip().upper() == 'DELETE'

@app.route('/maintenance')
def maintenance():
    return render_template('maintenance.html', counts=count_data(),
                           game_running=(game_status() != 'stopped'))

@app.route('/maintenance/<action>', methods=['POST'])
def maintenance_action(action):
    if action not in ('cards','activity','games','new_game'):
        return redirect(url_for('maintenance'))
    if not _confirmed():
        flash('Type DELETE in the box to confirm.','error')
        return redirect(url_for('maintenance'))
    try:                                  # refused while a game is running or paused
        if action == 'cards':
            n, backup = remove_all_cards()
            msg = f'{n} cards removed. Boxes forget them within a heartbeat or two'
        elif action == 'games':
            n, backup = delete_game_history()
            msg = f'{n} games deleted, with their results and details'
        else:
            r = clean_game_data(remove_cards=(action == 'new_game'))
            backup = r['backup']
            msg = f"{r['captures']} captures and {r['events']} events removed"
            if action == 'new_game':
                msg += f", {r['cards']} cards removed"
            msg += '. Stored results were kept'
    except ValueError as e:
        flash(str(e),'error')
        return redirect(url_for('maintenance'))
    flash(f'{msg}. Backup: {backup}','success')
    return redirect(url_for('maintenance'))

@app.route('/maintenance/backup')
def maintenance_backup():
    import io
    from database import DB_PATH
    src, mem = sqlite3.connect(DB_PATH), sqlite3.connect(':memory:')
    try:
        src.backup(mem)
        data = mem.serialize()
    finally:
        src.close(); mem.close()
    stamp = datetime.utcnow().strftime('%Y%m%d-%H%M%S')
    return send_file(io.BytesIO(data), as_attachment=True, mimetype='application/octet-stream',
                     download_name=f'capturebox-backup-{stamp}.db')

@app.route('/api/v1/alerts')
def api_alerts():
    return jsonify({'alerts': get_alerts(),
                    'boxes': [box_texts(b) for b in get_all_boxes()],
                    'time': datetime.utcnow().strftime('%H:%M:%S')})

# =============================================================
#  SETTINGS
# =============================================================
@app.route('/settings', methods=['GET','POST'])
def settings():
    if request.method == 'POST':
        for key in ['volume_default','silent_from','silent_until',
                    'bri_active','bri_idle','bri_sleep',
                    'dim_idle_sec','dim_sleep_sec',
                    'lora_tx_power','heartbeat_sec',
                    'rssi_good','rssi_poor','wifi_mode',
                    'discord_enabled','discord_webhook','discord_events']:
            val = request.form.get(key)
            if val is not None:
                set_setting(key, val)
        clear_box_cfgs()
        queue_command('ALL','cfg',build_cfg_payload())
        flash('Settings saved and pushed to boxes','success')
        return redirect(url_for('settings'))

    s = {k: get_setting(k, d) for k,d in [
        ('volume_default','20'),('silent_from','22'),('silent_until','8'),
        ('bri_active','80'),('bri_idle','20'),('bri_sleep','5'),
        ('dim_idle_sec','120'),('dim_sleep_sec','600'),
        ('lora_tx_power','14'),('heartbeat_sec','30'),
        ('rssi_good','-65'),('rssi_poor','-80'),('wifi_mode','0'),
        ('discord_enabled','0'),('discord_webhook',''),
        ('discord_events','capture,lost,game_start,game_end'),
    ]}
    return render_template('settings.html', s=s)

# =============================================================
#  USAGE REPORT
# =============================================================
@app.route('/usage')
def usage():
    return render_template('usage.html',
        stats=get_box_usage_stats(),
        events=get_recent_events(200))

# =============================================================
#  REST API (for boxes)
# =============================================================
@app.route('/api/v1/checkin', methods=['POST'])
def api_checkin():
    data       = request.get_json(force=True)
    box_id     = data.get('b') or data.get('box')
    card_uid   = data.get('u') or data.get('uid','')
    f_letter   = data.get('f','N')
    event_type = data.get('e') or data.get('event','scan')
    rssi       = data.get('rssi')
    battery    = data.get('bat') or data.get('battery')
    comms_mode = 'w'          # this message came in over WiFi
    wifi_rssi  = data.get('wr')

    if not box_id:
        return jsonify({'error':'missing box'}),400

    if not verify_sig(data):
        note_refused(box_id, request.remote_addr)
        return jsonify({'error':'bad signature'}), 403
    clear_refused(box_id)

    if not get_box(box_id):
        upsert_box(box_id)

    # Map faction letter to ID
    faction_map = {'B':1,'R':2,'Y':3,'G':4,'N':0}
    faction_id  = faction_map.get(str(f_letter).upper(), 0)

    update_box_heartbeat(box_id,
        battery_pct=battery, rssi=rssi, firmware_ver=data.get('fw') or None,
        comms_mode=comms_mode, wifi_rssi=wifi_rssi)

    response = {
        'status': 'ok',
        'game':   game_status(),
        'blk':    [['B','R','Y','G'][i-1] for i in get_blocked_factions()],
        'cfg':    build_cfg_payload(box_id),
    }

    # Card table sync: the box reports the card revision it knows (cv);
    # we send what changed since then (a few cards per reply).
    chunk = card_sync_chunk(data.get('cv'), 10)
    if chunk:
        response['cs'] = chunk

    # Card lookup: the box asks which team a card belongs to.
    # cf: 0 = unknown card, 1-4 = faction, 9 = blocked
    if event_type == 'qry':
        qcard = get_card(card_uid)
        response['cf'] = 0 if not qcard else (9 if qcard['blocked'] else (qcard['faction_id'] or 0))
        return jsonify(response)

    # The box became neutral (time ran out), or reports the old owner after a takeover.
    # f is the team that lost the box, whoever's card is in the message.
    if event_type == 'lst':
        if box_lost(box_id, faction_id):
            log_event(box_id, faction_id, card_uid or None, 'lost', 'decay expired', rssi=rssi)
            trim_box_events(box_id)
        return jsonify(response)

    if event_type in ('hb','heartbeat') or not card_uid:
        # Send any pending commands
        # (not while more cards follow: the box then checks in again at once,
        # before it has handled its commands)
        if not (chunk and chunk.get('mc')):
            response['commands'] = take_wifi_commands(box_id)
        return jsonify(response)

    if event_type in ('unk','bnk','unknown','bankcard'):
        log_event(box_id, None, card_uid, event_type, rssi=rssi)
        return jsonify(response)

    card = get_card(card_uid)
    if not card:
        response['action'] = 'unknown_card'
        response['cf'] = 0
        return jsonify(response)
    # The Pi's card table decides the team, not what the box says.
    if card['faction_id']:
        faction_id = card['faction_id']

    if card['blocked']:
        response['action'] = 'blocked'
        log_event(box_id, None, card_uid, 'blocked_card', rssi=rssi)
        return jsonify(response)

    if not active_game_id():
        response['action'] = 'no_game'
        return jsonify(response)

    update_card_seen(card_uid, box_id)

    # A capture ('cap') has already happened on the box, so it always counts:
    # otherwise the Pi keeps counting time for the wrong team.
    cooldown_min = int(get_setting('cooldown_minutes',10))
    if event_type != 'cap' and check_cooldown(box_id, card_uid, cooldown_min):
        log_event(box_id, faction_id, card_uid, 'rescan', rssi=rssi)
        trim_box_events(box_id)
        response['action'] = 'rescan_penalty'
        return jsonify(response)

    current_faction, _ = get_current_owner(box_id)
    if current_faction != faction_id:
        if current_faction:
            end_ownership(box_id)
            log_event(box_id, current_faction, card_uid, 'lost',
                      f'→ faction {faction_id}', rssi=rssi)
            notify_discord(
                f'📦 Box **{box_id}** → faction {faction_id}',
                event='capture')
        start_ownership(box_id, faction_id, card_uid)
        log_event(box_id, faction_id, card_uid, 'capture', rssi=rssi)
        trim_box_events(box_id)
        response['action'] = 'captured'
    else:
        log_event(box_id, faction_id, card_uid, 'rescan', rssi=rssi)
        trim_box_events(box_id)
        response['action'] = 'already_owned'

    return jsonify(response)

@app.route('/api/v1/register_card', methods=['POST'])
def api_register_card():
    data    = request.get_json(force=True)
    uid     = data.get('u') or data.get('uid')
    faction = data.get('f') or data.get('faction_id')
    box_id  = data.get('b') or data.get('box')
    if not verify_sig(data):
        return jsonify({'error':'bad signature'}), 403
    if not uid or not faction:
        return jsonify({'error':'missing uid or faction'}),400
    # Convert letter to ID if needed
    if isinstance(faction, str) and not faction.isdigit():
        faction = {'B':1,'R':2,'Y':3,'G':4}.get(faction.upper(), 0)
    register_card(uid, int(faction), registered_box=box_id, card_type='ntag')
    log_event(box_id, faction, uid, 'card_registered')
    return jsonify({'status':'ok','uid':uid,'faction_id':faction})

@app.route('/api/v1/status')
def api_status():
    # Boxes poll this without saying who they are: leave out what differs per box.
    own = all_box_cfg_keys()
    return jsonify({
        'version': APP_VERSION,
        'game':   game_status(),
        'scores': get_faction_scores(),
        'boxes':  get_all_boxes(),
        'blk':    [['B','R','Y','G'][i-1] for i in get_blocked_factions()],
        'cfg':    {k: v for k, v in build_cfg_payload().items() if k not in own},
    })

@app.route('/api/v1/boxes/<box_id>/commands')
def api_box_commands(box_id):
    cmds = get_pending_commands(box_id) + get_pending_commands('ALL')
    with get_db() as con:
        for c in cmds:
            con.execute("""
                UPDATE commands SET status='sent', sent_at=datetime('now')
                WHERE id=?
            """, (c['id'],))
    return jsonify({'commands': [dict(c) for c in cmds]})

# ---------------------------------------------------------------
#  PUBLIC READ-ONLY SCOREBOARD (safe to expose; see docs/public_deployment.md)
# ---------------------------------------------------------------
@app.route('/public')
def public_leaderboard_page():
    return render_template('public_leaderboard.html')


@app.route('/api/v1/public_leaderboard')
def api_public_leaderboard():
    safe_scores = [{
        'name': s['name'],
        'color_hex': s['color_hex'],
        'minutes_owned': s['minutes_owned'],
    } for s in get_faction_scores()]
    cg = get_scoreboard_game()
    return jsonify({'scores': safe_scores, 'game': game_status(),
                    'game_name': cg['name'] if cg else None})


if __name__ == '__main__':
    init_db()
    try:
        from waitress import serve
        print("Serving with waitress on :5000")
        serve(app, host='0.0.0.0', port=5000, threads=8)
    except ImportError:
        print("waitress not installed — falling back to Flask dev server")
        print("Install with: pip install waitress")
        app.run(host='0.0.0.0', port=5000, debug=False)
