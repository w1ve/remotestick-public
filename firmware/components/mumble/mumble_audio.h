#pragma once

#include "mumble_voice.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace esphome {
namespace mumble {

// Opus decoder wrapper (16 kHz mono)
class OpusAudioDecoder {
public:
  OpusAudioDecoder() = default;
  ~OpusAudioDecoder() { destroy(); }

  bool init(int sample_rate = 16000, int channels = 1);
  void destroy();

  // Decode Opus frame to PCM. Returns samples decoded, or negative on error.
  int decode(const uint8_t *opus_data, size_t opus_len, int16_t *out_pcm, int max_samples);

  // Packet loss concealment - generates one 20ms frame
  int decode_lost(int16_t *out_pcm, int max_samples);

  bool is_initialized() const { return decoder_ != nullptr; }

private:
  void *decoder_{nullptr}; // OpusDecoder* (opaque to avoid opus.h in header)
  int sample_rate_{16000};
  int channels_{1};
};

// Opus encoder wrapper (16 kHz mono, VOIP)
class OpusAudioEncoder {
public:
  static constexpr size_t FRAME_SAMPLES = 320; // 20ms at 16kHz
  static constexpr size_t MAX_PAYLOAD_BYTES = 256;

  OpusAudioEncoder() = default;
  ~OpusAudioEncoder() { destroy(); }

  bool init(int sample_rate = 16000, int channels = 1);
  void destroy();

  // Encode one frame (FRAME_SAMPLES samples). Returns bytes written, or negative on error.
  int encode(const int16_t *pcm, size_t samples, uint8_t *out, size_t max_out);
  // RemoteStick: any rate/channel count. pcm is interleaved, frame_size is per channel.
  int encode_frame(const int16_t *pcm, int frame_size, uint8_t *out, size_t max_out);
  // RemoteStick: set the target bitrate (bits/s).
  void set_bitrate(int bps);

  bool is_initialized() const { return encoder_ != nullptr; }

private:
  void *encoder_{nullptr}; // OpusEncoder* (opaque to avoid opus.h in header)
  int sample_rate_{16000};
  int channels_{1};
};

// Simple jitter buffer for decoded PCM frames
class JitterBuffer {
public:
  static constexpr size_t FRAME_SAMPLES = 320;      // 20ms at 16kHz
  static constexpr size_t DEFAULT_CAPACITY = 16;    // 320ms buffer (tolerates TCP burst gaps)
  static constexpr size_t DEFAULT_TARGET_DEPTH = 2; // 40ms prebuffer; speaker ring buffer handles timing

  void init(size_t capacity_frames = DEFAULT_CAPACITY);
  void reset();

  // Push decoded PCM. Drops late packets (sequence < next_playout).
  void push(uint64_t sequence, const int16_t *pcm, size_t samples);

  // Pop next frame for playback. Returns samples, 0 if underrun.
  size_t pop(int16_t *out_pcm, size_t max_samples);

  bool has_playout_ready() const;
  bool has_playout_started() const { return playout_started_; }

private:
  struct Frame {
    uint64_t sequence;
    int16_t pcm[FRAME_SAMPLES];
    size_t sample_count;
    bool valid;
  };
  std::vector<Frame> frames_;
  uint64_t next_playout_seq_{0};
  size_t write_idx_{0};
  size_t read_idx_{0};
  size_t buffered_{0};
  size_t capacity_{0};
  size_t target_depth_{0};
  bool playout_started_{false};
};


} // namespace mumble
} // namespace esphome
