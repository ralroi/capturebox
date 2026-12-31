# Running and cleaning up games (Pi dashboard)

## Starting and ending a game
- **Game Control → Start New Game.** Any old game that was still marked as running is closed first. The scores start at zero.
- **End Game** saves the final scores and makes every box neutral. You can open any old game from the history table to see its result.
- The dashboard, leaderboard and public scoreboard always show the **current game** (or the last one when none is running). The game name is shown at the top of the dashboard and in the side bar.

## Removing one game
Open the game from the history table in Game Control and choose:
- **Remove details, keep result:** players, captures and events go. The number of cards and the time per team stay.
- **Remove game completely:** the result goes too.

## Registering cards on the Pi (Card Reader page)

1. Open **Card Reader** in the menu and press **Start scan**.
2. Hold a card on the reader of the Pi.
3. Choose a team, type a name if you like, and press **Register card**.

The page then waits for the next card. The boxes learn the new card by themselves, usually within a minute.
A card that is already known can get another team or name here, or be blocked or removed.

## Cleaning up between games (Maintenance page)
Locked while a game is running or paused. A backup is made on the Pi first (the newest 20 are kept in `backups/`). Each action asks you to type `DELETE`.

| Button | What it removes | What stays |
|---|---|---|
| Start a clean game | All cards, events, ownership | Games, saved scores, boxes |
| Remove all cards | All cards (boxes forget them too) | Everything else |
| Clear events and ownership | Scan log and ownership history | Games, saved scores, cards |
| Delete game history | All games with their results and details | Cards, boxes |

You can also download a backup to your own computer (button at the top of the Maintenance page).

## Alerts
A banner at the top of every page and a pop-up appear when something needs attention:
- a box is **down** (4 check-ins missed in a row): critical during a game. The Pi keeps checking; when the box answers again you see "back online"
- a box is **refused** because its secret code (`HMAC_SECRET`) is not the one on the Pi
- **battery** below 20 % (warning) or 10 % (critical)
- a **weak WiFi signal** (below -85 dBm)
- a box marked **stolen**
- a game is running and **no boxes are online**
- the Pi's **disk** is almost full, or the Pi is **hot**

Click the banner for details. "Snooze 1 h" hides an alert on that browser for an hour. The limits are at the top of `pi/alerts.py`.
