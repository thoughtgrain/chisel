// Turning what a track plays into samples (engine/bounce.hpp does the work).
//
//   MENU, SOUND TO FILE     this track's sound and its effects become a synth from a file, made
//                           on another thread while everything goes on playing
//   MENU, TAPE TO KIT       or RECORD, SHIFT + B3: the loop on this track's tape is cut at its hits,
//                           the pieces go on STRIKE's drums, and its steps play the loop with them
#include <cstdio>

#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "engine/bounce.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"

namespace magpie {

void App::sound_to_file() {
#if defined(__wasm__)
  say("SOUND TO FILE NEEDS THE CARD: IT'S ON THE UNIT", 2000);
#else
  if (bouncing_.joinable()) { bounce_stop_ = true; say("STOPPED", 900); return; }
  if (working()) return;
  auto g = e_.lock();
  const auto* s = e_.track(t_).source();
  if (!s || s->id() == "empty") { say("NO SOUND HERE YET · B3 PICKS ONE"); return; }
  if (s->id() == "strike") { say("DRUMS: PRESS THEM TO TAPE, THEN TAPE TO KIT", 2200); return; }
  if (!engine::Engine::sequenced(s) || s->id() == "stretch" || s->slices()) { say(std::string(s->spec().name) + " IS A FILE ALREADY", 1600); return; }
  bounce_from_ = s->spec().name;
  std::string stem(s->id());
  stem = stem.substr(0, std::min<size_t>(7, stem.find('.')));
  for (char& c : stem) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  bounce_name_ = files::free_name(files::modules_dir(), stem + "-", ".syn");
  bounce_name_.resize(bounce_name_.rfind('.'));
  auto sound = e_.sound_of(t_);
  const float bpm = e_.bpm();
  g.unlock();
  bounce_done_ = 0; bounce_told_ = -1; bounce_over_ = false; bounce_stop_ = false; bounce_error_.clear();
  bouncing_ = std::thread([this, sound = std::move(sound), bpm, name = bounce_name_, from = bounce_from_]() mutable {
    dsp::enable_flush_to_zero();
    engine::Bounced b;
    std::string err;
    if (!engine::bounce(std::move(sound), bpm, &b, &bounce_done_, &bounce_stop_)) err = bounce_stop_ ? "STOPPED" : "IT MADE NO SOUND";
    else {
      const std::string dir = files::samples_dir() + "/SOUNDS";
      if (!files::save_text(dir + "/what-this-is.txt", "Recordings made with SOUND TO FILE. The files in MAGPIE/modules with the same names play them.\n")) err = "CAN'T WRITE TO THE CARD";
      else if (!files::save_wav(dir + "/" + name + ".wav", b.audio.l, b.audio.r, &err)) {}
      else if (!files::save_text(files::modules_dir() + "/" + name + ".syn", engine::bounced_file(name, from, "SOUNDS/" + name + ".wav", b.seconds))) err = "CAN'T WRITE TO THE CARD";
    }
    bounce_error_ = err;
    bounce_over_ = true;
  });
#endif
}

void App::bounce_tick() {
  if (!bouncing_.joinable()) return;
  if (!bounce_over_) {
    if (const int k = bounce_done_.load(); k != bounce_told_) { bounce_told_ = k; say("RECORDING " + bounce_from_ + " · NOTE " + std::to_string(std::min(k + 1, engine::kBounceNotes)) + " OF " + std::to_string(engine::kBounceNotes), 4000); }
    return;
  }
  bouncing_.join();
  bouncing_ = {};
  if (!bounce_error_.empty()) { say("NOT SAVED: " + bounce_error_, 2500); return; }
  scan_modules();
  say("SAVED AS " + bounce_name_ + " · IT'S WITH THE ENGINES, AT THE END", 3500);
}

// A synth or effect that brings its own sample: the file's read here, a tick after it was chosen.
void App::bring_samples() {
  for (int t = 0; t < engine::kTracks; ++t) {  // an engine that cuts samples: this one's listened to here, away from the audio
    dsp::SamplePtr s;
    { auto g = e_.lock(); if (auto* d = e_.track(t).source()) s = d->wants_cuts(); }
    if (s) { s->cuts.put(dsp::find_cuts(*s)); return; }
  }
  for (int t = 0; t < engine::kTracks; ++t) {
    auto g = e_.lock();
    auto& lane = e_.track(t).lane;
    for (size_t p = 0; p < lane.size(); ++p) {
      const auto b = lane[p]->bundle();
      for (int k = 0; k < lane[p]->slots(); ++k) {
        const std::string from = lane[p]->slot_from(k);
        if (from.empty() || missing_.count(from) || (b && static_cast<size_t>(k) < b->size() && (*b)[static_cast<size_t>(k)] && (*b)[static_cast<size_t>(k)]->path != "(init)")) continue;
        const size_t used = files::memory_in_use(e_);
        const std::string id(lane[p]->id());
        g.unlock();
        auto got = files::prepare_sample(files::samples_dir() + "/" + from, false, files::kMemoryBudget > used ? files::kMemoryBudget - used : 0, 0);
        g.lock();
        if (!got.sample) { missing_.insert(from); say("CAN'T FIND " + from.substr(from.rfind('/') + 1) + " IN MAGPIE/SAMPLES", 3000); return; }
        auto& now = e_.track(t).lane;
        if (p < now.size() && now[p]->id() == id && k < now[p]->slots()) now[p]->put_slot(k, got.sample);
        return;  // one a tick
      }
    }
  }
}

void App::tape_to_kit() {
  auto g = e_.lock();
  const int t = t_;
  const auto audio = e_.track(t).tape.audio;
  const double beats = e_.track(t).tape.beats;
  if (e_.track(t).tape.empty()) { say("NO TAPE TO CUT · PRESS SOMETHING, OR LOAD A LOOP WITH SAMPLE SELECT, TO: TAPE", 2800); return; }
  g.unlock();
  const auto cut = engine::cut_loop(*audio);
  if (cut.pieces == 0) { say("FOUND NO HITS ON THE TAPE", 1800); return; }
  g.lock();
  auto& tr = e_.track(t);
  keep_track("TAPE TO KIT");
  let_go_of_step();
  for (int& n : held_notes_) if (n != -9999) { e_.note_off(t, n); n = -9999; }
  if (tr.second()) e_.set_second(t, "");
  if (tr.source()->id() != "strike" && !e_.replace(t, 0, "strike")) { undo_.pop_back(); say("NOT ENOUGH DSP FOR STRIKE"); return; }
  auto* kit = static_cast<dsp::Strike*>(tr.source());
  auto b = std::make_shared<dsp::Bundle>(cut.drums.begin(), cut.drums.end());
  kit->kill();
  kit->set_bundle(b);
  for (int k = 0; k < 8; ++k) if (cut.drums[static_cast<size_t>(k)]) kit->fit(k);
  for (const char* k : {"DRIVE", "COMP"}) kit->set(params::param_index(kit->spec(), k), 0);  // it had all that when it was pressed
  engine::write_hits(cut, beats, &tr.pattern);
  tr.gen = engine::Gen{};
  tr.arp.on = false; tr.arp.clear();
  e_.clear_tape(t); undo_.back().tape = true;
  pos_ = 0; gen_page_ = false; chop_ = levels_ = false;
  for (int k = 0; k < 8; ++k) if (cut.drums[static_cast<size_t>(k)]) { kit->select(k); strike_row_ = k; break; }
  for (auto& k : knob_) k = Pickup{};
  if (view_ != View::Sound) { g.unlock(); set_view(View::Sound); g.lock(); }  // where the pads play it
  say(std::to_string(cut.hits.size()) + " HITS, " + std::to_string(cut.pieces) + (cut.pieces == 1 ? " DRUM" : " DRUMS") + " · THE STEPS PLAY THEM · SHIFT + − UNDOES", 3200);
}

// MENU, SLICES TO STEPS: the loop as steps, a piece each, where it was hit. Then the song's tempo can
// be anything, and every piece can be moved.
void App::slices_to_steps() {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  auto* s = dynamic_cast<dsp::Slicing*>(tr.source());
  if (!s || (s->id() != "slicer" && s->id() != "crumbs") || !s->sample()) { say("SLICES TO STEPS: SLICER AND CRUMBS", 1800); return; }
  s->look();
  const size_t frames = s->sample()->frames();
  const int bars = dsp::loop_bars(frames, e_.bpm()), steps = std::min(engine::kSteps, bars * 16);
  keep_track("SLICES TO STEPS");
  let_go_of_step();
  engine::Pattern p;
  p.length = steps;
  int n = 0;
  for (int k = 0; k < s->slices(); ++k) {
    const double at = s->piece(k).from / static_cast<double>(frames) * bars * 16;
    const int q = static_cast<int>(std::lround(at)), off = std::clamp(static_cast<int>(std::lround((at - q) * 24)), -12, 12);
    if (q >= steps) continue;
    for (auto& row : p.rows) {  // two on one step: one above the other
      auto& st = row[static_cast<size_t>(q)];
      if (st.on) continue;
      st = engine::Step{};
      st.on = true; st.note = k; st.vel = 1; st.micro = std::abs(off) <= 1 ? 0 : off;
      ++n;
      break;
    }
  }
  tr.pattern = p;
  tr.gen = engine::Gen{};
  say(std::to_string(n) + " PIECES IN " + std::to_string(bars) + (bars == 1 ? " BAR" : " BARS") + " · PLAY IS THE LOOP, AT ANY TEMPO · SHIFT + − UNDOES", 3200);
}

}  // namespace magpie
