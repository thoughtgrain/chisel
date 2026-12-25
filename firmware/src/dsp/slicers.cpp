#include "dsp/slicers.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace magpie::dsp {

/* ---------------------------------------------------------------- finding the hits */

// Heard twice, whole and with only the top of it, so a hat over a ringing kick still counts. Each hit
// keeps how sure it is, and SENSE decides how sure is enough: turning it never listens again.
std::shared_ptr<const Cuts> find_cuts(const Sample& s) {
  constexpr size_t kHop = 64, kMostHits = 4096;
  auto out = std::make_shared<Cuts>();
  const size_t n = s.frames(), frames = n / kHop;
  std::array<std::vector<float>, 2> level;
  std::array<float, 2> top{};
  OnePole split; split.set_hz(4000);
  for (auto& v : level) v.reserve(frames);
  for (size_t f = 0; f < frames; ++f) {
    std::array<float, 2> pk{};
    for (size_t i = f * kHop; i < (f + 1) * kHop; ++i) {
      const float x = (s.l[i] + s.r[i]) * 0.5f, side = std::fabs(s.l[i] - s.r[i]) * 0.5f;
      pk[0] = std::max(pk[0], std::fabs(x) + side); pk[1] = std::max(pk[1], std::fabs(split.hp(x)) + side * 0.5f);
    }
    for (size_t b = 0; b < 2; ++b) { level[b].push_back(pk[b]); top[b] = std::max(top[b], pk[b]); }
  }
  std::array<float, 2> was{};
  const auto gap = static_cast<size_t>(0.05f * kSr / kHop);
  size_t last = 0;
  for (size_t f = 0; f < frames && out->at.size() < kMostHits; ++f) {
    float sure = 0;
    for (size_t b = 0; b < 2; ++b) {
      if (top[b] > 0.002f) {
        const float over = level[b][f] / (was[b] + top[b] * 0.02f);  // how much louder than what was there
        if (over > (b ? 1.3f : 1.5f) && level[b][f] > top[b] * 0.03f) {
          // and it stays louder: the next 12 ms against the 20 before. One spike in a noisy tail isn't a hit
          float after = 0, before = 0;
          for (size_t k = 0; k < 8; ++k) after += level[b][std::min(frames - 1, f + k)] / 8;
          for (size_t k = 2; k < 16; ++k) before += (f >= k ? level[b][f - k] : 0) / 14;
          const float stays = std::log2(after / (before + top[b] * 0.01f));
          if (stays > 0.28f) sure = std::max(sure, std::min({1.0f, std::log2(over) / 3.0f, stays / 2}) * std::sqrt(level[b][f] / top[b]));
        }
      }
      was[b] = std::max(level[b][f], was[b] * (b ? 0.98f : 0.965f));
    }
    if (sure <= 0) continue;
    if (!out->at.empty() && f - last < gap) { out->sure.back() = std::max(out->sure.back(), sure); continue; }
    last = f;
    size_t at = f * kHop;  // back to where it began: up to 6 ms, as long as it keeps getting quieter
    const float loud = std::max(level[0][f], 0.001f);
    for (size_t k = 0; k < 4 && at >= kHop; ++k) { const float before = level[0][at / kHop - 1]; if (before > loud * 0.35f || before >= level[0][at / kHop] + 1e-6f) break; at -= kHop; }
    out->at.push_back(static_cast<uint32_t>(at)); out->sure.push_back(sure);
  }
  if (!out->at.empty() && n - out->at.back() < static_cast<size_t>(0.02f * kSr) && out->at.size() > 1) { out->at.pop_back(); out->sure.pop_back(); }  // the first hit, caught early at the end of the loop
  // How bright and how loud each 5.8 ms is, so any piece can be sorted without hearing it again
  OnePole mid; mid.set_hz(1500);
  constexpr size_t kGrain = Cuts::kGrain;
  for (size_t i = 0; i + kGrain <= n; i += kGrain) {
    float e = 1e-9f, h = 0;
    for (size_t k = i; k < i + kGrain; ++k) { const float x = (s.l[k] + s.r[k]) * 0.5f, y = mid.hp(x); e += x * x; h += y * y; }
    out->energy.push_back(e); out->high.push_back(h);
  }
  return out;
}

int loop_bars(size_t frames, float bpm) {
  const double bars = static_cast<double>(frames) / static_cast<double>(kSr) * static_cast<double>(bpm) / 240.0;
  return 1 << std::clamp(static_cast<int>(std::lround(std::log2(std::max(0.01, bars)))), 0, 3);
}

SamplePtr make_init_loop() {
  static const SamplePtr made = [] {
    auto s = std::make_shared<Sample>();
    Strike k;
    Ctx c;
    k.kill();
    s->path = "(loop)";
    static constexpr struct { int step, drum; float vel; } kHits[] = {{0, 0, 1}, {2, 4, .5f}, {4, 1, .9f}, {6, 4, .5f}, {7, 0, .7f}, {8, 4, .5f}, {10, 0, .9f}, {11, 7, .5f}, {12, 1, .9f}, {14, 5, .5f}, {15, 3, .4f}};
    const auto at = [](int step) { return static_cast<size_t>(static_cast<float>(step) * kSr / 8); };
    size_t next = 0;
    while (s->l.size() < at(16)) {
      while (next < std::size(kHits) && s->l.size() + kBlock > at(kHits[next].step)) { k.note_on(kHits[next].drum, kHits[next].vel); k.note_off(kHits[next].drum); ++next; }
      std::array<float, kBlock> a{}, b{};
      k.process(a.data(), b.data(), kBlock, c);
      s->l.insert(s->l.end(), a.begin(), a.end()); s->r.insert(s->r.end(), b.begin(), b.end());
    }
    s->l.resize(at(16)); s->r.resize(at(16));
    s->cuts.put(find_cuts(*s));
    return SamplePtr(s);
  }();
  return made;
}

