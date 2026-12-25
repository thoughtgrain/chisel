// Tone: the EQ on every sound (a page on SOUND, one for each of STRIKE's drums) and the one on the
// whole mix (MIX, MAIN). Both do nothing at all when they're flat: the sound goes through untouched.
#pragma once
#include <array>
#include <cmath>
#include <complex>
#include <vector>

#include "dsp/common.hpp"

namespace magpie::dsp {

// The last 2048 samples of something, for the picture behind an EQ. The screen works out the spectrum.
struct Scope {
  std::array<float, 2048> x{};
  size_t at = 0;
  void add(float v) { x[at] = v; at = (at + 1) % x.size(); }
  // 64 bands from 20 Hz to 20 kHz, 0 (72 dB down) to 1.
  std::array<float, 64> spectrum() const {
    constexpr size_t N = 2048;
    std::vector<std::complex<float>> f(N);
    for (size_t i = 0, r = 0; i < N; ++i) {
      f[r] = x[(at + i) % N] * (0.5f - 0.5f * std::cos(kTwoPi * static_cast<float>(i) / static_cast<float>(N)));
      size_t bit = N >> 1;
      for (; r & bit; bit >>= 1) r ^= bit;
      r |= bit;
    }
    for (size_t len = 2; len <= N; len <<= 1) {
      const std::complex<float> step = std::polar(1.0f, -kTwoPi / static_cast<float>(len));
      for (size_t i = 0; i < N; i += len) {
        std::complex<float> w = 1;
        for (size_t k = 0; k < len / 2; ++k, w *= step) { const auto a = f[i + k], b = f[i + k + len / 2] * w; f[i + k] = a + b; f[i + k + len / 2] = a - b; }
      }
    }
    std::array<float, 64> out{};
    auto mag = [&](float bin) { const auto k = static_cast<size_t>(bin); return lerp(std::abs(f[k]), std::abs(f[k + 1]), bin - static_cast<float>(k)); };
    for (size_t i = 0; i < out.size(); ++i) {
      const float lo = 20 * std::pow(1000.0f, (static_cast<float>(i) - 0.5f) / 63) * N / kSr, hi = 20 * std::pow(1000.0f, (static_cast<float>(i) + 0.5f) / 63) * N / kSr;
      float m = mag((lo + hi) / 2);
      for (auto k = static_cast<size_t>(std::ceil(lo)); static_cast<float>(k) < hi && k < N / 2; ++k) m = std::max(m, std::abs(f[k]));
      out[i] = clampf(1 + 20 * std::log10(m * 4 / N + 1e-9f) / 72, 0, 1);
    }
    return out;
  }
};

// One band, in the usual second-order form (the Audio EQ Cookbook's sums).
struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
  std::array<float, 2> z1{}, z2{};  // left and right
  enum class Kind { LowShelf, Bell, HighShelf, LowCut, HighCut };
  void set(Kind kind, float hz, float db, float q = 0.707f) {
    const float w = kTwoPi * clampf(hz, 10.0f, 20500.0f) / kSr, c = std::cos(w), al = std::sin(w) / (2 * q);
    const float A = std::pow(10.0f, db / 40.0f), s = 2 * std::sqrt(A) * al;
    float n0 = 1, n1 = 0, n2 = 0, d0 = 1, d1 = 0, d2 = 0;
    switch (kind) {
      case Kind::Bell: n0 = 1 + al * A; n1 = d1 = -2 * c; n2 = 1 - al * A; d0 = 1 + al / A; d2 = 1 - al / A; break;
      case Kind::LowShelf:
        n0 = A * ((A + 1) - (A - 1) * c + s); n1 = 2 * A * ((A - 1) - (A + 1) * c); n2 = A * ((A + 1) - (A - 1) * c - s);
        d0 = (A + 1) + (A - 1) * c + s; d1 = -2 * ((A - 1) + (A + 1) * c); d2 = (A + 1) + (A - 1) * c - s;
        break;
      case Kind::HighShelf:
        n0 = A * ((A + 1) + (A - 1) * c + s); n1 = -2 * A * ((A - 1) + (A + 1) * c); n2 = A * ((A + 1) + (A - 1) * c - s);
        d0 = (A + 1) - (A - 1) * c + s; d1 = 2 * ((A - 1) - (A + 1) * c); d2 = (A + 1) - (A - 1) * c - s;
        break;
      case Kind::LowCut: n0 = n2 = (1 + c) / 2; n1 = -(1 + c); d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
      case Kind::HighCut: n0 = n2 = (1 - c) / 2; n1 = 1 - c; d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
    }
    b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
  }
  float tick(float x, size_t ch) {
    const float y = b0 * x + z1[ch];
    z1[ch] = b1 * x - a1 * y + z2[ch];
    z2[ch] = b2 * x - a2 * y;
    return y;
  }
  float db_at(float hz) const {
    const std::complex<float> z = std::polar(1.0f, -kTwoPi * hz / kSr), zz = z * z;
    return 20.0f * std::log10(std::max(1e-5f, std::abs((b0 + b1 * z + b2 * zz) / (1.0f + a1 * z + a2 * zz))));
  }
  void clear() { z1.fill(0); z2.fill(0); }
};

