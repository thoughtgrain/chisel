// Tone: the EQ on every sound (a page on SOUND, one for each of STRIKE's drums) and the one on the
// whole mix (MIX, MAIN). Both do nothing at all when they're flat: the sound goes through untouched.
#pragma once
#include <array>
#include <cmath>
#include <complex>

#include "dsp/common.hpp"

namespace chisel::dsp {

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
  bool operator==(const MainTone&) const = default;
  bool flat() const { for (float x : eq) if (std::fabs(x * amount) > 0.05f) return false; return bass < 0.005f; }
};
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
  void run(float* l, float* r, int n) {
    const bool eq_on = busy(), wide = std::fabs(now.width - 1) > 0.002f, warm = now.warmth > 0.002f;
    if (!eq_on && !wide && !warm) return;
    const float push = 1 + now.warmth * 3, back = std::pow(push, -0.75f);
    for (int s = 0; s < n; ++s) {
      float a = l[s], b = r[s];
      if (eq_on) { step(); a = tick(a, 0); b = tick(b, 1); }
      if (wide) {  // the lowest octaves stay in the middle, where speakers and records want them
        const float m = (a + b) * 0.5f, d = (a - b) * 0.5f, low = low_l.lp(d), w = low * std::min(now.width, 1.0f) + (d - low) * now.width;
        a = m + w; b = m - w;
      }
      if (warm) { a = softclip(a * push) * back; b = softclip(b * push) * back; }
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

}  // namespace chisel::dsp
