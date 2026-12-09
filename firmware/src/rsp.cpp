// RemoteStick relay client. See rsp.h.
#include "rsp.h"
#include <math.h>
#include <new>
#include <string.h>
#include <string>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "audio.h"
#include "config.h"
#include "mumble_audio.h"
#include "mumble_app.h"
#include "net_wifi.h"
#include "store.h"

namespace rsp {

static const char *TAG = "rsp";
static const uint32_t kTuneGapMs = 40;    // coalesce knob tuning
static const uint32_t kEchoIgnoreMs = 400; // ignore the station's older value right after we set one
static const size_t kMaxMsg = 8 * 1024;    // largest message we assemble (describe ~1.5 KB)

using k4::Status;

static SemaphoreHandle_t s_mux;
static k4::State s_st;
static esp_websocket_client_handle_t s_ws = nullptr;
static bool s_paused = true, p_start = false, p_stop = false, p_reconfig = false;
static bool s_denied = false;
static volatile uint32_t s_session = 0;

// RSP mirror
struct Slot {
    uint64_t hz = 0;
    std::string mode, band;
};
static Slot s_slot[2]; // [0] = A, [1] = B
static int s_op = 0, s_sel = 0; // slot indexes (0 = A)
static bool s_have_describe = false, s_have_state = false, s_station_online = false, s_radio_online = false;
static bool s_has_step = false, s_has_spectrum = false;
static int s_spec_receivers = 1;
static std::string s_modes; // ",lsb,usb,..." for lookups
// the station radio's modes in its own order, with its labels ("USB-D", "RTTY-R", "FSK"...)
static const int kMaxModes = 16;
static char s_mode_id[kMaxModes][10], s_mode_lbl[kMaxModes][8];
static int s_nmodes = 0;
static std::string w_mode_id; // pending mode by id (mode_step), else w_mode
static uint32_t s_steps = 0; // bit n set: 10^n Hz offered (n = 0..5)

// pending work (guarded by s_mux)
static bool p_freq[2], p_rit_on, p_rit_hz, p_mode, p_band, p_step, p_speed, p_abort, p_select, p_spec;
static uint64_t w_freq[2];
static bool w_rit_on;
static int w_rit_hz, w_speed, w_band;
static uint8_t w_mode, w_step;
static uint32_t w_span = 0;
static bool s_spec_on = false;
static uint32_t last_freq_send[2], last_rit_send, last_speed_send;
// CW and the transmit lease
static std::string p_cw;
static bool s_lease = false, s_lease_asked = false;
static uint32_t s_lease_renew_ms = 5000, s_last_renew = 0, s_cw_sent_ms = 0, s_cw_idle_since = 0;
// the station's hold on the radio (radio.status): "on", "off", "busy", "error"
static std::string s_link = "";

// ---- station audio (binary frames: 0x10, stream, seq LE16, Opus 20 ms 16 kHz mono)
static const uint8_t kAudioFrame = 0x10;
static bool s_has_audio = false;   // the station offers audio for this radio
static bool p_audio_on = false;    // tell the station we want receive audio
static bool p_audio_off = false;   // ... or no longer want it
struct RxPkt {
    uint16_t len;
    uint8_t d[300];
};
static const int kRxSlots = 24;    // 480 ms of packets
static RxPkt *s_rxq = nullptr;     // PSRAM ring, guarded by s_mux
static int s_rx_head = 0, s_rx_tail = 0;
static volatile bool s_ptt_req = false;  // the user holds PTT (relay mode)
static volatile bool s_tx_active = false; // mic is going to the station
static bool p_ptt_msg = false, w_ptt_on = false; // ptt on/off message to send
static bool s_ptt_lockout = false; // the station ended our transmit: wait for PTT release
static bool s_ptt_want_lease = false;
static uint32_t s_kbd_until = 0; // CW keyboard active until (ms)
static bool p_radio_open = false, s_tone_played = false;

// spectrum
static k4::PanFrame *s_pan = nullptr; // PSRAM
// message assembly
static char *s_msg = nullptr;   // PSRAM
static size_t s_msg_len = 0;

static uint32_t now_ms() { return (uint32_t)(esp_timer_get_time() / 1000); }
static void lock() { xSemaphoreTake(s_mux, portMAX_DELAY); }
static void unlock() { xSemaphoreGive(s_mux); }

bool active() { return store_relay().use_relay != 0; }

// ---------------------------------------------------------------- mapping
static int idx_of(int ui_rx) { return ui_rx == 0 ? s_op : 1 - s_op; } // UI index -> slot
static const char *slot_name(int slot) { return slot ? "B" : "A"; }

static uint8_t md_of(const std::string &m)
{
    if (m == "lsb") return 1;
    if (m == "usb") return 2;
    if (m == "cw") return 3;
    if (m == "fm" || m == "fm-d") return 4;
    if (m == "am" || m == "am-d") return 5;
    if (m == "data-u" || m == "rtty" || m == "psk") return 6;
    if (m == "cw-r") return 7;
    if (m == "data-l" || m == "rtty-r" || m == "psk-r") return 9;
    return 0;
}

static bool offers(const char *mode) { return s_modes.find(std::string(",") + mode + ",") != std::string::npos; }

static const char *mode_for(uint8_t md)
{
    switch (md) {
    case 1: return "lsb";
    case 2: return "usb";
    case 3: return "cw";
    case 4: return "fm";
    case 5: return "am";
    case 6: return offers("data-u") ? "data-u" : "rtty";
    case 7: return "cw-r";
    case 9: return offers("data-l") ? "data-l" : "rtty-r";
    default: return nullptr;
    }
}

// The station's label for a mode id ("" when not known).
static const char *mode_label(const std::string &id)
{
    for (int i = 0; i < s_nmodes; i++)
        if (id == s_mode_id[i]) return s_mode_lbl[i];
    return "";
}

static int band_index(const std::string &b)
{
    for (int i = 0; i < k4::kNumBands; i++)
        if (b == k4::kBands[i].name) return i;
    return -1;
}

// RSP -> the K4-shaped state the UI reads. Called with s_mux held.
static void publish()
{
    for (int ui = 0; ui < 2; ui++) {
        const Slot &sl = s_slot[idx_of(ui)];
        uint32_t now = now_ms();
        if (!(p_freq[ui] || now - last_freq_send[ui] < kEchoIgnoreMs)) {
            s_st.freq[ui] = sl.hz;
            s_st.have_freq[ui] = sl.hz != 0;
        }
        uint8_t md = md_of(sl.mode);
        if (md && !p_mode) s_st.mode[ui] = md;
        if (!p_mode) strlcpy(s_st.mode_lbl[ui], mode_label(sl.mode), sizeof(s_st.mode_lbl[ui]));
        s_st.band[ui] = (int8_t)band_index(sl.band);
    }
    s_st.sel = (int8_t)s_sel;
    bool online = s_have_describe && s_have_state && s_station_online && s_radio_online;
    if (online) {
        s_st.status = Status::ONLINE;
        s_st.error.clear();
    } else if (s_have_describe && s_have_state && s_station_online && !s_radio_online) {
        s_st.status = Status::FAILED;
        s_st.error = "Radio offline at station";
    }
}

static void set_status(Status st, const char *err = nullptr)
{
    lock();
    s_st.status = st;
    s_st.error = err ? err : "";
    unlock();
}

// ---------------------------------------------------------------- busy tone
static volatile bool s_tone_running = false;
static void busy_tone_task(void *)
{
    for (int i = 0; i < 4; i++) {
        audio_beep(400, 375);
        vTaskDelay(pdMS_TO_TICKS(750));
    }
    s_tone_running = false;
    vTaskDelete(nullptr);
}

static void busy_tone()
{
    if (s_tone_running) return;
    s_tone_running = true;
    if (xTaskCreate(busy_tone_task, "busytone", 3072, nullptr, 4, nullptr) != pdPASS) s_tone_running = false;
}

// ---------------------------------------------------------------- sending
static void send_json(cJSON *j)
{
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!s) return;
    if (s_ws && esp_websocket_client_is_connected(s_ws)) {
        if (strncmp(s, "{\"t\":\"hello\"", 12) != 0) ESP_LOGD(TAG, "tx> %s", s);
        esp_websocket_client_send_text(s_ws, s, strlen(s), pdMS_TO_TICKS(2000));
    }
    cJSON_free(s);
}

