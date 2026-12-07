// The GEN page in STEP view (B2): six knob rows, K1-K3 + ENCODER, −/+ between them.
// Hold a step and turn a knob here to lock a GEN setting on that step.
//
//   1 MODE    STEPS    PULSES   ROTATE
//   2 ROOT    CHORD    HARMONY  VOICING
//   3 STYLE   MELODY   PHRASE   RANGE
//   4 REPEATS TIME     OFFSET   PACE
//   5 VELO    ACCENT   SUSTAIN  TIMING
//   6 CHANCE  RANDOM   MUTATE   LOOP
//
// B1 steps MODE through OFF, JOIN, REPLACE, AND, XOR, MASK. B3 is NEW: a new seed,
// so the same rules make a different sequence. SHIFT + B3 is PRINT: the pass that's
// playing becomes plain steps and GEN turns off (SHIFT + − undoes it).
#include <algorithm>
#include <cmath>
#include <string>

#include "core/params.hpp"
#include "ui/app.hpp"

namespace chisel {

namespace {
screen::Cell cell(std::string label, std::string value, float bar = -1) { return {std::move(label), std::move(value), bar}; }
}  // namespace

std::string App::gen_text(int i, int value) const {
  auto sign = [](int x) { return std::string(x > 0 ? "+" : "") + std::to_string(x); };
  switch (i) {
    case 0: return value == engine::kGenReplace ? "REPL" : engine::kGenModes[std::clamp(value, 0, 5)];  // the full name is on B1
    case 2: return value == 0 ? "NONE" : std::to_string(value);
    case 4: case 11: case 14: return sign(value);
    case 5: return engine::kChordShapes[std::clamp(value, 0, engine::kChordShapeCount - 1)].name;
    case 6: return engine::kGenHarmony[std::clamp(value, 0, 7)];
    case 8: return engine::kGenStyles[std::clamp(value, 0, 4)];
    case 10: return engine::kGenPhrases[std::clamp(value, 0, 7)];
    case 13: return engine::kGenTimes[std::clamp(value, 0, 5)];
    case 15: return sign(value);
    case 23: return engine::kGenLoops[std::clamp(value, 0, 5)] ? std::to_string(engine::kGenLoops[value]) + " CYC" : "OFF";
    case 9: case 16: case 17: case 19: case 20: case 21: case 22: return std::to_string(value) + "%";
    case 18: return std::to_string(value) + "%";
    default: return std::to_string(value);
  }
}

void App::gen_knob(int col, float pos01, float delta) {
  auto& tr = e_.track(t_);
  const int i = gen_row_ * 4 + col;
  if (i < 0 || i >= engine::kGenParams) return;
  if (held_step_ >= 0) {  // a GEN lock on the held step
    auto& pat = tr.pattern;
    if (erase_) { pat.clear_lock(held_step_, engine::kGenPos, i, -1); held_edited_ = true; say(std::string(engine::kGenSpec[i].name) + " UNLOCKED"); return; }
    const auto* l = pat.find_lock(held_step_, engine::kGenPos, i, -1);
    const float cur = l ? l->value : engine::Gen::to01(i, tr.gen.v[static_cast<size_t>(i)]);
    const float nv = std::clamp(cur + delta, 0.0f, 1.0f);
    if (!pat.set_lock(held_step_, engine::kGenPos, i, -1, nv)) { say("8 LOCKS ON THIS STEP"); return; }
    held_edited_ = true;
    say("STEP " + std::to_string(held_step_ + 1) + " · " + engine::kGenSpec[i].name + " " + gen_text(i, engine::Gen::from01(i, nv)), 900);
    return;
  }
  tr.gen.v[static_cast<size_t>(i)] = engine::Gen::from01(i, pos01);
  if (i == 1 || i == 2) tr.gen.v[2] = std::min(tr.gen.v[2], tr.gen.v[1]);  // PULSES never more than STEPS
}

void App::gen_encoder(int delta) {
  auto& g = e_.track(t_).gen;
  const int i = gen_row_ * 4 + 3;
  if (held_step_ >= 0) { gen_knob(3, 0, static_cast<float>(delta) / static_cast<float>(std::max(1, engine::kGenSpec[i].hi - engine::kGenSpec[i].lo))); return; }
  g.v[static_cast<size_t>(i)] = std::clamp(g.v[static_cast<size_t>(i)] + delta, engine::kGenSpec[i].lo, engine::kGenSpec[i].hi);
}

void App::gen_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  auto& g = tr.gen;
  const auto* src = tr.source();
  m.view = held_step_ >= 0 ? "LOCK" : "GEN";
  m.device = held_step_ >= 0 ? "STEP " + std::to_string(held_step_ + 1) + " · GEN" : std::string(src ? src->spec().name : "");
  m.page = std::to_string(gen_row_ / 2 + 1) + "/3";
  const bool shift = held_[static_cast<size_t>(surface::Button::Shift)];
  m.b = {engine::kGenModes[std::clamp(g.v[0], 0, 5)], "STEPS", shift ? "PRINT" : "NEW"};
  m.acts = {"—", "—", "—", "—"};
  // the rhythm of the cycle that's playing, and the notes GEN played
  m.vis = screen::Model::Vis::Arp;
  m.grid.clear(); m.trail.clear();
  const int steps = std::max(1, g.v[1]);
  const int64_t k = e_.track_k(t_);
  const int64_t base = k >= 0 ? k - k % steps : 0;
  for (int i = 0; i < steps; ++i) m.grid.push_back((g.pulse(base + i) ? 3 : 0) + (k >= 0 && base + i == k ? 16 : 0));
  int lo = 1 << 30, hi = -(1 << 30);
  for (const auto& p : g.played()) if (p.k >= 0 && k - p.k < 32) { lo = std::min(lo, p.note); hi = std::max(hi, p.note); }
  if (lo <= hi) {
    for (const auto& p : g.played())
      if (p.k >= 0 && k - p.k < 32) m.trail.push_back({31 - static_cast<int>(k - p.k), hi > lo ? static_cast<float>(p.note - lo) / static_cast<float>(hi - lo) : 0.5f});
    m.trail_lo = std::to_string(lo); m.trail_hi = std::to_string(hi);
  }
  const int pair = gen_row_ / 2;
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 4; ++c) {
      const int i = (pair * 2 + r) * 4 + c;
      const auto& sp = engine::kGenSpec[i];
      const engine::Lock* l = held_step_ >= 0 ? tr.pattern.find_lock(held_step_, engine::kGenPos, i, -1) : nullptr;
      const int value = l ? engine::Gen::from01(i, l->value) : g.v[static_cast<size_t>(i)];
      m.rows[static_cast<size_t>(r)][static_cast<size_t>(c)] = cell(std::string(sp.name) + (l ? "*" : ""), gen_text(i, value), engine::Gen::to01(i, value));
    }
  m.active_row = gen_row_ % 2;
}

}  // namespace chisel
