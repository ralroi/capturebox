// File version: 1
// =============================================================
//  CaptureBox — settings.h
//  Runtime settings stored in NVS flash
//  Updated from Pi via WiFi or LoRa
// =============================================================
#pragma once
#include <Preferences.h>
#include <ArduinoJson.h>
#include "config.h"

struct BoxSettings {
    int      volume        = DEFAULT_VOLUME;
    int      silentFrom    = DEFAULT_SILENT_FROM;
    int      silentUntil   = DEFAULT_SILENT_UNTIL;
    int      briActive     = LED_BRI_ACTIVE;
    int      briIdle       = LED_BRI_IDLE;
    int      briSleep      = LED_BRI_SLEEP;
    uint32_t dimIdleMs     = DIM_IDLE_MS;
    uint32_t dimSleepMs    = DIM_SLEEP_MS;
    uint32_t holdSec       = DEFAULT_HOLD_SEC;
    uint32_t decaySec      = DEFAULT_DECAY_SEC;
    uint32_t cooldownSec   = DEFAULT_COOLDOWN_SEC;
    bool     greenInstant  = DEFAULT_GREEN_INSTANT;
    bool     gameActive    = false;
    char     scenario[20]  = "classic";
    uint8_t  loraTxPower   = DEFAULT_LORA_POWER;
    uint32_t heartbeatMs   = DEFAULT_HB_SEC * 1000UL;
    int      rssiGood      = WIFI_RSSI_GOOD;
    int      rssiPoor      = WIFI_RSSI_POOR;
    uint8_t  wifiMode      = 0;  // 0=auto 1=wifi 2=lora
    bool     factionBlocked[5] = {false,false,false,false,false};
};

BoxSettings S;

// --------------------------------------------------------
//  NVS LOAD / SAVE
// --------------------------------------------------------
void settingsLoad() {
    Preferences p;
    p.begin("cb", true);
    S.volume       = p.getInt("vol",    DEFAULT_VOLUME);
    S.silentFrom   = p.getInt("sil_f",  DEFAULT_SILENT_FROM);
    S.silentUntil  = p.getInt("sil_u",  DEFAULT_SILENT_UNTIL);
    S.briActive    = p.getInt("bri_a",  LED_BRI_ACTIVE);
    S.briIdle      = p.getInt("bri_i",  LED_BRI_IDLE);
    S.briSleep     = p.getInt("bri_s",  LED_BRI_SLEEP);
    S.dimIdleMs    = p.getUInt("dim_i", DIM_IDLE_MS);
    S.dimSleepMs   = p.getUInt("dim_s", DIM_SLEEP_MS);
    S.holdSec      = p.getUInt("hold",  DEFAULT_HOLD_SEC);
    S.decaySec     = p.getUInt("decay", DEFAULT_DECAY_SEC);
    S.cooldownSec  = p.getUInt("cool",  DEFAULT_COOLDOWN_SEC);
    S.greenInstant = p.getBool("g_inst",DEFAULT_GREEN_INSTANT);
    S.loraTxPower  = p.getInt("lpwr",   DEFAULT_LORA_POWER);
    S.heartbeatMs  = p.getUInt("hb_ms", DEFAULT_HB_SEC * 1000UL);
    S.rssiGood     = p.getInt("rssi_g", WIFI_RSSI_GOOD);
    S.rssiPoor     = p.getInt("rssi_p", WIFI_RSSI_POOR);
    S.wifiMode     = p.getInt("wifi_m", 0);
    String scn     = p.getString("scn", "classic");
    strncpy(S.scenario, scn.c_str(), 19);
    p.end();
    Serial.printf("[Settings] hold=%ds decay=%ds hb=%ds wifi_m=%d\n",
        S.holdSec, S.decaySec, S.heartbeatMs/1000, S.wifiMode);
}

void settingsSave() {
    Preferences p;
    p.begin("cb", false);
    p.putInt("vol",    S.volume);
    p.putInt("sil_f",  S.silentFrom);
    p.putInt("sil_u",  S.silentUntil);
    p.putInt("bri_a",  S.briActive);
    p.putInt("bri_i",  S.briIdle);
    p.putInt("bri_s",  S.briSleep);
    p.putUInt("dim_i", S.dimIdleMs);
    p.putUInt("dim_s", S.dimSleepMs);
    p.putUInt("hold",  S.holdSec);
    p.putUInt("decay", S.decaySec);
    p.putUInt("cool",  S.cooldownSec);
    p.putBool("g_inst",S.greenInstant);
    p.putInt("lpwr",   S.loraTxPower);
    p.putUInt("hb_ms", S.heartbeatMs);
    p.putInt("rssi_g", S.rssiGood);
    p.putInt("rssi_p", S.rssiPoor);
    p.putInt("wifi_m", S.wifiMode);
    p.putString("scn", S.scenario);
    p.end();
}

