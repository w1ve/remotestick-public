#include "audio.h"
#include <math.h>
#include <string.h>
#include "config.h"
#include "board.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/stream_buffer.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include "es8311.h"
#include "es7210.h"

static const char *TAG = "audio";

static i2s_chan_handle_t s_tx = nullptr, s_rx = nullptr;
static es8311_handle_t s_es8311 = nullptr;
static StreamBufferHandle_t s_cap = nullptr;  // mono int16
static volatile bool s_cap_on = false;
static volatile int s_vol = 80;
static volatile int s_mic_level = 0;
static volatile int s_out_level = 0;

// Playback ring buffer. It is fed by several tasks (K4 audio, Mumble voice, UI
// beeps) and drained by spk_task, so every access is under one spinlock.
// (A FreeRTOS stream buffer only allows a single writer task.)
static int16_t *s_ring = nullptr; // PSRAM, PLAY_BUF_SAMPLES samples
static size_t s_ring_head = 0, s_ring_tail = 0, s_ring_count = 0;
static portMUX_TYPE s_ring_lock = portMUX_INITIALIZER_UNLOCKED;
static size_t ring_read(int16_t *out, size_t want);
static void ring_flush();
// While a Morse announcement plays it owns the speaker: other audio is dropped (as if played)
// and flushes are ignored, so radio audio, chirps and path changes can't chop it up.
static volatile bool s_morse_busy = false;
static const int MORSE_VOL = 75; // announcements play at 75 % volume, whatever the user's setting
static bool morse_poll();
static void morse_fill(int16_t *out, int count);
// The capture buffer's only writer is mic_task; other tasks request a reset via this flag.
static volatile bool s_cap_reset = false;

// Software digital gain applied to mic before encode (ES7210 PGA does most of it)
static const int MIC_SW_GAIN = 2;

