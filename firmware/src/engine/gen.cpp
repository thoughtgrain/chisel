#include "engine/gen.hpp"

#include <algorithm>
#include <cmath>

#include "engine/engine.hpp"  // chord shapes

namespace chisel::engine {

namespace {
// HARMONY: the root's movement through cycles, in semitones (scaled to the tuning).
constexpr int kProgLen[8] = {1, 2, 2, 4, 4, 2, 4, 4};
constexpr int kProg[8][4] = {{0}, {0, 5}, {0, 7}, {0, 9, 5, 7}, {0, 8, 3, 10}, {0, 10}, {2, 7, 0, 0}, {0, 5, 10, 15}};
constexpr float kTime[6] = {1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f};
int wrap(int a, int n) { return n > 0 ? ((a % n) + n) % n : 0; }
}  // namespace

int Gen::from01(int i, float n01) {
  const auto& p = kGenSpec[i];
  return p.lo + static_cast<int>(std::lround(std::clamp(n01, 0.0f, 1.0f) * static_cast<float>(p.hi - p.lo)));
}
float Gen::to01(int i, int value) {
  const auto& p = kGenSpec[i];
  return p.hi > p.lo ? static_cast<float>(value - p.lo) / static_cast<float>(p.hi - p.lo) : 0.0f;
}
int Gen::get(int i) const {
  if (i < 0 || i >= kGenParams) return 0;
  return (lock_mask_ >> i & 1u) ? from01(i, lock_[static_cast<size_t>(i)]) : v[static_cast<size_t>(i)];
}
void Gen::set_lock(int i, float n01) {
  if (i < 0 || i >= kGenParams) return;
  lock_[static_cast<size_t>(i)] = n01;
  lock_mask_ |= 1u << i;
}

uint32_t Gen::hash(int64_t k, uint32_t salt) const {
  uint64_t x = static_cast<uint64_t>(k) * 0x9E3779B97F4A7C15ull ^ (static_cast<uint64_t>(seed) << 32) ^ salt * 0xBF58476D1CE4E5B9ull;
  x ^= x >> 31; x *= 0x94D049BB133111EBull; x ^= x >> 29;
  return static_cast<uint32_t>(x);
}

int64_t Gen::fold(int64_t k) const {
  const int loop = kGenLoops[std::clamp(get(23), 0, 5)];
  const int64_t steps = std::max(1, get(1));
  return loop > 0 ? k % (loop * steps) : k;
}

// The rhythm: PULSES spread over STEPS (Euclidean), turned by ROTATE. MUTATE nudges
// a cycle's rotation and flips one of its steps, differently each cycle.
bool Gen::pulse(int64_t k) const {
  const int steps = std::max(1, get(1)), pulses = std::clamp(get(2), 0, steps);
  if (pulses == 0 || k < 0) return false;
  const int64_t cyc = fold(k) / steps;
  const int i = static_cast<int>(k % steps);
  int rot = get(3);
  const float mut = static_cast<float>(get(22)) / 100.0f;
  if (mut > 0 && rnd(cyc, 11) < mut) rot += rnd(cyc, 12) < 0.5f ? 1 : -1;
  const int idx = wrap(i - rot, steps);
  bool hit = (idx * pulses) % steps < pulses;
  if (mut > 0 && rnd(cyc, 13) < mut * 0.5f && static_cast<int>(hash(cyc, 14) % static_cast<uint32_t>(steps)) == i) hit = !hit;
  return hit;
}

// Drums. Each kind of beat says how much each drum belongs on each sixteenth, 0 to 99, and PULSES
// draws the line: few, and only what the beat can't do without; more, and the ghost notes and fills
// come in. The seed leans on those numbers a little, a different way each cycle, so NEW is another
// drummer playing the same kind of beat. 99 is always there.
namespace {
constexpr uint8_t kBeats[5][8][16] = {
    // HOUSE: four on the floor
    {{99, 0, 0, 0, 99, 0, 0, 12, 99, 0, 0, 0, 99, 0, 30, 10}, {0, 0, 0, 0, 40, 0, 0, 18, 0, 10, 0, 0, 40, 0, 0, 34}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, 0, 0, 20, 0, 28}, {0, 0, 0, 38, 0, 0, 34, 0, 0, 0, 0, 40, 0, 0, 22, 0},
     {40, 55, 0, 52, 40, 55, 0, 52, 40, 55, 0, 52, 40, 55, 0, 52}, {0, 0, 92, 0, 0, 0, 92, 0, 0, 0, 92, 0, 0, 0, 92, 0}, {0, 0, 0, 0, 99, 0, 0, 0, 0, 0, 0, 0, 99, 0, 0, 15}, {0, 0, 0, 22, 0, 0, 30, 0, 0, 36, 0, 0, 0, 0, 26, 0}},
    // BEAT: kick and backbeat
    {{99, 0, 20, 34, 0, 0, 45, 60, 88, 0, 72, 28, 0, 0, 30, 22}, {0, 12, 0, 22, 99, 0, 10, 42, 0, 38, 12, 20, 99, 0, 18, 44}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 0, 22, 26, 30}, {0, 0, 0, 28, 0, 0, 0, 0, 0, 0, 32, 0, 0, 0, 0, 0},
     {92, 38, 80, 40, 92, 38, 80, 40, 92, 38, 80, 40, 92, 38, 0, 40}, {0, 0, 0, 0, 0, 0, 34, 0, 0, 0, 30, 0, 0, 0, 76, 0}, {0, 0, 0, 0, 36, 0, 0, 0, 0, 0, 0, 0, 50, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 24, 0, 0, 0, 0, 26, 0, 0, 0, 0}},
    // BREAK: the snare answers itself
    {{99, 0, 94, 0, 0, 0, 0, 30, 0, 0, 90, 74, 0, 24, 0, 0}, {0, 20, 0, 0, 99, 0, 0, 80, 0, 78, 0, 0, 99, 0, 26, 52}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 18, 24, 28}, {0, 0, 0, 0, 0, 16, 0, 0, 20, 0, 0, 0, 0, 0, 0, 0},
     {92, 30, 90, 30, 92, 30, 90, 30, 92, 30, 0, 30, 92, 30, 90, 30}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 82, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 22, 0, 0, 0, 0, 0, 0, 0, 26, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 22, 0, 0, 0, 0, 0, 0, 0, 28, 0}},
    // TRAP: half time, busy hats
    {{99, 0, 0, 52, 0, 0, 36, 74, 0, 0, 84, 0, 0, 28, 44, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 90, 0, 0, 0, 0, 0, 0, 26}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 24, 20, 30}, {0, 0, 28, 0, 0, 34, 0, 0, 0, 0, 0, 36, 0, 0, 0, 0},
     {95, 70, 95, 70, 95, 70, 0, 70, 95, 70, 95, 70, 95, 70, 95, 70}, {0, 0, 0, 0, 0, 0, 72, 0, 0, 0, 0, 0, 0, 0, 24, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 99, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 30, 0, 0, 0, 0, 0, 26, 0, 0, 0, 0, 0}},
    // LATIN: a clave, congas and a bell around it
    {{99, 0, 0, 48, 0, 0, 90, 0, 60, 0, 0, 40, 0, 0, 82, 0}, {0, 0, 0, 0, 30, 0, 0, 0, 0, 0, 0, 0, 34, 0, 0, 0}, {0, 0, 34, 0, 0, 0, 78, 80, 0, 0, 36, 0, 0, 0, 78, 80}, {99, 0, 0, 99, 0, 0, 99, 0, 0, 0, 99, 0, 99, 0, 0, 0},
     {84, 40, 84, 50, 84, 40, 84, 50, 84, 40, 84, 50, 84, 40, 84, 50}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 28, 0, 0, 0, 0, 0, 0, 0, 30, 0, 0, 0}, {76, 0, 0, 0, 72, 0, 44, 0, 76, 0, 0, 0, 72, 0, 44, 0}}};
}  // namespace