// --------------------------------------------------------
//  APPLY settings from Pi (JsonVariant — works with doc["cfg"])
// --------------------------------------------------------
bool settingsApply(JsonVariant doc) {
    bool changed = false;
    if (doc["vol"].is<int>())    { S.volume      = doc["vol"];              changed=true; }
    if (doc["sil_f"].is<int>())  { S.silentFrom  = doc["sil_f"];           changed=true; }
    if (doc["sil_u"].is<int>())  { S.silentUntil = doc["sil_u"];           changed=true; }
    if (doc["bri_a"].is<int>())  { S.briActive   = doc["bri_a"];           changed=true; }
    if (doc["bri_i"].is<int>())  { S.briIdle     = doc["bri_i"];           changed=true; }
    if (doc["bri_s"].is<int>())  { S.briSleep    = doc["bri_s"];           changed=true; }
    if (doc["dim_i"].is<int>())  { S.dimIdleMs   = (uint32_t)doc["dim_i"].as<int>()*1000; changed=true; }
    if (doc["dim_s"].is<int>())  { S.dimSleepMs  = (uint32_t)doc["dim_s"].as<int>()*1000; changed=true; }
    if (doc["hold"].is<int>())   { S.holdSec     = doc["hold"];            changed=true; }
    if (doc["decay"].is<int>())  { S.decaySec    = doc["decay"];           changed=true; }
    if (doc["cool"].is<int>())   { S.cooldownSec = doc["cool"];            changed=true; }
    if (doc["g_inst"].is<bool>()){ S.greenInstant= doc["g_inst"];          changed=true; }
    if (doc["lora_pwr"].is<int>()){ S.loraTxPower= doc["lora_pwr"];        changed=true; }
    if (doc["hb"].is<int>())     { S.heartbeatMs = (uint32_t)doc["hb"].as<int>()*1000; changed=true; }
    if (doc["rssi_g"].is<int>()) { S.rssiGood    = doc["rssi_g"];          changed=true; }
    if (doc["rssi_p"].is<int>()) { S.rssiPoor    = doc["rssi_p"];          changed=true; }
    if (doc["wifi_m"].is<int>()) { S.wifiMode    = doc["wifi_m"];          changed=true; }
    if (!doc["game"].isNull())   {
        { String g = String(doc["game"].as<const char*>()); S.gameActive = (g == "on" || g == "active"); }
        changed=true;
    }
    if (!doc["scn"].isNull())    {
        strncpy(S.scenario, doc["scn"].as<const char*>(), 19);
        changed=true;
    }
    if (!doc["blk"].isNull()) {
        for (int i=1;i<=4;i++) S.factionBlocked[i]=false;
        JsonArrayConst arr = doc["blk"].as<JsonArrayConst>();
        for (JsonVariantConst v : arr) {
            char c = v.as<String>()[0];
            if(c=='B') S.factionBlocked[1]=true;
            if(c=='R') S.factionBlocked[2]=true;
            if(c=='Y') S.factionBlocked[3]=true;
            if(c=='G') S.factionBlocked[4]=true;
        }
        changed=true;
    }
    if (changed) settingsSave();
    return changed;
}

// --------------------------------------------------------
//  HELPERS
// --------------------------------------------------------
char factionLetter(int f) {
    switch(f){ case 1:return 'B'; case 2:return 'R';
               case 3:return 'Y'; case 4:return 'G'; default:return 'N'; }
}
int factionFromLetter(char c) {
    switch(c){ case 'B':return 1; case 'R':return 2;
               case 'Y':return 3; case 'G':return 4; default:return 0; }
}
bool isFactionBlocked(int f) {
    return (f>=1 && f<=4) ? S.factionBlocked[f] : false;
}
bool isSilentHour(int h) {
    if (h<0) return false;
    int f=S.silentFrom, u=S.silentUntil;
    return (f<u) ? (h>=f && h<u) : (h>=f || h<u);
}