// ---- microphone gain + EQ
static es7210_dev_handle_t s_es7210 = nullptr;
static es7210_codec_config_t s_mc = {};
struct Bq {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float run(float x)
    {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};
static Bq s_bass, s_treble;
static volatile bool s_eq_on = false;
static Bq s_bass_new, s_treble_new;
static volatile bool s_eq_dirty = false;

// RBJ shelving filters, slope 1, at 16 kHz.
static Bq shelf(bool high, float fc, float db)
{
    Bq q;
    float A = powf(10.0f, db / 40.0f);
    float w = 2.0f * (float)M_PI * fc / AUDIO_RATE;
    float cs = cosf(w), alpha = sinf(w) / 2.0f * sqrtf(2.0f), sa = 2.0f * sqrtf(A) * alpha;
    float b0, b1, b2, a0, a1, a2;
    if (high) {
        b0 = A * ((A + 1) + (A - 1) * cs + sa);
        b1 = -2 * A * ((A - 1) + (A + 1) * cs);
        b2 = A * ((A + 1) + (A - 1) * cs - sa);
        a0 = (A + 1) - (A - 1) * cs + sa;
        a1 = 2 * ((A - 1) - (A + 1) * cs);
        a2 = (A + 1) - (A - 1) * cs - sa;
    } else {
        b0 = A * ((A + 1) - (A - 1) * cs + sa);
        b1 = 2 * A * ((A - 1) - (A + 1) * cs);
        b2 = A * ((A + 1) - (A - 1) * cs - sa);
        a0 = (A + 1) + (A - 1) * cs + sa;
        a1 = -2 * ((A - 1) + (A + 1) * cs);
        a2 = (A + 1) + (A - 1) * cs - sa;
    }
    q.b0 = b0 / a0;
    q.b1 = b1 / a0;
    q.b2 = b2 / a0;
    q.a1 = a1 / a0;
    q.a2 = a2 / a0;
    return q;
}

void audio_set_mic(int gain_db, int bass_db, int treble_db)
{
    // analog gain: factory 30 dB + gain_db, in the steps the ES7210 offers
    static const float steps[] = {0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30, 33, 34.5f, 36, 37.5f};
    float want = 30.0f + gain_db;
    int best = 0;
    for (int i = 0; i < 15; i++)
        if (fabsf(steps[i] - want) < fabsf(steps[best] - want)) best = i;
    if (s_es7210 && s_mc.mic_gain != (es7210_mic_gain_t)best) {
        s_mc.mic_gain = (es7210_mic_gain_t)best;
        if (es7210_config_codec(s_es7210, &s_mc) == ESP_OK) es7210_config_volume(s_es7210, 0);
        ESP_LOGI(TAG, "mic gain %.1f dB", steps[best]);
    }
    if (bass_db < -16) bass_db = -16;
    if (bass_db > 16) bass_db = 16;
    if (treble_db < -16) treble_db = -16;
    if (treble_db > 16) treble_db = 16;
    s_bass_new = shelf(false, 250.0f, (float)bass_db);
    s_treble_new = shelf(true, 2500.0f, (float)treble_db);
    s_eq_dirty = true; // picked up by mic_task (the filters' only user)
    s_eq_on = bass_db != 0 || treble_db != 0;
}

#define PLAY_BUF_SAMPLES (AUDIO_RATE / 2) // 500 ms
#define CAP_BUF_SAMPLES (AUDIO_RATE / 2)

static int peak_to_level(int peak)
{
    // map peak amplitude to 0..100 on a rough log scale
    if (peak < 64) return 0;
    float db = 20.0f * log10f((float)peak / 32767.0f); // -54..0
    int lv = (int)((db + 54.0f) * 100.0f / 54.0f);
    return lv < 0 ? 0 : (lv > 100 ? 100 : lv);
}

static void spk_task(void *)
{
    int16_t mono[AUDIO_FRAME];
    int16_t stereo[AUDIO_FRAME * 2];
    for (;;) {
        // Non-blocking: the i2s write below paces this loop (20 ms per frame).
        size_t n;
        int vol = s_vol;
        if (morse_poll()) { // a Morse announcement, generated here at the I2S pace
            morse_fill(mono, AUDIO_FRAME);
            ring_flush(); // anything that slipped in meanwhile
            n = AUDIO_FRAME;
            vol = MORSE_VOL;
        } else {
            n = ring_read(mono, AUDIO_FRAME);
            if (n < AUDIO_FRAME) memset(&mono[n], 0, (AUDIO_FRAME - n) * 2);
        }
        int peak = 0;
        // Perceptual volume curve
        int gain_q8 = (vol * vol * 256) / 10000;
        for (int i = 0; i < AUDIO_FRAME; i++) {
            int v = (mono[i] * gain_q8) >> 8;
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            stereo[2 * i] = stereo[2 * i + 1] = (int16_t)v;
            int a = v < 0 ? -v : v;
            if (a > peak) peak = a;
        }
        s_out_level = n ? peak_to_level(peak) : 0;
        size_t w = 0;
        // Always write (silence when idle) so BCLK/WS keep running for the mic ADC.
        i2s_channel_write(s_tx, stereo, sizeof(stereo), &w, portMAX_DELAY);
    }
}

static void mic_task(void *)
{
    int16_t stereo[AUDIO_FRAME * 2];
    int16_t mono[AUDIO_FRAME];
    for (;;) {
        size_t r = 0;
        if (i2s_channel_read(s_rx, stereo, sizeof(stereo), &r, portMAX_DELAY) != ESP_OK || r == 0) continue;
        size_t n = r / 4;
        int peak = 0;
        if (s_eq_dirty) {
            s_eq_dirty = false;
            s_bass = s_bass_new;
            s_treble = s_treble_new;
        }
        bool eq = s_eq_on;
        for (size_t i = 0; i < n; i++) {
            // MIC1 on left slot, MIC2 on right slot: average both.
            int v = ((int)stereo[2 * i] + (int)stereo[2 * i + 1]) / 2 * MIC_SW_GAIN;
            if (eq) v = (int)s_treble.run(s_bass.run((float)v));
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            mono[i] = (int16_t)v;
            int a = v < 0 ? -v : v;
            if (a > peak) peak = a;
        }
        s_mic_level = peak_to_level(peak);
        if (s_cap_reset) {
            s_cap_reset = false;
            xStreamBufferReset(s_cap); // done here: mic_task is the only writer
        }
        if (s_cap_on) {
            if (xStreamBufferSpacesAvailable(s_cap) < n * 2) {
                // overflow: drop the oldest frame to keep latency bounded
                int16_t dump[AUDIO_FRAME];
                xStreamBufferReceive(s_cap, dump, sizeof(dump), 0);
            }
            xStreamBufferSend(s_cap, mono, n * 2, 0);
        }
    }
}

bool audio_init()
{

    s_ring = (int16_t *)heap_caps_calloc(PLAY_BUF_SAMPLES, sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (!s_ring) s_ring = (int16_t *)calloc(PLAY_BUF_SAMPLES, sizeof(int16_t));
    s_cap = xStreamBufferCreate(CAP_BUF_SAMPLES * 2, AUDIO_FRAME * 2);
    if (!s_ring || !s_cap) {
        ESP_LOGE(TAG, "no memory for the audio buffers");
        free(s_ring);
        s_ring = nullptr;
        if (s_cap) {
            vStreamBufferDelete(s_cap);
            s_cap = nullptr;
        }
        return false;
    }

    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    cc.dma_desc_num = 6;
    cc.dma_frame_num = 240;
    cc.auto_clear = true;
    ESP_ERROR_CHECK(i2s_new_channel(&cc, &s_tx, &s_rx));
    i2s_std_config_t sc = {};
    sc.clk_cfg.sample_rate_hz = AUDIO_RATE;
    sc.clk_cfg.clk_src = I2S_CLK_SRC_DEFAULT;
    sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    sc.gpio_cfg.mclk = (gpio_num_t)PIN_I2S_MCLK;
    sc.gpio_cfg.bclk = (gpio_num_t)PIN_I2S_BCLK;
    sc.gpio_cfg.ws = (gpio_num_t)PIN_I2S_WS;
    sc.gpio_cfg.dout = (gpio_num_t)PIN_I2S_DOUT;
    sc.gpio_cfg.din = (gpio_num_t)PIN_I2S_DIN;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_tx, &sc));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_rx, &sc));
    ESP_ERROR_CHECK(i2s_channel_enable(s_tx));
    ESP_ERROR_CHECK(i2s_channel_enable(s_rx));

    // ---- ES8311 speaker DAC ----
    s_es8311 = es8311_create(I2C_PORT_SYS, ES8311_ADDRRES_0);
    if (!s_es8311) {
        ESP_LOGE(TAG, "es8311_create failed");
        return false;
    }
    es8311_clock_config_t clk = {};
    clk.mclk_from_mclk_pin = true;
    clk.mclk_frequency = AUDIO_RATE * 256;
    clk.sample_frequency = AUDIO_RATE;
    if (es8311_init(s_es8311, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) {
        ESP_LOGE(TAG, "es8311_init failed");
        return false;
    }
    es8311_voice_volume_set(s_es8311, 85, nullptr); // hardware level; app volume is digital
    es8311_microphone_config(s_es8311, false);

    // ---- ES7210 mic ADC ----
    es7210_i2c_config_t ic = {};
    ic.i2c_port = I2C_PORT_SYS;
    ic.i2c_addr = ES7210_ADDRRES_00;
    es7210_dev_handle_t es7210 = nullptr;
    if (es7210_new_codec(&ic, &es7210) != ESP_OK) {
        ESP_LOGE(TAG, "es7210_new_codec failed");
        return false;
    }
    es7210_codec_config_t mc = {};
    mc.i2s_format = ES7210_I2S_FMT_I2S;
    mc.mclk_ratio = 256;
    mc.sample_rate_hz = AUDIO_RATE;
    mc.bit_width = ES7210_I2S_BITS_16B;
    mc.mic_bias = ES7210_MIC_BIAS_2V87;
    mc.mic_gain = ES7210_MIC_GAIN_30DB;
    mc.flags.tdm_enable = false;
    if (es7210_config_codec(es7210, &mc) != ESP_OK) {
        ESP_LOGE(TAG, "es7210_config_codec failed");
        return false;
    }
    es7210_config_volume(es7210, 0);
    s_es7210 = es7210;
    s_mc = mc;

    xTaskCreatePinnedToCore(spk_task, "spk", 4096, nullptr, 19, nullptr, 1);
    xTaskCreatePinnedToCore(mic_task, "mic", 4096, nullptr, 18, nullptr, 1);
    ESP_LOGI(TAG, "audio ready (16 kHz duplex)");
    return true;
}

