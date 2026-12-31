// File version: 2
// =============================================================
//  CaptureBox — nfc.h
//  PN532 NFC over I²C — POLLING mode (more reliable than IRQ)
//  Cards are identified by their ID only. Nothing is ever read from
//  or written to a card's memory.
// =============================================================
#pragma once
#include <Wire.h>
#include <Adafruit_PN532.h>
#include "config.h"

// The two numbers are the IRQ and RESET pins (not SDA/SCL). Neither is wired: -1.
Adafruit_PN532 nfc(-1, -1);

bool     _nfcReady = false;
uint32_t _lastUID  = 0;
unsigned long _lastScanMs = 0;
#define NFC_DEBOUNCE_MS 1500
#define NFC_POLL_TIMEOUT 50  // ms — how long readPassiveTargetID waits

#define CARD_UNKNOWN   0
#define CARD_NTAG      1
#define CARD_MIFARE    2
#define CARD_BANKCARD  3

struct NFCCard {
    uint32_t uid;
    String   uidStr;
    int      cardType;
    bool     valid;
};

// Start-up help: which devices answer on the two reader wires?
static void i2cReport() {
    int n = 0;
    for (uint8_t a = 8; a < 120; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) { Serial.printf("[I2C] Device at 0x%02X\n", a); n++; }
    }
    if (!n) Serial.println("[I2C] Nothing answers on SDA/SCL (the reader should be at 0x24)");
}

bool nfcInit() {
    Wire.begin(NFC_SDA, NFC_SCL);
    nfc.begin();
    uint32_t ver = nfc.getFirmwareVersion();
    if (!ver) {
        Serial.println("[NFC] PN532 not found — check wiring and DIP switches (Elechouse: channel 1 ON, channel 2 OFF)");
        i2cReport();
        return false;
    }
    Serial.printf("[NFC] PN532 v%d.%d\n", (ver>>16)&0xFF, (ver>>8)&0xFF);
    nfc.SAMConfig();
    _nfcReady = true;
    Serial.println("[NFC] Ready (polling mode)");
    return true;
}

// The Adafruit library keeps the answer of the last card poll in this global buffer
// (declared in Adafruit_PN532.cpp). Byte 11 is the card's SAK.
extern byte pn532_packetbuffer[];

// Bank cards, phones and similar cards are "ISO 14443-4" cards: bit 0x20 of the SAK
// is set. Game cards (NTAG, MIFARE Classic/Ultralight) never have it.
// A 4-byte ID starting with 0x08 is a random ID that changes every time, so it can't
// identify anything either.
// Set REJECT_ISO14443_4 to 0 in config.h if you want such cards (e.g. DESFire tokens).
#ifndef REJECT_ISO14443_4
#define REJECT_ISO14443_4 1
#endif
int detectCardType(uint8_t* uid, uint8_t uidLen, uint8_t sak) {
#if REJECT_ISO14443_4
    if (sak & 0x20) return CARD_BANKCARD;
#endif
    if (uidLen == 4 && uid[0] == 0x08) return CARD_BANKCARD;
    return (uidLen == 7) ? CARD_NTAG : CARD_MIFARE;
}

NFCCard nfcPoll() {
    NFCCard r = {0, "", CARD_UNKNOWN, false};
    if (!_nfcReady) return r;

    uint8_t uid[7];
    uint8_t uidLen = 0;
    // Polling read with short timeout — non-blocking enough for loop()
    bool found = nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A,
                                          uid, &uidLen,
                                          NFC_POLL_TIMEOUT);
    if (!found) return r;
    uint8_t sak = pn532_packetbuffer[11];      // read right after the poll

    uint32_t uidInt = 0;
    String uidStr = "";
    for (int i = 0; i < uidLen; i++) {
        uidInt = (uidInt << 8) | uid[i];
        if (i) uidStr += "-";
        if (uid[i] < 0x10) uidStr += "0";
        uidStr += String(uid[i], HEX);
    }
    uidStr.toUpperCase();

    unsigned long now = millis();
    if (uidInt == _lastUID && (now - _lastScanMs) < NFC_DEBOUNCE_MS) return r;
    _lastUID = uidInt;
    _lastScanMs = now;

    int ctype = detectCardType(uid, uidLen, sak);

    Serial.printf("[NFC] %s type=%d sak=%02X\n", uidStr.c_str(), ctype, sak);
    r = {uidInt, uidStr, ctype, true};
    return r;
}
