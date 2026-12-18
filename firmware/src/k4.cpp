#include "k4.h"
#include <errno.h>
#include <new>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "mbedtls/sha512.h"
#include "net_wifi.h"
#include "audio.h"
#include "config.h"
#include "mumble_app.h"
#include "mumble_audio.h"
#include "store.h"
#include "rsp.h"

namespace k4 {

static const char *TAG = "k4";

static const uint8_t kHdr[4] = {0xFE, 0xFD, 0xFC, 0xFB};
static const uint8_t kFtr[4] = {0xFB, 0xFC, 0xFD, 0xFE};
static const size_t kMaxCat = 48 * 1024; // first RDY dump message is ~7 KB
static const uint32_t kConnectTimeoutMs = 4000;
static const uint32_t kAuthTimeoutMs = 6000;
// The radio streams continuously, so silence means the link stalled. Elecraft's
// K4-Remote Protocol (rev. A1) drops idle clients after 10 s; match that so a brief
// Wi-Fi/VPN stall does not force a reconnect.
static const uint32_t kSilenceTimeoutMs = 10000;
static const uint32_t kTuneMinGapMs = 35;
static const uint32_t kEchoIgnoreMs = 300;
static const uint32_t kRetryMs = 5000;

static SemaphoreHandle_t s_mux;
static State s_st;

// configuration
static std::string s_host, s_pass;
static uint16_t s_port = 9205;
static bool s_cfg_changed = false;
static bool s_retry_now = false;
static bool s_paused = true;         // off until Connect K4 (retry()); set again by Bye
static bool s_close_now = false;     // request from the UI to drop the link
static volatile int s_sm_rx = -1;    // receiver to poll the S-meter for (-1 = off)
static uint32_t s_last_sm_poll = 0;
static const uint32_t kSmPollMs = 250; // SM is GET-only, so it must be polled (4 Hz)

// socket + parser (task-owned)
static int s_sock = -1;
static uint8_t s_ps = 0, s_hdr_idx = 0, s_len_idx = 0, s_ftr_idx = 0, s_kind = 0;
static uint32_t s_len = 0, s_pos = 0;
static uint8_t *s_buf = nullptr;
static bool s_keep = false;
static uint32_t s_status_since = 0, s_last_rx = 0, s_last_ping = 0, s_last_poll = 0, s_next_try = 0;
static bool s_auth_failed = false;   // wrong password suspected: stop auto-retrying
static int s_login_fails = 0;        // consecutive logins that ended before the radio answered
static const int kMaxLoginFails = 3;

// ---- receive audio (kind 1 frames) ----
// Header: [0]=1 kind, [1] version, [2] seq, [3] encode mode (0 raw32, 1 raw16,
// 2/3 Opus), [4..5] samples per channel LE, [6] rate code (0 = 12 kHz), [7..] data.
// The stream is stereo: left = main receiver, right = sub.
static const size_t kMaxAudio = 4096;
static uint8_t *s_abuf = nullptr; // PSRAM, kMaxAudio bytes
static bool s_audio_on = false;    // stream wanted (audio source = K4)
static bool s_em_sent = false;     // EM3 (Opus) requested this session
static bool s_audio_started = false;
static uint32_t s_last_audio_ms = 0;
static uint32_t s_audio_frames = 0;
static uint8_t s_bad_mode_logged = 0xFF;
static esphome::mumble::OpusAudioDecoder *s_k4dec = nullptr;
static int16_t *s_k4pcm = nullptr;  // PSRAM: up to 60 ms stereo @ 16 kHz (960 x 2)
static int16_t *s_k4mono = nullptr; // PSRAM: up to 80 ms mono @ 16 kHz (1280)
// ---- panadapter (kind 2 frames, 1051 bytes: 27-byte header + 1024 bins) ----
static const size_t kMaxPan = 1200;
static uint8_t *s_pbuf = nullptr;       // PSRAM, raw frame being received
static PanFrame *s_pan[2] = {nullptr, nullptr}; // PSRAM, latest frame per receiver (guarded by s_mux)
static volatile bool s_pan_on = false;
static bool p_span[2];
static uint32_t w_span[2];
static bool p_band[2];
static int w_band[2];
static bool p_swap = false;
static bool p_swap_all = true;
// swap verification / fallback (this radio may not accept AB)
static bool s_ab_unsupported = false;  // AB did not swap this session: emulate with FA/FB/MD
static uint32_t s_swap_check_at = 0;   // when to verify the last AB
static uint64_t s_sw_fa = 0, s_sw_fb = 0; // frequencies before the swap
static uint8_t s_sw_ma = 0, s_sw_mb = 0;  // modes before the swap
static bool s_sw_all = true;
static bool p_swap_emulate = false;
// The swap runs in stages because moving VFO A to another band makes the radio run a
// band change (~1 s) that resets VFO B and the mode; anything sent with FA is overwritten.
//   1: FA sent, waiting for the radio to settle on the new frequency/band
//   2: FB (+ modes) sent, waiting to verify
static int s_sw_stage = 0;
static uint32_t s_sw_t = 0;         // when the current stage started
static uint32_t s_sw_last_push = 0; // last FA/FB/BN/MD push during the swap (settle detection)
static int s_sw_retries = 0;
static bool s_sw_fa_seen = false;   // the radio itself reported FA = target (not our local copy)
static const uint32_t kSwSettleMs = 700;  // quiet time that means "band change finished"
static const uint32_t kSwStageMax = 3000; // give up waiting after this
static volatile uint32_t s_session = 0;
static uint32_t last_span_send[2];

// ---- transmit audio (to the radio) ----
static volatile bool s_ptt = false;
static volatile bool s_tx_audio = false;   // streaming TX audio right now
static uint32_t s_tx_started = 0;
static uint8_t s_tx_seq = 0;
static bool s_tx_locked_out = false;       // hit the time limit: wait for PTT release
static esphome::mumble::OpusAudioEncoder *s_k4enc = nullptr;
static const uint32_t kTxMaxMs = 180000;   // safety: never transmit longer than 3 minutes
static const int kTxRate = 12000;          // the K4's stream rate (sample-rate code 0)
static const int kTxFrame = 240;           // 20 ms per channel at 12 kHz

// ---- link statistics (logged every 10 s while online) ----
static uint32_t s_stat_bytes = 0, s_stat_frames[4] = {0, 0, 0, 0};
static uint32_t s_stat_dec_us = 0, s_stat_dec_max = 0, s_stat_dec_n = 0;
static uint32_t s_stat_loop_max = 0, s_stat_t0 = 0;
static uint32_t s_ping_sent_ms = 0, s_ping_rtt_ms = 0, s_ping_rtt_max = 0;

static const size_t kPrebuffer = AUDIO_RATE * 80 / 1000;  // 80 ms
static const size_t kMaxBuffered = AUDIO_RATE * 350 / 1000; // drop above this (clock drift)

// pending work (guarded by s_mux)
static bool p_freq[2], p_rit[2], p_rit_set[2], p_step[2], p_mode[2], p_speed, p_abort, p_split, w_split;
static uint64_t w_freq[2];
static int w_rit[2], w_speed;
static bool w_rit_on[2];
static uint8_t w_step[2], w_mode[2];
static uint32_t last_freq_send[2], reconcile_at[2], last_rit_send[2], rit_reconcile_at[2], step_reconcile_at[2];
static uint32_t last_speed_send, speed_reconcile_at;
static std::string p_cw;
static bool s_cw_space; // the last KY chunk ended on a word gap: lead the next one with a space
static uint32_t last_tb_ms = 0, last_tx_ms = 0;

static uint32_t now_ms() { return (uint32_t)(esp_timer_get_time() / 1000); }
static void lock() { xSemaphoreTake(s_mux, portMAX_DELAY); }
static void unlock() { xSemaphoreGive(s_mux); }

const Band kBands[] = {
    {"160m", 1800000, 2000000},   {"80m", 3500000, 4000000},   {"60m", 5250000, 5450000},
    {"40m", 7000000, 7300000},    {"30m", 10100000, 10150000}, {"20m", 14000000, 14350000},
    {"17m", 18068000, 18168000},  {"15m", 21000000, 21450000}, {"12m", 24890000, 24990000},
    {"10m", 28000000, 29700000},  {"6m", 50000000, 54000000},
};
const int kNumBands = sizeof(kBands) / sizeof(kBands[0]);

int band_of(uint64_t hz)
{
    for (int i = 0; i < kNumBands; i++)
        if (hz >= kBands[i].lo && hz <= kBands[i].hi) return i;
    return -1;
}

uint32_t step_hz(uint8_t n)
{
    uint32_t hz = 1;
    while (n--) hz *= 10;
    return hz;
}

const char *mode_name(uint8_t md)
{
    switch (md) {
    case 1: return "LSB";
    case 2: return "USB";
    case 3: return "CW";
    case 4: return "FM";
    case 5: return "AM";
    case 6: return "DATA";
    case 7: return "CW-R";
    case 9: return "DATA-R";
    default: return "";
    }
}

bool is_cw(uint8_t md) { return md == 3 || md == 7; }

// ------------------------------------------------------------------ socket helpers
static void close_sock()
{
    if (s_sock >= 0) {
        close(s_sock);
        s_sock = -1;
    }
}

static void set_status(Status st, const char *err = nullptr)
{
    lock();
    s_st.status = st;
    s_st.error = err ? err : "";
    if (st != Status::ONLINE) {
        s_st.tx = false;
        s_st.cw_busy = false;
        s_st.have_freq[0] = s_st.have_freq[1] = false;
    }
    unlock();
}

static void fail(const char *why);

// A login that ends before the radio answers is usually a wrong password, but it is
// also what a bridge restart or a VPN blip mid-login looks like. Retry a few times
// (fail() already schedules the retry) and only then stop and wait for the user.
static void note_login_fail()
{
    if (++s_login_fails >= kMaxLoginFails) {
        s_auth_failed = true;
        ESP_LOGW(TAG, "%d logins in a row got no answer: check the K4 password", s_login_fails);
    }
}

static void fail(const char *why)
{
    ESP_LOGW(TAG, "%s", why);
    if (s_tx_audio) {
        // link gone mid-transmit: the K4 ends the transmission itself when the client drops
        s_tx_audio = false;
        audio_capture_enable(false);
    }
    close_sock();
    s_em_sent = false;
    s_audio_on = false;
    s_audio_started = false;
    set_status(Status::FAILED, why);
    s_next_try = now_ms() + kRetryMs;
}

static bool write_all(const uint8_t *p, size_t n)
{
    uint32_t t0 = now_ms();
    while (n > 0) {
        int w = send(s_sock, p, n, 0);
        if (w > 0) {
            p += w;
            n -= w;
        } else if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (now_ms() - t0 > 2000) return false;
            vTaskDelay(pdMS_TO_TICKS(2));
        } else {
            return false;
        }
    }
    return true;
}