/* ---------------------------------------------------------------- what they share */

bool Slicing::stale(int64_t with) {
  const bool ready = sample_ && sample_->cuts.ready();
  if (sample_.get() == was_ && with == with_ && ready == ready_) return false;
  was_ = sample_.get(); with_ = with; ready_ = ready;
  return true;
}

void Slicing::cut_even(int n) {
  n_ = std::clamp(n, 1, kMax);
  const auto len = static_cast<double>(buf_l_.size());
  for (int k = 0; k < n_; ++k) piece_[static_cast<size_t>(k)] = {len * k / n_, len * (k + 1) / n_, 0, 0};
}

void Slicing::cut_hits(float sense, double move) {
  const Cuts* c = ready_ ? sample_->cuts.get() : nullptr;
  const auto len = static_cast<double>(buf_l_.size());
  int found = 0;
  if (c) {
    float first = 0, second = 0;
    for (float x : c->sure) { if (x > first) { second = first; first = x; } else second = std::max(second, x); }
    const float strict = 0.75f * (1 - sense) * (1 - sense), need = second > 0.2f ? std::min(strict, second) : strict;  // SENSE at 0 still leaves the two surest
    for (size_t k = 0; k < c->at.size() && found < kMax; ++k) if (c->sure[k] >= need) piece_[static_cast<size_t>(found++)].from = std::clamp(static_cast<double>(c->at[k]) + move, 0.0, len - 64);
  }
  if (found < 2) { cut_even(16); return; }  // a pad or a voice: nothing in it is struck
  n_ = found;
  for (int k = 0; k < n_; ++k) piece_[static_cast<size_t>(k)].to = k + 1 < n_ ? std::max(piece_[static_cast<size_t>(k)].from + 64, piece_[static_cast<size_t>(k + 1)].from) : len;
}

void Slicing::cut_as(int how, float sense, double move) {
  if (how == 0) { cut_hits(sense, move); return; }
  cut_even(2 << how);
  const auto len = static_cast<double>(buf_l_.size());
  for (int k = 0; move != 0 && k < n_; ++k) { auto& p = piece_[static_cast<size_t>(k)]; p.from = std::clamp(p.from + move, 0.0, len - 128); p.to = std::clamp(p.to + move, p.from + 64, len); }
}

void Slicing::start(Voice& vc, int piece, double rate, bool back, float l, float r, float up_ms, float down_ms) {
  const auto& p = piece_[static_cast<size_t>(piece)];
  vc = Voice{};
  vc.on = true; vc.piece = piece; vc.from = p.from; vc.to = p.to; vc.back = back; vc.rate = back ? -rate : rate;
  vc.pos = back ? p.to - 2 : p.from;  // not on the very end: that's where one going forwards stops
  vc.l = l; vc.r = r;
  vc.up = 1.0f / std::max(24.0f, ms_samples(up_ms));                  // never quite at once: half a millisecond
  vc.down = std::exp(-4.6f / std::max(48.0f, ms_samples(down_ms)));   // down to a hundredth in SMOOTH
  vc.edge = std::clamp(static_cast<double>(ms_samples(down_ms)), 88.0, (p.to - p.from) * 0.5);  // and it leaves that long before its cut
}

// The next piece is what comes next in the sample anyway: nothing to join, so it just goes on. This is
// most of a loop, and cutting it at every step for nothing is what made it sound rough.
bool Slicing::carry_on(Voice& vc, int piece, double rate, bool back, float l, float r) {
  if (!vc.on || vc.let_go || vc.back || back || vc.filling || std::fabs(vc.rate - rate) > 1e-9 || vc.l != l || vc.r != r) return false;
  const auto& p = piece_[static_cast<size_t>(piece)];
  if (piece != vc.piece + 1 || std::fabs(vc.pos - p.from) > 0.004 * static_cast<double>(kSr)) return false;
  vc.piece = piece; vc.to = p.to; vc.edge = std::min(vc.edge, (p.to - p.from) * 0.5);
  return true;
}

