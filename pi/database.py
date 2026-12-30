# File version: 3
"""
CaptureBox — database.py
Complete database layer with all v3 additions
"""
import sqlite3
import json
import os
import re
from datetime import datetime
from contextlib import contextmanager

DB_PATH = '/home/pi_game/capturebox/capturebox.db'

@contextmanager
def get_db():
    con = sqlite3.connect(DB_PATH, detect_types=sqlite3.PARSE_DECLTYPES)
    con.row_factory = sqlite3.Row
    con.execute("PRAGMA journal_mode=WAL")
    con.execute("PRAGMA foreign_keys=ON")
    try:
        yield con
        con.commit()
    except Exception:
        con.rollback()
        raise
    finally:
        con.close()

# =============================================================
#  SCHEMA
# =============================================================
def init_db():
    with get_db() as con:

        con.execute("""
            CREATE TABLE IF NOT EXISTS factions (
                id          INTEGER PRIMARY KEY,
                name        TEXT NOT NULL,
                color_hex   TEXT NOT NULL,
                color_name  TEXT NOT NULL,
                max_players INTEGER DEFAULT 0
            )
        """)

        con.execute("""
            CREATE TABLE IF NOT EXISTS boxes (
                box_id          TEXT PRIMARY KEY,
                name            TEXT,
                location_desc   TEXT,
                lat             REAL,
                lng             REAL,
                active          INTEGER DEFAULT 1,
                stolen          INTEGER DEFAULT 0,
                battery_pct     INTEGER,
                last_heartbeat  TEXT,
                firmware_ver    TEXT,
                rssi            INTEGER,
                wifi_rssi       INTEGER,
                comms_mode      TEXT DEFAULT 'unknown',
                notes           TEXT,
                created_at      TEXT DEFAULT (datetime('now'))
            )
        """)

        con.execute("""
            CREATE TABLE IF NOT EXISTS cards (
                uid             TEXT PRIMARY KEY,
                faction_id      INTEGER REFERENCES factions(id),
                player_name     TEXT,
                blocked         INTEGER DEFAULT 0,
                registered_at   TEXT DEFAULT (datetime('now')),
                registered_box  TEXT REFERENCES boxes(box_id),
                last_seen_at    TEXT,
                last_seen_box   TEXT REFERENCES boxes(box_id),
                scan_count      INTEGER DEFAULT 0,
                card_type       TEXT DEFAULT 'ntag'
            )
        """)

        con.execute("""
            CREATE TABLE IF NOT EXISTS ownership (
                id          INTEGER PRIMARY KEY AUTOINCREMENT,
                box_id      TEXT REFERENCES boxes(box_id),
                faction_id  INTEGER REFERENCES factions(id),
                started_at  TEXT DEFAULT (datetime('now')),
                ended_at    TEXT
            )
        """)

        con.execute("""
            CREATE TABLE IF NOT EXISTS events (
                id          INTEGER PRIMARY KEY AUTOINCREMENT,
                timestamp   TEXT DEFAULT (datetime('now')),
                box_id      TEXT REFERENCES boxes(box_id),
                faction_id  INTEGER,
                card_uid    TEXT,
                event_type  TEXT,
                detail      TEXT,
                rssi        INTEGER
            )
        """)

        con.execute("""
            CREATE TABLE IF NOT EXISTS scenarios (
                id                   INTEGER PRIMARY KEY AUTOINCREMENT,
                name                 TEXT NOT NULL,
                description          TEXT,
                capture_hold_seconds INTEGER DEFAULT 30,
                green_instant        INTEGER DEFAULT 1,
                cooldown_minutes     INTEGER DEFAULT 10,
                decay_seconds        INTEGER DEFAULT 1800,
                max_per_faction      INTEGER DEFAULT 0,
                game_duration_hours  INTEGER DEFAULT 72,
                rescan_penalty       INTEGER DEFAULT 1,
                king_box_id          TEXT,
                king_multiplier      INTEGER DEFAULT 5,
                alliance_mode        INTEGER DEFAULT 0,
                active               INTEGER DEFAULT 0,
                created_at           TEXT DEFAULT (datetime('now'))
            )
        """)

        con.execute("""
            CREATE TABLE IF NOT EXISTS games (
                id              INTEGER PRIMARY KEY AUTOINCREMENT,
                scenario_id     INTEGER REFERENCES scenarios(id),
                name            TEXT,
                started_at      TEXT,
                ended_at        TEXT,
                status          TEXT DEFAULT 'pending',
                winner_faction  INTEGER,
                notes           TEXT
            )
        """)

        con.execute("""
            CREATE TABLE IF NOT EXISTS commands (
                id          INTEGER PRIMARY KEY AUTOINCREMENT,
                box_id      TEXT,
                command     TEXT,
                payload     TEXT,
                status      TEXT DEFAULT 'pending',
                created_at  TEXT DEFAULT (datetime('now')),
                sent_at     TEXT,
                acked_at    TEXT
            )
        """)

        con.execute("""
            CREATE TABLE IF NOT EXISTS settings (
                key     TEXT PRIMARY KEY,
                value   TEXT
            )
        """)

        # Seed factions
        con.execute("""
            INSERT OR IGNORE INTO factions (id, name, color_hex, color_name) VALUES
            (1, 'The Foundation', '#2980b9', 'Blue'),
            (2, 'The Opposition', '#e74c3c', 'Red'),
            (3, 'Aliens',         '#f1c40f', 'Yellow'),
            (4, 'Rebellion',      '#27ae60', 'Green')
        """)

        # Seed scenarios
        scenarios = [
            (1, 'Classic',        'Standard game. Hold to capture, decay keeps teams moving.',         30, 1800, 10,  0, 72, 1),
            (2, 'Blitz',          'Fast 1-hour game. Short holds, no decay, no cooldown.',             10,    0,  0,  0,  1, 0),
            (3, 'Siege',          'Defenders start owning all boxes. Attackers must flip them.',        45, 3600, 15,  0,  4, 0),
            (4, 'King of Hill',   'One central box scores 5x. Set king box in Pi settings.',           30, 1800,  5,  0, 24, 0),
            (5, 'Decay',          'Boxes decay fast. Players must keep visiting their boxes.',          20,  600,  0,  0, 12, 0),
            (6, 'Sabotage',       'Green instant capture vs all others.',                              40, 2400, 10,  0,  8, 0),
            (7, 'Alliance',       'Blue+Green vs Red+Yellow. Pi combines faction scores.',             30, 1800, 10,  0, 24, 0),
            (8, 'Blackout',       'No live dashboard during game. Scores revealed at the end.',        30, 1800, 10,  0, 72, 0),
        ]
        for s in scenarios:
            con.execute("""
                INSERT OR IGNORE INTO scenarios
                (id,name,description,capture_hold_seconds,decay_seconds,
                 cooldown_minutes,alliance_mode,game_duration_hours,active)
                VALUES (?,?,?,?,?,?,?,?,?)
            """, s)

        # Seed settings
        defaults = [
            ('volume_default',  '20'),
            ('silent_from',     '22'),
            ('silent_until',    '8'),
            ('bri_active',      '80'),
            ('bri_idle',        '20'),
            ('bri_sleep',       '5'),
            ('dim_idle_sec',    '120'),
            ('dim_sleep_sec',   '600'),
            ('lora_tx_power',   '14'),
            ('heartbeat_sec',   '30'),
            ('rssi_good',       '-65'),
            ('rssi_poor',       '-80'),
            ('wifi_mode',       '0'),
            ('discord_enabled', '0'),
            ('discord_webhook', ''),
            ('discord_events',  'capture,lost,game_start,game_end'),
            ('game_status',     'stopped'),
            ('cooldown_minutes','10'),
        ]
        for k, v in defaults:
            con.execute("INSERT OR IGNORE INTO settings (key,value) VALUES (?,?)", (k, v))

        # Indexes
        # Card change log: every register / change / reset / block gets a new
        # revision number. Boxes remember the last revision they know (cv) and
        # the Pi sends them what changed since then (works over WiFi and LoRa).
        con.execute("""
            CREATE TABLE IF NOT EXISTS card_changes (
                rev  INTEGER PRIMARY KEY AUTOINCREMENT,
                uid  TEXT NOT NULL,
                f    INTEGER NOT NULL
            )
        """)
        con.execute("CREATE INDEX IF NOT EXISTS idx_cc_uid ON card_changes(uid)")
        if con.execute("SELECT COUNT(*) FROM card_changes").fetchone()[0] == 0:
            for r in con.execute("SELECT uid,faction_id,blocked FROM cards").fetchall():
                if _is_hex_uid(r['uid']):
                    con.execute("INSERT INTO card_changes (uid,f) VALUES (?,?)",
                                (r['uid'], 9 if r['blocked'] else (r['faction_id'] or 0)))
        # Everything a game produces carries its game_id, so games stay apart and
        # can be removed one by one. games.stats holds the stored result (JSON).
        for table, col in (('ownership', 'game_id INTEGER'), ('events', 'game_id INTEGER'),
                           ('games', 'stats TEXT')):
            have = [r['name'] for r in con.execute(f"PRAGMA table_info({table})")]
            if col.split()[0] not in have:
                try:
                    con.execute(f"ALTER TABLE {table} ADD COLUMN {col}")
                except sqlite3.OperationalError as e:
                    if 'duplicate column' not in str(e):   # the other service was first
                        raise
        con.execute("""
            CREATE TABLE IF NOT EXISTS game_cards (
                game_id     INTEGER NOT NULL,
                uid         TEXT NOT NULL,
                player_name TEXT,
                faction_id  INTEGER,
                scans       INTEGER DEFAULT 0,
                captures    INTEGER DEFAULT 0,
                PRIMARY KEY (game_id, uid)
            )
        """)
        con.execute("CREATE INDEX IF NOT EXISTS idx_own_game    ON ownership(game_id)")
        con.execute("CREATE INDEX IF NOT EXISTS idx_events_game ON events(game_id)")
        con.execute("CREATE INDEX IF NOT EXISTS idx_events_box  ON events(box_id)")
        con.execute("CREATE INDEX IF NOT EXISTS idx_events_card ON events(card_uid)")
        con.execute("CREATE INDEX IF NOT EXISTS idx_events_time ON events(timestamp)")
        con.execute("CREATE INDEX IF NOT EXISTS idx_own_box     ON ownership(box_id)")

    print("✓ Database initialised at", DB_PATH)