static void send_cat(const char *text)
{
    if (s_sock < 0) return;
    // trace everything we send except the periodic keepalive/meter traffic
    if (strncmp(text, "PING", 4) != 0 && strncmp(text, "SM", 2) != 0 && strncmp(text, "TQ;", 3) != 0 &&
        strncmp(text, "KY ", 3) != 0)
        ESP_LOGI(TAG, "tx> %s", text);
    size_t n = strlen(text);
    uint8_t f[11 + 96 + 4];
    if (n > 96) return;
    memcpy(f, kHdr, 4);
    uint32_t len = n + 3;
    f[4] = len >> 24;
    f[5] = len >> 16;
    f[6] = len >> 8;
    f[7] = len;
    f[8] = f[9] = f[10] = 0;
    memcpy(f + 11, text, n);
    memcpy(f + 11 + n, kFtr, 4);
    if (!write_all(f, 11 + n + 4)) {
        ESP_LOGW(TAG, "link lost: send failed (errno %d) for %.8s", errno, text);
        fail("Connection to the radio was lost");
    }
}

static void sha384_hex(const std::string &s, char out[97])
{
    uint8_t h[48];
    mbedtls_sha512((const unsigned char *)s.data(), s.size(), h, 1);
    static const char hexd[] = "0123456789abcdef";
    for (int i = 0; i < 48; i++) {
        out[2 * i] = hexd[h[i] >> 4];
        out[2 * i + 1] = hexd[h[i] & 15];
    }
    out[96] = 0;
}

static bool do_connect()
{
    char port[8];
    snprintf(port, sizeof(port), "%u", s_port);
    struct addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = nullptr;
    if (getaddrinfo(s_host.c_str(), port, &hints, &res) != 0 || !res) {
        fail("Cannot resolve the radio address");
        return false;
    }
    s_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (s_sock < 0) {
        freeaddrinfo(res);
        fail("No socket available");
        return false;
    }
    fcntl(s_sock, F_SETFL, fcntl(s_sock, F_GETFL, 0) | O_NONBLOCK);
    int r = connect(s_sock, res->ai_addr, res->ai_addrlen);
    freeaddrinfo(res);
    if (r < 0 && errno != EINPROGRESS) {
        fail("Cannot reach the radio");
        return false;
    }
    fd_set wf;
    FD_ZERO(&wf);
    FD_SET(s_sock, &wf);
    struct timeval tv = {(long)(kConnectTimeoutMs / 1000), (long)((kConnectTimeoutMs % 1000) * 1000)};
    if (select(s_sock + 1, nullptr, &wf, nullptr, &tv) <= 0) {
        char m[96];
        snprintf(m, sizeof(m), "Cannot reach %s:%u", s_host.c_str(), s_port);
        fail(m);
        return false;
    }
    int err = 0;
    socklen_t el = sizeof(err);
    getsockopt(s_sock, SOL_SOCKET, SO_ERROR, &err, &el);
    if (err != 0) {
        char m[96];
        snprintf(m, sizeof(m), "Cannot reach %s:%u", s_host.c_str(), s_port);
        fail(m);
        return false;
    }
    int one = 1;
    setsockopt(s_sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    int rcv = 32 * 1024;
    setsockopt(s_sock, SOL_SOCKET, SO_RCVBUF, &rcv, sizeof(rcv));

    char h[97];
    sha384_hex(s_pass, h);
    if (!write_all((const uint8_t *)h, 96)) {
        fail("Connection to the radio was lost");
        return false;
    }
    s_ps = 0;
    s_hdr_idx = 0;
    s_status_since = s_last_rx = now_ms();
    lock();
    State fresh;
    fresh.status = Status::WAITING;
    s_st = fresh;
    unlock();
    ESP_LOGI(TAG, "connected to %s:%u, waiting for radio", s_host.c_str(), s_port);
    return true;
}

// ------------------------------------------------------------------ CAT parsing
static bool all_digits(const char *p, size_t n)
{
    if (n == 0) return false;
    for (size_t i = 0; i < n; i++)
        if (p[i] < '0' || p[i] > '9') return false;
    return true;
}

static uint64_t parse_u(const char *p, size_t n)
{
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) v = v * 10 + (p[i] - '0');
    return v;
}

