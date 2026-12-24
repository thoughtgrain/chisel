// The arp's settings, shown on SOUND while NOTE REPEAT is lit: 16 settings on three
// pages of six (K1-K3, SHIFT + K1-K3), the ENCODER or −/+ turning the page:
//
//   1  MODE    RATE     OCTAVES  LATCH    GATE     CHORD
//   2  REPEAT  HUMAN    HITS     STEPS    ROTATE   MUTATE   (a Euclidean rhythm that can drift)
//   3  PROB    RANDOM   JUMP     LOOP                       (chance, and LOOP to repeat it)
//
// B1 and B2 make the rate slower and faster, B3 swaps straight and triplet. NOTE
// REPEAT pressed turns the arp on (held, only while held); SAMPLE shows the sound again.
#include <algorithm>
#include <cmath>
#include <string>

#include "core/params.hpp"
#include "ui/app.hpp"

namespace chisel {

namespace {
screen::Cell cell(std::string label, std::string value, float bar = -1) { return {std::move(label), std::move(value), bar}; }
std::string pct(int v) { return std::to_string(v) + "%"; }
int at(float pos01, int lo, int hi) { return lo + static_cast<int>(std::lround(pos01 * static_cast<float>(hi - lo))); }
}  // namespace

// Every setting as (current index, lowest, highest, setter), so knobs and the ENCODER share one table.
static int* arp_field(engine::Arp& a, int row, int col, int& lo, int& hi) {
  struct F { int* v; int lo, hi; };
  const F table[4][4] = {
      {{&a.mode, 0, engine::kArpModeCount - 1}, {&a.rate, 0, engine::kArpRateCount - 1}, {&a.octaves, 1, 4}, {nullptr, 0, 1}},
      {{&a.gate, 5, 200}, {&a.chord, 0, engine::kChordShapeCount - 1}, {&a.repeat, 1, 8}, {&a.humanize, 0, 100}},
      {{&a.hits, 0, 32}, {&a.steps, 1, 32}, {&a.rotate, 0, 31}, {&a.mutate, 0, 100}},
      {{&a.prob, 0, 100}, {&a.random, 0, 100}, {&a.jump, 0, 100}, {&a.loop, 0, engine::kArpLoopCount - 1}},
  };
  const F& f = table[std::clamp(row, 0, 3)][std::clamp(col, 0, 3)];
  lo = f.lo; hi = f.hi;
  return f.v;
}

std::optional<App::KnobTarget> App::arp_knob_target(int col) {
  auto& a = e_.track(t_).arp;
  int lo = 0, hi = 0;
  const int f = arp_page_ * kPerPage + slot(col);
  if (f >= 16) return std::nullopt;
  if (int* v = arp_field(a, f / 4, f % 4, lo, hi)) return KnobTarget{v, 0, hi > lo ? static_cast<float>(*v - lo) / static_cast<float>(hi - lo) : 0.0f};
  return KnobTarget{&a.latch, 0, a.latch ? 1.0f : 0.0f};
}

void App::arp_knob(int col, float pos01) {
  auto& a = e_.track(t_).arp;
  const int f = arp_page_ * kPerPage + slot(col);
  if (f >= 16) return;
  a.chosen = true;
  int lo = 0, hi = 0;
  if (int* v = arp_field(a, f / 4, f % 4, lo, hi)) *v = at(pos01, lo, hi);
  else a.latch = pos01 > 0.5f;
  a.hits = std::min(a.hits, a.steps);
}

void App::arp_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  auto& a = tr.arp;
  const auto* src = tr.source();
  const bool drums = src && src->id() == "strike";
  m.view = "ARP";
  m.device = std::string(src ? src->spec().name : "") + (a.on ? " · ON" : " · OFF");
  m.page = std::to_string(arp_page_ + 1) + "/3";
  m.right = std::to_string(a.held()) + " HELD";
  m.b = {"SLOWER", "FASTER", "TRIPLET"};
  m.acts_wide = a.held() ? "NOTE REPEAT TURNS IT OFF" : a.latch ? "PLAY A CHORD: IT GOES ON BY ITSELF" : "HOLD PADS · LATCH KEEPS IT GOING";
  // the rhythm: one cell per step of the pattern (up to two rows), the playing step outlined
  m.vis = screen::Model::Vis::Arp;
  m.grid.clear(); m.trail.clear();
  const int len = a.pattern_len();
  const int64_t k = a.last_step();
  const int cur = k >= 0 ? static_cast<int>(k % len) : -1;
  for (int i = 0; i < len; ++i) {
    int st = a.step_on(i) ? 3 : 0;
    if (i == cur && a.on && a.held() > 0) st += 16;
    m.grid.push_back(st);
  }
  // the note trail: what it played over the last 32 steps, scaled to the range it used
  int lo = 1 << 30, hi = -(1 << 30);
  for (const auto& p : a.played()) if (p.k >= 0 && k - p.k < 32) { lo = std::min(lo, p.note); hi = std::max(hi, p.note); }
  if (lo <= hi) {
    for (const auto& p : a.played())
      if (p.k >= 0 && k - p.k < 32)
        m.trail.push_back({31 - static_cast<int>(k - p.k), hi > lo ? static_cast<float>(p.note - lo) / static_cast<float>(hi - lo) : 0.5f});
    auto name = [&](int n) {
      if (drums) return std::string(params::kStrikeVoices[((n % 8) + 8) % 8].name).substr(0, 3);
      return note_name(n);
    };
    m.trail_lo = name(lo); m.trail_hi = name(hi);
  }
  const std::array<std::array<screen::Cell, 4>, 4> all = {{
      {cell("MODE", engine::kArpModes[a.mode], -1), cell("RATE", engine::kArpRates[a.rate], static_cast<float>(a.rate) / (engine::kArpRateCount - 1)),
       cell("OCTAVES", drums ? "—" : std::to_string(a.octaves), static_cast<float>(a.octaves - 1) / 3), cell("LATCH", a.latch ? "ON" : "OFF", -1)},
      {cell("GATE", pct(a.gate), static_cast<float>(a.gate) / 200), cell("CHORD", engine::kChordShapes[a.chord].name, -1),
       cell("REPEAT", std::to_string(a.repeat), static_cast<float>(a.repeat - 1) / 7), cell("HUMAN", pct(a.humanize), static_cast<float>(a.humanize) / 100)},
      {cell("HITS", a.hits == 0 ? "ALL" : std::to_string(a.hits), static_cast<float>(a.hits) / static_cast<float>(std::max(1, a.steps))),
       cell("STEPS", std::to_string(a.steps), static_cast<float>(a.steps) / 32), cell("ROTATE", std::to_string(a.rotate), static_cast<float>(a.rotate) / 31),
       cell("MUTATE", pct(a.mutate), static_cast<float>(a.mutate) / 100)},
      {cell("PROB", pct(a.prob), static_cast<float>(a.prob) / 100), cell("RANDOM", pct(a.random), static_cast<float>(a.random) / 100),
       cell("JUMP", pct(a.jump), static_cast<float>(a.jump) / 100), cell("LOOP", a.loop ? std::to_string(engine::kArpLoops[a.loop]) : "OFF", -1)},
  }};
  std::vector<screen::Cell> cells;
  for (const auto& r : all) for (const auto& c : r) cells.push_back(c);
  fill_six(m, cells, arp_page_);
}

}  // namespace chisel
