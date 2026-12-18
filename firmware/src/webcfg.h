// Station setup web page on the stick: http://<stick ip>/
// Station name, how the radio is reached (RemoteStick relay or K4 direct), the Mumble server
// for radio audio, the CW macros, browser audio and the screen-off switch. Secrets are never
// sent back to the browser.
#pragma once
#include <stddef.h>
#include <stdint.h>

void webcfg_start(); // starts the HTTP server on port 80 (call once, after the network stack is up)

// Browser audio ("Hear the radio in the Browser"). Hand it the PCM the stick is playing
// (20 ms, 16 kHz, mono, int16); it does nothing when no browser listens.
void webaudio_push(const int16_t *pcm, size_t samples);
