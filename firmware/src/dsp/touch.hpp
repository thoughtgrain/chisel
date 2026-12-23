// TOUCH: how a sound answers the hand.
//
//   the first press, and its force, decide how a note starts      HIT
//   what happens after that is a path from there to somewhere     INTO
//   time held moves along it                                      HOLD, over TIME
//   leaning on the pad moves along it too, right away             PRESS
//   and letting go answers how long it was held                   TAIL
//
// INTO is a choice, not a fixed idea: a pluck can grow into a pad, but it can as well
// open up, close, growl, swell, shake, gain an octave or fall apart. On STRIKE it's
// chosen per drum, and NATURL does what the stick, mallet or hand would do there.
//
// Six settings (0-1) on each engine that has it, beside its own sixteen. All at 0 is
// how these engines sounded before TOUCH, which is what older projects load as.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "dsp/common.hpp"

namespace chisel::dsp {

inline constexpr int kTouchParams = 6;
using TouchSet = std::array<float, kTouchParams>;

// In the order the screen shows them. STRIKE's TIME is RATE (of a roll) and its TAIL is
// AFTER (how long a press still counts as a tap).
enum TouchParam { kInto = 0, kHold, kTime, kHit, kPress, kTail };

enum Into { kIntoPad = 0, kIntoBright, kIntoDark, kIntoGrowl, kIntoSwell, kIntoVibrato, kIntoOctave, kIntoBreak, kIntoCount };
inline constexpr const char* kIntoNames[] = {"PAD", "BRIGHT", "DARK", "GROWL", "SWELL", "VIBRTO", "OCTAVE", "BREAK"};
inline constexpr const char* kIntoSays[] = {"GROWS INTO A PAD", "OPENS UP", "CLOSES AND DARKENS", "STARTS TO GROWL", "SWELLS FROM QUIET", "STARTS TO SHAKE", "GAINS AN OCTAVE", "FALLS APART (APX)"};

enum DrumInto { kNatural = 0, kDrumDamp, kDrumRoll, kDrumBounce, kDrumStir, kDrumBend, kDrumFreeze, kDrumIntoCount };
inline constexpr const char* kDrumIntoNames[] = {"NATURL", "DAMP", "ROLL", "BOUNCE", "STIR", "BEND", "FREEZE"};

inline int pick(float v, int n) { return std::clamp(static_cast<int>(v * static_cast<float>(n)), 0, n - 1); }
inline float pick_at(int i, int n) { return (static_cast<float>(i) + 0.5f) / static_cast<float>(n); }

inline float hold_seconds(float v) { return 0.1f * std::pow(80.0f, v); }      // 0.1 to 8 s
inline float hold_after_ms(float v) { return 40.0f + 360.0f * v; }
inline float roll_hz(float v) { return 8.0f * std::pow(3.5f, v); }            // 8 to 28 strokes a second
inline float smoothstep(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }

inline bool touched(const TouchSet& t) { return t[kHold] > 0 || t[kPress] > 0 || t[kHit] > 0 || t[kTail] > 0; }

// How much of a synth's own sustain is left underneath. Going INTO a pad, the start is a
// pluck; anywhere else the note keeps the envelope it was given.
inline float under(const TouchSet& t) { return pick(t[kInto], kIntoCount) == kIntoPad ? 1.0f - t[kHold] : 1.0f; }

// One synth voice's hand. begin() once a period, then next() each sample.
struct Hand {
  int into = kIntoPad;
  float held = 0;            // seconds the pad has been down
  float along = 0;           // how far along the path, 0-1
  float press = 0;
  float bright = 0;          // -1 to 1, added to the brightness
  float cents = 0;           // vibrato
  float apx = 0;             // 0-100, added to APX
  float gain = 1;            // SWELL
  float growl = 0;
  float gone = 1;            // the added layer's fade after letting go, 1 to 0
  float from = 1;            // the envelope when it was let go
  float step = 0, vib_ph = 0, p1 = 0, p2 = 0.37f;

  void on() { held = 0; along = 0; press = 0; gone = 1; from = 1; }
  // how far time alone has come, 0-1; the first 120 ms count as a tap
  static float grown(float held, const TouchSet& t) { return smoothstep((held - 0.12f) / hold_seconds(t[kTime])); }

  void begin(const TouchSet& t, bool down, float vel, float pressure, int n) {
    const float dt = static_cast<float>(n) / kSr;
    into = pick(t[kInto], kIntoCount);
    if (down) held += dt;
    press += (pressure - press) * std::min(1.0f, dt * 40.0f);
    const float want = down ? clampf(t[kHold] * grown(held, t) + t[kPress] * press, 0, 1) : along;  // let go: stay where it got to
    step = (want - along) * std::min(1.0f, dt * 25.0f) / static_cast<float>(n);
    vib_ph += dt * 5.5f; vib_ph -= std::floor(vib_ph);
    bright = t[kHit] * (vel - 0.65f) * 0.9f + (into == kIntoBright ? along * 0.6f : into == kIntoDark ? along * -0.75f : into == kIntoPad ? along * 0.12f : 0.0f);
    cents = into == kIntoVibrato ? along * 60.0f * std::sin(kTwoPi * vib_ph) : 0.0f;
    apx = into == kIntoBreak ? along * 100.0f : 0.0f;
    growl = into == kIntoGrowl ? along : 0.0f;
  }
  // The note's envelope: the start underneath, held up by however far along it is.
  float next(float env, bool down, const TouchSet& t) {
    along += step;
    gain = into == kIntoSwell ? 1.0f - 0.85f * std::max(t[kHold], t[kPress]) * (1.0f - along) : 1.0f;
    if (down) return env + (0.8f - 0.8f * env) * along;
    gone = from > 1e-4f ? clampf(env / from, 0, 1) : 0.0f;
    return env;
  }
  float shape(float y) const { return growl > 0 ? lerp(y, softclip(std::sin(y * (1.0f + growl * 5.0f)) * (1.0f + growl)), growl) : y; }
  bool layered() const { return (into == kIntoPad || into == kIntoOctave) && along > 0.001f; }
  // What PAD and OCTAVE add: two slightly detuned voices, one to each side.
  void layer(float hz, float bright01, float& l, float& r) {
    const bool up = into == kIntoOctave;
    if (up) { hz *= 2; bright01 = 0; }
    p1 += hz * 0.9962f / kSr; p1 -= std::floor(p1);
    p2 += hz * 1.0038f / kSr; p2 -= std::floor(p2);
    auto warm = [&](float p) { const float s = std::sin(kTwoPi * p); return s + (up ? 0.15f : 0.35f) * std::sin(2 * kTwoPi * p) + bright01 * (0.3f * std::sin(3 * kTwoPi * p) + 0.18f * std::sin(5 * kTwoPi * p)); };
    const float g = along * gone;
    l = warm(p1) * g; r = warm(p2) * g;
  }
  // Letting go: a tap stops short, a long hold leaves a long tail.
  float release_ms(float ms, const TouchSet& t) const { return ms * lerp(1.0f, lerp(0.2f, 1.8f, grown(held, t)), t[kTail]); }
  void off(Env& env, float now) { from = std::max(now, 1e-4f); env.jump(from); }
};

}  // namespace chisel::dsp