void Gen::beat(int64_t k, GenStep& out) const {
  const int steps = std::max(1, get(1)), pulses = std::clamp(get(2), 0, steps);
  if (pulses == 0) return;
  const int64_t fk = fold(k), cyc = fk / steps;
  const int i = static_cast<int>(k % steps);
  int rot = get(3);
  const float mut = static_cast<float>(get(22)) / 100.0f, loose = static_cast<float>(get(21)) / 100.0f;
  const int b = wrap(wrap(i - rot, steps), 16);
  const float line = 100.0f - 115.0f * static_cast<float>(pulses) / static_cast<float>(steps);  // 5 of 16 is a plain beat; 16 of 16 is everything
  const auto& kit = kBeats[std::clamp(get(8), 0, 4)];
  for (int d = 0; d < 8 && out.nnotes < static_cast<int>(out.notes.size()); ++d) {
    const int own = kit[d][b];
    if (own == 0 && loose < 0.01f) continue;
    float w = static_cast<float>(own);
    const auto salt = static_cast<uint32_t>(50 + d);
    if (own < 99) {
      if (own > 0) w += (rnd(b + 16 * static_cast<int64_t>(d), 40) - 0.5f) * 36.0f;            // this seed's way with it
      if (own > 0) w += (rnd(cyc * 64 + b, salt) - 0.5f) * (6.0f + 60.0f * mut);               // and this bar's
      w += (rnd(fk, salt + 20) - 0.5f) * 90.0f * loose + (own == 0 ? 20.0f * loose : 0.0f);    // RANDOM: anything, anywhere
    } else if (loose > 0.5f && rnd(fk, salt + 20) < (loose - 0.5f) * 0.5f) continue;
    if (w < line && own < 99) continue;
    if (rnd(fk, salt + 40) * 100.0f >= static_cast<float>(get(20))) continue;                    // CHANCE, a drum at a time
    if (d == 5 && out.nnotes && out.notes[static_cast<size_t>(out.nnotes - 1)] == 4) --out.nnotes;  // the open hat, not both
    const bool main = own >= 85 && d != 4;
    out.level[static_cast<size_t>(out.nnotes)] = main ? 1.0f : std::clamp(0.38f + static_cast<float>(own) / 160.0f, 0.38f, 0.95f) * (d == 4 && b % 4 ? 0.8f : 1.0f);
    out.notes[static_cast<size_t>(out.nnotes++)] = d;
  }
  out.hit = out.nnotes > 0;
  if (!out.hit) return;
  const float acc = static_cast<float>(get(17)) / 100.0f;
  out.vel = std::clamp(static_cast<float>(get(16)) / 100.0f + (b % 4 == 0 ? acc * 0.4f : 0.0f), 0.05f, 1.0f);
  if (acc > 0.5f && b % 8 == 4) for (int j = 0; j < out.nnotes; ++j) if (const int n = out.notes[static_cast<size_t>(j)]; n == 1 || n == 6) out.notes[static_cast<size_t>(j)] += 8;  // a hard backbeat
  out.gate = 0.5f;
  out.delay = static_cast<float>(get(19)) / 100.0f * 0.25f * rnd(fk, 41);
  out.repeats = std::clamp(get(12), 0, 8);
  out.spacing = kTime[std::clamp(get(13), 0, 5)];
  out.offset = 0;
  out.pace = 1.0f + static_cast<float>(get(15)) / 200.0f;
}

