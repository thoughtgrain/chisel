// Tuning tables for LATTICE, WAVETABLE and SWARM, and APX, the knob that
// pushes a sound from in-tune through noise and jitter into glitch.
#pragma once
#include <string>
#include <vector>

#include "dsp/common.hpp"

namespace chisel::dsp {

// A tuning is a list of cents for one period (the last entry is the period).
struct Tuning {
  std::vector<float> cents;  // degrees 1..n, cents above the root; back() is the period
  int size() const { return static_cast<int>(cents.size()); }
  float period() const { return cents.back(); }
  // Frequency of a scale degree (0 = root) above a root MIDI note.
  float hz(int degree, float root_midi) const;
};

const Tuning& tuning(int index);          // index into params::kTuningNames; 11 = USER .SCL
bool parse_scl(const std::string& text, std::vector<float>* cents, std::string* error);
void set_user_tuning(std::vector<float>& cents);  // USER, with the engine locked; the old one comes back, to be freed outside it
bool load_scl(const std::string& path, std::string* error);  // both at once

// USER in WAVETABLE and SWARM: single waves from a file. frames are any length; each is cut to the
// harmonics the table can hold, so it doesn't alias, and the 32 positions are spread across them.
std::vector<float> make_user_table(const std::vector<std::vector<float>>& frames);  // slow: without the lock
void set_user_table(const std::vector<float>& table);  // with it; empty: CHISEL's own, a saw that becomes a square
int degrees_per_period(int index);
// How far the pitch wheel moves a degree: 2 degrees of its own tuning at full bend.
float bend_ratio(int index, int degree, float bend);

// APX, per voice: 0-100 crosses four stages (docs/08-instruments.md).
//   0-25 TUNING  notes drift off the table, up to +-35 cents
//   25-50 NOISE  breath and hiss mix into the voice
//   50-75 JITTER note starts and pitch wobble randomly
//   75-100 GLITCH the output stutters and repeats short slices
// Aftertouch adds to the amount. HOLD freezes the random seed.
struct Apx {
  float amount = 0;              // 0-100, after aftertouch
  float cents = 0;               // per-note detune, set at note on
  int start_delay = 0;           // samples, set at note on
  Rng rng{1234};
  Delay glitch;                  // ~0.5 s per voice
  int slice_len = 0, slice_pos = 0, slice_left = 0, slice_k = 0;  // slice_k: samples since the slice began
  float wob_phase = 0, wob_rate = 0;
  OnePole hiss;
  void init() { glitch.init(22050); }
  static float stage(float amount, float lo) { return clampf((amount - lo) / 25.0f, 0.0f, 1.0f); }
  void on_note(bool hold_seed, uint32_t seed);
  float pitch_cents();           // per sample: note detune plus jitter wobble
  float process(float x);        // per sample: noise and glitch
};

}  // namespace chisel::dsp
