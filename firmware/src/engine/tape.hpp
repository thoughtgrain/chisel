// TAPE: a loop beside each track's engine.
//
//   PRESS   takes the last bars the engine played and puts them on the track's tape.
//           The steps, GEN and held notes behind them come off the engine, so nothing
//           plays twice, and it's free for the next layer or another sound.
//           How many bars: as many as the steps take, or for playing by hand, from the
//           bar the first note fell in to the one the last did (1, 2, 4 or 8)
//   again   adds a layer on top. LIFT takes the last one off again, steps included.
//   load    a WAV from the card can be the tape too, fitted to whole bars.
//
// The engine's sound is always being kept (Heard, 32 s a track) with the beat each
// moment fell on, so nothing has to be armed and tempo changes don't smear a take.
// The tape goes in where the engine does, before the effects: those stay live.
// It runs with the song, and like tape, a new tempo changes its pitch.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "dsp/device.hpp"

namespace chisel::engine {

inline constexpr int kHeardSeconds = 32;
inline constexpr int kHeardBlocks = static_cast<int>(dsp::kSr) * kHeardSeconds / dsp::kBlock;

// What a track's engine played lately. The audio thread writes; PRESS reads the past.
struct Heard {
  // left uninitialised on purpose: the memory is only touched as it's recorded into
  std::unique_ptr<float[]> l{new float[static_cast<size_t>(kHeardBlocks) * dsp::kBlock]}, r{new float[static_cast<size_t>(kHeardBlocks) * dsp::kBlock]};
  std::unique_ptr<double[]> beat{new double[kHeardBlocks]}, span{new double[kHeardBlocks]};
  std::unique_ptr<float[]> peak{new float[kHeardBlocks]};  // each block's first beat, and how many it covers
  int64_t blocks = 0, first = 0;  // written so far; the oldest that belongs to this stretch of playing
  void add(const float* a, const float* b, double at, double beats) {
    const auto i = static_cast<size_t>(blocks % kHeardBlocks);
    std::copy_n(a, dsp::kBlock, l.get() + i * dsp::kBlock);
    std::copy_n(b, dsp::kBlock, r.get() + i * dsp::kBlock);
    beat[i] = at; span[i] = beats;
    float pk = 0;
    for (int s = 0; s < dsp::kBlock; ++s) pk = std::max(pk, std::max(std::fabs(a[s]), std::fabs(b[s])));
    peak[i] = pk;
    ++blocks;
  }
  double note_first = -1, note_last = -1;  // beats: the first note since forget(), and the last one to begin or be let go
  void note(double at) { if (note_first < 0) note_first = at; note_last = std::max(note_last, at); }
  void forget() { first = blocks; note_first = note_last = -1; }  // the song jumped: what came before doesn't line up
};

struct Tape {
  dsp::SamplePtr audio, was;     // was: before the last press, for LIFT and the crossfade
  double beats = 0, was_beats = 0;
  int layers = 0;
  bool on = true;
  float level = 1.0f;
  int fade = 0;                  // samples left of the crossfade from was to audio
  double at = 0;                 // where it's playing, 0-1, for the screen
  bool empty() const { return !audio || audio->frames() < 2; }
};

inline constexpr int kTapeFade = 256;

// The tape at a beat, by cubic interpolation, wrapping at the loop.
void tape_read(const dsp::Sample& s, double beats, double at, float& l, float& r);

// Bars a loop should have: the shortest of 1, 2, 4 or 8 that a pattern this long fits
// into a whole number of times.
int bars_for(double pattern_beats);
// Bars for a file this long at this tempo: the power of two nearest to its own speed.
int bars_for_file(double seconds, float bpm);

}  // namespace chisel::engine
