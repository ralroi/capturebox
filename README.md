# CaptureBox

CaptureBox is a real-world team game. Players walk around with an NFC card (a small plastic card, like a hotel key card) and tap it against physical boxes placed outdoors. Each box "remembers" which team last touched it, and lights up in that team's color. The team that holds the most boxes for the longest time wins.

Think of it as a mix of Capture the Flag and a scavenger hunt, powered by simple electronics.

## How it works, in plain terms

- There are 4 teams (called factions): Blue, Red, Yellow, Green.
- There is one small computer (a Raspberry Pi) that keeps score and shows a live scoreboard on a website.
- There are several game boxes spread around the play area. Each box has lights, a speaker, and a card reader.
- Players tap their card on a box to claim it for their team.
- Boxes talk to the Raspberry Pi over WiFi, or over long-range radio (LoRa) if WiFi is too weak.

## What you need to build this

| Part | What it's for |
|---|---|
| A Raspberry Pi | Runs the scoreboard website and keeps track of the game |
| One or more game boxes | Each box is a small electronics kit players tap their card on |
| NFC cards | One per player — this is what players tap on the boxes |

Building this requires basic electronics (soldering) and some computer setup. It is **not a beginner electronics project** — an adult with some experience in electronics and computers should lead the build, but the instructions are written so the steps are easy to follow.

## Where to start

1. Read [`docs/safety.md`](docs/safety.md) first — a few important safety notes about batteries and soldering.
2. Build the Raspberry Pi following [`docs/build_the_pi.md`](docs/build_the_pi.md).
3. Build one game box following [`docs/build_a_box.md`](docs/build_a_box.md).
4. Use [`docs/wiring.md`](docs/wiring.md) as your wiring reference while soldering.
5. Game modes: [`docs/scenarios.md`](docs/scenarios.md). Problems: [`docs/troubleshooting.md`](docs/troubleshooting.md).
6. Optional: remote access with [`docs/tailscale_setup.md`](docs/tailscale_setup.md), public scoreboard with [`docs/public_deployment.md`](docs/public_deployment.md), reinstall test with [`docs/fresh_install_checklist.md`](docs/fresh_install_checklist.md).

## Folder guide

```
capturebox/
├── README.md              you are here
├── LICENSE                usage terms (MIT — free to use and modify)
├── docs/                  step-by-step build guides, written in plain English
├── pi/                    everything that goes on the Raspberry Pi
└── box/                   everything that goes on the game box (ESP32 firmware)
```

## Credit

Built as a hobby project. Feel free to build your own, change it, and share it — see `LICENSE` for the exact terms.


See also: [Running and cleaning up games](docs/game_management.md) (maintenance, saved scores, alerts).

Versions and history: see [CHANGELOG.md](CHANGELOG.md). Rules for working on the project: [CLAUDE.md](CLAUDE.md).
