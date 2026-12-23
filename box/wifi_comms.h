// File version: 2
// =============================================================
//  CaptureBox — wifi_comms.h
//  WiFiManager captive portal + auto WiFi/LoRa switching
// =============================================================
#pragma once
#include "cards.h"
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
// Commands the Pi sends in a check-in reply (game start/stop, reboot, settings ...).
// They are kept here and run from loop() by wifiCmdPop() + handleCommand().
#define WIFI_CMD_Q 4
static String _wifiCmdQ[WIFI_CMD_Q];
static int    _wifiCmdN = 0;
bool wifiCmdPop(String& out) {
    if (_wifiCmdN == 0) return false;
    out = _wifiCmdQ[0];
    for (int i = 1; i < _wifiCmdN; i++) _wifiCmdQ[i-1] = _wifiCmdQ[i];
    _wifiCmdN--;
    return true;
}

// Team the Pi reported for the last "qry" lookup (-1 = no answer)
int _wifiCardReply = -1;

bool wifiCheckin(const char* event, const String& uid,
                 int faction, int bat=-1) {
    if (commsMode!=MODE_WIFI || !_wifiConnected) return false;
    // store=false: WiFi packets are not kept for LoRa re-sending
    // A heartbeat also tells the Pi the firmware version, connection and WiFi signal.
    String json;
    if (strcmp(event, EVT_HEARTBEAT) == 0) {
        _wifiRSSI = WiFi.RSSI();
        json = buildHeartbeat(faction, bat);
    } else {
        json = buildPacket(event, uid, faction, bat, false);
    }
    HTTPClient http;
    http.begin(_piBase+"/api/v1/checkin");
    http.addHeader("Content-Type","application/json");
    http.setTimeout(5000);
    int code=http.POST(json);
    if (code!=200) { http.end(); return false; }
    String resp=http.getString(); http.end();
    StaticJsonDocument<3072> doc;
    if (!deserializeJson(doc,resp)) {
        if (!doc["cfg"].isNull()) settingsApply(doc["cfg"]);
        { String g = String(doc["game"]|"off"); S.gameActive = (g=="on" || g=="active"); }
        _cardsMore = false;
        if (!doc["cs"].isNull()) cardsApplySync(doc["cs"]);
        _wifiCardReply = doc["cf"].is<int>() ? doc["cf"].as<int>() : -1;
        JsonArray cmds = doc["commands"].as<JsonArray>();
        for (JsonVariant c : cmds) {
            if (_wifiCmdN >= WIFI_CMD_Q) break;
            String s; serializeJson(c, s);
            _wifiCmdQ[_wifiCmdN++] = s;
        }
    }
    return true;
}

// Ask the Pi which team a card belongs to. Returns 0 unknown, 1-4 team,
// 9 blocked, or -1 when the Pi did not answer (use the local copy instead).
int wifiCardQuery(const String& uid) {
    _wifiCardReply = -1;
    if (!wifiCheckin("qry", uid, 0)) return -1;
    return _wifiCardReply;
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
        { String g = String(doc["game"]|"off"); S.gameActive = (g=="on" || g=="active"); }
    }
}

// --------------------------------------------------------
//  REGISTER CARD
// --------------------------------------------------------
bool wifiRegisterCard(const String& uid, int faction) {
    if (commsMode!=MODE_WIFI || !_wifiConnected) return false;
    String json=buildPacket(EVT_REGISTER, uid, faction, -1, false);
    HTTPClient http;
    http.begin(_piBase+"/api/v1/register_card");
    http.addHeader("Content-Type","application/json");
    int code=http.POST(json); http.end();
    return (code==200);
}

// --------------------------------------------------------
//  ON-DEMAND CONFIG PORTAL (non-blocking)
//  Opened by holding BTN_2 for ~3 seconds (see .ino).
//  The box keeps running the game while the portal is open.
//  It closes by itself after 2 minutes, when settings are saved,
//  or when BTN_2 is pressed briefly.
// --------------------------------------------------------
static WiFiManager*          _wmPortal      = nullptr;
static WiFiManagerParameter* _piParamP      = nullptr;
static bool                  _portalActive  = false;
static bool                  _portalSaved   = false;
static unsigned long         _portalStartMs = 0;
#define PORTAL_TIMEOUT_MS 120000UL

bool wifiPortalActive() { return _portalActive; }

void wifiPortalClose(bool applyChanges) {
    if (!_portalActive) return;
    if (applyChanges && _piParamP) {
        String newip = String(_piParamP->getValue());
        newip.trim();
        if (newip.length() > 6) {
            _piBase = "http://" + newip + ":" + String(PI_PORT);
            Preferences p; p.begin("wifi_creds", false);
            p.putString("pi_ip", newip); p.end();
            Serial.printf("[WiFi] Pi address set to %s\n", _piBase.c_str());
        }
    }
    if (_wmPortal) { _wmPortal->stopConfigPortal(); delete _wmPortal; _wmPortal = nullptr; }
    if (_piParamP) { delete _piParamP; _piParamP = nullptr; }
    _portalActive = false;
    if (WiFi.status() == WL_CONNECTED) {
        _wifiConnected = true; _wifiRSSI = WiFi.RSSI();
        commsMode = MODE_WIFI;
        ntpSync();
    }
}

void wifiOpenConfigPortal() {
    if (_portalActive) return;
    Serial.println("[WiFi] Opening config portal (box keeps running)");
    Preferences p; p.begin("wifi_creds", true);
    String pip = p.getString("pi_ip", PI_HOST);
    p.end();

    _wmPortal = new WiFiManager();
    _wmPortal->setConfigPortalBlocking(false);
    _wmPortal->setSaveConfigCallback([]() { _portalSaved = true; });
    _piParamP = new WiFiManagerParameter("pi_ip", "Pi IP address", pip.c_str(), 40);
    _wmPortal->addParameter(_piParamP);

    _portalSaved   = false;
    _portalStartMs = millis();
    _portalActive  = true;
    _wmPortal->startConfigPortal(AP_NAME, AP_PASSWORD);   // returns immediately
}

// Call this every loop() iteration.
void wifiPortalLoop(unsigned long now) {
    if (!_portalActive) return;
    bool done = _wmPortal->process();
    if (done || _portalSaved) {
        Serial.println("[WiFi] Portal finished");
        wifiPortalClose(true);
    } else if (now - _portalStartMs > PORTAL_TIMEOUT_MS) {
        Serial.println("[WiFi] Portal timed out — no changes");
        wifiPortalClose(false);
    }
}

void wifiPortalCancel() {
    if (!_portalActive) return;
    Serial.println("[WiFi] Portal cancelled");
    wifiPortalClose(false);
}
