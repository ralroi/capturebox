// File version: 1
// =============================================================
//  CaptureBox — audio.h
//  DFPlayer Mini on UART2
//
//  SD CARD — single /mp3/ folder:
//  /mp3/0001-0040  game sounds
//  /mp3/0050-0066  system sounds (your 000a-000q renamed)
//
//  000a→0050  000b→0051  000c→0052  000d→0053
//  000e→0054  000f→0055  000g→0056  000h→0057
//  000i→0058  000j→0059  000k→0060  000l→0061
//  000m→0062  000n→0063  000o→0064  000p→0065
//  000q→0066
// =============================================================
#pragma once

// Forward declaration — getCurrentHour is defined in wifi_comms.h
// which is included after audio.h in the main .ino
int getCurrentHour();

#include <HardwareSerial.h>
#include <DFRobotDFPlayerMini.h>
#include "config.h"
#include "settings.h"

// UART number for the DFPlayer: 2 on the Feather V2, 1 on the ESP32-C6 (it has no UART2).
#ifndef DFPLAYER_UART_NUM
#define DFPLAYER_UART_NUM 2
#endif
HardwareSerial dfSerial(DFPLAYER_UART_NUM);
DFRobotDFPlayerMini dfPlayer;
bool _audioReady = false;

// --------------------------------------------------------
//  GAME TRACK OFFSETS (per faction block of 10)
// --------------------------------------------------------
#define EVT_CLAIMING_1    1
#define EVT_CLAIMING_2    2
#define EVT_CLAIMING_3    3
#define EVT_CAPTURED_1    4
#define EVT_CAPTURED_2    5
#define EVT_LOST_1        6
#define EVT_LOST_2        7
#define EVT_RESCAN_1      8
#define EVT_RESCAN_2      9
#define EVT_NEUTRAL_SCAN 10

// Takeover of an owned box: 0 = only the new owner's "captured" line,
// 1 = first the old owner's "lost" line, then "captured".
#define TAKEOVER_PLAY_LOST 0

inline int factionBase(int f) { return (f-1)*10; }

// --------------------------------------------------------
//  SYSTEM TRACKS (/mp3/0050-0066)
// --------------------------------------------------------
#define SYS_HOW_TO_PLAY   50   // 000a
#define SYS_BLANK_CARD    51   // 000b
#define SYS_SELECT_BLUE   52   // 000c
#define SYS_SELECT_RED    53   // 000d
#define SYS_SELECT_YELLOW 54   // 000e
#define SYS_SELECT_GREEN  55   // 000f
#define SYS_CONFIRMED     56   // 000g
#define SYS_HOWTO_BLUE    57   // 000h
#define SYS_HOWTO_RED     58   // 000i
#define SYS_HOWTO_YELLOW  59   // 000j
#define SYS_HOWTO_GREEN   60   // 000k
#define SYS_BANKCARD      61   // 000l
#define SYS_FACTION_FULL  62   // 000m
#define SYS_NOT_STARTED   63   // 000n
#define SYS_GAME_OVER     64   // 000o
#define SYS_BEING_CLAIMED 65   // 000p
#define SYS_FOREIGN_CARD  66   // 000q

// --------------------------------------------------------
//  INIT
// --------------------------------------------------------
bool audioInit() {
    dfSerial.begin(9600, SERIAL_8N1, DFPLAYER_RX, DFPLAYER_TX);
    delay(1000);
    if (!dfPlayer.begin(dfSerial)) {
        Serial.println("[Audio] DFPlayer not found");
        _audioReady = false;
        return false;
    }
    dfPlayer.setTimeOut(500);
    dfPlayer.volume(S.volume);
    dfPlayer.EQ(DFPLAYER_EQ_NORMAL);
    dfPlayer.outputDevice(DFPLAYER_DEVICE_SD);
    _audioReady = true;
    Serial.printf("[Audio] Ready vol=%d\n", S.volume);
    return true;
}

// --------------------------------------------------------
//  PLAY — game tracks respect silent hours
//  System tracks (>= 50) always play
//
//  playTrack()  = play now, cutting off whatever is playing
//  queueTrack() = play after the current sound has finished
//  audioLoop()  = must be called from loop()
// --------------------------------------------------------
#define AUDIO_QUEUE_SIZE     4
#define AUDIO_MIN_PLAY_MS  800     // ignore late/double "finished" messages
#define AUDIO_MAX_PLAY_MS  30000UL // move on if "finished" never arrives

int  _queue[AUDIO_QUEUE_SIZE];
int  _queueLen = 0;
bool _playing  = false;
unsigned long _playStartMs = 0;

bool _audioAllowed(int track) {
    if (!_audioReady) return false;
    if (track < 50 && isSilentHour(getCurrentHour())) {
        Serial.printf("[Audio] Silent — skip %d\n", track);
        return false;
    }
    return true;
}

void _startTrack(int track) {
    if (track == transitionSyncTrack) transitionBegin();   // LED colour change starts with this sound
    while (dfPlayer.available()) dfPlayer.read();   // drop old messages
    dfPlayer.volume(S.volume);
    dfPlayer.playMp3Folder(track);   // plays /mp3/NNNN.mp3 by file name (not by copy order)
    _playing = true;
    _playStartMs = millis();
    Serial.printf("[Audio] Play %d\n", track);
}

void playTrack(int track) {
    if (!_audioAllowed(track)) { if (track == transitionSyncTrack) transitionBegin(); return; }
    _queueLen = 0;
    _startTrack(track);
}

void queueTrack(int track) {
    if (!_audioAllowed(track)) { if (track == transitionSyncTrack) transitionBegin(); return; }
    if (!_playing) { _startTrack(track); return; }
    if (_queueLen < AUDIO_QUEUE_SIZE) _queue[_queueLen++] = track;
}

void audioLoop() {
    if (!_audioReady || !_playing) return;
    unsigned long elapsed = millis() - _playStartMs;
    bool finished = false;
    while (dfPlayer.available()) {
        if (dfPlayer.readType() == DFPlayerPlayFinished && elapsed >= AUDIO_MIN_PLAY_MS)
            finished = true;
    }
    if (!finished && elapsed < AUDIO_MAX_PLAY_MS) return;
    _playing = false;
    if (_queueLen == 0) return;
    int next = _queue[0];
    for (int i = 1; i < _queueLen; i++) _queue[i-1] = _queue[i];
    _queueLen--;
    _startTrack(next);
}

void playSystem(int t)   { playTrack(t); }
void queueSystem(int t)  { queueTrack(t); }

// --------------------------------------------------------
//  GAME EVENT HELPERS
// --------------------------------------------------------
void playNeutralScan(int f) { playTrack(factionBase(f)+EVT_NEUTRAL_SCAN); }
void playClaiming(int f)    { playTrack(factionBase(f)+EVT_CLAIMING_1+random(3)); }
int  capturedTrack(int f)   { return factionBase(f)+EVT_CAPTURED_1+random(2); }
void playCaptured(int f)    { playTrack(capturedTrack(f)); }
void queueCaptured(int f)   { queueTrack(capturedTrack(f)); }
void playLost(int f)        { playTrack(factionBase(f)+EVT_LOST_1+random(2)); }
void playRescan(int f)      { playTrack(factionBase(f)+EVT_RESCAN_1+random(2)); }
void setVolume(int v)       { if (_audioReady) dfPlayer.volume(constrain(v,0,30)); }
void stopAudio()            { _queueLen = 0; _playing = false; if (_audioReady) dfPlayer.stop(); }
