# Building a game box

Each game box is what players actually touch during the game. It has a card reader, lights, a small speaker, and a way to talk to the Raspberry Pi.

Read [`safety.md`](safety.md) before you start — this step involves soldering and batteries.

## What you need, per box

| Item | What it's for |
|---|---|
| Adafruit Feather ESP32 V2 board | The small computer that runs the box |
| PN532 card reader module | Reads the players' cards |
| SX1276 radio module (868MHz) | Long-range backup connection to the Pi |
| A ring of 8 addressable LEDs | Shows which team owns the box, and a countdown |
| A strip of 18 addressable LEDs | More lights for visual effect |
| DFPlayer Mini sound module | Plays sound effects |
| A small speaker | |
| MT3608 boost converter | Turns battery power into a steady voltage |
| TP4056 charging module | Lets you recharge the batteries safely with a USB-C cable |
| 18650 batteries (2 or 4) | Powers the box |
| A battery holder | Holds the batteries |
| A few resistors and a capacitor | Small parts that protect the electronics — the wiring guide tells you exactly which ones |
| A 3D-printed box (optional) | Protects everything and looks nice — see the `docs/wiring.md` for suggested layout |

## Step 1 — Prepare the card reader

The card reader has two tiny switches on it. Set **channel 1 to ON** and **channel 2 to OFF**. This tells the reader to use the simpler "I2C" connection method, which is what our software expects. Both switches OFF means "serial" mode, and the box will not find the reader. Set the switches before you power the box. If your reader is not an Elechouse, check the mode table printed on its board.

## Step 2 — Solder the parts together

Follow [`docs/wiring.md`](docs/wiring.md) for the exact connections. Work on one part at a time:

1. Connect the card reader first. Test it before moving on (see Step 5 below).
2. Connect the sound module and speaker. Test it.
3. Connect the LED ring. Test it.
4. Connect the LED strip. Test it.
5. Solder header pins onto the radio module, then connect it. This is the trickiest part — take your time.

Testing each part on its own, before adding the next, makes it much easier to find a mistake if something doesn't work.

## Step 3 — Set up the battery power

```
Batteries → TP4056 (charging + safety) → splits into two paths:
    - one path powers the small computer directly
    - one path goes through the MT3608 to power the lights and sound module
```

Never connect the batteries directly to anything except the TP4056's input. The TP4056 protects the batteries from being drained too much or charged too much.

## Step 4 — Install the sound files

The sound module reads sound files from a memory card, similar to the Pi.

1. Format a small memory card so the computer recognizes it (FAT32 format).
2. Create one folder on it called `mp3`.
3. Copy in the game sound files, following the numbering guide in `box/README.md`.

## Step 5 — Install the software (firmware)

"Firmware" is the program that runs on the box's small computer.

1. Install the free **Arduino IDE** program on your computer (from `arduino.cc`).
2. Follow the setup steps in `box/README.md` to add support for this specific board and install the required add-ons (called "libraries").
3. In the `box/` folder, copy `config.example.h` to a new file called `config.h`. Open `config.h` and change:
   - `BOX_ID` — give each box a different name, like `BOX_01`, `BOX_02`
   - `PI_HOST` — the network address of your Raspberry Pi, from the Pi build guide
   - `HMAC_SECRET` — the same secret code you set on the Pi
4. Connect the box to your computer with a USB cable.
5. Click **Upload** in the Arduino IDE. This copies the program onto the box.

## Step 6 — Connect the box to WiFi

The first time a box turns on, it doesn't know your WiFi password yet, so it creates its own temporary WiFi network.

1. On your phone, look for a WiFi network with a name like `CaptureBox-BOX_01` and connect to it.
2. A setup page should open automatically. If not, open a web browser and go to `192.168.4.1`.
3. Enter your normal home WiFi name and password.
4. Enter your Raspberry Pi's address (from the Pi build guide).
5. Save. The box will restart and connect to your WiFi automatically from now on.

## Step 7 — Test it

Open the scoreboard website on the Pi and look for your box in the list — it should appear within about 30 seconds. Then hold a new NFC card near the card reader. The box should offer to register it (choose a team with the button, tap again to confirm). Then it should:
- flash its lights
- ask you (through the speaker) to choose a team
- register the card once you confirm a team

If something doesn't work as expected, see `docs/troubleshooting.md`.
