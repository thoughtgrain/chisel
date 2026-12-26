// GEN on STEPS (SHIFT + B3): 24 settings on four pages of six. K1-K3 and SHIFT + K1-K3 reach
// the page's six. B1 is NOTES, which ones there are, and B2 FEEL, how they're played; the lit one again
// is its next page, and the ENCODER or −/+ go through them all. Hold a step and turn a knob
// to lock a GEN setting on that step.
//
//   1 MODE    STEPS    PULSES   ROTATE   ROOT     CHORD
//   2 HARMONY VOICING  STYLE    MELODY   PHRASE   RANGE
//   3 REPEATS TIME     OFFSET   PACE     VELO     ACCENT
//   4 SUSTAIN TIMING   CHANCE   RANDOM   MUTATE   LOOP
//
// B3 is NEW: a new seed, so the same rules make a different sequence. SHIFT + B3 is
// PRINT: the pass that's playing becomes plain steps and GEN turns off (SHIFT + −
// undoes it).
#include <algorithm>
#include <cmath>
#include <string>

#include "core/params.hpp"
#include "ui/app.hpp"

namespace magpie {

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
    case 8: return gen_drums() ? engine::kGenBeats[std::clamp(value, 0, 4)] : engine::kGenStyles[std::clamp(value, 0, 4)];
    case 10: return engine::kGenPhrases[std::clamp(value, 0, 7)];
    case 13: return engine::kGenTimes[std::clamp(value, 0, 5)];
    case 15: return sign(value);
    case 23: return engine::kGenLoops[std::clamp(value, 0, 5)] ? std::to_string(engine::kGenLoops[value]) + " CYC" : "OFF";
    case 9: case 16: case 17: case 19: case 20: case 21: case 22: return std::to_string(value) + "%";
    case 18: return std::to_string(value) + "%";
    default: return std::to_string(value);
  }
}

int App::gen_index(int slot) const {
  if (!gen_drums()) return slot < engine::kGenParams ? slot : -1;
  return slot >= 0 && slot < engine::kGenDrumCount ? engine::kGenDrumOrder[slot] : -1;
}

// GEN starts off, so opening it changes nothing. Touching it is asking to hear it.
void App::start_gen() {  // engine lock held
  auto& g = e_.track(t_).gen;
  if (g.v[0] != engine::kGenOff) return;
  g.v[0] = engine::kGenJoin;
  say(e_.playing() ? "GEN IS ON, WITH YOUR STEPS · K1 CHANGES HOW" : "GEN IS ON · PRESS PLAY TO HEAR IT", 1800);
}

void App::gen_knob(int col, float pos01, float delta) {
  auto& tr = e_.track(t_);
  const int i = gen_index(gen_page_n_ * kPerPage + slot(col));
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
  if (i != 0) start_gen();
  tr.gen.v[static_cast<size_t>(i)] = engine::Gen::from01(i, pos01);
  if (i == 1 || i == 2) tr.gen.v[2] = std::min(tr.gen.v[2], tr.gen.v[1]);  // PULSES never more than STEPS
}

void App::gen_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  auto& g = tr.gen;
  const auto* src = tr.source();
  const bool locking = held_step_ >= 0 && held_edited_;  // a pad alone never changes the screen
  m.view = locking ? "LOCK" : "GEN";
  m.device = locking ? "STEP " + std::to_string(held_step_ + 1) + " · GEN" : std::string(src ? src->spec().name : "");
  m.page = std::to_string(gen_page_n_ + 1) + "/" + std::to_string(gen_pages());
  const bool sh = shift();
  m.b = {"NOTES", "FEEL", sh ? "PRINT" : "NEW"};  // tabs, as on the steps: the lit one again is its next page
  m.b_on = std::min(gen_page_n_, gen_pages() - 1) >= gen_split() ? 1 : 0;
  m.right = g.on() ? "ON" : "OFF";
  m.acts_wide = !g.on() ? "OFF · TURN ANY KNOB AND IT STARTS" : !e_.playing() ? "ON · PRESS PLAY · SEQ: BACK TO STEPS" : "HOLD A STEP + KNOB: THERE ONLY · SEQ: BACK";
  // the rhythm of the cycle that's playing, and the notes GEN played
  m.vis = screen::Model::Vis::Arp;
  m.grid.clear(); m.trail.clear();
  const int steps = std::max(1, g.v[1]);
  const int64_t k = e_.track_k(t_);
  const int64_t base = k >= 0 ? k - k % steps : 0;
  gen_page_n_ = std::min(gen_page_n_, gen_pages() - 1);
  for (int i = 0; i < steps; ++i) m.grid.push_back((g.pulse(base + i) ? 3 : 0) + (k >= 0 && base + i == k ? 16 : 0));
  if (gen_drums()) {  // the beat itself, a row a drum
    engine::Gen g2 = g;
    if (!g2.on()) g2.v[0] = engine::kGenJoin;  // off: what it would play
    m.vis = screen::Model::Vis::Grid;
    m.grid.assign(8 * 16, 6);
    m.grid_rows = 8; m.grid_row_sel = m.grid_col_sel = -1;
    const int from = k >= 0 ? static_cast<int>(k % steps) / 16 * 16 : 0;
    for (int i = 0; i < 16 && from + i < steps; ++i) {
      const auto s = g2.at(base + from + i, 8, true);
      for (int d = 0; d < 8; ++d) {
        int st = 0;
        for (int j = 0; j < s.nnotes; ++j) if ((s.notes[static_cast<size_t>(j)] & 7) == d) st = s.notes[static_cast<size_t>(j)] >= 8 || s.level[static_cast<size_t>(j)] > 0.96f ? 3 : 2;
        m.grid[static_cast<size_t>(d * 16 + i)] = st + (k >= 0 && base + from + i == k ? 16 : 0);
      }
    }
  }
  int lo = 1 << 30, hi = -(1 << 30);
  for (const auto& p : g.played()) if (p.k >= 0 && k - p.k < 32) { lo = std::min(lo, p.note); hi = std::max(hi, p.note); }
  if (lo <= hi) {
    for (const auto& p : g.played())
      if (p.k >= 0 && k - p.k < 32) m.trail.push_back({31 - static_cast<int>(k - p.k), hi > lo ? static_cast<float>(p.note - lo) / static_cast<float>(hi - lo) : 0.5f});
    const bool dr = src && src->id() == "strike";
    auto nm = [&](int n) { return dr ? std::string(params::kStrikeVoices[((n % 8) + 8) % 8].name) : note_name(n + (src && src->tuning() < 0 ? 60 : 0)); };
    m.trail_lo = nm(lo); m.trail_hi = nm(hi);
  }
  std::vector<screen::Cell> cells;
  for (int q = 0; q < (gen_drums() ? engine::kGenDrumCount : engine::kGenParams); ++q) {
    const int i = gen_index(q);
    const auto& sp = engine::kGenSpec[i];
    const engine::Lock* l = held_step_ >= 0 ? tr.pattern.find_lock(held_step_, engine::kGenPos, i, -1) : nullptr;
    const int value = l ? engine::Gen::from01(i, l->value) : g.v[static_cast<size_t>(i)];
    cells.push_back(cell(std::string(gen_drums() && i == 2 ? "HOW BUSY" : sp.name) + (l ? "*" : ""), gen_text(i, value), engine::Gen::to01(i, value)));
  }
  fill_six(m, cells, gen_page_n_);
}

}  // namespace magpie
