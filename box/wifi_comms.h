// File version: 3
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
#include <esp_wifi.h>
#include "comms.h"
#include "lora_comms.h"

CommsMode commsMode    = MODE_WIFI;
bool    _wifiConnected = false;
String  _piBase        = "http://" + String(PI_HOST) + ":" + String(PI_PORT);
bool    _ntpSynced     = false;
int     _wifiRSSI      = 0;
unsigned long _lastWifiCheck = 0;

// --------------------------------------------------------
//  NTP TIME
// --------------------------------------------------------
// Starts the clock sync in the background (does not wait for the answer).
void timeStart() { configTime(3600, 3600, "pool.ntp.org", "time.nist.gov"); }

void ntpSync() {
    timeStart();
    struct tm ti; int t=0;
    while (!getLocalTime(&ti) && t++<10) delay(500);
    _ntpSynced = getLocalTime(&ti);
    if (_ntpSynced) Serial.printf("[NTP] %02d:%02d\n", ti.tm_hour, ti.tm_min);
}

int getCurrentHour() {
    struct tm ti;
    return getLocalTime(&ti, 0) ? ti.tm_hour : -1;
}

// --------------------------------------------------------
//  WIFI INIT (WiFiManager captive portal)
// --------------------------------------------------------
// The network that worked last, kept in memory for reconnecting.
static String _netSsid = "", _netPass = "";
static void wifiRemember() { _netSsid = WiFi.SSID(); _netPass = WiFi.psk(); }

bool wifiInit() {
    // Network saved by the setup portal: needed when WiFi is not there at start-up
    WiFi.mode(WIFI_STA);
    wifi_config_t wc;
    if (esp_wifi_get_config(WIFI_IF_STA, &wc) == ESP_OK) {
        char s[33] = {0}, k[65] = {0};
        memcpy(s, wc.sta.ssid, 32); memcpy(k, wc.sta.password, 64);
        _netSsid = s; _netPass = k;
    }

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
            _wifiConnected=true; _wifiRSSI=WiFi.RSSI(); wifiRemember();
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
        _wifiConnected=true; _wifiRSSI=WiFi.RSSI(); wifiRemember();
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
    Serial.println("[WiFi] Not connected — will keep trying");
    return false;
}

// --------------------------------------------------------
//  AUTO MODE SWITCHING
//  WiFi lost, or too weak while LoRa works -> LoRa. From then on WiFi is tried
//  again regularly, without blocking the game, until it is back.
//  Without a working LoRa radio the box never leaves a weak WiFi network.
// --------------------------------------------------------
#define WIFI_LOST_MS         20000UL   // this long without WiFi = lost
#define WIFI_TRY_MS          15000UL   // how long one attempt may take
#define WIFI_RETRY_MS        30000UL   // pause between attempts, no LoRa radio
#define WIFI_RETRY_LORA_MS   60000UL   // pause between attempts, LoRa takes over

bool wifiPortalActive();               // defined below

bool _wifiRestored = false;            // set when WiFi came back: loop() checks in at once
static unsigned long _wifiLostMs  = 0; // when the connection dropped (0 = not lost)
static unsigned long _wifiTryMs   = 0; // when the running attempt started
static unsigned long _wifiPauseMs = 0; // start of the pause between two attempts
static unsigned long _wifiPause   = 0; // length of that pause (0 = try now)
static bool _wifiTrying  = false;
static bool _wifiWasWeak = false;      // left WiFi because of a weak signal
static bool _wifiAltNet  = false;      // attempts alternate between the two known networks

static void _wifiOff() { WiFi.disconnect(); WiFi.mode(WIFI_OFF); _wifiConnected = false; _wifiTrying = false; }
static void _wifiPauseFor(unsigned long now, unsigned long ms) { _wifiPauseMs = now; _wifiPause = ms; }

