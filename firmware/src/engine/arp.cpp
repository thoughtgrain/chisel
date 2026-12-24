#include "engine/arp.hpp"

#include <algorithm>
#include <cmath>

#include "engine/engine.hpp"

namespace chisel::engine {

void Arp::hold(int note, float vel) {
  if (latch && stale_latch_) { nheld_ = 0; stale_latch_ = false; }  // a fresh chord after letting go
  ++down_;
  for (int i = 0; i < nheld_; ++i)
    if (held_[static_cast<size_t>(i)].note == note) { if (held_[static_cast<size_t>(i)].count == 0) held_[static_cast<size_t>(i)].heard = false; held_[static_cast<size_t>(i)].vel = vel; ++held_[static_cast<size_t>(i)].count; return; }
  if (nheld_ == static_cast<int>(held_.size())) return;
  held_[static_cast<size_t>(nheld_++)] = Held{note, vel, order_++, 1};
}

void Arp::release(int note) {
  down_ = std::max(0, down_ - 1);
  if (latch) { if (down_ == 0) stale_latch_ = true; return; }
  for (int i = 0; i < nheld_; ++i)
    if (held_[static_cast<size_t>(i)].note == note) {
      if (held_[static_cast<size_t>(i)].count == 0) return;
      if (--held_[static_cast<size_t>(i)].count > 0) return;  // a key and a step both held it
      if (!held_[static_cast<size_t>(i)].heard) { held_[static_cast<size_t>(i)].waited = 0; return; }  // a tap: it plays once first
      for (int k = i; k + 1 < nheld_; ++k) held_[static_cast<size_t>(k)] = held_[static_cast<size_t>(k + 1)];
      --nheld_;
      return;
    }
}

void Arp::clear() { nheld_ = 0; down_ = 0; stale_latch_ = false; pos_ = 0; rep_ = 0; last_.clear(); }

// Euclidean rhythm: HITS spread as evenly as they go over STEPS, then rotated.
void Arp::rebuild() {
  const int n = pattern_len(), h = std::clamp(hits, 0, n);
  pat_ = 0;
  for (int i = 0; i < n; ++i) {
    bool hit = h == 0 || ((i * h) % n) < h;
    int at = ((i + rotate) % n + n) % n;
    if (hit) pat_ |= 1u << at;
  }
  built_hits_ = hits; built_steps_ = steps; built_rot_ = rotate;
}

bool Arp::step_on(int i) const { return (pat_ >> (i % pattern_len())) & 1u; }

// Choose the next note(s) from the pool by MODE. The pool is the held notes
// across OCTAVES, sorted low to high (or in the order played, for ORDER).
void Arp::pick(std::vector<int>& notes, const std::vector<int>& pool, bool drums) {
  notes.clear();
  const int n = static_cast<int>(pool.size());
  if (n == 0) return;
  if (mode == 8) { notes.assign(pool.begin(), pool.end()); return; }  // CHORD: everything at once
  auto wrap = [n](int i) { return ((i % n) + n) % n; };
  int i = 0;
  switch (mode) {
    case 0: i = wrap(pos_++); break;                                  // UP
    case 1: i = wrap(n - 1 - pos_++); break;                          // DOWN
    case 2: {                                                         // UP/DN, ends not repeated
      const int span = std::max(1, 2 * n - 2), q = pos_++ % span;
      i = n == 1 ? 0 : (q < n ? q : span - q);
      break;
    }
    case 3: i = wrap(pos_++); break;                                  // ORDER (pool is in played order)
    case 4: i = static_cast<int>(rng_.uni() * static_cast<float>(n)) % n; break;  // RANDOM
    case 5: {                                                         // WALK: a step up or down
      pos_ += rng_.uni() < 0.5f ? -1 : 1;
      if (pos_ < 0) pos_ = 1 % n;
      if (pos_ >= n) pos_ = std::max(0, n - 2);
      i = pos_;
      break;
    }
    case 6: {                                                         // CONVERGE: outside in
      int k = pos_++ % n;
      i = k % 2 == 0 ? k / 2 : n - 1 - k / 2;
      break;
    }
    default: {                                                        // DIVERGE: inside out
      int k = pos_++ % n, mid = (n - 1) / 2;
      i = std::clamp(k % 2 == 0 ? mid - k / 2 : mid + 1 + k / 2, 0, n - 1);
      break;
    }
  }
  notes.push_back(pool[static_cast<size_t>(i)]);
  (void)drums;
}

void Arp::run(double from, double to, int period, bool drums, std::vector<ArpEvent>& out) {
  if (nheld_ == 0) { pos_ = 0; rep_ = 0; return; }
  if (built_hits_ != hits || built_steps_ != steps || built_rot_ != rotate) rebuild();
  const double div = static_cast<double>(kArpRateBeats[std::clamp(rate, 0, kArpRateCount - 1)]);
  const int len = pattern_len();
  const int loop_len = kArpLoops[std::clamp(loop, 0, kArpLoopCount - 1)];
  // the pool: held notes, played order or low to high, across octaves (not on drums)
  std::array<Held, 16> h{};
  std::copy_n(held_.begin(), nheld_, h.begin());
  if (mode != 3) std::sort(h.begin(), h.begin() + nheld_, [](const Held& a, const Held& b) { return a.note < b.note; });
  auto& pool = pool_;
  pool.clear();
  float vel = 0;
  const int octs = drums ? 1 : std::clamp(octaves, 1, 4);
  for (int o = 0; o < octs; ++o)
    for (int k = 0; k < nheld_; ++k) pool.push_back(h[static_cast<size_t>(k)].note + o * period);
  for (int k = 0; k < nheld_; ++k) vel = std::max(vel, h[static_cast<size_t>(k)].vel);

  auto tidy = [&] {  // taps that have had their turn, or waited long enough for one
    int n = 0;
    for (int i = 0; i < nheld_; ++i) { auto& x = held_[static_cast<size_t>(i)]; if (x.count > 0 || (!x.heard && ++x.waited <= 8)) held_[static_cast<size_t>(n++)] = x; }
    nheld_ = n;
  };
  from -= shift_; to -= shift_;
  for (auto k = std::max<int64_t>(0, static_cast<int64_t>(std::ceil(from / div - 1e-9))); static_cast<double>(k) * div < to; ++k) {
    const double t0 = static_cast<double>(k) * div;
    if (t0 < from - 1e-9 || k <= k_last_) continue;
    if (nheld_ == 0) break;
    k_last_ = k;
    const int idx = static_cast<int>(k % len);
    if (loop_len > 0 && k % loop_len == 0) rng_ = dsp::Rng(0xA5A5u + static_cast<uint32_t>(loop_len));  // LOOP: same choices again
    if (idx == 0 && mutate > 0 && rng_.uni() * 100.0f < static_cast<float>(mutate)) {  // MUTATE: flip one step, keep at least one hit
      uint32_t flipped = pat_ ^ (1u << static_cast<int>(rng_.uni() * static_cast<float>(len)));
      if (flipped & ((len >= 32) ? 0xFFFFFFFFu : ((1u << len) - 1))) pat_ = flipped;
    }
    if (!step_on(idx)) { tidy(); continue; }
    if (prob < 100 && rng_.uni() * 100.0f >= static_cast<float>(prob)) { tidy(); continue; }
    auto& notes = notes_;
    if (rep_ > 0 && !last_.empty()) { notes.assign(last_.begin(), last_.end()); --rep_; }
    else { pick(notes, pool, drums); rep_ = std::clamp(repeat, 1, 8) - 1; }
    last_.assign(notes.begin(), notes.end());
    for (int i = 0; i < nheld_; ++i) for (int o = 0; o < octs; ++o) if (std::find(notes.begin(), notes.end(), held_[static_cast<size_t>(i)].note + o * period) != notes.end()) held_[static_cast<size_t>(i)].heard = true;
    auto& playing = sound_;
    playing.clear();
    for (int note : notes) {
      int nn = note;
      if (random > 0 && rng_.uni() * 100.0f < static_cast<float>(random))  // RANDOM: another note, or any voice on drums
        nn = drums ? static_cast<int>(rng_.uni() * 8.0f) % 8 + (note >= 8 ? 8 : 0) : pool[static_cast<size_t>(rng_.uni() * static_cast<float>(pool.size())) % pool.size()];
      if (jump > 0 && rng_.uni() * 100.0f < static_cast<float>(jump)) {  // JUMP: an octave either way, or an accent on drums
        if (drums) nn = nn < 8 ? nn + 8 : nn;
        else nn += (rng_.uni() < 0.5f ? -1 : 1) * period;
      }
      playing.push_back(nn);
      const auto& cs = kChordShapes[std::clamp(chord, 0, kChordShapeCount - 1)];
      for (int c = 0; c < cs.n; ++c) {
        if (drums) {  // drums: stack other held voices instead of intervals
          if (nheld_ > 1) playing.push_back(h[static_cast<size_t>((c + 1 + static_cast<int>(rng_.uni() * 8.0f)) % nheld_)].note);
        } else {
          playing.push_back(nn + static_cast<int>(std::lround(static_cast<float>(cs.semis[c]) * static_cast<float>(period) / 12.0f)));
        }
      }
    }
    const float hz = static_cast<float>(std::clamp(humanize, 0, 100)) / 100.0f;
    for (size_t i = 0; i < playing.size() && i < 4; ++i) {  // remember what played, for the screen's note trail
      played_[static_cast<size_t>(played_pos_)] = Played{k, playing[i]};
      played_pos_ = (played_pos_ + 1) % static_cast<int>(played_.size());
    }
    for (int nn : playing) {
      const double at = t0 + static_cast<double>(hz * 0.2f * rng_.uni()) * div;
      const float v = std::clamp(vel * (1.0f - hz * 0.4f * rng_.uni()), 0.05f, 1.0f);
      const double g = std::max(0.05, static_cast<double>(std::clamp(gate, 5, 200)) / 100.0) * div;
      out.push_back({nn, v, at + shift_, at + shift_ + g});
    }
    tidy();
  }
}

}  // namespace chisel::engine
