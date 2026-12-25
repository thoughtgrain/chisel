#include "engine/bounce.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

namespace magpie::engine {

using dsp::kBlock;
using dsp::kSr;

/* ---------------------------------------------------------------- SOUND TO FILE */

bool bounce(SceneSound sound, float bpm, Bounced* out, std::atomic<int>* done, const std::atomic<bool>* stop) {
  if (sound.devices.empty()) return false;
  sound.track = 0;
  int top = 0;
  for (auto& d : sound.devices) {
    const auto* spec = params::find(d.id);
    if (!spec || spec->kind != params::DeviceKind::Source) continue;
    for (const char* k : {"TUNING", "ROOT"}) if (const int i = params::param_index(*spec, k); i >= 0) d.s.v[static_cast<size_t>(i)] = 0;
  }
  constexpr float kLongest = 6.0f;
  std::vector<std::vector<float>> l(kBounceNotes), r(kBounceNotes);
  size_t longest = static_cast<size_t>(0.4f * kSr);
  float peak = 0;
  for (int k = 0; k < kBounceNotes; ++k) {
    if (stop && stop->load()) return false;
    auto e = std::make_unique<Engine>();  // a clean one each time: no echo left from the note before
    int note = kBounceLowest + k * kBounceEvery;
    {
      auto g = e->lock();
      e->set_bpm(bpm);
      e->restore(sound);
      const auto* s = e->track(0).source();
      if (!s) return false;
      top = s->tuning() < 0 ? 60 : 0;  // SAMPLER counts from the note its sample is; the rest from their ROOT
    }
    float ol[kBlock], or_[kBlock];
    for (int b = 0; b < 40; ++b) e->render(ol, or_, nullptr, nullptr, kBlock);  // knobs that glide get where they're going
    { auto g = e->lock(); e->note_on(0, note + top, 0.8f); }
    auto &a = l[static_cast<size_t>(k)], &c = r[static_cast<size_t>(k)];
    size_t heard = 0;
    for (size_t n = 0; n < static_cast<size_t>(kLongest * kSr); n += kBlock) {
      if (stop && stop->load()) return false;
      e->render(ol, or_, nullptr, nullptr, kBlock);
      const auto& tr = e->track(0);
      a.insert(a.end(), tr.tap_l.begin(), tr.tap_l.end()); c.insert(c.end(), tr.tap_r.begin(), tr.tap_r.end());
      float pk = 0;
      for (int s = 0; s < kBlock; ++s) pk = std::max(pk, std::max(std::fabs(tr.tap_l[static_cast<size_t>(s)]), std::fabs(tr.tap_r[static_cast<size_t>(s)])));
      peak = std::max(peak, pk);
      if (pk > std::max(0.0005f, peak * 0.001f)) heard = a.size();
      else if (a.size() > heard + static_cast<size_t>(1.5f * kSr)) break;  // it's over
    }
    longest = std::max(longest, heard);
    if (done) done->store(k + 1);
  }
  if (peak < 0.001f) return false;
  const size_t fade = static_cast<size_t>(0.25f * kSr);
  longest += fade / 4;
  const float gain = peak > 0.97f ? 0.97f / peak : 1.0f;
  auto& w = out->audio;
  w.l.assign(longest * kBounceNotes, 0); w.r.assign(longest * kBounceNotes, 0);
  for (size_t k = 0; k < kBounceNotes; ++k)
    for (size_t i = 0; i < std::min(longest, l[k].size()); ++i) {
      const float g = gain * std::min(1.0f, static_cast<float>(longest - 1 - i) / static_cast<float>(fade));
      w.l[k * longest + i] = l[k][i] * g; w.r[k * longest + i] = r[k][i] * g;
    }
  out->seconds = static_cast<double>(longest) / static_cast<double>(kSr);
  return true;
}

std::string bounced_file(const std::string& name, const std::string& from, const std::string& sample, double seconds) {
  auto num = [](double x, const char* f) { char b[32]; std::snprintf(b, sizeof b, f, x); return std::string(b); };
  const double low = 130.8128 * std::exp2(kBounceLowest / 12.0);
  std::string o = "# Recorded from a track with SOUND TO FILE: " + from + ", with its effects.\n"
                  "# The recording is " + std::to_string(kBounceNotes) + " notes end to end, one every " + std::to_string(kBounceEvery) + " semitones.\n"
                  "name   " + name + "\nabout  " + (from + ", recorded").substr(0, 38) + "\nvoices 8\n\nsample SOUND from " + sample + "\n\n"
                  "knob   ATTACK  1 to 2000    start 1     ms\nknob   RELEASE 20 to 8000   start 400   ms\n"
                  "knob   TONE    200 to 18000 start 18000 hz\nknob   FORCE   0 to 100     start 50    %\n\n"
                  "# Which note is nearest to the one played. HOLD at 0 hz keeps the answer until the note ends,\n# so bending one never jumps to another recording.\nnear   = hold(";
  for (int k = 1; k < kBounceNotes; ++k) o += (k > 1 ? " + " : "") + ("(note > " + num(low * std::exp2((k * kBounceEvery - kBounceEvery / 2.0) / 12.0), "%.2f") + ")");
  o += ", 0)\nspeed  = natural * note / (" + num(low, "%.4f") + " * semitones(near * " + std::to_string(kBounceEvery) + "))\n"
       "start  = near * " + num(100.0 / kBounceNotes, "%.6f") + "\n\n# Not on into the next note's recording\nmine   = age * speed / natural < " + num(seconds - 0.01, "%.3f") + "\n\n"
       "shape  = envelope(attack, 100, 100, release) * mix(1, hit * 1.25, force / 100) * mine\n"
       "left   = lowpass(play_left(sound, speed, start), tone) * shape\nright  = lowpass(play_right(sound, speed, start), tone) * shape\n";
  return o;
}

/* ---------------------------------------------------------------- TAPE TO KIT */

namespace {
struct Piece { size_t from = 0, to = 0; float loud = 0, low = 0, mid = 0, high = 0, length = 0; int kind = -1; };

// Where something is hit. Heard twice, whole and with only the top of it, so a hat over a ringing kick still counts.
std::vector<size_t> find_hits(const dsp::Sample& s) {
  constexpr size_t kHop = 64;
  const size_t n = s.frames(), frames = n / kHop;
  std::array<std::vector<float>, 2> level;
  dsp::OnePole split; split.set_hz(4000);
  std::array<float, 2> top{};
  for (size_t f = 0; f < frames; ++f) {
    std::array<float, 2> pk{};
    for (size_t i = f * kHop; i < (f + 1) * kHop; ++i) { const float x = (s.l[i] + s.r[i]) * 0.5f, side = std::fabs(s.l[i] - s.r[i]) * 0.5f; pk[0] = std::max(pk[0], std::fabs(x) + side); pk[1] = std::max(pk[1], std::fabs(split.hp(x)) + side * 0.5f); }
    for (size_t b = 0; b < 2; ++b) { level[b].push_back(pk[b]); top[b] = std::max(top[b], pk[b]); }
  }
  std::vector<size_t> out;
  std::array<float, 2> was{};
  const auto gap = static_cast<size_t>(0.05f * kSr / kHop);
  size_t last = 0;
  bool any = false;
  for (size_t f = 0; f < frames; ++f) {
    bool hit = false;
    for (size_t b = 0; b < 2; ++b) {
      if (level[b][f] > was[b] * (b ? 1.4f : 1.9f) + top[b] * 0.045f && top[b] > 0.002f) hit = true;
      was[b] = std::max(level[b][f], was[b] * (b ? 0.98f : 0.965f));  // falls by half in about 30 ms, 50 for the top
    }
    if (!hit || (any && f - last < gap)) continue;
    last = f; any = true;
    // back to where it began: up to 6 ms, as long as it keeps getting quieter
    size_t at = f * kHop;
    const float loud = std::max(level[0][f], 0.001f);
    for (size_t k = 0; k < 4 && at >= kHop; ++k) { const float before = level[0][at / kHop - 1]; if (before > loud * 0.35f || before >= level[0][at / kHop] + 1e-6f) break; at -= kHop; }
    out.push_back(at);
  }
  return out;
}
}  // namespace

Cut cut_loop(const dsp::Sample& s) {
  Cut out;
  auto at = find_hits(s);
  while (at.size() > 1 && s.frames() - at.back() < static_cast<size_t>(0.02f * kSr)) at.pop_back();  // the first hit, caught early at the end of the loop
  if (at.empty() || s.frames() < 2) return out;
  std::vector<Piece> ps;
  for (size_t k = 0; k < at.size(); ++k) {
    Piece p;
    p.from = at[k]; p.to = std::min(k + 1 < at.size() ? at[k + 1] : s.frames(), at[k] + static_cast<size_t>(3 * kSr));
    dsp::OnePole a, b; a.set_hz(180); b.set_hz(3500);
    float e_low = 0, e_mid = 0, e_high = 0, pk = 0;
    // What was ringing just before isn't part of this hit: the last 15 ms of it, counted against the first 80
    const size_t back = std::min(p.from, static_cast<size_t>(0.015f * kSr)), warm = std::min(p.from, back + 600);
    const float weigh = back ? 0.08f * kSr / static_cast<float>(back) : 0;
    for (size_t i = p.from - warm; i < p.from; ++i) { const float x = (s.l[i] + s.r[i]) * 0.5f, lo = a.lp(x), hi = b.hp(x), mi = x - lo - hi; if (i >= p.from - back) { e_low -= lo * lo * weigh; e_mid -= mi * mi * weigh; e_high -= hi * hi * weigh; } }
    size_t still = p.from;
    for (size_t i = p.from; i < p.to; ++i) {
      const float x = (s.l[i] + s.r[i]) * 0.5f;
      if (i < p.from + static_cast<size_t>(0.08f * kSr)) { const float lo = a.lp(x), hi = b.hp(x), mi = x - lo - hi; e_low += lo * lo; e_mid += mi * mi; e_high += hi * hi; }
      pk = std::max(pk, std::fabs(x));
      if (std::fabs(x) > pk * 0.15f) still = i;
    }
    e_low = std::max(0.0f, e_low); e_mid = std::max(0.0f, e_mid); e_high = std::max(0.0f, e_high);
    const float all = e_low + e_mid + e_high + 1e-9f;
    p.loud = pk; p.low = std::sqrt(e_low / all); p.mid = std::sqrt(e_mid / all); p.high = std::sqrt(e_high / all);
    p.length = std::min(1.0f, static_cast<float>(still - p.from) / (0.25f * kSr));
    if (pk > 0.003f) ps.push_back(p);
  }
  if (ps.empty()) return out;
  // The two groups most alike become one, until what's left is different enough and there are no more than eight.
  struct Group { std::vector<size_t> in; float low = 0, mid = 0, high = 0, length = 0; };
  std::vector<Group> gs;
  for (size_t i = 0; i < ps.size(); ++i) gs.push_back({{i}, ps[i].low, ps[i].mid, ps[i].high, ps[i].length});
  auto apart = [](const Group& a, const Group& b) { const float x = a.low - b.low, y = a.mid - b.mid, z = a.high - b.high, w = (a.length - b.length) * 0.35f; return x * x + y * y + z * z + w * w; };
  while (gs.size() > 1) {
    size_t bi = 0, bj = 1; float best = 1e9f;
    for (size_t i = 0; i < gs.size(); ++i) for (size_t j = i + 1; j < gs.size(); ++j) if (const float d = apart(gs[i], gs[j]); d < best) { best = d; bi = i; bj = j; }
    if (gs.size() <= 8 && best > 0.045f) break;
    auto &a = gs[bi], &b = gs[bj];
    const auto na = static_cast<float>(a.in.size()), nb = static_cast<float>(b.in.size()), sum = na + nb;
    a.low = (a.low * na + b.low * nb) / sum; a.mid = (a.mid * na + b.mid * nb) / sum; a.high = (a.high * na + b.high * nb) / sum; a.length = (a.length * na + b.length * nb) / sum;
    a.in.insert(a.in.end(), b.in.begin(), b.in.end());
    gs.erase(gs.begin() + static_cast<long>(bj));
  }
  // Each goes on the drum it's most like, so the hats still choke and the snare still rolls. Most played first.
  std::sort(gs.begin(), gs.end(), [](const Group& a, const Group& b) { return a.in.size() > b.in.size(); });
  std::array<bool, 8> taken{};
  for (const auto& g : gs) {
    static constexpr int kLow[] = {0, 2, 7, 3, 1, 6, 5, 4}, kShort[] = {4, 5, 3, 7, 6, 2, 1, 0}, kLong[] = {5, 4, 6, 7, 3, 1, 2, 0}, kMiddle[] = {1, 6, 3, 2, 7, 5, 4, 0};
    const int* order = g.low > 0.75f ? kLow : g.high > 0.75f ? (g.length < 0.45f ? kShort : kLong) : kMiddle;
    int drum = -1;
    for (int k = 0; k < 8 && drum < 0; ++k) if (!taken[static_cast<size_t>(order[k])]) drum = order[k];
    if (drum < 0) break;
    taken[static_cast<size_t>(drum)] = true;
    // the best of them to keep: loud, and with room to ring before the next hit
    size_t best = g.in[0]; float score = -1;
    for (size_t i : g.in) { const float room = std::min(1.0f, static_cast<float>(ps[i].to - ps[i].from) / (0.4f * kSr)), sc = ps[i].loud * (0.4f + 0.6f * room); if (sc > score) { score = sc; best = i; } }
    auto smp = std::make_shared<dsp::Sample>();
    const auto& p = ps[best];
    smp->l.assign(s.l.begin() + static_cast<long>(p.from), s.l.begin() + static_cast<long>(p.to));
    smp->r.assign(s.r.begin() + static_cast<long>(p.from), s.r.begin() + static_cast<long>(p.to));
    const size_t n = smp->l.size(), in = std::min<size_t>(32, n / 4), tail = std::min<size_t>(static_cast<size_t>(0.006f * kSr), n / 4);
    for (size_t i = 0; i < in; ++i) { const float k = static_cast<float>(i) / static_cast<float>(in); smp->l[i] *= k; smp->r[i] *= k; }
    for (size_t i = 0; i < tail; ++i) { const float k = static_cast<float>(i) / static_cast<float>(tail); smp->l[n - 1 - i] *= k; smp->r[n - 1 - i] *= k; }
    out.drums[static_cast<size_t>(drum)] = smp;
    for (size_t i : g.in) out.hits.push_back({static_cast<double>(ps[i].from) / static_cast<double>(s.frames()), std::clamp(ps[i].loud / std::max(1e-6f, p.loud), 0.05f, 1.0f), drum});
    ++out.pieces;
  }
  std::sort(out.hits.begin(), out.hits.end(), [](const Hit& a, const Hit& b) { return a.at < b.at; });
  return out;
}

void write_hits(const Cut& c, double beats, Pattern* p) {
  *p = Pattern{};
  const int steps = std::clamp(static_cast<int>(std::lround(beats * 4)), 1, kSteps);
  p->length = steps;
  for (const auto& h : c.hits) {
    const double at = h.at * beats * 4;
    int k = static_cast<int>(std::lround(at));
    const int off = std::clamp(static_cast<int>(std::lround((at - k) * 24)), -12, 12);
    if (k >= steps && steps < static_cast<int>(std::lround(beats * 4))) continue;  // a loop longer than a pattern can be: the first of it
    k %= steps;
    auto& s = p->rows[static_cast<size_t>(h.drum)][static_cast<size_t>(k)];
    if (s.on && s.vel >= h.loud) continue;
    s = Step{};
    s.on = true; s.note = h.drum; s.vel = h.loud; s.micro = std::abs(off) <= 1 ? 0 : off;
  }
}

}  // namespace magpie::engine
