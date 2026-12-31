// File version: 3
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
#include "version.h"
#include "settings.h"
#include "leds.h"
#include "nfc.h"
#include "cards.h"
#include "audio.h"
#include "comms.h"
#include "lora_comms.h"
#include "wifi_comms.h"

// Board-specific defaults. A config.h can override them (the ESP32-C6 one does).
#ifndef BOARD_NAME
#define BOARD_NAME "Feather V2"
#endif
#ifndef BATTERY_ENABLED
#define BATTERY_ENABLED 1      // 0 = no battery sensing wired
#endif
#ifndef BATTERY_DIVIDER
#define BATTERY_DIVIDER 2      // battery voltage / voltage at the pin
#endif
#ifndef BTN_1
#define BTN_1 -1               // -1 = no second button
#endif
#ifndef BTN_LED_PIN
#define BTN_LED_PIN -1         // -1 = no LED in the button
#endif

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
#if BATTERY_ENABLED
    // The pin sees the battery voltage divided by BATTERY_DIVIDER (Feather V2: GPIO 35, divider 2)
    uint32_t mv = analogReadMilliVolts(BATTERY_PIN) * BATTERY_DIVIDER;
    int pct = map(mv, BAT_EMPTY_MV, BAT_FULL_MV, 0, 100);
    batteryPct = constrain(pct, 0, 100);
#endif
}

// Button 2 state — wake/howto/config-portal/reset sequence
bool          _btn2WasDown      = false;
unsigned long _btn2DownSince    = 0;
enum Btn2SeqState { SEQ_IDLE, SEQ_GAP_UP, SEQ_STAGE2_DOWN };
Btn2SeqState  _btn2Seq           = SEQ_IDLE;
unsigned long _btn2SeqTimestamp  = 0;
bool          _btn2IgnoreNextRelease = false;   // set by hold-button-while-tapping

// =============================================================
void sendEvent(const char* event, const String& uid, int faction) {
    bool ok = false;
    if (commsMode == MODE_WIFI)
        ok = wifiCheckin(event, uid, faction, batteryPct);
    if (!ok)
        loraSend(event, uid, faction, batteryPct);
}

// =============================================================
// Plays the general "how to play" explanation and wakes the box
// from its dim/sleep LED tier — the short-press action.
void playHowToPlay() {
    markActivity();
    effectScanFlash();
    ledsShow();
    playSystem(SYS_HOW_TO_PLAY);
}

// =============================================================
//  BUTTON LED — lights up when a player needs the button
//    registering a card (pick a team): slow blink
//    while the button is pressed: on (feedback)
//    otherwise: off
// =============================================================
void updateButtonLed(unsigned long now) {
#if BTN_LED_PIN >= 0
    static int last = -1;
    bool on;
    if (digitalRead(BTN_2) == LOW)      on = true;
    else if (state == ST_REGISTER)      on = ((now / 500) % 2 == 0);
    else                                on = false;
    if ((int)on != last) { digitalWrite(BTN_LED_PIN, on ? HIGH : LOW); last = on; }
#endif
}

