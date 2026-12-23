# Wiring reference

Use this page while soldering. It matches the pins used in `box/config.h`, so if you follow this exactly, the software will work without any changes.

![Wiring schematic of one CaptureBox](box_wiring_diagram.svg)

The pin order on your own modules may differ from the drawing. Always follow the pin **names**, not the positions.

**Colour guide:** red = 5V rail, orange = 3.3V, brown = battery, black = ground, blue = radio (SPI), green = card reader (I2C), purple = sound (UART), pink = LED data.

## PN532 card reader (I2C connection)

| PN532 pin | Feather board pin | What it does |
|---|---|---|
| VCC | 3V | Power |
| GND | GND | Ground |
| SDA | GPIO 22 | Data |
| SCL | GPIO 20 | Clock signal |

Set the PN532 board to I2C mode. For the red Elechouse board this means **channel 1 ON and channel 2 OFF**. Both OFF is serial (UART) mode and the reader will not be found. Set the switches before powering the box. Other brands can differ, so check the mode table printed on your own board.

## SX1276 radio module (SPI connection)

| SX1276 pin | Feather board pin | What it does |
|---|---|---|
| VCC | 3V | Power |
| GND | GND | Ground |
| SCK | GPIO 5 | Clock signal |
| MISO | GPIO 21 | Data in |
| MOSI | GPIO 19 | Data out |
| NSS / CS | GPIO 33 | Chip select |
| RST | GPIO 27 | Reset |
| DIO0 | GPIO 32 | Signal pin |

Always attach the antenna before turning the radio module on.

## DFPlayer Mini sound module + speaker

| DFPlayer pin | Connects to | What it does |
|---|---|---|
| VCC | 5V power line | Power |
| GND | Ground | Ground |
| TX | GPIO 34 | Sends data to the board |
| RX | GPIO 14 (through a 1kΩ resistor) | Receives data from the board |
| SPK_1 | Speaker, wire 1 | Sound output |
| SPK_2 | Speaker, wire 2 | Sound output |

A 1kΩ resistor must be placed in the wire going to RX — this protects the sound module.

## LED ring (8 lights)

| LED ring pin | Connects to | What it does |
|---|---|---|
| 5V | 5V power line | Power |
| GND | Ground | Ground |
| DIN | GPIO 25 (through a 470Ω resistor) | Data |

## LED strip (18 lights)

| LED strip pin | Connects to | What it does |
|---|---|---|
| 5V | 5V power line | Power |
| GND | Ground | Ground |
| DIN | GPIO 26 (through a 470Ω resistor) | Data |

Place a 100 microfarad capacitor between 5V and Ground, right next to the strip's connector — this smooths out the power and prevents flickering.

## Push button (BTN_2)

| Button leg | Connects to |
|---|---|
| Leg 1 | GPIO 4 |
| Leg 2 | Ground |

No resistor is needed. The pin has a built-in pull-up. A short press plays the "how to play" sound, a longer hold opens the setup WiFi, and the reset sequence is described in `box/README.md`.

### Optional: LED inside the button

The LED blinks slowly while a player is registering a card (that is when the button is needed to pick a team) and is on while the button is pressed. The GPIO pin can only give a few milliamps, so a small transistor switches the LED.

| From | To |
|---|---|
| Free GPIO (Feather: 13, ESP32-C6: 4) | 1 kΩ resistor, then the transistor's **base** (2N2222 / PN2222 or BC547) |
| Transistor **emitter** | Ground |
| Transistor **collector** | LED minus |
| LED plus | 3.3 V (or 5 V for a 5 V LED button) |

If the LED has no built-in resistor, put one in series (about 100 Ω for 3.3 V, 220 Ω for 5 V). Then set `#define BTN_LED_PIN <that GPIO>` in `config.h`. Never connect a 12 V LED to the box's 5 V rail.

## Battery level sensor

No wiring needed — the Feather board can already measure its own battery level using its GPIO 35 pin.

## Power wiring, step by step

```
Batteries (connected in parallel, so the voltage stays the same and only the capacity grows)
   → into the TP4056 charging module
        → one output goes straight to the Feather board's battery input
        → the other output goes through the MT3608 booster to make a steady 5 volts,
          which powers the LEDs and the sound module
```

| From | To |
|---|---|
| Battery pack + / − | TP4056 B+ / B− |
| TP4056 OUT+ | Feather BAT, and MT3608 IN+ |
| TP4056 OUT− | Feather GND, and MT3608 IN− |
| MT3608 OUT+ | 5V rail (LEDs and DFPlayer only) |
| MT3608 OUT− | Ground rail |

Before you connect anything to the 5V rail, turn the MT3608 trimmer until a multimeter reads exactly 5.0 V. Never connect the 5V rail to a Feather pin. While the USB cable is plugged in, unplug the battery wire from BAT (or switch it off), so two chargers do not feed the same cells.

Never connect the batteries to anything except the TP4056's battery pads. Always go through the TP4056's output pads for everything else — that's where the safety protection is.
