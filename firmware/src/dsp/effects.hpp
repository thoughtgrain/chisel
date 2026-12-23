// Effects: the four core stages and the insert library. Effects process in place.
// The 23 inserts share seven implementations by family; each reads only the
// parameters its map page has.
#pragma once
#include <array>

#include "dsp/device.hpp"

namespace chisel::dsp {

class Grains final : public Device {
 public:
  static constexpr int kMaxGrains = 32;  // docs/11-building.md: 32 by default on this CPU
  Grains();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void action(int i, bool down, float p) override { if (i == 0 && down) lock_ = !lock_; (void)p; }
  bool action_on(int i) const override { return i == 0 && lock_; }
  void visual(Visual& v) const override;

 private:
  struct Grain { bool on = false; double pos = 0; float rate = 1, amp = 1, pan = 0; int len = 0, age = 0; };
  int pitch_, rate_, size_, contour_, scan_, spray_, pattern_, wet_, rpitch_, rrate_, rsize_, ramp_, rrev_, feedback_;
  std::vector<float> bl_, br_;   // 4 s capture buffer
  size_t w_ = 0;
  double scan_pos_ = 0, next_ = 0;
  std::array<Grain, kMaxGrains> g_{};
  bool lock_ = false;
  float fb_l_ = 0, fb_r_ = 0;
  uint32_t step_ = 0;
  Rng rng_{91}, lock_rng_{91};
};

class Resonator final : public Device {
 public:
  static constexpr int kBands = 16;
  Resonator();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void visual(Visual& v) const override;

 private:
  int cutoff_, reso_, decay_, pitch_, slope_, tone_, scale_, wet_, waves_, noise_, tilt_, detune_, waves_r_, noise_r_;
  std::array<Svf, kBands> bl_{}, br_{};
  std::array<float, kBands> level_{};
  float wave_ph_ = 0, noise_ph_ = 0;
  Rng rng_{3};
};

class Drive final : public Device {
 public:
  Drive();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void visual(Visual& v) const override;

 private:
  int drive_, compress_, crush_, tilt_, noise_, ndecay_, ntone_, wet_;
  Follower env_, trans_;
  OnePole low_l_, low_r_, nlp_;
  float noise_env_ = 0, hold_l_ = 0, hold_r_ = 0, crush_ph_ = 0;
  Rng rng_{17};
};

class Echo final : public Device {
 public:
  Echo();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 3 && freeze_; }
  void visual(Visual& v) const override;

 private:
  int delay_, time_, reverb_, size_, feedback_, spread_, tone_, decay_;
  Delay dl_, dr_;
  OnePole tl_, tr_;
  Fdn fdn_;
  std::array<float, 2> fed_{1, 1};  // feed, smoothed
  bool freeze_ = false;
};

// Insert families.
class InsertFx final : public Device {
 public:
  explicit InsertFx(const params::DeviceSpec& s);
  void process(float* l, float* r, int n, const Ctx& c) override;
  void visual(Visual& v) const override;

 private:
  enum class Family { Filter, Eq, Mod, Dyn, Dirt, Delay, Reverb } fam_;
  int p(std::string_view label) const { return params::param_index(spec_, label); }
  float val(int i, float fallback) const { return i < 0 ? fallback : v(i); }
  void filter(float* l, float* r, int n, const Ctx& c);
  void eq(float* l, float* r, int n);
  void mod(float* l, float* r, int n, const Ctx& c);
  void dyn(float* l, float* r, int n, const Ctx& c);
  void dirt(float* l, float* r, int n);
  void delay(float* l, float* r, int n, const Ctx& c);
  void reverb(float* l, float* r, int n);
  std::array<Svf, 8> svf_{};
  float key_ = 60;  // KEYTRK: the note the filter is following
  std::array<Delay, 2> dl_{};
  std::array<OnePole, 6> op_{};
  std::array<float, 16> st_{};  // per-family state
  std::array<float, 24> ap_{};  // phaser allpass states, 12 per channel
  Follower fol_, fol2_;
  Fdn fdn_;
  Rng rng_{55};
  double phase_ = 0;
  // For the picture: peak in and out over the last ~0.75 s (4 periods per slot),
  // the clock, and one live value per family (filter Hz, gate level, gain change).
  std::array<float, 64> hist_in_{}, hist_out_{};
  int hist_pos_ = 0, hist_sub_ = 0, shift_pos_ = 0;
  std::array<float, 16> shift_hist_{};
  float peak_in_ = 0, peak_out_ = 0, live_ = 0;
  double beat_ = 0;
  float spb_ = 22050;
};

}  // namespace chisel::dsp