// Checks BTN_2 every loop iteration and recognises three patterns:
//   Short press (<1s)                  -> play "how to play"
//   Single hold ~3s                     -> open WiFi/Pi-IP config portal (non-blocking)
//   Hold ~8s, release ~2s, hold ~4s     -> full reboot (reset sequence)
// Every stage is evaluated on release (or on the next press, for the
// gap stage) so a long hold can't be misread as the start of the
// reset sequence until it's confirmed by the full pattern.
void checkButton2(unsigned long now) {
    bool down = (digitalRead(BTN_2) == LOW);
    bool pressedEdge  = down && !_btn2WasDown;
    bool releasedEdge = !down && _btn2WasDown;

    if (pressedEdge) _btn2DownSince = now;

    switch (_btn2Seq) {
        case SEQ_IDLE:
            if (releasedEdge && _btn2IgnoreNextRelease) {
                _btn2IgnoreNextRelease = false;      // that press was part of a card tap
            } else if (releasedEdge) {
                unsigned long held = now - _btn2DownSince;

                if (held >= BTN_SHORT_MIN_MS && held < BTN_SHORT_MAX_MS) {
                    if (state == ST_REGISTER) {
                        // While registering a card, a short press = next faction.
                        // (Tap the same card again to confirm.)
                        advanceRegChoice();
                        showFactionOption(regChoice);
                        regStartMs = millis();
                    } else {
                        wifiPortalCancel();     // a short press also closes an open portal
                        playHowToPlay();
                    }

                } else if (held >= BTN_PORTAL_MIN_MS && held <= BTN_PORTAL_MAX_MS) {
                    Serial.println("[BTN2] Opening config portal (box keeps running)");
                    fillRing(makeColor(255,180,0)); ledsShow();
                    delay(250);                 // short yellow flash as feedback
                    wifiOpenConfigPortal();     // returns immediately
                    ledsSetSolid(0);

                } else if (held >= BTN_RESET1_MIN_MS && held <= BTN_RESET1_MAX_MS) {
                    Serial.println("[BTN2] Reset sequence step 1 OK — release ~2s, then hold ~4s");
                    effectRescanFree();
                    _btn2Seq = SEQ_GAP_UP;
                    _btn2SeqTimestamp = now;
                }
            }
            break;

        case SEQ_GAP_UP:
            if (pressedEdge) {
                unsigned long gap = now - _btn2SeqTimestamp;
                if (gap >= BTN_RESET_GAP_MIN_MS && gap <= BTN_RESET_GAP_MAX_MS) {
                    Serial.println("[BTN2] Gap timing OK — hold ~4s to confirm reset");
                    _btn2Seq = SEQ_STAGE2_DOWN;
                } else {
                    Serial.println("[BTN2] Gap timing off — reset sequence cancelled");
                    _btn2Seq = SEQ_IDLE;
                }
            } else if (now - _btn2SeqTimestamp > BTN_RESET_GAP_MAX_MS + 1000) {
                Serial.println("[BTN2] No second press in time — reset sequence expired");
                _btn2Seq = SEQ_IDLE;
            }
            break;

        case SEQ_STAGE2_DOWN:
            if (releasedEdge) {
                unsigned long held2 = now - _btn2DownSince;
                if (held2 >= BTN_RESET2_MIN_MS && held2 <= BTN_RESET2_MAX_MS) {
                    Serial.println("[BTN2] Reset sequence complete -> rebooting");
                    fillRing(makeColor(255,0,0)); ledsShow();
                    delay(400);
                    ESP.restart();
                } else {
                    Serial.println("[BTN2] Final step timing off — reset sequence cancelled");
                }
                _btn2Seq = SEQ_IDLE;
            }
            break;
    }
    _btn2WasDown = down;
}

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
        S.wifiMode = msg.doc["m"]|0; settingsSave();   // checkCommsMode() does the switching
    } else if (cmd == "cards") {
        cardsApplySync(msg.doc.as<JsonVariantConst>());
    } else if (cmd == CMD_RESEND) {
        uint32_t seq = msg.doc["seq"]|0;
        StoredPacket* p = resendFind(seq);
        if (p) loraSendRaw(p->json);
    }
}

// =============================================================
// How full the ring is: LED_RING_COUNT (full) .. 0 (ownership lost).
// The ring stays completely full for DECAY_GRACE_SEC after a scan, then drains
// slowly so that it reaches empty exactly when the decay time (S.decaySec) is over.
#ifndef DECAY_GRACE_SEC
#define DECAY_GRACE_SEC 30
#endif
float calcDecayLevel() {
    if (S.decaySec == 0) return (float)LED_RING_COUNT;
    unsigned long ref = max(ownedSinceMs, lastRescanMs);
    float elapsed = (millis() - ref) / 1000.0f;
    float total = (float)S.decaySec;
    float grace = (float)DECAY_GRACE_SEC;
    if (grace >= total) grace = 0;                 // very short decay time: no grace period
    if (elapsed <= grace) return (float)LED_RING_COUNT;
    if (elapsed >= total) return 0.0f;
    return LED_RING_COUNT * (1.0f - (elapsed - grace) / (total - grace));
}

int calcDecayLeds() {                              // whole LEDs still lit (0 = expired)
    float lv = calcDecayLevel();
    return (lv <= 0.0f) ? 0 : (int)ceilf(lv);
}

