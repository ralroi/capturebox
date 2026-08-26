// =============================================================
//  CaptureBox — config.h
//  Board: Adafruit ESP32 Feather V2 (8MB flash, 2MB PSRAM)
//  Firmware v3.1.0
//
//  Pin facts for this board:
//   - I2C: SDA=22, SCL=20 (marked SDA/SCL on silk)
//   - SPI: SCK=5, MOSI=19 (MO), MISO=21 (MI)
//   - GPIO 34-39 are INPUT-ONLY and have NO internal pull-ups
//   - GPIO 12 and 15 are boot strapping pins — avoided
//   - GPIO 35 reads battery voltage (internal divider /2)
//   - 3.3V regulator max 500mA — power LEDs/DFPlayer from
//     MT3608 5V rail, NOT from the 3V pin
// =============================================================
#pragma once

// -------------------------------------------------------------
//  BOX IDENTITY — change per box before flashing
// -------------------------------------------------------------
#define BOX_ID          "BOX_01"
#define LORA_ADDRESS    1
#define FIRMWARE_VER    "3.1.0"
#define HMAC_SECRET     "changeme123"

// -------------------------------------------------------------
//  NETWORK
// -------------------------------------------------------------
#define PI_HOST         "10.0.0.29"
#define PI_PORT         5000
#define AP_NAME         "CaptureBox-" BOX_ID
#define AP_PASSWORD     "capturebox"

// -------------------------------------------------------------
//  PINS — SX1276 LoRa (SPI, marked pins on Feather silk)
// -------------------------------------------------------------
#define LORA_SCK        5     // SCK
#define LORA_MISO       21    // MI
#define LORA_MOSI       19    // MO
#define LORA_CS         33
#define LORA_RST        27
#define LORA_IRQ        32    // safe input pin (NOT 12 — strapping pin)
#define LORA_FREQ       868E6

// -------------------------------------------------------------
//  PINS — PN532 NFC (I²C, marked SDA/SCL on Feather silk)
//  DIP switches: both OFF for I²C mode
//  Polling mode — IRQ pin not used
// -------------------------------------------------------------
#define NFC_SDA         22    // SDA
#define NFC_SCL         20    // SCL

// -------------------------------------------------------------
//  PINS — DFPlayer Mini (UART2)
//  1kΩ resistor required on the line to DFPlayer RX
//  GPIO 34 is input-only — perfect for ESP RX (receiving only)
// -------------------------------------------------------------
#define DFPLAYER_RX     34    // ESP32 RX ← DFPlayer TX (input-only pin OK)
#define DFPLAYER_TX     14    // ESP32 TX → DFPlayer RX (via 1kΩ)

// -------------------------------------------------------------
//  PINS — WS2812B LEDs (470Ω on each data line, power from 5V rail)
// -------------------------------------------------------------
#define LED_RING_PIN    25    // A1
#define LED_STRIP_PIN   26    // A0
#define LED_RING_COUNT  8
#define LED_STRIP_COUNT 18

// -------------------------------------------------------------
//  PINS — Buttons
//  GPIO 38 = onboard user button (has hardware pull-up)
//  GPIO 4  = A5, supports INPUT_PULLUP
// -------------------------------------------------------------
#define BTN_1           38    // Onboard button — hold at boot = WiFi reset
#define BTN_2           4     // Optional external button

// -------------------------------------------------------------
//  BATTERY — Feather V2 internal battery monitor
//  GPIO 35 reads BAT voltage through a /2 divider
// -------------------------------------------------------------
#define BATTERY_PIN     35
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

// WiFi thresholds — relaxed for indoor testing
// Restore to -65 / -80 before outdoor deployment
#define WIFI_RSSI_GOOD  -95
#define WIFI_RSSI_POOR  -100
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
