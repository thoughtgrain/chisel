#include "engine/tape.hpp"

#include <cmath>

#include "engine/engine.hpp"

namespace magpie::engine {

void tape_read(const dsp::Sample& s, double beats, double at, float& l, float& r) {
  const auto n = static_cast<int64_t>(s.frames());
  double phase = at / beats;
  phase -= std::floor(phase);
  const double pos = phase * static_cast<double>(n);
  const auto i = static_cast<int64_t>(pos);
  const auto f = static_cast<float>(pos - static_cast<double>(i));
  auto cubic = [&](const std::vector<float>& v) {
    const float a = v[static_cast<size_t>((i - 1 + n) % n)], b = v[static_cast<size_t>(i % n)], c = v[static_cast<size_t>((i + 1) % n)], d = v[static_cast<size_t>((i + 2) % n)];
    return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)));
  };
  l = cubic(s.l); r = cubic(s.r);
}

int bars_for(double pattern_beats) {
  for (int bars : {1, 2, 4, 8}) {
    const double times = bars * 4.0 / std::max(0.01, pattern_beats);
    if (times > 0.999 && std::fabs(times - std::round(times)) < 1e-6) return bars;
  }
  return 8;
}

int bars_for_file(double seconds, float bpm) {
  const double bars = seconds * static_cast<double>(bpm) / 240.0;
  return std::clamp(1 << std::max(0, static_cast<int>(std::lround(std::log2(std::max(0.5, bars))))), 1, 64);
}

/* ---------------------------------------------------------------- PRESS */

// What PRESS would take now: how many beats, and the beat it ends on.
double Engine::press_beats(int t, double* end) const {
  const auto& tr = track(t);
  const auto& h = tr.heard;
  const int64_t oldest = std::max(h.first, h.blocks - kHeardBlocks + 400);  // 400 blocks (1.2 s) of room for the audio thread to write on while we read
  const auto at = [](int64_t b) { return static_cast<size_t>(b % kHeardBlocks); };
  const double now = h.blocks > oldest ? h.beat[at(h.blocks - 1)] + h.span[at(h.blocks - 1)] : beat_ - top_;
  if (end) *end = now;
  if (press_bars > 0) return press_bars * 4.0;
  const auto& pat = tr.pattern;
  bool steps = tr.gen.v[0] != kGenOff;
  for (const auto& row : pat.rows) for (const auto& s : row) steps |= s.on;
  if (steps) return 4.0 * bars_for(static_cast<double>(pat.length) * pat.step_beats());
  // by hand: from the bar the first note fell in to the bar the last did
  double first = h.note_first, last = h.note_last;
  if (first < 0) {  // engines that play without notes (STREAM, LOOPER, slices): by ear
    int64_t a = oldest, b = h.blocks - 1;
    while (a < b && h.peak[at(a)] < 0.01f) ++a;
    while (b > a && h.peak[at(b)] < 0.01f) --b;
    if (a >= b) return tr.tape.empty() ? 8.0 : std::min(tr.tape.beats, 32.0);
    first = h.beat[at(a)]; last = h.beat[at(b)];
  }
  const double from = std::floor((first + 0.5) / 4.0) * 4.0;  // a note just ahead of the bar belongs to it
  const double played = std::max(1.0, std::ceil((last - from - 0.5) / 4.0));  // and one let go just after it doesn't start another
  int bars = 1;
  while (bars < 8 && bars < played) bars *= 2;
  if (end && now > from + bars * 4.0 && last < from + bars * 4.0 + 0.5) *end = from + bars * 4.0;  // the rest since then isn't part of it
  return bars * 4.0;
}

bool Engine::press_take(int t, Pressing& p) {
  end_take(t);
  const auto& h = track(t).heard;
  p.t = t;
  const int64_t oldest = std::max(h.first, h.blocks - kHeardBlocks + 400);
  p.last = h.blocks;
  if (p.last <= oldest) return false;
  p.beats = press_beats(t, &p.end);
  const auto at = [](int64_t b) { return static_cast<size_t>(b % kHeardBlocks); };
  while (p.last - 1 > oldest && h.beat[at(p.last - 1)] >= p.end) --p.last;
  p.from = p.last - 1;
  while (p.from > oldest && h.beat[at(p.from)] > p.end - p.beats) --p.from;
  p.heard = &h;
  p.old = track(t).tape.audio; p.old_beats = track(t).tape.beats;
  p.level = track(t).tape.level;
  p.bpm = static_cast<double>(bpm_);
  return true;
}

