// The arpeggiator: one per track. It takes the notes a track is holding (pads in
// KEYS, or steps from the sequencer) and plays them back as a pattern.
//
// It's built to go from a plain note repeat to something close to generative:
//   order    MODE (up, down, up/down, as played, random, walk, converge, diverge, chord),
//            RATE, OCTAVES, REPEAT each note
//   shape    GATE, CHORD on every note (scaled to the track's tuning), HUMANIZE
//   rhythm   a Euclidean pattern: HITS spread over STEPS, ROTATE, and MUTATE, which
//            flips a step now and then so the rhythm drifts
//   chance   PROB per step, RANDOM swaps in another note (any voice, on drums),
//            JUMP moves a note an octave (accents it, on drums), and LOOP replays
//            the same random choices every N steps, so a generative phrase can repeat
//
// On STRIKE the held notes are voices (0-7, +8 accented); octaves don't apply.
// Until I choose, drums start on CHORD (the classic note repeat) and synths on UP.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "dsp/common.hpp"

namespace chisel::engine {

inline constexpr const char* kArpModes[] = {"UP", "DOWN", "UP/DN", "ORDER", "RANDOM", "WALK", "CONVRG", "DIVRG", "CHORD"};
inline constexpr int kArpModeCount = 9;
inline constexpr const char* kArpRates[] = {"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1/1"};
inline constexpr float kArpRateBeats[] = {0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 1.0f, 2.0f, 4.0f};
inline constexpr int kArpRateCount = 9;
inline constexpr int kArpLoops[] = {0, 2, 4, 8, 16, 32};
inline constexpr int kArpLoopCount = 6;

struct ArpEvent { int note; float vel; double at, off; };

// What the arp is set to: edited by the UI, saved with the project, kept by each scene.
struct ArpSettings {
  bool on = false, latch = false;
  int mode = 8, rate = 2, octaves = 1, gate = 50, chord = 0, repeat = 1, humanize = 0;
  int hits = 0, steps = 16, rotate = 0, mutate = 0;  // hits 0 = every step
  int prob = 100, random = 0, jump = 0, loop = 0;    // loop: index into kArpLoops
  bool chosen = false;  // I've set something myself: until then a synth starts on UP, and drums on CHORD
};

class Arp : public ArpSettings {
 public:
  Arp() { pool_.reserve(64); notes_.reserve(64); sound_.reserve(256); last_.reserve(64); }  // no allocation on the audio thread

  void hold(int note, float vel);   // a key or step goes down
  void release(int note);           // and up (latch keeps the set until new keys arrive)
  void clear();                     // drop everything held
  int held() const { int n = 0; for (int i = 0; i < nheld_; ++i) n += held_[static_cast<size_t>(i)].count > 0; return n; }
  bool busy() const { return nheld_ > 0; }  // held, or tapped and still owed its note
  void start_at(double beat) { shift_ = beat; k_last_ = -1; }  // stopped: the first note is now, not on some beat nobody hears
  void resync() { k_last_ = -1; shift_ = 0; }  // the clock changed (PLAY, STOP)

  // The events whose steps start in [from, to) beats. period = degrees per octave
  // (12 for SAMPLER, the tuning's for the synths); drums = STRIKE voices.
  void run(double from, double to, int period, bool drums, std::vector<ArpEvent>& out);

  // for the screen
  int64_t last_step() const { return k_last_; }
  bool step_on(int i) const;        // in the current rhythm pattern
  struct Played { int64_t k = -1; int note = 0; };
  const std::array<Played, 64>& played() const { return played_; }  // the last notes played, for the screen
  int pattern_len() const { return std::clamp(steps, 1, 32); }

 private:
  struct Held { int note; float vel; int order; int count; bool heard = false; int waited = 0; };  // count: keys and steps holding it. Let go before it was heard, it still gets its turn
  void rebuild();
  void pick(std::vector<int>& notes, const std::vector<int>& pool, bool drums);
  std::array<Held, 16> held_{};
  int nheld_ = 0, order_ = 0, down_ = 0;
  bool stale_latch_ = false;  // latch: the next new key starts a new set
  uint32_t pat_ = 0xFFFFFFFFu;
  int built_hits_ = -1, built_steps_ = -1, built_rot_ = -1;
  int64_t k_last_ = -1;
  double shift_ = 0;
  int pos_ = 0, rep_ = 0;
  std::vector<int> last_, pool_, notes_, sound_;
  std::array<Played, 64> played_{};
  int played_pos_ = 0;
  dsp::Rng rng_{1234};
};

}  // namespace chisel::engine
