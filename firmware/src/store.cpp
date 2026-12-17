#include "store.h"
#include <string.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_log.h"

static const char *TAG = "store";
static const char *NS = "mumblestick";

static Settings s_set;
static ServerCfg s_servers[MAX_SERVERS];
static RadioCfg s_radio;

static void radio_defaults()
{
    memset(&s_radio, 0, sizeof(s_radio));
    s_radio.port = 9205;
    static const char *def[CW_MACROS] = {"CQ CQ CQ", "TU", "5NN", "QRZ?", "AGN", "73"};
    for (int i = 0; i < CW_MACROS; i++) strlcpy(s_radio.macro[i], def[i], sizeof(s_radio.macro[i]));
}

static AudioCfg s_audio = {AUDIO_SRC_K4, K4CH_BOTH, 4};
static MicCfg s_mic = {-9, 0, 0, 1}; // factory 30 dB was too hot: start at 21 dB
const MicCfg &store_mic() { return s_mic; }
MicCfg &store_mic_mut() { return s_mic; }
void store_save_mic()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "mic", &s_mic, sizeof(s_mic));
    nvs_commit(h);
    nvs_close(h);
}
const AudioCfg &store_audio() { return s_audio; }
AudioCfg &store_audio_mut() { return s_audio; }
void store_save_audio()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "aud", &s_audio, sizeof(s_audio));
    nvs_commit(h);
    nvs_close(h);
}

static RelayCfg s_relay;
static void relay_defaults()
{
    memset(&s_relay, 0, sizeof(s_relay));
    s_relay.use_relay = 0;
    strlcpy(s_relay.host, RELAY_DEFAULT_HOST, sizeof(s_relay.host));
}
static volatile uint32_t s_version = 1;
uint32_t store_version() { return s_version; }

const RelayCfg &store_relay() { return s_relay; }
RelayCfg &store_relay_mut() { return s_relay; }
bool store_save_relay()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t e = nvs_set_blob(h, "rly", &s_relay, sizeof(s_relay));
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "save relay failed: %d", (int)e);
        return false;
    }
    s_version = s_version + 1;
    return true;
}

static StationCfg s_station;
static char s_acct[32]; // relay call that the station name belongs to; "?" = stale
static bool s_name_custom; // the operator typed the station name on the setup page
static void station_defaults()
{
    memset(&s_station, 0, sizeof(s_station));
    memset(s_acct, 0, sizeof(s_acct));
    s_name_custom = false;
    s_station.mumble.port = 64738;
}
static bool save_acct()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t e = nvs_set_blob(h, "acct", s_acct, sizeof(s_acct));
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "save account failed: %d", (int)e);
        return false;
    }
    return true;
}
static bool save_name_custom()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t e = nvs_set_u8(h, "nlab", s_name_custom ? 1 : 0);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "save name flag failed: %d", (int)e);
        return false;
    }
    return true;
}
const StationCfg &store_station() { return s_station; }
StationCfg &store_station_mut() { return s_station; }
bool store_save_station()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t e = nvs_set_blob(h, "stn", &s_station, sizeof(s_station));
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "save station failed: %d", (int)e);
        return false;
    }
    s_version = s_version + 1;
    return true;
}

bool store_station_ready()
{
    if (!s_station.name[0]) return false;
    if (s_relay.use_relay) return s_relay.key[0] != 0 && s_relay.host[0] != 0;
    return s_radio.host[0] != 0;
}

void store_station_pair_changed(bool name_edited, bool key_changed)
{
    if (name_edited) {
        // The operator typed a label: keep it. A new key binds it to the new account.
        s_name_custom = true;
        save_name_custom();
    }
    if (key_changed) {
        // No known old account (or a label typed for the new key): ask the relay
        // for the account call and bind the name to it.
        if (!name_edited && s_name_custom && (!s_acct[0] || !strcmp(s_acct, "?"))) {
            s_name_custom = false;
            save_name_custom();
        }
        if (name_edited || !s_acct[0] || !strcmp(s_acct, "?")) {
            strlcpy(s_acct, "?", sizeof(s_acct));
        }
        // With a known old account, keep it: the relay check compares it with the
        // new key's call. The same call keeps the label; a different call replaces it.
        save_acct();
    }
}