bool isRescanFree() {
    return (S.decaySec > 0 && calcDecayLevel() < (float)LED_RING_COUNT);
}

void resetDecay() {
    lastRescanMs = millis(); decayLedsOn = LED_RING_COUNT; markActivity();
}

// =============================================================
// Which team does this card belong to?
//   0 = unknown card, 1-4 = team, 9 = blocked
// On WiFi the Pi is asked (always up to date); otherwise, or when the Pi
// does not answer, the box's own copy of the card table is used.
int cardLookup(const String& uid) {
    uint64_t key = uidKey(uid);
    if (commsMode == MODE_WIFI) {
        int pi = wifiCardQuery(uid);
        if (pi >= 0) {
            if (pi != cardCacheGet(key)) { cardCacheSet(key, pi); cardsSave(); }
            return pi;
        }
    }
    return cardCacheGet(key);
}

void handleScan(NFCCard& card) {
    effectScanFlash(); ledsShow(); markActivity();

    if (card.cardType == CARD_BANKCARD) {
        effectBankCard(); playSystem(SYS_BANKCARD);
        sendEvent(EVT_BANKCARD, card.uidStr, 0); return;
    }

    // Registration running: the same card again = confirm the chosen team.
    // Another card cancels it and is handled as a normal scan below.
    if (state == ST_REGISTER) {
        if (card.uidStr == regUID) { handleRegTap(card); return; }
        state = S.gameActive ? ST_NEUTRAL : ST_IDLE; ledsSetSolid(0);
    }

    int team = cardLookup(card.uidStr);

    // Hold BTN_2 while tapping a known card (no game running) = change its team.
    bool changeTeam = (team >= 1 && team <= 4 && !S.gameActive &&
                       digitalRead(BTN_2) == LOW);

    if (team == 0 || changeTeam) {           // new card: register it right here
        startRegistration(card); return;
    }
    if (team == 9) {                         // blocked on the Pi
        effectBankCard(); playSystem(SYS_FOREIGN_CARD);
        sendEvent(EVT_FOREIGN, card.uidStr, 0); return;
    }
    if (!S.gameActive) {
        playSystem(SYS_NOT_STARTED); return;
    }

    int cardFaction = team;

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
        // Neutral box: neutral line. Owned box: claiming line.
        // The "captured" line follows when this one has finished.
        if (currentFaction == 0) playNeutralScan(faction);
        else playClaiming(faction);
        sendEvent(EVT_CAPTURE, uid, faction);
        completeClaim(true); return;
    }
    claimStartMs = millis(); state = ST_CLAIMING;
    if (currentFaction == 0) playNeutralScan(faction);
    else playClaiming(faction);
}

// Sound and light of a capture belong together:
//   Blue / Red   : short change (2 s / 1.5 s). The "captured" line and the light
//                  change start together.
//   Yellow/Green : long change (20 s). The claiming/neutral line plays now, the light
//                  changes slowly, and the "captured" line is spoken when the change
//                  is complete.
int           _soundDueFaction = 0;      // team whose "captured" line is waiting for the end
unsigned long _soundDueMs      = 0;

void completeClaim(bool afterScanLine) {
    int prev = currentFaction;
    currentFaction = claimFaction;
    ownedSinceMs = lastRescanMs = millis();
    decayLedsOn = LED_RING_COUNT;
    state = ST_OWNED; markActivity();
    bool sayLost = TAKEOVER_PLAY_LOST && prev > 0 && !afterScanLine;
    if (sayLost) playLost(prev);

    bool longChange = (claimFaction == 3 || claimFaction == 4);
    if (longChange) {
        transitionStart(claimFaction, prev, false);            // starts at once
        _soundDueFaction = claimFaction;
        _soundDueMs = millis() + transitionDurationMs(claimFaction);
        if (_soundDueMs == 0) _soundDueMs = 1;
    } else {
        int track = capturedTrack(claimFaction);
        transitionSyncTrack = track;                           // light starts with this sound
        transitionStart(claimFaction, prev, true);
        transitionSyncTrack = track;
        if (sayLost || afterScanLine) queueTrack(track);
        else playTrack(track);
    }
    sendEvent(EVT_CAPTURE, claimUID, claimFaction);
    if (prev > 0) sendEvent(EVT_LOST, claimUID, prev);
}

