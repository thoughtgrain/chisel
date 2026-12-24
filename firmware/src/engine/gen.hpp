// GEN: an algorithmic sequence per track, in the spirit of the Torso T-1.
//
// Instead of placing steps, you set rules, and every step of the track's grid is
// asked "do you play, and what?":
//
//   1 MODE    STEPS    PULSES    ROTATE     how GEN meets the hand-placed steps, and a
//                                           Euclidean rhythm (PULSES spread over STEPS)
//   2 ROOT    CHORD    HARMONY   VOICING    the notes: a chord on ROOT in the track's tuning,
//                                           moving through a progression each cycle
//   3 STYLE   MELODY   PHRASE    RANGE      how chord tones become a line: CHORD, LINE, UP,
//                                           DOWN, BASS; how much it moves, in what shape, how far
//   4 REPEATS TIME     OFFSET    PACE       note repeats: how many, how far apart, stepping in
//                                           pitch, speeding up or slowing down
//   5 VELO    ACCENT   SUSTAIN   TIMING     the groove
//   6 CHANCE  RANDOM   MUTATE    LOOP       chance per pulse, random notes, rhythm that drifts
//                                           each cycle, and LOOP to repeat it all every N cycles
//
// MODE combines GEN with the track's steps as a boolean, step by step:
//   OFF      steps only            JOIN    either (a step wins where both play)
//   REPLACE  GEN only              AND     steps, but only on GEN's pulses
//   XOR      either, not both      MASK    steps, except on GEN's pulses
//
// It's deterministic: every choice is a hash of the step number (and the cycle,
// unless LOOP folds cycles together), so the sequencer can ask about a step more
// than once and the screen can draw what's coming. NEW changes the seed.
//
// Every setting can be locked per step (a lock at lane position kGenPos), which
// changes it for that step only.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace magpie::engine {

inline constexpr int kGenParams = 24;
inline constexpr int kGenPos = 100;  // lane position meaning "this track's GEN" in a lock

struct GenParam { const char* name; int lo, hi, def; };
inline constexpr GenParam kGenSpec[kGenParams] = {
    {"MODE", 0, 5, 0},     {"STEPS", 1, 32, 16},  {"PULSES", 0, 32, 5},   {"ROTATE", 0, 31, 0},
    {"ROOT", -12, 24, 0},  {"CHORD", 0, 9, 4},    {"HARMONY", 0, 7, 0},   {"VOICING", 0, 7, 0},
    {"STYLE", 0, 4, 1},    {"MELODY", 0, 100, 80}, {"PHRASE", 0, 7, 2},   {"RANGE", -3, 3, 1},
    {"REPEATS", 0, 8, 0},  {"TIME", 0, 5, 1},     {"OFFSET", -12, 12, 0}, {"PACE", -100, 100, 0},
    {"VELO", 0, 100, 80},  {"ACCENT", 0, 100, 30}, {"SUSTAIN", 5, 400, 80}, {"TIMING", 0, 100, 0},
    {"CHANCE", 0, 100, 100}, {"RANDOM", 0, 100, 0}, {"MUTATE", 0, 100, 0}, {"LOOP", 0, 5, 0},
};
inline constexpr const char* kGenModes[] = {"OFF", "JOIN", "REPLACE", "AND", "XOR", "MASK"};
inline constexpr const char* kGenStyles[] = {"CHORD", "LINE", "UP", "DOWN", "BASS"};
// On drums GEN writes beats, not melodies. STYLE is which kind, and PULSES how busy it is.
inline constexpr const char* kGenBeats[] = {"HOUSE", "BEAT", "BREAK", "TRAP", "LATIN"};
// The settings drums use, in the order their three pages show them.
inline constexpr int kGenDrumOrder[] = {0, 1, 2, 8, 3, 20, 16, 17, 19, 21, 22, 23, 12, 13, 15};
inline constexpr int kGenDrumCount = 15;
inline constexpr const char* kGenPhrases[] = {"UP", "DOWN", "ARCH", "VALLEY", "ZIGZAG", "PEDAL", "WALK", "RANDOM"};
// HARMONY, named to fit a value cell: POP is I-vi-IV-V, MINOR i-VI-III-VII, MIXO I-bVII,
// 2-5-1 ii-V-I, 4THS the root climbing in fourths.
inline constexpr const char* kGenHarmony[] = {"STAY", "I-IV", "I-V", "POP", "MINOR", "MIXO", "2-5-1", "4THS"};
inline constexpr const char* kGenTimes[] = {"1/1", "1/2", "1/3", "1/4", "1/6", "1/8"};  // repeat spacing, in steps
inline constexpr int kGenLoops[] = {0, 1, 2, 4, 8, 16};
enum GenMode { kGenOff = 0, kGenJoin, kGenReplace, kGenAnd, kGenXor, kGenMask };

