// RemoteStick relay client (RSP v0, see RemoteStick/protocol/RSP-v0.md).
//
// Connects to wss://<relay>/v0/client with the account key, attaches to the account's
// station and mirrors the station's radio into the same k4::State the UI already shows.
// Index 0 is always the slot the controls act on (RSP "op"), index 1 the other slot, so
// the K4 page works unchanged for any radio the station agent supports.
//
// k4.cpp forwards its public API here while store_relay().use_relay is set.
#pragma once
#include "k4.h"

namespace rsp {

void start();                 // spawn the client task (paused until retry())
bool active();                // relay mode selected in settings
void configure();             // settings changed: reconnect with store_relay()
void retry();
void disconnect();
void snapshot(k4::State &out);
uint32_t session_id();

void set_freq(int rx, uint64_t hz);
void set_step(int rx, uint8_t n);
void set_rit(int rx, bool on);
void set_rit_offset(int rx, int hz);
void set_mode(int rx, uint8_t md);
// Next (+1) / previous (-1) mode in the station radio's own mode list, for the operated slot.
// The label shows up in State::mode_lbl[0].
void mode_step(int dir);
void set_speed(int wpm);
bool send_cw(const char *text);
void abort_tx();
void set_span(int rx, uint32_t hz);
void set_band(int rx, int bn);
void swap_ab(bool all);
// Split on/off. On: select VFO B for receive, then transmit on VFO A.
void set_split(bool on);
// Split: swap the contents of VFO A and B (frequency and mode).
void swap_split();
void spectrum_enable(bool on);
// Station audio (relay radios with store_station_audio()): push-to-talk sends the mic to the
// station, which keys the radio; receive audio from the station is played.
void set_ptt(bool down);
// CW keyboard (web page): keep the transmit lease for the next `ms` so typing pauses do not
// release it.
void cw_keyboard_hold(uint32_t ms);
// The Opus/Mumble choice changed: tell the station whether to send receive audio.
void audio_path_changed();
bool tx_audio_active();
bool spectrum_get(int rx, k4::PanFrame &out, uint32_t after_seq);

// ---- FT8/FT4 operating mode (RSP section 4.7)
// One decode line as the station sends it. The UI keeps the last five.
struct Ft8Msg {
    char text[24] = "";
    char call[12] = "";
    char grid[8] = "";
    int snr = 0;
    int hz = 0;
    bool cq = false;
};

struct Ft8Band {
    char id[8] = "";
    uint64_t ft8 = 0;
    uint64_t ft4 = 0;
};

struct Ft8State {
    bool supported = false;   // the station offers FT8/FT4 for this radio
    bool active = false;      // op_mode is ft8 or ft4
    uint8_t mode = 0;         // 1 = FT8, 2 = FT4
    bool even = true;         // transmit in the 1st (even) period, else the 2nd
    bool tx_enabled = false;  // the station's view of Enable TX
    bool tx_now = false;
    bool clock_ok = true;
    uint32_t slot_ms_left = 0;
    int log_count = 0;
    char slot[24] = "";       // ISO time of the last decode slot
    char tx_text[24] = "";    // the message the station sends this period
    char qso_call[12] = "";
    char qso_stage[16] = "";
    int qso_tries = 0;
    char grid[8] = "";        // station defaults, when it sends them
    int tx_hz = 1500;
    int retries = 5;
    bool auto_log = true;
    bool has_defaults = false; // the station sent tx_hz/retries/auto_log, not just our defaults
    char note[72] = "";
    uint32_t decode_seq = 0;  // bumps on every ft8.decode
    int nmsg = 0;
    Ft8Msg msg[5];
    int nbands = 0;
    Ft8Band bands[16];
};

void ft8_snapshot(Ft8State &out);
void ft8_set_mode(bool ft4);          // switch while active
void ft8_band(int index);             // index into Ft8State::bands
void ft8_band_step(int dir);
void ft8_call(const char *call, float hz, int snr);
void ft8_cq();
void ft8_enable_tx(bool on);
void ft8_period(bool even);
void ft8_defaults(const char *grid, int tx_hz, int retries, bool auto_log);
void ft8_abort();
void ft8_leave();                     // page left: TX off, decoding continues
void ft8_exit();                      // hot swap: select the radio's regular mode (stops FT8, unkeys)

// ---- several radios at the station (RSP "radios" / "radio.use")
// The station offers its configured radios after attach; the operator picks one.
struct RadioInfo {
    char name[32] = "";
    char model[48] = "";
    char address[40] = "";
    bool available = true;
    char detail[64] = "";
};

struct RadioList {
    int n = 0;
    RadioInfo radios[12];
    char active[32] = "";
    bool received = false; // a "radios" list from the station arrived in this session
    uint32_t seq = 0; // bumps when the station sends a new list
};

void radios_snapshot(RadioList &out);
void refresh_radios();              // ask the station for a fresh availability check
void use_radio(const char *name);   // ask the station to open this radio (and remember it)
void forget_radio();                // Back/Bye: next Connect starts at the picker again

// ---- station peripherals: rotators, one amplifier, LPC9 AC outlets
struct RotatorInfo {
    char id[16] = "";
    char name[32] = "";
    char error[48] = "";
    bool online = false;
    bool has_az = false, has_target = false;
    float az = 0, target = 0;
};

struct RotatorList {
    int n = 0;
    bool has_loc = false;
    float lat = 0, lon = 0;
    RotatorInfo rot[4];
    int npresets = 0;
    char preset_name[8][20] = {};
    float preset_az[8] = {};
    uint32_t seq = 0;
};

void rotators_snapshot(RotatorList &out);
void rotator_goto(const char *id, float az);
void rotator_stop(const char *id);

struct AmpState {
    bool present = false;
    bool online = false;
    char kind[12] = "";
    char name[24] = "";
    char state[16] = "";
    char band[12] = "";
    char fault[64] = "";
    char error[48] = "";
    bool power = false, operate = false, atu = false, tuning = false;
    float fwd_w = 0, ref_w = 0, swr = 1.0f, max_w = 1500.0f;
    int antenna = 1;
};

void amp_snapshot(AmpState &out);
void amp_cmd(const char *cmd);

struct PowerOutlet {
    int id = 0;
    char name[32] = "";
    bool on = false, switchable = true;
};

struct PowerState {
    bool present = false, online = false;
    char error[48] = "";
    int n = 0;
    PowerOutlet outlets[10];
    uint32_t seq = 0;
};

void power_snapshot(PowerState &out);
void power_outlet(int id, const char *action);
void peripherals_get();

} // namespace rsp
