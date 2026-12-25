// Two ways of turning what a track plays into samples.
//
//   SOUND TO FILE   plays a track's sound, effects and all, at eleven pitches on an engine of its
//                   own, records them end to end in one WAV, and writes a .syn that plays it. A
//                   sound that costs 30% of the DSP becomes one that costs about 5%.
//   TAPE TO KIT     cuts a loop at its hits, puts the ones that sound alike together, and says
//                   which of STRIKE's drums each belongs on and when it was hit.
//
// Neither touches the engine that's playing, so both can run on another thread.
#pragma once
#include <array>
#include <atomic>
#include <string>
#include <vector>

#include "engine/engine.hpp"

namespace magpie::engine {

inline constexpr int kBounceNotes = 11, kBounceEvery = 6, kBounceLowest = -24;  // every 6 semitones, from two octaves under pad 1

struct Bounced {
  dsp::Sample audio;      // the notes one after another, each as long as the next
  double seconds = 0;     // how long each one is
};
// With tuned engines set to twelve equal steps from C first, since the .syn has a TUNING and a ROOT
// of its own. done counts the notes as they're finished; stop gives up.
bool bounce(SceneSound sound, float bpm, Bounced* out, std::atomic<int>* done = nullptr, const std::atomic<bool>* stop = nullptr);
// The file that plays it. sample: where the WAV is, under MAGPIE/samples.
std::string bounced_file(const std::string& name, const std::string& from, const std::string& sample, double seconds);

struct Hit { double at = 0; float loud = 0; int drum = 0; };  // at: 0-1 round the loop
struct Cut {
  std::array<dsp::SamplePtr, 8> drums;  // by STRIKE's drum; null: nothing for it
  std::vector<Hit> hits;
  int pieces = 0;
};
Cut cut_loop(const dsp::Sample& loop);
// Its hits as steps, at the tempo's own sixteenths, with how far each was off as NUDGE.
void write_hits(const Cut& c, double beats, Pattern* p);

}  // namespace magpie::engine