static cJSON *msg(const char *t)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "t", t);
    return j;
}

static void send_simple(const char *t) { send_json(msg(t)); }

static void send_spectrum(bool on)
{
    cJSON *j = msg("spectrum");
    cJSON_AddBoolToObject(j, "on", on);
    cJSON_AddNumberToObject(j, "rx", s_spec_receivers > 1 ? s_op : 0);
    if (w_span) cJSON_AddNumberToObject(j, "span_hz", w_span);
    send_json(j);
}

// ---------------------------------------------------------------- receiving
static void on_state(cJSON *j)
{
    cJSON *slots = cJSON_GetObjectItem(j, "slots");
    if (cJSON_IsObject(slots)) {
        for (int i = 0; i < 2; i++) {
            cJSON *s = cJSON_GetObjectItem(slots, slot_name(i));
            if (!cJSON_IsObject(s)) continue;
            cJSON *hz = cJSON_GetObjectItem(s, "hz"), *md = cJSON_GetObjectItem(s, "mode"),
                  *bd = cJSON_GetObjectItem(s, "band");
            if (cJSON_IsNumber(hz)) s_slot[i].hz = (uint64_t)hz->valuedouble;
            if (cJSON_IsString(md)) s_slot[i].mode = md->valuestring;
            if (cJSON_IsString(bd)) s_slot[i].band = bd->valuestring;
        }
    }
    cJSON *v;
    int old_op = s_op;
    if (cJSON_IsString(v = cJSON_GetObjectItem(j, "op"))) s_op = strcmp(v->valuestring, "B") == 0;
    if (cJSON_IsString(v = cJSON_GetObjectItem(j, "sel"))) s_sel = strcmp(v->valuestring, "B") == 0;
    if (cJSON_IsBool(v = cJSON_GetObjectItem(j, "online"))) s_radio_online = cJSON_IsTrue(v);
    if (cJSON_IsBool(v = cJSON_GetObjectItem(j, "split"))) s_st.split = cJSON_IsTrue(v);
    if (cJSON_IsString(v = cJSON_GetObjectItem(j, "tx_state"))) {
        s_st.tx = strcmp(v->valuestring, "tx") == 0;
        if (!s_st.tx) {
            s_st.fwd_w = 0;
            s_st.swr = 0;
        }
    }
    if (cJSON_IsBool(v = cJSON_GetObjectItem(j, "cw_busy"))) s_st.cw_busy = cJSON_IsTrue(v);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "cw_speed")) && !p_speed &&
        now_ms() - last_speed_send > kEchoIgnoreMs)
        s_st.speed = v->valueint;
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "step_hz"))) {
        int n = (int)lround(log10(v->valuedouble > 0 ? v->valuedouble : 1));
        if (n >= 0 && n <= 5 && s_has_step) {
            s_st.step[0] = s_st.step[1] = (uint8_t)n;
            s_st.have_step[0] = s_st.have_step[1] = true;
        }
    }
    cJSON *rit = cJSON_GetObjectItem(j, "rit");
    if (cJSON_IsObject(rit) && !p_rit_on && !p_rit_hz && now_ms() - last_rit_send > kEchoIgnoreMs) {
        if (cJSON_IsBool(v = cJSON_GetObjectItem(rit, "on"))) s_st.rit_on[0] = cJSON_IsTrue(v);
        if (cJSON_IsNumber(v = cJSON_GetObjectItem(rit, "hz"))) s_st.rit_hz[0] = v->valueint;
    }
    if (cJSON_IsTrue(cJSON_GetObjectItem(j, "full"))) {
        s_have_state = true;
        s_session++;
    }
    if (old_op != s_op) {
        // the operated slot moved (Icom/Kenwood select): local tuning in flight is stale
        p_freq[0] = p_freq[1] = false;
        last_freq_send[0] = last_freq_send[1] = 0;
        if (s_spec_on && s_spec_receivers > 1) p_spec = true;
    }
}