void Slicing::run(Voice& vc, float* l, float* r, int from, int n, int fill) {
  if (!vc.on) return;
  const auto size = buf_l_.size();
  const double tail = std::min(vc.to - vc.from, 0.08 * static_cast<double>(kSr));  // what FILL goes round: the last 80 ms
  float gone = 1;
  for (int s = from; s < n; ++s) {
    if (vc.pos >= vc.to - 1 + (vc.on_time ? 0.004 * static_cast<double>(kSr) : 0.0) || vc.pos < vc.from) {  // the end of the piece
      if (fill == kNone || vc.back || tail < 256) vc.let_go = true;
      else if (fill == kLoop) vc.pos = vc.from;
      else { vc.filling = true; vc.rate = -vc.rate; vc.pos = std::clamp(vc.pos, vc.from, vc.to - 2); }
    }
    if (vc.filling && vc.rate < 0 && vc.pos <= vc.to - tail) vc.rate = -vc.rate;  // there and back, quieter all the time
    if (vc.filling) vc.ring *= 0.99994f;
    if (vc.left >= 0 && vc.left-- == 0) vc.let_go = true;
    if (vc.let_go) vc.env *= vc.down; else vc.env = std::min(1.0f, vc.env + vc.up);
    // the end of a piece goes down with it, over SMOOTH, so the cut itself is never heard. Unless something carries it on
    gone = vc.filling || (fill != kNone && !vc.back) || vc.on_time ? 1.0f : smoothstep(std::clamp(static_cast<float>((vc.rate > 0 ? vc.to - vc.pos : vc.pos - vc.from) / (vc.edge * std::fabs(vc.rate))), 0.0f, 1.0f));
    const auto i = static_cast<size_t>(std::max(0.0, vc.pos));
    if (vc.pos >= 0 && i + 1 < size) {  // nothing before the start or after the end
      const float f = static_cast<float>(vc.pos - static_cast<double>(i)), g = vc.env * vc.ring * gone;
      l[s] += lerp(buf_l_[i], buf_l_[i + 1], f) * g * vc.l;
      r[s] += lerp(buf_r_[i], buf_r_[i + 1], f) * g * vc.r;
    }
    vc.pos += vc.rate;
    if ((vc.let_go && (vc.env < 0.001f || (gone <= 0 && !vc.filling))) || vc.ring < 0.002f) { vc.on = false; return; }
  }
}

void Slicing::picture(Visual& v, const Voice* vs, size_t nv) const {
  v.kind = Visual::Kind::Slices;
  v.effect = std::string(id());
  const auto len = static_cast<double>(std::max<size_t>(1, buf_l_.size()));
  const size_t n = buf_l_.size(), w = v.wave.size();
  for (size_t i = 0; i < w; ++i) {
    const size_t a = i * n / w, b = std::max(a + 1, (i + 1) * n / w), hop = std::max<size_t>(1, (b - a) / 48);
    float pk = 0;
    for (size_t k = a; k < std::min(b, n); k += hop) pk = std::max(pk, std::max(std::fabs(buf_l_[k]), std::fabs(buf_r_[k])));
    v.wave[i] = std::min(1.0f, pk);
  }
  v.na = std::min(n_, static_cast<int>(v.a.size()));
  for (int k = 0; k < v.na; ++k) { v.a[static_cast<size_t>(k)] = static_cast<float>(piece_[static_cast<size_t>(k)].from / len); v.b[static_cast<size_t>(k)] = static_cast<float>(piece_[static_cast<size_t>(k)].to / len); }
  v.nmark = 0; v.sel = -1;
  for (size_t k = 0; k < nv; ++k) if (vs[k].on && !vs[k].let_go && v.nmark < 8) { v.sel = vs[k].piece; v.mark[static_cast<size_t>(v.nmark++)] = static_cast<float>(vs[k].pos / len); }
}

/* ---------------------------------------------------------------- SLICER */

Slicer::Slicer() : Slicing(*params::find("slicer")) {
  slices_ = P("SLICES"); sense_ = P("SENSE"); pitch_ = P("PITCH"); play_ = P("PLAY"); level_ = P("LEVEL"); fill_ = P("FILL");
  attack_ = P("ATTACK"); fade_ = P("SMOOTH"); choke_ = P("CHOKE"); reverse_ = P("REVERSE"); velocity_ = P("VELOCITY"); move_ = P("MOVE");
}

void Slicer::cut() {
  const int how = vi(slices_);
  if (!stale(how * 1000000LL + std::lround(v(sense_)) * 1000 + std::lround(v(move_) * 4))) return;
  if (buf_l_.empty()) { n_ = 0; return; }
  cut_as(how, pct(sense_), static_cast<double>(ms_samples(1) * v(move_)));
}

void Slicer::note_on(int note, float vel) {
  cut();
  if (n_ < 1) return;
  const bool one = vi(choke_) == 0;
  for (auto& x : voices_) if (x.on && (one || x.note == note)) { x.let_go = true; x.filling = false; x.down = std::min(x.down, 0.98f); }  // out of the way in 5 ms
  auto& vc = voices_[next_++ % voices_.size()];
  const int k = ((note % n_) + n_) % n_;
  const float g = lerp(1.0f, vel, pct(velocity_));
  const bool back = flip_ != (rng_.uni() < pct(reverse_));
  start(vc, k, static_cast<double>(semis(v(pitch_))), back, g, g, v(attack_), v(fade_));
  if (vi(play_) == 2 && !back) vc.to = static_cast<double>(buf_l_.size());  // ON: from here to the end
  vc.note = note;
}

void Slicer::note_off(int note) {
  const int play = vi(play_), fill = vi(fill_);
  for (auto& x : voices_) if (x.on && x.note == note && (play != 0 || fill == kLoop)) x.let_go = true;
}

void Slicer::action(int i, bool down, float p) {
  if (i == 1 && down) flip_ = !flip_;
  if (i == 3) { if (down) note_on(0, 0.5f + p * 0.5f); else note_off(0); }
}