// Called with s_mux held.
static void on_command(const char *p, size_t n)
{
    uint32_t now = now_ms();
    if (n >= 2 && p[0] == 'S' && p[1] == 'N' && s_ping_sent_ms) {
        // reply to our round-trip probe (serial number query)
        s_ping_rtt_ms = now - s_ping_sent_ms;
        if (s_ping_rtt_ms > s_ping_rtt_max) s_ping_rtt_max = s_ping_rtt_ms;
        s_ping_sent_ms = 0;
        return;
    }
    if (n >= 1 && p[0] == '?') {
        ESP_LOGW(TAG, "radio rejected a command: '%.*s'", (int)n, p);
        return;
    }
    if (n > 3 && p[0] == 'E' && p[1] == 'R' && p[2] != '0' && p[2] != '1') { // ERnn:text (not the ER0/ER1 echo)
        ESP_LOGW(TAG, "radio error: '%.*s'", (int)(n > 80 ? 80 : n), p);
        return;
    }
    if (n < 2) return;
    if (p[0] == 'F' && (p[1] == 'A' || p[1] == 'B') && n == 13 && all_digits(p + 2, 11)) {
        int rx = p[1] == 'B';
        if (p_freq[rx] || now - last_freq_send[rx] < kEchoIgnoreMs) return; // our own tuning echo
        uint64_t f = parse_u(p + 2, 11);
        if (s_sw_stage) {
            s_sw_last_push = now;
            if (s_sw_stage == 1 && rx == 0 && f == s_sw_fb) s_sw_fa_seen = true;
        }
        // trace jumps (band-sized changes), not every step of the knob
        if (!s_st.have_freq[rx] || (f > s_st.freq[rx] ? f - s_st.freq[rx] : s_st.freq[rx] - f) > 100000)
            ESP_LOGI(TAG, "rx< F%c %llu (was %llu)", rx ? 'B' : 'A', (unsigned long long)f,
                     (unsigned long long)s_st.freq[rx]);
        s_st.freq[rx] = f;
        s_st.have_freq[rx] = true;
        return;
    }
    if (p[0] == 'M' && p[1] == 'D') {
        int rx = -1, v = 0;
        if (n == 3 && all_digits(p + 2, 1)) rx = 0, v = p[2] - '0';
        else if (n == 4 && p[2] == '$' && all_digits(p + 3, 1)) rx = 1, v = p[3] - '0';
        if (rx >= 0) {
            if (s_sw_stage) s_sw_last_push = now;
            if (s_st.mode[rx] != v) ESP_LOGI(TAG, "rx< MD%s %d (was %d)", rx ? "$" : "", v, s_st.mode[rx]);
            s_st.mode[rx] = (uint8_t)v;
        }
        return;
    }
    if (p[0] == 'V' && p[1] == 'T') {
        int rx = 0;
        const char *q = p + 2;
        size_t m = n - 2;
        if (m > 0 && q[0] == '$') {
            rx = 1;
            q++;
            m--;
        }
        if ((m == 1 || m == 2) && q[0] >= '0' && q[0] <= '5') {
            if (m == 2 && !all_digits(q + 1, 1)) return;
            s_st.step[rx] = q[0] - '0';
            s_st.have_step[rx] = true;
        }
        return;
    }
    if (p[0] == 'R' && p[1] == 'T') {
        if (n == 3 && (p[2] == '0' || p[2] == '1')) s_st.rit_on[0] = p[2] == '1';
        else if (n == 4 && p[2] == '$' && (p[3] == '0' || p[3] == '1')) s_st.rit_on[1] = p[3] == '1';
        return;
    }
    if (p[0] == 'R' && p[1] == 'O') {
        int rx = 0;
        const char *q = p + 2;
        size_t m = n - 2;
        if (m > 0 && q[0] == '$') {
            rx = 1;
            q++;
            m--;
        }
        if (m == 5 && (q[0] == '+' || q[0] == '-') && all_digits(q + 1, 4)) {
            if (p_rit[rx] || now - last_rit_send[rx] < kEchoIgnoreMs) return;
            int v = (int)parse_u(q + 1, 4);
            s_st.rit_hz[rx] = q[0] == '-' ? -v : v;
        }
        return;
    }
    if (p[0] == 'K' && p[1] == 'S' && n == 5 && all_digits(p + 2, 3)) {
        if (p_speed || now - last_speed_send < kEchoIgnoreMs) return;
        s_st.speed = (int)parse_u(p + 2, 3);
        return;
    }
    if (p[0] == '#' && n > 4 && p[1] == 'S' && p[2] == 'P' && p[3] == 'N') {
        int rx = 0;
        const char *q = p + 4;
        size_t m = n - 4;
        if (m > 0 && q[0] == '$') {
            rx = 1;
            q++;
            m--;
        }
        if (m >= 4 && m <= 6 && all_digits(q, m)) {
            if (p_span[rx] || now - last_span_send[rx] < kEchoIgnoreMs) return;
            s_st.span[rx] = (uint32_t)parse_u(q, m);
        }
        return;
    }
    if (p[0] == 'T' && p[1] == 'M' && n == 14 && all_digits(p + 2, 12)) {
        // TMaaabbbcccddd: ALC, compression, forward power, SWR (pushed while transmitting)
        s_st.fwd_w = (int)parse_u(p + 8, 3);
        s_st.swr = parse_u(p + 11, 3) / 10.0f; // SWR x10
        return;
    }
    if (p[0] == 'S' && p[1] == 'M' && n >= 4 && p[2] != 'H') {
        // SMnn / SM$nn (some firmware answers with 4 digits)
        int rx = p[2] == '$';
        const char *q = p + 2 + rx;
        size_t m = n - 2 - rx;
        if (m >= 2 && m <= 4 && all_digits(q, m)) s_st.smeter[rx] = (int)parse_u(q, m);
        return;
    }
    if (p[0] == 'B' && p[1] == 'N') {
        // BNnn / BN$nn
        int rx = -1, v = 0;
        if (n == 4 && all_digits(p + 2, 2)) rx = 0, v = (int)parse_u(p + 2, 2);
        else if (n == 5 && p[2] == '$' && all_digits(p + 3, 2)) rx = 1, v = (int)parse_u(p + 3, 2);
        if (rx >= 0) {
            if (s_sw_stage) s_sw_last_push = now;
            if (s_st.band[rx] != v) ESP_LOGI(TAG, "rx< BN%s %d (was %d)", rx ? "$" : "", v, s_st.band[rx]);
            s_st.band[rx] = (int8_t)v;
        }
        return;
    }
    if (p[0] == 'B' && p[1] == 'W') {
        // BWnnnn / BW$nnnn, units of 10 Hz
        if (n == 6 && all_digits(p + 2, 4)) s_st.bw[0] = (uint16_t)(parse_u(p + 2, 4) * 10);
        else if (n == 7 && p[2] == '$' && all_digits(p + 3, 4)) s_st.bw[1] = (uint16_t)(parse_u(p + 3, 4) * 10);
        return;
    }
    if (p[0] == 'F' && p[1] == 'T' && n == 3 && (p[2] == '0' || p[2] == '1')) {
        s_st.split = p[2] == '1';
        return;
    }
    if (p[0] == 'T' && p[1] == 'B' && n >= 3 && all_digits(p + 2, n - 2)) {
        // Text buffer state: TB000 = empty. Anything else = CW text still queued.
        s_st.cw_busy = parse_u(p + 2, n - 2) != 0;
        last_tb_ms = now;
        return;
    }
    if (n == 2 && p[0] == 'T' && p[1] == 'X') {
        s_st.tx = true;
        return;
    }
    if (n == 2 && p[0] == 'R' && p[1] == 'X') {
        s_st.tx = false;
        s_st.fwd_w = 0;
        s_st.swr = 0;
        return;
    }
    if (n == 3 && p[0] == 'T' && p[1] == 'Q' && (p[2] == '0' || p[2] == '1')) {
        s_st.tx = p[2] == '1';
        return;
    }
}

