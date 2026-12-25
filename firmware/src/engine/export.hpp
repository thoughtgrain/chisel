// EXPORT: the whole song to WAV files without playing it. A copy of the song goes on an engine of
// its own, which runs as fast as the processor lets it on another thread, so there's nothing to
// hear, nothing to wait through, and whatever's on the pads can carry on.
#pragma once
#include <atomic>
#include <memory>
#include <string>

#include "engine/engine.hpp"

namespace magpie::files {

struct SongCopy {
  std::unique_ptr<engine::Engine> e;
  double beats = 0;       // how long it is
  bool one_scene = false;  // there was no song: it's the scene that's playing, once round
};
// With from not locked, and its recordings settled. Everything that plays is shared (samples never
// change); everything that's written to is copied, so neither engine can disturb the other.
SongCopy copy_song(engine::Engine& from);

// Mixed: with the mix's own OTT, EQ, compressor and limiter, so they add up to the mix as they are.
// Plain: without, for doing those again on a computer.
enum class Stems { None, Mixed, Plain };
// base: the files' path without its end. Writes base.wav, and base-TRACK1.wav to 4 with stems, the
// same as recording the song does. done goes from 0 to 1. Returns how many stems, or -1 with the
// reason, and no files left behind.
int export_song(SongCopy song, const std::string& base, Stems stems, std::atomic<float>* done, const std::atomic<bool>* stop, std::string* error);

}  // namespace magpie::files
