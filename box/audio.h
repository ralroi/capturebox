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

HardwareSerial dfSerial(2);
DFRobotDFPlayerMini dfPlayer;
bool _audioReady = false;

// --------------------------------------------------------
//  GAME TRACK OFFSETS (per faction block of 10)
// --------------------------------------------------------
#define EVT_CLAIMING_1    1
#define EVT_CLAIMING_2    2
#define EVT_CLAIMING_3    3
#define EVT_CAPTURED      4
#define EVT_LOST_1        5
#define EVT_LOST_2        6
#define EVT_RESCAN_1      7
#define EVT_RESCAN_2      8
#define EVT_RESCAN_3      9
#define EVT_NEUTRAL_SCAN 10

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
// --------------------------------------------------------
void playTrack(int track) {
    if (!_audioReady) return;
    if (track < 50) {
        int h = getCurrentHour();
        if (isSilentHour(h)) {
            Serial.printf("[Audio] Silent — skip %d\n", track);
            return;
        }
    }
    dfPlayer.volume(S.volume);
    dfPlayer.play(track);
    Serial.printf("[Audio] Play %d\n", track);
}

void playSystem(int t)   { playTrack(t); }

// --------------------------------------------------------
//  GAME EVENT HELPERS
// --------------------------------------------------------
void playNeutralScan(int f) { playTrack(factionBase(f)+EVT_NEUTRAL_SCAN); }
void playClaiming(int f)    { playTrack(factionBase(f)+EVT_CLAIMING_1+random(3)); }
void playCaptured(int f)    { playTrack(factionBase(f)+EVT_CAPTURED); }
void playLost(int f)        { playTrack(factionBase(f)+EVT_LOST_1+random(2)); }
void playRescan(int f)      { playTrack(factionBase(f)+EVT_RESCAN_1+random(3)); }
void setVolume(int v)       { if (_audioReady) dfPlayer.volume(constrain(v,0,30)); }
void stopAudio()            { if (_audioReady) dfPlayer.stop(); }
