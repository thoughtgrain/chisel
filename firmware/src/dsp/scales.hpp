// Scales: which notes of a tuning the pads play, GEN stays in and a step's NOTE knob stops at.
// Written in semitones. In a tuning with other steps (19, 22, 24, 31 to the octave) each note is
// the nearest one it has, so LYDIAN is Lydian there too. The rest (pelog, slendro, Bohlen-Pierce,
// harmonics) are scales already, and play as they are.
#pragma once
#include <array>
#include <cmath>
#include <string>

#include "dsp/tuning.hpp"

namespace chisel::dsp {

struct Scale { const char* cell; const char* name; int n; std::array<int, 12> semis; };  // cell: six characters at most
inline constexpr Scale kScales[] = {
    {"CHROM", "CHROMATIC", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
    {"MAJOR", "MAJOR", 7, {0, 2, 4, 5, 7, 9, 11}},
    {"MINOR", "MINOR", 7, {0, 2, 3, 5, 7, 8, 10}},
    {"DORIAN", "DORIAN", 7, {0, 2, 3, 5, 7, 9, 10}},
    {"PHRYG", "PHRYGIAN", 7, {0, 1, 3, 5, 7, 8, 10}},
    {"LYDIAN", "LYDIAN", 7, {0, 2, 4, 6, 7, 9, 11}},
    {"MIXO", "MIXOLYDIAN", 7, {0, 2, 4, 5, 7, 9, 10}},
    {"LOCRIN", "LOCRIAN", 7, {0, 1, 3, 5, 6, 8, 10}},
    {"HARM", "HARMONIC MINOR", 7, {0, 2, 3, 5, 7, 8, 11}},
    {"MELOD", "MELODIC MINOR", 7, {0, 2, 3, 5, 7, 9, 11}},
    {"LYDDOM", "LYDIAN DOMINANT", 7, {0, 2, 4, 6, 7, 9, 10}},
    {"LYDAUG", "LYDIAN AUGMENTED", 7, {0, 2, 4, 6, 8, 9, 11}},
    {"PHRDOM", "PHRYGIAN DOMINANT", 7, {0, 1, 4, 5, 7, 8, 10}},
    {"DBLHRM", "DOUBLE HARMONIC", 7, {0, 1, 4, 5, 7, 8, 11}},
    {"HUNGAR", "HUNGARIAN MINOR", 7, {0, 2, 3, 6, 7, 8, 11}},
    {"PENMAJ", "MAJOR PENTATONIC", 5, {0, 2, 4, 7, 9}},
    {"PENMIN", "MINOR PENTATONIC", 5, {0, 3, 5, 7, 10}},
    {"BLUES", "BLUES", 6, {0, 3, 5, 6, 7, 10}},
    {"HIRAJO", "HIRAJOSHI", 5, {0, 2, 3, 7, 8}},
    {"INSEN", "IN SEN", 5, {0, 1, 5, 7, 10}},
    {"WHOLE", "WHOLE TONE", 6, {0, 2, 4, 6, 8, 10}},
    {"DIMIN", "DIMINISHED", 8, {0, 2, 3, 5, 6, 8, 9, 11}},
};
inline constexpr int kScaleCount = static_cast<int>(std::size(kScales)), kChromatic = 0, kMinorScale = 2, kLydian = 5;

inline const Scale& scale(int i) { return kScales[std::clamp(i, 0, kScaleCount - 1)]; }

// An octave with room for them? tuning -1: plain semitones, as SAMPLER has.
inline bool takes_scales(int tuning_i) {
  if (tuning_i < 0) return true;
  const auto& t = tuning(tuning_i);
  return t.size() >= 12 && std::fabs(t.period() - 1200.0f) < 1.0f;
}

// The k-th note of a scale from the root, down as well as up, in steps of the tuning.
inline int scale_note(int scale_i, int tuning_i, int k) {
  if (!takes_scales(tuning_i)) return k;
  const auto& s = scale(scale_i);
  const int per = tuning_i < 0 ? 12 : tuning(tuning_i).size();
  if (scale_i == kChromatic) return k;  // every step the tuning has
  const int oct = k >= 0 ? k / s.n : -((-k + s.n - 1) / s.n), semi = s.semis[static_cast<size_t>(k - oct * s.n)];
  int best = semi;
  if (per != 12) {
    const auto& c = tuning(tuning_i).cents;
    float off = static_cast<float>(semi) * 100.0f;  // step 0: the root itself
    best = 0;
    for (int d = 1; d < per; ++d) if (const float o = std::fabs(c[static_cast<size_t>(d - 1)] - static_cast<float>(semi) * 100.0f); o < off) { off = o; best = d; }
  }
  return best + oct * per;
}

// Which note of the scale is nearest (the lower of two), as k above.
inline int scale_index(int scale_i, int tuning_i, int note) {
  if (scale_i == kChromatic || !takes_scales(tuning_i)) return note;
  const int per = tuning_i < 0 ? 12 : tuning(tuning_i).size(), n = scale(scale_i).n;
  const int oct = note >= 0 ? note / per : -((-note + per - 1) / per);
  int best = oct * n;
  for (int k = oct * n; k <= (oct + 1) * n; ++k)
    if (std::abs(scale_note(scale_i, tuning_i, k) - note) < std::abs(scale_note(scale_i, tuning_i, best) - note)) best = k;
  return best;
}
inline int scale_snap(int scale_i, int tuning_i, int note) { return scale_note(scale_i, tuning_i, scale_index(scale_i, tuning_i, note)); }

// "1 2 3 #4 5 6 7"
inline std::string scale_text(int scale_i) {
  static constexpr const char* kNames[12] = {"1", "b2", "2", "b3", "3", "4", "#4", "5", "b6", "6", "b7", "7"};
  const auto& s = scale(scale_i);
  if (scale_i == kChromatic) return "EVERY NOTE";
  bool fourth = false;
  for (int i = 0; i < s.n; ++i) fourth |= s.semis[static_cast<size_t>(i)] == 5;
  std::string out;
  for (int i = 0; i < s.n; ++i) { const int v = s.semis[static_cast<size_t>(i)]; out += (i ? " " : "") + std::string(v == 6 && fourth ? "b5" : kNames[v]); }
  return out;
}

}  // namespace chisel::dsp
