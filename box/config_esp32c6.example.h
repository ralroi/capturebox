// File version: 1
// =============================================================
//  CaptureBox — config_esp32c6.example.h  (copy to config.h and edit)
//  Board: Waveshare ESP32-C6 DevKit (ESP32-C6, RISC-V) — test setup
//  Firmware v3.1.0
//
//  Pin facts for this board:
//   - Usable GPIO 0-23. Avoided: 4, 5, 8, 9, 15 (strapping), 12, 13 (USB),
//     16, 17 (serial console)
//   - ESP32-C6 has only UART0 and UART1: the DFPlayer uses UART1
//   - Power the LEDs and the DFPlayer from the 5V rail, not the board's 3V3
// =============================================================
#pragma once

// -------------------------------------------------------------
//  BOX IDENTITY — change per box before flashing
// -------------------------------------------------------------
#define BOX_ID          "BOX_01"
#define LORA_ADDRESS    1
#define FIRMWARE_VER    "3.1.0"
#define HMAC_SECRET     "change-this-secret"   // MUST match HMAC_SECRET in pi/cb_config.py

// -------------------------------------------------------------
//  NETWORK
// -------------------------------------------------------------
#define PI_HOST         "192.168.x.x"          // your Raspberry Pi's IP address
#define PI_PORT         5000
#define AP_NAME         "CaptureBox-" BOX_ID
#define AP_PASSWORD     "capturebox"

// -------------------------------------------------------------
//  PINS — SX1276 LoRa (SPI, marked pins on Feather silk)
// -------------------------------------------------------------
#define LORA_SCK        21
#define LORA_MISO       20
#define LORA_MOSI       19
#define LORA_CS         18
#define LORA_RST        23
#define LORA_IRQ        22
#define LORA_FREQ       868E6

// -------------------------------------------------------------
//  PINS — PN532 NFC (I²C, marked SDA/SCL on Feather silk)
//  DIP switches (Elechouse PN532): channel 1 ON, channel 2 OFF = I²C mode
//  Polling mode — IRQ pin not used
// -------------------------------------------------------------
#define NFC_SDA         6
#define NFC_SCL         7

// -------------------------------------------------------------
//  PINS — DFPlayer Mini (UART2)
//  1kΩ resistor required on the line to DFPlayer RX
//  GPIO 34 is input-only — perfect for ESP RX (receiving only)
// -------------------------------------------------------------
#define DFPLAYER_RX     10    // ESP32 RX <- DFPlayer TX
#define DFPLAYER_UART_NUM 1   // the C6 has no UART2
#define DFPLAYER_TX     11    // ESP32 TX -> DFPlayer RX (via 1k resistor)

// -------------------------------------------------------------
//  PINS — WS2812B LEDs (470Ω on each data line, power from 5V rail)
// -------------------------------------------------------------
#define LED_RING_PIN    2
#define LED_STRIP_PIN   3
#define LED_RING_COUNT  8
#define LED_STRIP_COUNT 18

// -------------------------------------------------------------
//  PINS — Buttons
//  GPIO 38 = onboard user button (has hardware pull-up)
//  GPIO 4  = A5, supports INPUT_PULLUP
// -------------------------------------------------------------
#define BTN_1           -1    // not used on the C6 (GPIO 9 is the BOOT button)
#define BTN_2           1     // external push button to GND

// Optional LED inside the button. -1 = no button LED.
// Wire GPIO -> 1 kΩ -> NPN transistor base (2N2222 / BC547), emitter to GND,
// LED minus to the collector (see docs/wiring.md). Suggested free pin: 4
#define BTN_LED_PIN     -1

// After a scan the LED ring stays completely full for this many seconds,
// then slowly drains until the box is lost (the decay time set on the Pi).
#define DECAY_GRACE_SEC 30

// Colour change when a team captures a box (milliseconds).
// Blue: LEDs light up one after the other. Yellow: slow fade. Green: LEDs swap one by one.
// Red: blinks TR_RED_BLINKS times between red and the old colour.
#define TR_BLUE_MS      2000
#define TR_YELLOW_MS    20000
#define TR_GREEN_MS     20000
#define TR_RED_BLINKS   3