// Bands that glide to where they're set, a block at a time, and fade out of the way when they're flat.
template <size_t N> struct Bands {
  std::array<Biquad, N> band{};
  float mix = 0;       // 0: not in the way at all
  bool wanted = false;
  bool busy() const { return wanted || mix > 0; }
  float tick(float x, size_t ch) {
    float y = x;
    for (auto& b : band) y = b.tick(y, ch);
    if (!finite(y)) { for (auto& b : band) b.clear(); y = x; }
    return x + (y - x) * mix;
  }
  void step() { if (wanted ? mix < 1 : mix > 0) { mix = clampf(mix + (wanted ? 1.0f : -1.0f) / 256.0f, 0, 1); if (mix <= 0) for (auto& b : band) b.clear(); } }
};

// What a sound's EQ is set to. LOW CUT at 20 Hz and HIGH CUT at 20 kHz are off.
struct ToneSet {
  float low = 0, mid = 0, high = 0, low_cut = 20, mid_hz = 1000, high_cut = 20000;
  bool flat() const { return std::fabs(low) < 0.05f && std::fabs(mid) < 0.05f && std::fabs(high) < 0.05f && low_cut <= 20.5f && high_cut >= 19900.0f; }
};
struct SoundEq : Bands<5> {
  static constexpr float kLowHz = 120, kHighHz = 5000;
  ToneSet now{};
  void design(const ToneSet& t) {
    band[0].set(Biquad::Kind::LowCut, t.low_cut, 0); band[1].set(Biquad::Kind::LowShelf, kLowHz, t.low);
    band[2].set(Biquad::Kind::Bell, t.mid_hz, t.mid, 0.9f); band[3].set(Biquad::Kind::HighShelf, kHighHz, t.high);
    band[4].set(Biquad::Kind::HighCut, t.high_cut, 0);
  }
  void aim(const ToneSet& t) {  // once a block
    wanted = !t.flat();
    if (!busy()) { now = t; return; }
    if (mix <= 0) now = t;  // it was out of the way: start where it should be
    auto go = [](float& a, float b, bool log) { a = log ? a * std::pow(b / a, 0.35f) : a + (b - a) * 0.35f; };
    go(now.low, t.low, false); go(now.mid, t.mid, false); go(now.high, t.high, false);
    go(now.low_cut, t.low_cut, true); go(now.mid_hz, t.mid_hz, true); go(now.high_cut, t.high_cut, true);
    design(now);
  }
  void run(float* l, float* r, int n) {
    if (!busy()) return;
    for (int s = 0; s < n; ++s) { step(); l[s] = tick(l[s], 0); r[s] = tick(r[s], 1); }
  }
  static float curve(const ToneSet& t, float hz) {
    SoundEq e;
    e.design(t);
    float db = 0;
    for (size_t k = 0; k < 5; ++k) if (!(k == 0 && t.low_cut <= 20.5f) && !(k == 4 && t.high_cut >= 19900.0f)) db += e.band[k].db_at(hz);
    return db;
  }
};