const char *store_account()
{
    return (s_acct[0] && strcmp(s_acct, "?") != 0) ? s_acct : "";
}

void store_station_account(const char *call, const char *key)
{
    if (!call || !call[0]) return;
    if (key && strcmp(s_relay.key, key) != 0) return; // a newer key is saved: drop this answer
    bool acct_known = s_acct[0] && strcmp(s_acct, "?") != 0;
    bool same_acct = acct_known && strcmp(s_acct, call) == 0;
    // A typed label stays for its own account (or for a new key it was typed with).
    // Every other name takes the station call that the relay has for the key.
    bool keep_label = s_name_custom && (!acct_known || same_acct);
    bool name_changed = false;
    if (!keep_label) {
        if (strcmp(s_station.name, call) != 0) {
            strlcpy(s_station.name, call, sizeof(s_station.name));
            name_changed = true;
        }
        if (strcmp(s_station.mumble.name, s_station.name) != 0) {
            strlcpy(s_station.mumble.name, s_station.name, sizeof(s_station.mumble.name));
            name_changed = true;
        }
        if (name_changed) store_save_station();
    }
    if (strcmp(s_acct, call) != 0) {
        strlcpy(s_acct, call, sizeof(s_acct));
        save_acct();
    }
    if (!keep_label && s_name_custom) {
        s_name_custom = false;
        save_name_custom();
    }
    if (name_changed) ESP_LOGI(TAG, "station name from relay: '%s'", s_station.name);
}

static bool s_bl_fixed = false;
static uint8_t s_auto_orient = 1;
void store_fix_backlight_once()
{
    if (!s_bl_fixed) return;
    s_bl_fixed = false;
    s_set.backlight = 255;
    store_save_settings();
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "blv", 2);
    nvs_commit(h);
    nvs_close(h);
}

bool store_auto_orient() { return s_auto_orient != 0; }
void store_set_auto_orient(bool on)
{
    s_auto_orient = on ? 1 : 0;
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "aor", s_auto_orient);
    nvs_commit(h);
    nvs_close(h);
}

static uint8_t s_station_audio = 1;
bool store_station_audio() { return s_station_audio != 0; }
void store_set_station_audio(bool on)
{
    s_station_audio = on ? 1 : 0;
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "sad", s_station_audio);
    nvs_commit(h);
    nvs_close(h);
    s_version = s_version + 1;
}

bool store_radio_audio() { return s_relay.use_relay ? s_station_audio != 0 : s_audio.source == AUDIO_SRC_K4; }

const RadioCfg &store_radio() { return s_radio; }
RadioCfg &store_radio_mut() { return s_radio; }

void store_save_radio()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "k4", &s_radio, sizeof(s_radio));
    nvs_commit(h);
    nvs_close(h);
    s_version = s_version + 1;
}
static int s_count = 0;

static void save_servers()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "nsrv", (uint8_t)s_count);
    nvs_set_blob(h, "srv", s_servers, sizeof(s_servers));
    nvs_commit(h);
    nvs_close(h);
}

