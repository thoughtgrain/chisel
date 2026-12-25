// Streaming a WAV from the SD card for STREAM's long files.
//
// A reader thread decodes the file (any bit depth, mono or stereo, any rate,
// converted to 44.1 kHz) into a lock-free ring a few seconds ahead of the
// playhead, and wraps at the end of the region itself, so loops are seamless.
// The audio thread only takes frames that are already in the ring: a slow card
// becomes a counted underrun (silence), never a stall. A new region start makes
// the reader jump; the audio thread skips anything read for the old position.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "dsp/device.hpp"

namespace magpie::files {

// What a WAV header says, without reading the audio.
struct WavInfo {
  int format = 0, channels = 0, bits = 0, rate = 0;
  int64_t data_offset = 0, src_frames = 0;
  double seconds() const { return rate > 0 ? static_cast<double>(src_frames) / rate : 0.0; }
  int64_t frames_44k() const { return rate > 0 ? static_cast<int64_t>(static_cast<double>(src_frames) * 44100.0 / rate) : 0; }
};
bool probe_wav(const std::string& path, WavInfo* info, std::string* error);

class DiskStream final : public dsp::DiskSource {
 public:
  static std::shared_ptr<DiskStream> open(const std::string& path, std::string* error);
  ~DiskStream() override;

  size_t pull(float* l, float* r, size_t n) override;
  void set_region(int64_t start, int64_t end) override;
  int64_t frames() const override { return frames_; }
  const std::array<float, 64>& overview() const override { return overview_; }
  const std::string& path() const override { return path_; }
  size_t underruns() const override { return underruns_.load(); }
  // For EXPORT, which runs faster than the music: wait for the card rather than play a gap.
  void wait_for_card(bool on) { patient_ = on; }
  bool ready() const { return write_.load() > std::max(read_.load(), discard_to_.load()); }  // for tests: something buffered

 private:
  DiskStream() = default;
  void run();
  size_t decode(int64_t src_frame, size_t count, std::vector<float>& out);  // interleaved stereo floats at the file's rate
  static constexpr size_t kRing = 1u << 17;  // 131072 frames, about 3 s

  std::string path_;
  WavInfo info_;
  FILE* f_ = nullptr;
  int64_t frames_ = 0;
  std::array<float, 64> overview_{};
  std::vector<float> ring_;            // interleaved L R
  std::atomic<uint64_t> write_{0};     // frames written (reader)
  std::atomic<uint64_t> read_{0};      // frames read (written by the audio thread only)
  std::atomic<uint64_t> discard_to_{0};  // after a jump: the audio thread skips to here
  std::atomic<int64_t> start_{0}, end_{0};
  std::atomic<uint32_t> jump_gen_{0}, jumped_{0};
  bool patient_ = false;
  int64_t last_start_ = -1;            // audio thread
  std::atomic<size_t> underruns_{0};
  std::atomic<bool> stop_{false};
  std::thread thread_;
};

// STREAM's takes, written to the card as 24-bit stereo WAV at 44.1 kHz while they
// play in. The header's sizes are filled in when the take finishes. If the writer
// falls more than ~3 s behind (a very slow card) frames are dropped and counted,
// rather than stalling the audio.
class DiskRecorder final : public dsp::DiskSink {
 public:
  // floats: 32-bit float instead, which can go over full scale. A stem can, where the others cancel it out in the mix.
  static std::shared_ptr<DiskRecorder> open(const std::string& path, std::string* error, bool floats = false);
  ~DiskRecorder() override;
  void push(const float* l, const float* r, size_t n) override;
  double seconds() const override { return static_cast<double>(pushed_.load()) / 44100.0; }
  bool failed() const override { return failed_.load(); }
  bool room(size_t n) const { return kRing - (write_.load() - read_.load()) >= n; }  // for a writer that can wait
  // Stop: write what's left, fix the header, close. UI thread, without the engine lock.
  bool finish(std::string* error);
  const std::string& path() const { return path_; }
  size_t dropped() const { return dropped_.load(); }

 private:
  DiskRecorder() = default;
  void run();
  void drain();
  static constexpr size_t kRing = 1u << 17;
  std::string path_;
  FILE* f_ = nullptr;
  std::vector<float> ring_;
  std::atomic<uint64_t> write_{0}, read_{0}, pushed_{0};
  std::atomic<size_t> dropped_{0};
  std::atomic<bool> stop_{false}, failed_{false};
  uint64_t bytes_ = 0;
  bool floats_ = false;
  std::thread thread_;
};

}  // namespace magpie::files
