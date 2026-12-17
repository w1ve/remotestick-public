// Persistent storage (NVS): saved Mumble servers, Wi-Fi credentials, settings.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "config.h"

struct ServerCfg {
    char name[24];
    char host[64];
    char user[32];
    char pass[32];
    char channel[40];
    uint16_t port;
};

struct Settings {
    char wifi_ssid[33];
    char wifi_pass[65];
    uint8_t volume;     // 0..100
    uint8_t backlight;  // 5..255
    uint8_t flip;       // 1 = rotate UI 180 degrees
    uint8_t latch_ptt;  // 1 = tap to toggle transmit
    int8_t last_server; // index of last used server, -1 none
};

void store_init();
const Settings &store_settings();
void store_save_settings();
Settings &store_settings_mut();

// Elecraft K4 radio (reached through tools/k4bridge.py or directly) + CW macros.
// Stored under its own NVS key so older Settings blobs stay valid.
#define CW_MACROS 6
#define CW_MACRO_LEN 60
struct RadioCfg {
    char host[64];
    uint16_t port;
    char pass[64];
    char macro[CW_MACROS][CW_MACRO_LEN + 1];
};
const RadioCfg &store_radio();
RadioCfg &store_radio_mut();
void store_save_radio();
// RemoteStick relay (any radio behind a station agent). Own NVS key ("rly").
#define RELAY_DEFAULT_HOST "remotestickrelay.w1ve.com"
#define RELAY_KEY_LEN 26
struct RelayCfg {
    uint8_t use_relay; // 1 = radio through the relay, 0 = K4 direct (RadioCfg host/port)
    char host[64];     // relay host name (wss://<host>/v0/client)
    char key[40];      // account key from the relay admin (26 characters)
};
const RelayCfg &store_relay();
RelayCfg &store_relay_mut();
bool store_save_relay(); // false when NVS did not take it
// The remote station as set up on the stick's web page (http://<stick ip>/). Own key ("stn").
struct StationCfg {
    char name[32];    // shown on the stick ("W1VE Maine")
    ServerCfg mumble; // audio for radios without their own audio stream; host[0] == 0 = none
};
const StationCfg &store_station();
StationCfg &store_station_mut();
bool store_save_station(); // false when NVS did not take it
// Name checks against the relay account for the stored key (own NVS keys "acct" and
// "nlab"). The pair page records a typed label and a changed key. The account call
// from the relay keeps a typed label, or replaces the name with the station call.
void store_station_pair_changed(bool name_edited, bool key_changed);
// `key` is the relay key that the call came from. A key already replaced is ignored.
void store_station_account(const char *call, const char *key);
// The relay account call for the stored key ("" before the relay has answered).
const char *store_account();
// Everything needed for the Connect button is filled in.
bool store_station_ready();
// Relay radios: audio straight from the station (its USB sound card, Opus over the relay)
// rather than through the station's Mumble server. Own key ("sad"), default on.
bool store_station_audio();
void store_set_station_audio(bool on);
// Receive/transmit audio comes from the radio path, not Mumble: K4 direct with radio audio
// chosen, or a relay radio with station audio.
bool store_radio_audio();
// Turn the screen by how the stick is held (portrait pages). Own key ("aor"), default on.
void store_fix_backlight_once(); // see store.cpp
bool store_auto_orient();
void store_set_auto_orient(bool on);
// Bumps on every settings save (the UI rebuilds pages that show settings).
uint32_t store_version();

// Receive-audio routing. Own NVS key ("aud") so older blobs stay valid.
enum AudioSource : uint8_t { AUDIO_SRC_K4 = 0, AUDIO_SRC_MUMBLE = 1 };
enum K4Channel : uint8_t { K4CH_BOTH = 0, K4CH_MAIN = 1, K4CH_SUB = 2 };
struct AudioCfg {
    uint8_t source;  // AudioSource
    uint8_t k4_chan; // K4Channel
    uint8_t k4_gain; // digital boost for K4 audio, 1..8 (x)
};
// Microphone gain (dB from the factory setting) and EQ. Own key ("mic").
struct MicCfg {
    int8_t gain_db; // -30..+6
    int8_t bass_db; // -16..+16
    int8_t treble_db;
    uint8_t ver;
};
const MicCfg &store_mic();
MicCfg &store_mic_mut();
void store_save_mic();
const AudioCfg &store_audio();
AudioCfg &store_audio_mut();
void store_save_audio();

int store_server_count();
const ServerCfg &store_server(int idx);
// idx == -1 appends. Returns index or -1 when full.
int store_server_put(int idx, const ServerCfg &cfg);
void store_server_delete(int idx);