static void on_cat(const char *s, size_t n)
{
    lock();
    size_t i = 0;
    while (i < n) {
        size_t j = i;
        while (j < n && s[j] != ';') j++;
        if (j > i) on_command(s + i, j - i);
        i = j + 1;
    }
    unlock();
}

static void on_audio(const uint8_t *f, size_t len)
{
    if (len < 8) return;
    uint8_t mode = f[3];
    int spc = f[4] | (f[5] << 8); // samples per channel (at the radio's 12 kHz)
    const uint8_t *d = f + 7;
    size_t dlen = len - 7;
    int n = 0; // mono samples produced at 16 kHz
    const AudioCfg &ac = store_audio();
    const int gain = ac.k4_gain;

    auto mix = [&](int l, int r) -> int {
        int v = ac.k4_chan == K4CH_MAIN ? l : ac.k4_chan == K4CH_SUB ? r : (l + r) / 2;
        v *= gain;
        return v > 32767 ? 32767 : (v < -32768 ? -32768 : v);
    };

    if (mode == 2 || mode == 3) {
        if (!s_k4dec) {
            s_k4dec = new esphome::mumble::OpusAudioDecoder();
            if (!s_k4dec->init(AUDIO_RATE, 2)) {
                delete s_k4dec;
                s_k4dec = nullptr;
                return;
            }
        }
        int64_t t0 = esp_timer_get_time();
        int got = s_k4dec->decode(d, dlen, s_k4pcm, 960);
        uint32_t us = (uint32_t)(esp_timer_get_time() - t0);
        s_stat_dec_us += us;
        if (us > s_stat_dec_max) s_stat_dec_max = us;
        s_stat_dec_n++;
        if (got <= 0) return;
        if (got > 1280) got = 1280;
        for (int i = 0; i < got; i++) s_k4mono[i] = (int16_t)mix(s_k4pcm[2 * i], s_k4pcm[2 * i + 1]);
        n = got;
    } else if (mode == 1) {
        // raw 16-bit stereo at 12 kHz -> 16 kHz (linear interpolation)
        int frames = (int)(dlen / 4);
        if (spc > 0 && spc < frames) frames = spc;
        const int16_t *s = (const int16_t *)d;
        int out = frames * 4 / 3;
        if (out > 1280) out = 1280;
        for (int i = 0; i < out; i++) {
            int pos4 = i * 3; // source position in quarters
            int k = pos4 / 4, fr = pos4 % 4;
            int k2 = k + 1 < frames ? k + 1 : k;
            int l = (s[2 * k] * (4 - fr) + s[2 * k2] * fr) / 4;
            int r = (s[2 * k + 1] * (4 - fr) + s[2 * k2 + 1] * fr) / 4;
            s_k4mono[i] = (int16_t)mix(l, r);
        }
        n = out;
    } else {
        if (s_bad_mode_logged != mode) {
            ESP_LOGW(TAG, "audio encode mode %u not supported", (unsigned)mode);
            s_bad_mode_logged = mode;
        }
        return;
    }
    s_audio_frames++;

    uint32_t now = now_ms();
    // Half duplex: while we transmit (Mumble or direct to the K4), radio audio is not played.
    if (mumble_app_tx_active() || s_tx_audio) {
        s_audio_started = false;
        return;
    }
    if (!s_audio_started || now - s_last_audio_ms > 300) {
        // (re)start: a short cushion of silence absorbs network jitter
        audio_play_flush();
        static const int16_t zero[160] = {0};
        for (size_t z = 0; z < kPrebuffer; z += 160) audio_play(zero, 160);
        s_audio_started = true;
    }
    s_last_audio_ms = now;
    // The radio's clock and ours drift apart: drop a packet if the queue grows too deep.
    if (audio_play_buffered() > kMaxBuffered) return;
    audio_play(s_k4mono, (size_t)n);
}

static int32_t rd_le32(const uint8_t *p) { return (int32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); }

static void on_pan(const uint8_t *f, size_t len)
{
    if (len < 27 + 64) return;
    int rx = f[4] ? 1 : 0;
    uint16_t nb = (uint16_t)(f[5] | (f[6] << 8));
    if (nb == 0 || nb > 1024 || 27u + nb > len) return;
    int64_t center = (int64_t)((uint64_t)(uint32_t)rd_le32(f + 11) | ((uint64_t)(uint32_t)rd_le32(f + 15) << 32));
    int32_t tier = rd_le32(f + 19);
    if (tier <= 0 || tier > 2000 || center <= 0) return;
    lock();
    PanFrame *pf = s_pan[rx];
    if (pf) {
        pf->center_hz = center;
        pf->tier_khz = tier;
        pf->nbins = nb;
        memcpy(pf->bins, f + 27, nb);
        pf->seq++;
    }
    unlock();
}

static void on_bytes(const uint8_t *p, size_t n)
{
    size_t i = 0;
    while (i < n) {
        switch (s_ps) {
        case 0:
            if (p[i] == kHdr[s_hdr_idx]) {
                if (++s_hdr_idx == 4) {
                    s_hdr_idx = 0;
                    s_ps = 1;
                    s_len_idx = 0;
                    s_len = 0;
                }
            } else {
                s_hdr_idx = (p[i] == kHdr[0]) ? 1 : 0;
            }
            i++;
            break;
        case 1:
            s_len = (s_len << 8) | p[i++];
            if (++s_len_idx == 4) {
                if (s_len == 0 || s_len > 4u * 1024 * 1024) {
                    s_ps = 0;
                } else {
                    s_ps = 2;
                    s_pos = 0;
                    s_keep = false;
                }
            }
            break;
        case 2: {
            if (s_pos == 0) {
                s_kind = p[i];
                if (s_kind < 4) s_stat_frames[s_kind]++;
                if (s_kind == 0) s_keep = s_buf && s_len <= kMaxCat;
                else if (s_kind == 1) s_keep = s_audio_on && s_abuf && s_k4pcm && s_k4mono && s_len <= kMaxAudio;
                else if (s_kind == 2) s_keep = s_pan_on && s_pbuf && s_len <= kMaxPan;
                else s_keep = false; // mini-pan: skipped
            }
            size_t take = s_len - s_pos;
            if (take > n - i) take = n - i;
            if (s_keep) {
                uint8_t *dst = s_kind == 0 ? s_buf : (s_kind == 1 ? s_abuf : s_pbuf);
                memcpy(dst + s_pos, p + i, take);
            }
            s_pos += take;
            i += take;
            if (s_pos == s_len) {
                s_ps = 3;
                s_ftr_idx = 0;
            }
            break;
        }
        case 3:
            i++;
            if (++s_ftr_idx == 4) {
                s_ps = 0;
                bool first = false;
                lock();
                if (s_st.status == Status::WAITING) {
                    s_st.status = Status::ONLINE;
                    s_st.error.clear();
                    first = true;
                }
                unlock();
                if (first) {
                    ESP_LOGI(TAG, "radio online");
                    s_login_fails = 0;
                    s_session++;
                    s_ab_unsupported = false; // re-test AB on every connection
                    s_swap_check_at = 0;
                    p_swap = p_swap_emulate = false;
                    s_sw_stage = 0;
                    s_status_since = now_ms();
                    s_last_ping = 0;
                    s_last_poll = now_ms();
                    send_cat("RDY;"); // full state dump (also puts the link in AI4 push mode)
                    // ...and ask explicitly for everything the stick shows, so the display
                    // matches the physical radio even if the dump is missing something
                    send_cat("FA;FB;MD;MD$;BN;BN$;FT;VT;VT$;BW;BW$;RT;RT$;RO;RO$;");
                    send_cat("KS;TQ;#SPN;#SPN$;");
                }
                if (s_keep && s_kind == 0 && s_len > 3) on_cat((const char *)s_buf + 3, s_len - 3);
                else if (s_keep && s_kind == 1) on_audio(s_abuf, s_len);
                else if (s_keep && s_kind == 2) on_pan(s_pbuf, s_len);
                s_keep = false;
            }
            break;
        }
    }
}

