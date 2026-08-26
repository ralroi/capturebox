// =============================================================
//  CaptureBox — capturebox_firmware.ino
//  Adafruit ESP32 Feather V2 (8MB flash) — v3.1.0
//
//  Libraries required (Sketch → Manage Libraries):
//    Adafruit NeoPixel
//    Adafruit PN532
//    LoRa                   by Sandeep Mistry
//    ArduinoJson            by Benoit Blanchon
//    DFRobotDFPlayerMini    by DFRobot
//    WiFiManager            by tzapu
//
//  Board: Adafruit Feather ESP32 V2 (esp32 by Espressif v3.x)
// =============================================================

#include <ArduinoJson.h>
#include "config.h"
#include "settings.h"
#include "leds.h"
#include "nfc.h"
#include "audio.h"
#include "comms.h"
#include "lora_comms.h"
#include "wifi_comms.h"

// =============================================================
//  GAME STATE MACHINE
// =============================================================
enum BoxState {
    ST_BOOT, ST_IDLE, ST_NEUTRAL, ST_CLAIMING, ST_OWNED, ST_REGISTER
};

BoxState      state          = ST_BOOT;
int           currentFaction = 0;
int           claimFaction   = 0;
String        claimUID       = "";
unsigned long claimStartMs   = 0;
unsigned long ownedSinceMs   = 0;
unsigned long lastRescanMs   = 0;
int           decayLedsOn    = 8;

int           regChoice   = 1;
String        regUID      = "";
unsigned long regStartMs  = 0;
#define REG_TIMEOUT_MS    20000

unsigned long lastHeartbeat    = 0;
unsigned long lastSettingsPoll = 0;
unsigned long lastLedUpdate    = 0;

// Real battery reading — Feather V2 divider on GPIO 35
int batteryPct = 100;
unsigned long _lastBatRead = 0;

void updateBattery() {
    unsigned long now = millis();
    if (now - _lastBatRead < 60000UL && _lastBatRead != 0) return;
    _lastBatRead = now;
    // GPIO 35 reads half the battery voltage
    uint32_t mv = analogReadMilliVolts(BATTERY_PIN) * 2;
    int pct = map(mv, BAT_EMPTY_MV, BAT_FULL_MV, 0, 100);
    batteryPct = constrain(pct, 0, 100);
}

// =============================================================
void sendEvent(const char* event, const String& uid, int faction) {
    bool ok = false;
    if (commsMode == MODE_WIFI)
        ok = wifiCheckin(event, uid, faction, batteryPct);
    if (!ok)
        loraSend(event, uid, faction, batteryPct);
}

// =============================================================
void handleCommand(PiMessage& msg) {
    String cmd = msg.command;
    Serial.printf("[CMD] %s\n", cmd.c_str());
    if (cmd == CMD_REBOOT) { delay(300); ESP.restart();
    } else if (cmd == CMD_SETTINGS) {
        settingsApply(msg.doc.as<JsonVariant>());
        setVolume(S.volume); loraApplyTxPower();
    } else if (cmd == CMD_GAME_START) {
        S.gameActive = true;
        state = (currentFaction > 0) ? ST_OWNED : ST_NEUTRAL;
        markActivity();
    } else if (cmd == CMD_GAME_STOP) {
        S.gameActive = false;
        effectGameOver(); playSystem(SYS_GAME_OVER); state = ST_IDLE;
    } else if (cmd == CMD_GAME_PAUSE) { stopAudio();
    } else if (cmd == CMD_ACTIVATE) {
        state = S.gameActive ? ST_NEUTRAL : ST_IDLE;
    } else if (cmd == CMD_DEACTIVATE) {
        state = ST_IDLE; ledsSetSolid(0); stopAudio();
    } else if (cmd == CMD_RESET_OWN) {
        currentFaction = 0; ownedSinceMs = lastRescanMs = 0;
        effectLost(1); state = ST_NEUTRAL;
    } else if (cmd == CMD_WIFI_CRED) {
        updateWifiCredentials(msg.doc["ssid"]|"", msg.doc["pass"]|"", msg.doc["ip"]|"");
    } else if (cmd == CMD_WIFI_MODE) {
        S.wifiMode = msg.doc["m"]|0; settingsSave();
        if (S.wifiMode == 2) {
            WiFi.disconnect(); WiFi.mode(WIFI_OFF);
            commsMode = MODE_LORA_FORCED;
        }
    } else if (cmd == CMD_RESEND) {
        uint32_t seq = msg.doc["seq"]|0;
        StoredPacket* p = resendFind(seq);
        if (p) loraSendRaw(p->json);
    }
}