static void on_describe(cJSON *j)
{
    cJSON *r = cJSON_GetObjectItem(j, "radio");
    if (cJSON_IsObject(r)) {
        cJSON *mk = cJSON_GetObjectItem(r, "maker"), *md = cJSON_GetObjectItem(r, "model");
        s_st.radio = std::string(cJSON_IsString(mk) ? mk->valuestring : "") + " " +
                     (cJSON_IsString(md) ? md->valuestring : "");
    }
    s_modes = ",";
    s_nmodes = 0;
    cJSON *m;
    cJSON_ArrayForEach(m, cJSON_GetObjectItem(j, "modes"))
    {
        cJSON *id = cJSON_GetObjectItem(m, "id"), *lb = cJSON_GetObjectItem(m, "label");
        if (!cJSON_IsString(id)) continue;
        s_modes += std::string(id->valuestring) + ",";
        if (s_nmodes < kMaxModes) {
            strlcpy(s_mode_id[s_nmodes], id->valuestring, sizeof(s_mode_id[0]));
            strlcpy(s_mode_lbl[s_nmodes], cJSON_IsString(lb) ? lb->valuestring : id->valuestring,
                    sizeof(s_mode_lbl[0]));
            s_nmodes++;
        }
    }
    // slot names ("Main"/"Sub" on a two-receiver radio, "VFO A"/"VFO B" otherwise)
    cJSON *sl = cJSON_GetObjectItem(j, "slot_labels");
    for (int i = 0; i < 2; i++) {
        cJSON *v = cJSON_IsObject(sl) ? cJSON_GetObjectItem(sl, slot_name(i)) : nullptr;
        strlcpy(s_st.slot_lbl[i], cJSON_IsString(v) ? v->valuestring : (i ? "Sub" : "Main"), sizeof(s_st.slot_lbl[i]));
    }
    cJSON *rcv = cJSON_GetObjectItem(j, "receivers");
    s_st.receivers = cJSON_IsNumber(rcv) ? rcv->valueint : 2;
    // keyer speed range
    cJSON *cw = cJSON_GetObjectItem(j, "cw");
    cJSON *smin = cJSON_IsObject(cw) ? cJSON_GetObjectItem(cw, "speed_min") : nullptr;
    cJSON *smax = cJSON_IsObject(cw) ? cJSON_GetObjectItem(cw, "speed_max") : nullptr;
    s_st.cw_min = cJSON_IsNumber(smin) ? smin->valueint : 8;
    s_st.cw_max = cJSON_IsNumber(smax) ? smax->valueint : 60;
    if (s_st.cw_max <= s_st.cw_min) s_st.cw_max = s_st.cw_min + 1;
    s_st.scope_note = cJSON_IsString(cJSON_GetObjectItem(j, "spectrum_note"));
    s_has_step = false;
    cJSON *c;
    cJSON_ArrayForEach(c, cJSON_GetObjectItem(j, "controls"))
    {
        if (cJSON_IsString(c) && strcmp(c->valuestring, "step") == 0) s_has_step = true;
    }
    s_steps = 0;
    cJSON_ArrayForEach(c, cJSON_GetObjectItem(j, "steps_hz"))
    {
        int n = (int)lround(log10(c->valuedouble > 0 ? c->valuedouble : 1));
        if (n >= 0 && n <= 5) s_steps |= 1u << n;
    }
    cJSON *sp = cJSON_GetObjectItem(j, "spectrum");
    s_has_spectrum = cJSON_IsObject(sp);
    s_spec_receivers = 1;
    if (s_has_spectrum) {
        cJSON *n = cJSON_GetObjectItem(sp, "receivers");
        if (cJSON_IsNumber(n)) s_spec_receivers = n->valueint;
    }
    s_st.has_scope = s_has_spectrum;
    s_has_audio = cJSON_IsObject(cJSON_GetObjectItem(j, "audio"));
    s_st.has_audio = s_has_audio;
    if (s_has_audio && store_station_audio()) p_audio_on = true;
    if (!s_has_spectrum) {
        cJSON *note = cJSON_GetObjectItem(j, "spectrum_note");
        if (cJSON_IsString(note)) ESP_LOGI(TAG, "no scope: %s", note->valuestring);
    }
    s_have_describe = true;
    if (s_spec_on) p_spec = true; // (re)start the stream for this radio
    ESP_LOGI(TAG, "station radio: %s (modes %s, step %s, scope %s)", s_st.radio.c_str(), s_modes.c_str(),
             s_has_step ? "yes" : "no", s_has_spectrum ? "yes" : "no");
}

static void on_meter(cJSON *j)
{
    cJSON *v;
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "fwd_w"))) s_st.fwd_w = (int)lround(v->valuedouble);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "swr"))) s_st.swr = (float)v->valuedouble;
    cJSON *s = cJSON_GetObjectItem(j, "s"), *db = cJSON_GetObjectItem(j, "db_over_s9");
    if (cJSON_IsNumber(s)) {
        // the page draws SM bars 0..42; S9 at 24, S9+60 at 42
        double sv = s->valuedouble, over = cJSON_IsNumber(db) ? db->valuedouble : 0;
        int bars = over > 0 ? 24 + (int)lround(over / 60.0 * 18) : (int)lround(sv / 9.0 * 24);
        if (bars < 0) bars = 0;
        if (bars > 42) bars = 42;
        s_st.smeter[0] = bars;
        // the same scale, unrounded, for the calibrated S-meter on the radio page
        const double S9F = 24.0 / 42.0;
        double f = over > 0 ? S9F + over / 60.0 * (1 - S9F) : sv / 9.0 * S9F;
        s_st.sm_frac = (float)(f < 0 ? 0 : f > 1 ? 1 : f);
        if (over > 0) snprintf(s_st.sm_text, sizeof(s_st.sm_text), "S9+%d", (int)lround(over));
        else snprintf(s_st.sm_text, sizeof(s_st.sm_text), "S%d", (int)lround(sv < 0 ? 0 : sv));
    }
}

