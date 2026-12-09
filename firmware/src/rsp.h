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

} // namespace rsp