void Slicer::process(float* l, float* r, int n, const Ctx&) {
  cut();
  if (buf_l_.empty()) return;
  std::array<float, kBlock> a{}, b{};
  bool any = false;
  for (auto& vc : voices_) if (vc.on) {
    any = true;
    const double was = vc.rate;
    if (bend != 0) vc.rate *= static_cast<double>(semis(2 * bend));
    run(vc, a.data(), b.data(), 0, n, vi(fill_));
    if (bend != 0) vc.rate = vc.rate < 0 ? -std::fabs(was) : std::fabs(was);
  }
  if (!any) return;
  const float g = params::db_to_gain(v(level_));
  for (int s = 0; s < n; ++s) { l[s] += a[static_cast<size_t>(s)] * g; r[s] += b[static_cast<size_t>(s)] * g; }
}

/* ---------------------------------------------------------------- SHUFFLE */

Shuffle::Shuffle() : Slicing(*params::find("shuffle")) {
  swap_ = P("SWAP"); repeat_ = P("REPEAT"); reverse_ = P("REVERSE"); skip_ = P("SKIP"); level_ = P("LEVEL"); seed_ = P("SEED");
  pieces_ = P("PIECES"); bars_ = P("BARS"); keep_ = P("KEEP"); every_ = P("EVERY"); pitch_ = P("PITCH"); drop_ = P("DROP"); fill_ = P("FILL"); fade_ = P("SMOOTH");
}

void Shuffle::cut() {
  const int choice = vi(bars_), bars = choice ? 1 << (choice - 1) : loop_bars(buf_l_.size(), bpm_);
  int per = 8 << vi(pieces_);
  while (per * bars > kMax) per /= 2;  // 64 pieces at most: a longer loop gets longer ones
  per_ = per;
  if (!stale(per * 100 + bars)) return;
  if (buf_l_.empty()) { n_ = 0; return; }
  cut_even(per * bars);
  // A loop played by hand isn't on the grid. A cut with a hit close to it moves onto the hit
  const Cuts* c = ready_ ? sample_->cuts.get() : nullptr;
  const double wide = static_cast<double>(buf_l_.size()) / n_ * 0.3;
  for (int k = 0; c && k < n_; ++k) {
    auto& p = piece_[static_cast<size_t>(k)];
    const auto it = std::lower_bound(c->at.begin(), c->at.end(), static_cast<uint32_t>(std::max(0.0, p.from - wide)));
    double best = wide;
    double to = p.from;
    for (auto x = it; x != c->at.end() && *x < p.from + wide; ++x) if (const double d = std::fabs(static_cast<double>(*x) - p.from); d < best && c->sure[static_cast<size_t>(x - c->at.begin())] > 0.1f) { best = d; to = *x; }
    if (std::fabs(to - p.from) > 0.006 * static_cast<double>(kSr)) p.from = to;  // closer than 6 ms it's on the grid already
    if (k) piece_[static_cast<size_t>(k - 1)].to = std::max(piece_[static_cast<size_t>(k - 1)].from + 64, p.from);
  }
}

namespace {
float chance(uint32_t seed, int64_t k, uint32_t what) {  // 0 to 1, always the same for the same three
  uint32_t h = seed * 0x9E3779B1u ^ static_cast<uint32_t>(k) * 0x85EBCA77u ^ what * 0xC2B2AE3Du;
  h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
  return static_cast<float>(h >> 8) * (1.0f / 16777216.0f);
}
}  // namespace

Shuffle::Move Shuffle::move_at(int64_t k) const {
  Move m;
  if (n_ < 1) return m;
  const auto place = static_cast<int>(((k % n_) + n_) % n_);
  m.piece = place;
  if (plain_) return m;
  const int every = vi(every_), keep = vi(keep_), beat = std::max(1, per_ / 4);
  const int64_t kk = every >= 4 ? k : ((k % (static_cast<int64_t>(n_) << every)) + (static_cast<int64_t>(n_) << every)) % (static_cast<int64_t>(n_) << every);
  if ((keep == 1 && place % per_ == 0) || (keep == 2 && place % beat == 0) || (keep == 3 && place % (per_ / 2) == 0)) return m;  // what's kept, so there's always somewhere to stand
  const auto seed = static_cast<uint32_t>(std::lround(v(seed_)));
  if (chance(seed, kk, 1) < pct(skip_)) { m.skip = true; return m; }
  if (chance(seed, kk, 2) < pct(swap_)) {  // mostly from the same place in another beat, which keeps a kick near a kick
    const float x = chance(seed, kk, 3);
    m.piece = chance(seed, kk, 4) < 0.7f ? std::min(n_ - 1, static_cast<int>(x * static_cast<float>(n_ / beat)) * beat + place % beat) : std::min(n_ - 1, static_cast<int>(x * static_cast<float>(n_)));
  }
  if (chance(seed, kk, 5) < pct(repeat_)) { const float x = chance(seed, kk, 6); m.times = x < 0.55f ? 2 : x < 0.8f ? 3 : 4; }
  m.back = chance(seed, kk, 7) < pct(reverse_);
  m.drop = chance(seed, kk, 8) < pct(drop_);
  return m;
}

void Shuffle::note_on(int note, float vel) { cut(); held_ = note; vel_ = vel; lean_ = 0; at_ = -1; free_ = 0; }
void Shuffle::note_off(int note) { if (held_ == note) { held_ = kNone; at_ = -1; } }
void Shuffle::pressure(int note, float p) { if (held_ == note) lean_ = p; }
void Shuffle::action(int i, bool down, float p) {
  if (i == 1 && down) set(seed_, params::to_norm(spec_.params[seed_], 1 + static_cast<float>((static_cast<int>(std::lround(v(seed_))) + 36) % 99)));
  if (i == 2) plain_ = down;  // while it's held
  if (i == 3) { if (down) note_on(0, 0.5f + p * 0.5f); else note_off(0); }
}