// Button timing (ms) — used by the multi-stage button handler in the .ino
#define BTN_SHORT_MIN_MS       50     // debounce minimum
#define BTN_SHORT_MAX_MS       1000   // short press = "how to play" explanation

#define BTN_PORTAL_MIN_MS      2500   // single hold ~3s = open config portal
#define BTN_PORTAL_MAX_MS      6500

#define BTN_RESET1_MIN_MS      7000   // reset sequence step 1: hold ~8s
#define BTN_RESET1_MAX_MS      9500

#define BTN_RESET_GAP_MIN_MS   1200   // reset sequence step 2: release ~2s
#define BTN_RESET_GAP_MAX_MS   3000

#define BTN_RESET2_MIN_MS      3000   // reset sequence step 3: hold ~4s -> reboot
#define BTN_RESET2_MAX_MS      5500

// -------------------------------------------------------------
//  BATTERY — Feather V2 internal battery monitor
//  GPIO 35 reads BAT voltage through a /2 divider
// -------------------------------------------------------------
#define BOARD_NAME      "ESP32-C6"
// The C6 board has no battery divider. Solder two equal resistors (100k + 100k)
// from battery + to GND and connect their middle point to GPIO 0 to enable it.
#define BATTERY_ENABLED 0     // set to 1 once the divider is wired
#define BATTERY_DIVIDER 2
#define BATTERY_PIN     0
#define BAT_FULL_MV     4200  // 18650 fully charged
#define BAT_EMPTY_MV    3200  // 18650 considered empty (protection cutoff ~3.0V)

// -------------------------------------------------------------
//  POWER — LED brightness tiers (0–255)
// -------------------------------------------------------------
#define LED_BRI_ACTIVE  80
#define LED_BRI_IDLE    20
#define LED_BRI_SLEEP   5
#define DIM_IDLE_MS     120000UL
#define DIM_SLEEP_MS    600000UL

// -------------------------------------------------------------
//  GAME DEFAULTS (overridden by Pi settings push)
// -------------------------------------------------------------
#define DEFAULT_HOLD_SEC        30
#define DEFAULT_DECAY_SEC       1800
#define DEFAULT_COOLDOWN_SEC    600
#define DEFAULT_GREEN_INSTANT   true
#define DEFAULT_VOLUME          20
#define DEFAULT_SILENT_FROM     22
#define DEFAULT_SILENT_UNTIL    8
#define DEFAULT_HB_SEC          30
#define DEFAULT_LORA_POWER      14

// WiFi signal thresholds (dBm). Boxes switch to LoRa when WiFi is weak.
// For indoor bench testing you can relax these to -95 / -100.
#define WIFI_RSSI_GOOD  -65
#define WIFI_RSSI_POOR  -80
#define WIFI_CHECK_MS   300000UL

enum CommsMode { MODE_WIFI, MODE_LORA, MODE_LORA_FORCED };

// -------------------------------------------------------------
//  PROTOCOL
// -------------------------------------------------------------
#define EVT_HEARTBEAT   "hb"
#define EVT_CAPTURE     "cap"
#define EVT_LOST        "lst"
#define EVT_RESCAN      "rsn"
#define EVT_REGISTER    "reg"
#define EVT_UNKNOWN     "unk"
#define EVT_BANKCARD    "bnk"
#define EVT_FOREIGN     "fgn"

#define CMD_SETTINGS    "cfg"
#define CMD_REBOOT      "rbt"
#define CMD_ACTIVATE    "act"
#define CMD_DEACTIVATE  "dact"
#define CMD_GAME_START  "gon"
#define CMD_GAME_STOP   "goff"
#define CMD_GAME_PAUSE  "gpause"
#define CMD_RESET_OWN   "rst"
#define CMD_RESEND      "rsd"
#define CMD_WIFI_CRED   "wcred"
#define CMD_WIFI_MODE   "wmode"

#define NFC_PAGE_HEADER  4
#define NFC_PAGE_FACTION 6