// ------------------------------------------------------------------ task
// One audio frame to the radio: kind 1, ver 1, seq | encode mode | frame size (LE, per
// channel) | sample-rate code | data. Mode 3 = Opus, the radio's default (EM3).
static void send_tx_audio(const uint8_t *opus, int n)
{
    if (s_sock < 0 || n <= 0 || n > 400) return;
    uint8_t f[12 + 7 + 400 + 4];
    uint32_t len = 7 + n;
    memcpy(f, kHdr, 4);
    f[4] = len >> 24;
    f[5] = len >> 16;
    f[6] = len >> 8;
    f[7] = len;
    f[8] = 1;            // kind: audio
    f[9] = 1;            // version
    f[10] = s_tx_seq++;  // sequence
    f[11] = 3;           // encode mode: Opus
    f[12] = kTxFrame & 0xff;
    f[13] = kTxFrame >> 8;
    f[14] = 0;           // 12 kHz
    memcpy(f + 15, opus, n);
    memcpy(f + 15 + n, kFtr, 4);
    if (!write_all(f, 15 + n + 4)) {
        ESP_LOGW(TAG, "link lost: TX audio send failed (errno %d)", errno);
        fail("Connection to the radio was lost");
    }
}

static void tx_audio_stop(const char *why)
{
    if (!s_tx_audio) return;
    s_tx_audio = false;
    audio_capture_enable(false);
    send_cat("RX;"); // the radio also drops TX when the stream stops; this makes it prompt
    ESP_LOGI(TAG, "TX audio stopped (%s, %lu ms)", why, (unsigned long)(now_ms() - s_tx_started));
}

static void tx_audio_service(uint32_t now)
{
    bool want = s_ptt && store_radio_audio();
    if (!want) s_tx_locked_out = false;
    if (want && s_tx_locked_out) want = false;
    if (want && !s_tx_audio) {
        if (!s_k4enc) {
            s_k4enc = new esphome::mumble::OpusAudioEncoder();
            if (!s_k4enc->init(kTxRate, 2)) {
                delete s_k4enc;
                s_k4enc = nullptr;
                ESP_LOGE(TAG, "TX audio: Opus encoder init failed");
                return;
            }
            s_k4enc->set_bitrate(32000);
        }
        s_tx_audio = true;
        s_tx_started = now;
        audio_capture_enable(true);
        audio_play_flush();
        ESP_LOGI(TAG, "TX audio started");
    } else if (!want && s_tx_audio) {
        tx_audio_stop("PTT released");
    }
    if (!s_tx_audio) return;
    if (now - s_tx_started > kTxMaxMs) {
        tx_audio_stop("3 minute limit");
        s_tx_locked_out = true;
        return;
    }
    // 16 kHz mono mic -> 12 kHz stereo (linear interpolation, L = R), 20 ms per frame
    static int16_t mic[AUDIO_FRAME];
    static int16_t st[kTxFrame * 2];
    static uint8_t opus[400];
    for (int guard = 0; guard < 3 && audio_mic_read(mic, AUDIO_FRAME); guard++) {
        for (int i = 0; i < kTxFrame; i++) {
            int pos4 = i * 16 / 3;             // source position in quarter samples (x4/3 step)
            int k = pos4 >> 2, fr = pos4 & 3;
            int k2 = k + 1 < AUDIO_FRAME ? k + 1 : k;
            int16_t v = (int16_t)((mic[k] * (4 - fr) + mic[k2] * fr) / 4);
            st[2 * i] = st[2 * i + 1] = v;
        }
        int n = s_k4enc->encode_frame(st, kTxFrame, opus, sizeof(opus));
        if (n > 0) send_tx_audio(opus, n);
        if (s_sock < 0) return;
    }
}