void Shuffle::process(float* l, float* r, int n, const Ctx& c) {
  bpm_ = c.bpm;
  cut();
  if (buf_l_.empty() || n_ < 1) return;
  std::array<float, kBlock> a{}, b{};
  const bool going = c.playing || held_ != kNone;
  if (!going) { at_ = -1; for (auto& vc : voices_) vc.let_go = true; }
  const double step = 4.0 / per_, per_sample = 1.0 / static_cast<double>(c.samples_per_beat());
  int done = 0;
  while (done < n) {
    int until = n;
    if (going) {
      const double beat = (c.playing ? c.beat : free_) + done * per_sample;
      const auto k = static_cast<int64_t>(std::floor(beat / step + 1e-7));
      Move m = move_at(k);
      if (stuck()) { m = Move{}; m.piece = ((held_ % n_) + n_) % n_; m.times = lean_ > 0.85f ? 8 : lean_ > 0.55f ? 4 : lean_ > 0.25f ? 2 : 1; }  // stuck on this one, faster the harder it's leaned on
      const auto sub = static_cast<int64_t>(std::floor((beat / step - static_cast<double>(k)) * m.times + 1e-7));
      const int64_t now = k * 16 + std::min<int64_t>(sub, m.times - 1) + (m.times << 24) * 0;
      if (now != at_) {
        at_ = now; shown_ = k;
        const float g = stuck() ? lerp(0.5f, 1.0f, vel_) : 1.0f;
        const auto rate = static_cast<double>(semis(v(pitch_) + 2 * bend - (m.drop ? 12.0f : 0.0f)));
        auto& last = voices_[(next_ + voices_.size() - 1) % voices_.size()];
        if (!m.skip && sub == 0 && carry_on(last, m.piece, rate, m.back, g, g)) {}
        else {
          for (auto& vc : voices_) if (vc.on) { vc.let_go = true; vc.filling = false; }
          if (!m.skip) start(voices_[next_++ % voices_.size()], m.piece, rate, m.back, g, g, std::min(20.0f, v(fade_) * 0.12f), v(fade_));
        }
        // when what follows carries it on, it mustn't fade first
        const Move then = move_at(k + 1);
        auto& now_on = voices_[(next_ + voices_.size() - 1) % voices_.size()];
        now_on.on_time = !stuck() && m.times == 1 && !then.skip && !then.back && !then.drop && !m.drop && then.piece == m.piece + 1;
      }
      const double next = (static_cast<double>(k) + static_cast<double>(std::min<int64_t>(sub, m.times - 1) + 1) / m.times) * step;
      until = std::min(n, done + std::max(1, static_cast<int>(std::ceil((next - beat) / per_sample))));
    }
    for (auto& vc : voices_) run(vc, a.data(), b.data(), done, until, vi(fill_));
    done = until;
  }
  if (held_ != kNone) free_ += n * per_sample;
  const float g = params::db_to_gain(v(level_));
  for (int s = 0; s < n; ++s) { l[s] += a[static_cast<size_t>(s)] * g; r[s] += b[static_cast<size_t>(s)] * g; }
}

void Shuffle::visual(Visual& v) const {  // the loop in the order it's playing it: how high a block is, is how far into the sample it's from
  picture(v, voices_.data(), voices_.size());
  v.flags = 1;
  const int64_t loop = n_ > 0 ? shown_ / n_ * n_ : 0;
  for (int k = 0; k < v.na; ++k) {
    const Move m = move_at(loop + k);
    v.a[static_cast<size_t>(k)] = m.skip ? -1.0f : static_cast<float>(m.piece) / static_cast<float>(std::max(1, n_));
    v.b[static_cast<size_t>(k)] = static_cast<float>(m.times + (m.back ? 16 : 0) + (m.drop ? 32 : 0));
  }
  v.sel = v.nmark > 0 && n_ > 0 ? static_cast<int>(shown_ % n_) : -1;
  if (stuck() && v.sel >= 0 && v.sel < v.na) {  // a held pad: that piece, wherever the loop has got to
    v.a[static_cast<size_t>(v.sel)] = static_cast<float>(((held_ % n_) + n_) % n_) / static_cast<float>(n_);
    v.b[static_cast<size_t>(v.sel)] = lean_ > 0.85f ? 8 : lean_ > 0.55f ? 4 : lean_ > 0.25f ? 2 : 1;
  }
}

/* ---------------------------------------------------------------- MOSAIC */

Mosaic::Mosaic() : Slicing(*params::find("mosaic")) {
  sort_ = P("SORT"); spread_ = P("SPREAD"); rate_ = P("RATE"); size_ = P("SIZE"); level_ = P("LEVEL"); pitch_ = P("PITCH"); scatter_ = P("SCATTER"); reverse_ = P("REVERSE");
  sense_ = P("SENSE"); width_ = P("WIDTH"); attack_ = P("ATTACK"); fade_ = P("FADE"); velocity_ = P("VELOCITY");
}