# =============================================================
#  SETTINGS
# =============================================================
def get_setting(key, default=None):
    with get_db() as con:
        row = con.execute("SELECT value FROM settings WHERE key=?", (key,)).fetchone()
        return row['value'] if row else default

def set_setting(key, value):
    with get_db() as con:
        con.execute("INSERT OR REPLACE INTO settings (key,value) VALUES (?,?)", (key, str(value)))

# Settings that differ for one box (volume, brightness, ...), using the short
# names of the cfg packet. Settings sent to all boxes replace them.
def get_box_cfg(box_id):
    return json.loads(get_setting(f'box_cfg:{box_id}') or '{}')

def set_box_cfg(box_id, values):
    set_setting(f'box_cfg:{box_id}', json.dumps({**get_box_cfg(box_id), **values}))

def clear_box_cfgs():
    with get_db() as con:
        con.execute("DELETE FROM settings WHERE key LIKE 'box_cfg:%'")

def all_box_cfg_keys():
    with get_db() as con:
        rows = con.execute("SELECT value FROM settings WHERE key LIKE 'box_cfg:%'").fetchall()
    return {k for r in rows for k in json.loads(r['value'])}

# =============================================================
#  FACTIONS
# =============================================================
def get_factions():
    with get_db() as con:
        return [dict(r) for r in con.execute("SELECT * FROM factions ORDER BY id").fetchall()]