GenStep Gen::at(int64_t k, int period, bool drums) const {
  GenStep out;
  if (!on() || k < 0) return out;
  if (drums && (mode() == kGenJoin || mode() == kGenReplace)) { beat(k, out); return out; }  // the other modes only need the rhythm
  if (!pulse(k)) return out;
  const int64_t fk = fold(k);
  if (rnd(fk, 21) * 100.0f >= static_cast<float>(get(20))) return out;  // CHANCE
  const int steps = std::max(1, get(1));
  const int i = static_cast<int>(k % steps);
  const int64_t cyc_start = k - i, fcyc = fold(k) / steps;
  int p = 0, n = 0;  // this pulse's number in the cycle, and how many there are
  for (int j = 0; j < steps; ++j) if (pulse(cyc_start + j)) { if (j < i) ++p; ++n; }
  out.hit = true;

  // the chord: ROOT plus the progression's step for this cycle, in the track's tuning
  const int per = drums ? 8 : std::max(1, period);
  auto deg = [&](int semis) { return drums ? semis : static_cast<int>(std::lround(static_cast<float>(semis) * static_cast<float>(per) / 12.0f)); };
  const int h = std::clamp(get(6), 0, 7);
  const int root = get(4) + deg(kProg[h][fcyc % kProgLen[h]]);
  const auto& shape = kChordShapes[std::clamp(get(5), 0, kChordShapeCount - 1)];
  std::array<int, 4> tones{};
  int nt = 1;
  tones[0] = 0;
  for (int c = 0; c < std::clamp(shape.n, 0, 3); ++c) tones[static_cast<size_t>(nt++)] = drums ? (c + 1) * 2 : deg(shape.semis[c]);
  nt = std::clamp(nt, 1, 4);
  for (int inv = 0; inv < std::clamp(get(7), 0, 7) && !drums; ++inv) {  // VOICING: inversions, lowest tone up an octave
    tones[static_cast<size_t>(inv % nt)] += per;
  }
  std::sort(tones.begin(), tones.begin() + nt);
  auto tone = [&](int idx) {  // the idx-th chord tone counting up through octaves
    const int oct = idx >= 0 ? idx / nt : -((-idx + nt - 1) / nt);
    return tones[static_cast<size_t>(wrap(idx, nt))] + oct * per;
  };

  // the melody: a PHRASE shape walked by pulse number, used MELODY% of the time, within RANGE
  const int shape_i = std::clamp(get(10), 0, 7);
  int ph = 0;
  switch (shape_i) {
    case 0: ph = p; break;
    case 1: ph = -p; break;
    case 2: ph = p < (n + 1) / 2 ? p : n - 1 - p; break;
    case 3: ph = -(p < (n + 1) / 2 ? p : n - 1 - p); break;
    case 4: ph = p / 2 + (p % 2 ? 2 : 0); break;                // ZIGZAG
    case 5: ph = p % 2 ? p / 2 + 1 : 0; break;                   // PEDAL: back to the root between steps
    case 6: for (int j = 1; j <= p; ++j) ph += rnd(fcyc * 64 + j, 31) < 0.5f ? -1 : 1; break;  // WALK
    default: ph = static_cast<int>(rnd(fk, 32) * static_cast<float>(nt * 2)); break;
  }
  const int range = get(11), span = std::max(1, std::abs(range)) * nt;
  ph = wrap(ph, span);
  if (range < 0) ph = -ph;
  const bool moves = rnd(fk, 33) * 100.0f < static_cast<float>(get(9));
  int line = moves ? ph : 0;
  if (rnd(fk, 34) * 100.0f < static_cast<float>(get(21))) line = static_cast<int>(rnd(fk, 35) * static_cast<float>(span)) * (range < 0 ? -1 : 1);  // RANDOM

  auto add = [&](int note) { if (out.nnotes < static_cast<int>(out.notes.size())) out.notes[static_cast<size_t>(out.nnotes++)] = note; };
  switch (std::clamp(get(8), 0, 4)) {
    case 0: for (int t = 0; t < nt; ++t) add(root + tone(t + line)); break;  // CHORD: the whole chord, moved by the melody
    case 1: add(root + tone(line)); break;                                    // LINE
    case 2: add(root + tone(p + line)); break;                                // UP through the chord
    case 3: add(root + tone(-p + line)); break;                               // DOWN
    default: add(root + tone(0) - per); add(root + tone(1 + line)); break;    // BASS: the root below, a line above
  }
  if (drums) for (int j = 0; j < out.nnotes; ++j) out.notes[static_cast<size_t>(j)] = wrap(out.notes[static_cast<size_t>(j)], 8);

  // the groove
  const bool strong = p == 0 || i % 4 == 0;
  const float acc = static_cast<float>(get(17)) / 100.0f;
  out.vel = std::clamp(static_cast<float>(get(16)) / 100.0f + (strong ? acc * 0.4f : 0.0f), 0.05f, 1.0f);
  if (drums && strong && acc > 0.5f) for (int j = 0; j < out.nnotes; ++j) out.notes[static_cast<size_t>(j)] += 8;  // accented voice
  out.gate = static_cast<float>(get(18)) / 100.0f;
  out.delay = static_cast<float>(get(19)) / 100.0f * 0.25f * rnd(fk, 41);
  out.repeats = std::clamp(get(12), 0, 8);
  out.spacing = kTime[std::clamp(get(13), 0, 5)];
  out.offset = get(14);
  out.pace = 1.0f + static_cast<float>(get(15)) / 200.0f;
  return out;
}

void Gen::remember(int64_t k, const GenStep& s) {
  for (int j = 0; j < s.nnotes && j < static_cast<int>(s.notes.size()); ++j) {
    played_[static_cast<size_t>(played_pos_)] = Played{k, s.notes[static_cast<size_t>(j)]};
    played_pos_ = (played_pos_ + 1) % static_cast<int>(played_.size());
  }
}

}  // namespace chisel::engine