void Mosaic::cut() {
  const int by = vi(sort_);
  if (!stale(by * 1000 + std::lround(v(sense_)))) return;
  if (buf_l_.empty()) { n_ = 0; return; }
  cut_hits(pct(sense_), 0);
  const Cuts* c = ready_ ? sample_->cuts.get() : nullptr;
  if (!c || c->energy.empty()) return;
  for (int k = 0; k < n_; ++k) {
    auto& p = piece_[static_cast<size_t>(k)];
    float e = 1e-9f, h = 0;
    const auto a = static_cast<size_t>(p.from) / Cuts::kGrain, b = std::min({c->energy.size(), static_cast<size_t>(p.to) / Cuts::kGrain + 1, a + 24});  // its first 140 ms say what it is
    for (size_t i = a; i < b; ++i) { e += c->energy[i]; h += c->high[i]; }
    p.bright = h / e; p.loud = e / static_cast<float>(std::max<size_t>(1, b - a));
  }
  auto less = [by](const Piece& x, const Piece& y) { return by == 0 ? x.bright < y.bright : by == 1 ? x.loud < y.loud : by == 2 ? x.to - x.from < y.to - y.from : x.from < y.from; };
  for (int i = 1; i < n_; ++i) for (int j = i; j > 0 && less(piece_[static_cast<size_t>(j)], piece_[static_cast<size_t>(j - 1)]); --j) std::swap(piece_[static_cast<size_t>(j)], piece_[static_cast<size_t>(j - 1)]);
}

void Mosaic::lay(const Hand& h) {
  if (n_ < 1) return;
  const int pad = ((h.note % 16) + 16) % 16;  // sixteen pads across however many pieces there are
  const float middle = static_cast<float>(pad) / 15.0f * static_cast<float>(n_ - 1), far = pct(spread_) * static_cast<float>(n_) * 0.5f;
  const int k = std::clamp(static_cast<int>(std::lround(middle + rng_.bi() * far)), 0, n_ - 1);
  const float pan = rng_.bi() * pct(width_), g = lerp(1.0f, h.vel, pct(velocity_)) * (1 + h.press * 0.5f);
  const float tune = v(pitch_) + 2 * bend + rng_.bi() * pct(scatter_) * 12.0f;
  auto& vc = voices_[next_++ % voices_.size()];
  start(vc, k, static_cast<double>(semis(tune)), rng_.uni() < pct(reverse_), g * std::min(1.0f, 1 - pan), g * std::min(1.0f, 1 + pan), v(attack_), v(fade_));
  vc.left = static_cast<int64_t>(std::max(0.015 * static_cast<double>(kSr), (vc.to - vc.from) * static_cast<double>(pct(size_)) / std::fabs(vc.rate)));
}

void Mosaic::note_on(int note, float vel) {
  cut();
  Hand* h = nullptr;
  for (auto& x : hands_) if (x.on && x.note == note) h = &x;
  if (!h) h = &hands_[next_hand_++ % hands_.size()];
  *h = {true, note, vel, 0, 0};
}
void Mosaic::note_off(int note) { for (auto& h : hands_) if (h.note == note) h.on = false; }
void Mosaic::pressure(int note, float p) { for (auto& h : hands_) if (h.on && h.note == note) h.press = p; }
void Mosaic::action(int i, bool down, float p) { if (i == 3) { if (down) note_on(8, 0.5f + p * 0.5f); else note_off(8); } }

void Mosaic::process(float* l, float* r, int n, const Ctx& c) {
  cut();
  if (buf_l_.empty()) return;
  const double every = static_cast<double>(params::div_beats(name_at(rate_)) * c.samples_per_beat());
  for (auto& h : hands_) {
    if (!h.on) continue;
    const double e = std::max(256.0, h.press > 0.7f ? every / 4 : h.press > 0.35f ? every / 2 : every);  // leaning asks for more of them
    h.next = std::min(h.next, e);
    h.next -= n;
    if (h.next <= -n + 0.5 || h.next < 0) { lay(h); h.next += e; }
  }
  std::array<float, kBlock> a{}, b{};
  for (auto& vc : voices_) run(vc, a.data(), b.data(), 0, n, kNone);
  const float g = params::db_to_gain(v(level_));
  for (int s = 0; s < n; ++s) { l[s] += softclip(a[static_cast<size_t>(s)] * 0.8f) * g; r[s] += softclip(b[static_cast<size_t>(s)] * 0.8f) * g; }
}

void Mosaic::visual(Visual& v) const {  // the pieces in order, each as tall as it's loud
  picture(v, voices_.data(), voices_.size());
  v.flags = 2;
  float top = 1e-9f;
  for (int k = 0; k < n_; ++k) top = std::max(top, piece_[static_cast<size_t>(k)].loud);
  for (int k = 0; k < v.na; ++k) { v.a[static_cast<size_t>(k)] = std::sqrt(piece_[static_cast<size_t>(k)].loud / top); v.b[static_cast<size_t>(k)] = 0; }
  for (const auto& vc : voices_) if (vc.on && vc.piece < v.na) v.b[static_cast<size_t>(vc.piece)] = std::max(v.b[static_cast<size_t>(vc.piece)], vc.env);
}

/* ---------------------------------------------------------------- CRUMBS */

