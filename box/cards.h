// File version: 2
// =============================================================
//  CaptureBox — cards.h
//  The box's copy of the Pi's card table: card ID -> team.
//
//  Cards are never written to. A card is only recognised by its
//  ID. The Pi keeps the master table; every box keeps a copy in
//  flash (so scanning also works with no connection at all) and
//  the Pi sends changes over WiFi or LoRa.
//
//  Team numbers: 1 Blue, 2 Red, 3 Yellow, 4 Green, 9 = blocked,
//  0 = unknown card (not in the table).
// =============================================================
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>

#define CARD_CACHE_MAX 250        // 250 cards x 9 bytes = 2250 bytes of flash

uint32_t cardVersion  = 0;        // newest Pi card revision this box knows
bool     _cardsMore   = false;    // Pi says: there is more to send, ask again now

static uint64_t _ckey[CARD_CACHE_MAX];
static uint8_t  _cteam[CARD_CACHE_MAX];
static int      _cn = 0;

// "04-D4-C6-A8-8C-26-81" or "04D4C6A88C2681" -> number (up to 7 bytes)
uint64_t uidKey(const String& s) {
    uint64_t k = 0;
    for (unsigned i = 0; i < s.length(); i++) {
        char c = s[i]; int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else continue;                       // skip '-' ':' ' '
        k = (k << 4) | (uint64_t)d;
    }
    return k;
}

static int _cardIndex(uint64_t key) {
    for (int i = 0; i < _cn; i++) if (_ckey[i] == key) return i;
    return -1;
}

// Team of a card from the local copy (0 = not in the table)
int cardCacheGet(uint64_t key) {
    int i = _cardIndex(key);
    return (i < 0) ? 0 : _cteam[i];
}

// team 0 removes the card
void cardCacheSet(uint64_t key, int team) {
    int i = _cardIndex(key);
    if (team == 0) {
        if (i >= 0) { _cn--; _ckey[i] = _ckey[_cn]; _cteam[i] = _cteam[_cn]; }
        return;
    }
    if (i >= 0) { _cteam[i] = (uint8_t)team; return; }
    if (_cn >= CARD_CACHE_MAX) {             // full: drop the oldest entry
        for (int j = 1; j < _cn; j++) { _ckey[j-1] = _ckey[j]; _cteam[j-1] = _cteam[j]; }
        _cn--;
    }
    _ckey[_cn] = key; _cteam[_cn] = (uint8_t)team; _cn++;
}

void cardsSave() {
    static uint8_t buf[CARD_CACHE_MAX * 9];
    for (int i = 0; i < _cn; i++) {
        memcpy(buf + i * 9, &_ckey[i], 8);
        buf[i * 9 + 8] = _cteam[i];
    }
    Preferences p; p.begin("cbcards", false);
    p.putUInt("ver", cardVersion);
    // putBytes() ignores an empty list, so the old cards would be back after a restart
    if (_cn > 0) p.putBytes("tab", buf, _cn * 9);
    else if (p.isKey("tab")) p.remove("tab");
    p.putUChar("fmt", 1);
    p.end();
}

void cardsLoad() {
    static uint8_t buf[CARD_CACHE_MAX * 9];
    Preferences p; p.begin("cbcards", true);
    cardVersion = p.getUInt("ver", 0);
    size_t n = p.getBytesLength("tab");
    _cn = 0;
    if (n > 0 && n % 9 == 0 && n <= sizeof(buf) && p.getBytes("tab", buf, n) == n) {
        _cn = n / 9;
        for (int i = 0; i < _cn; i++) {
            memcpy(&_ckey[i], buf + i * 9, 8);
            _cteam[i] = buf[i * 9 + 8];
        }
    }
    // Saved by firmware before 1.0.7: the list can hold cards that were removed on the
    // Pi. Ask the Pi once for all changes again.
    if (p.getUChar("fmt", 0) < 1) cardVersion = 0;
    p.end();
    Serial.printf("[Cards] %d cards in local copy, revision %u\n", _cn, (unsigned)cardVersion);
}

// Apply a change list from the Pi.
//   {"r":<revision>, "l":[["04D4C6A88C2681",1], ...], "mc":0/1, "rs":0/1}
// Same format over WiFi (key "cs" in the check-in reply) and LoRa (command "cards").
void cardsApplySync(JsonVariantConst d) {
    if (d.isNull()) return;
    if ((int)(d["rs"] | 0)) {                // Pi database was reset: start over
        _cn = 0; cardVersion = 0; _cardsMore = false;
        cardsSave();
        Serial.println("[Cards] Pi reset its card table - local copy cleared");
        return;
    }
    JsonArrayConst list = d["l"].as<JsonArrayConst>();
    int applied = 0;
    for (JsonVariantConst v : list) {
        JsonArrayConst e = v.as<JsonArrayConst>();
        const char* u = e[0] | "";
        int team = e[1] | 0;
        if (strlen(u) < 8) continue;
        cardCacheSet(uidKey(String(u)), team);
        applied++;
    }
    uint32_t r = d["r"] | 0;
    if (r > cardVersion) cardVersion = r;
    _cardsMore = ((int)(d["mc"] | 0)) != 0;
    cardsSave();
    Serial.printf("[Cards] +%d cards, revision %u%s\n", applied, (unsigned)cardVersion,
                  _cardsMore ? " (more to come)" : "");
}