static void on_text(const char *data, size_t len)
{
    cJSON *j = cJSON_ParseWithLength(data, len);
    if (!j) return;
    cJSON *tt = cJSON_GetObjectItem(j, "t");
    const char *t = cJSON_IsString(tt) ? tt->valuestring : "";
    bool send_attach = false;
    lock();
    if (!strcmp(t, "state")) {
        on_state(j);
        publish();
    } else if (!strcmp(t, "meter")) {
        on_meter(j);
    } else if (!strcmp(t, "describe")) {
        on_describe(j);
        publish();
    } else if (!strcmp(t, "radio.status")) {
        cJSON *stt = cJSON_GetObjectItem(j, "state"), *m = cJSON_GetObjectItem(j, "msg");
        std::string state = cJSON_IsString(stt) ? stt->valuestring : "";
        std::string why = cJSON_IsString(m) ? m->valuestring : "";
        ESP_LOGI(TAG, "station radio: %s %s", state.c_str(), why.c_str());
        if (state != s_link && state == "on") {
            // freshly opened: wait for the station's describe and full state
            s_have_state = false;
            s_st.status = Status::WAITING;
            s_st.error = "Opening radio";
        } else if (state == "busy") {
            s_have_state = false;
            s_radio_online = false;
            s_st.status = Status::FAILED;
            s_st.error = "Radio busy";
            if (!s_tone_played) {
                s_tone_played = true;
                busy_tone();
            }
        } else if (state == "off" || state == "error") {
            s_have_state = false;
            s_radio_online = false;
            s_st.status = Status::FAILED;
            s_st.error = state == "off" ? "Radio off at station" : "Radio unavailable";
        }
        s_link = state;
    } else if (!strcmp(t, "welcome")) {
        cJSON *a = cJSON_GetObjectItem(j, "account");
        ESP_LOGI(TAG, "relay: logged in as %s", cJSON_IsString(a) ? a->valuestring : "?");
        s_st.status = Status::WAITING;
        s_st.error = "";
        send_attach = true;
    } else if (!strcmp(t, "attached")) {
        s_station_online = true;
        ESP_LOGI(TAG, "attached to the station");
    } else if (!strcmp(t, "offline")) {
        s_station_online = false;
        s_have_state = false;
        s_lease = s_lease_asked = false;
        cJSON *st = cJSON_GetObjectItem(j, "station");
        s_st.status = Status::FAILED;
        s_st.error = std::string("Station ") + (cJSON_IsString(st) ? st->valuestring : "") + " is offline";
    } else if (!strcmp(t, "denied")) {
        cJSON *r = cJSON_GetObjectItem(j, "reason");
        s_st.status = Status::FAILED;
        s_st.error = std::string("Relay: ") + (cJSON_IsString(r) ? r->valuestring : "refused");
        s_denied = true;
        ESP_LOGW(TAG, "%s", s_st.error.c_str());
    } else if (!strcmp(t, "ptt.ended")) {
        cJSON *r = cJSON_GetObjectItem(j, "reason");
        ESP_LOGW(TAG, "station ended the transmit: %s", cJSON_IsString(r) ? r->valuestring : "?");
        if (s_tx_active) s_ptt_lockout = true;
    } else if (!strcmp(t, "tx.granted")) {
        s_lease = true;
        s_lease_asked = false;
        cJSON *r = cJSON_GetObjectItem(j, "renew_ms");
        if (cJSON_IsNumber(r) && r->valueint >= 1000) s_lease_renew_ms = r->valueint;
        s_last_renew = now_ms();
    } else if (!strcmp(t, "tx.denied") || !strcmp(t, "tx.ended")) {
        s_lease = s_lease_asked = false;
        if (!strcmp(t, "tx.denied")) {
            p_cw.clear();
            s_st.cw_busy = false;
        }
    } else if (!strcmp(t, "error")) {
        cJSON *c = cJSON_GetObjectItem(j, "code"), *m = cJSON_GetObjectItem(j, "msg");
        ESP_LOGW(TAG, "station: %s: %s", cJSON_IsString(c) ? c->valuestring : "?",
                 cJSON_IsString(m) ? m->valuestring : "");
        if (cJSON_IsString(c) && !strcmp(c->valuestring, "busy")) {
            // another client holds the transmit lease (relay answer to tx.lease)
            s_lease_asked = false;
            p_cw.clear();
            s_st.cw_busy = false;
        }
    }
    unlock();
    cJSON_Delete(j);
    if (send_attach) send_simple("attach");
}

static int32_t rd32(const uint8_t *p) { return (int32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); }

// RSP section 6 -> the K4 PanFrame the panadapter draws (dBm = byte - 162).
static void on_audio_frame(const uint8_t *b, size_t len)
{
    if (len < 5 || len - 4 > sizeof(RxPkt::d) || !s_rxq || b[1] != 0) return;
    lock();
    int next = (s_rx_head + 1) % kRxSlots;
    if (next == s_rx_tail) s_rx_tail = (s_rx_tail + 1) % kRxSlots; // full: drop the oldest
    s_rxq[s_rx_head].len = (uint16_t)(len - 4);
    memcpy(s_rxq[s_rx_head].d, b + 4, len - 4);
    s_rx_head = next;
    unlock();
}