static size_t ring_write(const int16_t *pcm, size_t samples);

size_t audio_play(const int16_t *pcm, size_t samples)
{
    if (s_morse_busy) return samples;
    return ring_write(pcm, samples);
}

static void ring_flush()
{
    portENTER_CRITICAL(&s_ring_lock);
    s_ring_head = s_ring_tail = 0;
    s_ring_count = 0;
    portEXIT_CRITICAL(&s_ring_lock);
}

static size_t ring_write(const int16_t *pcm, size_t samples)
{
    portENTER_CRITICAL(&s_ring_lock);
    size_t free_n = PLAY_BUF_SAMPLES - s_ring_count;
    if (samples > free_n) samples = free_n;
    size_t first = PLAY_BUF_SAMPLES - s_ring_head;
    if (first > samples) first = samples;
    memcpy(&s_ring[s_ring_head], pcm, first * 2);
    if (samples > first) memcpy(&s_ring[0], pcm + first, (samples - first) * 2);
    s_ring_head = (s_ring_head + samples) % PLAY_BUF_SAMPLES;
    s_ring_count += samples;
    portEXIT_CRITICAL(&s_ring_lock);
    return samples;
}

static size_t ring_read(int16_t *out, size_t want)
{
    portENTER_CRITICAL(&s_ring_lock);
    size_t n = want < s_ring_count ? want : s_ring_count;
    size_t first = PLAY_BUF_SAMPLES - s_ring_tail;
    if (first > n) first = n;
    memcpy(out, &s_ring[s_ring_tail], first * 2);
    if (n > first) memcpy(out + first, &s_ring[0], (n - first) * 2);
    s_ring_tail = (s_ring_tail + n) % PLAY_BUF_SAMPLES;
    s_ring_count -= n;
    portEXIT_CRITICAL(&s_ring_lock);
    return n;
}