static void service_online(uint32_t now)
{
    tx_audio_service(now);
    // Receive audio routing can change at any time from Settings.
    bool want_audio = store_radio_audio();
    if (want_audio && !s_em_sent) {
        send_cat("EM3;"); // Opus encoding for the audio stream
        s_em_sent = true;
    }
    if (want_audio != s_audio_on) {
        s_audio_on = want_audio;
        s_audio_started = false;
        if (!want_audio) audio_play_flush();
        ESP_LOGI(TAG, "K4 audio %s", want_audio ? "on" : "off");
    }
    if (now - s_last_ping >= 1000) {
        char c[24];
        snprintf(c, sizeof(c), "PING%lu;", (unsigned long)(now / 1000));
        send_cat(c);
        s_last_ping = now;
    }
    // Round-trip probe: SN; (serial number) is only ever sent in reply to a query, so timing
    // its answer measures how far behind the stream we are (replies queue behind audio/pan).
    if (s_ping_sent_ms == 0 && now - s_stat_t0 >= 5000 && now - s_stat_t0 < 5100) {
        send_cat("SN;");
        s_ping_sent_ms = now;
    }
    if (now - s_stat_t0 >= 10000) {
        uint32_t dt = now - s_stat_t0;
        ESP_LOGI(TAG, "link: %lu KB/s  frames cat %lu audio %lu pan %lu mini %lu  decode avg %lu us max %lu us  "
                      "loop max %lu ms  query RTT %lu ms (max %lu)",
                 (unsigned long)(s_stat_bytes / dt), (unsigned long)s_stat_frames[0], (unsigned long)s_stat_frames[1],
                 (unsigned long)s_stat_frames[2], (unsigned long)s_stat_frames[3],
                 (unsigned long)(s_stat_dec_n ? s_stat_dec_us / s_stat_dec_n : 0), (unsigned long)s_stat_dec_max,
                 (unsigned long)s_stat_loop_max, (unsigned long)s_ping_rtt_ms, (unsigned long)s_ping_rtt_max);
        s_stat_bytes = s_stat_dec_us = s_stat_dec_max = s_stat_dec_n = s_stat_loop_max = 0;
        memset(s_stat_frames, 0, sizeof(s_stat_frames));
        s_stat_t0 = now;
        s_ping_sent_ms = 0;
    }
    // No periodic polling: RDY; puts the link in AI4 (push) mode, and Elecraft's
    // K4-Remote Protocol rev. A1 asks clients to avoid polling. The one exception is
    // the S-meter, which is GET-only; it is polled only while the K4 page shows it.
    (void)s_last_poll;
    int smrx = s_sm_rx;
    if (smrx >= 0 && now - s_last_sm_poll >= kSmPollMs) {
        send_cat(smrx ? "SM$;" : "SM;");
        s_last_sm_poll = now;
    }

    // Collect pending work under the lock, send after releasing it.
    char out[8][80];
    int nout = 0;
    std::string cw;
    lock();
    if (p_abort) {
        // K4 keyer abort (QK4/TR4W): stop the KY text and the transmission.
        snprintf(out[nout++], 80, "KY \x04;RX;");
        p_abort = false;
        p_cw.clear();
        s_cw_space = false;
    }
    if (p_split && nout < 7) {
        snprintf(out[nout++], 80, "FT%d;", w_split ? 1 : 0);
        p_split = false;
    }
    if (p_swap) {
        // swap on the radio, then read back what it now has (it also pushes changes)
        snprintf(out[nout++], 80, "%s;FA;FB;MD;MD$;BN;BN$;VT;VT$;BW;BW$;", p_swap_all ? "AB5" : "AB2");
        p_swap = false;
        s_swap_check_at = now + 1200;
        ESP_LOGI(TAG, "swap: sent %s (A %llu md%u, B %llu md%u)", p_swap_all ? "AB5" : "AB2",
                 (unsigned long long)s_sw_fa, s_sw_ma, (unsigned long long)s_sw_fb, s_sw_mb);
    }
    // Verify the AB swap: VFO A should now hold the old VFO B frequency.
    if (s_swap_check_at && (int32_t)(now - s_swap_check_at) >= 0) {
        s_swap_check_at = 0;
        if (s_st.freq[0] != s_sw_fb) {
            ESP_LOGW(TAG, "swap: radio did not swap (A is %llu, expected %llu) - using FA/FB/MD instead",
                     (unsigned long long)s_st.freq[0], (unsigned long long)s_sw_fb);
            s_ab_unsupported = true;
            p_swap_emulate = true;
        } else {
            ESP_LOGI(TAG, "swap: confirmed (A %llu md%u, B %llu md%u)", (unsigned long long)s_st.freq[0],
                     s_st.mode[0], (unsigned long long)s_st.freq[1], s_st.mode[1]);
        }
    }
    // Emulated swap, staged (see s_sw_stage).
    bool modes = s_sw_all && s_sw_ma && s_sw_mb;
    if (p_swap_emulate && nout < 6) {
        p_swap_emulate = false;
        s_sw_stage = 1;
        s_sw_retries = 0;
        s_sw_fa_seen = false;
        s_sw_t = s_sw_last_push = now;
        snprintf(out[nout++], 80, "FA%011llu;", (unsigned long long)s_sw_fb);
        ESP_LOGI(TAG, "swap 1/2: A <- %llu (then B <- %llu%s)", (unsigned long long)s_sw_fb,
                 (unsigned long long)s_sw_fa, modes ? ", modes" : "");
    } else if (s_sw_stage == 1 && nout < 6) {
        // wait until VFO A is there and the radio has gone quiet (its band change is done)
        bool there = s_sw_fa_seen; // the radio's own FA push, not the stick's predicted value
        bool quiet = now - s_sw_last_push >= kSwSettleMs;
        if ((there && quiet) || now - s_sw_t >= kSwStageMax) {
            s_sw_stage = 2;
            s_sw_t = s_sw_last_push = now;
            snprintf(out[nout++], 80, "FB%011llu;", (unsigned long long)s_sw_fa);
            if (modes) snprintf(out[nout++], 80, "MD%u;MD$%u;", s_sw_mb, s_sw_ma);
            snprintf(out[nout++], 80, "FA;FB;MD;MD$;BN;BN$;VT;VT$;BW;BW$;");
            ESP_LOGI(TAG, "swap 2/2: B <- %llu%s (A %s after %lu ms)", (unsigned long long)s_sw_fa,
                     modes ? ", modes" : "", there ? "settled" : "NOT confirmed", (unsigned long)(now - s_sw_t));
        }
    } else if (s_sw_stage == 2 && nout < 6) {
        bool quiet = now - s_sw_last_push >= kSwSettleMs;
        if (quiet || now - s_sw_t >= kSwStageMax) {
            bool ok_f = s_st.freq[0] == s_sw_fb && s_st.freq[1] == s_sw_fa;
            bool ok_m = !modes || (s_st.mode[0] == s_sw_mb && s_st.mode[1] == s_sw_ma);
            if (ok_f && ok_m) {
                s_sw_stage = 0;
                ESP_LOGI(TAG, "swap done: A %llu md%u, B %llu md%u", (unsigned long long)s_st.freq[0],
                         s_st.mode[0], (unsigned long long)s_st.freq[1], s_st.mode[1]);
            } else if (s_sw_retries++ < 2) {
                // the radio changed something back: set what is wrong again
                s_sw_t = s_sw_last_push = now;
                if (s_st.freq[0] != s_sw_fb) snprintf(out[nout++], 80, "FA%011llu;", (unsigned long long)s_sw_fb);
                if (s_st.freq[1] != s_sw_fa) snprintf(out[nout++], 80, "FB%011llu;", (unsigned long long)s_sw_fa);
                if (!ok_m) snprintf(out[nout++], 80, "MD%u;MD$%u;", s_sw_mb, s_sw_ma);
                snprintf(out[nout++], 80, "FA;FB;MD;MD$;");
                ESP_LOGW(TAG, "swap retry %d: A %llu md%u, B %llu md%u", s_sw_retries,
                         (unsigned long long)s_st.freq[0], s_st.mode[0], (unsigned long long)s_st.freq[1],
                         s_st.mode[1]);
            } else {
                s_sw_stage = 0;
                ESP_LOGW(TAG, "swap incomplete: A %llu md%u, B %llu md%u", (unsigned long long)s_st.freq[0],
                         s_st.mode[0], (unsigned long long)s_st.freq[1], s_st.mode[1]);
            }
        }
    }
    if (!p_cw.empty()) {
        // The K4 takes at most 60 characters per KY. Split at a word gap and keep the
        // space that starts the next chunk in front of it (the K4 trims trailing spaces).
        size_t cut = p_cw.size() <= 60 ? p_cw.size() : p_cw.rfind(' ', 60);
        if (cut == std::string::npos || cut == 0) cut = 60;
        cw = p_cw.substr(0, cut);
        p_cw.erase(0, cut);
        last_tb_ms = now;
    }
    // Safety net: clear the busy flag if the radio has gone quiet (no TB push, not keyed).
    if (s_st.tx) last_tx_ms = now;
    if (s_st.cw_busy && !s_st.tx && now - last_tb_ms > 3000 && now - last_tx_ms > 3000) s_st.cw_busy = false;
    for (int rx = 0; rx < 2 && nout < 6; rx++) {
        const char *d = rx ? "$" : "";
        if (p_freq[rx] && now - last_freq_send[rx] >= kTuneMinGapMs) {
            snprintf(out[nout++], 80, "F%c%011llu;", rx ? 'B' : 'A', (unsigned long long)w_freq[rx]);
            p_freq[rx] = false;
            last_freq_send[rx] = now;
            reconcile_at[rx] = now + 400;
        } else if (reconcile_at[rx] && (int32_t)(now - reconcile_at[rx]) >= 0 && !p_freq[rx]) {
            snprintf(out[nout++], 80, rx ? "FB;" : "FA;");
            reconcile_at[rx] = 0;
        }
        if (p_rit_set[rx]) {
            snprintf(out[nout++], 80, "RT%s%d;", d, w_rit_on[rx] ? 1 : 0);
            p_rit_set[rx] = false;
        }
        if (p_rit[rx] && now - last_rit_send[rx] >= kTuneMinGapMs && nout < 7) {
            int v = w_rit[rx];
            snprintf(out[nout++], 80, "RO%s%c%04d;", d, v < 0 ? '-' : '+', abs(v));
            p_rit[rx] = false;
            last_rit_send[rx] = now;
            rit_reconcile_at[rx] = now + 400;
        } else if (rit_reconcile_at[rx] && (int32_t)(now - rit_reconcile_at[rx]) >= 0 && !p_rit[rx] && nout < 7) {
            snprintf(out[nout++], 80, "RO%s;", d);
            rit_reconcile_at[rx] = 0;
        }
        if (p_step[rx] && nout < 7) {
            uint8_t m = s_st.mode[rx];
            if (m) snprintf(out[nout++], 80, "VT%s%u%u;", d, (unsigned)w_step[rx], (unsigned)m);
            p_step[rx] = false;
            step_reconcile_at[rx] = now + 400;
        } else if (step_reconcile_at[rx] && (int32_t)(now - step_reconcile_at[rx]) >= 0 && nout < 7) {
            snprintf(out[nout++], 80, "VT%s;", d);
            step_reconcile_at[rx] = 0;
        }
        if (p_span[rx] && now - last_span_send[rx] >= 150 && nout < 7) {
            snprintf(out[nout++], 80, "#SPN%s%lu;", d, (unsigned long)w_span[rx]);
            p_span[rx] = false;
            last_span_send[rx] = now;
        }
        if (p_band[rx] && nout < 7) {
            snprintf(out[nout++], 80, "BN%s%02d;", d, w_band[rx]);
            p_band[rx] = false;
        }
        if (p_mode[rx] && nout < 7) {
            snprintf(out[nout++], 80, "MD%s%u;", d, (unsigned)w_mode[rx]);
            p_mode[rx] = false;
        }
    }
    if (p_speed && now - last_speed_send >= 120 && nout < 8) {
        snprintf(out[nout++], 80, "KS%03d;", w_speed);
        p_speed = false;
        last_speed_send = now;
        speed_reconcile_at = now + 500;
    } else if (speed_reconcile_at && (int32_t)(now - speed_reconcile_at) >= 0 && !p_speed && nout < 8) {
        snprintf(out[nout++], 80, "KS;");
        speed_reconcile_at = 0;
    }
    unlock();

    for (int i = 0; i < nout && s_sock >= 0; i++) send_cat(out[i]);
    if (!cw.empty() && s_sock >= 0) {
        std::string c = "KY " + cw + ";";
        ESP_LOGI(TAG, "CW: %s", cw.c_str());
        send_cat(c.c_str());
    }
}

