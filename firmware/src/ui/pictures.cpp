// Per-device pictures. Each one is drawn from the device's real parameter
// values (dsp::Visual::k, in spec order) and its live state (mark, a, b), so
// the drawing is the effect's actual behaviour rather than a symbol for it:
// filter curves are the filter's magnitude response, the compressor's curve
// is its real transfer function with the signal riding on it, and so on.
//
// Three inks only (ui/palette.hpp): kInk for what matters, kDim for context,
// kFaint for guides. No text below 11 px, and no text that repeats a value
// already shown in the parameter rows underneath.
#include "ui/pictures.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "core/params.hpp"
#include "ui/palette.hpp"
#include "ui/text.hpp"

namespace chisel::pictures {

using display::Canvas;
using display::Rect;
using dsp::Visual;
namespace P = palette;

namespace {

constexpr float kPi = 3.14159265f;

/* ------------------------------------------------------------ primitives */

void line(Canvas& c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
  for (;;) {
    c.blend(x0, y0, rgb, 255);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}
void hline(Canvas& c, int x0, int x1, int y, uint32_t rgb) { c.fill({std::min(x0, x1), y, std::abs(x1 - x0) + 1, 1}, rgb); }
void vline(Canvas& c, int x, int y0, int y1, uint32_t rgb) { c.fill({x, std::min(y0, y1), 1, std::abs(y1 - y0) + 1}, rgb); }
void dotted_h(Canvas& c, int x0, int x1, int y, uint32_t rgb) { for (int x = x0; x <= x1; x += 3) c.blend(x, y, rgb, 255); }
void dotted_v(Canvas& c, int x, int y0, int y1, uint32_t rgb) { for (int y = y0; y <= y1; y += 3) c.blend(x, y, rgb, 255); }
void outline(Canvas& c, Rect r, uint32_t rgb) {
  hline(c, r.x, r.x + r.w - 1, r.y, rgb); hline(c, r.x, r.x + r.w - 1, r.y + r.h - 1, rgb);
  vline(c, r.x, r.y, r.y + r.h - 1, rgb); vline(c, r.x + r.w - 1, r.y, r.y + r.h - 1, rgb);
}
void circle(Canvas& c, int cx, int cy, int r, uint32_t rgb) {
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    const int pts[8][2] = {{x, y}, {y, x}, {-y, x}, {-x, y}, {-x, -y}, {-y, -x}, {y, -x}, {x, -y}};
    for (const auto& p : pts) c.blend(cx + p[0], cy + p[1], rgb, 255);
    ++y;
    if (err < 0) err += 2 * y + 1; else { --x; err += 2 * (y - x) + 1; }
  }
}
void dot(Canvas& c, int cx, int cy, int r, uint32_t rgb) { c.fill({cx - r, cy - r, 2 * r + 1, 2 * r + 1}, rgb); }
// A small solid triangle pointing up (dir = -1) or down (dir = 1), apex at (x, y).
void arrow(Canvas& c, int x, int y, int dir, uint32_t rgb) {
  for (int k = 0; k < 4; ++k) hline(c, x - k, x + k, y - dir * k, rgb);
}
void label(Canvas& c, int x, int y, const std::string& s, uint32_t rgb) { text::draw(c, x, y, s, rgb, text::Font::Label); }
int label_w(const std::string& s) { return text::width(text::Font::Label, s); }

// Join f(x) for every pixel column as a line; values are already in pixels.
void trace(Canvas& c, Rect r, const std::function<float(int)>& f, uint32_t rgb, uint32_t fill = 0, int base = -1) {
  int py = 0;
  for (int i = 0; i < r.w; ++i) {
    int yy = std::clamp(static_cast<int>(std::lround(f(i))), r.y, r.y + r.h - 1);
    if (fill && base >= 0) vline(c, r.x + i, yy, base, fill);
    if (i > 0) line(c, r.x + i - 1, py, r.x + i, yy, rgb);
    py = yy;
  }
}

/* ------------------------------------------------------------ the reading */

struct Pic {
  Canvas& c;
  const Visual& v;
  Rect r;
  const params::DeviceSpec* sp;
  float k(const char* lbl, float fallback = 0) const {
    int i = sp ? params::param_index(*sp, lbl) : -1;
    return i < 0 ? fallback : v.k[static_cast<size_t>(i)];
  }
  int ki(const char* lbl, int fallback = 0) const { return static_cast<int>(std::lround(k(lbl, static_cast<float>(fallback)))); }
  const char* name(const char* lbl) const {  // the Enum/Div name a parameter shows
    int i = sp ? params::param_index(*sp, lbl) : -1;
    if (i < 0 || !sp->params[i].names) return "";
    return sp->params[i].names[std::clamp(ki(lbl), 0, sp->params[i].count - 1)];
  }
  float beats(const char* lbl) const { return params::div_beats(name(lbl)); }
  // sample zoom: is only part of the sample drawn, and where a 0-1 sample position lands across the area
  bool zoomed() const { return v.view_hi - v.view_lo < 0.999f; }
  float vu(float u) const { return (u - v.view_lo) / std::max(1e-6f, v.view_hi - v.view_lo); }
  float au(float frac) const { return v.view_lo + frac * (v.view_hi - v.view_lo); }  // area fraction back to sample position
  // log frequency, 20 Hz to 20 kHz across the area
  float fx(float hz) const { return static_cast<float>(r.x) + std::log(std::clamp(hz, 20.0f, 20000.0f) / 20.0f) / std::log(1000.0f) * static_cast<float>(r.w - 1); }
  float hz_at(int col) const { return 20.0f * std::pow(1000.0f, static_cast<float>(col) / static_cast<float>(r.w - 1)); }
  float ydb(float db, float lo, float hi) const { return static_cast<float>(r.y + r.h - 1) - (std::clamp(db, lo, hi) - lo) / (hi - lo) * static_cast<float>(r.h - 1); }
};

float db(float mag) { return 20.0f * std::log10(std::max(mag, 1e-5f)); }
// Second-order state-variable responses at ratio x = f / fc.
float svf_mag(int type, float x, float q) {
  float d = std::sqrt((1 - x * x) * (1 - x * x) + (x / q) * (x / q));
  switch (type) {
    case 1: return (x / q) / d;               // band-pass
    case 2: return x * x / d;                 // high-pass
    case 3: return std::fabs(1 - x * x) / d;  // notch
    default: return 1 / d;                    // low-pass
  }
}
float sigmoid(float x) { return 1.0f / (1.0f + std::exp(-x)); }
float softclip(float x) { return x / (1.0f + std::fabs(x)); }
// A fixed scatter for textures (never changes between frames).
float hash(int i) { uint32_t h = static_cast<uint32_t>(i) * 2654435761u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return static_cast<float>(h & 0xFFFF) / 65535.0f; }

/* ------------------------------------------------------------ filters */

void filter(Pic& p) {  // FILTER: the real response of the chosen type, cutoff riding the envelope
  const int type = p.ki("TYPE");
  const float fc = p.v.mark[1] > 0 ? p.v.mark[1] : p.k("CUTOFF", 1000);
  const float q = 0.6f + (18.0f - 0.6f) * p.k("RESO", 30) / 100.0f;
  dotted_h(p.c, p.r.x, p.r.x + p.r.w - 1, static_cast<int>(p.ydb(0, -36, 24)), P::kFaint);
  int cx = static_cast<int>(p.fx(fc));
  dotted_v(p.c, cx, p.r.y, p.r.y + p.r.h - 1, P::kDim);
  trace(p.c, p.r, [&](int i) { return p.ydb(db(svf_mag(type, p.hz_at(i) / fc, q)), -36, 24); }, P::kInk);
  static const char* kTypes[] = {"LP", "BP", "HP", "NOTCH"};
  std::string t = kTypes[std::clamp(type, 0, 3)];
  label(p.c, cx + 4 + label_w(t) < p.r.x + p.r.w ? cx + 4 : cx - 4 - label_w(t), p.r.y, t, P::kDim);
}

void lowpass(Pic& p) {  // LOWPASS: 4-pole, drawn as a solid shape so the slope reads as weight
  const float fc = p.v.mark[1] > 0 ? p.v.mark[1] : p.k("CUTOFF", 800);
  const float q = 0.6f + (18.0f - 0.6f) * p.k("RESO", 45) / 100.0f;
  const int base = p.r.y + p.r.h - 1;
  trace(p.c, p.r, [&](int i) { float x = p.hz_at(i) / fc; return p.ydb(db(svf_mag(0, x, q) * svf_mag(0, x, 0.707f)), -48, 24); }, P::kInk, P::kDim, base);
  label(p.c, p.r.x + p.r.w - label_w("24 dB/OCT"), p.r.y, "24 dB/OCT", P::kDim);
}

void comb(Pic& p) {  // COMB: the comb itself, teeth at every multiple of FREQ, drawn on a linear axis
  const float f0 = p.k("FREQ", 220) * (1.0f + p.k("LFO AMT", 0) / 100.0f * 0.3f * std::sin(2 * kPi * p.v.mark[0]));
  const float g = p.k("FDBK", 60) / 100.0f * 0.97f * (p.ki("POLARITY") == 1 ? -1.0f : 1.0f);
  const float top = 4000.0f;
  const int base = p.r.y + p.r.h - 1;
  for (int i = 0; i < p.r.w; ++i) {
    float w = 2 * kPi * (top * static_cast<float>(i) / static_cast<float>(p.r.w)) / f0;
    float re = 1 - g * std::cos(w), im = g * std::sin(w);
    float m = db(1.0f / std::sqrt(re * re + im * im));
    int yy = static_cast<int>(p.ydb(m, -10, 30));
    vline(p.c, p.r.x + i, yy, base, P::kInk);
  }
  label(p.c, p.r.x + p.r.w - label_w("0-4 kHz"), p.r.y, "0-4 kHz", P::kDim);
}

void fold(Pic& p) {  // FOLD: a sine before (faint) and after the folder, with the filter's cutoff marked below
  const float fold = p.k("FOLD", 30) / 100.0f, bias = p.k("BIAS", 0) / 100.0f;
  Rect w{p.r.x, p.r.y, p.r.w, p.r.h - 12};
  const float mid = static_cast<float>(w.y + w.h / 2), amp = static_cast<float>(w.h / 2 - 2);
  auto in = [&](int i) { return 0.9f * std::sin(2 * kPi * 2.0f * static_cast<float>(i) / static_cast<float>(w.w)); };
  trace(p.c, w, [&](int i) { return mid - in(i) * amp; }, P::kFaint);
  trace(p.c, w, [&](int i) {
    float x = in(i);
    if (fold > 0) x = std::sin((x + bias * 0.5f) * (1.0f + fold * 6.0f) * kPi * 0.5f);
    return mid - x * amp;
  }, P::kInk);
  int by = p.r.y + p.r.h - 4;
  hline(p.c, p.r.x, p.r.x + p.r.w - 1, by, P::kFaint);
  int cx = static_cast<int>(p.fx(p.k("CUTOFF", 1000)));
  p.c.fill({cx - 1, by - 5, 3, 9}, P::kInk);
}

/* ------------------------------------------------------------ EQ */

float hp2(float f, float fc) { float x = f / fc; return db(svf_mag(2, x, 0.707f)); }
float lp2(float f, float fc) { float x = f / fc; return db(svf_mag(0, x, 0.707f)); }

void eq3(Pic& p) {  // EQ: three bands filled against 0 dB, a handle on each
  const float lo = p.k("LOW", 0), mid = p.k("MID", 0), hi = p.k("HIGH", 0), mf = p.k("MID FRQ", 1000);
  const float lc = p.k("LOW CUT", 20), hc = p.k("HI CUT", 20000);
  auto curve = [&](float f) {
    float o = std::log2(f);
    float d = lo * sigmoid(-(o - std::log2(250.0f)) * 3) + hi * sigmoid((o - std::log2(4000.0f)) * 3) + mid * std::exp(-(o - std::log2(mf)) * (o - std::log2(mf)) * 1.5f);
    if (lc > 21) d += hp2(f, lc);
    if (hc < 19900) d += lp2(f, hc);
    return d;
  };
  const int zero = static_cast<int>(p.ydb(0, -18, 18));
  hline(p.c, p.r.x, p.r.x + p.r.w - 1, zero, P::kFaint);
  trace(p.c, p.r, [&](int i) { return p.ydb(curve(p.hz_at(i)), -18, 18); }, P::kInk, P::kFaint, zero);
  const float fs[3] = {250, mf, 4000};
  for (int b = 0; b < 3; ++b) {
    int x = static_cast<int>(p.fx(fs[b])), y = static_cast<int>(p.ydb(curve(fs[b]), -18, 18));
    p.c.fill({x - 3, y - 3, 7, 7}, P::kInk);
  }
}

void paraeq(Pic& p) {  // PARA EQ: two numbered bells, each with a bracket showing its width (Q)
  const float f1 = p.k("FREQ 1", 120), g1 = p.k("GAIN 1", 0), q1 = std::max(0.1f, p.k("Q 1", 0.7f));
  const float f2 = p.k("FREQ 2", 2500), g2 = p.k("GAIN 2", 0), q2 = std::max(0.1f, p.k("Q 2", 0.7f));
  const int shape = p.ki("SHAPE 1");
  auto bell = [](float f, float fc, float g, float q) { float o = std::log2(f / fc); return g * std::exp(-(o * q * 1.4f) * (o * q * 1.4f)); };
  auto band1 = [&](float f) {
    if (shape == 1) return g1 * sigmoid(-std::log2(f / f1) * 3);
    if (shape == 2) return db(svf_mag(2, f / f1, q1));
    return bell(f, f1, g1, q1);
  };
  auto curve = [&](float f) { return band1(f) + bell(f, f2, g2, q2); };
  hline(p.c, p.r.x, p.r.x + p.r.w - 1, static_cast<int>(p.ydb(0, -18, 18)), P::kFaint);
  trace(p.c, p.r, [&](int i) { return p.ydb(curve(p.hz_at(i)), -18, 18); }, P::kInk);
  const float fs[2] = {f1, f2}, qs[2] = {q1, q2};
  for (int b = 0; b < 2; ++b) {
    int x = static_cast<int>(p.fx(fs[b])), y = static_cast<int>(p.ydb(curve(fs[b]), -18, 18));
    p.c.fill({x - 3, y - 3, 7, 7}, P::kInk);  // the same handle as EQ
    if (b == 0 && shape != 0) continue;
    float half = 0.5f / qs[b];
    int xa = static_cast<int>(p.fx(fs[b] / std::exp2(half))), xb = static_cast<int>(p.fx(fs[b] * std::exp2(half)));
    int by = std::min(p.r.y + p.r.h - 2, y + 12);
    hline(p.c, xa, xb, by, P::kDim); vline(p.c, xa, by - 3, by, P::kDim); vline(p.c, xb, by - 3, by, P::kDim);
    std::string n = std::to_string(b + 1);
    label(p.c, x - label_w(n) / 2, std::max(p.r.y, y - 22), n, P::kDim);
  }
}

/* ------------------------------------------------------------ modulation */

void chorus(Pic& p) {  // CHORUS: one lane per voice, each delay wandering on its own phase; dots are now
  const int voices = std::clamp(p.ki("VOICES", 3), 1, 4);
  const float depth = p.k("DEPTH", 40) / 100.0f, ph = p.v.mark[0];
  const int lane = p.r.h / voices;
  for (int k = 0; k < voices; ++k) {
    float off = static_cast<float>(k) / static_cast<float>(voices);
    float mid = static_cast<float>(p.r.y + lane * k + lane / 2), amp = static_cast<float>(lane / 2 - 3) * std::max(0.08f, depth);
    Rect lr{p.r.x, p.r.y + lane * k, p.r.w - 8, lane};
    hline(p.c, lr.x, lr.x + lr.w, static_cast<int>(mid), P::kFaint);
    trace(p.c, lr, [&](int i) { float t = ph + off - 1.5f * static_cast<float>(lr.w - i) / static_cast<float>(lr.w); return mid - std::sin(2 * kPi * t) * amp; }, P::kDim);
    dot(p.c, lr.x + lr.w, static_cast<int>(mid - std::sin(2 * kPi * (ph + off)) * amp), 2, P::kInk);
  }
}

void flanger(Pic& p) {  // FLANGER: dense notches across the spectrum, sliding as the delay sweeps
  const float depth = p.k("DEPTH", 60) / 100.0f, fb = p.k("FDBK", 50) / 100.0f * 0.9f;
  const int dir = p.ki("DIR") == 1 ? -1 : 1;
  const float lfo = 0.5f + 0.5f * std::sin(2 * kPi * p.v.mark[0]) * static_cast<float>(dir);
  const float tau = (1.0f + depth * 6.0f * lfo) * 0.001f;
  trace(p.c, p.r, [&](int i) {
    float w = 2 * kPi * p.hz_at(i) * tau;
    float dr = 1 - fb * std::cos(w), di = fb * std::sin(w);         // 1 / (1 - fb e^-jw)
    float den = dr * dr + di * di;
    float er = std::cos(w), ei = -std::sin(w);
    float hr = 1 + (er * dr + ei * di) / den, hi = (ei * dr - er * di) / den;
    return p.ydb(db(std::sqrt(hr * hr + hi * hi) * 0.5f), -30, 12);
  }, P::kInk);
  int nx = static_cast<int>(p.fx(0.5f / tau));  // the first notch
  arrow(p.c, nx, p.r.y + (dir > 0 ? 8 : 2), dir > 0 ? 1 : -1, P::kInk);
}

void phaser(Pic& p) {  // PHASER: a few wide notches (one per two stages), filled, swinging round CENTER
  const int stages = std::clamp(p.ki("STAGES", 8), 2, 12);
  const float centre = p.k("CENTER", 800), depth = p.k("DEPTH", 50) / 100.0f;
  const float fc = centre * std::exp2(std::sin(2 * kPi * p.v.mark[0]) * depth * 2.0f);
  const int base = p.r.y + p.r.h - 1;
  trace(p.c, p.r, [&](int i) {
    float th = static_cast<float>(stages) * -2.0f * std::atan(p.hz_at(i) / fc);
    return p.ydb(db(std::fabs(std::cos(th * 0.5f))), -30, 3);
  }, P::kInk, P::kDim, base);
  dotted_v(p.c, static_cast<int>(p.fx(centre)), p.r.y, base, P::kInk);
}

void wow(Pic& p) {  // WOW: the pitch drift on top, and a steady tone underneath, its cycles bunching and spreading with it
  const float w = p.k("WOW", 30) / 100.0f, fl = p.k("FLUTTER", 20) / 100.0f, nz = p.k("NOISE", 5) / 100.0f, ph = p.v.mark[0];
  const float secs = 3.0f;
  auto drift = [&](float s) {  // pitch offset at s seconds ago, roughly -1..1
    return w * std::sin(2 * kPi * (ph - s * 0.6f)) * 0.8f + fl * 0.25f * std::sin(2 * kPi * s * 8.0f);
  };
  Rect top{p.r.x, p.r.y, p.r.w, 26};
  const float tm = static_cast<float>(top.y + top.h / 2);
  dotted_h(p.c, top.x, top.x + top.w - 1, static_cast<int>(tm), P::kFaint);
  trace(p.c, top, [&](int i) { return tm - std::clamp(drift(secs * static_cast<float>(top.w - i) / static_cast<float>(top.w)) * 2.5f, -1.0f, 1.0f) * static_cast<float>(top.h / 2 - 1); }, P::kInk);
  // the tone: phase advances faster where the tape runs fast, so its cycles visibly squeeze and stretch
  Rect tone{p.r.x, p.r.y + 34, p.r.w, p.r.h - 34};
  const float mid = static_cast<float>(tone.y + tone.h / 2), amp = static_cast<float>(tone.h / 2 - 2);
  std::vector<float> phase(static_cast<size_t>(tone.w));
  float acc = 0;
  for (int i = 0; i < tone.w; ++i) {
    acc += (1.0f + std::clamp(drift(secs * static_cast<float>(tone.w - i) / static_cast<float>(tone.w)) * 1.6f, -0.7f, 0.7f)) * 10.0f / static_cast<float>(tone.w);
    phase[static_cast<size_t>(i)] = acc;
  }
  trace(p.c, tone, [&](int i) { return mid - std::sin(2 * kPi * 10.0f * static_cast<float>(i) / static_cast<float>(tone.w)) * amp; }, P::kFaint);
  trace(p.c, tone, [&](int i) { return mid - std::sin(2 * kPi * phase[static_cast<size_t>(i)]) * amp + (hash(i) - 0.5f) * nz * 10.0f; }, P::kInk);
}

void keyboard(Pic& p, Rect kb, int from, int to) {  // 4 octaves, semitone 24 in the middle
  static const bool black[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
  int whites = 0;
  for (int s = 0; s <= 48; ++s) if (!black[s % 12]) ++whites;
  const float ww = static_cast<float>(kb.w) / static_cast<float>(whites);
  auto key_x = [&](int s, bool& is_black) {
    int wi = 0;
    for (int k = 0; k < s; ++k) if (!black[k % 12]) ++wi;
    is_black = black[s % 12];
    return static_cast<float>(kb.x) + static_cast<float>(wi) * ww - (is_black ? ww * 0.3f : 0.0f);
  };
  for (int s = 0; s <= 48; ++s) {
    bool b; float x = key_x(s, b);
    if (!b) {
      Rect k{static_cast<int>(x), kb.y, static_cast<int>(ww) - 1, kb.h};
      if (s == to) p.c.fill(k, P::kInk); else outline(p.c, k, P::kFaint);
      if (s == from) p.c.fill({k.x + k.w / 2 - 1, k.y + k.h - 7, 3, 3}, s == to ? P::kBg : P::kInk);
    }
  }
  for (int s = 0; s <= 48; ++s) {
    bool b; float x = key_x(s, b);
    if (b) {
      Rect k{static_cast<int>(x), kb.y, static_cast<int>(ww * 0.6f), kb.h * 6 / 10};
      p.c.fill(k, s == to ? P::kInk : P::kDim);
      if (s == from) p.c.fill({k.x + k.w / 2 - 1, k.y + k.h - 6, 3, 3}, P::kBg);
    }
  }
}

void pitch(Pic& p) {  // PITCH: where the input note lands on a keyboard, and the grain window size
  const float st = p.k("TUNE", 12) + p.k("FINE", 0) * 0.01f;
  const int to = std::clamp(24 + static_cast<int>(std::lround(st)), 0, 48);
  Rect kb{p.r.x, p.r.y + 30, p.r.w, p.r.h - 30};
  keyboard(p, kb, 24, to);
  // the jump, as an arc over the keys
  const float ww = static_cast<float>(kb.w) / 29.0f;
  auto cx = [&](int s) { static const int wi[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6}; return kb.x + static_cast<int>((static_cast<float>(s / 12 * 7 + wi[s % 12]) + 0.5f) * ww); };
  int x0 = cx(24), x1 = cx(to);
  hline(p.c, x0, x1, kb.y - 6, P::kInk); vline(p.c, x0, kb.y - 6, kb.y - 2, P::kInk);
  arrow(p.c, x1, kb.y - 2, 1, P::kInk);
  // grain window: wider humps for a longer window
  const float win = p.k("WINDOW", 40) / 100.0f;
  const int hw = 10 + static_cast<int>(win * 26);
  for (int g = 0; g < 3; ++g) {
    int gx = p.r.x + p.r.w - (3 - g) * (hw / 2) - hw / 2 - 2;
    Rect gr{gx, p.r.y, hw, 16};
    trace(p.c, gr, [&](int i) { return static_cast<float>(gr.y + gr.h - 1) - std::sin(kPi * static_cast<float>(i) / static_cast<float>(gr.w - 1)) * static_cast<float>(gr.h - 2); }, g == 1 ? P::kInk : P::kDim);
  }
}

void shifter(Pic& p) {  // SHIFTER: the last 16 shifts as a staircase, the band DEPTH allows, the newest bright
  const float base = p.k("SHIFT", 0), depth = p.k("DEPTH", 0) / 100.0f * 12.0f;
  auto y = [&](float s) { return p.ydb(s, -26, 26); };
  for (int s = -24; s <= 24; s += 12) dotted_h(p.c, p.r.x, p.r.x + p.r.w - 1, static_cast<int>(y(static_cast<float>(s))), P::kFaint);
  if (depth > 0) {
    int ya = static_cast<int>(y(base + depth)), yb = static_cast<int>(y(base - depth));
    for (int yy = ya; yy <= yb; yy += 2) hline(p.c, p.r.x, p.r.x + p.r.w - 1, yy, P::kFaint);
  }
  const int cw = p.r.w / 16;
  int py = -1;
  for (int i = 0; i < 16; ++i) {
    int yy = static_cast<int>(y(base + p.v.b[static_cast<size_t>(i)]));
    int x = p.r.x + i * cw;
    if (py >= 0) vline(p.c, x, py, yy, P::kDim);
    p.c.fill({x, yy - 1, cw, 3}, i == 15 ? P::kInk : P::kDim);
    py = yy;
  }
}

/* ------------------------------------------------------------ dynamics */

void gate(Pic& p) {  // GATE: the 16-step pattern, each open step as wide as DUTY, the playhead under it
  static constexpr uint16_t kPatterns[8] = {0xAAAA, 0x8888, 0xEEEE, 0xA5A5, 0x9249, 0xF0F0, 0xB6DB, 0xDB6D};
  const uint16_t pat = kPatterns[std::clamp(p.ki("PATTERN"), 0, 7)];
  const float duty = p.k("DUTY", 50) / 100.0f, depth = p.k("DEPTH", 100) / 100.0f, beats = std::max(0.01f, p.beats("RATE"));
  const int step = static_cast<int>(std::floor(p.v.mark[2] / beats)) % 16;
  const int cw = p.r.w / 16, ch = 30;
  for (int i = 0; i < 16; ++i) {
    Rect cell{p.r.x + i * cw, p.r.y, cw - 3, ch};
    bool on = (pat >> (15 - i)) & 1;
    outline(p.c, cell, on ? P::kDim : P::kFaint);
    if (on) p.c.fill({cell.x, cell.y, std::max(2, static_cast<int>(static_cast<float>(cell.w) * duty)), cell.h}, i == step ? P::kInk : P::kDim);
    if (i == step) p.c.fill({cell.x, cell.y + ch + 3, cell.w, 3}, P::kInk);
  }
  // the gain the gate applies over the bar
  Rect env{p.r.x, p.r.y + ch + 12, p.r.w, p.r.h - ch - 12};
  const float hi = static_cast<float>(env.y + 1), lo = static_cast<float>(env.y + env.h - 1);
  trace(p.c, env, [&](int i) {
    float pos = static_cast<float>(i) / static_cast<float>(cw);
    int s = static_cast<int>(pos);
    bool open = ((pat >> (15 - std::clamp(s, 0, 15))) & 1) && (pos - static_cast<float>(s)) < duty;
    return open ? hi : hi + (lo - hi) * depth;
  }, P::kInk);
}

void transient(Pic& p) {  // TRANSIENT: one drum hit before (filled) and after the shaping (line)
  const float att = p.k("ATTACK", 30) / 100.0f, sus = p.k("SUSTAIN", -10) / 100.0f;
  const int base = p.r.y + p.r.h - 1;
  auto env = [](float t) { return (1 - std::exp(-t / 0.002f)) * std::exp(-t / 0.18f); };
  auto shaped = [&](float t) {
    float tr = std::exp(-t / 0.03f);
    return env(t) * std::max(0.05f, 1.0f + att * tr) * (1.0f + sus * (1.0f - tr) * 0.7f);
  };
  auto y = [&](float a) { return static_cast<float>(base) - std::clamp(a / 1.6f, 0.0f, 1.0f) * static_cast<float>(p.r.h - 2); };
  auto t_at = [&](int i) { return 0.6f * static_cast<float>(i) / static_cast<float>(p.r.w); };
  for (int i = 0; i < p.r.w; ++i) vline(p.c, p.r.x + i, static_cast<int>(y(env(t_at(i)))), base, P::kFaint);
  trace(p.c, p.r, [&](int i) { return y(shaped(t_at(i))); }, P::kInk);
  int split = p.r.x + static_cast<int>(0.03f / 0.6f * static_cast<float>(p.r.w)) + 6;
  dotted_v(p.c, split, p.r.y, base, P::kDim);
  label(p.c, split + 4, p.r.y, "BODY", P::kDim);
  label(p.c, p.r.x, p.r.y, "HIT", P::kDim);
}

void comp(Pic& p) {  // COMP: the transfer curve with the signal riding it, and the gain reduction over time
  static constexpr float kRatios[5] = {1.5f, 2, 4, 8, 20};
  const float th = p.k("THRESH", -18), ratio = kRatios[std::clamp(p.ki("RATIO", 2), 0, 4)], knee = p.k("KNEE", 6);
  const int sz = p.r.h;
  Rect g{p.r.x, p.r.y, sz, sz};
  outline(p.c, g, P::kFaint);
  line(p.c, g.x, g.y + g.h - 1, g.x + g.w - 1, g.y, P::kFaint);  // 1:1
  auto out = [&](float in) {
    float over = in - th;
    if (over > knee * 0.5f) return in - over * (1 - 1 / ratio);
    if (over > -knee * 0.5f && knee > 0) { float k = over + knee * 0.5f; return in - (1 - 1 / ratio) * k * k / (2 * knee); }
    return in;
  };
  auto px = [&](float d) { return g.x + static_cast<int>((std::clamp(d, -60.0f, 0.0f) + 60) / 60 * static_cast<float>(g.w - 1)); };
  auto py = [&](float d) { return g.y + g.h - 1 - static_cast<int>((std::clamp(d, -60.0f, 0.0f) + 60) / 60 * static_cast<float>(g.h - 1)); };
  trace(p.c, g, [&](int i) { return static_cast<float>(py(out(-60.0f + 60.0f * static_cast<float>(i) / static_cast<float>(g.w - 1)))); }, P::kInk);
  dotted_v(p.c, px(th), g.y, g.y + g.h - 1, P::kDim);
  const float lvl = p.v.mark[5];
  if (lvl > -60) dot(p.c, px(lvl), py(out(lvl)), 3, P::kInk);
  // gain reduction history: bars hanging from the top, deeper = more squash
  Rect h{g.x + g.w + 10, p.r.y + 14, p.r.w - g.w - 10, p.r.h - 14};
  hline(p.c, h.x, h.x + h.w - 1, h.y, P::kFaint);
  for (int i = 0; i < 64; ++i) {
    float in = p.v.a[static_cast<size_t>(i)], o = p.v.b[static_cast<size_t>(i)];
    float red = in > 1e-4f ? std::clamp(-db(o / in), 0.0f, 24.0f) : 0.0f;
    int x = h.x + i * h.w / 64, bh = static_cast<int>(red / 24.0f * static_cast<float>(h.h - 1));
    if (bh > 0) p.c.fill({x, h.y + 1, std::max(1, h.w / 64 - 1), bh}, i == 63 ? P::kInk : P::kDim);
  }
  char b[24];
  std::snprintf(b, sizeof b, "GR %.1f dB", static_cast<double>(p.v.mark[1]));
  label(p.c, h.x, p.r.y - 2, b, P::kInk);
}

/* ------------------------------------------------------------ dirt */

void crush(Pic& p) {  // CRUSH: a 440 Hz sine as the converter sees it: held samples, coarse steps
  const float levels = std::exp2(p.k("BITS", 8) - 1.0f), rate = std::max(100.0f, p.k("RATE", 11000));
  const float cycles = 2.5f, dur = cycles / 440.0f;
  const float hold = static_cast<float>(p.r.w) / std::max(1.0f, rate * dur);  // pixels per held sample
  const float mid = static_cast<float>(p.r.y + p.r.h / 2), amp = static_cast<float>(p.r.h / 2 - 3);
  auto sine = [&](float i) { return std::sin(2 * kPi * cycles * i / static_cast<float>(p.r.w)); };
  if (levels <= 16) for (int l = static_cast<int>(-levels); l <= static_cast<int>(levels); ++l) dotted_h(p.c, p.r.x, p.r.x + p.r.w - 1, static_cast<int>(mid - static_cast<float>(l) / levels * amp), P::kFaint);
  trace(p.c, p.r, [&](int i) { return mid - sine(static_cast<float>(i)) * amp; }, P::kFaint);
  trace(p.c, p.r, [&](int i) {
    float held = std::floor(static_cast<float>(i) / hold) * hold;
    return mid - std::round(sine(held) * levels) / levels * amp;
  }, P::kInk);
}

void shaper(Pic& p) {  // SHAPER: the curve on the left, what it does to a sine on the right
  const int shape = p.ki("SHAPE");
  const float drive = 1.0f + p.k("DRIVE", 40) / 100.0f * 10.0f, bias = p.k("BIAS", 0) / 100.0f * 0.5f;
  auto f = [&](float x) {
    float in = (x + bias) * drive, y;
    switch (shape) {
      case 1: y = std::clamp(in, -1.0f, 1.0f); break;
      case 2: y = std::sin(in * 0.5f * kPi); break;
      case 3: y = std::sin(in); break;
      default: y = softclip(in); break;
    }
    return y - softclip(bias * drive);
  };
  const int sz = p.r.h;
  Rect g{p.r.x, p.r.y, sz, sz};
  outline(p.c, g, P::kFaint);
  hline(p.c, g.x, g.x + g.w - 1, g.y + g.h / 2, P::kFaint); vline(p.c, g.x + g.w / 2, g.y, g.y + g.h - 1, P::kFaint);
  float peak = 0.01f;
  for (int i = 0; i < 64; ++i) peak = std::max(peak, std::fabs(f(-1.0f + 2.0f * static_cast<float>(i) / 63.0f)));
  trace(p.c, g, [&](int i) { return static_cast<float>(g.y + g.h / 2) - f(-1.0f + 2.0f * static_cast<float>(i) / static_cast<float>(g.w - 1)) / peak * static_cast<float>(g.h / 2 - 2); }, P::kInk);
  Rect w{g.x + g.w + 12, p.r.y, p.r.w - g.w - 12, p.r.h};
  const float mid = static_cast<float>(w.y + w.h / 2), amp = static_cast<float>(w.h / 2 - 3);
  auto s = [&](int i) { return 0.95f * std::sin(2 * kPi * 2.0f * static_cast<float>(i) / static_cast<float>(w.w)); };
  trace(p.c, w, [&](int i) { return mid - s(i) * amp; }, P::kFaint);
  trace(p.c, w, [&](int i) { return mid - f(s(i)) / peak * amp; }, P::kInk);
}

/* ------------------------------------------------------------ delays */

void delay(Pic& p) {  // DELAY: crisp repeats on a time line, left above and right below; PING alternates
  const float fb = p.k("FDBK", 40) / 100.0f * 0.95f, wet = p.k("WET", 30) / 100.0f;
  const int spread = p.ki("SPREAD", 1);
  const float t = std::max(0.0625f, p.beats("TIME"));
  const float span = std::max(t * 8.0f, 2.0f);  // beats shown
  const int mid = p.r.y + p.r.h / 2, half = p.r.h / 2 - 2;
  hline(p.c, p.r.x + 10, p.r.x + p.r.w - 1, mid, P::kFaint);
  label(p.c, p.r.x, p.r.y, "L", P::kDim);
  label(p.c, p.r.x, p.r.y + p.r.h - 16, "R", P::kDim);
  for (int i = 0; i < 32; ++i) {
    float at = static_cast<float>(i) * t;
    if (at > span) break;
    int x = p.r.x + 12 + static_cast<int>(at / span * static_cast<float>(p.r.w - 16));
    float a = i == 0 ? 1.0f : std::pow(fb, static_cast<float>(i - 1)) * (0.5f + 0.5f * wet);
    float level = std::clamp((db(a) + 36.0f) / 36.0f, 0.0f, 1.0f);  // in dB, so quiet repeats still show
    if (level <= 0) continue;
    int hh = std::max(1, static_cast<int>(level * static_cast<float>(half)));
    uint32_t ink = i == 0 ? P::kDim : P::kInk;
    bool left = spread != 1 || i == 0 || i % 2 == 1, right = spread != 1 || i == 0 || i % 2 == 0;
    int dx = spread == 2 && i > 0 ? 3 : 0;
    if (left) p.c.fill({x, mid - hh, 5, hh}, ink);
    if (right) p.c.fill({x + dx, mid + 1, 5, hh}, ink);
  }
}

void tapedly(Pic& p) {  // TAPE DLY: each repeat duller and wider than the last, drifting with the wow
  const float fb = p.k("FDBK", 55) / 100.0f * 0.95f, age = p.k("AGE", 30) / 100.0f, wowv = p.k("WOW", 20) / 100.0f;
  const float t = std::max(0.0625f, p.beats("TIME"));
  const float span = std::max(t * 7.0f, 2.0f);
  const int base = p.r.y + p.r.h - 1;
  hline(p.c, p.r.x, p.r.x + p.r.w - 1, base, P::kFaint);
  for (int i = 0; i < 24; ++i) {
    float at = static_cast<float>(i) * t;
    if (at > span) break;
    float cx = static_cast<float>(p.r.x + 4) + at / span * static_cast<float>(p.r.w - 8) + (i ? wowv * 6.0f * std::sin(static_cast<float>(i) * 2.1f + p.v.mark[0] * 6.28f) : 0.0f);
    float a = i == 0 ? 1.0f : std::pow(fb, static_cast<float>(i - 1)) * 0.9f;
    float width = 1.5f + static_cast<float>(i) * (1.0f + age * 3.0f);  // softer with every pass
    int x0 = static_cast<int>(cx - width * 2.5f), x1 = static_cast<int>(cx + width * 2.5f);
    int py = base;
    for (int x = x0; x <= x1; ++x) {
      float d = (static_cast<float>(x) - cx) / width;
      int yy = base - static_cast<int>(a * std::exp(-d * d * 0.5f) * static_cast<float>(p.r.h - 4));
      if (x >= p.r.x && x < p.r.x + p.r.w) {
        vline(p.c, x, yy, base, i == 0 ? P::kFaint : P::kDim);
        if (x > x0) line(p.c, x - 1, py, x, yy, P::kInk);
      }
      py = yy;
    }
  }
}

/* ------------------------------------------------------------ reverbs */

void room(Pic& p) {  // ROOM: a floor plan, the direct sound and its first reflections off each wall
  const float size = p.k("SIZE", 30) / 100.0f, early = p.k("EARLY", 60) / 100.0f;
  const int w = 120 + static_cast<int>(size * static_cast<float>(p.r.w - 124)), h = 40 + static_cast<int>(size * static_cast<float>(p.r.h - 42));
  Rect rm{p.r.x + (p.r.w - w) / 2, p.r.y + (p.r.h - h) / 2, w, h};
  outline(p.c, rm, P::kInk);
  outline(p.c, {rm.x + 1, rm.y + 1, rm.w - 2, rm.h - 2}, P::kInk);
  const int sx = rm.x + rm.w / 4, sy = rm.y + rm.h * 2 / 3, lx = rm.x + rm.w * 3 / 4, ly = rm.y + rm.h / 3;
  // image sources: reflect the source in each wall; the path bounces where the line crosses it
  struct Wall { int ix, iy; } walls[4] = {{sx, 2 * rm.y - sy}, {sx, 2 * (rm.y + rm.h) - sy}, {2 * rm.x - sx, sy}, {2 * (rm.x + rm.w) - sx, sy}};
  const int count = 1 + static_cast<int>(early * 3.99f);
  for (int k = 0; k < count; ++k) {
    float t;
    int bx, by;
    if (k < 2) { int wy = k == 0 ? rm.y : rm.y + rm.h - 1; t = static_cast<float>(wy - walls[k].iy) / static_cast<float>(ly - walls[k].iy); bx = walls[k].ix + static_cast<int>(t * static_cast<float>(lx - walls[k].ix)); by = wy; }
    else { int wx = k == 2 ? rm.x : rm.x + rm.w - 1; t = static_cast<float>(wx - walls[k].ix) / static_cast<float>(lx - walls[k].ix); by = walls[k].iy + static_cast<int>(t * static_cast<float>(ly - walls[k].iy)); bx = wx; }
    line(p.c, sx, sy, bx, by, P::kDim); line(p.c, bx, by, lx, ly, P::kDim);
  }
  line(p.c, sx, sy, lx, ly, P::kInk);
  p.c.fill({sx - 3, sy - 3, 7, 7}, P::kInk);
  circle(p.c, lx, ly, 4, P::kInk);
}

void plate(Pic& p) {  // PLATE: a hung metal sheet in perspective with its vibration pattern; METAL adds modes
  const float metal = p.k("METAL", 40) / 100.0f, decay = p.k("DECAY", 2) / 10.0f;
  const int m = 2 + static_cast<int>(metal * 6), n = 1 + static_cast<int>(metal * 4);
  const float x0 = static_cast<float>(p.r.x + 46), x1 = static_cast<float>(p.r.x + p.r.w - 16), y0 = static_cast<float>(p.r.y + 10), y1 = static_cast<float>(p.r.y + p.r.h - 4), skew = 30;
  auto pt = [&](float u, float w) { return std::pair<int, int>{static_cast<int>(x0 - skew * w + (x1 - x0) * u), static_cast<int>(y0 + (y1 - y0) * w)}; };
  auto seg = [&](float u0, float w0, float u1, float w1, uint32_t ink) { auto a = pt(u0, w0), b = pt(u1, w1); line(p.c, a.first, a.second, b.first, b.second, ink); };
  for (int i = 1; i < m; ++i) seg(static_cast<float>(i) / static_cast<float>(m), 0, static_cast<float>(i) / static_cast<float>(m), 1, P::kDim);
  for (int j = 1; j <= n; ++j) seg(0, static_cast<float>(j) / static_cast<float>(n + 1), 1, static_cast<float>(j) / static_cast<float>(n + 1), P::kDim);
  seg(0, 0, 1, 0, P::kInk); seg(1, 0, 1, 1, P::kInk); seg(1, 1, 0, 1, P::kInk); seg(0, 1, 0, 0, P::kInk);
  // springs from the frame to the top corners
  for (float u : {0.0f, 1.0f}) { auto a = pt(u, 0); for (int k = 0; k < 4; ++k) line(p.c, a.first + (k % 2 ? 2 : -2), a.second - 2 * k - 2, a.first + (k % 2 ? -2 : 2), a.second - 2 * k - 4, P::kDim); }
  // decay as a small fading bar at the left
  Rect d{p.r.x, p.r.y + 10, 8, p.r.h - 14};
  int filled = static_cast<int>(std::clamp(decay, 0.05f, 1.0f) * static_cast<float>(d.h));
  outline(p.c, d, P::kFaint);
  p.c.fill({d.x, d.y + d.h - filled, d.w, filled}, P::kDim);
}

void reverb(Pic& p) {  // REVERB: the impulse response: pre-delay gap, a few early reflections, a dense tail
  const float dec = std::max(0.1f, p.k("DECAY", 3.5f)), pre = p.k("PRE DLY", 20) / 1000.0f, damp = p.k("DAMP", 30) / 100.0f;
  const float span = std::max(1.0f, dec * 1.2f);
  const int base = p.r.y + p.r.h - 1;
  auto x_at = [&](float t) { return p.r.x + static_cast<int>(t / span * static_cast<float>(p.r.w - 1)); };
  hline(p.c, p.r.x, p.r.x + p.r.w - 1, base, P::kFaint);
  vline(p.c, p.r.x, p.r.y, base, P::kInk);  // the dry hit
  for (int k = 0; k < 6; ++k) {
    float t = pre + 0.004f + 0.01f * static_cast<float>(k) * (1 + hash(k));
    int hh = static_cast<int>((0.75f - 0.08f * static_cast<float>(k)) * static_cast<float>(p.r.h));
    vline(p.c, x_at(t), base - hh, base, P::kInk);
  }
  for (int i = 0; i < p.r.w; i += 2) {
    float t = static_cast<float>(i) / static_cast<float>(p.r.w - 1) * span;
    if (t < pre + 0.06f) continue;
    float env = std::exp(-6.9f * (t - pre) / dec);
    float hh = env * (0.25f + 0.35f * hash(i)) * (1.0f - damp * 0.5f * hash(i + 999));
    vline(p.c, p.r.x + i, base - static_cast<int>(hh * static_cast<float>(p.r.h)), base, P::kDim);
  }
  trace(p.c, {x_at(pre + 0.06f), p.r.y, p.r.x + p.r.w - x_at(pre + 0.06f), p.r.h}, [&](int i) {
    float t = pre + 0.06f + static_cast<float>(i) / static_cast<float>(p.r.w - 1) * span;
    return static_cast<float>(base) - std::exp(-6.9f * (t - pre) / dec) * 0.6f * static_cast<float>(p.r.h);
  }, P::kInk);
}

void ambient(Pic& p) {  // AMBIENT: slow overlapping swells on a long horizon; SHIMMER rises out of them
  const float shim = p.k("SHIMMER", 30) / 100.0f, size = p.k("SIZE", 100) / 100.0f;
  const bool frozen = p.ki("FREEZE") == 1;
  const int base = p.r.y + p.r.h - 1;
  const float drift = frozen ? 0.0f : p.v.mark[2] * 0.02f;
  auto swell = [&](int i, int k) {
    float c0 = std::fmod(0.15f + 0.23f * static_cast<float>(k) + drift, 1.2f) - 0.1f;
    float x = static_cast<float>(i) / static_cast<float>(p.r.w) - c0;
    float wdt = 0.12f + 0.1f * size;
    return (0.45f + 0.2f * hash(k)) * std::exp(-x * x / (2 * wdt * wdt));
  };
  for (int k = 0; k < 5; ++k)
    trace(p.c, p.r, [&](int i) { return static_cast<float>(base) - swell(i, k) * static_cast<float>(p.r.h - 20); }, k % 2 ? P::kDim : P::kInk);
  const int sparks = static_cast<int>(shim * 40);
  for (int s = 0; s < sparks; ++s) {  // octave layers: three rows of rising points
    int layer = s % 3;
    float u = std::fmod(hash(s) + drift * 2, 1.0f);
    int x = p.r.x + static_cast<int>(u * static_cast<float>(p.r.w - 2));
    int yy = p.r.y + 2 + layer * 7 + static_cast<int>(hash(s + 50) * 4);
    p.c.fill({x, yy, 2, 2}, layer == 0 ? P::kInk : P::kDim);
  }
  if (frozen) {
    const std::string t = "FROZEN";
    int tw = label_w(t);
    p.c.fill({p.r.x + p.r.w - tw - 8, p.r.y + p.r.h / 2 - 9, tw + 8, 18}, P::kInk);
    label(p.c, p.r.x + p.r.w - tw - 4, p.r.y + p.r.h / 2 - 8, t, P::kBg);
  }
}

/* ------------------------------------------------------------ sample engines */

// Peak bars (the base waveform), clipped to [x0, x1) of the area, inked by `ink(i)`.
void peaks(Canvas& c, const Visual& v, Rect r, const std::function<uint32_t(int)>& ink, int offset = 0) {
  const int mid = r.y + r.h / 2;
  for (int i = 0; i < 64; ++i) {
    int src = ((i + offset) % 64 + 64) % 64;
    int x = r.x + i * r.w / 64, bw = std::max(1, r.w / 64 - 1);
    int hh = std::max(1, static_cast<int>(v.a[static_cast<size_t>(src)] * static_cast<float>(r.h / 2 - 1)));
    c.fill({x, mid - hh, bw, hh * 2}, ink(i));
  }
}

// Where a LOOPER or STREAM records from (RESAMPLE), top right; red while it records.
void rec_source(Pic& p, bool recording) {
  static const char* kFrom[] = {"FROM IN", "FROM T1", "FROM T2", "FROM T3", "FROM T4", "FROM MAIN"};
  const int from = std::clamp(p.v.flags >> 16, 0, 5);  // bits 16+: the source (lower bits are device states)
  const std::string t = kFrom[from];
  const int w = label_w(t), x = p.r.x + p.r.w - w;
  p.c.fill({x - 4, p.r.y - 3, w + 4, 14}, P::kBg);
  label(p.c, x, p.r.y - 3, t, recording ? P::kRec : P::kDim);
}

void stream(Pic& p) {  // STREAM: tape past a fixed head; played sound to the left, what's coming to the right
  if (p.v.flags & 512) {  // a take going to the card: its level scrolling in from the right, and a tape counter
    Rect w{p.r.x, p.r.y + 16, p.r.w, p.r.h - 16};
    peaks(p.c, p.v, w, [](int) { return P::kRec; });
    const int t = static_cast<int>(p.v.mark[2]);
    char b[40];
    std::snprintf(b, sizeof b, "REC %d:%02d TO CARD", t / 60, t % 60);
    dot(p.c, p.r.x + 4, p.r.y + 4, 3, P::kRec);
    label(p.c, p.r.x + 12, p.r.y - 3, (p.v.flags & 1024) ? "CARD FULL · TAKE ENDED" : b, P::kRec);
    rec_source(p, true);
    return;
  }
  const bool frozen = p.v.flags & 1, rev = p.v.flags & 2, rec = p.v.flags & 4;
  const bool z = p.zoomed();  // zoomed: the window already follows the head, so no scrolling
  const int offset = z ? 0 : static_cast<int>(std::lround(p.v.mark[0] * 64.0f)) - 32;
  const float hf = z ? std::clamp(p.vu(p.v.mark[0]), 0.0f, 1.0f) : 0.5f;
  Rect w{p.r.x, p.r.y + 6, p.r.w, p.r.h - 12};
  peaks(p.c, p.v, w, [&](int i) { float u = (static_cast<float>(i) + 0.5f) / 64.0f; bool ahead = rev ? u < hf : u >= hf; return ahead ? P::kInk : P::kFaint; }, offset);
  const int hx = w.x + static_cast<int>(hf * static_cast<float>(w.w - 1)) - (z ? 0 : 1);
  p.c.fill({hx - 1, p.r.y, 4, p.r.h}, P::kBg);
  vline(p.c, hx, p.r.y, p.r.y + p.r.h - 1, P::kInk); vline(p.c, hx + 1, p.r.y, p.r.y + p.r.h - 1, P::kInk);
  arrow(p.c, hx, p.r.y + 4, -1, P::kInk);
  arrow(p.c, hx, p.r.y + p.r.h - 5, 1, P::kInk);
  // direction of travel
  for (int k = 0; k < 3; ++k) {
    int ax = rev ? hx - 18 - k * 6 : hx + 14 + k * 6;
    for (int d = 0; d < 4; ++d) { int yy = p.r.y + 2 + d, xx = rev ? ax - d : ax + d; p.c.blend(xx, yy, frozen ? P::kFaint : P::kInk, 255); p.c.blend(xx, p.r.y + 9 - d, frozen ? P::kFaint : P::kInk, 255); }
  }
  if (frozen) { int tw = label_w("FROZEN"); p.c.fill({hx + 6, p.r.y + p.r.h - 18, tw + 8, 18}, P::kInk); label(p.c, hx + 10, p.r.y + p.r.h - 17, "FROZEN", P::kBg); }
  if (rec) { dot(p.c, p.r.x + 4, p.r.y + 6, 3, P::kRec); label(p.c, p.r.x + 12, p.r.y - 2, "REC", P::kRec); }
  if (p.v.flags & 64) {  // playing from the card: say so where the record source would be
    const int cw = label_w("FROM CARD");
    p.c.fill({p.r.x + p.r.w - cw - 4, p.r.y - 3, cw + 4, 14}, P::kBg);
    label(p.c, p.r.x + p.r.w - cw, p.r.y - 3, "FROM CARD", P::kDim);
  } else rec_source(p, rec);
}

void looper(Pic& p) {  // LOOPER: the same waveform, but read as a loop: a return arrow over it, a bar ruler under it
  const bool empty = p.v.flags & 16, rec = p.v.flags & 4, ovdb = p.v.flags & 8, rev = p.v.flags & 2;
  const int x0 = p.r.x, x1 = p.r.x + p.r.w - 1;
  Rect w{p.r.x, p.r.y + 14, p.r.w, p.r.h - 28};
  const int ruler = w.y + w.h + 4;
  // the return arrow: off the end and back to the start, with the loop's length (and state) on it
  const int ay = p.r.y + 4;
  hline(p.c, x0 + 3, x1 - 3, ay, P::kDim);
  vline(p.c, x1 - 3, ay, w.y - 3, P::kDim);
  vline(p.c, x0 + 3, ay, w.y - 5, P::kDim);
  arrow(p.c, x0 + 3, w.y - 2, 1, P::kDim);
  const bool free_len = p.v.flags & 256;
  std::string len = (p.v.flags & 128) ? "TAPE MAX" : p.name("LENGTH");
  if (rec && free_len) {  // FREE: a running tape counter until REC closes the loop
    const int t = static_cast<int>(p.v.mark[2]);
    char b[24]; std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
    len = b;
  }
  std::string tag = std::string(rec ? "REC " : ovdb ? "OVDB " : rev ? "REV " : "") + len;
  int tw = label_w(tag), tx = p.r.x + (p.r.w - tw) / 2;
  p.c.fill({tx - 6 - ((rec || ovdb) ? 10 : 0), p.r.y - 2, tw + 12 + ((rec || ovdb) ? 10 : 0), 14}, P::kBg);
  label(p.c, tx, p.r.y - 3, tag, rec || ovdb ? P::kRec : P::kDim);
  if (rec || ovdb) dot(p.c, tx - 9, p.r.y + 4, 2, P::kRec);
  // the bar ruler: a tick per beat, taller per bar (per bar only on long loops)
  const float beats = free_len ? 0.0f : std::max(1.0f, p.beats("LENGTH"));  // FREE has no bars to mark
  hline(p.c, x0, x1, ruler, P::kFaint);
  const int every = beats > 32 ? 4 : 1;
  for (int bt = 0; beats > 0 && bt <= static_cast<int>(beats); bt += (p.zoomed() ? 1 : every)) {
    const float f = p.zoomed() ? p.vu(static_cast<float>(bt) / beats) : static_cast<float>(bt) / beats;
    if (f < 0 || f > 1) continue;
    int x = x0 + static_cast<int>(f * static_cast<float>(p.r.w - 1));
    vline(p.c, x, ruler, ruler + (bt % 4 == 0 ? 7 : 3), bt % 4 == 0 ? P::kDim : P::kFaint);
  }
  if (empty) {
    for (int x = x0; x <= x1; x += 4) { p.c.blend(x, w.y, P::kDim, 255); p.c.blend(x, w.y + w.h - 1, P::kDim, 255); }
    const std::string t = "EMPTY · PAD 4 RECORDS A LOOP";
    label(p.c, p.r.x + (p.r.w - label_w(t)) / 2, w.y + w.h / 2 - 8, t, P::kDim);
    rec_source(p, false);
    return;
  }
  // drawn from where the loop starts after ROTATE, so the left edge is always the downbeat you hear
  // zoomed, it's drawn as the buffer around the head instead
  const bool z = p.zoomed();
  const float rot = z ? 0.0f : p.v.mark[1];
  const int offset = z ? 0 : static_cast<int>(std::lround(rot * 64.0f));
  const float head_abs = std::fmod(p.v.mark[0] - rot + 1.0f, 1.0f);
  const float head = z ? std::clamp(p.vu(p.v.mark[0]), 0.0f, 1.0f) : head_abs;
  peaks(p.c, p.v, w, [&](int i) {
    float u = z ? p.au((static_cast<float>(i) + 0.5f) / 64.0f) : (static_cast<float>(i) + 0.5f) / 64.0f;
    const float hh = z ? p.v.mark[0] : head;
    float behind = std::fmod((rev ? u - hh : hh - u) + 2.0f, 1.0f);  // how long ago the head passed
    if (rec) return (rev ? u > hh : u < hh) ? P::kRec : P::kFaint;  // written this pass (red) vs still empty
    return behind < 0.25f ? P::kInk : P::kDim;
  }, offset);
  rec_source(p, rec || ovdb);
  const int hx = w.x + static_cast<int>(head * static_cast<float>(w.w - 1));
  p.c.fill({hx - 1, w.y, 4, w.h}, P::kBg);
  vline(p.c, hx, w.y - 1, ruler + 7, P::kInk); vline(p.c, hx + 1, w.y - 1, ruler + 7, P::kInk);
}

void sampler(Pic& p) {  // SAMPLER: the region you play brightened, a cut on each voice's playhead, the envelope below
  const float st = p.k("START", 0), len = p.k("LENGTH", 100) / 100.0f;
  const float en = std::min(1.0f, st + len);
  Rect w{p.r.x, p.r.y, p.r.w, p.r.h - 24};
  peaks(p.c, p.v, w, [&](int i) { float u = p.au((static_cast<float>(i) + 0.5f) / 64.0f); return u >= st && u <= en ? P::kInk : P::kFaint; });
  auto px = [&](float u) { return w.x + static_cast<int>(std::clamp(p.vu(u), -0.01f, 1.01f) * static_cast<float>(w.w - 1)); };
  int xs = px(st), xe = px(en);
  const bool s_in = p.vu(st) >= 0 && p.vu(st) <= 1, e_in = p.vu(en) >= 0 && p.vu(en) <= 1;
  if (s_in) { vline(p.c, xs, w.y, w.y + w.h - 1, P::kInk); hline(p.c, xs, xs + 5, w.y, P::kInk); hline(p.c, xs, xs + 5, w.y + w.h - 1, P::kInk); }
  if (e_in) { vline(p.c, xe, w.y, w.y + w.h - 1, P::kInk); hline(p.c, xe - 5, xe, w.y, P::kInk); hline(p.c, xe - 5, xe, w.y + w.h - 1, P::kInk); }
  xs = std::clamp(xs, w.x, w.x + w.w - 1); xe = std::clamp(xe, w.x, w.x + w.w - 1);
  for (int k = 0; k < 8; ++k) {
    float pos = p.v.mark[static_cast<size_t>(k)];
    if (pos < 0 || p.vu(pos) < 0 || p.vu(pos) > 1) continue;
    int x = px(pos);
    p.c.fill({x - 1, w.y + 2, 3, w.h - 4}, P::kBg);
    arrow(p.c, x, w.y + 4, 1, P::kInk);
  }
  if (p.v.flags & 1) {  // LOOP: a return arrow under the region
    int y = w.y + w.h + 2;
    hline(p.c, xs, xe, y + 3, P::kDim); vline(p.c, xs, y, y + 3, P::kDim); vline(p.c, xe, y, y + 3, P::kDim);
    arrow(p.c, xs, y, -1, P::kDim);
  }
  // AMP envelope, attack and decay on a log-ish time scale, sustain held
  Rect e{p.r.x + p.r.w / 2, p.r.y + p.r.h - 16, p.r.w / 2, 16};
  const float a = std::log1p(p.k("ATTACK", 2)) / std::log1p(5000.0f), d = std::log1p(p.k("DECAY", 400)) / std::log1p(10000.0f), s = p.k("SUSTAIN", 70) / 100.0f;
  const int xa = e.x + static_cast<int>(a * static_cast<float>(e.w) * 0.35f), xd = xa + static_cast<int>(d * static_cast<float>(e.w) * 0.35f) + 2;
  const int top = e.y, bot = e.y + e.h - 1, sy = bot - static_cast<int>(s * static_cast<float>(e.h - 1));
  line(p.c, e.x, bot, xa, top, P::kDim); line(p.c, xa, top, xd, sy, P::kDim); hline(p.c, xd, e.x + e.w - 1, sy, P::kDim);
  label(p.c, p.r.x, e.y, "AMP", P::kDim);
}

void stretch(Pic& p) {  // STRETCH: the whole sample with the read head above; below, a close-up of the two grains
  const float head = p.v.mark[0], glen = std::max(0.005f, p.v.b[0]), total = std::max(0.1f, p.v.b[1]);
  Rect top{p.r.x, p.r.y, p.r.w, 28};
  peaks(p.c, p.v, top, [&](int) { return P::kDim; });
  int hx = top.x + static_cast<int>(std::clamp(p.vu(head), 0.0f, 1.0f) * static_cast<float>(top.w - 1));
  vline(p.c, hx, top.y, top.y + top.h - 1, P::kInk);
  // the zoomed window: one second around the head, so grain length reads true
  const float win = std::min(total, 1.0f);
  Rect z{p.r.x, p.r.y + 36, p.r.w, p.r.h - 36};
  int zx0 = hx - static_cast<int>(win / total * static_cast<float>(top.w) / 2), zx1 = hx + static_cast<int>(win / total * static_cast<float>(top.w) / 2);
  line(p.c, zx0, top.y + top.h, z.x, z.y - 2, P::kFaint); line(p.c, zx1, top.y + top.h, z.x + z.w - 1, z.y - 2, P::kFaint);
  hline(p.c, z.x, z.x + z.w - 1, z.y + z.h - 1, P::kFaint);
  for (int g = 0; g < 2; ++g) {
    float rel = (p.v.mark[static_cast<size_t>(1 + g)] - head) * total;  // seconds from the head
    float age = p.v.mark[static_cast<size_t>(3 + g)];
    float x0 = static_cast<float>(z.x + z.w / 2) + rel / win * static_cast<float>(z.w);
    float gw = glen / win * static_cast<float>(z.w);
    Rect gr{static_cast<int>(x0 - gw * age), z.y, std::max(4, static_cast<int>(gw)), z.h};
    int base = z.y + z.h - 1;
    for (int i = 0; i < gr.w; ++i) {
      float u = static_cast<float>(i) / static_cast<float>(gr.w - 1);
      int yy = base - static_cast<int>(std::sin(kPi * u) * std::sin(kPi * u) * static_cast<float>(z.h - 2));
      int x = gr.x + i;
      if (x < z.x || x >= z.x + z.w) continue;
      if (u <= age) vline(p.c, x, yy, base, g == 0 ? P::kDim : P::kFaint);
      p.c.blend(x, yy, P::kInk, 255);
    }
  }
  vline(p.c, z.x + z.w / 2, z.y - 2, z.y + z.h - 1, P::kInk);
  char b[16];
  if (p.ki("TEMPO") == 0) std::snprintf(b, sizeof b, "SYNC %s", p.name("LENGTH"));
  else std::snprintf(b, sizeof b, "x%.2f", static_cast<double>(p.k("STRETCH", 1)));
  int tw = label_w(b);
  p.c.fill({z.x + z.w - tw - 6, z.y - 1, tw + 6, 16}, P::kBg);
  label(p.c, z.x + z.w - tw - 2, z.y - 2, b, (p.v.flags & 1) ? P::kDim : P::kInk);
  if (p.v.flags & 1) label(p.c, z.x, z.y - 2, "FROZEN", P::kInk);
}

}  // namespace

bool insert(Canvas& c, const Visual& v, Rect area) {
  Pic p{c, v, area, params::find(v.effect)};
  static const struct { const char* id; void (*draw)(Pic&); } kTable[] = {
      {"filter", filter}, {"lowpass", lowpass}, {"comb", comb}, {"fold", fold},
      {"eq", eq3}, {"paraeq", paraeq},
      {"chorus", chorus}, {"flanger", flanger}, {"phaser", phaser}, {"wow", wow}, {"pitch", pitch}, {"shifter", shifter},
      {"gate", gate}, {"transient", transient}, {"comp", comp},
      {"crush", crush}, {"shaper", shaper},
      {"delay", delay}, {"tapedly", tapedly},
      {"room", room}, {"plate", plate}, {"reverb", reverb}, {"ambient", ambient},
  };
  for (const auto& e : kTable)
    if (v.effect == e.id) { e.draw(p); return true; }
  return false;
}

void sample(Canvas& c, const Visual& v, Rect area) {
  const char* id = v.kind == Visual::Kind::Stream ? "stream" : v.kind == Visual::Kind::Looper ? "looper" : v.kind == Visual::Kind::Sampler ? "sampler" : "stretch";
  Pic p{c, v, area, params::find(id)};
  switch (v.kind) {
    case Visual::Kind::Stream: stream(p); break;
    case Visual::Kind::Looper: looper(p); break;
    case Visual::Kind::Sampler: sampler(p); break;
    default: stretch(p); break;
  }
  if (p.zoomed()) {  // where the zoomed window sits in the whole sample, in the gap above the picture
    const int y = area.y - 3, x0 = area.x, w = area.w;
    c.fill({x0, y, w, 1}, P::kFaint);
    c.fill({x0 + static_cast<int>(v.view_lo * static_cast<float>(w)), y - 1, std::max(2, static_cast<int>((v.view_hi - v.view_lo) * static_cast<float>(w))), 3}, P::kInk);
  }
}

}  // namespace chisel::pictures
