# CaptureBox — Game Scenarios

Each scenario is configured on the Pi dashboard under Game Control.
Settings are pushed to all boxes at game start.

---

## Compact settings pushed to boxes

```json
{
  "c": "cfg",
  "b": "ALL",
  "hold": 30,
  "decay": 1800,
  "cool": 600,
  "g_inst": true,
  "game": "on",
  "scn": "classic"
}
```

---

## Scenario Definitions

### Classic
Standard game. Hold to capture, decay keeps teams moving.

| Setting | Value |
|---|---|
| hold | 30s |
| decay | 1800s (30 min) |
| cooldown | 600s (10 min) |
| green_instant | true |
| duration | 72 hours |

---

### Blitz
Fast 1-hour game. Short holds, no decay, no cooldown.

| Setting | Value |
|---|---|
| hold | 10s |
| decay | 0 (disabled) |
| cooldown | 0 |
| green_instant | true |
| duration | 3600s (1 hour) |

Notes: All factions capture fast. First team to hit all boxes wins. Score = boxes held at game end.

---

### Siege
Blue and Yellow start owning all boxes. Red and Green attack.
Pi pre-assigns ownership at game start. Attackers score by flipping boxes.

| Setting | Value |
|---|---|
| hold | 45s |
| decay | 3600s (1 hour) |
| cooldown | 900s (15 min) |
| green_instant | true |

Pi setup: before start, manually assign all boxes to Blue/Yellow via dashboard.

---

### King of the Hill
One designated box (King box) scores 5× points. All other boxes normal.
Configured on Pi — box hardware unchanged. Pi multiplies ownership time on king box.

| Setting | Value |
|---|---|
| hold | 30s |
| decay | 1800s |
| cooldown | 300s |
| king_box | BOX_05 (set in Pi scenario config) |
| king_multiplier | 5 |

---

### Decay
Ownership decays quickly — teams must keep visiting their boxes.
Aggressive version: short decay, rescan always free.

| Setting | Value |
|---|---|
| hold | 20s |
| decay | 600s (10 min) |
| cooldown | 0 (always free rescan) |
| green_instant | true |

Ring timer runs fast — 8 LEDs gone in 10 minutes. Teams must revisit.

---

### Sabotage
Green vs everyone. Green scores by flipping boxes, others score by holding.
Configured via Pi scenario — no firmware difference.

| Setting | Value |
|---|---|
| hold | 40s |
| decay | 2400s |
| cooldown | 600s |
| green_instant | true |

Green team: small group, high mobility, instant capture.
Other teams: larger groups, defend what they hold.

---

### Alliance
Blue+Green vs Red+Yellow. Pi combines faction scores per alliance for leaderboard.
No firmware change — Pi handles score aggregation.

| Setting | Value |
|---|---|
| hold | 30s |
| decay | 1800s |
| cooldown | 600s |

---

### Blackout
No live dashboard during game — suspense until reveal at end.
Pi simply hides the leaderboard page during game. Boxes unchanged.

---

## Decay LED Ring Reference

```
8 LEDs = full hold time remaining (just captured or rescanned)
4 LEDs = halfway through decay period
2 LEDs = 25% remaining — ring pulses urgently
1 LED  = almost expired
0 LEDs = box goes neutral immediately
```

Rescan rule:
- 8 LEDs → penalty (too soon, no benefit)
- 1–7 LEDs → FREE rescan, resets timer to 8 LEDs
- 0 LEDs → box already neutral, anyone can claim
