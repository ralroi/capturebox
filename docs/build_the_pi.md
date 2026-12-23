# Building the Raspberry Pi

The Raspberry Pi is the "brain" of the game. It keeps score, shows a website with the live scoreboard, and talks to every game box.

Read [`safety.md`](safety.md) before you start.

## What you need

| Item | Notes |
|---|---|
| Raspberry Pi 4B | Any memory size works |
| A USB storage drive (SSD), 120GB or more | More reliable than a memory card for long-term use |
| A memory card (microSD), 8GB or more | Only needed once, for the very first setup |
| Official Raspberry Pi power supply | |
| Waveshare SX1262 868M LoRa radio add-on board | This lets the Pi talk to boxes over long distance, even without WiFi |
| RC522 card reader | Used to register player cards |
| DS3231 clock module (with battery) | Keeps the correct time even when the Pi is switched off |
| A stack of connector pins ("stacking header") | Lets you use the card reader and the radio board at the same time |
| Small connector wires | To wire up the card reader |
| A screen, keyboard and mouse | Only needed for the first setup |

## Step 1 — Install the operating system

The operating system is the basic software that makes the Pi work — similar to Windows on a laptop.

1. On a normal computer, download and install **Raspberry Pi Imager** from `raspberrypi.com/software`.
2. Put the memory card into your computer.
3. Open Raspberry Pi Imager and choose **Raspberry Pi OS (64-bit, with Desktop)**.
4. Choose your memory card as the destination.
5. Click the settings icon and fill in:
   - Computer name: `capturebox`
   - Username: `pi_game` (this exact name matters — the software expects it)
   - A password you will remember
   - Your WiFi name and password
   - Turn on "Enable SSH" (lets you control the Pi remotely later)
6. Write the card, then put it in the Raspberry Pi and turn it on.

## Step 2 — Move everything to the SSD drive

Memory cards wear out with heavy use. Moving the system to an SSD makes it last much longer.

1. Plug the SSD into a blue USB port on the Pi.
2. Open a black command window (called a "terminal") on the Pi and type:
   ```bash
   sudo raspi-config
   ```
3. Go to **Advanced Options → Boot Order → USB Boot**, then confirm.
4. Open Raspberry Pi Imager again (it is already installed on the Pi) and repeat step 1, but choose the SSD as the destination this time.
5. Turn off the Pi, remove the memory card, and turn it back on — it should now start from the SSD.

## Step 3 — Turn on the extra features the Pi needs

```bash
sudo raspi-config
```
Under **Interface Options**, turn on:
- SPI (needed for the card reader)
- I2C (needed for the clock)
- SSH (if not already on)

Restart the Pi after this.

## Step 4 — Connect the hardware

### The radio add-on board
Push the connector-pin stack onto the Pi's pins, then push the radio board on top of that. Screw the antenna on gently — never turn the radio on without the antenna connected, it can damage the board.

### The card reader (RC522)

| Card reader pin | Pi pin | What it does |
|---|---|---|
| 3.3V | Pin 1 | Power |
| GND | Pin 6 | Ground |
| MOSI | Pin 19 | Data |
| MISO | Pin 21 | Data |
| SCK | Pin 23 | Clock signal |
| SDA | Pin 24 | Chip select |
| RST | Pin 22 | Reset |

The card reader only works with 3.3 volts. Connecting it to 5 volts will break it.

### The clock module (DS3231)

| Clock pin | Pi pin |
|---|---|
| VCC | Pin 1 |
| GND | Pin 9 |
| SDA | Pin 3 |
| SCL | Pin 5 |

Put a small round battery (CR2032) into the clock module — this keeps the correct time even when the Pi is unplugged.

## Step 5 — Install the CaptureBox software

Copy every file from the `pi/` folder of this project onto the Pi (using a USB stick, or by copying over the network).

Then in a terminal on the Pi:

```bash
chmod +x install.sh
sudo ./install.sh
```

This script automatically:
- installs all required software
- sets up the database that stores scores and players
- starts the scoreboard website
- starts the radio service
- makes both of these start automatically every time the Pi turns on

## Step 6 — Write down your secret code

Every box and the Pi share a secret code (like a shared password) so they can trust each other's messages.

The install script already made a random one for you and printed it at the end ("Your secret code"). You will type the same code into each box later.

Forgot to write it down? Show it again:

```bash
cat /home/pi_game/capturebox/cb_config.py
```

To choose your own code, edit that file with `nano`, change `HMAC_SECRET`, then run `sudo systemctl restart capturebox capturebox-lora`.

## Step 7 — Find the Pi's address on the network

```bash
hostname -I
```

Write this number down — every game box needs it to know where to send its messages. It is a good idea to set this address to never change (this is called a "static IP" and is set up in your home router's settings).

## Step 8 — Check that it works

On any phone or computer connected to the same WiFi, open a web browser and go to:

```
http://<the address you wrote down>:5000
```

You should see the CaptureBox scoreboard website. If it doesn't load, check `docs/troubleshooting.md` — or ask an adult with some Linux experience to check the service status with:

```bash
sudo systemctl status capturebox
```
