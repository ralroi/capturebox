// File version: 3
// =============================================================
//  CaptureBox — leds.h
//  WS2812B using Adafruit NeoPixel (ESP32-C6 compatible)
//  Replaces FastLED which has ESP32-C6 RMT conflicts
// =============================================================
#pragma once
#include <Adafruit_NeoPixel.h>
#include "config.h"
#include "settings.h"

Adafruit_NeoPixel ring( LED_RING_COUNT,  LED_RING_PIN,  NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel lstrip(LED_STRIP_COUNT, LED_STRIP_PIN, NEO_GRB + NEO_KHZ800);

// Colour constants
const uint32_t COL_OFF    = 0x000000;
const uint32_t COL_WHITE  = 0xFFFFFF;
const uint32_t COL_ORANGE = 0xFF5000;

// Faction colours
const uint32_t FACTION_COLS[5] = {
    0x000000,  // 0 neutral
    0x0050FF,  // 1 Blue
    0xFF1400,  // 2 Red
    0xFFB400,  // 3 Yellow
    0x00DC28,  // 4 Green
};

// Activity tracking
unsigned long _lastActivityMs = 0;
bool          _stripForcedOff = false;
uint8_t       _currentBri     = 80;

// --------------------------------------------------------
//  COLOUR HELPERS
// --------------------------------------------------------
uint32_t makeColor(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

uint32_t dimColor(uint32_t c, float f) {
    if (f <= 0) return 0;
    if (f >= 1) return c;
    return makeColor(((c>>16)&0xFF)*f, ((c>>8)&0xFF)*f, (c&0xFF)*f);
}

uint32_t blendColors(uint32_t c1, uint32_t c2, float t) {
    if (t <= 0) return c1;
    if (t >= 1) return c2;
    uint8_t r1=(c1>>16)&0xFF, g1=(c1>>8)&0xFF, b1=c1&0xFF;
    uint8_t r2=(c2>>16)&0xFF, g2=(c2>>8)&0xFF, b2=c2&0xFF;
    return makeColor(r1+(r2-r1)*t, g1+(g2-g1)*t, b1+(b2-b1)*t);
}

uint32_t hsvColor(uint8_t h, uint8_t s, uint8_t v) {
    return Adafruit_NeoPixel::ColorHSV((uint16_t)h * 256, s, v);
}

uint32_t factionColor(int f) {
    if (f < 0 || f > 4) return COL_WHITE;
    return FACTION_COLS[f];
}

// --------------------------------------------------------
//  FILL HELPERS
// --------------------------------------------------------
void fillRing(uint32_t c) {
    for (int i=0; i<LED_RING_COUNT;  i++) ring.setPixelColor(i, c);
}
void fillStrip(uint32_t c) {
    if (_stripForcedOff) return;
    for (int i=0; i<LED_STRIP_COUNT; i++) lstrip.setPixelColor(i, c);
}
void fillBoth(uint32_t c) {
    fillRing(c);
    for (int i=0; i<LED_STRIP_COUNT; i++) lstrip.setPixelColor(i, c);
}
void ledsShow() { ring.show(); lstrip.show(); }

// --------------------------------------------------------
//  INIT
// --------------------------------------------------------
void ledsInit() {
    ring.begin();
    lstrip.begin();
    ring.setBrightness(S.briActive);
    lstrip.setBrightness(S.briActive);
    fillBoth(COL_OFF);
    ledsShow();
    _lastActivityMs = millis();
}

// --------------------------------------------------------
//  ACTIVITY & BRIGHTNESS TIERS
// --------------------------------------------------------
void markActivity() {
    _lastActivityMs  = millis();
    _stripForcedOff  = false;
    _currentBri      = S.briActive;
    ring.setBrightness(S.briActive);
    lstrip.setBrightness(S.briActive);
}

void updateBrightness(unsigned long now) {
    unsigned long idle = now - _lastActivityMs;
    uint8_t bri;
    if (idle > S.dimSleepMs) {
        bri = S.briSleep;
        if (idle > S.dimSleepMs + 60000UL && !_stripForcedOff) {
            fillStrip(COL_OFF); lstrip.show();
            _stripForcedOff = true;
        }
    } else if (idle > S.dimIdleMs) {
        bri = S.briIdle;
        _stripForcedOff = false;
    } else {
        bri = S.briActive;
        _stripForcedOff = false;
    }
    if (bri != _currentBri) {
        _currentBri = bri;
        ring.setBrightness(bri);
        lstrip.setBrightness(bri);
    }
}

// --------------------------------------------------------
//  RING TIMER (decay indicator)
// --------------------------------------------------------
// level = how full the ring is, 0.0 .. LED_RING_COUNT. The last lit LED fades out
// smoothly (it does not just switch off), so the ring slowly "drains".
void ringTimerAnimated(float level, int faction, unsigned long now) {
    uint32_t col = factionColor(faction);
    if (level <= 2.0f && level > 0.0f) {
        float pulse = (sin(now / 300.0) + 1.0) * 0.5;
        col = dimColor(col, 0.4 + pulse * 0.6);
    }
    for (int i=0; i<LED_RING_COUNT; i++) {
        float b = level - i;                       // 1 = fully lit, 0 = off
        if (b > 1.0f) b = 1.0f;
        if (b < 0.0f) b = 0.0f;
        ring.setPixelColor(i, dimColor(col, 0.04f + 0.96f * b));
    }
}

// --------------------------------------------------------
//  CAPTURE TRANSITION (non-blocking): old colour -> new team colour
//    Blue   : colours the LEDs one after the other, in 2 s
//    Red    : blinks 3 times between red and the old colour, then stays red
//    Yellow : slow fade from the old colour to yellow, 20 s
//    Green  : swaps the LEDs one by one (scattered order), all green after 20 s
//  The box keeps scanning while this runs.
//  Times can be changed in config.h (TR_*).
// --------------------------------------------------------
#ifndef TR_BLUE_MS
#define TR_BLUE_MS    4000
#endif
#ifndef TR_YELLOW_MS
#define TR_YELLOW_MS  20000
#endif
#ifndef TR_GREEN_MS
#define TR_GREEN_MS   20000
#endif
#ifndef TR_RED_BLINKS
#define TR_RED_BLINKS 5
#endif
#define TR_RED_SEG_MS 300           // length of one red / old-colour flash

struct CaptureTransition {
    bool          active  = false;
    bool          pending = false;  // waiting for the captured sound to start
    int           faction = 0;
    uint32_t      oldCol  = 0;
    unsigned long startMs = 0;
    unsigned long armedMs = 0;
    int           step    = 1;      // scatter step for the strip (green)
};
CaptureTransition _tr;

// Sound that starts the colour change (blue/red). audio.h calls transitionBegin()
// when this track starts playing. -1 = none.
int transitionSyncTrack = -1;
#define TR_SYNC_TIMEOUT_MS 8000UL   // start anyway if that sound never starts

// How long the colour change of a team takes (ms)
unsigned long transitionDurationMs(int faction) {
    switch (faction) {
        case 1:  return TR_BLUE_MS;
        case 2:  return (unsigned long)(2 * TR_RED_BLINKS + 1) * TR_RED_SEG_MS;
        case 3:  return TR_YELLOW_MS;
        default: return TR_GREEN_MS;
    }
}

static int _gcdInt(int a, int b) { while (b) { int t = a % b; a = b; b = t; } return a; }

void transitionCancel() { _tr.active = false; _tr.pending = false; transitionSyncTrack = -1; }

// Start drawing the change now (called when the matching sound starts).
void transitionBegin() {
    if (!_tr.active || !_tr.pending) return;
    _tr.pending = false;
    _tr.startMs = millis();
    transitionSyncTrack = -1;
}

// waitForSound = true: keep showing the old colour until transitionBegin() is called.
void transitionStart(int faction, int prevFaction, bool waitForSound = false) {
    _stripForcedOff = false;
    _tr.active  = true;
    _tr.pending = waitForSound;
    _tr.faction = faction;
    _tr.oldCol  = (prevFaction > 0) ? factionColor(prevFaction) : COL_OFF;
    _tr.startMs = _tr.armedMs = millis();
    if (!waitForSound) transitionSyncTrack = -1;
    int s = (int)(LED_STRIP_COUNT * 0.618f); if (s < 1) s = 1;
    while (_gcdInt(s, LED_STRIP_COUNT) != 1) s++;
    _tr.step = s;
}

// Fade of one LED: it starts changing when the overall progress p reaches its
// position pos (0..1) and is done one "slot" (1/total) later.
static uint32_t _waveColor(float p, float pos, int total, uint32_t from, uint32_t to) {
    float k = (p - pos) * total;
    if (k < 0) k = 0; if (k > 1) k = 1;
    return blendColors(from, to, k);
}

// Draws ring + strip for the running transition. Returns false when there is none
// (or it just finished), so the caller draws the normal display.
bool transitionRender(unsigned long /*now*/) {
    if (!_tr.active) return false;
    // Use a fresh clock: the caller's 'now' was taken before the card handling and can be
    // older than startMs, which would make (now - startMs) wrap around and cancel the effect.
    unsigned long now = millis();
    uint32_t nw = factionColor(_tr.faction), od = _tr.oldCol;
    if (_tr.pending) {                                // old colour until the sound starts
        if (now - _tr.armedMs > TR_SYNC_TIMEOUT_MS) transitionBegin();
        else {
            fillRing(od);
            if (!_stripForcedOff) fillStrip(od);
            return true;
        }
    }
    unsigned long t = now - _tr.startMs;
    unsigned long dur = transitionDurationMs(_tr.faction);
    if (t >= dur) { transitionCancel(); return false; }
    float p = (float)t / (float)dur;

    if (_tr.faction == 2) {                          // red: red, old, red, old, ..., red
        uint32_t c = ((t / TR_RED_SEG_MS) % 2 == 0) ? nw : od;
        fillRing(c);
        if (!_stripForcedOff) fillStrip(c);
        return true;
    }
    if (_tr.faction == 3) {                          // yellow: slow fade (smooth ease)
        float e = p * p * (3.0f - 2.0f * p);
        uint32_t c = blendColors(od, nw, e);
        fillRing(c);
        if (!_stripForcedOff) fillStrip(c);
        return true;
    }
    for (int i = 0; i < LED_RING_COUNT; i++) {       // blue (in order) / green (scattered)
        int rank = (_tr.faction == 4) ? (i * 3) % LED_RING_COUNT : i;   // 3 and 8 share no factor
        ring.setPixelColor(i, _waveColor(p, (float)rank / LED_RING_COUNT, LED_RING_COUNT, od, nw));
    }
    if (!_stripForcedOff) {
        for (int j = 0; j < LED_STRIP_COUNT; j++) {
            int rank = (_tr.faction == 4) ? (j * _tr.step) % LED_STRIP_COUNT : j;
            lstrip.setPixelColor(j, _waveColor(p, (float)rank / LED_STRIP_COUNT, LED_STRIP_COUNT, od, nw));
        }
    }
    return true;
}

// --------------------------------------------------------
//  STRIP EFFECTS (non-blocking, call from loop)
// --------------------------------------------------------
void stripNeutral(unsigned long now) {
    if (_stripForcedOff) return;
    float b = (sin(now / 2000.0) + 1.0) * 0.15;
    uint32_t dim = makeColor(b*30, b*30, b*30);
    for (int i=0; i<LED_STRIP_COUNT; i++) lstrip.setPixelColor(i, dim);
}

void stripIdle(int faction, unsigned long now) {
    if (_stripForcedOff) return;
    uint32_t col = factionColor(faction);
    int pos = (now / 80) % LED_STRIP_COUNT;
    for (int i=0; i<LED_STRIP_COUNT; i++) {
        float d = abs(i - (int)pos);
        if (d > LED_STRIP_COUNT / 2) d = LED_STRIP_COUNT - d;
        lstrip.setPixelColor(i, dimColor(col, max(0.0f,1.0f-d/5.0f) * 0.5));
    }
}

void stripClaiming(int faction, float progress, unsigned long now) {
    if (_stripForcedOff) return;
    uint32_t col = factionColor(faction);
    int filled = (int)(LED_STRIP_COUNT * progress / 2);
    for (int i=0; i<LED_STRIP_COUNT; i++) {
        if (i < filled || i >= LED_STRIP_COUNT - filled)
            lstrip.setPixelColor(i, col);
        else
            lstrip.setPixelColor(i, dimColor(col,(sin(now/300.0)+1.0)*0.1));
    }
}

// --------------------------------------------------------
//  BLOCKING EFFECTS
// --------------------------------------------------------
void effectScanFlash() {
    _stripForcedOff = false;
    ring.setBrightness(180); lstrip.setBrightness(180);
    fillBoth(COL_WHITE); ledsShow(); delay(70);
    ring.setBrightness(S.briActive); lstrip.setBrightness(S.briActive);
}

void effectCaptured(int faction) {
    _stripForcedOff = false;
    uint32_t col = factionColor(faction);
    for (int f=0; f<4; f++) {
        ring.setBrightness(200); lstrip.setBrightness(200);
        fillBoth(f%2==0 ? col : COL_WHITE); ledsShow(); delay(100);
    }
    ring.setBrightness(S.briActive); lstrip.setBrightness(S.briActive);
    for (int i=0; i<LED_STRIP_COUNT; i++) {
        lstrip.setPixelColor(i, col); lstrip.show(); delay(18);
    }
    fillRing(col); ledsShow();
}

void effectLost(int faction) {
    uint32_t col = factionColor(faction);
    for (int i=LED_STRIP_COUNT-1; i>=0; i--) {
        lstrip.setPixelColor(i, COL_OFF); lstrip.show(); delay(20);
    }
    for (int b=S.briActive; b>=0; b-=4) {
        ring.setBrightness(b); fillRing(col); ring.show(); delay(18);
    }
    ring.setBrightness(S.briActive);
    fillRing(COL_OFF); ledsShow();
}

void effectRescanFree() {
    fillRing(makeColor(0,160,0)); ring.show(); delay(200);
}

void effectRescanPenalty() {
    for (int f=0; f<3; f++) {
        fillRing(f%2==0 ? makeColor(180,0,0) : COL_OFF);
        ring.show(); delay(140);
    }
}

void effectYellowTransition(int prev) {
    _stripForcedOff = false;
    uint32_t s = (prev==1)?FACTION_COLS[1]:(prev==2)?FACTION_COLS[2]:COL_WHITE;
    uint32_t m = (prev==1)?makeColor(0,200,100):COL_ORANGE;
    uint32_t e = FACTION_COLS[3];
    for (int i=0; i<=100; i++) { fillBoth(blendColors(s,m,i/100.0)); ledsShow(); delay(18); }
    delay(250);
    for (int i=0; i<=100; i++) { fillBoth(blendColors(m,e,i/100.0)); ledsShow(); delay(18); }
}

void effectGreenTakeover() {
    _stripForcedOff = false;
    for (int i=0; i<LED_STRIP_COUNT; i++) {
        lstrip.setPixelColor(i, FACTION_COLS[4]); lstrip.show(); delay(28);
    }
    fillRing(FACTION_COLS[4]); ledsShow(); delay(180);
    for (int i=0; i<LED_RING_COUNT; i++) {
        ring.setPixelColor(i, COL_OFF); ring.show(); delay(35);
    }
    fillRing(FACTION_COLS[4]); ledsShow();
}

void effectBankCard() {
    uint32_t purple = makeColor(100,0,160);
    for (int i=0; i<LED_RING_COUNT; i++) {
        fillRing(COL_OFF);
        ring.setPixelColor(i, purple);
        ring.setPixelColor((i+4)%LED_RING_COUNT, purple);
        ring.show(); delay(55);
    }
    fillRing(COL_OFF); ring.show();
}

void effectHeartbeat() {
    ring.setPixelColor(0, COL_WHITE); ring.show(); delay(25);
    ring.setPixelColor(0, COL_OFF);   ring.show();
}

void effectGameOver() {
    _stripForcedOff = false;
    for (int h=0; h<256; h++) {
        for (int i=0; i<LED_RING_COUNT;  i++) ring.setPixelColor(i,  hsvColor((h+i*32)%256,255,180));
        for (int i=0; i<LED_STRIP_COUNT; i++) lstrip.setPixelColor(i, hsvColor((h+i*14)%256,255,180));
        ledsShow(); delay(10);
    }
    for (int b=S.briActive; b>=0; b-=3) {
        ring.setBrightness(b); lstrip.setBrightness(b); ledsShow(); delay(18);
    }
    fillBoth(COL_OFF);
    ring.setBrightness(S.briActive); lstrip.setBrightness(S.briActive);
    ledsShow();
}

void effectShowFaction(int faction) {
    _stripForcedOff = false;
    uint32_t col = factionColor(faction);
    fillRing(col);
    for (int i=0; i<LED_STRIP_COUNT; i++)
        lstrip.setPixelColor(i, i<LED_STRIP_COUNT/2 ? col : COL_OFF);
    ledsShow();
}

void ledsSetSolid(int faction) {
    _stripForcedOff = false;
    uint32_t col = (faction==0) ? COL_OFF : factionColor(faction);
    fillBoth(col); ledsShow();
}