// The whole mix: five bands, and three things an EQ can't do.
struct MainTone {
  std::array<float, 5> eq{};  // dB
  float amount = 1;           // how much of the EQ, 0 to 1
  float bass = 0, width = 1, warmth = 0;  // 0-1; 0 mono to 2 wide; 0-1
  float ott = 0, ott_time = 1, ott_color = 0;  // 0-1; times as long, 0.1 to 10; -1 low to 1 high
  bool operator==(const MainTone&) const = default;
  bool flat() const { for (float x : eq) if (std::fabs(x * amount) > 0.05f) return false; return bass < 0.005f; }
};
// What the mix's effects did to each sample of a block, so a stem can be given exactly the same.
// A squash or a soft clip listens to everything at once, so a track put through one alone comes out
// different, and four of those don't add up to the mix. Here each is written down as what it multiplied
// by, and a stem gets its own filters and those same numbers. Every step is then only filtering and
// multiplying, so the four stems add up to the mix, sample for sample.
struct MixTrace {
  bool ott = false, eq = false, wide = false, warm = false;
  float dry = 0;
  std::array<std::array<float, 3>, kBlock> band{};
  std::array<float, kBlock> ott_mix{}, eq_mix{};
  std::array<std::array<float, 2>, kBlock> ott_sat{}, warm_sat{}, last{};  // last: compressor, level and limiter together
  static float times(float out, float in, float small) { return std::fabs(in) > 1e-7f ? out / in : small; }
};
inline void same_shape(Biquad& to, const Biquad& from) { to.b0 = from.b0; to.b1 = from.b1; to.b2 = from.b2; to.a1 = from.a1; to.a2 = from.a2; }
inline constexpr float kMainHz[5] = {100, 300, 1000, 3000, 10000};
struct MainEq : Bands<6> {
  MainTone now{};
  OnePole low_l, low_r;
  void design(const MainTone& t) {
    band[0].set(Biquad::Kind::LowShelf, kMainHz[0], t.eq[0] * t.amount);
    for (size_t k = 1; k < 4; ++k) band[k].set(Biquad::Kind::Bell, kMainHz[k], t.eq[k] * t.amount, 0.8f);
    band[4].set(Biquad::Kind::HighShelf, 7000, t.eq[4] * t.amount);
    band[5].set(Biquad::Kind::Bell, 62, t.bass * 9, 0.7f);
  }
  void aim(const MainTone& t) {
    wanted = !t.flat();
    if (!busy()) for (size_t k = 0; k < 5; ++k) now.eq[k] = t.eq[k];
    auto go = [](float& a, float b) { a += (b - a) * 0.3f; if (std::fabs(a - b) < 1e-4f) a = b; };
    for (size_t k = 0; k < 5; ++k) go(now.eq[k], t.eq[k]);
    go(now.amount, t.amount); go(now.bass, t.bass); go(now.width, t.width); go(now.warmth, t.warmth);
    if (busy()) design(now);
    low_l.set_hz(120);
  }
  void follow(const MainEq& m, const MixTrace& tr, float* l, float* r, int n) {  // a stem, through the same
    if (!tr.eq) for (auto& b : band) b.clear();
    for (size_t k = 0; k < band.size(); ++k) same_shape(band[k], m.band[k]);
    low_l.a = m.low_l.a;
    for (int s = 0; s < n; ++s) {
      const auto i = static_cast<size_t>(s);
      float a = l[s], b = r[s];
      if (tr.eq) { mix = tr.eq_mix[i]; a = tick(a, 0); b = tick(b, 1); if (mix <= 0) for (auto& q : band) q.clear(); }
      if (tr.wide) {
        const float mid = (a + b) * 0.5f, d = (a - b) * 0.5f, low = low_l.lp(d), w = low * std::min(m.now.width, 1.0f) + (d - low) * m.now.width;
        a = mid + w; b = mid - w;
      }
      if (tr.warm) { a *= tr.warm_sat[i][0]; b *= tr.warm_sat[i][1]; }
      l[s] = a; r[s] = b;
    }
  }
  void run(float* l, float* r, int n, MixTrace* tr = nullptr) {
    const bool eq_on = busy(), wide = std::fabs(now.width - 1) > 0.002f, warm = now.warmth > 0.002f;
    if (tr) { tr->eq = eq_on; tr->wide = wide; tr->warm = warm; }
    if (!eq_on && !wide && !warm) return;
    const float push = 1 + now.warmth * 3, back = std::pow(push, -0.75f);
    for (int s = 0; s < n; ++s) {
      float a = l[s], b = r[s];
      if (eq_on) { step(); a = tick(a, 0); b = tick(b, 1); if (tr) tr->eq_mix[static_cast<size_t>(s)] = mix; }
      if (wide) {  // the lowest octaves stay in the middle, where speakers and records want them
        const float m = (a + b) * 0.5f, d = (a - b) * 0.5f, low = low_l.lp(d), w = low * std::min(now.width, 1.0f) + (d - low) * now.width;
        a = m + w; b = m - w;
      }
      if (warm) {
        const float x = softclip(a * push) * back, y = softclip(b * push) * back;
        if (tr) tr->warm_sat[static_cast<size_t>(s)] = {MixTrace::times(x, a, push * back), MixTrace::times(y, b, push * back)};
        a = x; b = y;
      }
      l[s] = a; r[s] = b;
    }
  }
  static float curve(const MainTone& t, float hz) {
    MainEq e;
    e.design(t);
    float db = 0;
    for (const auto& b : e.band) db += b.db_at(hz);
    return db;
  }
};