size_t audio_play_free()
{
    portENTER_CRITICAL(&s_ring_lock);
    size_t f = PLAY_BUF_SAMPLES - s_ring_count;
    portEXIT_CRITICAL(&s_ring_lock);
    return f;
}

size_t audio_play_buffered()
{
    portENTER_CRITICAL(&s_ring_lock);
    size_t c = s_ring_count;
    portEXIT_CRITICAL(&s_ring_lock);
    return c;
}

void audio_play_flush()
{
    if (s_morse_busy) return;
    ring_flush();
}

void audio_capture_enable(bool on)
{
    if (on && !s_cap_on) s_cap_reset = true; // performed by mic_task, the buffer's only writer
    s_cap_on = on;
}

bool audio_mic_read(int16_t *pcm, size_t samples)
{
    if (xStreamBufferBytesAvailable(s_cap) < samples * 2) return false;
    return xStreamBufferReceive(s_cap, pcm, samples * 2, 0) == samples * 2;
}

void audio_set_volume(uint8_t vol) { s_vol = vol > 100 ? 100 : vol; }
int audio_mic_level() { return s_mic_level; }
int audio_out_level() { return s_out_level; }

// ---- Morse
static const char *morse_of(char c)
{
    static const char *const az[26] = {".-",   "-...", "-.-.", "-..",  ".",   "..-.", "--.",  "....", "..",
                                       ".---", "-.-",  ".-..", "--",   "-.",  "---",  ".--.", "--.-", ".-.",
                                       "...",  "-",    "..-",  "...-", ".--", "-..-", "-.--", "--.."};
    static const char *const num[10] = {"-----", ".----", "..---", "...--", "....-",
                                        ".....", "-....", "--...", "---..", "----."};
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c >= 'A' && c <= 'Z') return az[c - 'A'];
    if (c >= '0' && c <= '9') return num[c - '0'];
    switch (c) {
    case '/': return "-..-.";
    case '?': return "..--..";
    case '.': return ".-.-.-";
    case ',': return "--..--";
    case '=': return "-...-";
    case '-': return "-....-";
    default: return nullptr;
    }
}

// Morse is generated by spk_task itself, sample by sample, so its timing follows the I2S clock
// and can't be disturbed by busy tasks. audio_morse() only hands over the text.
//   s_mel: the compiled announcement, one entry per tone (> 0) or gap (< 0), in samples.
static const int MORSE_GUARD = 100; // ms of silence before an announcement (after the event's own audio)
static const int MORSE_HZ = 450, MORSE_WPM = 25, MORSE_AMP = 9000;
static const int MORSE_MAX = 900;
static char s_morse_text[48];
static volatile uint32_t s_morse_seq = 0;
static portMUX_TYPE s_morse_lock = portMUX_INITIALIZER_UNLOCKED;
static int32_t s_mel[MORSE_MAX];
static int s_mel_n = 0, s_mel_i = 0;
static int32_t s_mel_left = 0; // samples left in the current entry
static uint32_t s_mel_seen = 0;

