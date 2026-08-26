# Wiring reference

Use this page while soldering. It matches the pins used in `box/config.h`, so if you follow this exactly, the software will work without any changes.

## PN532 card reader (I2C connection)

| PN532 pin | Feather board pin | What it does |
|---|---|---|
| VCC | 3V | Power |
| GND | GND | Ground |
| SDA | GPIO 22 | Data |
| SCL | GPIO 20 | Clock signal |

Both small switches on the PN532 board must be set to **OFF**.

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

Never connect the batteries to anything except the TP4056's input pads. Always go through the TP4056's output pads for everything else — that's where the safety protection is.