// MODE as a boolean, for one step: may the hand-placed steps play, and do GEN's notes?
struct GenMix { bool steps; bool gen; };
constexpr GenMix gen_mix(int mode, bool step_plays, bool gen_hit) {
  switch (mode) {
    case kGenJoin: return {true, gen_hit && !step_plays};      // either; a step wins where both play
    case kGenReplace: return {false, gen_hit};                 // GEN only
    case kGenAnd: return {gen_hit, false};                     // steps, only on GEN's pulses
    case kGenXor: return {!gen_hit, gen_hit && !step_plays};   // either, never both
    case kGenMask: return {!gen_hit, false};                   // steps, except on GEN's pulses
    default: return {true, false};                             // OFF: steps only
  }
}

// What GEN plays on one step.
struct GenStep {
  bool hit = false;
  int nnotes = 0;
  std::array<int, 6> notes{};  // degrees (or STRIKE voices 0-7, +8 accented)
  float vel = 0.8f;
  std::array<float, 6> level{1, 1, 1, 1, 1, 1};  // each note's own share of it: ghost notes, quieter hats
  float gate = 0.8f;            // in steps
  float delay = 0;              // in steps (TIMING)
  int repeats = 0;
  float spacing = 1;            // first repeat's distance, in steps
  float pace = 1;               // each next gap is this many times the last
  int offset = 0;               // degrees added per repeat
};

class Gen {
 public:
  std::array<int, kGenParams> v{};
  uint32_t seed = 1;
  Gen() { for (int i = 0; i < kGenParams; ++i) v[static_cast<size_t>(i)] = kGenSpec[i].def; }

  int get(int i) const;                         // the value in effect (a lock, or the setting)
  int mode() const { return get(0); }
  bool on() const { return mode() != kGenOff; }
  // Per-step locks (0-1, like a knob), applied by the sequencer for one step at a time.
  void set_lock(int i, float n01);
  void clear_locks() { lock_mask_ = 0; }
  static int from01(int i, float n01);
  static float to01(int i, int value);

  // Does absolute step k play, and what? period: degrees per octave (0 on drums).
  GenStep at(int64_t k, int period, bool drums) const;
  bool pulse(int64_t k) const;  // the rhythm alone (for the screen)

  // the notes it played, for the GEN page's trail
  struct Played { int64_t k = -1; int note = 0; };
  void remember(int64_t k, const GenStep& s);
  const std::array<Played, 64>& played() const { return played_; }

 private:
  void beat(int64_t k, GenStep& out) const;
  uint32_t hash(int64_t k, uint32_t salt) const;
  float rnd(int64_t k, uint32_t salt) const { return static_cast<float>(hash(k, salt) & 0xFFFFFF) / 16777216.0f; }
  int64_t fold(int64_t k) const;  // LOOP: steps of later cycles reuse an earlier cycle's choices
  std::array<float, kGenParams> lock_{};
  uint32_t lock_mask_ = 0;
  std::array<Played, 64> played_{};
  int played_pos_ = 0;
};

}  // namespace magpie::engine