// A place moves through the piece at SPEED, and grains start from around it at their own PITCH. They
// overlap evenly, so with nothing random the grains add up to the sample exactly as it was.
Crumbs::Crumbs() : Slicing(*params::find("crumbs")) {
  speed_ = P("SPEED"); grain_ = P("GRAIN"); spray_ = P("SPRAY"); pitch_ = P("PITCH"); level_ = P("LEVEL"); stray_ = P("STRAY"); once_ = P("AT ONCE"); drift_ = P("DRIFT");
  slices_ = P("SLICES"); sense_ = P("SENSE"); play_ = P("PLAY"); reverse_ = P("REVERSE"); width_ = P("WIDTH"); attack_ = P("ATTACK"); fade_ = P("FADE"); velocity_ = P("VELOCITY"); smooth_ = P("SMOOTH");
}

void Crumbs::cut() {
  const int how = vi(slices_);
  if (!stale(how * 1000 + std::lround(v(sense_)))) return;
  if (buf_l_.empty()) { n_ = 0; return; }
  cut_as(how, pct(sense_), 0);
}

void Crumbs::note_on(int note, float vel) {
  cut();
  if (n_ < 1) return;
  size_t to = hands_.size();
  for (size_t k = 0; k < hands_.size(); ++k) {
    if (hands_[k].on && hands_[k].note == note) { hands_[k].let_go = true; hands_[k].down = std::min(hands_[k].down, 0.995f); }
    if (!hands_[k].on) to = k;
  }
  if (to == hands_.size()) { to = next_++ % hands_.size(); for (auto& g : grains_) if (g.hand == to) g.on = false; }
  Hand h;
  h.on = true; h.note = note; h.piece = ((note % n_) + n_) % n_; h.vel = lerp(1.0f, vel, pct(velocity_));
  h.at = v(speed_) < 0 ? piece(h.piece).to - 1 : piece(h.piece).from;
  h.up = 1.0f / std::max(24.0f, ms_samples(v(attack_)));
  h.down = std::exp(-4.6f / std::max(48.0f, ms_samples(v(fade_))));
  hands_[to] = h;
}

void Crumbs::note_off(int note) {
  const bool still = frozen_ || std::fabs(v(speed_)) < 1;  // it would never get to the end of the piece
  if (vi(play_) == 0 && !still) return;
  for (auto& h : hands_) if (h.on && h.note == note) h.let_go = true;
}
void Crumbs::pressure(int note, float p) { for (auto& h : hands_) if (h.on && h.note == note) h.press = p; }
void Crumbs::action(int i, bool down, float p) {
  if (i == 1 && down) frozen_ = !frozen_;
  if (i == 3) { if (down) note_on(0, 0.5f + p * 0.5f); else note_off(0); }
}

void Crumbs::drop(size_t hand, double speed, int when) {
  Hand& h = hands_[hand];
  const auto& p = piece(h.piece);
  const float len = std::max(64.0f, ms_samples(v(grain_))), loose = std::min(1.0f, pct(spray_) + h.press * 0.5f), astray = std::min(1.0f, pct(stray_) + h.press * h.press * 0.4f);
  double at = h.at + static_cast<double>(rng_.bi() * loose) * std::min((p.to - p.from) * 0.5, 0.25 * static_cast<double>(kSr));
  if (astray > 0 && rng_.uni() < astray) {  // the same way into a piece nearby
    const int far = 1 + static_cast<int>(rng_.uni() * 2.99f), k = std::clamp(h.piece + (rng_.uni() < 0.5f ? -far : far), 0, n_ - 1);
    at = std::min(piece(k).from + (at - p.from), piece(k).to - 1);
  }
  Grain& g = grains_[next_grain_++ % grains_.size()];
  const float pan = rng_.bi() * pct(width_) * std::min(1.0f, loose * 4), many = std::max(1.0f, std::round(v(once_)));
  const bool back = rng_.uni() < pct(reverse_);
  g = Grain{};
  g.on = true; g.hand = hand;
  g.rate = static_cast<double>(semis(v(pitch_) + 2 * bend + rng_.bi() * pct(drift_) * 12.0f));
  // where the place will be, seen from the middle of the grain: so a grain and the ones over it line up at SPEED 100
  if (back) { at += static_cast<double>(len) * g.rate; g.rate = -g.rate; }
  else if (speed < 0) at -= static_cast<double>(len) * g.rate * 0.5;
  g.pos = std::clamp(at, 0.0, static_cast<double>(buf_l_.size()) - 2);
  g.step = 1.0f / len;
  // SMOOTH: two copies of a wave that don't line up cancel, and at every grain. That's the roughness.
  // So a grain may begin a little early or late, wherever it best continues the one before it.
  const Grain* was = nullptr;
  for (const auto& x : grains_) if (&x != &g && x.on && x.hand == hand && x.rate == g.rate && (!was || x.phase < was->phase)) was = &x;
  if (const float reach = pct(smooth_); reach > 0.01f && was && !back && !h.fresh) {
    constexpr int kLook = 48;
    const double wide = static_cast<double>(reach) * 0.008 * static_cast<double>(kSr), hop = 6 * g.rate, end = static_cast<double>(buf_l_.size()) - 2 - kLook * hop;
    auto at_ = [&](double q) { const auto i = static_cast<size_t>(q); const float f = static_cast<float>(q - static_cast<double>(i)); return lerp(buf_l_[i] + buf_r_[i], buf_l_[i + 1] + buf_r_[i + 1], f); };
    if (end > 0 && was->pos >= 0 && was->pos + when * was->rate < end) {
      std::array<float, kLook> old{};
      for (int q = 0; q < kLook; ++q) old[static_cast<size_t>(q)] = at_(was->pos + when * was->rate + q * hop);
      double best_at = g.pos; float best = -1e9f;
      for (int c = 0; c <= 48; ++c) {  // from where it should be, outwards: a tie stays there
        const double off = (c % 2 ? 1 : -1) * ((c + 1) / 2) * wide / 24, q0 = g.pos + off;
        if (q0 < 0 || q0 >= end) continue;
        float same = 0, all = 1e-6f;
        for (int q = 0; q < kLook; ++q) { const float x = at_(q0 + q * hop); same += x * old[static_cast<size_t>(q)]; all += x * x; }
        const float fit = same / std::sqrt(all) - static_cast<float>(c) * 1e-5f;
        if (fit > best) { best = fit; best_at = q0; }
      }
      g.pos = best_at;
    }
  }
  g.struck = h.fresh; h.fresh = false;  // the first one keeps its hit: no fade in
  const float even = many >= 2 ? 2 / many : 1.0f, mixed = many >= 2 ? std::sqrt(2 / many) : 1.0f, amp = h.vel * lerp(even, mixed, std::min(1.0f, loose * 2));
  g.l = amp * std::min(1.0f, 1 - pan); g.r = amp * std::min(1.0f, 1 + pan);
}

