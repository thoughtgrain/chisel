// TAPE on the RECORD screen, and TOUCH's way in.
//
//   LOOP on RECORD                the last bars this track played go onto its tape, and I'm back at the pads
//   B3 PRESS on RECORD            the same, and it stays here
//   B2 LIFT                       the last layer comes off, its steps go back
//   ERASE + B2                    wipes the tape
//   SHIFT + B3 TO KIT             cuts it at its hits, onto STRIKE's drums (bounce_view.cpp)
//   BROWSE, B2 TO: TAPE / DISC    a file as the loop, or played from the card
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "engine/disk.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"

namespace magpie {

namespace {
std::string bars_text(double beats) {
  const int b = static_cast<int>(std::lround(beats / 4));
  return std::to_string(b) + (b == 1 ? " BAR" : " BARS");
}
}  // namespace

void App::press_tape(bool back_to_sound) {
  engine::Engine::Pressing p;
  auto g = e_.lock();
  const int t = t_;
  auto* s = e_.track(t).source();
  if (s && s->recording()) { say("STOP THE TAKE FIRST"); return; }
  const size_t need = static_cast<size_t>(e_.press_beats(t) * 60.0 / static_cast<double>(e_.bpm()) * dsp::kSr) * 8;
  if (files::memory_in_use(e_) + need > files::kMemoryBudget) { say("NOT ENOUGH MEMORY TO PRESS"); return; }
  if (!e_.press_take(t, p)) { say("NOTHING TO PRESS YET · PRESS PLAY AND PLAY SOMETHING", 1800); return; }
  g.unlock();  // building the loop takes a few milliseconds; the music goes on meanwhile
  const bool made = engine::Engine::press_make(p);
  g.lock();
  if (!made) { say("NOTHING TO PRESS · THIS TRACK'S ENGINE WAS SILENT", 1800); return; }
  e_.press_done(p);
  edit_target_ = nullptr;
  Edit u;
  u.t = t; u.lift = true;
  undo_.push_back(std::move(u));
  redo_.clear();
  held_notes_.fill(-9999);
  const int layers = e_.track(t).tape.layers;
  g.unlock();
  if (back_to_sound) set_view(View::Sound);
  const std::string what = "PRESSED " + bars_text(p.beats) + (layers > 1 ? " · LAYER " + std::to_string(layers) : "");
  if (view_ == View::Record) say(what + " · THE STEPS ARE ON THE TAPE NOW · B2 LIFT BRINGS THEM BACK", 2600);
  else say(what + " · PLAY OVER IT · LOOP SHOWS THE TAPE", 2600);
}

void App::lift_tape() {
  auto g = e_.lock();
  bool steps = false;
  if (e_.track(t_).tape.empty() && e_.track(t_).tape.was) {  // wiped a moment ago: bring it back
    auto& tp = e_.track(t_).tape;
    tp.audio.swap(tp.was); std::swap(tp.beats, tp.was_beats);
    tp.layers = 1; tp.fade = engine::kTapeFade;
    say("THE TAPE IS BACK");
    return;
  }
  if (!e_.lift(t_, &steps)) { say("THE TAPE IS EMPTY"); return; }
  say(steps ? "LIFTED · ITS STEPS ARE BACK" : "LIFTED THE LAST LAYER", 1200);
}

// BROWSE with TO: TAPE or DISC.
void App::load_to(const std::string& path) {
  const std::string name = path.substr(path.rfind('/') + 1);
  const int t = t_;
  if (load_to_ == 2) {
    std::string err;
    auto disk = files::DiskStream::open(path, &err);
    auto g = e_.lock();
    if (!disk) { say("LOAD FAILED: " + err, 2500); return; }
    if (e_.track(t).source()->id() != "stream" && !e_.replace(t, 0, "stream")) { say("NOT ENOUGH DSP FOR STREAM"); return; }
    e_.track(t).source()->set_disk(disk);
    say("DISC · " + name + " PLAYS FROM THE CARD", 1800);
    return;
  }
  size_t used;
  float bpm;
  { auto g = e_.lock(); used = files::memory_in_use(e_); bpm = e_.bpm(); }
  auto got = files::prepare_sample(path, false, files::kMemoryBudget > used ? files::kMemoryBudget - used : 0, 0);
  auto g = e_.lock();
  if (!got.sample) { say("LOAD FAILED: " + got.error, 2500); return; }
  const double secs = static_cast<double>(got.sample->frames()) / dsp::kSr;
  const int bars = engine::bars_for_file(secs, bpm);
  e_.load_tape(t, got.sample, bars);
  const double st = 12.0 * std::log2(secs / (bars * 240.0 / static_cast<double>(bpm)));  // like tape: fitting it changes the pitch
  char b[80];
  std::snprintf(b, sizeof b, "TAPE · %s · %d BAR%s%s", name.c_str(), bars, bars == 1 ? "" : "S", std::fabs(st) < 0.05 ? "" : (st > 0 ? " · PITCH +" : " · PITCH "));
  std::string m = b;
  if (std::fabs(st) >= 0.05) { std::snprintf(b, sizeof b, "%.1f", st); m += b; }
  say(m, 2000);
}

void App::open_touch() {
  { auto g = e_.lock(); auto* s = e_.track(t_).source(); if (!s || !s->has_touch()) { say("TOUCH: STRIKE, LATTICE, WAVETABLE, SWARM"); return; } }
  if (view_ != View::Sound) set_view(View::Sound);
  auto g = e_.lock();
  panel_ = Panel::None;
  auto* d = dev();
  page_[page_key(d)] = dev_pages(d) - 1;
  for (auto& k : knob_) k = Pickup{};
}

void App::tape_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  const auto& tp = tr.tape;
  auto* s = tr.source();
  m.view = "RECORD";
  m.device = "TRACK " + std::to_string(t_ + 1) + (s ? " · " + std::string(s->spec().name) : "");
  m.b = {tr.mix.monitor ? "MONITOR ON" : "MONITOR", tp.empty() && !tp.was ? "—" : "LIFT", shift() && !tp.empty() ? "TO KIT" : "PRESS"};
  m.b_on = tr.mix.monitor ? 0 : -1;
  const auto bars = bars_text(e_.press_beats(t_));
  if (tp.empty()) {
    m.vis = screen::Model::Vis::Text;
    m.visual_big = s && s->recording() ? "RECORDING" : "THE TAPE IS EMPTY";
    m.visual_lines = {"PRESS turns what this track just played", "into a loop, and frees it for a new sound:", "the last " + std::to_string(static_cast<int>(std::lround(e_.press_beats(t_) / 4))) + " bars become this track's loop."};
  } else {
    if (wave_of_ != tp.audio.get()) {  // the peaks, once per tape
      wave_of_ = tp.audio.get();
      const auto& a = *tp.audio;
      const size_t bin = std::max<size_t>(1, a.frames() / wave_.size()), hop = std::max<size_t>(1, bin / 64);
      for (size_t i = 0; i < wave_.size(); ++i) {
        float pk = 0;
        for (size_t k = i * bin; k < std::min(a.frames(), (i + 1) * bin); k += hop) pk = std::max(pk, std::max(std::fabs(a.l[k]), std::fabs(a.r[k])));
        wave_[i] = pk;
      }
    }
    m.vis = screen::Model::Vis::Tape;
    m.dv.wave = wave_;
    m.dv.mark[0] = static_cast<float>(tp.at);
    m.index = static_cast<int>(std::lround(tp.beats / 4));
    m.visual_big = "TAPE · " + bars_text(tp.beats) + " · " + std::to_string(tp.layers) + (tp.layers == 1 ? " LAYER" : " LAYERS");
  }
  const int lv = static_cast<int>(std::lround(tp.level * 100));
  const int bi = e_.press_bars == 0 ? 0 : e_.press_bars == 1 ? 1 : e_.press_bars == 2 ? 2 : e_.press_bars == 4 ? 3 : 4;
  fill_six(m, {screen::Cell{"FROM", engine::rec_from_name(rec_src_), (static_cast<float>(rec_src_) + 0.5f) / 6},
               screen::Cell{"BARS", e_.press_bars == 0 ? "AUTO " + bars.substr(0, bars.find(' ')) : bars.substr(0, bars.find(' ')), (static_cast<float>(bi) + 0.5f) / 5},
               screen::Cell{"TAPE", lv == 0 ? "OFF" : std::to_string(lv), tp.level}}, 0);
  m.acts_wide = "B3 PRESS · PUSH OR PADS 1-4: RECORD " + engine::rec_from_name(rec_src_);
}

}  // namespace magpie