void store_init()
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    memset(&s_set, 0, sizeof(s_set));
    s_set.volume = 80;
    s_set.backlight = 200;
    s_set.flip = 1; // USB connector at the top: the BOOT key falls under the left thumb as PTT
    s_set.latch_ptt = 0;
    s_set.last_server = -1;
    memset(s_servers, 0, sizeof(s_servers));
    radio_defaults();
    relay_defaults();
    station_defaults();

    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        RadioCfg rc;
        size_t rlen = sizeof(rc);
        if (nvs_get_blob(h, "k4", &rc, &rlen) == ESP_OK && rlen == sizeof(rc)) s_radio = rc;
        RelayCfg ry;
        size_t ylen = sizeof(ry);
        if (nvs_get_blob(h, "rly", &ry, &ylen) == ESP_OK && ylen == sizeof(ry)) s_relay = ry;
        if (!s_relay.host[0]) strlcpy(s_relay.host, RELAY_DEFAULT_HOST, sizeof(s_relay.host));
        MicCfg mc;
        size_t mlen = sizeof(mc);
        if (nvs_get_blob(h, "mic", &mc, &mlen) == ESP_OK && mlen == sizeof(mc) && mc.ver == 1) s_mic = mc;
        // Brightness saved while the slider ran backwards (V1 pin on a V2 board) means the
        // opposite now: put it back to full, once.
        uint8_t blv = 0;
        if (nvs_get_u8(h, "blv", &blv) != ESP_OK || blv < 2) s_bl_fixed = true;
        uint8_t aor = 1;
        if (nvs_get_u8(h, "aor", &aor) == ESP_OK) s_auto_orient = aor;
        uint8_t sad = 1;
        if (nvs_get_u8(h, "sad", &sad) == ESP_OK) s_station_audio = sad;
        StationCfg sc;
        size_t slen = sizeof(sc);
        if (nvs_get_blob(h, "stn", &sc, &slen) == ESP_OK && slen == sizeof(sc)) s_station = sc;
        char acct[sizeof(s_acct)];
        size_t clen = sizeof(acct);
        if (nvs_get_blob(h, "acct", acct, &clen) == ESP_OK && clen == sizeof(acct)) memcpy(s_acct, acct, sizeof(acct));
        uint8_t nlab = 0;
        if (nvs_get_u8(h, "nlab", &nlab) == ESP_OK) s_name_custom = nlab != 0;
        AudioCfg ac;
        size_t alen = sizeof(ac);
        if (nvs_get_blob(h, "aud", &ac, &alen) == ESP_OK && alen == sizeof(ac)) s_audio = ac;
        if (s_audio.source != AUDIO_SRC_MUMBLE) s_audio.source = AUDIO_SRC_K4; // Opus Audio is the default
        if (s_audio.k4_chan > K4CH_SUB) s_audio.k4_chan = K4CH_BOTH;
        if (s_audio.k4_gain < 1 || s_audio.k4_gain > 8) s_audio.k4_gain = 4;
        if (s_station_audio > 1) s_station_audio = 1; // Opus Audio is the default
        size_t len = sizeof(s_set);
        Settings tmp;
        if (nvs_get_blob(h, "set", &tmp, &len) == ESP_OK && len == sizeof(tmp)) s_set = tmp;
        uint8_t n = 0;
        len = sizeof(s_servers);
        if (nvs_get_u8(h, "nsrv", &n) == ESP_OK &&
            nvs_get_blob(h, "srv", s_servers, &len) == ESP_OK && len == sizeof(s_servers)) {
            s_count = n > MAX_SERVERS ? MAX_SERVERS : n;
        }
        nvs_close(h);
    }
    ESP_LOGI(TAG, "loaded %d server(s)", s_count);
}

const Settings &store_settings() { return s_set; }
Settings &store_settings_mut() { return s_set; }

void store_save_settings()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "set", &s_set, sizeof(s_set));
    nvs_commit(h);
    nvs_close(h);
}

int store_server_count() { return s_count; }

const ServerCfg &store_server(int idx)
{
    static const ServerCfg none = {};
    if (idx < 0 || idx >= s_count) return none;
    return s_servers[idx];
}

int store_server_put(int idx, const ServerCfg &cfg)
{
    if (idx < 0) {
        if (s_count >= MAX_SERVERS) return -1;
        idx = s_count++;
    } else if (idx >= s_count) {
        return -1;
    }
    s_servers[idx] = cfg;
    save_servers();
    return idx;
}

void store_server_delete(int idx)
{
    if (idx < 0 || idx >= s_count) return;
    for (int i = idx; i < s_count - 1; i++) s_servers[i] = s_servers[i + 1];
    memset(&s_servers[s_count - 1], 0, sizeof(ServerCfg));
    s_count--;
    if (s_set.last_server == idx) s_set.last_server = -1;
    else if (s_set.last_server > idx) s_set.last_server--;
    save_servers();
    store_save_settings();
}
