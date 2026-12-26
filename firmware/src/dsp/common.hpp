// DSP building blocks shared by every device. Header-only and allocation-free
// once constructed, so they're safe on the audio thread.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace magpie::dsp {

inline constexpr float kSr = 44100.0f;  // the MPC Sample's codec is fixed at 44.1 kHz
inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kTwoPi = 6.28318530717959f;
inline constexpr int kBlock = 128;      // frames per period

// Denormal floats (tiny values left in filter and reverb tails) are up to 100x
// slower on both ARM and x86. The audio thread calls this once at start-up.
inline void enable_flush_to_zero() {
#if defined(__aarch64__)
  uint64_t fpcr;
  __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
  __asm__ volatile("msr fpcr, %0" : : "r"(fpcr | (1ull << 24)));  // FZ
#elif defined(__x86_64__) || defined(__i386__)
  unsigned int csr;
  __asm__ volatile("stmxcsr %0" : "=m"(csr));
  csr |= 0x8040;  // FTZ | DAZ
  __asm__ volatile("ldmxcsr %0" : : "m"(csr));
#endif
}

inline float clampf(float v, float lo, float hi) { return std::min(std::max(v, lo), hi); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float softclip(float x) {  // cheap tanh-like curve, exact at 0 and bounded at +-1
  x = clampf(x, -3.0f, 3.0f);
  return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
// The way out. Below FROM it does nothing at all, and above it's rounded off so it never passes 1.
// At 0 it's always rounding, which is thick on drums but turns a chord into notes nobody played.
inline float ceiling(float x, float from = 0.7f) {
  const float a = std::fabs(x);
  return a <= from ? x : std::copysign(from + (1 - from) * softclip((a - from) / (1 - from)), x);
}
inline float semis(float st) { return std::exp2(st / 12.0f); }
inline float midi_hz(float note) { return 440.0f * std::exp2((note - 69.0f) / 12.0f); }
inline float ms_samples(float ms) { return ms * 0.001f * kSr; }
inline float coef_ms(float ms) { return ms <= 0.01f ? 0.0f : std::exp(-1.0f / std::max(1.0f, ms_samples(ms))); }
inline bool finite(float x) { return std::isfinite(x); }

// xorshift32: fast, good enough for noise and randomisation.
struct Rng {
  uint32_t s = 0x9E3779B9u;
  Rng(uint32_t seed = 0x9E3779B9u) : s(seed ? seed : 1u) {}  // implicit, so members can brace-init a seed
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float uni() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }  // [0,1)
  float bi() { return uni() * 2.0f - 1.0f; }                                       // [-1,1)
};

// Wandering about slowly: it picks somewhere to go, eases over there, and picks again. A random step
// at every sample does wander too, but all those little jumps are noise, and they end up on the note.
struct Wander {
  float every = 0.5f;  // seconds, more or less
  float from = 0, to = 0, at = 1, rate = 0;
  float tick(Rng& rng) {
    if ((at += rate) >= 1) { at = 0; from = to; to = rng.bi(); rate = 1.0f / (kSr * every * (0.6f + 0.8f * rng.uni())); }
    return from + (to - from) * at * at * (3 - 2 * at);
  }
};

struct OnePole {  // lowpass; hp() is input minus lowpass
  float z = 0, a = 0;
  void set_hz(float hz) { a = std::exp(-kTwoPi * clampf(hz, 1.0f, 20000.0f) / kSr); }
  float lp(float x) { z = x + (z - x) * a; return z; }
  float hp(float x) { return x - lp(x); }
};

// Topology-preserving state-variable filter (Zavalishin). Stable under fast modulation.
struct Svf {
  float ic1 = 0, ic2 = 0, g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
  float lp = 0, bp = 0, hp = 0;
  void set(float hz, float q) {
    g = std::tan(kPi * clampf(hz, 10.0f, 18000.0f) / kSr);
    k = 1.0f / clampf(q, 0.3f, 40.0f);
    a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
  }
  void tick(float x) {
    float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
    lp = v2; bp = v1; hp = x - k * v1 - v2;
    if (!finite(ic1) || !finite(ic2)) { ic1 = ic2 = 0; lp = bp = hp = 0; }
  }
  float notch() const { return lp + hp; }
};

// Mono circular delay with fractional, linearly interpolated reads.
struct Delay {
  std::vector<float> buf;
  uint32_t mask = 0, w = 0;
  void init(int max_samples) {
    uint32_t n = 1;
    while (n < static_cast<uint32_t>(max_samples) + 2) n <<= 1;
    buf.assign(n, 0.0f); mask = n - 1; w = 0;
  }
  void clear() { std::fill(buf.begin(), buf.end(), 0.0f); }
  void push(float x) { buf[w] = x; w = (w + 1) & mask; }
  float read(float d) const {  // d samples ago, >= 1
    d = clampf(d, 1.0f, static_cast<float>(mask - 1));
    float rp = static_cast<float>(w) - d;
    while (rp < 0) rp += static_cast<float>(mask + 1);
    uint32_t i = static_cast<uint32_t>(rp);
    float f = rp - static_cast<float>(i);
    return lerp(buf[i & mask], buf[(i + 1) & mask], f);
  }
  float at(uint32_t ago) const { return buf[(w - ago) & mask]; }
};

// Attack-decay-sustain-release, exponential segments, gate driven, in eight kinds:
//   ADSR    rises, falls to the sustain, stays while it's held
//   ASR     rises and stays at full while it's held: no decay
//   SWELL   ADSR, rising slowly at first
//   LOOP    rises and falls again and again while it's held
//   PLUCK   falls all the way, held or not; letting go cuts it short
//   DRUM    stays at full for a moment, the punch, then falls all the way; letting go changes nothing
//   BELL    a strike that dies in DECAY over a ring that dies in RELEASE, SUSTAIN between the two; the same
//   1 SHOT  plays its whole shape, however short the tap
struct Env {
  enum Kind { Adsr, Asr, Swell, Loop, Pluck, Drum, Bell, OneShot, kKinds };
  static constexpr float kPunch = 0.15f;  // DRUM: how much of DECAY it stays at full for
  static bool rings(int k) { return k >= Drum; }  // letting go doesn't end it
  enum Stage { Idle, Attack, Decay, Sustain, Release } st = Idle;
  float v = 0, a = 0.001f, d = 0.999f, s = 0.7f, r = 0.999f;
  int kind = Adsr;
  float punch = 0, strike = 0, ring = 0;  // DRUM: samples left at full. BELL: its two parts
  int hold = 0;
  float p = 0, bend = 1;  // a bent attack: how far along it is, and the power it's bent by (1: straight)
  // curve, -1 to 1: the attack starts fast, or slow
  void set(float a_ms, float d_ms, float sus, float r_ms, int k = Adsr, float curve = 0) {
    kind = k;
    if (k == Loop) a_ms = std::max(a_ms, 2.0f);  // going round, a jump would click
    if (k == Swell) { a_ms = std::max(a_ms, 30.0f); curve = std::max(curve, 0.75f); }
    a = a_ms <= 0.5f ? 1.0f : 1.0f / ms_samples(a_ms);
    d = coef_ms(d_ms); s = k == Pluck || k == Drum ? 0.0f : k == Asr ? 1.0f : clampf(sus, 0.0f, 1.0f); r = coef_ms(r_ms);
    punch = ms_samples(d_ms) * kPunch;
    bend = curve == 0 ? 1.0f : std::exp2(curve * 2.0f);
  }
  void gate(bool on) {
    if (on) { st = Attack; p = bend == 1.0f ? 0.0f : std::pow(clampf(v, 0.0f, 1.0f), 1.0f / bend); }
    else if (!rings(kind) || st == Sustain) stop();
  }
  void jump(float to) { if (v > 1e-6f) { strike *= to / v; ring *= to / v; } v = to; }
  void stop() { if (st != Idle) st = Release; }  // let go of it whatever the kind
  float tick() {
    switch (st) {
      case Idle: return 0;
      case Attack:
        if (bend == 1.0f) v += a; else { p += a; v = p < 1 ? std::pow(p, bend) : 1.0f; }
        if (v >= 1) { v = 1; st = Decay; hold = static_cast<int>(punch); strike = 1 - s; ring = s; }
        break;
      case Decay:
        if (kind == Bell) { strike *= d; ring *= r; v = strike + ring; if (v < 1e-5f) { v = 0; st = Idle; } break; }
        if (kind == Drum && hold > 0) { --hold; break; }
        v = s + (v - s) * d;
        if (kind == Loop) { if (v - s < 0.05f * (1 - s) && s < 0.99f) gate(true); }
        else if (kind == OneShot) { if (v - s < 0.02f) st = Release; }
        else if (kind == Drum) { if (v < 1e-5f) { v = 0; st = Idle; } }
        else if (v - s < 1e-4f) st = Sustain;
        break;
      case Sustain: v = s; break;
      case Release: v *= r; if (v < 1e-5f) { v = 0; st = Idle; } break;
    }
    return v;
  }
  bool active() const { return st != Idle; }
};

// How loud a held note is x seconds in, for the pictures that go by the clock.
inline float env_at(int kind, float x, float a_ms, float d_ms, float s, float r_ms) {
  const float at = (kind == Env::Swell ? std::max(a_ms, 30.0f) : std::max(a_ms, 0.1f)) * 0.001f, d = std::max(d_ms, 1.0f) * 0.001f, r = std::max(r_ms, 1.0f) * 0.001f;
  if (kind == Env::Loop && s < 0.99f) x = std::fmod(x, at + 3 * d);
  if (x < at) return kind == Env::Swell ? std::pow(x / at, std::exp2(1.5f)) : x / at;
  x -= at;
  switch (kind) {
    case Env::Asr: return 1;
    case Env::Pluck: return std::exp(-x / d);
    case Env::Drum: return x < d * Env::kPunch ? 1.0f : std::exp(-(x - d * Env::kPunch) / d);
    case Env::Bell: return (1 - s) * std::exp(-x / d) + s * std::exp(-x / r);
    case Env::OneShot: if (x > 4 * d) return s * std::exp(-(x - 4 * d) / r); break;
    default: break;
  }
  return s + (1 - s) * std::exp(-x / d);
}

// A note's shape as the picture shows it: held, then let go at let_go (0-1 across). Returns the seconds it covers.
inline float env_curve(int kind, float a, float d, float s, float r, float curve, float* out, int n, float* let_go) {
  const float up = std::max(a, kind == Env::Swell ? 30.0f : 2.0f);
  const bool alone = Env::rings(kind);
  const float held = kind == Env::Loop ? (up + 3 * d) * 2.4f : alone ? 0.0f : kind == Env::Asr ? up + std::max(up, r) : up + std::max(2.5f * d, 40.0f);
  const float total = kind == Env::OneShot ? up + 4 * d + 3 * r : kind == Env::Drum ? up + (Env::kPunch + 4) * d : kind == Env::Bell ? up + 3 * std::max(d, s > 0.02f ? r : d) : held + 3 * r;
  constexpr int kEach = 32;
  const float scale = static_cast<float>(n * kEach) / ms_samples(total);  // the same envelope, run faster
  Env e;
  e.set(std::max(a * scale, 0.0f), d * scale, s, r * scale, kind, curve);
  if (kind == Env::Swell) e.a = 1.0f / std::max(1.0f, ms_samples(up * scale));
  if (kind == Env::Loop) e.a = 1.0f / std::max(1.0f, ms_samples(up * scale));
  e.d = std::exp(-1.0f / std::max(0.5f, ms_samples(d * scale)));
  e.r = std::exp(-1.0f / std::max(0.5f, ms_samples(r * scale)));
  e.punch = ms_samples(d * scale) * Env::kPunch;
  e.gate(true);
  const int off = static_cast<int>(held / total * static_cast<float>(n * kEach));
  for (int i = 0; i < n * kEach; ++i) {
    if (i == off && !alone) e.gate(false);
    const float v = e.tick();
    if (i % kEach == kEach / 2) out[i / kEach] = v;
  }
  *let_go = alone ? -1.0f : held / total;
  return total * 0.001f;
}

// Smooths parameter changes over ~10 ms so knob moves don't click.
struct Smooth {
  float v = 0, c = 0.995f;
  explicit Smooth(float init = 0) : v(init) {}
  float operator()(float target) { v = target + (v - target) * c; return v; }
};

// Envelope follower with separate attack and release.
struct Follower {
  float v = 0, ca = 0.9f, cr = 0.999f;
  void set(float att_ms, float rel_ms) { ca = coef_ms(att_ms); cr = coef_ms(rel_ms); }
  float tick(float x) { x = std::fabs(x); v = x > v ? x + (v - x) * ca : x + (v - x) * cr; return v; }
};

// A small stereo feedback-delay-network reverb, used by ECHO and the reverb inserts.
// Four delay lines with a Householder matrix, damping in the loop, modulated reads.
struct Fdn {
  Delay line[4];
  OnePole damp[4];
  Delay pre;
  float lens[4] = {1557, 1617, 1491, 1422};
  float phase = 0;
  void init() { for (auto& l : line) l.init(12000); pre.init(12000); }
  void clear() { for (auto& l : line) l.clear(); pre.clear(); }
  // size 0-1, decay seconds, damping 0-1, pre-delay ms, mod 0-1, width 0-1
  void process(float* l, float* r, int n, float size, float decay_s, float damping, float pre_ms, float mod, float width, float wet, bool freeze = false) {
    float scale = 0.35f + size * 1.4f;
    float g[4];
    for (int i = 0; i < 4; ++i) {
      float secs = lens[i] * scale / kSr;
      g[i] = freeze ? 0.9995f : std::pow(10.0f, -3.0f * secs / std::max(0.05f, decay_s));
      damp[i].set_hz(lerp(16000.0f, 1200.0f, damping));
    }
    for (int s = 0; s < n; ++s) {
      float in = freeze ? 0.0f : (l[s] + r[s]) * 0.5f;
      pre.push(in);
      float x = pre_ms > 0.5f ? pre.read(ms_samples(pre_ms)) : in;
      phase += 0.7f / kSr;
      if (phase > 1) phase -= 1;
      float o[4];
      for (int i = 0; i < 4; ++i) {
        float m = mod * 12.0f * std::sin(kTwoPi * (phase + 0.25f * static_cast<float>(i)));
        o[i] = damp[i].lp(line[i].read(lens[i] * scale + m)) * g[i];
      }
      float sum = (o[0] + o[1] + o[2] + o[3]) * 0.5f;
      for (int i = 0; i < 4; ++i) line[i].push(softclip(x + o[i] - sum));
      float wl = o[0] + o[2], wr = o[1] + o[3];
      float mid = (wl + wr) * 0.5f, side = (wl - wr) * 0.5f * width;
      l[s] = lerp(l[s], mid + side, wet);
      r[s] = lerp(r[s], mid - side, wet);
    }
  }
};

// Raised-cosine-to-rectangle grain window: contour 0 = soft, 1 = hard edges.
inline float window(float t, float contour) {
  t = clampf(t, 0.0f, 1.0f);
  float edge = lerp(0.5f, 0.02f, contour);
  if (t < edge) return 0.5f - 0.5f * std::cos(kPi * t / edge);
  if (t > 1 - edge) return 0.5f - 0.5f * std::cos(kPi * (1 - t) / edge);
  return 1.0f;
}

}  // namespace magpie::dsp
