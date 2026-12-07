// Audio in and out through ALSA's kernel interface directly (no libasound,
// so the static binary needs nothing on the unit). The MPC Sample's codec is
// an AK4558 on I2S, fixed at 44.1 kHz; the stock app runs it at a 128-frame
// period, S32_LE, stereo, and so does CHISEL.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace chisel::audio {

class Pcm {
 public:
  ~Pcm();
  // Opens /dev/snd/pcmC<card>D<dev>p or ...c. Returns nullptr and an error if it can't.
  static std::unique_ptr<Pcm> open(int card, int device, bool capture, int period_frames, int periods, std::string* error);
  // Blocking. Interleaved stereo floats in and out, converted to and from S32.
  bool write(const float* l, const float* r, int frames);
  bool read(float* l, float* r, int frames);
  int xruns() const { return xruns_; }

 private:
  Pcm() = default;
  bool recover();
  int fd_ = -1;
  bool capture_ = false;
  int period_ = 128;
  int xruns_ = 0;
  int32_t buf_[2 * 1024]{};
};

// The I2S card's number: /dev/snd/by-path/platform-sound points at it (the
// number changes between boots), with /proc/asound/cards as a fallback.
// CHISEL_PCM_CARD overrides it.
int find_card(std::string* error);

}  // namespace chisel::audio