// Speaks the "captured" line of a yellow/green capture once its colour change is done.
void checkDueSound() {
    if (_soundDueMs == 0 || (long)(millis() - _soundDueMs) < 0) return;
    _soundDueMs = 0;
    if (state == ST_OWNED && currentFaction == _soundDueFaction) queueCaptured(_soundDueFaction);
}

void checkDecayExpiry() {
    if (state != ST_OWNED || S.decaySec == 0) return;
    if (calcDecayLeds() > 0) return;
    sendEvent(EVT_LOST, "", currentFaction);
    playLost(currentFaction); effectLost(currentFaction);
    currentFaction = 0; ownedSinceMs = lastRescanMs = 0;
    state = ST_NEUTRAL;
}

// Default team offered to a new card: a different team every time (1,2,3,4,1,...),
// so players spread over the teams without thinking. The counter is kept over reboots.
// The first value is random, so several boxes do not all start with blue.
int _nextRegTeam = 0;
int pickDefaultRegTeam() {
    if (_nextRegTeam < 1 || _nextRegTeam > 4) {
        Preferences p; p.begin("cbcards", true);
        _nextRegTeam = p.getUChar("nt", 0);
        p.end();
        if (_nextRegTeam < 1 || _nextRegTeam > 4) _nextRegTeam = (int)(esp_random() % 4) + 1;
    }
    int t = _nextRegTeam, n = 0;
    while (isFactionBlocked(t) && n < 4) { t = (t % 4) + 1; n++; }   // skip full teams
    _nextRegTeam = (t % 4) + 1;
    Preferences p; p.begin("cbcards", false);
    p.putUChar("nt", (uint8_t)_nextRegTeam);
    p.end();
    return t;
}

void startRegistration(NFCCard& card) {
    regUID = card.uidStr; regChoice = pickDefaultRegTeam();
    // If BTN_2 is being held for this tap, its release must not count as "next team"
    _btn2IgnoreNextRelease = (digitalRead(BTN_2) == LOW);
    state = ST_REGISTER;
    playSystem(SYS_BLANK_CARD); delay(1800);
    regStartMs = millis();
    effectShowFaction(regChoice);
    queueSystem(SYS_SELECT_BLUE + (regChoice - 1));   // after the "new card" message
}

// Same card tapped again while registering: confirm the team shown.
void handleRegTap(NFCCard& card) {
    if (isFactionBlocked(regChoice)) {
        playSystem(SYS_FACTION_FULL); delay(1500);
        advanceRegChoice(); effectShowFaction(regChoice);
        queueSystem(SYS_SELECT_BLUE + (regChoice - 1));
        regStartMs = millis(); return;
    }
    confirmRegistration();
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
    // Remember it here first, so this box works with the card straight away
    cardCacheSet(uidKey(regUID), regChoice); cardsSave();
    playSystem(SYS_CONFIRMED); delay(1400);
    queueSystem(SYS_HOWTO_BLUE + (regChoice - 1));
    // Tell the Pi (it shares the card with all other boxes)
    bool ok = false;
    if (commsMode == MODE_WIFI) ok = wifiRegisterCard(regUID, regChoice);
    if (!ok) loraSend(EVT_REGISTER, regUID, regChoice);
    state = S.gameActive ? ST_NEUTRAL : ST_IDLE; ledsSetSolid(0);
}