static void morse_compile(const char *text)
{
    const int32_t dit = AUDIO_RATE * 1200 / MORSE_WPM / 1000; // samples per dot
    int n = 0;
    auto push = [&](int32_t v) {
        if (n < MORSE_MAX) s_mel[n++] = v;
    };
    push(-(AUDIO_RATE * MORSE_GUARD / 1000));
    bool prosign = false;
    for (const char *p = text; *p; p++) {
        if (*p == '<') { prosign = true; continue; }
        if (*p == '>') { prosign = false; push(-2 * dit); continue; }
        if (*p == ' ') { push(-4 * dit); continue; } // word gap (7 with the letter gap)
        const char *m = morse_of(*p);
        if (!m) continue;
        for (const char *e = m; *e; e++) {
            push(*e == '.' ? dit : 3 * dit);
            push(-dit);
        }
        if (!prosign) push(-2 * dit); // letter gap (3 with the element gap)
    }
    s_mel_n = n;
    s_mel_i = 0;
    s_mel_left = n ? (s_mel[0] < 0 ? -s_mel[0] : s_mel[0]) : 0;
}

// spk_task, every frame: start a new announcement if one arrived. True while one is playing.
static bool morse_poll()
{
    uint32_t seq = s_morse_seq;
    if (seq != s_mel_seen) {
        char text[sizeof(s_morse_text)];
        portENTER_CRITICAL(&s_morse_lock);
        memcpy(text, s_morse_text, sizeof(text));
        seq = s_morse_seq;
        portEXIT_CRITICAL(&s_morse_lock);
        s_mel_seen = seq;
        morse_compile(text);
        s_morse_busy = true;
        ring_flush(); // the speaker is Morse's until the end
        ESP_LOGI(TAG, "morse: %s", text);
    }
    if (s_morse_busy && s_mel_i >= s_mel_n) s_morse_busy = false;
    return s_morse_busy;
}

// Fill one frame from the compiled announcement (5 ms soft edges on each tone).
static void morse_fill(int16_t *out, int count)
{
    const int fade = AUDIO_RATE / 200;
    const float w = 2.0f * (float)M_PI * MORSE_HZ / AUDIO_RATE;
    for (int i = 0; i < count; i++) {
        if (s_mel_i >= s_mel_n) {
            out[i] = 0;
            continue;
        }
        int32_t el = s_mel[s_mel_i];
        if (el > 0) {
            int32_t k = el - s_mel_left; // samples into this tone
            float env = 1.0f;
            if (k < fade) env = (float)k / fade;
            if (s_mel_left < fade) env = (float)s_mel_left / fade;
            out[i] = (int16_t)(MORSE_AMP * env * sinf(w * k));
        } else {
            out[i] = 0;
        }
        if (--s_mel_left <= 0 && ++s_mel_i < s_mel_n)
            s_mel_left = s_mel[s_mel_i] < 0 ? -s_mel[s_mel_i] : s_mel[s_mel_i];
    }
}

bool audio_morse_playing() { return s_morse_busy || s_morse_seq != s_mel_seen; }

void audio_morse(const char *text)
{
    portENTER_CRITICAL(&s_morse_lock);
    strlcpy(s_morse_text, text, sizeof(s_morse_text));
    s_morse_seq = s_morse_seq + 1;
    portEXIT_CRITICAL(&s_morse_lock);
}

void audio_beep(int freq_hz, int ms)
{
    int n = AUDIO_RATE * ms / 1000;
    int16_t buf[AUDIO_FRAME];
    int pos = 0;
    while (pos < n) {
        int c = (n - pos) > AUDIO_FRAME ? AUDIO_FRAME : (n - pos);
        for (int i = 0; i < c; i++) {
            int k = pos + i;
            // short fade in/out to avoid clicks
            float env = 1.0f;
            int fade = AUDIO_RATE / 200;
            if (k < fade) env = (float)k / fade;
            if (n - k < fade) env = (float)(n - k) / fade;
            buf[i] = (int16_t)(9000.0f * env * sinf(2.0f * (float)M_PI * freq_hz * k / AUDIO_RATE));
        }
        audio_play(buf, c);
        pos += c;
    }
}
