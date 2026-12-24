// GEN PRINT: freeze what GEN and the steps play together into plain steps.
//
// One pass of the track's pattern is written: the pass that's playing, or the
// first pass when stopped, so what I hear is what I get. Each step is worked out
// the way the sequencer does it (the step's GEN locks, then MODE's boolean), then:
//
//   - steps MODE silences are cleared; their locks go too unless GEN plays there
//   - GEN's notes become the step's note and chord (up to 4 notes), or STRIKE
//     voices, with its velocity, gate and TIMING as micro-timing
//   - repeats that all land inside the step become a ratchet; repeats that run
//     past it are written onto the later steps they land on, with their pitch
//     OFFSET, when those steps are free (wrapping at the end, as playback does)
//
// Afterwards MODE is OFF and the GEN locks are gone, so the track plays the printed
// pass. Hand-placed steps' own probability and conditions are kept as they were.
#include <algorithm>
#include <cmath>

#include "dsp/sources.hpp"
#include "dsp/tuning.hpp"
#include "engine/engine.hpp"

namespace chisel::engine {

namespace {
int nearest_gate(float steps) {
  int best = 0;
  for (int i = 1; i < kGateCount; ++i)
    if (std::abs(kGates[i] - steps) < std::abs(kGates[best] - steps)) best = i;
  return best;
}
}  // namespace

int Engine::print_gen(int t) {
  auto& tr = track(t);
  auto* src = tr.source();
  if (!src || !sequenced(src) || tr.gen.v[0] == kGenOff) return 0;
  auto& pat = tr.pattern;
  const bool strike = dynamic_cast<dsp::Strike*>(src) != nullptr;
  const int rows = strike ? 8 : 1;
  const int len = std::clamp(pat.length, 1, kSteps);
  const int period = strike ? 8 : src->tuning() >= 0 ? dsp::degrees_per_period(src->tuning()) : 12;
  const int base_note = strike || src->tuning() >= 0 ? 0 : 60;  // SAMPLER: around middle C
  const int mode = tr.gen.v[0];
  const int64_t now = track_k(t);
  const int64_t first = now >= 0 ? now - now % len : 0;
  const int64_t pass = first / len;

  // decide every step from the pattern as it was, before writing any of it
  struct Plan { GenStep g; bool steps = true, gen = false; };
  std::array<Plan, kSteps> plan{};
  for (int i = 0; i < len; ++i) {
    bool step_plays = false;
    for (int r = 0; r < rows; ++r) {
      const auto& s = pat.rows[static_cast<size_t>(r)][static_cast<size_t>(i)];
      step_plays |= s.on && cond_passes(s.cond, pass, fill);
    }
    tr.gen.clear_locks();
    for (const auto& l : pat.locks[static_cast<size_t>(i)]) if (l.pos == kGenPos) tr.gen.set_lock(l.param, l.value);
    auto& p = plan[static_cast<size_t>(i)];
    p.g = tr.gen.at(first + i, period, strike);
    in_key(tr, p.g);
    const GenMix mix = gen_mix(mode, step_plays, p.g.hit);
    p.steps = mix.steps;
    p.gen = strike && mode == kGenJoin ? beside(pat, i, p.g) : mix.gen;
  }
  tr.gen.clear_locks();

  // GEN locks are folded in; MODE's silences are applied
  for (int i = 0; i < kSteps; ++i)
    for (auto& l : pat.locks[static_cast<size_t>(i)]) if (l.pos == kGenPos) l = Lock{};
  for (int i = 0; i < len; ++i) {
    const auto& p = plan[static_cast<size_t>(i)];
    if (p.steps) continue;
    for (int r = 0; r < rows; ++r) pat.rows[static_cast<size_t>(r)][static_cast<size_t>(i)] = Step{};
    if (!p.gen) pat.locks[static_cast<size_t>(i)].fill(Lock{});
  }

  auto busy = [&](int i) {
    for (int r = 0; r < rows; ++r) if (pat.rows[static_cast<size_t>(r)][static_cast<size_t>(i)].on) return true;
    return false;
  };
  // one hit of GEN's onto step i: its notes, at a velocity and micro-timing
  auto write = [&](int i, const GenStep& g, int offset, float vel, int micro, int ratchet) {
    const int gate = nearest_gate(g.repeats && ratchet == 1 ? std::min(g.gate, g.spacing) : g.gate);
    if (strike) {
      for (int j = 0; j < g.nnotes; ++j) {
        const int n = g.notes[static_cast<size_t>(j)];
        auto& s = pat.rows[static_cast<size_t>(n & 7)][static_cast<size_t>(i)];
        s = Step{};
        s.on = true; s.accent = n >= 8; s.vel = std::max(0.05f, vel * g.level[static_cast<size_t>(j)]); s.gate = gate; s.micro = micro; s.ratchet = ratchet;
      }
      return;
    }
    auto& s = pat.rows[0][static_cast<size_t>(i)];
    s = Step{};
    s.on = true; s.vel = vel; s.gate = gate; s.micro = micro; s.ratchet = ratchet;
    s.note = base_note + g.notes[0] + offset;
    for (int j = 1; j < std::min(g.nnotes, kChord); ++j) s.chord[static_cast<size_t>(j - 1)] = base_note + g.notes[static_cast<size_t>(j)] + offset;
    s.shape = g.nnotes > 1 ? kChordRec : 0;
  };
  auto micro_of = [](double at_steps) { return std::clamp(static_cast<int>(std::lround(at_steps * 24.0)), -12, 12); };

  int written = 0;
  for (int i = 0; i < len; ++i) {
    const auto& p = plan[static_cast<size_t>(i)];
    if (!p.gen || p.g.nnotes == 0) continue;
    const GenStep& g = p.g;
    // where each repeat lands, in steps from this step's grid
    double last = g.delay, gap = g.spacing;
    for (int r = 1; r <= g.repeats; ++r) { last += gap; gap *= static_cast<double>(g.pace); }
    if (g.repeats > 0 && last < 1.0) {  // all inside the step: a ratchet
      write(i, g, 0, g.vel, micro_of(g.delay), std::min(8, g.repeats + 1));
      ++written;
      continue;
    }
    write(i, g, 0, g.vel, micro_of(g.delay), 1);
    ++written;
    double at = g.delay;
    gap = g.spacing;
    int prev = i;
    for (int r = 1; r <= g.repeats; ++r) {
      at += gap;
      gap *= static_cast<double>(g.pace);
      const int off = static_cast<int>(std::lround(at));
      const int target = (i + off) % len;
      if (off < 1 || target == prev || target == i) continue;  // shares a step already written
      prev = target;
      if (busy(target) || plan[static_cast<size_t>(target)].gen) continue;  // never over a step that plays
      write(target, g, strike ? 0 : r * g.offset, g.vel * std::pow(0.85f, static_cast<float>(r)), micro_of(at - off), 1);
    }
  }
  tr.gen.v[0] = kGenOff;
  return written;
}

}  // namespace chisel::engine
