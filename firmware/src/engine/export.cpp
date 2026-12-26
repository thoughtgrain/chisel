#include "engine/export.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "engine/disk.hpp"

namespace magpie::files {

using dsp::kBlock;
using dsp::kSr;

SongCopy copy_song(engine::Engine& from) {
  SongCopy c;
  c.e = std::make_unique<engine::Engine>();
  auto& x = *c.e;
  auto g = from.lock();
  const int here = from.playing_scene();
  if (!from.scene_stored(here)) from.store_scene(here);
  else from.keep_scene();
  auto parts = from.song;
  if (parts.empty()) {  // no song: this scene, for as long as its longest track
    double beats = 1;
    for (int t = 0; t < engine::kTracks; ++t) {
      const auto& tr = from.track(t);
      if (from.has_steps(tr) || tr.gen.on()) beats = std::max(beats, static_cast<double>(tr.pattern.length) * static_cast<double>(tr.pattern.step_beats()));
      if (!tr.tape.empty()) beats = std::max(beats, tr.tape.beats);
    }
    parts = {{here, std::max(1, static_cast<int>(std::ceil(beats / 4 - 1e-6)))}};
    c.one_scene = true;
  }
  std::array<bool, engine::kScenes> used{};
  for (const auto& p : parts) used[static_cast<size_t>(p.scene)] = true;
  for (int i = 0; i < engine::kScenes; ++i) {
    x.scene(i) = engine::Scene{};
    if (!used[static_cast<size_t>(i)] || !from.scene_stored(i)) continue;
    auto& to = x.scene(i);
    to = from.scene(i);
    for (auto& s : to.steps) if (s) s = std::make_shared<engine::Pattern>(*s);
    for (auto& ds : to.devices) {
      ds.reserve(static_cast<size_t>(params::kLaneMax) + 1);
    }
  }
  for (int i = 0; i < engine::kScenes; ++i) if (!used[static_cast<size_t>(i)]) { x.set_playing_scene(i); break; }  // coming from nowhere, so the first scene is a change
  for (int t = 0; t < engine::kTracks; ++t) { x.track(t).scale = from.track(t).scale; x.track(t).rec_from = from.track(t).rec_from; }
  { auto pads = engine::Engine::make_pads(from.pad_set()); x.swap_pads(pads); }
  x.macros() = from.macros();
  x.key_root = from.key_root;
  x.set_bpm(from.bpm());
  x.main_db = from.main_db; x.main_comp = from.main_comp; x.main_limit = from.main_limit; x.main_tone = from.main_tone;  // not MAIN VOLUME: that's how loud the room is
  x.song = std::move(parts);
  x.song_on = true;
  for (const auto& p : x.song) c.beats += p.bars * 4.0;
  return c;
}

int export_song(SongCopy song, const std::string& base, Stems stems, std::atomic<float>* done, const std::atomic<bool>* stop, std::string* error) {
  auto& x = *song.e;
  std::array<std::shared_ptr<DiskRecorder>, 1 + engine::kTracks> out;
  std::array<float, 1 + engine::kTracks> peak{};
  auto give_up = [&](const std::string& why) {
    for (auto& f : out) if (f) { f->finish(nullptr); std::remove(f->path().c_str()); }
    if (error) *error = why;
    return -1;
  };
  for (size_t k = 0; k < out.size(); ++k) {
    if (k && stems == Stems::None) break;
    std::string why;
    out[k] = DiskRecorder::open(k ? base + "-TRACK" + std::to_string(k) + ".wav" : base + ".wav", &why, k > 0);
    if (!out[k]) return give_up(why);
  }
  for (const auto& p : x.song)  // long files read from the card get a reader of their own: this one's place isn't the other's
    for (auto& ds : x.scene(p.scene).devices) for (auto& d : ds) {
      std::string why;
      if (auto own = d.disk ? DiskStream::open(d.disk->path(), &why) : nullptr) { own->wait_for_card(true); d.disk = own; }
    }
  { auto g = x.lock(); x.make_stems = stems != Stems::None; x.stems_mixed = stems == Stems::Mixed; x.stock(); x.play(); }
  std::array<float, kBlock> l{}, r{};
  size_t quiet = 0, tail = 0;
  for (size_t n = 0;; ++n) {
    if (stop && stop->load()) return give_up("STOPPED");
    for (const auto& f : out) while (f && !f->room(kBlock) && !f->failed()) std::this_thread::sleep_for(std::chrono::milliseconds(2));  // the card is slower than this is
    for (const auto& f : out) if (f && f->failed()) return give_up("THE CARD IS FULL");
    x.render(l.data(), r.data(), nullptr, nullptr, kBlock);
    float loudest = 0;
    auto put = [&](size_t k, const float* a, const float* b) {
      for (size_t s = 0; s < kBlock; ++s) peak[k] = std::max(peak[k], std::max(std::fabs(a[s]), std::fabs(b[s])));
      out[k]->push(a, b, kBlock);
    };
    for (size_t s = 0; s < kBlock; ++s) loudest = std::max(loudest, std::max(std::fabs(l[s]), std::fabs(r[s])));
    put(0, l.data(), r.data());
    for (size_t t = 0; x.make_stems && t < engine::kTracks; ++t) put(t + 1, x.stem_l[t].data(), x.stem_r[t].data());
    if (n % 32 == 0) {  // what the app's own thread does for the engine that's playing
      { auto g = x.lock(); (void)x.sweep(); }
      int t = 0; std::string id;
      if (x.stale_spare(&t, &id)) { auto g = x.lock(); (void)x.freshen(t, dsp::make_device(id)); }
      if (done && x.playing()) done->store(static_cast<float>(std::clamp(x.beat() / std::max(1.0, song.beats), 0.0, 1.0)));
    }
    if (x.playing()) continue;
    if (done) done->store(1);
    quiet = loudest < 0.0003f ? quiet + kBlock : 0;  // the echoes finish: half a second of nothing, or ten seconds
    tail += kBlock;
    if (quiet > static_cast<size_t>(kSr / 2) || tail > static_cast<size_t>(kSr * 10)) break;
  }
  int n = 0;
  for (size_t k = 0; k < out.size(); ++k) {
    if (!out[k]) continue;
    const bool ok = out[k]->finish(error);
    if (k == 0 && !ok) return give_up("THE CARD IS FULL");
    if (k == 0) continue;
    if (ok && peak[k] > 0.0005f) ++n; else std::remove(out[k]->path().c_str());  // a track that never made a sound has no stem
  }
  return n;
}

}  // namespace magpie::files
