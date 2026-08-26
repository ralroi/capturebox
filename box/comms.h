// =============================================================
//  CaptureBox — comms.h
//  Compact LoRa protocol, HMAC-SHA256, sequence counter
// =============================================================
#pragma once
#include <ArduinoJson.h>
#include <Preferences.h>
#include "config.h"
#include "settings.h"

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
//  HMAC-SHA256 (mbedtls — built into ESP32 Arduino core)
// --------------------------------------------------------
#include "mbedtls/md.h"

String computeHMAC(const String& msg) {
    String sec = HMAC_SECRET;
    uint8_t r[32];
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
    mbedtls_md_hmac_starts(&ctx,(const uint8_t*)sec.c_str(),sec.length());
    mbedtls_md_hmac_update(&ctx,(const uint8_t*)msg.c_str(),msg.length());
    mbedtls_md_hmac_finish(&ctx,r);
    mbedtls_md_free(&ctx);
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
    StaticJsonDocument<200> doc;
    doc["b"]=BOX_ID; doc["e"]="hb";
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
    StaticJsonDocument<512> doc;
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
