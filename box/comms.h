// File version: 1
// =============================================================
//  CaptureBox — comms.h
//  Compact LoRa protocol, HMAC-SHA256, sequence counter
// =============================================================
#pragma once
#include <ArduinoJson.h>
#include <Preferences.h>
#include "config.h"
#include "settings.h"
#include "cards.h"

// --------------------------------------------------------
//  SEQUENCE COUNTER (NVS-persisted)
// --------------------------------------------------------
uint32_t _txSeq = 0;

void seqLoad() {
    Preferences p; p.begin("cbseq",true);
    _txSeq = p.getUInt("seq",0); p.end();
}
void seqSave() {
    Preferences p; p.begin("cbseq",false);
    p.putUInt("seq",_txSeq); p.end();
}
uint32_t seqNext() {
    _txSeq++;
    if (_txSeq % 10 == 0) seqSave();
    return _txSeq;
}

// --------------------------------------------------------
//  RESEND BUFFER
// --------------------------------------------------------
#define RESEND_BUF_SIZE    5
#define RESEND_INTERVAL_MS 5000
#define RESEND_MAX_TRIES   3

struct StoredPacket {
    uint32_t seq;
    String   json;
    uint8_t  tries;
    unsigned long lastTryMs;
};
StoredPacket _resendBuf[RESEND_BUF_SIZE];
int _resendHead = 0;

void resendStore(uint32_t seq, const String& json) {
    _resendBuf[_resendHead] = {seq, json, 0, millis()};
    _resendHead = (_resendHead+1) % RESEND_BUF_SIZE;
}
StoredPacket* resendFind(uint32_t seq) {
    for (int i=0; i<RESEND_BUF_SIZE; i++)
        if (_resendBuf[i].seq == seq) return &_resendBuf[i];
    return nullptr;
}

// --------------------------------------------------------
//  HMAC-SHA256
//  Built from plain SHA-256 (mbedtls_md_starts/update/finish) on purpose:
//  newer ESP32 Arduino cores no longer expose mbedtls_md_hmac_*().
//  Standard HMAC: H((K^opad) || H((K^ipad) || msg)), 64-byte block.
// --------------------------------------------------------
#include "mbedtls/md.h"

static void _sha256Two(const uint8_t* a, size_t al, const uint8_t* b, size_t bl, uint8_t out[32]) {
    mbedtls_md_context_t c;
    mbedtls_md_init(&c);
    mbedtls_md_setup(&c, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0);
    mbedtls_md_starts(&c);
    mbedtls_md_update(&c, a, al);
    if (bl) mbedtls_md_update(&c, b, bl);
    mbedtls_md_finish(&c, out);
    mbedtls_md_free(&c);
}

String computeHMAC(const String& msg) {
    String sec = HMAC_SECRET;
    uint8_t k[64] = {0};
    if (sec.length() > 64) _sha256Two((const uint8_t*)sec.c_str(), sec.length(), nullptr, 0, k);
    else memcpy(k, sec.c_str(), sec.length());
    uint8_t ipad[64], opad[64], inner[32], r[32];
    for (int i = 0; i < 64; i++) { ipad[i] = k[i] ^ 0x36; opad[i] = k[i] ^ 0x5c; }
    _sha256Two(ipad, 64, (const uint8_t*)msg.c_str(), msg.length(), inner);
    _sha256Two(opad, 64, inner, 32, r);
    char buf[9];
    sprintf(buf,"%02x%02x%02x%02x",r[0],r[1],r[2],r[3]);
    return String(buf);
}

// --------------------------------------------------------
//  BUILD PACKET
// --------------------------------------------------------
String buildPacket(const char* event, const String& uid, int faction,
                   int bat=-1, bool store=true) {
    uint32_t seq = seqNext();
    char f = factionLetter(faction);
    String sig = computeHMAC(String(BOX_ID)+event+f+uid+String(seq));
    StaticJsonDocument<256> doc;
    doc["b"]=BOX_ID; doc["e"]=event;
    doc["f"]=String(f); doc["u"]=uid;
    doc["seq"]=seq; doc["sig"]=sig;
    if (bat>=0) doc["bat"]=bat;
    doc["cv"]=cardVersion;          // card table revision this box knows
    String json; serializeJson(doc,json);
    if (store) resendStore(seq,json);
    return json;
}

// --------------------------------------------------------
//  BUILD HEARTBEAT (extended with comms info)
// --------------------------------------------------------
extern CommsMode commsMode;
extern int _wifiRSSI;

String buildHeartbeat(int faction, int bat) {
    uint32_t seq = seqNext();
    char f = factionLetter(faction);
    String sig = computeHMAC(String(BOX_ID)+"hb"+f+String(seq));
    StaticJsonDocument<256> doc;
    doc["b"]=BOX_ID; doc["e"]="hb";
    doc["cv"]=cardVersion;
    doc["f"]=String(f); doc["bat"]=bat;
    doc["seq"]=seq; doc["sig"]=sig; doc["fw"]=FIRMWARE_VER;
    doc["cm"] = (commsMode==MODE_WIFI)?"w":(commsMode==MODE_LORA_FORCED)?"lf":"l";
    if (commsMode==MODE_WIFI) doc["wr"]=_wifiRSSI;
    String json; serializeJson(doc,json);
    return json;
}

// --------------------------------------------------------
//  PARSE INCOMING COMMAND
// --------------------------------------------------------
struct PiMessage {
    String command;
    bool   valid;
    StaticJsonDocument<768> doc;
};

PiMessage parseIncoming(const String& raw) {
    PiMessage m = {"",false};
    if (deserializeJson(m.doc,raw)) return m;
    const char* t = m.doc["b"]|"ALL";
    if (strcmp(t,BOX_ID)!=0 && strcmp(t,"ALL")!=0) return m;
    m.command = m.doc["c"]|"";
    m.valid = (m.command.length()>0);
    return m;
}
