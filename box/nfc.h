// =============================================================
//  CaptureBox — nfc.h
//  PN532 NFC over I²C — POLLING mode (more reliable than IRQ)
//  Card protection: never writes to foreign cards
// =============================================================
#pragma once
#include <Wire.h>
#include <Adafruit_PN532.h>
#include "config.h"

Adafruit_PN532 nfc(NFC_SDA, NFC_SCL);

bool     _nfcReady = false;
uint32_t _lastUID  = 0;
unsigned long _lastScanMs = 0;
#define NFC_DEBOUNCE_MS 1500
#define NFC_POLL_TIMEOUT 50  // ms — how long readPassiveTargetID waits

#define CARD_UNKNOWN   0
#define CARD_NTAG      1
#define CARD_MIFARE    2
#define CARD_BANKCARD  3

#define CARD_STATUS_BLANK    0
#define CARD_STATUS_GAME     1
#define CARD_STATUS_FOREIGN  2

struct NFCCard {
    uint32_t uid;
    String   uidStr;
    int      cardType;
    int      cardStatus;
    bool     valid;
};

bool nfcInit() {
    Wire.begin(NFC_SDA, NFC_SCL);
    nfc.begin();
    uint32_t ver = nfc.getFirmwareVersion();
    if (!ver) {
        Serial.println("[NFC] PN532 not found — check wiring and DIP switches");
        return false;
    }
    Serial.printf("[NFC] PN532 v%d.%d\n", (ver>>16)&0xFF, (ver>>8)&0xFF);
    nfc.SAMConfig();
    _nfcReady = true;
    Serial.println("[NFC] Ready (polling mode)");
    return true;
}

int detectCardType(uint8_t* uid, uint8_t uidLen) {
    uint8_t rats[] = {0xE0, 0x80};
    uint8_t resp[20]; uint8_t rlen = 20;
    if (nfc.inDataExchange(rats, 2, resp, &rlen)) return CARD_BANKCARD;
    return (uidLen == 7) ? CARD_NTAG : CARD_MIFARE;
}

int getCardStatus() {
    uint8_t p4[4], p6[4];
    if (nfc.ntag2xx_ReadPage(NFC_PAGE_FACTION, p6)) {
        if (p6[1] == 0xCB) return CARD_STATUS_GAME;
        if (p6[0]||p6[1]||p6[2]||p6[3]) return CARD_STATUS_FOREIGN;
    }
    if (nfc.ntag2xx_ReadPage(NFC_PAGE_HEADER, p4)) {
        if (p4[0] == 0x03) return CARD_STATUS_FOREIGN;
        if (p4[0] != 0x00 && p4[0] != 0xFF) return CARD_STATUS_FOREIGN;
    }
    return CARD_STATUS_BLANK;
}

NFCCard nfcPoll() {
    NFCCard r = {0, "", CARD_UNKNOWN, CARD_STATUS_BLANK, false};
    if (!_nfcReady) return r;

    uint8_t uid[7];
    uint8_t uidLen = 0;
    // Polling read with short timeout — non-blocking enough for loop()
    bool found = nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A,
                                          uid, &uidLen,
                                          NFC_POLL_TIMEOUT);
    if (!found) return r;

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

    int ctype  = detectCardType(uid, uidLen);
    int status = (ctype == CARD_BANKCARD) ? CARD_STATUS_FOREIGN : getCardStatus();

    Serial.printf("[NFC] %s type=%d status=%d\n",
                  uidStr.c_str(), ctype, status);
    r = {uidInt, uidStr, ctype, status, true};
    return r;
}

int nfcReadFaction() {
    uint8_t data[4];
    if (!nfc.ntag2xx_ReadPage(NFC_PAGE_FACTION, data)) return 0;
    if (data[1] != 0xCB) return 0;
    if (data[0] < 1 || data[0] > 4) return 0;
    return data[0];
}

bool nfcWriteFaction(int faction) {
    if (faction < 1 || faction > 4) return false;
    uint8_t header[4] = {0xCB, 0xAA, 0x03, 0x00};
    if (!nfc.ntag2xx_WritePage(NFC_PAGE_HEADER, header)) return false;
    uint8_t data[4] = {(uint8_t)faction, 0xCB, 0x00, 0x00};
    if (!nfc.ntag2xx_WritePage(NFC_PAGE_FACTION, data)) return false;
    Serial.printf("[NFC] Wrote faction %d\n", faction);
    return true;
}

bool nfcEraseCard() {
    uint8_t blank[4] = {0, 0, 0, 0};
    return nfc.ntag2xx_WritePage(NFC_PAGE_HEADER, blank) &&
           nfc.ntag2xx_WritePage(NFC_PAGE_FACTION, blank);
}
