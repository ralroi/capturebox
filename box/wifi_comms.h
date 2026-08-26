// =============================================================
//  CaptureBox — wifi_comms.h
//  WiFiManager captive portal + auto WiFi/LoRa switching
// =============================================================
#pragma once
#include <WiFi.h>
#include <WiFiManager.h>
#include <HTTPClient.h>
#include <time.h>
#include "comms.h"

CommsMode commsMode    = MODE_WIFI;
bool    _wifiConnected = false;
String  _piBase        = "http://" + String(PI_HOST) + ":" + String(PI_PORT);
bool    _ntpSynced     = false;
int     _wifiRSSI      = 0;
unsigned long _lastWifiCheck = 0;

// --------------------------------------------------------
//  NTP TIME
// --------------------------------------------------------
void ntpSync() {
    configTime(3600, 3600, "pool.ntp.org", "time.nist.gov");
    struct tm ti; int t=0;
    while (!getLocalTime(&ti) && t++<10) delay(500);
    _ntpSynced = getLocalTime(&ti);
    if (_ntpSynced) Serial.printf("[NTP] %02d:%02d\n", ti.tm_hour, ti.tm_min);
}

int getCurrentHour() {
    if (!_ntpSynced) return -1;
    struct tm ti;
    return getLocalTime(&ti) ? ti.tm_hour : -1;
}

// --------------------------------------------------------
//  WIFI INIT (WiFiManager captive portal)
// --------------------------------------------------------
bool wifiInit() {
    // Try saved custom credentials first
    Preferences p; p.begin("wifi_creds",true);
    String ssid = p.getString("ssid","");
    String pass = p.getString("pass","");
    String pip  = p.getString("pi_ip","");
    p.end();

    if (pip.length()>6) _piBase="http://"+pip+":"+String(PI_PORT);

    if (ssid.length()>0) {
        WiFi.begin(ssid.c_str(), pass.c_str());
        int t=0;
        while (WiFi.status()!=WL_CONNECTED && t++<20) delay(500);
        if (WiFi.status()==WL_CONNECTED) {
            _wifiConnected=true; _wifiRSSI=WiFi.RSSI();
            Serial.printf("[WiFi] Connected RSSI=%d\n",_wifiRSSI);
            ntpSync(); return true;
        }
    }

    WiFiManager wm;
    wm.setConfigPortalTimeout(120);
    WiFiManagerParameter piParam("pi_ip","Pi IP address",PI_HOST,16);
    wm.addParameter(&piParam);

    bool ok = wm.autoConnect(AP_NAME, AP_PASSWORD);
    if (ok) {
        _wifiConnected=true; _wifiRSSI=WiFi.RSSI();
        String newip = String(piParam.getValue());
        if (newip.length()>6) {
            _piBase="http://"+newip+":"+String(PI_PORT);
            Preferences p2; p2.begin("wifi_creds",false);
            p2.putString("pi_ip",newip); p2.end();
        }
        Serial.printf("[WiFi] Portal OK RSSI=%d Pi=%s\n",_wifiRSSI,_piBase.c_str());
        ntpSync(); return true;
    }
    commsMode=MODE_LORA;
    Serial.println("[WiFi] Not connected — LoRa fallback");
    return false;
}

