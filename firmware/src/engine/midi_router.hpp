// External MIDI into CHISEL, following MIDI CONFIG (SHIFT + pad 8):
//
//   channels      tracks 1-4 listen on their own channels (1-4 by default), or ALL:
//                 any channel plays the focused track, as stock's "All"
//   notes         STRIKE 36-43 the voices, 44-51 accented · SAMPLER as they are (60 =
//                 the sample's pitch) · LATTICE, WAVETABLE, SWARM 60 = the root, one
//                 degree per semitone · STREAM, LOOPER and CHOP 36-51 the 16 slices
//   pressure      poly and channel pressure drive APX, as pad pressure does
//   mod wheel     CC 1 rides the selected macro
//   other CCs     MIDI LEARN ties a controller to the last setting turned
//   program       program change cues scenes 1-128 (RECEIVE PROG)
//   clock         CLOCK IN follows an outside tempo and start, stop and continue
//
// The caller holds the engine lock for receive(). Thru and MIDI out are the MIDI
// thread's job (main.cpp): this only decides what incoming messages do.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "engine/engine.hpp"
#include "hal/midi.hpp"

namespace chisel::engine {

class MidiRouter {
 public:
  explicit MidiRouter(Engine& e) : e_(e) {}

  // MIDI CONFIG's settings that aren't the engine's own (Engine::midi has those)
  int port = 2;               // 0 the TRS jacks, 1 USB, 2 both
  bool all_to_focus = false;  // IN CHANNEL ALL: every channel plays the focused track
  bool thru = false;
  bool program_change = true;
  // what the app tells it, each tick
  int focus = 0, macro = 0;
  bool chop = false;
  int chop_n = 16;

  void receive(const midi::Message& m, double now_ms);

  // MIDI LEARN: arm it, turn a knob (the app calls learn_target), move a controller
  struct Binding { int channel = -1, cc = -1, track = 0, pos = 0, param = 0; };
  void arm_learn() { learning_ = true; target_ = Binding{}; }
  void cancel_learn() { learning_ = false; }
  bool learning() const { return learning_; }
  bool learn_has_target() const { return target_.param >= 0 && target_.channel == -2; }
  void learn_target(int track, int pos, int param) { target_ = Binding{-2, -1, track, pos, param}; }
  const std::vector<Binding>& bindings() const { return bindings_; }
  void clear_bindings() { bindings_.clear(); }
  std::string last_learned;  // what the last learn tied, for the screen

  // the settings file's MIDI lines
  std::string to_text() const;
  void from_text(const std::string& line);

 private:
  int track_for(int channel) const;
  int map_note(int t, int note, bool* slice) const;
  Engine& e_;
  bool learning_ = false;
  Binding target_{};
  std::vector<Binding> bindings_;
  std::array<std::array<int, 128>, kTracks> held_{};  // notes held per track, for channel pressure
  double last_clock_ = -1;
  std::array<double, 24> intervals_{};
  int n_intervals_ = 0, next_interval_ = 0;
};

}  // namespace chisel::engine