// OTT: three bands, each pushed down when it's loud and pulled up when it's quiet, so everything's
// about as loud as everything else. It's first, before the EQ, so the EQ shapes the result and
// OTT doesn't undo it. The layout is the M8's: how much, TIME and COLOR. Up to half, it's added under
// the mix. Past half, the mix itself fades away until only OTT is left.
struct Ott {
  static constexpr float kAttack[3] = {0.048f, 0.022f, 0.013f}, kRelease[3] = {0.28f, 0.28f, 0.13f};
  float mix = 0, amount = 0, color = 0;  // mix: 0 is not in the way at all
  float hz1 = 120, hz2 = 2500;
  std::array<Biquad, 2> lp1{}, hp1{}, lp2{}, hp2{}, alp{}, ahp{};  // two each: 24 dB an octave
  std::array<float, 3> level{}, gain{1, 1, 1}, step{}, trim{1, 1, 1}, db{}, up{}, down{};
  int tick_at = 0, listen = 0;  // listen: turned on, it hears how loud things are for a moment before it does anything
  bool wanted = false;

  void aim(const MainTone& t) {
    wanted = t.ott > 0.004f;
    if (!wanted && mix <= 0) { amount = 0; listen = 0; db.fill(0); return; }
    if (mix <= 0 && listen <= 0) { *this = Ott{}; listen = 6000; wanted = true; amount = t.ott; color = t.ott_color; }
    amount += (t.ott - amount) * 0.3f;
    color += (t.ott_color - color) * 0.3f;
    hz1 = 120 * std::exp2(-color); hz2 = 2500 * std::exp2(-color * 0.8f);  // HIGH: more of it counts as high, which is turned up
    for (auto& q : lp1) q.set(Biquad::Kind::HighCut, hz1, 0);
    for (auto& q : hp1) q.set(Biquad::Kind::LowCut, hz1, 0);
    for (auto* f : {&lp2, &alp}) for (auto& q : *f) q.set(Biquad::Kind::HighCut, hz2, 0);
    for (auto* f : {&hp2, &ahp}) for (auto& q : *f) q.set(Biquad::Kind::LowCut, hz2, 0);
    trim = {std::pow(10.0f, -color * 6 / 20), 1, std::pow(10.0f, color * 6 / 20)};
    const float time = clampf(t.ott_time, 0.1f, 10.0f);
    for (size_t b = 0; b < 3; ++b) { up[b] = 1 - std::exp(-1 / (kSr * kAttack[b] * time)); down[b] = 1 - std::exp(-1 / (kSr * kRelease[b] * time)); }
  }
  static float two(std::array<Biquad, 2>& f, float x, size_t ch) { return f[1].tick(f[0].tick(x, ch), ch); }
  // dB to add to a band this loud: down by 3/4 of what's over -24, up by 3/4 of what's under -36,
  // no more than 18, and nothing for what's as good as silence.
  static float move(float in) {
    if (in > -24) return (-24 - in) * 0.75f;
    if (in > -36) return 0;
    return std::min((-36 - in) * 0.75f, 18.0f) * clampf((in + 84) / 24, 0, 1);
  }
  void follow(const Ott& m, const MixTrace& tr, float* l, float* r, int n) {  // a stem, through the same
    if (!tr.ott) { for (auto* f : {&lp1, &hp1, &lp2, &hp2, &alp, &ahp}) for (auto& q : *f) q.clear(); return; }
    for (size_t k = 0; k < 2; ++k) { same_shape(lp1[k], m.lp1[k]); same_shape(hp1[k], m.hp1[k]); same_shape(lp2[k], m.lp2[k]); same_shape(hp2[k], m.hp2[k]); same_shape(alp[k], m.alp[k]); same_shape(ahp[k], m.ahp[k]); }
    for (int s = 0; s < n; ++s) {
      const auto i = static_cast<size_t>(s);
      for (size_t ch = 0; ch < 2; ++ch) {
        float& x = ch ? r[s] : l[s];
        const float low = two(lp1, x, ch), rest = two(hp1, x, ch);
        const float b0 = two(alp, low, ch) + two(ahp, low, ch), b1 = two(lp2, rest, ch), b2 = two(hp2, rest, ch);
        const float y = (b0 + b1 + b2) * tr.dry + (b0 * tr.band[i][0] + b1 * tr.band[i][1] + b2 * tr.band[i][2]) * tr.ott_sat[i][ch];
        x += (y - x) * tr.ott_mix[i];
      }
    }
  }
  void run(float* l, float* r, int n, MixTrace* tr = nullptr) {
    if (tr) tr->ott = wanted || mix > 0;
    if (!wanted && mix <= 0) return;
    const float wet = std::min(1.0f, amount * 2) * 1.4f, dry = std::min(1.0f, 2 - amount * 2);
    if (tr) tr->dry = dry;
    for (int s = 0; s < n; ++s) {
      if (listen > 1) --listen;
      else mix = clampf(mix + (wanted ? 1.0f : -1.0f) / 512, 0, 1);
      float band[3][2];
      for (size_t ch = 0; ch < 2; ++ch) {
        const float x = ch ? r[s] : l[s], low = two(lp1, x, ch), rest = two(hp1, x, ch);
        band[0][ch] = two(alp, low, ch) + two(ahp, low, ch);  // the same turn the others get at the second split
        band[1][ch] = two(lp2, rest, ch); band[2][ch] = two(hp2, rest, ch);
      }
      for (size_t b = 0; b < 3; ++b) { const float e = std::max(std::fabs(band[b][0]), std::fabs(band[b][1])); level[b] += (e - level[b]) * (e > level[b] ? up[b] : down[b]); }
      if (tick_at++ % 16 == 0) for (size_t b = 0; b < 3; ++b) {
        db[b] = move(20 * std::log10(level[b] + 1e-6f));
        step[b] = (std::pow(10.0f, db[b] / 20) - gain[b]) / 16;
      }
      for (size_t b = 0; b < 3; ++b) gain[b] += step[b];
      if (tr) { const auto i = static_cast<size_t>(s); tr->ott_mix[i] = mix; for (size_t b = 0; b < 3; ++b) tr->band[i][b] = gain[b] * trim[b]; }
      for (size_t ch = 0; ch < 2; ++ch) {
        float& x = ch ? r[s] : l[s];
        float d = 0, w = 0;
        for (size_t b = 0; b < 3; ++b) { d += band[b][ch]; w += band[b][ch] * gain[b] * trim[b]; }
        const float sat = softclip(w * wet), y = d * dry + sat;
        if (tr) tr->ott_sat[static_cast<size_t>(s)][ch] = MixTrace::times(sat, w, wet);
        if (finite(y)) x += (y - x) * mix;
        else { const auto keep = *this; *this = Ott{}; listen = 6000; wanted = keep.wanted; up = keep.up; down = keep.down; return; }
      }
    }
  }
  // What it's doing to each frequency right now, for the picture.
  float curve(float hz) const { const size_t b = hz < hz1 ? 0 : hz < hz2 ? 1 : 2; return mix * (db[b] + 20 * std::log10(trim[b])); }
};

}  // namespace magpie::dsp
