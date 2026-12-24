// Tuning tables for LATTICE, WAVETABLE and SWARM, and APX, the knob that
// pushes a sound from in-tune through noise and jitter into glitch.
#pragma once
#include <string>
#include <vector>

#include "dsp/common.hpp"

namespace magpie::dsp {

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
void set_user_table(const std::vector<float>& table);  // with it; empty: MAGPIE's own, a saw that becomes a square
int degrees_per_period(int index);
// How far the pitch wheel moves a degree: 2 degrees of its own tuning at full bend.
float bend_ratio(int index, int degree, float bend);

// APX, per voice (docs/08-instruments.md).
//   0-50    TONE    every key has a pitch and a brightness of its own: random, but always the
//                   same for that key, so a line keeps its odd tuning each time it's played
//   50-75   SLIPS   now and then a moment of the note repeats
//   75-100  GLITCH  more often and shorter: repeats, backwards, half speed, dropouts
// No noise anywhere, and glitches are made to be safe on the ears: they only ever replay the note
// itself, never louder than it was, each repeat quieter, dulled above 5 kHz, with every edge
// faded, and never fast enough to turn into a buzz.
struct Apx {
  float amount = 0;              // 0-100, after aftertouch
  Rng rng{1234};
  Delay past;                    // what the voice just played, ~0.7 s
  void init() { past.init(22050); body_.set_hz(1400.0f); dull_.set_hz(5000.0f); }
  static float stage(float amount, float lo, float width = 25.0f) { return clampf((amount - lo) / width, 0.0f, 1.0f); }
  // key: what's played, a degree or a drum pad. wide: how far it may go (drums take more than notes).
  // pace: how long between glitches (drums are short, so theirs come sooner).
  void on_note(int key, uint32_t engine, bool hold, float wide = 1.0f, float pace = 1.0f);
  float pitch_cents() const;     // this key's own offset
  float process(float x);        // per sample: its brightness, and the glitches

 private:
  enum class Kind : uint8_t { None, Repeat, Back, Half, Drop };
  float pitch_ = 0, tone_ = 0;   // -1 to 1, fixed for the key
  float wide_ = 1, pace_ = 1, mix_ = 0, fall_ = 1;
  OnePole body_, dull_;
  Kind kind_ = Kind::None;
  int len_ = 0, pos_ = 0, k_ = 0, left_ = 0, since_ = 0;  // k_: samples since the glitch began; since_: since the note did
};

}  // namespace magpie::dsp