static void _wifiStartTry(unsigned long now) {
    Preferences p; p.begin("wifi_creds", true);
    String ssid = p.getString("ssid", ""), pass = p.getString("pass", "");
    p.end();
    // Two networks can be known: the last one that worked and the one sent by the Pi.
    if (_netSsid.length() && (!ssid.length() || !_wifiAltNet)) { ssid = _netSsid; pass = _netPass; }
    _wifiAltNet = !_wifiAltNet;
    if (!ssid.length()) { _wifiPauseFor(now, WIFI_RETRY_LORA_MS); return; }   // nothing known yet
    Serial.println("[WiFi] Trying to reconnect");
    WiFi.persistent(false);            // do not write to flash at every attempt
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());
    _wifiTryMs = now; _wifiTrying = true;
}

void checkCommsMode(unsigned long now) {
    if (wifiPortalActive()) { _wifiTrying = false; _wifiPause = 0; _wifiLostMs = 0; return; }

    if (S.wifiMode==2 && _loraReady) {
        if (commsMode!=MODE_LORA_FORCED) {
            _wifiOff();
            commsMode=MODE_LORA_FORCED;
            Serial.println("[Comms] Forced LoRa");
        }
        return;
    }
    if (commsMode==MODE_LORA_FORCED) { // no longer forced: go back to WiFi
        commsMode=MODE_LORA; _wifiWasWeak=false; _wifiPause=0;
    }

    bool canLora = _loraReady && S.wifiMode==0;    // may a weak signal send us to LoRa?
    bool up = (WiFi.status()==WL_CONNECTED);

    if (commsMode==MODE_WIFI) {
        if (!up) {
            if (_wifiLostMs==0) { _wifiLostMs = now ? now : 1; return; }
            if (now-_wifiLostMs < WIFI_LOST_MS) return;
            _wifiLostMs=0; _wifiOff(); commsMode=MODE_LORA;
            _wifiWasWeak=false; _wifiPause=0;      // first attempt right away
            Serial.println("[Comms] WiFi lost");
            return;
        }
        _wifiLostMs=0;
        if (now-_lastWifiCheck < WIFI_CHECK_MS) return;
        _lastWifiCheck=now;
        _wifiRSSI=WiFi.RSSI();
        if (canLora && _wifiRSSI<S.rssiPoor) {
            _wifiOff(); commsMode=MODE_LORA;
            _wifiWasWeak=true; _wifiPauseFor(now, WIFI_CHECK_MS);
            Serial.printf("[Comms] RSSI %d poor -> LoRa\n",_wifiRSSI);
        }
        return;
    }

    // On LoRa (or offline): keep trying to get WiFi back
    if (_wifiTrying && up) {
        _wifiTrying=false;
        _wifiRSSI=WiFi.RSSI();
        if (canLora && _wifiRSSI < (_wifiWasWeak ? S.rssiGood : S.rssiPoor)) {
            Serial.printf("[Comms] WiFi still weak (%d), staying on LoRa\n",_wifiRSSI);
            _wifiOff(); _wifiWasWeak=true; _wifiPauseFor(now, WIFI_CHECK_MS);
            return;
        }
        wifiRemember();
        _wifiConnected=true; commsMode=MODE_WIFI;
        _wifiWasWeak=false; _wifiAltNet=false; _wifiLostMs=0; _lastWifiCheck=now;
        _wifiRestored=true;
        timeStart();
        Serial.printf("[Comms] WiFi is back, RSSI %d\n",_wifiRSSI);
    } else if (_wifiTrying) {
        if (now-_wifiTryMs < WIFI_TRY_MS) return;
        _wifiOff();
        _wifiPauseFor(now, _loraReady ? WIFI_RETRY_LORA_MS : WIFI_RETRY_MS);
    } else if (_wifiPause==0 || now-_wifiPauseMs >= _wifiPause) {
        _wifiStartTry(now);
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
        if (_wifiConnected) { commsMode=MODE_WIFI; _wifiRSSI=WiFi.RSSI(); wifiRemember(); }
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
        wifiRemember(); timeStart();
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
