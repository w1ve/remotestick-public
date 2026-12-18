// Elecraft K4 network client (ESP-IDF port of the K4knob client, plus CW/mode/speed).
//
// Protocol (from the Universal project's K4 captures, docs/spec/research/k4-capture-1/2.md):
//  * Plain TCP port 9205. The client first sends the lowercase hex SHA-384 of the
//    radio password, unframed. The radio never says yes or no: any frame from the
//    radio means success, silence means a wrong password.
//  * Frames: FE FD FC FB | u32 BE length | payload | FB FC FD FE. Payload byte 0 is
//    the kind (0 CAT, 1 audio, 2 spectrum, 3 mini spectrum). CAT payloads have a
//    3-byte header (00 00 00) then ASCII text. Audio/spectrum are skipped.
//  * The radio drops the link after ~5 s without traffic, so PING<n>; every second.
//  * KY <text>; sends CW text (up to 60 chars). RX; aborts it. KSnnn; keyer speed
//    (8..100). MD<n>; / MD$<n>; mode. The K4 ends a transmission itself if the
//    client connection is lost.
#pragma once
#include <stdint.h>
#include <string>

namespace k4 {

enum class Status : uint8_t { IDLE, NO_CONFIG, CONNECTING, WAITING, ONLINE, FAILED };

// Index 0 = main receiver (VFO A), 1 = sub (VFO B).
struct State {
    Status status = Status::IDLE;
    std::string error;
    uint64_t freq[2] = {0, 0};
    bool have_freq[2] = {false, false};
    uint8_t mode[2] = {0, 0}; // 1 LSB, 2 USB, 3 CW, 4 FM, 5 AM, 6 DATA, 7 CW-R, 9 DATA-R
    uint8_t step[2] = {2, 2}; // 0..5 = 1 Hz .. 100 kHz (radio's VT setting)
    bool have_step[2] = {false, false};
    bool rit_on[2] = {false, false};
    int rit_hz[2] = {0, 0};
    int8_t band[2] = {-1, -1}; // BN / BN$: 0 = 160 m .. 10 = 6 m, -1 = unknown
    int smeter[2] = {-1, -1};  // SM / SM$ reading (0..42 assumed full scale), -1 = unknown
    int fwd_w = 0;             // forward power from the TM push while transmitting (watts)
    float swr = 0;             // SWR while transmitting (0 = unknown)
    uint32_t span[2] = {0, 0}; // #SPN / #SPN$ display span, Hz (0 = unknown)
    uint16_t bw[2] = {0, 0};   // BW / BW$ filter bandwidth, Hz (0 = unknown)
    bool split = false;   // FT1: transmit on VFO B (relay: RX on B, TX on A)
    bool tx = false;      // radio is transmitting
    bool cw_busy = false; // CW text buffer not empty (TB)
    int speed = 0;        // keyer wpm, 0 = unknown
    // Relay mode (rsp.cpp) only:
    bool relay = false;   // this state comes from a station agent through the relay
    bool direct = false;  // the stick holds the station's direct link, not the relay
    int8_t sel = -1;      // the station's Main/Sub selection: 0 = A/Main, 1 = B/Sub, -1 = unknown
    float sm_frac = -1;   // S-meter as a fraction of the scale (S9 at 24/42, S9+60 at 1), -1 = unknown
    char sm_text[12] = ""; // the reading as text, e.g. "S7" or "S9+20"
    char slot_lbl[2][8] = {"Main", "Sub"}; // the station's names for slots A and B
    char mode_lbl[2][8] = {"", ""};        // the station's label for each receiver's mode ("USB-D")
    int receivers = 2;                     // 1: one receiver, VFO A/B (IC-7300, TS-590)
    int cw_min = 8, cw_max = 60;           // keyer speed range of the radio
    bool scope_note = false;               // the radio has a scope, but a setting (baud) turns it off
    bool has_audio = true;                 // the station streams audio (Opus PTT and receive)
    uint8_t op_mode = 0;                   // 0 = regular radio mode, 1 = FT8, 2 = FT4 (relay)
    std::string radio;    // "Icom IC-7610", ...
    bool has_scope = true; // false: the station's radio sends no scope (e.g. Icom below 115200 baud)
};

void start();                                   // spawn the client task
void configure(const char *host, uint16_t port, const char *password); // (re)connect with new settings
// The client starts paused: nothing connects until retry() (the Connect K4 button).
void retry();                                   // connect / reconnect (ends the pause)
void disconnect();                              // close the link and stay off until retry()/configure()
void smeter_enable(int rx);                     // poll SM for this receiver (-1 = stop polling)

// Direct K4 transmit audio (K4-Remote Protocol rev. A1): while ptt is held, mic audio is
// streamed to the radio as TX audio (12 kHz stereo Opus), which keys it; when the stream
// stops the radio returns to receive. RX; is also sent on release for a prompt drop.
void set_ptt(bool down);
bool tx_audio_active();
void snapshot(State &out);

// Commands (thread-safe; sent from the client task, tuning is coalesced)
void set_freq(int rx, uint64_t hz);
void set_step(int rx, uint8_t n);
void set_rit(int rx, bool on);
void set_rit_offset(int rx, int hz);
void set_mode(int rx, uint8_t md);
void set_speed(int wpm);
bool send_cw(const char *text); // false if not online
void abort_tx();                // RX; - stops CW text in progress
void cw_keyboard_hold(uint32_t ms); // relay: keep the transmit lease while the CW keyboard is in use

void set_span(int rx, uint32_t hz); // #SPN: 5000..368000 Hz, the radio clamps
void set_band(int rx, int bn);      // BN: 0..10; the radio restores that band's last frequency/mode
// Swap VFO A and B on the radio. all = true: AB5, every parameter (freq, band, mode, ...);
// all = false: AB2, frequencies only (each VFO keeps its mode).
void swap_ab(bool all);
// Split on/off. Relay: RX on VFO B, TX on VFO A (the stick displays the RX frequency).
void set_split(bool on);
// Split: swap the receive and transmit VFO contents (frequency and mode) and update the displays.
void swap_split();
uint32_t session_id();              // increments on every successful (re)connection

// Amateur bands in K4 BN order (index = BN value).
struct Band {
    const char *name;
    uint32_t lo, hi; // Hz
};
extern const Band kBands[];
extern const int kNumBands;
int band_of(uint64_t hz); // BN index for a frequency, -1 if outside the ham bands

// ---- Panadapter (spectrum, frame kind 2) ----
// Bins cover the whole span tier (tier_khz * 1000 Hz) centred on center_hz.
// One byte per bin, 1 dB per step, dBm = byte - 162.
struct PanFrame {
    uint32_t seq = 0; // increments for every frame stored (per receiver)
    int64_t center_hz = 0;
    int32_t tier_khz = 0;
    uint16_t nbins = 0;
    uint8_t bins[1024];
};
void spectrum_enable(bool on);                // only decode spectrum frames while shown
bool spectrum_get(int rx, PanFrame &out, uint32_t after_seq); // true if newer than after_seq

uint32_t step_hz(uint8_t n);
const char *mode_name(uint8_t md);
bool is_cw(uint8_t md);

} // namespace k4
