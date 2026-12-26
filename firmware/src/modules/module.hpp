// Synths, effects and drums from text files on the card: MAGPIE/modules/*.syn, *.efx and *.drm.
//
//   name  WOBBLE
//   knob  SPEED  0.1 to 10  start 2  hz
//   knob  DEPTH  0 to 100   start 60
//   shake = sine(speed) * depth / 100
//   out   = lowpass(in, 2000 + shake * 1500)
//
// One line, one name, one sum. A file is compiled when it's loaded into a short list of
// operations, each run over a whole period of audio at a time, so it's quick without a compiler
// on the unit. There are no loops and no memory to get wrong: the worst a file can do is sound bad.
// A name used before it's given a value means what it was one sample ago, which is all feedback is;
// a file that does that runs a sample at a time, and its DSP cost says so.
//
// The language is described for people in docs/13-modules.md.
#pragma once
#include <array>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "dsp/device.hpp"
#include "dsp/tuning.hpp"

namespace magpie::modules {

inline constexpr int kOwnKnobs = 18;     // a file's own; TUNING, ROOT, LEVEL or MIX come after them
inline constexpr int kMaxOps = 240;
inline constexpr size_t kIdLength = 15;  // with .syn or .efx: longer ones would make the audio thread allocate

struct Problem { int line = 0; std::string text; };  // text is in capitals, for the screen

enum class Op : uint8_t {
  Add, Sub, Mul, Div, Pow, Neg, Less, More, Same, And, Or, Not, If,
  Abs, Sqrt, Floor, Round, Min, Max, Limit, SinOf, Semitones, Decibels, Pick, Mix,
  Sine, Wheel, Saw, Square, Triangle, Ramp, Noise, Random, Envelope, Play, Read, Length,
  Lowpass, Highpass, Bandpass, Delay, Smooth, Hold,
  Soft, Hard, Fold, Crush, Glitch, Reverb,
};

struct Node {
  Op op{};
  int out = 0;
  std::vector<int> in;
  int state = -1, delay = -1, apx = -1, hall = -1;
  int sample = -1, side = 0;  // which of the file's samples, and 0 both sides, 1 left, 2 right
  bool steady = false;   // the same for a whole period: worked out once
  int line = 0;
};

// One PICTURE line. What it draws is worked out from what the sound last did, not by the sound itself.
struct Picture {
  enum class Kind { Trace, Line, Stack, Dot, Bar, Sample } kind = Kind::Trace;
  bool dim = false;
  int half = 0;                  // 1 left, 2 right
  std::vector<Node> nodes;       // to run, across the screen: 128 places at once
  int across = -1, value = -1, up = -1;  // the slot that goes from low to high across it; what's drawn; a dot's height
  float from = 0, to = 1;        // what ACROSS goes between
  int through = -1;              // a stack: what changes from the front one to the one at the back
  float front = 0, back = 1;
  float low = -1, high = 1;      // HEIGHT
  float seconds = 0.04f;         // a trace: how long it shows
  int sample = -1;
};

struct Module {
  params::DeviceSpec spec{};
  std::vector<params::ParamSpec> params;
  std::deque<std::string> words;               // what the spec's pointers point at
  std::deque<std::vector<const char*>> lists;  // choices' names
  std::string file, text, about, author;
  bool synth = false;
  bool drum = false;                          // .drm: one drum, for STRIKE
  std::vector<std::pair<std::string, float>> starts;  // its SET lines
  int voices = 6;
  // the program
  std::vector<Node> nodes;
  int slots = 0, states = 0, delays = 0, apxs = 0, halls = 0;
  std::vector<std::pair<int, float>> constants;   // slot, value
  std::vector<int> knob_slot;                     // for each of its own knobs
  struct Given { int note = -1, hit = -1, press = -1, held = -1, age = -1, keys = -1, time = -1, tempo = -1, beat = -1, in = -1, left = -1, right = -1, tune = -1, decay = -1, tone = -1, snap = -1; } given;
  struct Loop { int read = 0, write = 0; };       // read: last sample's value of write
  std::vector<Loop> loops;
  std::vector<Picture> pictures;                  // none: its sound, live
  std::vector<std::string> samples;               // the names it gives its samples, in order
  std::vector<std::string> samples_from;          // and the files it brings itself, under MAGPIE/samples; empty: whatever's chosen
  int out = -1, left = -1, right = -1;
  bool stereo = false, shaped = false;            // shaped: it calls envelope()
  int tuning = -1, root = -1, level = -1, mix = -1;
  int envelope = -1;                              // the ENVELOPE setting's number: which kind every envelope is
  std::array<int, 4> adsr{-1, -1, -1, -1};        // the ones MAGPIE adds to a synth that has no envelope() of its own
  std::array<int, 4> shape{-1, -1, -1, -1};       // the slots its first envelope() reads, for the picture
};

// Compiles a file. Null, with the first problem, when it can't.
std::shared_ptr<Module> compile(const std::string& file, const std::string& text, Problem* problem);

/* ---------------------------------------------------------------- presets */

// Settings for an engine, or a .syn that begins "from LATTICE": a list of what to set.
struct Setting { int part = 0; std::string label, value; int line = 0; };  // part: 0 the engine, 1-8 a drum, 9 TOUCH, 10 the second sound, 11 LEAN
struct Preset { std::string name, engine, second, file; std::vector<Setting> settings; bool yours = false; std::string kind; };
bool parse_presets(const std::string& file, const std::string& text, std::vector<Preset>& out, Problem* problem);

/* ---------------------------------------------------------------- what's on the card */

struct Entry { std::string file; std::shared_ptr<Module> module; std::shared_ptr<Preset> preset; Problem problem; };

class Library {
 public:
  static Library& get();
  // Reads the folder again (nothing here is ever freed while a device might use it).
  void scan(const std::string& dir);
  void scan_presets(const std::string& dir);
  const Entry& add(const std::string& file, const std::string& text);  // replaces one of the same name
  const std::vector<Entry>& entries() const { return entries_; }
  const Module* find(std::string_view id) const;
  std::vector<const Preset*> of_kind(std::string_view kind) const;     // BASS, LEAD... on any engine; YOURS: all of yours
  std::vector<const Preset*> presets(std::string_view engine) const;   // the factory's, then yours
  std::unique_ptr<dsp::Device> make(std::string_view id) const;
  dsp::SamplePtr drum(std::string_view file) const;                    // a .drm, as something to put on a drum; null if there isn't one
  const Module* drum_module(std::string_view file) const;

 private:
  Library();
  void built_in();
  std::vector<Entry> entries_;
  std::vector<std::shared_ptr<Module>> kept_;
  mutable std::vector<std::pair<const Module*, dsp::SamplePtr>> drums_;  // made once each, so the same file is the same drum everywhere
  std::vector<Preset> factory_, yours_;
};

}  // namespace magpie::modules