void updateLeds(unsigned long now) {
    decayLedsOn = calcDecayLeds();
    if (state != ST_OWNED) transitionCancel();     // another card / state change ends the colour change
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
            if (transitionRender(now)) { ledsShow(); return; }
            stripIdle(currentFaction, now);
            ringTimerAnimated(calcDecayLevel(), currentFaction, now); break;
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
    Serial.printf("\n=== CaptureBox %s v%s (%s) ===\n",
                  BOX_ID, FIRMWARE_VER, BOARD_NAME);

#if BATTERY_ENABLED
    analogSetPinAttenuation(BATTERY_PIN, ADC_11db);
#endif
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

#if BTN_1 >= 0
    pinMode(BTN_1, INPUT_PULLUP);
    if (digitalRead(BTN_1) == LOW) {
        Serial.println("[Boot] BTN_1 held — resetting WiFi");
        WiFiManager wm; wm.resetSettings();
        Preferences p; p.begin("wifi_creds", false); p.clear(); p.end();
    }
#endif

    ledsSetSolid(3);
    if (!wifiInit()) {
        ledsSetSolid(0);
    } else {
        wifiPollSettings();
        setVolume(S.volume);
    }

    loraApplyTxPower();
    pinMode(BTN_2, INPUT_PULLUP);
#if BTN_LED_PIN >= 0
    pinMode(BTN_LED_PIN, OUTPUT); digitalWrite(BTN_LED_PIN, LOW);
#endif
    cardsLoad();

    state = S.gameActive ? ST_NEUTRAL : ST_IDLE;
    ledsSetSolid(0);
    lastHeartbeat = millis() - S.heartbeatMs + 3000;   // first check-in ~3 s after boot (card sync)

    effectScanFlash(); ledsShow(); delay(250);
    effectScanFlash(); ledsShow();
    markActivity();

    Serial.printf("[Boot] Ready comms=%s pwr=%ddBm\n",
        commsMode == MODE_WIFI ? "WiFi" : _loraReady ? "LoRa" : "offline", S.loraTxPower);
}

// =============================================================
// Keeps the LEDs/state in step when the Pi flips the game on or off through the
// normal WiFi check-in (no separate start command arrives in that case).
bool _prevGameActive = false;
void syncGameState() {
    if (S.gameActive == _prevGameActive) return;
    _prevGameActive = S.gameActive;
    if (S.gameActive) {
        if (state == ST_IDLE) {
            state = (currentFaction > 0) ? ST_OWNED : ST_NEUTRAL;
            markActivity(); effectScanFlash(); ledsShow();
            Serial.println("[Game] Started");
        }
    } else if (state != ST_IDLE && state != ST_REGISTER) {
        effectGameOver(); playSystem(SYS_GAME_OVER); state = ST_IDLE;
        Serial.println("[Game] Stopped");
    }
}

void loop() {
    unsigned long now = millis();

    checkCommsMode(now);
    syncGameState();

    loraReceive();
    if (loraHasCommand()) {
        PiMessage m = loraGetCommand(); handleCommand(m);
    }

    // Commands that arrived with a WiFi check-in reply
    { String raw;
      while (wifiCmdPop(raw)) {
          PiMessage m = parseIncoming(raw);
          if (m.valid) handleCommand(m);
      } }

    updateBattery();

    if (_wifiRestored) { _wifiRestored = false; lastHeartbeat = now - S.heartbeatMs - 1; }
    if (now - lastHeartbeat > S.heartbeatMs) {
        lastHeartbeat = now;
        String hb = buildHeartbeat(currentFaction, batteryPct);
        bool ok = false;
        if (commsMode == MODE_WIFI) {
            ok = wifiCheckin(EVT_HEARTBEAT, "", currentFaction, batteryPct);
            // catch up on the card table quickly (a few cards per reply)
            for (int n = 0; ok && _cardsMore && n < 25; n++)
                ok = wifiCheckin(EVT_HEARTBEAT, "", currentFaction, batteryPct);
        }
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

    checkButton2(now);
    updateButtonLed(now);
    wifiPortalLoop(now);
    audioLoop();

    NFCCard card = nfcPoll();
    if (card.valid) handleScan(card);

    if (state == ST_CLAIMING) {
        if ((now - claimStartMs) >= (unsigned long)S.holdSec * 1000UL)
            completeClaim(false);
    }
    checkDecayExpiry();
    checkDueSound();

    // millis() again (not 'now'): 'now' was taken before the card handling, which
    // takes seconds, so regStartMs can be newer than 'now' and the subtraction would wrap.
    if (state == ST_REGISTER && (millis() - regStartMs > REG_TIMEOUT_MS)) {
        state = ST_NEUTRAL; ledsSetSolid(0);
    }

    if (now - lastLedUpdate > 33) {
        lastLedUpdate = now;
        updateBrightness(now);
        updateLeds(now);
    }

    delay(20);  // simple delay — light sleep removed for Feather V2 reliability
}