// =============================================================
int calcDecayLeds() {
    if (S.decaySec == 0) return 8;
    unsigned long ref = max(ownedSinceMs, lastRescanMs);
    unsigned long elapsed = (millis() - ref) / 1000;
    if (elapsed >= S.decaySec) return 0;
    return max(0, (int)(LED_RING_COUNT * (1.0f - (float)elapsed / S.decaySec)));
}

bool isRescanFree() {
    return (S.decaySec > 0 && calcDecayLeds() < LED_RING_COUNT);
}

void resetDecay() {
    lastRescanMs = millis(); decayLedsOn = LED_RING_COUNT; markActivity();
}

// =============================================================
void handleScan(NFCCard& card) {
    effectScanFlash(); ledsShow(); markActivity();

    if (card.cardType == CARD_BANKCARD) {
        effectBankCard(); playSystem(SYS_BANKCARD);
        sendEvent(EVT_BANKCARD, card.uidStr, 0); return;
    }
    if (card.cardStatus == CARD_STATUS_FOREIGN) {
        effectBankCard(); playSystem(SYS_FOREIGN_CARD);
        sendEvent(EVT_FOREIGN, card.uidStr, 0); return;
    }
    if (!S.gameActive && state != ST_REGISTER) {
        playSystem(SYS_NOT_STARTED); return;
    }
    if (state == ST_REGISTER) { handleRegTap(card); return; }
    if (card.cardStatus == CARD_STATUS_BLANK) {
        startRegistration(card); return;
    }

    int cardFaction = nfcReadFaction();
    if (cardFaction == 0) return;

    if (isFactionBlocked(cardFaction)) {
        playSystem(SYS_FACTION_FULL); effectRescanPenalty(); return;
    }
    if (state == ST_CLAIMING && claimFaction != cardFaction) {
        playSystem(SYS_BEING_CLAIMED); return;
    }
    if (state == ST_OWNED && currentFaction == cardFaction) {
        if (isRescanFree()) {
            resetDecay(); effectRescanFree();
            sendEvent(EVT_RESCAN, card.uidStr, cardFaction);
        } else {
            playRescan(cardFaction); effectRescanPenalty();
            sendEvent(EVT_RESCAN, card.uidStr, cardFaction);
        }
        return;
    }
    startClaiming(card.uidStr, cardFaction);
}

void startClaiming(const String& uid, int faction) {
    bool instant = (faction == 4 && S.greenInstant) || (S.holdSec == 0);
    claimFaction = faction; claimUID = uid;
    if (instant) {
        playNeutralScan(faction);
        sendEvent(EVT_CAPTURE, uid, faction);
        completeClaim(); return;
    }
    claimStartMs = millis(); state = ST_CLAIMING;
    if (currentFaction == 0) playNeutralScan(faction);
    else playClaiming(faction);
}

void completeClaim() {
    int prev = currentFaction;
    currentFaction = claimFaction;
    ownedSinceMs = lastRescanMs = millis();
    decayLedsOn = LED_RING_COUNT;
    state = ST_OWNED; markActivity();
    if (claimFaction == 3)      effectYellowTransition(prev);
    else if (claimFaction == 4) effectGreenTakeover();
    else                        effectCaptured(claimFaction);
    playCaptured(claimFaction);
    sendEvent(EVT_CAPTURE, claimUID, claimFaction);
    if (prev > 0) { playLost(prev); sendEvent(EVT_LOST, claimUID, prev); }
}

void checkDecayExpiry() {
    if (state != ST_OWNED || S.decaySec == 0) return;
    if (calcDecayLeds() > 0) return;
    sendEvent(EVT_LOST, "", currentFaction);
    playLost(currentFaction); effectLost(currentFaction);
    currentFaction = 0; ownedSinceMs = lastRescanMs = 0;
    state = ST_NEUTRAL;
}

void startRegistration(NFCCard& card) {
    regUID = card.uidStr; regChoice = 1;
    regStartMs = millis(); state = ST_REGISTER;
    playSystem(SYS_BLANK_CARD); delay(1800);
    showFactionOption(regChoice);
}

void handleRegTap(NFCCard& card) {
    if (card.uidStr == regUID) {
        if (isFactionBlocked(regChoice)) {
            playSystem(SYS_FACTION_FULL); delay(1500);
            advanceRegChoice(); showFactionOption(regChoice); return;
        }
        confirmRegistration(); return;
    }
    advanceRegChoice(); showFactionOption(regChoice);
    regStartMs = millis();
}

void advanceRegChoice() {
    int t = 0;
    do { regChoice = (regChoice % 4) + 1; t++; }
    while (isFactionBlocked(regChoice) && t < 4);
}

void showFactionOption(int faction) {
    effectShowFaction(faction);
    playSystem(SYS_SELECT_BLUE + (faction - 1));
}