bool Engine::press_make(Pressing& p) {
  const double fpb = 60.0 / p.bpm * static_cast<double>(dsp::kSr);  // frames a beat
  const bool over = p.old && p.old->frames() > 1 && p.old_beats > 0;
  double beats = p.beats;
  if (over) beats = std::max(beats, p.old_beats);
  const auto take = static_cast<size_t>(std::llround(p.beats * fpb)), n = static_cast<size_t>(std::llround(beats * fpb));
  std::vector<float> l(take, 0.0f), r(take, 0.0f);
  float peak = 0;
  const auto& h = *p.heard;
  const auto total = static_cast<int64_t>(kHeardBlocks) * dsp::kBlock;
  for (int64_t b = p.from; b < p.last; ++b) {
    const auto i = static_cast<size_t>(b % kHeardBlocks);
    const double b0 = h.beat[i], sp = h.span[i];
    if (sp <= 0) continue;
    // every loop frame whose beat falls inside this block, read at the exact moment it was played
    const auto k1 = static_cast<int64_t>(std::ceil((b0 + sp) * fpb - 1e-6));
    for (auto k = static_cast<int64_t>(std::ceil(b0 * fpb - 1e-6)); k < k1; ++k) {
      if (k < 0) continue;  // the moment before the scene began
      const double beat = static_cast<double>(k) / fpb;
      if (beat <= p.end - p.beats || beat > p.end) continue;
      const double x = (beat - b0) / sp * dsp::kBlock;
      const auto j = static_cast<int64_t>(x);
      const auto f = static_cast<float>(x - static_cast<double>(j));
      const auto s0 = static_cast<size_t>((static_cast<int64_t>(i) * dsp::kBlock + j) % total);
      const size_t s1 = b + 1 < p.last || j + 1 < dsp::kBlock ? (s0 + 1) % static_cast<size_t>(total) : s0;
      const auto to = static_cast<size_t>(k % static_cast<int64_t>(take));
      l[to] = dsp::lerp(h.l[s0], h.l[s1], f); r[to] = dsp::lerp(h.r[s0], h.r[s1], f);
      peak = std::max({peak, std::fabs(l[to]), std::fabs(r[to])});
    }
  }
  if (peak < 0.001f) return false;  // nothing was played
  // where the take begins and ends (now, somewhere in the loop) its two edges are a
  // loop apart in time: a few milliseconds of crossfade keep that from clicking
  const auto seam = static_cast<size_t>(std::llround(p.end * fpb)) % take;
  const size_t w = std::min<size_t>(64, take / 4);
  const float jl = l[seam] - l[(seam + take - 1) % take], jr = r[seam] - r[(seam + take - 1) % take];
  for (size_t k = 0; k < w; ++k) {
    const float g = 0.5f * (1.0f - static_cast<float>(k) / static_cast<float>(w));
    l[(seam + k) % take] -= jl * g; r[(seam + k) % take] -= jr * g;
    l[(seam + take - 1 - k) % take] += jl * g; r[(seam + take - 1 - k) % take] += jr * g;
  }
  auto out = std::make_shared<dsp::Sample>();
  out->l.resize(n); out->r.resize(n);
  const float gain = over ? 1.0f / std::max(0.1f, p.level) : 1.0f;  // a layer goes on as loud as it was heard
  for (size_t k = 0; k < n; ++k) {
    float a = 0, b = 0;
    if (over) tape_read(*p.old, p.old_beats, static_cast<double>(k) / static_cast<double>(n) * beats, a, b);
    out->l[k] = a + l[k % take] * gain; out->r[k] = b + r[k % take] * gain;
  }
  p.made = out;
  p.made_beats = beats;
  return true;
}

void Engine::press_done(Pressing& p) {
  auto& tr = track(p.t);
  auto* src = tr.source();
  if (tr.under.size() >= kUnder) tr.under.erase(tr.under.begin());
  tr.under.push_back({p.made, tr.tape.audio, tr.tape.beats, std::move(tr.lift)});
  tr.lift = Lift{};
  tr.lift.pattern = std::make_shared<Pattern>(tr.pattern);
  tr.lift.gen_mode = tr.gen.v[0];
  tr.lift.engine = src ? std::string(src->id()) : "";
  tr.tape.was = tr.tape.audio; tr.tape.was_beats = tr.tape.beats;
  tr.tape.audio = p.made; tr.tape.beats = p.made_beats;
  ++tr.tape.layers;
  tr.tape.on = true;
  tr.tape.fade = kTapeFade;
  if (tr.tape.layers == 1) tr.tape.level = 1.0f;
  // off the engine: what's on the tape mustn't also be played
  for (const auto& q : tr.pending_off) emit(p.t, q.note, 0, false, false);
  tr.pending_on.clear(); tr.pending_off.clear();
  tr.arp.clear();
  for (auto& q : tr.leaning) q.on = false;
  release_locks(p.t);
  const int len = tr.pattern.length, speed = tr.pattern.speed;
  const float swing = tr.pattern.swing;
  tr.pattern = Pattern{};
  tr.pattern.length = len; tr.pattern.speed = speed; tr.pattern.swing = swing;
  tr.gen.v[0] = kGenOff;
  for (auto& o : rec_open_) if (o.t == p.t) o.t = -1;
  if (src && !sequenced(src) && src->id() != "empty") replace(p.t, 0, "empty");  // STREAM and LOOPER never stop by themselves
  else if (src && src->id() == "stretch") replace(p.t, 0, "empty");
  else tr.hush = kTapeFade;
  tr.heard.forget();
}

