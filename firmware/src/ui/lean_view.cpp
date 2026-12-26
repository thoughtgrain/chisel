// LEAN: how hard I lean on the pads, moving other things on the track.
//
//   FILTER  ECHO   REVERB      how far leaning opens the filter, and how much echo and reverb
//   DRIVE   GRAINS TO (next)   it lets in. Left of the middle, leaning takes them away.
//
// Turning one up switches its effect on, silent until I lean. Anything else is reached the way
// every modulator is: LEAN is the fifth, after △ □ ⬡ ○, in EFFECTS and in MIX. Its own settings
// there are what counts (PRESS, HOLD or EITHER), TIME, AMOUNT, CURVE and SMOOTH.
#include <algorithm>
#include <cmath>

#include "ui/app.hpp"

namespace magpie {

namespace {
constexpr const char* kNames[] = {"FILTER", "ECHO", "REVERB", "DRIVE", "GRAINS"};
constexpr const char* kGlyphs[] = {"△", "□", "⬡", "○"};
constexpr const char* kMixNames[] = {"LEVEL", "PAN", "FILTER"};
std::string signed_pct(float v) { const int n = static_cast<int>(std::lround(v * 100)); return (n > 0 ? "+" : "") + std::to_string(n); }
}  // namespace

bool App::has_lean_page(const dsp::Device* d) const { return view_ == View::Sound && d && d == e_.track(t_).source() && d->id() != "empty"; }
bool App::on_lean(const dsp::Device* d) const {
  return has_lean_page(d) && std::min(page(d), dev_pages(d) - 1) == dev_pages(d) - 1 - (d->has_touch() ? 1 : 0) - (has_second_page(d) ? 1 : 0);
}

std::vector<screen::Cell> App::lean_cells() const {
  std::vector<screen::Cell> c;
  const int to = (t_ + 1) % engine::kTracks;
  for (int k = 0; k < engine::kLeanTargets; ++k) {
    const float a = e_.track(t_).lean[static_cast<size_t>(k)];
    const std::string v = a == 0 ? "—" : signed_pct(a);
    c.push_back({k == engine::kLeanSend ? std::string("TO ") + kGlyphs[to] + std::to_string(to + 1) : kNames[k], v, a * 0.5f + 0.5f});
  }
  return c;
}

void App::lean_knob(int k, float pos01) {
  auto& tr = e_.track(t_);
  const float a = pos01 * 2 - 1, was = tr.lean[static_cast<size_t>(k)];
  if (edit_target_ != &tr.lean) {
    edit_target_ = &tr.lean;
    Edit u;
    u.t = t_;
    u.sound = std::make_shared<engine::SceneSound>(e_.sound_of(t_));
    u.sends = tr.mix.send;
    undo_.push_back(std::move(u));
    if (undo_.size() > 64) undo_.erase(undo_.begin());
    redo_.clear();
  }
  if (!e_.set_lean(t_, k, a)) { say((e_.has_room(t_) ? "NOT ENOUGH DSP FOR " : "THREE EFFECTS ALREADY · NO ROOM FOR ") + std::string(kNames[k])); return; }
  const float now = tr.lean[static_cast<size_t>(k)];
  if (was == 0 && now != 0) {
    static constexpr const char* kIn[] = {"OPENS THE FILTER", "SENDS TO THE ECHO", "SENDS TO THE REVERB", "ADDS DRIVE", "ADDS GRAINS", ""};
    static constexpr const char* kOut[] = {"CLOSES THE FILTER", "HOLDS BACK THE ECHO", "HOLDS BACK THE REVERB", "TAKES THE DRIVE AWAY", "TAKES THE GRAINS AWAY", ""};
    const std::string next = std::to_string((t_ + 1) % engine::kTracks + 1);
    say("LEANING " + (k == engine::kLeanSend ? (now > 0 ? "SENDS TO TRACK " : "TAKES IT FROM TRACK ") + next : std::string(now > 0 ? kIn[k] : kOut[k])), 1200);
  }
}

// "ECHO TIME +40", "TRACK LEVEL -20": a modulator's target in words. Empty: nothing there.
std::string App::target_text(const engine::ModTarget& tg) const {
  const auto& tr = e_.track(t_);
  if (tg.param < 0) return "";
  if (tg.pos == engine::kMixPos) {
    if (tg.param < engine::kMixSend) return "TRACK " + std::string(kMixNames[tg.param]) + " " + signed_pct(tg.amount);
    const int to = std::min(tg.param - engine::kMixSend, engine::kTracks - 1);
    return std::string("TO ") + kGlyphs[to] + std::to_string(to + 1) + " " + signed_pct(tg.amount);
  }
  if (tg.pos < 0 || tg.pos >= static_cast<int>(tr.lane.size())) return "";
  const auto* d = tr.lane[static_cast<size_t>(tg.pos)].get();
  return (tg.pos == 0 ? std::string("SOUND") : std::string(d->spec().name).substr(0, 6)) + " " + d->label(tg.param) + " " + signed_pct(tg.amount);
}

// The curve from the finger to the setting, where it is now, and what it moves.
void App::lean_picture(screen::Model& m) {
  const auto& tr = e_.track(t_);
  const auto& md = tr.mods[engine::kLeanMod];
  m.vis = screen::Model::Vis::Mod;
  m.index = engine::Modulator::Lean;
  m.items.clear();
  for (size_t i = 0; i < m.dv.a.size(); ++i) {
    const float x = static_cast<float>(i) / 63;
    m.dv.a[i] = (md.curve == 0 ? std::sqrt(x) : md.curve == 2 ? x * x : x) * md.depth;
  }
  m.vals[0] = tr.lean_now;
  const auto cells = lean_cells();
  for (int k = 0; k < engine::kLeanTargets; ++k) if (tr.lean[static_cast<size_t>(k)] != 0) m.items.push_back(k == engine::kLeanFilter ? (tr.lean[0] > 0 ? "FILTER OPENS " : "FILTER SHUTS ") + std::to_string(static_cast<int>(std::lround(std::fabs(tr.lean[0]) * 100))) : cells[static_cast<size_t>(k)].label + " " + cells[static_cast<size_t>(k)].value);
  for (const auto& tg : md.targets) if (auto s = target_text(tg); !s.empty()) m.items.push_back(s);
  if (m.items.empty()) m.items = {"NOTHING YET.", "TURN A KNOB, THEN", "LEAN ON A PAD."};
}

void App::open_lean() {
  { auto g = e_.lock(); if (e_.track(t_).source()->id() == "empty") { say("LEAN: PICK A SOUND FIRST"); return; } }
  if (view_ != View::Sound) set_view(View::Sound);
  auto g = e_.lock();
  panel_ = Panel::None;
  auto* d = dev();
  page_[page_key(d)] = dev_pages(d) - 1 - (d->has_touch() ? 1 : 0) - (has_second_page(d) ? 1 : 0);
  for (auto& k : knob_) k = Pickup{};
}

void App::map_mix(int k, float delta) {
  if (mix_page_ > 0 || k < 0 || k > 5) { say("MAP: THE TRACK'S PAGE, NOT MAIN'S"); return; }
  static constexpr int kTo[] = {engine::kMixLevel, engine::kMixPan, engine::kMixFilter};
  const int param = k < 3 ? kTo[k] : engine::kMixSend + (t_ + 1 + (k - 3)) % engine::kTracks;
  auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
  engine::ModTarget* to = nullptr;
  for (auto& tg : m.targets) if (tg.pos == engine::kMixPos && tg.param == param) to = &tg;
  if (!to) for (auto& tg : m.targets) if (tg.pos < 0) { to = &tg; tg = {engine::kMixPos, param, 0}; break; }
  if (!to) { say("8 TARGETS ALREADY"); return; }
  to->amount = std::clamp(to->amount + delta * 2.0f, -1.0f, 1.0f);
  say((mod_sel_ == engine::kLeanMod ? std::string("LEAN") : std::string("MOD ") + kGlyphs[mod_sel_]) + " → " + target_text(*to), 900);
}

}  // namespace magpie