def get_faction_player_counts():
    with get_db() as con:
        rows = con.execute("""
            SELECT f.id, f.name, f.color_hex, f.color_name, f.max_players,
                   COUNT(c.uid) as player_count
            FROM factions f
            LEFT JOIN cards c ON c.faction_id=f.id AND c.blocked=0
            GROUP BY f.id
        """).fetchall()
        return [dict(r) for r in rows]

def get_blocked_factions():
    rows = get_faction_player_counts()
    return [r['id'] for r in rows if r['max_players']>0 and r['player_count']>=r['max_players']]

# =============================================================
#  BOXES
# =============================================================
# A box checks in every heartbeat_sec seconds. After this many missed check-ins it is down.
MISSED_FOR_DOWN = 4
CHECKIN_SLACK   = 5       # seconds a check-in may be late

def _add_status(box, con):
    """status: 'online', 'missing' (1-3 check-ins missed), 'down' (4 or more) or
    'never'. Worked out on every request, so a box that checks in again is online at once."""
    row = con.execute("SELECT value FROM settings WHERE key='heartbeat_sec'").fetchone()
    own = con.execute("SELECT value FROM settings WHERE key=?",
                      (f"box_cfg:{box['box_id']}",)).fetchone()
    every = (json.loads(own['value']).get('hb') if own else None) or (row and row['value']) or 30
    age = con.execute("SELECT (julianday('now')-julianday(?))*86400",
                      (box['last_heartbeat'],)).fetchone()[0]
    box['seen_sec'] = None if age is None else max(0, int(age))
    if age is None:
        box['missed'], box['status'] = 0, 'never'
    else:
        box['missed'] = int(max(0, age - CHECKIN_SLACK) // max(5, int(every)))
        box['status'] = ('online' if not box['missed'] else
                         'missing' if box['missed'] < MISSED_FOR_DOWN else 'down')
    box['online'] = int(box['status'] in ('online', 'missing'))
    return box

def get_all_boxes():
    with get_db() as con:
        rows = con.execute("""
            SELECT b.*, o.faction_id as current_faction,
                   o.started_at as owned_since,
                   f.color_hex, f.color_name, f.name as faction_name
            FROM boxes b
            LEFT JOIN ownership o ON b.box_id=o.box_id AND o.ended_at IS NULL
            LEFT JOIN factions f ON o.faction_id=f.id
            WHERE b.box_id!='ALL'
            ORDER BY b.name
        """).fetchall()
        return [_add_status(dict(r), con) for r in rows]

def get_box(box_id):
    with get_db() as con:
        row = con.execute("SELECT * FROM boxes WHERE box_id=?", (box_id,)).fetchone()
        return _add_status(dict(row), con) if row else None

def upsert_box(box_id, name=None, location_desc=None, lat=None,
               lng=None, active=None, notes=None):
    with get_db() as con:
        ex = con.execute("SELECT box_id FROM boxes WHERE box_id=?", (box_id,)).fetchone()
        if ex:
            fields, vals = [], []
            for col, val in [('name',name),('location_desc',location_desc),
                             ('lat',lat),('lng',lng),('active',active),('notes',notes)]:
                if val is not None:
                    fields.append(f"{col}=?"); vals.append(val)
            if fields:
                vals.append(box_id)
                con.execute(f"UPDATE boxes SET {','.join(fields)} WHERE box_id=?", vals)
        else:
            con.execute("""
                INSERT INTO boxes (box_id,name,location_desc,lat,lng,active,notes)
                VALUES (?,?,?,?,?,?,?)
            """, (box_id, name or box_id, location_desc, lat, lng,
                  1 if active is None else active, notes))

def update_box_heartbeat(box_id, battery_pct=None, rssi=None,
                         firmware_ver=None, comms_mode=None, wifi_rssi=None):
    with get_db() as con:
        con.execute("""
            UPDATE boxes SET last_heartbeat=datetime('now'),
            battery_pct  = COALESCE(?,battery_pct),
            rssi         = COALESCE(?,rssi),
            firmware_ver = COALESCE(?,firmware_ver),
            comms_mode   = COALESCE(?,comms_mode),
            wifi_rssi    = COALESCE(?,wifi_rssi)
            WHERE box_id=?
        """, (battery_pct, rssi, firmware_ver, comms_mode, wifi_rssi, box_id))

def mark_box_stolen(box_id, stolen=True):
    with get_db() as con:
        con.execute("UPDATE boxes SET stolen=? WHERE box_id=?", (1 if stolen else 0, box_id))

# =============================================================
#  CARDS
# =============================================================
# =============================================================
#  CARD IDs AND CHANGE LOG
# =============================================================
_HEX2 = re.compile(r'^[0-9A-F]{2}$')

def norm_uid(uid):
    """Canonical card ID: upper-case hex pairs joined by '-', e.g. 04-D4-C6-A8-8C-26-81.
    Accepts 04D4C6A88C2681, 04:d4:c6..., '04 D4 C6 ...'. Anything else is returned trimmed."""
    s = str(uid or '').strip().upper()
    parts = re.split(r'[\s:\-]+', s)
    if len(parts) > 1 and all(_HEX2.match(x) for x in parts):
        return '-'.join(parts)
    if len(parts) == 1 and re.fullmatch(r'[0-9A-F]{8,20}', s) and len(s) % 2 == 0:
        return '-'.join(s[i:i+2] for i in range(0, len(s), 2))
    return s

def _is_hex_uid(uid):
    return bool(re.fullmatch(r'([0-9A-F]{2}-)+[0-9A-F]{2}', str(uid or '')))

def _log_card_change(con, uid, f):
    if _is_hex_uid(uid):
        con.execute("INSERT INTO card_changes (uid,f) VALUES (?,?)", (uid, int(f)))

def card_version():
    with get_db() as con:
        return con.execute("SELECT COALESCE(MAX(rev),0) FROM card_changes").fetchone()[0]

def card_changes_since(rev, limit):
    """Latest state per card for everything that changed after `rev`, oldest change first."""
    with get_db() as con:
        rows = con.execute("""
            SELECT MAX(rev) AS mrev, uid, f FROM card_changes
            WHERE rev > ? GROUP BY uid ORDER BY mrev LIMIT ?
        """, (int(rev), int(limit))).fetchall()
        return [dict(r) for r in rows]

def card_sync_chunk(box_cv, limit):
    """What a box that knows card revision `box_cv` should receive next (or None)."""
    try:
        box_cv = int(box_cv)
    except (TypeError, ValueError):
        return None                      # old firmware / no info: nothing to send
    cur = card_version()
    if box_cv == cur:
        return None
    if box_cv > cur:                     # Pi database was reset: box must start over
        return {'r': 0, 'rs': 1, 'l': []}
    rows = card_changes_since(box_cv, limit + 1)
    more = len(rows) > limit
    rows = rows[:limit]
    if not rows:
        return None
    return {'r': rows[-1]['mrev'],
            'l': [[r['uid'].replace('-', ''), r['f']] for r in rows],
            'mc': 1 if more else 0}

def get_card(uid):
    uid = norm_uid(uid)
    with get_db() as con:
        row = con.execute("SELECT * FROM cards WHERE uid=?", (uid,)).fetchone()
        return dict(row) if row else None

def get_all_cards():
    with get_db() as con:
        rows = con.execute("""
            SELECT c.*, f.color_name, f.color_hex, f.name as faction_name
            FROM cards c
            LEFT JOIN factions f ON c.faction_id=f.id
            ORDER BY c.registered_at DESC
        """).fetchall()
        return [dict(r) for r in rows]

def register_card(uid, faction_id, player_name=None,
                  registered_box=None, card_type='ntag'):
    uid = norm_uid(uid)
    if registered_box:
        upsert_box(registered_box)      # a brand-new box may register a card before its first heartbeat
    with get_db() as con:
        old = con.execute("SELECT player_name, blocked FROM cards WHERE uid=?", (uid,)).fetchone()
        if old and player_name is None:
            player_name = old['player_name']
        con.execute("""
            INSERT OR REPLACE INTO cards
            (uid,faction_id,player_name,blocked,registered_box,card_type,registered_at)
            VALUES (?,?,?,?,?,?,datetime('now'))
        """, (uid, faction_id, player_name, old['blocked'] if old else 0,
              registered_box, card_type))
        blocked = old['blocked'] if old else 0
        _log_card_change(con, uid, 9 if blocked else faction_id)

def reset_card(uid):
    uid = norm_uid(uid)
    with get_db() as con:
        con.execute("DELETE FROM cards WHERE uid=?", (uid,))
        _log_card_change(con, uid, 0)

def block_card(uid, blocked=True):
    uid = norm_uid(uid)
    with get_db() as con:
        con.execute("UPDATE cards SET blocked=? WHERE uid=?", (1 if blocked else 0, uid))
        row = con.execute("SELECT faction_id FROM cards WHERE uid=?", (uid,)).fetchone()
        if row:
            _log_card_change(con, uid, 9 if blocked else (row['faction_id'] or 0))

def update_card_seen(uid, box_id):
    uid = norm_uid(uid)
    with get_db() as con:
        game = _active_game(con)
        if game:
            con.execute("""
                INSERT INTO game_cards (game_id,uid,player_name,faction_id,scans)
                SELECT ?,uid,player_name,faction_id,1 FROM cards WHERE uid=?
                ON CONFLICT(game_id,uid) DO UPDATE SET scans=scans+1,
                    player_name=excluded.player_name, faction_id=excluded.faction_id
            """, (game, uid))
        con.execute("""
            UPDATE cards SET last_seen_at=datetime('now'),
            last_seen_box=?, scan_count=scan_count+1 WHERE uid=?
        """, (box_id, uid))

# =============================================================
#  OWNERSHIP
# =============================================================
def get_current_owner(box_id):
    with get_db() as con:
        row = con.execute("""
            SELECT faction_id, started_at FROM ownership
            WHERE box_id=? AND ended_at IS NULL
            ORDER BY started_at DESC LIMIT 1
        """, (box_id,)).fetchone()
        return (row['faction_id'], row['started_at']) if row else (None, None)

def end_ownership(box_id):
    with get_db() as con:
        con.execute("""
            UPDATE ownership SET ended_at=datetime('now')
            WHERE box_id=? AND ended_at IS NULL
        """, (box_id,))

def start_ownership(box_id, faction_id, card_uid=None):
    with get_db() as con:
        game = _active_game(con)
        if not game:
            return                      # no game: nobody can own a box
        con.execute("INSERT INTO ownership (box_id,faction_id,game_id) VALUES (?,?,?)",
                    (box_id, faction_id, game))
        if card_uid:
            con.execute("UPDATE game_cards SET captures=captures+1 WHERE game_id=? AND uid=?",
                        (game, norm_uid(card_uid)))

def box_lost(box_id, faction_id):
    """The box reports that `faction_id` lost it. After a takeover the box reports the
    old owner as well; the new owner must then stay. Returns True if ownership ended."""
    cur, _ = get_current_owner(box_id)
    if not cur or cur != faction_id:
        return False
    end_ownership(box_id)
    return True

# =============================================================
#  EVENTS
# =============================================================
def log_event(box_id, faction_id, card_uid, event_type, detail=None, rssi=None):
    with get_db() as con:
        con.execute("""
            INSERT INTO events (box_id,faction_id,card_uid,event_type,detail,rssi,game_id)
            VALUES (?,?,?,?,?,?,?)
        """, (box_id, faction_id, card_uid, event_type, detail, rssi, _active_game(con)))

def get_recent_events(limit=50, box_id=None):
    with get_db() as con:
        if box_id:
            rows = con.execute("""
                SELECT e.*, f.color_hex, f.color_name, f.name as faction_name,
                       b.name as box_name, c.player_name
                FROM events e
                LEFT JOIN factions f ON e.faction_id=f.id
                LEFT JOIN boxes b ON e.box_id=b.box_id
                LEFT JOIN cards c ON e.card_uid=c.uid
                WHERE e.box_id=?
                ORDER BY e.timestamp DESC LIMIT ?
            """, (box_id, limit)).fetchall()
        else:
            rows = con.execute("""
                SELECT e.*, f.color_hex, f.color_name, f.name as faction_name,
                       b.name as box_name, c.player_name
                FROM events e
                LEFT JOIN factions f ON e.faction_id=f.id
                LEFT JOIN boxes b ON e.box_id=b.box_id
                LEFT JOIN cards c ON e.card_uid=c.uid
                ORDER BY e.timestamp DESC LIMIT ?
            """, (limit,)).fetchall()
        return [dict(r) for r in rows]

def trim_box_events(box_id, keep=2):
    """Keep only last N scan events per box and game to avoid DB bloat."""
    with get_db() as con:
        game = _active_game(con)
        con.execute("""
            DELETE FROM events WHERE box_id=? AND game_id IS ?
            AND event_type NOT IN ('heartbeat','admin_reset')
            AND id NOT IN (
                SELECT id FROM events WHERE box_id=? AND game_id IS ?
                AND event_type NOT IN ('heartbeat','admin_reset')
                ORDER BY timestamp DESC, id DESC LIMIT ?
            )
        """, (box_id, game, box_id, game, keep))

# =============================================================
#  SCORES & LEADERBOARD
# =============================================================
def get_scoreboard_game():
    """The game shown on dashboard and leaderboard: the running or last started one."""
    with get_db() as con:
        row = con.execute("""
            SELECT g.*, s.name AS scenario_name FROM games g
            LEFT JOIN scenarios s ON g.scenario_id=s.id
            WHERE g.id=(SELECT CAST(value AS INTEGER) FROM settings
                        WHERE key='scoreboard_game')
        """).fetchone()
        return dict(row) if row else None

def get_faction_scores(game_id=None):
    """Scores of one game, by default the one on the scoreboard. A finished game uses
    its stored result, so the scores stay after its details are removed."""
    if game_id is None:
        game = get_scoreboard_game()
    else:
        game = next((g for g in get_games() if g['id'] == game_id), None)
    if game and game['status'] != 'active' and game['stats']:
        stats = game['stats'] if isinstance(game['stats'], dict) else json.loads(game['stats'])
        colors = {f['id']: f['color_name'] for f in get_factions()}
        return [{'id': t['id'], 'name': t['name'], 'color_hex': t['color_hex'],
                 'color_name': colors.get(t['id'], ''), 'minutes_owned': t['minutes'],
                 'boxes_held': 0} for t in stats['teams']]
    with get_db() as con:
        rows = con.execute("""
            SELECT f.id, f.name, f.color_hex, f.color_name,
                   COALESCE(SUM(
                       (julianday(COALESCE(o.ended_at,datetime('now')))
                        - julianday(o.started_at)) * 1440
                   ),0) as minutes_owned,
                   COUNT(DISTINCT CASE WHEN o.ended_at IS NULL THEN o.box_id END) as boxes_held
            FROM factions f
            LEFT JOIN ownership o ON f.id=o.faction_id AND o.game_id=?
            GROUP BY f.id ORDER BY minutes_owned DESC
        """, (game['id'] if game else -1,)).fetchall()
        return [dict(r) for r in rows]

def get_player_leaderboard():
    game = get_scoreboard_game()
    with get_db() as con:
        rows = con.execute("""
            SELECT c.uid, c.player_name, c.faction_id,
                   COALESCE(g.scans,0) as scan_count,
                   f.color_hex, f.color_name, f.name as faction_name,
                   COALESCE(g.captures,0) as captures,
                   c.last_seen_at, c.last_seen_box
            FROM cards c
            LEFT JOIN factions f ON c.faction_id=f.id
            LEFT JOIN game_cards g ON g.uid=c.uid AND g.game_id=?
            ORDER BY captures DESC, scan_count DESC
        """, (game['id'] if game else -1,)).fetchall()
        return [dict(r) for r in rows]

def get_box_usage_stats():
    with get_db() as con:
        rows = con.execute("""
            SELECT b.box_id, b.name,
                   COUNT(e.id) as total_scans,
                   COUNT(DISTINCT e.card_uid) as unique_cards,
                   COUNT(DISTINCT CASE WHEN e.event_type='capture' THEN e.id END) as captures,
                   MAX(e.timestamp) as last_activity
            FROM boxes b
            LEFT JOIN events e ON b.box_id=e.box_id
            WHERE b.box_id!='ALL'
            GROUP BY b.box_id ORDER BY total_scans DESC
        """).fetchall()
        return [dict(r) for r in rows]

# =============================================================
#  COOLDOWN
# =============================================================
def check_cooldown(box_id, card_uid, minutes=10):
    with get_db() as con:
        row = con.execute("""
            SELECT timestamp FROM events
            WHERE box_id=? AND card_uid=? AND game_id IS ?
              AND event_type NOT IN ('card_registered','unknown','unk','bnk','fgn','blocked_card')
            ORDER BY timestamp DESC LIMIT 1
        """, (box_id, card_uid, _active_game(con))).fetchone()
        if not row: return False
        last = datetime.fromisoformat(row['timestamp'])
        return (datetime.utcnow()-last).total_seconds()/60 < minutes

# =============================================================
#  COMMANDS
# =============================================================
def queue_command(box_id, command, payload=None):
    """Queue a command. 'ALL' expands to one row per active box so
    every box receives it (fixes broadcast-reaches-one-box bug)."""
    payload_json = json.dumps(payload) if payload else None
    with get_db() as con:
        if box_id == 'ALL':
            boxes = [r['box_id'] for r in
                     con.execute("SELECT box_id FROM boxes WHERE active=1 AND box_id!='ALL'").fetchall()]
            if not boxes:
                # No boxes yet — keep one ALL row as fallback
                con.execute("INSERT INTO commands (box_id,command,payload) VALUES (?,?,?)",
                            ('ALL', command, payload_json))
            for b in boxes:
                con.execute("INSERT INTO commands (box_id,command,payload) VALUES (?,?,?)",
                            (b, command, payload_json))
        else:
            con.execute("INSERT INTO commands (box_id,command,payload) VALUES (?,?,?)",
                        (box_id, command, payload_json))

def get_pending_commands(box_id):
    with get_db() as con:
        rows = con.execute("""
            SELECT * FROM commands
            WHERE box_id=? AND status='pending'
            ORDER BY created_at, id
        """, (box_id,)).fetchall()
        return [dict(r) for r in rows]

def ack_command(cmd_id):
    with get_db() as con:
        con.execute("""
            UPDATE commands SET status='acked', acked_at=datetime('now')
            WHERE id=?
        """, (cmd_id,))

# =============================================================
#  GAME RESULT AND CLEAN-UP
# =============================================================
def _active_game(con):
    row = con.execute("SELECT id FROM games WHERE status='active' ORDER BY id DESC LIMIT 1").fetchone()
    return row['id'] if row else None

def active_game_id():
    with get_db() as con:
        return _active_game(con)

def start_game(scenario_id, name):
    with get_db() as con:
        cur = con.execute("""
            INSERT INTO games (scenario_id,name,started_at,status)
            VALUES (?,?,datetime('now'),'active')
        """, (scenario_id, name))
        con.execute("INSERT OR REPLACE INTO settings (key,value) VALUES ('scoreboard_game',?)",
                    (str(cur.lastrowid),))
        return cur.lastrowid

def _game_stats(con, game_id):
    """Result of a game: totals and, per team, time owned, captures and cards."""
    g = con.execute("""
        SELECT (julianday(ended_at)-julianday(started_at))*1440 AS minutes
        FROM games WHERE id=?""", (game_id,)).fetchone()
    teams = [dict(r) for r in con.execute("""
        SELECT f.id, f.name, f.color_hex,
               (SELECT COALESCE(SUM((julianday(o.ended_at)-julianday(o.started_at))*1440),0)
                  FROM ownership o WHERE o.game_id=:g AND o.faction_id=f.id) AS minutes,
               (SELECT COUNT(*) FROM ownership o
                 WHERE o.game_id=:g AND o.faction_id=f.id) AS captures,
               (SELECT COUNT(*) FROM game_cards c
                 WHERE c.game_id=:g AND c.faction_id=f.id) AS cards,
               (SELECT COUNT(*) FROM cards c WHERE c.faction_id=f.id) AS registered
        FROM factions f ORDER BY minutes DESC, f.id
    """, {'g': game_id}).fetchall()]
    return {
        'minutes':    g['minutes'],
        'boxes':      con.execute("SELECT COUNT(DISTINCT box_id) FROM ownership WHERE game_id=?",
                                  (game_id,)).fetchone()[0],
        'scans':      con.execute("SELECT COALESCE(SUM(scans),0) FROM game_cards WHERE game_id=?",
                                  (game_id,)).fetchone()[0],
        'captures':   sum(t['captures'] for t in teams),
        'cards':      sum(t['cards'] for t in teams),
        'registered': sum(t['registered'] for t in teams),
        'teams':      teams,
    }

def finish_active_game():
    """Close the running game: stop the clock on every box, store the result and
    make the boxes forget their owner. Returns the winner's name (or None)."""
    name = None
    with get_db() as con:
        con.execute("BEGIN IMMEDIATE")
        games = con.execute("SELECT id FROM games WHERE status='active' ORDER BY id").fetchall()
        con.execute("UPDATE ownership SET ended_at=datetime('now') WHERE ended_at IS NULL")
        for g in games:
            con.execute("UPDATE games SET ended_at=datetime('now'), status='finished' WHERE id=?",
                        (g['id'],))
            stats = _game_stats(con, g['id'])
            best = stats['teams'][0] if stats['teams'] else None
            if best and best['minutes'] <= 0:
                best = None
            name = best['name'] if best else None
            con.execute("UPDATE games SET winner_faction=?, stats=? WHERE id=?",
                        (best['id'] if best else None, json.dumps(stats), g['id']))
        con.execute("INSERT INTO commands (box_id,command) "
                    "SELECT box_id,'goff' FROM boxes WHERE active=1 AND box_id!='ALL'")
        for cmd in ('rst', 'dact'):         # forget the owner, then back to idle
            con.execute("INSERT INTO commands (box_id,command) "
                        "SELECT box_id,? FROM boxes WHERE box_id!='ALL'", (cmd,))
    return name

def get_games():
    with get_db() as con:
        rows = [dict(r) for r in con.execute("""
            SELECT g.*, s.name as scenario_name, f.name as winner_name,
                   (EXISTS(SELECT 1 FROM ownership  WHERE game_id=g.id) OR
                    EXISTS(SELECT 1 FROM events     WHERE game_id=g.id) OR
                    EXISTS(SELECT 1 FROM game_cards WHERE game_id=g.id)) as has_details
            FROM games g
            LEFT JOIN scenarios s ON g.scenario_id=s.id
            LEFT JOIN factions f ON g.winner_faction=f.id
            ORDER BY g.id DESC
        """).fetchall()]
    for g in rows:
        g['stats'] = json.loads(g['stats']) if g['stats'] else None
    return rows

def get_game_details(game_id):
    with get_db() as con:
        players = con.execute("""
            SELECT g.*, f.name as faction_name, f.color_hex FROM game_cards g
            LEFT JOIN factions f ON g.faction_id=f.id
            WHERE g.game_id=? ORDER BY g.captures DESC, g.scans DESC
        """, (game_id,)).fetchall()
        periods = con.execute("""
            SELECT o.*, COALESCE(b.name,o.box_id) as box_name, f.name as faction_name, f.color_hex,
                   (julianday(COALESCE(o.ended_at,datetime('now')))-julianday(o.started_at))*1440 as minutes
            FROM ownership o
            LEFT JOIN boxes b ON o.box_id=b.box_id
            LEFT JOIN factions f ON o.faction_id=f.id
            WHERE o.game_id=? ORDER BY o.started_at, o.id
        """, (game_id,)).fetchall()
        return [dict(r) for r in players], [dict(r) for r in periods]

def remove_game(game_id, keep_result=True):
    """Remove one finished game: only its details (players, captures, events), or
    with keep_result=False the stored result and the game itself as well."""
    def check(con):
        row = con.execute("SELECT status,name FROM games WHERE id=?", (game_id,)).fetchone()
        if not row:
            raise ValueError('Game not found')
        if row['status'] == 'active':
            raise ValueError('End the game before removing its data')
        return row['name']
    with get_db() as con:
        check(con)
    backup = backup_before_clean()
    with get_db() as con:
        con.execute("BEGIN IMMEDIATE")
        name = check(con)
        for table in ('ownership', 'events', 'game_cards'):
            con.execute(f"DELETE FROM {table} WHERE game_id=?", (game_id,))
        if not keep_result:
            con.execute("DELETE FROM games WHERE id=?", (game_id,))
    return name, backup

def backup_before_clean(keep=20):
    """Full copy of the database in backups/, newest `keep` copies are kept."""
    folder = os.path.join(os.path.dirname(DB_PATH), 'backups')
    os.makedirs(folder, exist_ok=True)
    name = f"before_clean_{datetime.now().strftime('%Y%m%d_%H%M%S_%f')}.db"
    src = sqlite3.connect(DB_PATH)
    dst = sqlite3.connect(os.path.join(folder, name))
    try:
        src.backup(dst)
    finally:
        dst.close()
        src.close()
    old = sorted(f for f in os.listdir(folder)
                 if f.startswith('before_clean_') and f.endswith('.db'))[:-keep]
    for f in old:
        os.remove(os.path.join(folder, f))
    return name

def clean_game_data(remove_cards=False):
    """Remove the details of all games. Boxes, settings, scenarios and the stored
    result of each game stay. Cards stay too unless remove_cards is set.
    Raises ValueError when a game is still active or paused."""
    if get_setting('game_status', 'stopped') != 'stopped':
        raise ValueError('End the game before cleaning its data')
    backup = backup_before_clean()
    with get_db() as con:
        con.execute("BEGIN IMMEDIATE")
        row = con.execute("SELECT value FROM settings WHERE key='game_status'").fetchone()
        if row and row['value'] != 'stopped':
            raise ValueError('End the game before cleaning its data')
        captures = con.execute("DELETE FROM ownership").rowcount
        events   = con.execute("DELETE FROM events").rowcount
        con.execute("DELETE FROM game_cards")
        # Pending settings and game over must still reach their box; an old start,
        # pause or reset must not.
        con.execute("DELETE FROM commands WHERE status!='pending' "
                    "OR command IN ('gon','gpause','rst','dact')")
        cards = 0
        if remove_cards:
            # Logged as changes, so the boxes drop these cards from their copy.
            for r in con.execute("SELECT uid FROM cards").fetchall():
                _log_card_change(con, r['uid'], 0)
            cards = con.execute("DELETE FROM cards").rowcount
        else:
            con.execute("UPDATE cards SET scan_count=0, last_seen_at=NULL, last_seen_box=NULL")
        # A box remembers its owner itself: clear it, then put the box back to idle.
        # The old dates put these first in the queue: a box takes only 4 commands per
        # check-in, and a new game may be started before the box has checked in.
        for b in con.execute("SELECT box_id FROM boxes WHERE box_id!='ALL'").fetchall():
            for cmd, when in (('rst',  '2000-01-01 00:00:00'),
                              ('dact', '2000-01-01 00:00:01')):
                con.execute("INSERT INTO commands (box_id,command,created_at) "
                            "VALUES (?,?,?)", (b['box_id'], cmd, when))
    return {'backup': backup, 'captures': captures, 'events': events, 'cards': cards}

# =============================================================
#  MAINTENANCE PAGE
# =============================================================
def count_data():
    with get_db() as con:
        counts = {t: con.execute(f"SELECT COUNT(*) FROM {t}").fetchone()[0]
                  for t in ('cards', 'events', 'ownership', 'games')}
        counts['boxes'] = con.execute(
            "SELECT COUNT(*) FROM boxes WHERE box_id!='ALL'").fetchone()[0]
        return counts

def _require_stopped(con):
    row = con.execute("SELECT value FROM settings WHERE key='game_status'").fetchone()
    if (row and row['value'] != 'stopped') or _active_game(con):
        raise ValueError('End the game first')

def remove_all_cards():
    """Remove every card. The boxes are told (change log) and forget them too."""
    with get_db() as con:
        _require_stopped(con)
    backup = backup_before_clean()
    with get_db() as con:
        con.execute("BEGIN IMMEDIATE")
        _require_stopped(con)
        for r in con.execute("SELECT uid FROM cards").fetchall():
            _log_card_change(con, r['uid'], 0)
        return con.execute("DELETE FROM cards").rowcount, backup

def delete_game_history():
    """Delete all games with their results and details. Cards and boxes stay."""
    with get_db() as con:
        _require_stopped(con)
    backup = backup_before_clean()
    with get_db() as con:
        con.execute("BEGIN IMMEDIATE")
        _require_stopped(con)
        for table in ('ownership', 'events', 'game_cards'):
            con.execute(f"DELETE FROM {table} WHERE game_id IS NOT NULL")
        return con.execute("DELETE FROM games").rowcount, backup

if __name__ == '__main__':
    init_db()
