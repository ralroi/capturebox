// File version: 2
// =============================================================
//  CaptureBox — lora_comms.h
//  SX1276 LoRa via SPI — compact protocol
// =============================================================
#pragma once
#include <SPI.h>
#include <LoRa.h>
#include "comms.h"

bool _loraReady = false;
PiMessage _loraCmd = {"",false};

bool loraInit() {
    SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);
    LoRa.setPins(LORA_CS, LORA_RST, LORA_IRQ);
    if (!LoRa.begin(LORA_FREQ)) {
        // Chip number: 12 = SX1276 answers. 00 or FF = nothing on the SPI wires.
        SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
        digitalWrite(LORA_CS, LOW);
        SPI.transfer(0x42); uint8_t id = SPI.transfer(0x00);
        digitalWrite(LORA_CS, HIGH);
        SPI.endTransaction();
        Serial.printf("[LoRa] Init failed — check wiring (chip number %02X, expected 12)\n", id);
        return false;
    }
    LoRa.setSpreadingFactor(10);
    LoRa.setSignalBandwidth(125E3);
    LoRa.setCodingRate4(5);
    LoRa.setSyncWord(0x12);
    LoRa.enableCrc();
    LoRa.setTxPower(S.loraTxPower);
    _loraReady = true;
    Serial.printf("[LoRa] Ready %ddBm\n", S.loraTxPower);
    return true;
}

void loraApplyTxPower() {
    if (_loraReady) LoRa.setTxPower(S.loraTxPower);
}

bool loraSendRaw(const String& json) {
    if (!_loraReady) return false;
    LoRa.beginPacket();
    LoRa.write(0x00); LoRa.write(0x00); LoRa.write(18);
    LoRa.write((uint8_t)(LORA_ADDRESS>>8));
    LoRa.write((uint8_t)(LORA_ADDRESS&0xFF));
    LoRa.write(18);
    LoRa.print(json);
    bool ok = LoRa.endPacket();
    Serial.printf("[LoRa] TX: %s\n", json.c_str());
    return ok;
}

bool loraSend(const char* event, const String& uid, int faction, int bat=-1) {
    return loraSendRaw(buildPacket(event, uid, faction, bat));
}

void loraReceive() {
    if (!_loraReady) return;
    int sz = LoRa.parsePacket();
    if (!sz) return;
    for (int i=0; i<6&&LoRa.available(); i++) LoRa.read();
    String in="";
    while (LoRa.available()) in += (char)LoRa.read();
    if (!in.length()) return;
    Serial.printf("[LoRa] RX: %s\n", in.c_str());
    _loraCmd = parseIncoming(in);
}

bool loraHasCommand()  { return _loraCmd.valid; }

PiMessage loraGetCommand() {
    PiMessage m = _loraCmd; _loraCmd.valid=false; return m;
}

void loraRetryPending(unsigned long now) {
    if (!_loraReady) return;   // no LoRa radio: nothing to retry
    for (int i=0; i<RESEND_BUF_SIZE; i++) {
        StoredPacket& p = _resendBuf[i];
        if (!p.seq || p.tries>=RESEND_MAX_TRIES) continue;
        if (now-p.lastTryMs < RESEND_INTERVAL_MS) continue;
        Serial.printf("[LoRa] Resend seq %d try %d\n", p.seq, p.tries+1);
        loraSendRaw(p.json);
        p.tries++; p.lastTryMs=now;
    }
}