void confirmRegistration() {
    bool written = nfcWriteFaction(regChoice);
    if (written) {
        playSystem(SYS_CONFIRMED); delay(1400);
        playSystem(SYS_HOWTO_BLUE + (regChoice - 1));
        bool ok = false;
        if (commsMode == MODE_WIFI) ok = wifiRegisterCard(regUID, regChoice);
        if (!ok) loraSend(EVT_REGISTER, regUID, regChoice);
    } else {
        playSystem(SYS_BANKCARD);
    }
    state = ST_NEUTRAL; ledsSetSolid(0);
}

void updateLeds(unsigned long now) {
    decayLedsOn = calcDecayLeds();
    switch(state) {
        case ST_BOOT:
        case ST_IDLE:
            stripNeutral(now); fillRing(makeColor(5,5,5)); break;
        case ST_NEUTRAL:
            stripNeutral(now); fillRing(COL_OFF); break;
        case ST_CLAIMING: {
            float prog = constrain(
                (float)(now-claimStartMs)/((unsigned long)S.holdSec*1000UL),
                0.0f, 1.0f);
            stripClaiming(claimFaction, prog, now);
            int lit = (int)(LED_RING_COUNT * prog);
            fillRing(COL_OFF);
            for (int i = 0; i < lit; i++)
                ring.setPixelColor(i, factionColor(claimFaction));
            break;
        }
        case ST_OWNED:
            stripIdle(currentFaction, now);
            ringTimerAnimated(decayLedsOn, currentFaction, now); break;
        case ST_REGISTER:
            effectShowFaction(regChoice); return;
    }
    ledsShow();
}

// =============================================================
void setup() {
    delay(1000);
    Serial.begin(115200);
    delay(500);
    Serial.printf("\n=== CaptureBox %s v%s (Feather V2) ===\n",
                  BOX_ID, FIRMWARE_VER);

    analogSetPinAttenuation(BATTERY_PIN, ADC_11db);
    updateBattery();
    Serial.printf("[Bat] %d%%\n", batteryPct);

    ledsInit();
    fillRing(makeColor(10,10,10)); ring.show();

    settingsLoad();
    seqLoad();

    if (!nfcInit()) {
        for (int i=0; i<3; i++) {
            ledsSetSolid(2); delay(200);
            ledsSetSolid(0); delay(200);
        }
    }
    audioInit();
    loraInit();

    pinMode(BTN_1, INPUT_PULLUP);
    if (digitalRead(BTN_1) == LOW) {
        Serial.println("[Boot] BTN_1 held — resetting WiFi");
        WiFiManager wm; wm.resetSettings();
        Preferences p; p.begin("wifi_creds", false); p.clear(); p.end();
    }

    ledsSetSolid(3);
    if (!wifiInit()) {
        ledsSetSolid(0);
    } else {
        wifiPollSettings();
        setVolume(S.volume);
    }

    loraApplyTxPower();
    pinMode(BTN_2, INPUT_PULLUP);

    state = S.gameActive ? ST_NEUTRAL : ST_IDLE;
    ledsSetSolid(0);

    effectScanFlash(); ledsShow(); delay(250);
    effectScanFlash(); ledsShow();
    markActivity();

    Serial.printf("[Boot] Ready comms=%s pwr=%ddBm\n",
        commsMode == MODE_WIFI ? "WiFi" : "LoRa", S.loraTxPower);
}

// =============================================================
void loop() {
    unsigned long now = millis();

    checkCommsMode(now);

    loraReceive();
    if (loraHasCommand()) {
        PiMessage m = loraGetCommand(); handleCommand(m);
    }

    updateBattery();

    if (now - lastHeartbeat > S.heartbeatMs) {
        lastHeartbeat = now;
        String hb = buildHeartbeat(currentFaction, batteryPct);
        bool ok = false;
        if (commsMode == MODE_WIFI)
            ok = wifiCheckin(EVT_HEARTBEAT, "", currentFaction, batteryPct);
        if (!ok) loraSendRaw(hb);
        effectHeartbeat(); ledsShow();
    }

    if (commsMode == MODE_WIFI && now - lastSettingsPoll > 60000UL) {
        lastSettingsPoll = now;
        wifiPollSettings();
        setVolume(S.volume);
        loraApplyTxPower();
    }

    loraRetryPending(now);

    NFCCard card = nfcPoll();
    if (card.valid) handleScan(card);

    if (state == ST_CLAIMING) {
        if ((now - claimStartMs) >= (unsigned long)S.holdSec * 1000UL)
            completeClaim();
    }
    checkDecayExpiry();

    if (state == ST_REGISTER && (now - regStartMs > REG_TIMEOUT_MS)) {
        state = ST_NEUTRAL; ledsSetSolid(0);
    }

    if (now - lastLedUpdate > 33) {
        lastLedUpdate = now;
        updateBrightness(now);
        updateLeds(now);
    }

    delay(20);  // simple delay — light sleep removed for Feather V2 reliability
}
