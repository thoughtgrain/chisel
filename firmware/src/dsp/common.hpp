// DSP building blocks shared by every device. Header-only and allocation-free
// once constructed, so they're safe on the audio thread.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace chisel::dsp {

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

// Attack-decay-sustain-release, exponential segments, gate driven.
struct Env {
  enum Stage { Idle, Attack, Decay, Sustain, Release } st = Idle;
  float v = 0, a = 0.001f, d = 0.999f, s = 0.7f, r = 0.999f;
  void set(float a_ms, float d_ms, float sus, float r_ms) {
    a = a_ms <= 0.5f ? 1.0f : 1.0f / ms_samples(a_ms);
    d = coef_ms(d_ms); s = clampf(sus, 0.0f, 1.0f); r = coef_ms(r_ms);
  }
  void gate(bool on) { st = on ? Attack : (st == Idle ? Idle : Release); }
  float tick() {
    switch (st) {
      case Idle: return 0;
      case Attack: v += a; if (v >= 1) { v = 1; st = Decay; } break;
      case Decay: v = s + (v - s) * d; if (v - s < 1e-4f) st = Sustain; break;
      case Sustain: v = s; break;
      case Release: v *= r; if (v < 1e-5f) { v = 0; st = Idle; } break;
    }
    return v;
  }
  bool active() const { return st != Idle; }
};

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

}  // namespace chisel::dsp