// --------------------------------------------------------
//  AUTO MODE SWITCHING
// --------------------------------------------------------
void checkCommsMode(unsigned long now) {
    if (S.wifiMode==2) {
        if (commsMode!=MODE_LORA_FORCED) {
            WiFi.disconnect(); WiFi.mode(WIFI_OFF);
            commsMode=MODE_LORA_FORCED;
            Serial.println("[Comms] Forced LoRa");
        }
        return;
    }
    if (now-_lastWifiCheck < WIFI_CHECK_MS) return;
    _lastWifiCheck=now;

    if (WiFi.status()!=WL_CONNECTED) {
        if (commsMode==MODE_WIFI) {
            WiFi.mode(WIFI_OFF); _wifiConnected=false;
            commsMode=MODE_LORA;
            Serial.println("[Comms] WiFi lost → LoRa");
        }
        return;
    }
    _wifiRSSI=WiFi.RSSI();
    if (_wifiRSSI<S.rssiPoor && commsMode==MODE_WIFI) {
        WiFi.disconnect(); WiFi.mode(WIFI_OFF);
        _wifiConnected=false; commsMode=MODE_LORA;
        Serial.printf("[Comms] RSSI %d poor → LoRa\n",_wifiRSSI);
    } else if (_wifiRSSI>S.rssiGood && commsMode==MODE_LORA) {
        WiFi.mode(WIFI_STA); WiFi.reconnect(); delay(2000);
        _wifiConnected=(WiFi.status()==WL_CONNECTED);
        if (_wifiConnected) { commsMode=MODE_WIFI; Serial.printf("[Comms] RSSI %d → WiFi\n",_wifiRSSI); }
    }
}

// --------------------------------------------------------
//  UPDATE WIFI CREDENTIALS (via LoRa command)
// --------------------------------------------------------
void updateWifiCredentials(const String& ssid, const String& pass,
                           const String& piip) {
    Preferences p; p.begin("wifi_creds",false);
    if (ssid.length()>0) p.putString("ssid",ssid);
    if (pass.length()>0) p.putString("pass",pass);
    if (piip.length()>6) {
        p.putString("pi_ip",piip);
        _piBase="http://"+piip+":"+String(PI_PORT);
    }
    p.end();
    if (ssid.length()>0) {
        WiFi.disconnect(); delay(300);
        WiFi.begin(ssid.c_str(), pass.c_str());
        int t=0;
        while (WiFi.status()!=WL_CONNECTED && t++<20) delay(500);
        _wifiConnected=(WiFi.status()==WL_CONNECTED);
        if (_wifiConnected) { commsMode=MODE_WIFI; _wifiRSSI=WiFi.RSSI(); }
    }
}

// --------------------------------------------------------
//  HTTP CHECK-IN
// --------------------------------------------------------
bool wifiCheckin(const char* event, const String& uid,
                 int faction, int bat=-1) {
    if (commsMode!=MODE_WIFI || !_wifiConnected) return false;
    String json = buildPacket(event, uid, faction, bat);
    HTTPClient http;
    http.begin(_piBase+"/api/v1/checkin");
    http.addHeader("Content-Type","application/json");
    http.setTimeout(5000);
    int code=http.POST(json);
    if (code!=200) { http.end(); return false; }
    String resp=http.getString(); http.end();
    StaticJsonDocument<512> doc;
    if (!deserializeJson(doc,resp)) {
        if (!doc["cfg"].isNull()) settingsApply(doc["cfg"]);
        S.gameActive=(String(doc["game"]|"off")=="on");
    }
    return true;
}

// --------------------------------------------------------
//  SETTINGS POLL
// --------------------------------------------------------
void wifiPollSettings() {
    if (commsMode!=MODE_WIFI || !_wifiConnected) return;
    HTTPClient http;
    http.begin(_piBase+"/api/v1/status");
    http.setTimeout(5000);
    if (http.GET()!=200) { http.end(); return; }
    String resp=http.getString(); http.end();
    StaticJsonDocument<512> doc;
    if (!deserializeJson(doc,resp)) {
        if (!doc["cfg"].isNull()) settingsApply(doc["cfg"]);
        S.gameActive=(String(doc["game"]|"off")=="on");
    }
}

// --------------------------------------------------------
//  REGISTER CARD
// --------------------------------------------------------
bool wifiRegisterCard(const String& uid, int faction) {
    if (commsMode!=MODE_WIFI || !_wifiConnected) return false;
    String json=buildPacket(EVT_REGISTER, uid, faction);
    HTTPClient http;
    http.begin(_piBase+"/api/v1/register_card");
    http.addHeader("Content-Type","application/json");
    int code=http.POST(json); http.end();
    return (code==200);
}
