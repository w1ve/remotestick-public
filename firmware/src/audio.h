// Audio engine: ES8311 (speaker) + ES7210 (mics) on one full-duplex I2S bus.
// All PCM exchanged with the app is 16 kHz, 16-bit, mono, 20 ms frames (320 samples).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

bool audio_init();

// Playback: queue mono PCM. Returns samples accepted (drops when full).
size_t audio_play(const int16_t *pcm, size_t samples);
size_t audio_play_free();   // free space in samples
size_t audio_play_buffered(); // queued samples not yet played
void audio_play_flush();

// Capture: when enabled, mic frames are queued for audio_mic_read().
void audio_capture_enable(bool on);
// Read exactly `samples` mono samples if available, else returns false.
bool audio_mic_read(int16_t *pcm, size_t samples);

void audio_set_volume(uint8_t vol);   // 0..100
int audio_mic_level();                // 0..100 peak meter after gain and EQ (always updated)
// Microphone: gain in dB relative to the factory 30 dB (-30..+6, 3 dB steps, set in the mic
// ADC's analog stage so loud voices do not clip), and bass/treble shelves (-16..+16 dB).
void audio_set_mic(int gain_db, int bass_db, int treble_db);
int audio_out_level();                // 0..100 peak meter of played audio
void audio_beep(int freq_hz, int ms); // short UI/confirmation tone
// Play Morse on the speaker (450 Hz, 25 wpm), without blocking. "<AS>" = a prosign
// (letters run together). A new announcement replaces one still playing. Plays at 75 % volume
// after 100 ms of silence, and holds the speaker meanwhile (other audio is dropped).
void audio_morse(const char *text);
bool audio_morse_playing(); // an announcement is waiting or playing