void Crumbs::process(float* l, float* r, int n, const Ctx&) {
  cut();
  if (buf_l_.empty() || n_ < 1) return;
  const double speed = frozen_ ? 0.0 : static_cast<double>(v(speed_)) / 100, size = static_cast<double>(buf_l_.size());
  const double gap = static_cast<double>(std::max(64.0f, ms_samples(v(grain_))) / std::max(1.0f, std::round(v(once_))));
  const int play = vi(play_);
  std::array<std::array<float, kBlock>, 6> env{};
  bool any = false;
  std::array<float, kBlock> a{}, b{};
  // Hands first: each moves its place along and drops its grains on the exact sample. A grain is
  // played from there to the end of the block here, and from the next block on below.
  auto sound = [&](Grain& g, int from) {
    const auto& e = env[g.hand];
    for (int s = from; s < n; ++s) {
      float w = 0.5f - 0.5f * std::cos(kTwoPi * g.phase);
      if (g.struck && g.phase < 0.5f) w = std::min(1.0f, g.phase / g.step * (1.0f / 24));  // half a millisecond
      const auto i = static_cast<size_t>(g.pos);
      if (g.pos >= 0 && i + 1 < buf_l_.size()) {
        const float f = static_cast<float>(g.pos - static_cast<double>(i)), x = w * e[static_cast<size_t>(s)];
        a[static_cast<size_t>(s)] += lerp(buf_l_[i], buf_l_[i + 1], f) * x * g.l;
        b[static_cast<size_t>(s)] += lerp(buf_r_[i], buf_r_[i + 1], f) * x * g.r;
      }
      g.pos += g.rate; g.phase += g.step;
      if (g.phase >= 1) { g.on = false; return; }
    }
  };
  std::array<std::pair<size_t, int>, 64> fresh{};
  size_t nfresh = 0;
  for (size_t k = 0; k < hands_.size(); ++k) {
    Hand& h = hands_[k];
    if (!h.on) continue;
    any = true;
    const auto& p = piece(h.piece);
    for (int s = 0; s < n; ++s) {
      if (h.let_go) h.env *= h.down; else h.env = std::min(1.0f, h.env + h.up);
      env[k][static_cast<size_t>(s)] = h.env;
      if (h.next <= 0) {
        if (nfresh < fresh.size() && !(h.let_go && h.env < 0.01f)) { fresh[nfresh++] = {next_grain_ % grains_.size(), s}; drop(k, speed, s); }
        h.next += gap;
      }
      h.next -= 1;
      h.at += speed;
      if (play == 2) { if (h.at >= size || h.at < 0) h.let_go = true; }
      else if (h.at >= p.to || h.at < p.from) {
        if (play == 0) { h.let_go = true; h.at = std::clamp(h.at, p.from, p.to - 1); }
        else { h.at = speed < 0 ? p.to - 1 : p.from; }  // HELD: round again
      }
    }
    if (h.let_go && h.env < 0.001f) h.on = false;
  }
  if (!any) { for (auto& g : grains_) g.on = false; return; }
  for (size_t k = 0; k < grains_.size(); ++k) {
    if (!grains_[k].on) continue;
    int from = 0;
    for (size_t q = 0; q < nfresh; ++q) if (fresh[q].first == k) from = fresh[q].second;
    sound(grains_[k], from);
  }
  const float g = params::db_to_gain(v(level_));
  for (int s = 0; s < n; ++s) { l[s] += softclip(a[static_cast<size_t>(s)]) * g; r[s] += softclip(b[static_cast<size_t>(s)]) * g; }
}

void Crumbs::visual(Visual& v) const {  // the cuts, and a dot for every grain: along is where it's reading, up is how far through it is
  picture(v, nullptr, 0);
  v.flags = 3;
  for (const auto& h : hands_) if (h.on && !h.let_go) v.sel = h.piece;
  const auto len = static_cast<float>(std::max<size_t>(1, buf_l_.size()));
  v.nmark = 0;
  for (const auto& g : grains_) if (g.on && v.nmark + 1 < static_cast<int>(v.mark.size())) { v.mark[static_cast<size_t>(v.nmark++)] = static_cast<float>(g.pos) / len; v.mark[static_cast<size_t>(v.nmark++)] = g.phase; }
}

}  // namespace magpie::dsp