static void client_task(void *)
{
    s_buf = (uint8_t *)heap_caps_malloc(kMaxCat, MALLOC_CAP_SPIRAM);
    s_abuf = (uint8_t *)heap_caps_malloc(kMaxAudio, MALLOC_CAP_SPIRAM);
    s_k4pcm = (int16_t *)heap_caps_malloc(960 * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    s_k4mono = (int16_t *)heap_caps_malloc(1280 * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    s_pbuf = (uint8_t *)heap_caps_malloc(kMaxPan, MALLOC_CAP_SPIRAM);
    for (int r = 0; r < 2; r++) {
        void *m = heap_caps_calloc(1, sizeof(PanFrame), MALLOC_CAP_SPIRAM);
        s_pan[r] = m ? new (m) PanFrame() : nullptr;
    }
    static uint8_t rx[1460];
    for (;;) {
        uint32_t now = now_ms();

        bool changed, retry_now, close_now;
        lock();
        changed = s_cfg_changed;
        retry_now = s_retry_now;
        close_now = s_close_now;
        s_cfg_changed = s_retry_now = s_close_now = false;
        unlock();
        if (close_now) {
            if (s_tx_audio) {
                s_tx_audio = false;
                audio_capture_enable(false);
            }
            if (s_sock >= 0) {
                send_cat("RX;"); // never leave anything keyed behind
                close_sock();
            }
            s_em_sent = false;
            s_audio_on = false;
            s_audio_started = false;
            audio_play_flush();
            set_status(Status::IDLE, "Disconnected");
            ESP_LOGI(TAG, "disconnected by the user");
        }
        if (changed) {
            close_sock();
            s_em_sent = false;
            s_audio_on = false;
            s_auth_failed = false;
            s_login_fails = 0;
            s_next_try = 0;
            set_status(s_host.empty() ? Status::NO_CONFIG : Status::IDLE);
        }
        // Paused (at boot, or after Bye): stay off until retry() - the Connect K4 button.
        if (s_paused) {
            lock();
            bool show_cfg = s_st.status != Status::IDLE && s_st.status != Status::NO_CONFIG;
            unlock();
            if (show_cfg) set_status(s_host.empty() ? Status::NO_CONFIG : Status::IDLE);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (retry_now) {
            s_auth_failed = false;
            s_login_fails = 0;
            s_next_try = 0;
        }

        Status st;
        lock();
        st = s_st.status;
        unlock();

        if (s_sock < 0) {
            if (s_host.empty()) {
                if (st != Status::NO_CONFIG) set_status(Status::NO_CONFIG);
                vTaskDelay(pdMS_TO_TICKS(200));
                continue;
            }
            // Wrong password: do not hammer the radio; wait for an explicit retry.
            bool can_try = wifi_mgr_connected() && !s_auth_failed && (int32_t)(now - s_next_try) >= 0;
            if (!can_try) {
                if (!wifi_mgr_connected() && st != Status::FAILED) set_status(Status::IDLE, "Waiting for Wi-Fi");
                vTaskDelay(pdMS_TO_TICKS(200));
                continue;
            }
            set_status(Status::CONNECTING);
            do_connect();
            continue;
        }

        // ---- read
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(s_sock, &rf);
        struct timeval tv = {0, 10000};
        int sel = select(s_sock + 1, &rf, nullptr, nullptr, &tv);
        uint32_t t_proc = now_ms(); // processing time of this pass (logged as "loop max")
        if (sel > 0) {
            for (int guard = 0; guard < 16; guard++) {
                int n = recv(s_sock, rx, sizeof(rx), MSG_DONTWAIT);
                if (n > 0) {
                    s_last_rx = now_ms();
                    s_stat_bytes += n;
                    on_bytes(rx, n);
                } else if (n == 0) {
                    if (st != Status::WAITING)
                        ESP_LOGW(TAG, "link lost: peer closed the connection (last rx %lu ms ago, last ping %lu ms ago)",
                                 (unsigned long)(now_ms() - s_last_rx), (unsigned long)(now_ms() - s_last_ping));
                    fail(st == Status::WAITING ? "Radio closed the link. Check the password."
                                               : "Connection to the radio was lost");
                    if (st == Status::WAITING) note_login_fail();
                    break;
                } else {
                    if (errno != EAGAIN && errno != EWOULDBLOCK) {
                        ESP_LOGW(TAG, "link lost: recv error errno %d", errno);
                        fail("Connection to the radio was lost");
                    }
                    break;
                }
            }
        }
        if (s_sock < 0) continue;

        now = now_ms();
        lock();
        st = s_st.status;
        unlock();
        if (st == Status::WAITING) {
            if (now - s_status_since > kAuthTimeoutMs) {
                fail("No answer from the radio. Check the password.");
                note_login_fail();
            }
            continue;
        }
        if (now - s_last_rx > kSilenceTimeoutMs) {
            ESP_LOGW(TAG, "link lost: no data from the radio for %lu ms", (unsigned long)(now - s_last_rx));
            fail("Connection to the radio was lost");
            continue;
        }
        service_online(now);
        uint32_t took = now_ms() - t_proc;
        if (took > s_stat_loop_max) s_stat_loop_max = took;
    }
}

// ------------------------------------------------------------------ public API
void start()
{
    s_mux = xSemaphoreCreateMutex();
    // Larger stack: this task also decodes the K4's Opus audio stream. Keep it in PSRAM so
    // internal RAM stays free for the relay/TLS tasks.
    if (xTaskCreatePinnedToCoreWithCaps(client_task, "k4", 12288, nullptr, 7, nullptr, 0,
                                       MALLOC_CAP_SPIRAM) != pdPASS) {
        ESP_LOGW(TAG, "no PSRAM for the K4 task stack; using internal RAM");
        xTaskCreatePinnedToCore(client_task, "k4", 12288, nullptr, 7, nullptr, 0);
    }
    rsp::start();
}

void configure(const char *host, uint16_t port, const char *password)
{
    lock();
    s_host = host ? host : "";
    s_port = port ? port : 9205;
    s_pass = password ? password : "";
    s_cfg_changed = true; // reconnects with the new settings only if not paused
    unlock();
    // relay or direct: the other backend goes quiet
    rsp::configure();
    if (rsp::active()) {
        lock();
        s_close_now = true;
        s_paused = true;
        unlock();
    }
}

void retry()
{
    if (rsp::active()) return rsp::retry();
    lock();
    s_retry_now = true;
    s_paused = false;
    unlock();
}

void disconnect()
{
    rsp::disconnect(); // either way: never leave the relay link up behind the user
    if (rsp::active()) return;
    lock();
    s_close_now = true;
    s_paused = true;
    unlock();
}

void set_ptt(bool down)
{
    s_ptt = down && !rsp::active();
    rsp::set_ptt(down && rsp::active());
}
bool tx_audio_active() { return rsp::active() ? rsp::tx_audio_active() : s_tx_audio; }

void smeter_enable(int rx)
{
    s_sm_rx = (rx == 0 || rx == 1) ? rx : -1;
    if (s_sm_rx < 0) {
        lock();
        s_st.smeter[0] = s_st.smeter[1] = -1;
        unlock();
    }
}

void snapshot(State &out)
{
    if (rsp::active()) return rsp::snapshot(out);
    lock();
    out = s_st;
    unlock();
}

void set_freq(int rx, uint64_t hz)
{
    if (rsp::active()) return rsp::set_freq(rx, hz);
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
    if (rsp::active()) return rsp::set_step(rx, n);
    if (rx < 0 || rx > 1 || n > 5) return;
    lock();
    s_st.step[rx] = n;
    s_st.have_step[rx] = true;
    w_step[rx] = n;
    p_step[rx] = true;
    unlock();
}

void set_split(bool on)
{
    if (rsp::active()) return rsp::set_split(on);
    lock();
    s_st.split = on;
    w_split = on;
    p_split = true;
    unlock();
}

void set_rit(int rx, bool on)
{
    if (rsp::active()) return rsp::set_rit(rx, on);
    if (rx < 0 || rx > 1) return;
    lock();
    s_st.rit_on[rx] = on;
    w_rit_on[rx] = on;
    p_rit_set[rx] = true;
    unlock();
}

void set_rit_offset(int rx, int hz)
{
    if (rsp::active()) return rsp::set_rit_offset(rx, hz);
    if (rx < 0 || rx > 1) return;
    if (hz > 9999) hz = 9999;
    if (hz < -9999) hz = -9999;
    lock();
    s_st.rit_hz[rx] = hz;
    w_rit[rx] = hz;
    p_rit[rx] = true;
    unlock();
}

void set_mode(int rx, uint8_t md)
{
    if (rsp::active()) return rsp::set_mode(rx, md);
    if (rx < 0 || rx > 1) return;
    lock();
    s_st.mode[rx] = md;
    w_mode[rx] = md;
    p_mode[rx] = true;
    unlock();
}

void set_speed(int wpm)
{
    if (rsp::active()) return rsp::set_speed(wpm);
    if (wpm < 8) wpm = 8;
    if (wpm > 100) wpm = 100;
    lock();
    s_st.speed = wpm;
    w_speed = wpm;
    p_speed = true;
    unlock();
}

void set_span(int rx, uint32_t hz)
{
    if (rsp::active()) return rsp::set_span(rx, hz);
    if (rx < 0 || rx > 1) return;
    if (hz < 5000) hz = 5000;
    if (hz > 368000) hz = 368000;
    lock();
    s_st.span[rx] = hz;
    w_span[rx] = hz;
    p_span[rx] = true;
    unlock();
}

void spectrum_enable(bool on)
{
    if (rsp::active()) return rsp::spectrum_enable(on);
    s_pan_on = on;
}

uint32_t session_id() { return rsp::active() ? rsp::session_id() : s_session; }

void swap_ab(bool all)
{
    if (rsp::active()) return rsp::swap_ab(all);
    lock();
    if (s_sw_stage || p_swap_emulate) {
        // a swap is still running (it takes 1-2 s); a second press would swap mid-way
        unlock();
        ESP_LOGI(TAG, "swap: still busy, press ignored");
        return;
    }
    if (s_st.status == Status::ONLINE) {
        // remember the "before" state: used to verify the swap and, if needed, to emulate it
        s_sw_fa = s_st.freq[0];
        s_sw_fb = s_st.freq[1];
        s_sw_ma = s_st.mode[0];
        s_sw_mb = s_st.mode[1];
        s_sw_all = all;
        // swap our copy at once so the display follows the press; the radio's pushes confirm it
        auto sw = [](auto &a) {
            auto t = a[0];
            a[0] = a[1];
            a[1] = t;
        };
        sw(s_st.freq);
        sw(s_st.have_freq);
        sw(s_st.band);
        if (all) {
            sw(s_st.mode);
            sw(s_st.step);
            sw(s_st.have_step);
            sw(s_st.bw);
        }
        // AB5/AB2 are accepted by this radio but do not swap (seen in the trace), so the
        // swap is always done with explicit FA/FB (and MD/MD$ across bands).
        p_swap_emulate = true;
        p_swap_all = all;
        // pending tuning for one VFO must not land on the other after the swap
        p_freq[0] = p_freq[1] = false;
        reconcile_at[0] = reconcile_at[1] = 0;
        last_freq_send[0] = last_freq_send[1] = 0; // accept the radio's FA/FB right away
    }
    unlock();
}

void swap_split()
{
    if (rsp::active()) return rsp::swap_split();
    swap_ab(true); // direct K4: swap the VFO A and B frequencies and modes
}

void set_band(int rx, int bn)
{
    if (rsp::active()) return rsp::set_band(rx, bn);
    if (rx < 0 || rx > 1 || bn < 0 || bn >= kNumBands) return;
    lock();
    s_st.band[rx] = (int8_t)bn;
    w_band[rx] = bn;
    p_band[rx] = true;
    unlock();
}

bool spectrum_get(int rx, PanFrame &out, uint32_t after_seq)
{
    if (rsp::active()) return rsp::spectrum_get(rx, out, after_seq);
    if (rx < 0 || rx > 1) return false;
    bool fresh = false;
    lock();
    PanFrame *pf = s_pan[rx];
    if (pf && pf->seq != after_seq && pf->nbins) {
        out.seq = pf->seq;
        out.center_hz = pf->center_hz;
        out.tier_khz = pf->tier_khz;
        out.nbins = pf->nbins;
        memcpy(out.bins, pf->bins, pf->nbins);
        fresh = true;
    }
    unlock();
    return fresh;
}

bool send_cw(const char *text)
{
    if (rsp::active()) return rsp::send_cw(text);
    // The K4 silently discards KY in SSB, AM and FM. CW text implies CW mode.
    if (s_st.mode[0] != 3 && s_st.mode[0] != 7) set_mode(0, 3);
    // KY text: upper case, no ';' (the CAT terminator), at most 120 characters (the
    // engine's limit). The CAT loop splits the buffer into 60-character KY chunks.
    std::string t;
    for (const char *p = text; *p && t.size() < 120; p++) {
        char c = *p;
        if (c == ';' || (unsigned char)c < 0x20 || (unsigned char)c > 0x7e) continue;
        if (c >= 'a' && c <= 'z') c -= 32;
        t += c;
    }
    if (t.find_first_not_of(' ') == std::string::npos) return false;
    lock();
    bool ok = s_st.status == Status::ONLINE;
    if (ok) {
        // The K4 trims trailing spaces from KY: carry a word gap into the next chunk.
        if (s_cw_space) t.insert(t.begin(), ' ');
        s_cw_space = t.back() == ' ';
        if (p_cw.size() + t.size() <= 120) p_cw += t; // typed text follows what is still waiting
        else p_cw = t;
        s_st.cw_busy = true; // optimistic until the radio's TB push arrives
    }
    unlock();
    return ok;
}

void cw_keyboard_hold(uint32_t ms)
{
    if (rsp::active()) rsp::cw_keyboard_hold(ms);
}

void abort_tx()
{
    if (rsp::active()) return rsp::abort_tx();
    lock();
    p_abort = true;
    p_cw.clear();
    s_cw_space = false;
    unlock();
}

} // namespace k4