bool Engine::press(int t) {
  Pressing p;
  if (!press_take(t, p) || !press_make(p)) return false;
  press_done(p);
  return true;
}

bool Engine::lift(int t, bool* steps_back) {
  auto& tr = track(t);
  if (steps_back) *steps_back = false;
  if (tr.tape.empty()) return false;
  Under below;
  for (size_t i = tr.under.size(); i-- > 0;)
    if (tr.under[i].top == tr.tape.audio) { below = std::move(tr.under[i]); tr.under.erase(tr.under.begin() + static_cast<std::ptrdiff_t>(i)); break; }
  tr.tape.was = tr.tape.audio; tr.tape.was_beats = tr.tape.beats;
  tr.tape.audio = below.audio; tr.tape.beats = below.beats;
  tr.tape.fade = kTapeFade;
  tr.tape.layers = tr.tape.empty() ? 0 : std::max(1, tr.tape.layers - 1);
  auto* src = tr.source();
  if (tr.lift.pattern && src && src->id() == tr.lift.engine) {
    bool busy = false;  // don't write over steps made since
    for (const auto& row : tr.pattern.rows) for (const auto& s : row) busy |= s.on;
    if (!busy) { tr.pattern = *tr.lift.pattern; tr.gen.v[0] = tr.lift.gen_mode; if (steps_back) *steps_back = true; }
  }
  tr.lift = std::move(below.lift);
  return true;
}

void Engine::load_tape(int t, dsp::SamplePtr s, int bars) {
  auto& tr = track(t);
  if (!tr.tape.empty()) {
    if (tr.under.size() >= kUnder) tr.under.erase(tr.under.begin());
    tr.under.push_back({s, tr.tape.audio, tr.tape.beats, std::move(tr.lift)});
  }
  tr.tape.was = tr.tape.audio; tr.tape.was_beats = tr.tape.beats;
  tr.tape.audio = std::move(s);
  tr.tape.beats = bars * 4.0;
  tr.tape.layers = 1; tr.tape.on = true; tr.tape.level = 1.0f;
  tr.tape.fade = kTapeFade;
  tr.lift = Lift{};
}

void Engine::clear_tape(int t) {
  auto& tr = track(t);
  tr.tape.was = tr.tape.audio; tr.tape.was_beats = tr.tape.beats;
  tr.tape.audio = nullptr; tr.tape.beats = 0; tr.tape.layers = 0;
  tr.tape.fade = kTapeFade;
  tr.lift = Lift{};
}

// The tape under the engine, for one period of the song from beat to beat + beats.
void Engine::play_tape(Track& tr, float* l, float* r, int n, double beat, double beats) {
  auto& tp = tr.tape;
  if (tp.beats > 0) tp.at = std::fmod(std::max(0.0, beat), tp.beats) / tp.beats;
  const float target = tp.on ? tp.level : 0.0f;
  if (tp.empty() && tp.fade <= 0) return;
  for (int s = 0; s < n; ++s) {
    const double at = beat + beats * static_cast<double>(s) / n;
    float a = 0, b = 0;
    if (!tp.empty()) tape_read(*tp.audio, tp.beats, at, a, b);
    if (tp.fade > 0) {
      const float x = static_cast<float>(tp.fade--) / kTapeFade;
      float wa = 0, wb = 0;
      if (tp.was && tp.was->frames() > 1 && tp.was_beats > 0) tape_read(*tp.was, tp.was_beats, at, wa, wb);
      a = dsp::lerp(a, wa, x); b = dsp::lerp(b, wb, x);
    }
    tr.tape_gain += (target - tr.tape_gain) * 0.004f;
    l[s] += a * tr.tape_gain; r[s] += b * tr.tape_gain;
  }
}

}  // namespace magpie::engine
