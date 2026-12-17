// Mumble session engine (ESP-IDF replacement for the ESPHome MumbleComponent).
// Runs in its own FreeRTOS task. All public functions are thread-safe.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "store.h"

enum class AppConn : uint8_t { IDLE, WAIT_WIFI, CONNECTING, AUTHENTICATING, CONNECTED, FAILED };

struct UiChannel {
    uint32_t id;
    uint32_t parent;
    int depth;
    std::string name;
    int users;
};

struct UiUser {
    uint32_t session;
    std::string name;
    bool muted;  // self or server mute
    bool deaf;
    bool talking;
    bool me;
};

struct UiSnapshot {
    AppConn conn = AppConn::IDLE;
    std::string server_name;
    std::string error;
    std::string channel_name;
    uint32_t channel_id = 0;
    float ping_ms = 0;
    bool udp = false;
    bool tx = false;
    bool self_mute = false;
    bool self_deaf = false;
    std::string talker; // last/active remote talker name
    bool rx_active = false;
    uint32_t list_version = 0; // bumps when channels/users change
    std::vector<UiChannel> channels;
    std::vector<UiUser> users; // users in our channel
};

void mumble_app_start();
void mumble_app_connect(const ServerCfg &srv);
void mumble_app_disconnect();
void mumble_app_join(uint32_t channel_id);
void mumble_app_set_ptt(bool down);  // push-to-talk state
bool mumble_app_tx_active();         // true while our voice is being sent
void mumble_app_set_mute(bool mute);
void mumble_app_set_deaf(bool deaf);
void mumble_app_set_rx_mute(bool mute); // silence received audio (FT8/FT4)
// Copy the current state. Set with_lists=false for cheap status polling.
void mumble_app_snapshot(UiSnapshot &out, bool with_lists);