static void on_binary(const uint8_t *b, size_t len)
{
    if (len >= 1 && b[0] == kAudioFrame) return on_audio_frame(b, len);
    if (len < 20 || b[0] != 0 || !s_pan) return;
    uint16_t n = (uint16_t)(b[2] | (b[3] << 8));
    if (n == 0 || 20u + n > len) return;
    int64_t left = (int64_t)((uint64_t)(uint32_t)rd32(b + 4) | ((uint64_t)(uint32_t)rd32(b + 8) << 32));
    uint32_t span = (uint32_t)rd32(b + 12);
    int16_t ref = (int16_t)(b[16] | (b[17] << 8));
    uint8_t step = b[18] ? b[18] : 10;
    if (span < 1000) return;
    if (n > 1024) n = 1024;
    lock();
    s_pan->center_hz = left + span / 2;
    s_pan->tier_khz = (int32_t)(span / 1000);
    s_pan->nbins = n;
    for (int i = 0; i < n; i++) {
        int dbm10 = ref + b[20 + i] * step; // 0.1 dBm
        int v = dbm10 / 10 + 162;
        s_pan->bins[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
    s_pan->seq++;
    unlock();
}

static void ws_event(void *, esp_event_base_t, int32_t id, void *data)
{
    esp_websocket_event_data_t *d = (esp_websocket_event_data_t *)data;
    switch (id) {
    case WEBSOCKET_EVENT_CONNECTED: {
        ESP_LOGI(TAG, "relay connected, logging in");
        lock();
        s_st.status = Status::WAITING;
        s_have_state = s_have_describe = s_station_online = false;
        s_lease = s_lease_asked = false;
        unlock();
        s_link.clear();
        s_tone_played = false;
        s_has_audio = false;
        p_audio_on = false;
        cJSON *j = msg("hello");
        cJSON_AddStringToObject(j, "role", "client");
        cJSON_AddStringToObject(j, "key", store_relay().key);
        cJSON_AddStringToObject(j, "agent", "RemoteStick/2.1");
        cJSON_AddNumberToObject(j, "proto", 0);
        send_json(j);
        break;
    }
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_ERROR:
        lock();
        if (!s_denied) {
            s_st.status = Status::CONNECTING;
            s_st.error = "Relay connection lost";
        }
        s_have_state = s_station_online = false;
        s_lease = s_lease_asked = false;
        unlock();
        break;
    case WEBSOCKET_EVENT_DATA: {
        if (d->op_code != 1 && d->op_code != 2 && d->op_code != 0) break; // text, binary, continuation
        if (!s_msg || d->payload_len > (int)kMaxMsg) break;
        if (d->payload_offset == 0) s_msg_len = 0;
        if (s_msg_len + d->data_len > kMaxMsg) break;
        memcpy(s_msg + s_msg_len, d->data_ptr, d->data_len);
        s_msg_len += d->data_len;
        if (s_msg_len < (size_t)d->payload_len) break; // more pieces of this frame follow
        static int s_kind = 1;
        if (d->op_code != 0) s_kind = d->op_code;
        if (s_kind == 1) on_text(s_msg, s_msg_len);
        else on_binary((const uint8_t *)s_msg, s_msg_len);
        s_msg_len = 0;
        break;
    }
    default: break;
    }
}

// ---------------------------------------------------------------- task
static void start_client()
{
    const RelayCfg &rc = store_relay();
    if (!rc.key[0]) {
        set_status(Status::NO_CONFIG, "Relay key not set");
        return;
    }
    static char uri[96];
    snprintf(uri, sizeof(uri), "wss://%s/v0/client", rc.host[0] ? rc.host : RELAY_DEFAULT_HOST);
    esp_websocket_client_config_t cfg = {};
    cfg.uri = uri;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.buffer_size = 2048;
    cfg.task_stack = 6144;
    cfg.reconnect_timeout_ms = 5000;
    cfg.network_timeout_ms = 10000;
    cfg.ping_interval_sec = 10;
    s_ws = esp_websocket_client_init(&cfg);
    if (!s_ws) {
        set_status(Status::FAILED, "No memory for the relay link");
        return;
    }
    esp_websocket_register_events(s_ws, WEBSOCKET_EVENT_ANY, ws_event, nullptr);
    s_denied = false;
    set_status(Status::CONNECTING);
    ESP_LOGI(TAG, "connecting to %s", uri);
    esp_websocket_client_start(s_ws);
}

static void stop_client()
{
    if (!s_ws) return;
    if (esp_websocket_client_is_connected(s_ws)) {
        send_simple("cw.abort"); // never leave CW running behind us
        cJSON *j = msg("ptt");
        cJSON_AddBoolToObject(j, "on", false); // and never leave the radio keyed
        send_json(j);
        send_simple("detach");
    }
    esp_websocket_client_stop(s_ws);
    esp_websocket_client_destroy(s_ws);
    s_ws = nullptr;
    lock();
    s_have_state = s_have_describe = s_station_online = false;
    s_lease = s_lease_asked = false;
    s_ptt_req = s_ptt_want_lease = false;
    s_st.tx = s_tx_active = false;
    unlock();
}

static void service()
{
    uint32_t now = now_ms();
    cJSON *out[8];
    int n = 0;
    bool spec = false, spec_on = false;
    std::string cw;
    lock();
    bool ask_radio = p_radio_open && s_station_online;
    if (ask_radio) p_radio_open = false;
    bool online = s_st.status == Status::ONLINE;
    if (online) {
        for (int ui = 0; ui < 2 && n < 6; ui++) {
            if (p_freq[ui] && now - last_freq_send[ui] >= kTuneGapMs) {
                cJSON *j = msg("set");
                cJSON_AddStringToObject(j, "slot", slot_name(idx_of(ui)));
                cJSON_AddNumberToObject(j, "hz", (double)w_freq[ui]);
                out[n++] = j;
                p_freq[ui] = false;
                last_freq_send[ui] = now;
            }
        }
        if (p_mode && n < 7) {
            const char *m = !w_mode_id.empty() ? w_mode_id.c_str() : mode_for(w_mode);
            if (m) {
                cJSON *j = msg("set");
                cJSON_AddStringToObject(j, "slot", slot_name(s_op));
                cJSON_AddStringToObject(j, "mode", m);
                out[n++] = j;
            }
            p_mode = false;
        }
        if (p_band && n < 7) {
            cJSON *j = msg("set");
            cJSON_AddStringToObject(j, "slot", slot_name(s_op));
            cJSON_AddStringToObject(j, "band", k4::kBands[w_band].name);
            out[n++] = j;
            p_band = false;
        }
        if ((p_rit_on || p_rit_hz) && n < 7) {
            cJSON *j = msg("set");
            cJSON *r = cJSON_AddObjectToObject(j, "rit");
            if (p_rit_on) cJSON_AddBoolToObject(r, "on", w_rit_on);
            if (p_rit_hz) cJSON_AddNumberToObject(r, "hz", w_rit_hz);
            out[n++] = j;
            p_rit_on = p_rit_hz = false;
            last_rit_send = now;
        }
        if (p_step && n < 7) {
            if (s_has_step && (s_steps & (1u << w_step))) {
                cJSON *j = msg("set");
                cJSON_AddNumberToObject(j, "step_hz", pow(10, w_step));
                out[n++] = j;
            }
            p_step = false;
        }
        if (p_speed && now - last_speed_send >= 120 && n < 7) {
            cJSON *j = msg("set");
            cJSON_AddNumberToObject(j, "cw_speed", w_speed);
            out[n++] = j;
            p_speed = false;
            last_speed_send = now;
        }
        if (p_select && n < 7) {
            cJSON *j = msg("select");
            cJSON_AddStringToObject(j, "slot", slot_name(1 - s_sel));
            out[n++] = j;
            p_select = false;
        }
        if (p_radio_open && n < 7) {
            out[n++] = msg("radio.open");
            p_radio_open = false;
        }
        if (p_abort && n < 7) {
            out[n++] = msg("cw.abort");
            p_abort = false;
            p_cw.clear();
        }
        // CW: lease first, then the text; renew while sending; release when done
        if (!p_cw.empty()) {
            if (s_lease) {
                cw = p_cw;
                p_cw.clear();
                s_cw_sent_ms = now;
                s_cw_idle_since = 0;
            } else if (!s_lease_asked && n < 7) {
                out[n++] = msg("tx.lease");
                s_lease_asked = true;
                s_last_renew = now;
            } else if (s_lease_asked && now - s_last_renew > 5000) {
                s_lease_asked = false; // no answer: give up this text
                p_cw.clear();
                s_st.cw_busy = false;
            }
        }
        bool kbd = s_kbd_until && (int32_t)(s_kbd_until - now) > 0;
        if (kbd && !s_lease && !s_lease_asked && p_cw.empty() && n < 7) {
            out[n++] = msg("tx.lease");
            s_lease_asked = true;
            s_last_renew = now;
        }
        if (s_lease && n < 7) {
            if (s_st.cw_busy || s_st.tx || s_tx_active || s_ptt_req || kbd) s_cw_idle_since = 0;
            else if (!s_cw_idle_since) s_cw_idle_since = now;
            bool done = s_cw_idle_since && now - s_cw_idle_since > 2000 && now - s_cw_sent_ms > 3000;
            if (done) {
                out[n++] = msg("tx.release");
                s_lease = false;
            } else if (now - s_last_renew >= s_lease_renew_ms) {
                out[n++] = msg("tx.lease");
                s_last_renew = now;
            }
        }
        if (p_spec && s_has_spectrum) {
            spec = true;
            spec_on = s_spec_on;
        }
        p_spec = false;
    } else if (s_lease) {
        // the link is no longer ONLINE: give the lease back instead of keeping it
        if (n < 7) out[n++] = msg("tx.release");
        s_lease = false;
        s_cw_idle_since = 0;
    }
    unlock();
    if (ask_radio) send_simple("radio.open");
    bool audio_on = false, ptt_msg = false, ptt_on = false, want_lease = false;
    lock();
    bool audio_off = false;
    if (p_audio_on && s_st.status == Status::ONLINE) {
        audio_on = true;
        p_audio_on = false;
    }
    if (p_audio_off && s_st.status == Status::ONLINE) {
        audio_off = true;
        p_audio_off = false;
    }
    if (p_ptt_msg) {
        ptt_msg = true;
        ptt_on = w_ptt_on;
        p_ptt_msg = false;
    }
    if (s_ptt_want_lease && !s_lease && !s_lease_asked && s_st.status == Status::ONLINE) {
        want_lease = true;
        s_lease_asked = true;
        s_last_renew = now_ms();
    }
    unlock();
    if (audio_on || audio_off) {
        cJSON *j = msg("audio");
        cJSON_AddBoolToObject(j, "on", audio_on);
        send_json(j);
        ESP_LOGI(TAG, "station audio %s", audio_on ? "on" : "off");
    }
    if (want_lease) send_simple("tx.lease");
    if (ptt_msg) {
        cJSON *j = msg("ptt");
        cJSON_AddBoolToObject(j, "on", ptt_on);
        send_json(j);
    }
    for (int i = 0; i < n; i++) send_json(out[i]);
    if (!cw.empty()) {
        cJSON *j = msg("cw.send");
        cJSON_AddStringToObject(j, "text", cw.c_str());
        send_json(j);
        ESP_LOGI(TAG, "CW: %s", cw.c_str());
    }
    if (spec) send_spectrum(spec_on);
}

// ---------------------------------------------------------------- audio task
// Opus work needs more stack than the relay task has; this task's stack is in PSRAM.
static void audio_task(void *)
{
    esphome::mumble::OpusAudioDecoder *dec = nullptr;
    esphome::mumble::OpusAudioEncoder *enc = nullptr;
    static int16_t pcm[1920];
    static uint8_t pkt[300];
    static int16_t mic[AUDIO_FRAME];
    static uint8_t frame[4 + esphome::mumble::OpusAudioEncoder::MAX_PAYLOAD_BYTES];
    bool started = false;
    uint32_t last_rx = 0, tx_start = 0;
    uint16_t seq = 0;
    const size_t kPre = AUDIO_RATE * 80 / 1000, kMax = AUDIO_RATE * 350 / 1000;
    for (;;) {
        uint32_t now = now_ms();
        // ---- receive
        for (int guard = 0; guard < 6; guard++) {
            size_t n = 0;
            lock();
            if (s_rx_tail != s_rx_head) {
                n = s_rxq[s_rx_tail].len;
                memcpy(pkt, s_rxq[s_rx_tail].d, n);
                s_rx_tail = (s_rx_tail + 1) % kRxSlots;
            }
            unlock();
            if (!n) break;
            if (!active() || !store_station_audio() || s_tx_active || mumble_app_tx_active()) continue;
            if (!dec) {
                dec = new esphome::mumble::OpusAudioDecoder();
                if (!dec->init(AUDIO_RATE, 1)) {
                    delete dec;
                    dec = nullptr;
                    continue;
                }
            }
            int got = dec->decode(pkt, n, pcm, sizeof(pcm) / sizeof(pcm[0]));
            if (got <= 0) continue;
            if (!started || now - last_rx > 300) {
                // (re)start: a short cushion of silence absorbs network jitter
                audio_play_flush();
                static const int16_t zero[160] = {0};
                for (size_t z = 0; z < kPre; z += 160) audio_play(zero, 160);
                started = true;
            }
            last_rx = now;
            if (audio_play_buffered() > kMax) continue; // the two clocks drift: drop a frame
            audio_play(pcm, (size_t)got);
        }
        // ---- transmit
        bool online;
        lock();
        online = s_st.status == Status::ONLINE;
        unlock();
        if (!s_ptt_req) s_ptt_lockout = false;
        bool want = s_ptt_req && !s_ptt_lockout && online && s_has_audio && store_station_audio();
        if (want && !s_tx_active) {
            lock();
            bool lease = s_lease;
            s_ptt_want_lease = !lease;
            unlock();
            if (lease) {
                if (!enc) {
                    enc = new esphome::mumble::OpusAudioEncoder();
                    if (!enc->init(AUDIO_RATE, 1)) {
                        delete enc;
                        enc = nullptr;
                    } else {
                        enc->set_bitrate(24000);
                    }
                }
                if (enc) {
                    lock();
                    w_ptt_on = true;
                    p_ptt_msg = true;
                    unlock();
                    audio_capture_enable(true);
                    audio_play_flush();
                    s_tx_active = true;
                    tx_start = now;
                    ESP_LOGI(TAG, "station audio: transmit");
                }
            }
        } else if (s_tx_active && (!want || now - tx_start > 180000)) {
            if (want) s_ptt_lockout = true; // 3 minute limit: release PTT to talk again
            s_tx_active = false;
            audio_capture_enable(false);
            lock();
            w_ptt_on = false;
            p_ptt_msg = true;
            s_ptt_want_lease = false;
            unlock();
            ESP_LOGI(TAG, "station audio: transmit end (%lu ms)", (unsigned long)(now - tx_start));
        } else if (!want) {
            lock();
            s_ptt_want_lease = false;
            unlock();
        }
        if (s_tx_active && enc) {
            for (int guard = 0; guard < 3 && audio_mic_read(mic, AUDIO_FRAME); guard++) {
                int n = enc->encode(mic, AUDIO_FRAME, frame + 4, sizeof(frame) - 4);
                if (n <= 0) continue;
                frame[0] = kAudioFrame;
                frame[1] = 1; // client -> station
                frame[2] = seq & 0xFF;
                frame[3] = seq >> 8;
                seq++;
                if (s_ws && esp_websocket_client_is_connected(s_ws))
                    esp_websocket_client_send_bin(s_ws, (const char *)frame, n + 4, pdMS_TO_TICKS(200));
            }
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static void task(void *)
{
    s_msg = (char *)heap_caps_malloc(kMaxMsg + 1, MALLOC_CAP_SPIRAM);
    void *m = heap_caps_calloc(1, sizeof(k4::PanFrame), MALLOC_CAP_SPIRAM);
    s_pan = m ? new (m) k4::PanFrame() : nullptr;
    for (;;) {
        bool start, stop, reconf;
        lock();
        start = p_start;
        stop = p_stop;
        reconf = p_reconfig;
        p_start = p_stop = p_reconfig = false;
        unlock();
        if (stop || reconf) stop_client();
        if (stop) set_status(active() ? Status::IDLE : Status::IDLE, "Disconnected");
        if (reconf && !s_paused && active()) start = true;
        if (reconf && (s_paused || !active())) {
            const RelayCfg &rc = store_relay();
            set_status(rc.key[0] ? Status::IDLE : Status::NO_CONFIG, rc.key[0] ? "" : "Relay key not set");
        }
        if (start && !s_ws && active()) {
            if (!wifi_mgr_connected()) {
                set_status(Status::IDLE, "Waiting for Wi-Fi");
                lock();
                p_start = true; // try again when Wi-Fi is up
                unlock();
                vTaskDelay(pdMS_TO_TICKS(500));
                continue;
            }
            start_client();
        }
        if (s_ws) service();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

// ---------------------------------------------------------------- public API
void start()
{
    s_mux = xSemaphoreCreateMutex();
    s_st.relay = true;
    s_st.status = store_relay().key[0] ? Status::IDLE : Status::NO_CONFIG;
    xTaskCreatePinnedToCore(task, "rsp", 6144, nullptr, 6, nullptr, 0);
    s_rxq = (RxPkt *)heap_caps_calloc(kRxSlots, sizeof(RxPkt), MALLOC_CAP_SPIRAM);
    // Opus needs a deep stack: keep it in PSRAM (internal RAM is short)
    xTaskCreatePinnedToCoreWithCaps(audio_task, "rspaudio", 20480, nullptr, 7, nullptr, 0, MALLOC_CAP_SPIRAM);
}

void configure()
{
    lock();
    p_reconfig = true;
    unlock();
}

void retry()
{
    lock();
    s_paused = false;
    p_start = true;
    s_denied = false;
    // already attached but the radio is busy/off: ask the station to check the port again
    if (s_station_online && s_st.status != Status::ONLINE) {
        p_radio_open = true;
        s_tone_played = false;
        s_st.status = Status::WAITING;
        s_st.error = "Checking radio";
    }
    unlock();
}

void disconnect()
{
    lock();
    s_paused = true;
    p_stop = true;
    unlock();
}

void snapshot(k4::State &out)
{
    lock();
    out = s_st;
    out.relay = true;
    unlock();
}

uint32_t session_id() { return s_session; }

void set_freq(int rx, uint64_t hz)
{
    if (rx < 0 || rx > 1) return;
    lock();
    s_st.freq[rx] = hz;
    s_st.have_freq[rx] = true;
    w_freq[rx] = hz;
    p_freq[rx] = true;
    unlock();
}

void set_step(int rx, uint8_t n)
{
    if (n > 5) return;
    lock();
    s_st.step[0] = s_st.step[1] = n; // stick-side step when the radio has none
    s_st.have_step[0] = s_st.have_step[1] = true;
    w_step = n;
    p_step = true;
    unlock();
}

void set_rit(int rx, bool on)
{
    lock();
    s_st.rit_on[0] = on;
    w_rit_on = on;
    p_rit_on = true;
    unlock();
}

void set_rit_offset(int rx, int hz)
{
    if (hz > 9999) hz = 9999;
    if (hz < -9999) hz = -9999;
    lock();
    s_st.rit_hz[0] = hz;
    w_rit_hz = hz;
    p_rit_hz = true;
    unlock();
}

void set_mode(int rx, uint8_t md)
{
    lock();
    s_st.mode[0] = md;
    w_mode = md;
    w_mode_id.clear();
    p_mode = true;
    unlock();
}

void mode_step(int dir)
{
    lock();
    if (s_nmodes > 0) {
        const std::string &cur = p_mode && !w_mode_id.empty() ? w_mode_id : s_slot[s_op].mode;
        int idx = -1;
        for (int i = 0; i < s_nmodes; i++)
            if (cur == s_mode_id[i]) idx = i;
        int next = idx < 0 ? 0 : (idx + (dir < 0 ? -1 : 1) + s_nmodes) % s_nmodes;
        w_mode_id = s_mode_id[next];
        uint8_t md = md_of(w_mode_id);
        if (md) s_st.mode[0] = md;
        w_mode = md;
        strlcpy(s_st.mode_lbl[0], s_mode_lbl[next], sizeof(s_st.mode_lbl[0]));
        p_mode = true;
    }
    unlock();
}

void set_speed(int wpm)
{
    if (wpm < s_st.cw_min) wpm = s_st.cw_min;
    if (wpm > s_st.cw_max) wpm = s_st.cw_max;
    lock();
    s_st.speed = wpm;
    w_speed = wpm;
    p_speed = true;
    unlock();
}

bool send_cw(const char *text)
{
    std::string t;
    for (const char *p = text; *p && t.size() < 60; p++) {
        char c = *p;
        if ((unsigned char)c < 0x20 || (unsigned char)c > 0x7e) continue;
        if (c >= 'a' && c <= 'z') c -= 32;
        t += c;
    }
    if (t.find_first_not_of(' ') == std::string::npos) return false;
    lock();
    bool ok = s_st.status == Status::ONLINE;
    if (ok) {
        if (p_cw.size() + t.size() < 200) p_cw += t; // typed text follows what is still waiting
        s_st.cw_busy = true;
    }
    unlock();
    return ok;
}

void cw_keyboard_hold(uint32_t ms)
{
    lock();
    s_kbd_until = now_ms() + ms;
    unlock();
}

void abort_tx()
{
    lock();
    p_abort = true;
    p_cw.clear();
    unlock();
}

void set_span(int rx, uint32_t hz)
{
    lock();
    s_st.span[0] = s_st.span[1] = hz;
    w_span = hz;
    p_spec = s_spec_on;
    unlock();
}

void set_band(int rx, int bn)
{
    if (bn < 0 || bn >= k4::kNumBands) return;
    lock();
    w_band = bn;
    p_band = true;
    unlock();
}

void set_ptt(bool down) { s_ptt_req = down; }

void audio_path_changed()
{
    lock();
    if (s_has_audio) {
        p_audio_on = store_station_audio();
        p_audio_off = !p_audio_on;
    }
    unlock();
}
bool tx_audio_active() { return s_tx_active; }

void swap_ab(bool)
{
    lock();
    p_select = true;
    unlock();
}

void spectrum_enable(bool on)
{
    lock();
    if (on != s_spec_on) {
        s_spec_on = on;
        p_spec = true;
    }
    unlock();
}

bool spectrum_get(int rx, k4::PanFrame &out, uint32_t after_seq)
{
    bool fresh = false;
    lock();
    if (s_pan && s_pan->seq != after_seq && s_pan->nbins) {
        out.seq = s_pan->seq;
        out.center_hz = s_pan->center_hz;
        out.tier_khz = s_pan->tier_khz;
        out.nbins = s_pan->nbins;
        memcpy(out.bins, s_pan->bins, s_pan->nbins);
        fresh = true;
    }
    unlock();
    return fresh;
}

} // namespace rsp
