// Playing a compiled file: ModuleSynth and ModuleEffect.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

#include "modules/module.hpp"

namespace magpie::modules {

using dsp::kBlock;
using dsp::kSr;

namespace {

using Slot = std::array<float, kBlock>;

struct State { double at = 0; float a = 0, b = 0; dsp::Svf f; dsp::Rng rng; dsp::Env env; bool set = false; };

// Everything one voice, or one side of an effect, remembers.
struct Memory {
  std::vector<State> st;
  std::vector<dsp::Delay> dl;
  std::vector<dsp::Apx> apx;
  std::vector<dsp::Fdn> hall;
  std::vector<float> was;
  void init(const Module& m, uint32_t seed) {
    st.resize(static_cast<size_t>(m.states));
    for (auto& s : st) s.rng = dsp::Rng(seed = seed * 1664525u + 1013904223u);
    dl.resize(static_cast<size_t>(m.delays));
    for (auto& d : dl) d.init(static_cast<int>(kSr * (m.synth ? 0.25f : 2.0f)));
    apx.resize(static_cast<size_t>(m.apxs));
    for (auto& a : apx) { a.init(); a.rng = dsp::Rng(seed += 77); }
    hall.resize(static_cast<size_t>(m.halls));
    for (auto& h : hall) h.init();
    was.assign(m.loops.size(), 0.0f);
  }
  void note() {  // a new note starts clean
    for (auto& s : st) { const auto keep = s.rng; s = State{}; s.rng = keep; s.b = s.rng.uni(); s.env.gate(true); }
    for (auto& d : dl) d.clear();
    std::fill(was.begin(), was.end(), 0.0f);
  }
};

// The step a saw or a square makes, rounded off enough not to alias badly.
float blep(float t, float dt) {
  if (dt <= 0) return 0;
  if (t < dt) { t /= dt; return t + t - t * t - 1; }
  if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
  return 0;
}

struct Machine {
  const Module& m;
  std::vector<Slot> slot;
  bool loops;
  int kind = 0;       // which kind of envelope they all are
  bool cut = false;   // everything off: even one that plays its whole shape
  double clock = 0;   // seconds since it was made: where every wheel() is by now
  float loud = -1;    // the loudest note's envelope
  const dsp::Bundle* samples = nullptr;
  const dsp::Sample* sample(const Node& n) const {
    if (!samples || n.sample < 0 || n.sample >= static_cast<int>(samples->size())) return nullptr;
    const auto* s = (*samples)[static_cast<size_t>(n.sample)].get();
    return s && s->frames() > 1 && s->r.size() == s->l.size() ? s : nullptr;
  }
  static float heard(const dsp::Sample& s, double at, int side) {  // between two frames
    const auto i = std::min(static_cast<size_t>(at), s.frames() - 1), j = std::min(i + 1, s.frames() - 1);
    const float t = static_cast<float>(at - static_cast<double>(i));
    const float l = dsp::lerp(s.l[i], s.l[j], t), r = dsp::lerp(s.r[i], s.r[j], t);
    return side == 1 ? l : side == 2 ? r : (l + r) * 0.5f;
  }
  explicit Machine(const Module& mod) : m(mod), slot(static_cast<size_t>(mod.slots)), loops(!mod.loops.empty()) {
    for (auto& s : slot) s.fill(0);
    for (const auto& [i, v] : m.constants) slot[static_cast<size_t>(i)].fill(v);
  }
  void give(int s, float v) { if (s >= 0) slot[static_cast<size_t>(s)].fill(v); }

  // The parts that hold still, once a period.
  void settle(int) { for (const auto& n : m.nodes) if (n.steady) { run(n, nullptr, 0, 1, true); slot[static_cast<size_t>(n.out)].fill(slot[static_cast<size_t>(n.out)][0]); } }
  void play(Memory& mem, int n, bool held) {
    if (!loops) { for (const auto& x : m.nodes) if (!x.steady) run(x, &mem, 0, n, held); return; }
    for (int i = 0; i < n; ++i) {
      for (size_t k = 0; k < m.loops.size(); ++k) slot[static_cast<size_t>(m.loops[k].read)][static_cast<size_t>(i)] = mem.was[k];
      for (const auto& x : m.nodes) if (!x.steady) run(x, &mem, i, i + 1, held);
      for (size_t k = 0; k < m.loops.size(); ++k) { const float v = slot[static_cast<size_t>(m.loops[k].write)][static_cast<size_t>(i)]; mem.was[k] = std::isfinite(v) ? std::clamp(v, -100000.0f, 100000.0f) : 0.0f; }
    }
  }

  void run(const Node& n, Memory* mem, int from, int to, bool held) {
    float* o = slot[static_cast<size_t>(n.out)].data();
    auto in = [&](size_t i) { return slot[static_cast<size_t>(n.in[i])].data(); };
    const float* a = n.in.empty() ? o : in(0);
    const float* b = n.in.size() > 1 ? in(1) : o;
    const float* c = n.in.size() > 2 ? in(2) : o;
    State* s = n.state >= 0 && mem ? &mem->st[static_cast<size_t>(n.state)] : nullptr;
    auto each = [&](auto f) { for (int i = from; i < to; ++i) o[i] = f(i); };
    switch (n.op) {
      case Op::Add: each([&](int i) { return a[i] + b[i]; }); break;
      case Op::Sub: each([&](int i) { return a[i] - b[i]; }); break;
      case Op::Mul: each([&](int i) { return a[i] * b[i]; }); break;
      case Op::Div: each([&](int i) { return std::fabs(b[i]) < 1e-9f ? 0.0f : a[i] / b[i]; }); break;
      case Op::Pow: each([&](int i) { return std::pow(std::max(0.0f, a[i]), std::clamp(b[i], -40.0f, 40.0f)); }); break;
      case Op::Neg: each([&](int i) { return -a[i]; }); break;
      case Op::Less: each([&](int i) { return a[i] < b[i] ? 1.0f : 0.0f; }); break;
      case Op::More: each([&](int i) { return a[i] > b[i] ? 1.0f : 0.0f; }); break;
      case Op::Same: each([&](int i) { return std::fabs(a[i] - b[i]) < 1e-4f ? 1.0f : 0.0f; }); break;
      case Op::And: each([&](int i) { return a[i] != 0 && b[i] != 0 ? 1.0f : 0.0f; }); break;
      case Op::Or: each([&](int i) { return a[i] != 0 || b[i] != 0 ? 1.0f : 0.0f; }); break;
      case Op::Not: each([&](int i) { return a[i] != 0 ? 0.0f : 1.0f; }); break;
      case Op::If: each([&](int i) { return a[i] != 0 ? b[i] : c[i]; }); break;
      case Op::Abs: each([&](int i) { return std::fabs(a[i]); }); break;
      case Op::Sqrt: each([&](int i) { return std::sqrt(std::max(0.0f, a[i])); }); break;
      case Op::Floor: each([&](int i) { return std::floor(a[i]); }); break;
      case Op::Round: each([&](int i) { return std::round(a[i]); }); break;
      case Op::Min: each([&](int i) { return std::min(a[i], b[i]); }); break;
      case Op::Max: each([&](int i) { return std::max(a[i], b[i]); }); break;
      case Op::Limit: each([&](int i) { return std::min(std::max(a[i], b[i]), std::max(b[i], c[i])); }); break;
      case Op::SinOf: each([&](int i) { return std::sin(a[i]); }); break;
      case Op::Semitones: each([&](int i) { return std::exp2(std::clamp(a[i], -120.0f, 120.0f) / 12.0f); }); break;
      case Op::Decibels: each([&](int i) { return std::pow(10.0f, std::clamp(a[i], -120.0f, 40.0f) / 20.0f); }); break;
      case Op::Mix: each([&](int i) { return dsp::lerp(a[i], b[i], std::clamp(c[i] * 0.01f, 0.0f, 1.0f)); }); break;
      case Op::Pick: each([&](int i) { return in(1 + static_cast<size_t>(std::clamp(static_cast<int>(std::lround(std::clamp(a[i], 0.0f, 100.0f))), 0, static_cast<int>(n.in.size()) - 2)))[i]; }); break;
      case Op::Sine: each([&](int i) { const float y = std::sin(dsp::kTwoPi * s->a); turn(*s, a[i]); return y; }); break;
      case Op::Wheel: each([&](int i) {  // it was turning before the note began, so two notes that need the same one are in step
        if (!s->set) {
          const double hz = std::isfinite(a[i]) ? std::fabs(static_cast<double>(a[i])) : 0.0;
          const double exact = hz > 1 ? 440.0 * std::exp2(std::round(768.0 * std::log2(hz / 440.0)) / 768.0) : hz, turns = exact * (clock + static_cast<double>(i) / static_cast<double>(kSr));
          s->a = static_cast<float>(turns - std::floor(turns)); s->set = true;
        }
        const float y = std::sin(dsp::kTwoPi * s->a);
        turn(*s, a[i]);
        return y;
      }); break;
      case Op::Saw: each([&](int i) { const float dt = step(a[i]), y = 2 * s->a - 1 - blep(s->a, dt); turn(*s, a[i]); return y; }); break;
      case Op::Square: each([&](int i) {
        const float dt = step(a[i]), w = std::clamp(b[i] * 0.01f, 0.02f, 0.98f);
        float t2 = s->a + 1 - w; t2 -= std::floor(t2);
        const float y = (s->a < w ? 1.0f : -1.0f) + blep(s->a, dt) - blep(t2, dt);
        turn(*s, a[i]);
        return y;
      }); break;
      case Op::Triangle: each([&](int i) { const float y = 1 - 4 * std::fabs(s->a - 0.5f); turn(*s, a[i]); return -y; }); break;
      case Op::Ramp: each([&](int i) { const float y = s->a; turn(*s, a[i]); return y; }); break;
      case Op::Play: {
        const auto* w = sample(n);
        const double end = w ? static_cast<double>(w->frames()) : 0;
        each([&](int i) {
          if (!w) return 0.0f;
          const double from_here = static_cast<double>(std::isfinite(b[i]) ? std::clamp(b[i] * 0.01f, 0.0f, 0.999f) : 0.0f) * end;
          if (!s->set) { s->at = from_here; s->set = true; }
          if (s->at >= end) { if (!(c[i] > 0)) return 0.0f; s->at = from_here + std::fmod(s->at - end, std::max(1.0, end - from_here)); }
          const float y = heard(*w, s->at, n.side);
          s->at += std::isfinite(a[i]) ? static_cast<double>(std::clamp(a[i] / 130.8128f, 0.0f, 64.0f)) : 0.0;
          return y;
        });
        break;
      }
      case Op::Read: {
        const auto* w = sample(n);
        each([&](int i) { return w && std::isfinite(a[i]) ? heard(*w, static_cast<double>(std::clamp(a[i], 0.0f, 1.0f)) * static_cast<double>(w->frames() - 1), 0) : 0.0f; });
        break;
      }
      case Op::Length: { const auto* w = sample(n); const float len = w ? static_cast<float>(w->frames()) / kSr : 0.0f; each([&](int) { return len; }); break; }
      case Op::Noise: each([&](int) { return s->rng.bi(); }); break;
      case Op::Random: if (!s->set && !m.synth) { s->b = s->rng.uni(); } s->set = true; each([&](int) { return s->b; }); break;
      case Op::Envelope: {
        const float* r = in(3);
        s->env.set(a[from], std::max(1.0f, b[from]), std::clamp(c[from] * 0.01f, 0.0f, 1.0f), std::max(2.0f, r[from]), kind);
        if (cut) s->env.stop();
        else if (!held && s->env.st != dsp::Env::Release && s->env.st != dsp::Env::Idle) s->env.gate(false);
        each([&](int) { return s->env.tick(); });
        if (n.in[0] == m.shape[0] && n.in[1] == m.shape[1] && n.in[3] == m.shape[3]) loud = std::max(loud, s->env.v);
        break;
      }
      case Op::Lowpass: case Op::Highpass: case Op::Bandpass: each([&](int i) {
        if (!s->set || std::fabs(b[i] - s->a) > std::fabs(s->a) * 0.002f || c[i] != s->b) {
          s->a = b[i]; s->b = c[i]; s->set = true;
          const float q = std::clamp(c[i] * 0.01f, 0.0f, 1.0f);
          s->f.set(std::isfinite(b[i]) ? b[i] : 1000.0f, 0.7f + q * q * 18.0f);
        }
        s->f.tick(std::clamp(a[i], -20.0f, 20.0f));
        return n.op == Op::Lowpass ? s->f.lp : n.op == Op::Highpass ? s->f.hp : s->f.bp * s->f.k;
      }); break;
      case Op::Delay: {
        auto& d = mem->dl[static_cast<size_t>(n.delay)];
        each([&](int i) {
          const float y = d.read(std::isfinite(b[i]) ? b[i] * kSr : 1.0f);
          const float x = a[i] + y * std::clamp(c[i] * 0.01f, 0.0f, 0.99f);
          d.push(std::isfinite(x) ? std::clamp(x, -8.0f, 8.0f) : 0.0f);
          return y;
        });
        break;
      }
      case Op::Smooth: each([&](int i) { if (!s->set) { s->a = a[i]; s->set = true; } if (b[i] != s->b || s->f.a1 == 0) { s->b = b[i]; s->f.a1 = 1 - dsp::coef_ms(std::max(0.02f, b[i])); } s->a += (a[i] - s->a) * s->f.a1; if (!std::isfinite(s->a)) s->a = 0; return s->a; }); break;
      case Op::Hold: each([&](int i) { s->a += std::clamp(b[i], 0.0f, kSr) / kSr; if (!s->set || s->a >= 1) { s->a -= std::floor(s->a); s->b = a[i]; s->set = true; } return s->b; }); break;
      case Op::Soft: each([&](int i) { return dsp::softclip(a[i]); }); break;
      case Op::Hard: each([&](int i) { return std::clamp(a[i], -1.0f, 1.0f); }); break;
      case Op::Fold: each([&](int i) { const float x = std::clamp(a[i], -50.0f, 50.0f) * 0.25f + 0.25f; return 4 * std::fabs(x - std::floor(x + 0.5f)) - 1; }); break;
      case Op::Crush: each([&](int i) { const float k = std::exp2(std::clamp(b[i], 1.0f, 16.0f) - 1); return std::round(a[i] * k) / k; }); break;
      case Op::Glitch: { auto& x = mem->apx[static_cast<size_t>(n.apx)]; each([&](int i) { x.amount = std::clamp(b[i], 0.0f, 100.0f); const float y = x.process(a[i]); return y; }); break; }
      case Op::Reverb: {
        std::array<float, kBlock> l{}, r{};
        for (int i = from; i < to; ++i) l[static_cast<size_t>(i - from)] = r[static_cast<size_t>(i - from)] = std::isfinite(a[i]) ? std::clamp(a[i], -4.0f, 4.0f) : 0.0f;
        mem->hall[static_cast<size_t>(n.hall)].process(l.data(), r.data(), to - from, 0.6f, std::clamp(b[from], 0.1f, 30.0f), 0.3f, 0, 0.3f, 1, 1);
        for (int i = from; i < to; ++i) o[i] = l[static_cast<size_t>(i - from)];
        break;
      }
    }
  }
  static float step(float hz) { return std::isfinite(hz) ? std::clamp(std::fabs(hz) / kSr, 0.0f, 0.5f) : 0.0f; }
  static void turn(State& s, float hz) { s.a += std::isfinite(hz) ? std::clamp(hz / kSr, -0.5f, 0.5f) : 0.0f; s.a -= std::floor(s.a); }
};

float safe(float x) { return std::isfinite(x) ? std::clamp(x, -4.0f, 4.0f) : 0.0f; }

// What both kinds share: the knobs, the clock and the picture.
class Base : public dsp::Device {
 public:
  explicit Base(const Module& m) : Device(m.spec), m_(m), vm_(m) {
    if (m.pictures.empty()) return;
    seen_.assign(static_cast<size_t>(m.slots), 0.0f);
    for (const auto& [i, x] : m.constants) seen_[static_cast<size_t>(i)] = x;
    for (const auto& p : m.pictures) if (p.kind == Picture::Kind::Trace) { Trace t; t.slot = p.value; t.every = t.left = std::max(1, static_cast<int>(p.seconds * kSr / 128)); traces_.push_back(t); }
  }
  void visual(dsp::Visual& v) const override {
    v.kind = dsp::Visual::Kind::Module;
    v.na = 64;
    for (size_t i = 0; i < 64; ++i) v.a[i] = scope_[(at_ + i) % 64];
    draw(v);
    v.effect = m_.about;
    std::string has;  // or what's in it, once something is
    for (size_t k = 0; held_ && k < held_->size() && k < m_.samples.size(); ++k) {
      const auto& s = (*held_)[k];
      if (!s || s->path == "(init)") continue;
      std::string n = s->path.substr(s->path.rfind('/') + 1);
      if (const auto dot = n.rfind('.'); dot != std::string::npos) n.resize(dot);
      has += (has.empty() ? "" : " · ") + m_.samples[k] + " " + (n.empty() ? "RECORDED" : n.substr(0, 12));
    }
    if (!has.empty()) v.effect = has;
  }
  int slots() const override { return static_cast<int>(m_.samples.size()); }
  std::string slot_name(int k) const override { return m_.samples[static_cast<size_t>(k)]; }
  std::string slot_from(int k) const override { return m_.samples_from[static_cast<size_t>(k)]; }
  dsp::BundlePtr bundle() const override { return held_; }
  void set_bundle(dsp::BundlePtr b) override { held_ = std::move(b); vm_.samples = held_.get(); }

  // Its own picture, if it asks for one. The numbers are the ones its sound had last.
  void draw(dsp::Visual& v) const {
    if (m_.pictures.empty()) return;
    if (!look_) look_ = std::make_unique<Machine>(m_);
    look_->samples = held_.get();
    rest(*look_);
    int bars = 0, bar = 0;
    for (const auto& p : m_.pictures) bars += p.kind == Picture::Kind::Bar;
    using L = dsp::Visual::Layer;
    size_t trace = 0;
    for (const auto& p : m_.pictures) {
      L to;
      to.dim = p.dim; to.half = p.half;
      auto up = [&](float x) { return std::isfinite(x) ? std::clamp((x - p.low) / (p.high - p.low), 0.0f, 1.0f) : 0.0f; };
      if (p.kind == Picture::Kind::Trace) {
        const auto& t = traces_[trace++];
        for (size_t i = 0; i < t.v.size(); ++i) to.a[i] = up(t.v[(t.at + i) % t.v.size()]);
      } else if (p.kind == Picture::Kind::Sample) {
        to.kind = L::Kind::Outline;
        to.a.fill(0.5f); to.b.fill(0.5f);
        Node n; n.sample = p.sample;
        if (const auto* s = look_->sample(n)) {
          const size_t each = s->frames() / to.a.size() + 1, skip = std::max<size_t>(1, each / 48);
          for (size_t i = 0; i < to.a.size(); ++i) {
            float hi = 0, lo = 0;
            for (size_t f = i * s->frames() / to.a.size(), e = std::min(f + each, s->frames()); f < e; f += skip) { const float x = (s->l[f] + s->r[f]) * 0.5f; hi = std::max(hi, x); lo = std::min(lo, x); }
            to.a[i] = std::clamp(0.5f + hi * 0.5f, 0.0f, 1.0f); to.b[i] = std::clamp(0.5f + lo * 0.5f, 0.0f, 1.0f);
          }
        }
      } else {
        auto& x = look_->slot[static_cast<size_t>(p.across)];
        const float was = x[0];
        for (int i = 0; i < kBlock; ++i) x[static_cast<size_t>(i)] = p.from + (p.to - p.from) * static_cast<float>(i) / static_cast<float>(kBlock - 1);
        if (p.kind == Picture::Kind::Stack) {  // the far one first, so the near ones cover it
          constexpr int kDeep = 9;
          auto& z = look_->slot[static_cast<size_t>(p.through)];
          const float now = z[0], along = std::clamp((now - p.front) / (std::fabs(p.back - p.front) < 1e-9f ? 1.0f : p.back - p.front), 0.0f, 1.0f);
          const int lit = std::isfinite(along) ? static_cast<int>(std::lround(along * (kDeep - 1))) : 0;
          for (int k = kDeep; k-- > 0;) {
            const float t = static_cast<float>(k) / (kDeep - 1);
            z.fill(p.front + (p.back - p.front) * t);
            for (const auto& n : p.nodes) look_->run(n, nullptr, 0, kBlock, true);
            const auto& y = look_->slot[static_cast<size_t>(p.value)];
            to.back = t; to.dim = k != lit;
            for (size_t i = 0; i < to.a.size(); ++i) to.a[i] = up(y[i * (kBlock - 1) / (to.a.size() - 1)]);
            v.layers.push_back(to);
          }
          z.fill(now);
          x.fill(was);
          for (const auto& n : p.nodes) if (static_cast<size_t>(n.out) < seen_.size()) look_->slot[static_cast<size_t>(n.out)].fill(seen_[static_cast<size_t>(n.out)]);
          continue;
        }
        for (const auto& n : p.nodes) look_->run(n, nullptr, 0, kBlock, true);
        const auto& y = look_->slot[static_cast<size_t>(p.value)];
        if (p.kind == Picture::Kind::Line) { for (size_t i = 0; i < to.a.size(); ++i) to.a[i] = up(y[i * (kBlock - 1) / (to.a.size() - 1)]); }
        else if (p.kind == Picture::Kind::Bar) { to.kind = L::Kind::Bar; to.a[0] = up(y[0]); to.bar = bar++; to.bars = bars; }
        else { to.kind = L::Kind::Dot; to.a[0] = std::isfinite(y[0]) ? std::clamp(y[0], 0.0f, 1.0f) : 0; to.b[0] = up(look_->slot[static_cast<size_t>(p.up)][0]); }
        x.fill(was);
        for (const auto& n : p.nodes) if (static_cast<size_t>(n.out) < seen_.size()) look_->slot[static_cast<size_t>(n.out)].fill(seen_[static_cast<size_t>(n.out)]);  // as it was, for the next line
      }
      v.layers.push_back(std::move(to));
    }
  }

 protected:
  // Fills a machine with what everything was last.
  virtual void rest(Machine& to) const { for (size_t i = 0; i < seen_.size(); ++i) to.slot[i].fill(seen_[i]); }
  struct Trace { int slot = 0; int every = 1, left = 1; float most = 0; std::array<float, 128> v{}; size_t at = 0; };
  mutable std::unique_ptr<Machine> look_;
  mutable std::vector<float> seen_;
  std::vector<Trace> traces_;
  void remember(int n) {  // after the newest note, or an effect's left side
    if (m_.pictures.empty()) return;
    for (size_t i = 0; i < seen_.size(); ++i) seen_[i] = vm_.slot[i][static_cast<size_t>(n - 1)];
    for (auto& t : traces_) {
      const auto& x = vm_.slot[static_cast<size_t>(t.slot)];
      for (int i = 0; i < n; ++i) follow(t, x[static_cast<size_t>(i)]);
    }
  }
  static void follow(Trace& t, float x) {  // the furthest from nothing in each stretch, so a peak is never missed
    if (std::fabs(x) >= std::fabs(t.most)) t.most = std::isfinite(x) ? x : 0;
    if (--t.left > 0) return;
    t.left = t.every; t.v[t.at] = t.most; t.at = (t.at + 1) % t.v.size(); t.most = 0;
  }
  const Module& m_;
  Machine vm_;
  dsp::BundlePtr held_;
  std::array<float, 64> scope_{};
  size_t at_ = 0;
  double time_ = 0;
  void begin(int n, const dsp::Ctx& c) {
    for (size_t k = 0; k < m_.knob_slot.size(); ++k) vm_.give(m_.knob_slot[k], v(static_cast<int>(k)));
    vm_.give(m_.given.tempo, c.bpm);
    vm_.give(m_.given.beat, 60.0f / c.bpm);
    if (m_.given.time >= 0) for (int i = 0; i < n; ++i) vm_.slot[static_cast<size_t>(m_.given.time)][static_cast<size_t>(i)] = static_cast<float>(time_ + static_cast<double>(i) / static_cast<double>(kSr));
    vm_.clock = time_;
    time_ += static_cast<double>(n) / static_cast<double>(kSr);
  }
  void look(const float* l, int n) {  // four points a period: about 40 ms across the screen
    for (int i = 0; i < n; i += 32) { scope_[at_] = std::clamp(l[i], -1.0f, 1.0f); at_ = (at_ + 1) % 64; }
  }
};

class ModuleSynth final : public Base {
 public:
  explicit ModuleSynth(const Module& m) : Base(m), voices_(static_cast<size_t>(m.voices)) {
    uint32_t seed = 11;
    for (auto& vc : voices_) vc.mem.init(m, seed += 101);
  }
  int tuning() const override { return m_.tuning >= 0 ? vi(m_.tuning) : 0; }
  void note_on(int degree, float vel) override {
    Voice* to = &voices_[0];
    for (auto& vc : voices_) {  // a free one, or the oldest
      if (!vc.sounding) { to = &vc; break; }
      if (vc.born < to->born) to = &vc;
    }
    to->mem.note();
    to->degree = degree; to->vel = vel; to->press = to->want = 0; to->held = to->sounding = true; to->age = 0; to->quiet = 0; to->fade = 0; to->cut = false; to->env = dsp::Env{}; to->env.gate(true);
    to->born = ++count_;
  }
  void note_off(int degree) override { for (auto& vc : voices_) if (vc.held && vc.degree == degree) vc.held = false; }
  void pressure(int degree, float p) override { for (auto& vc : voices_) if (vc.held && vc.degree == degree) vc.want = p; }
  void all_off() override { for (auto& vc : voices_) { vc.held = false; vc.cut = true; } }
  bool envelope(Shape* s) const override {
    if (m_.envelope < 0) return false;
    s->kind = vi(m_.envelope);
    float* to[] = {&s->a, &s->d, &s->s, &s->r};
    for (size_t k = 0; k < 4; ++k) *to[k] = m_.adsr[k] >= 0 ? v(m_.adsr[k]) : vm_.slot[static_cast<size_t>(m_.shape[k])][0];
    s->a = std::clamp(std::isfinite(s->a) ? s->a : 0.0f, 0.0f, 20000.0f);
    s->d = std::clamp(std::isfinite(s->d) ? s->d : 1.0f, 1.0f, 20000.0f);
    s->r = std::clamp(std::isfinite(s->r) ? s->r : 2.0f, 2.0f, 20000.0f);
    s->s = std::clamp(std::isfinite(s->s) ? s->s * 0.01f : 0.0f, 0.0f, 1.0f);
    s->now = loud_;
    return true;
  }
  void kill() override { for (auto& vc : voices_) vc.held = vc.sounding = false; }
  void action(int i, bool down, float p) override { if (i == 3) { if (down) note_on(0, 0.6f + 0.4f * p); else note_off(0); } }
  void process(float* l, float* r, int n, const dsp::Ctx& c) override {
    begin(n, c);
    const float gain = (m_.level >= 0 ? params::db_to_gain(v(m_.level)) : 1.0f) * 0.35f;
    const float root = 48.0f + (m_.root >= 0 ? static_cast<float>(vi(m_.root)) : 0.0f);
    std::array<float, kBlock> seen{};
    bool settled = false;
    vm_.kind = m_.envelope >= 0 ? vi(m_.envelope) : 0;
    vm_.loud = -1;
    if (m_.shaped && ++looked_ % 32 == 0) { vm_.settle(n); settled = m_.given.hit < 0; }  // the picture follows the knobs with nothing playing
    const Voice* newest = nullptr;
    for (const auto& vc : voices_) if (vc.sounding && (!newest || vc.born > newest->born)) newest = &vc;
    playing_ = newest != nullptr;
    if (!newest) for (auto& t : traces_) for (int i = 0; i < n; ++i) follow(t, 0);
    int down = 0;
    for (const auto& vc : voices_) down += vc.sounding && vc.held;
    const float keys_were = keys_, keys_to = static_cast<float>(std::max(1, down));
    keys_ += (keys_to - keys_) * (1 - dsp::coef_ms((keys_to > keys_ ? 8.0f : 90.0f) / static_cast<float>(n)));  // quickly up, and slowly back so the ones let go don't swell
    for (auto& vc : voices_) {
      if (!vc.sounding) continue;
      vm_.cut = vc.cut;
      vm_.give(m_.given.note, dsp::tuning(tuning()).hz(vc.degree, root) * dsp::bend_ratio(tuning(), vc.degree, bend));
      vm_.give(m_.given.hit, vc.vel);
      vm_.give(m_.given.held, vc.held ? 1.0f : 0.0f);
      auto ramp = [&](int s, float from, float by) { if (s >= 0) for (int i = 0; i < n; ++i) vm_.slot[static_cast<size_t>(s)][static_cast<size_t>(i)] = from + by * static_cast<float>(i); };
      const float to = vc.press + (vc.want - vc.press) * 0.12f;
      ramp(m_.given.press, vc.press, (to - vc.press) / static_cast<float>(n));
      vc.press = to;
      ramp(m_.given.age, vc.age, 1.0f / kSr);
      ramp(m_.given.keys, keys_were, (keys_ - keys_were) / static_cast<float>(n));
      vc.age += static_cast<float>(n) / kSr;
      if (!settled || m_.given.hit >= 0) { vm_.settle(n); settled = true; }
      vm_.play(vc.mem, n, vc.held);
      if (&vc == newest) remember(n);
      const float* a = m_.left >= 0 ? vm_.slot[static_cast<size_t>(m_.left)].data() : vm_.slot[static_cast<size_t>(m_.out)].data();
      const float* b = m_.right >= 0 ? vm_.slot[static_cast<size_t>(m_.right)].data() : a;
      float peak = 0;
      const bool own = m_.adsr[0] >= 0;
      if (own) {
        vc.env.set(v(m_.adsr[0]), v(m_.adsr[1]), pct(m_.adsr[2]), v(m_.adsr[3]), vm_.kind);
        if (vc.cut) vc.env.stop();
        else if (!vc.held && vc.env.st != dsp::Env::Release && vc.env.active()) vc.env.gate(false);
      }
      for (int i = 0; i < n; ++i) {
        // without an envelope of its own a note still starts and stops cleanly
        const float want = m_.shaped || vc.held ? 1.0f : 0.0f;
        vc.fade += (want - vc.fade) * (want > vc.fade ? 0.02f : 0.0012f);
        const float g = (own ? vc.env.tick() : vc.fade) * gain;  // or with the one it was given
        const float x = safe(a[i]) * g, y = safe(b[i]) * g;
        l[i] += x; r[i] += y; seen[static_cast<size_t>(i)] += x;
        peak = std::max(peak, std::max(std::fabs(x), std::fabs(y)));
      }
      if (own) vm_.loud = std::max(vm_.loud, vc.env.v);
      vc.quiet = !vc.held && peak < 1e-4f ? vc.quiet + n : 0;
      if (vc.quiet > static_cast<int>(kSr * 0.3f) || (!vc.held && vc.age > 60)) vc.sounding = false;  // it has died away
    }
    look(seen.data(), n);
    loud_ = vm_.loud;
  }

  // Nothing playing: as if pad 1 had just been hit, so a picture still follows the knobs.
  void rest(Machine& to) const override {
    if (playing_) { Base::rest(to); return; }
    if (!first_) { first_ = std::make_unique<Memory>(); first_->init(m_, 5); }
    first_->note();
    for (size_t k = 0; k < m_.knob_slot.size(); ++k) to.give(m_.knob_slot[k], v(static_cast<int>(k)));
    const float root = 48.0f + (m_.root >= 0 ? static_cast<float>(vi(m_.root)) : 0.0f);
    to.give(m_.given.note, dsp::tuning(tuning()).hz(0, root));
    to.give(m_.given.hit, 1); to.give(m_.given.held, 1); to.give(m_.given.press, 0); to.give(m_.given.age, 0); to.give(m_.given.keys, 1);
    to.give(m_.given.tempo, 120); to.give(m_.given.beat, 0.5f); to.give(m_.given.time, 0);
    for (const auto& [i, x] : m_.constants) to.give(i, x);
    to.settle(kBlock);
    to.play(*first_, 1, true);
    for (size_t i = 0; i < seen_.size(); ++i) { seen_[i] = to.slot[i][0]; to.slot[i].fill(seen_[i]); }
  }

 private:
  mutable std::unique_ptr<Memory> first_;
  bool playing_ = false;
  float loud_ = -1, keys_ = 1;
  uint32_t looked_ = 0;
  struct Voice { Memory mem; dsp::Env env; bool cut = false; int degree = 0; float vel = 0, press = 0, want = 0, age = 0, fade = 0; bool held = false, sounding = false; int quiet = 0; uint32_t born = 0; };
  std::vector<Voice> voices_;
  uint32_t count_ = 0;
};

class ModuleEffect final : public Base {
 public:
  explicit ModuleEffect(const Module& m) : Base(m) { side_[0].init(m, 7); if (!m.stereo) side_[1].init(m, 9); }
  void process(float* l, float* r, int n, const dsp::Ctx& c) override {
    begin(n, c);
    vm_.settle(n);
    const float wet = m_.mix >= 0 ? pct(m_.mix) : 1.0f;
    auto put = [&](int s, auto f) { if (s >= 0) for (int i = 0; i < n; ++i) vm_.slot[static_cast<size_t>(s)][static_cast<size_t>(i)] = f(i); };
    auto out = [&](float* to, int s) { const float* x = vm_.slot[static_cast<size_t>(s)].data(); for (int i = 0; i < n; ++i) to[i] = dsp::lerp(to[i], safe(x[i]), wet); };
    if (m_.stereo) {
      put(m_.given.in, [&](int i) { return (l[i] + r[i]) * 0.5f; });
      put(m_.given.left, [&](int i) { return l[i]; });
      put(m_.given.right, [&](int i) { return r[i]; });
      vm_.play(side_[0], n, true);
      remember(n);
      out(l, m_.left >= 0 ? m_.left : m_.out);
      out(r, m_.right >= 0 ? m_.right : m_.out);
    } else {  // the same thing done to each side
      int k = 0;
      for (float* x : {l, r}) {
        put(m_.given.in, [&](int i) { return x[i]; });
        vm_.play(side_[k++], n, true);
        if (k == 1) remember(n);
        out(x, m_.out);
      }
    }
    look(l, n);
  }

 private:
  std::array<Memory, 2> side_;
};

// One drum of STRIKE's, from a file. STRIKE has the knobs, the levels and the hands.
class ScriptDrum final : public dsp::DrumVoice {
 public:
  explicit ScriptDrum(const Module& m) : m_(m), vm_(m) { static std::atomic<uint32_t> seed{31}; mem_.init(m, seed += 57); }
  void strike(float hit) override { mem_.note(); hit_ = hit; age_ = 0; press_ = 0; }
  void render(float* out, int n, const dsp::DrumNow& now) override {
    const auto& g = m_.given;
    vm_.give(g.hit, hit_); vm_.give(g.held, now.held ? 1.0f : 0.0f);
    vm_.give(g.tune, now.tune); vm_.give(g.decay, now.decay); vm_.give(g.tone, now.tone); vm_.give(g.snap, now.snap);
    vm_.give(g.tempo, now.bpm); vm_.give(g.beat, 60.0f / std::max(1.0f, now.bpm));
    auto ramp = [&](int s, float from, float by) { if (s >= 0) for (int i = 0; i < n; ++i) vm_.slot[static_cast<size_t>(s)][static_cast<size_t>(i)] = from + by * static_cast<float>(i); };
    const float to = press_ + (now.press - press_) * 0.12f;
    ramp(g.press, press_, (to - press_) / static_cast<float>(n));
    press_ = to;
    ramp(g.age, age_, 1.0f / kSr);
    ramp(g.time, time_, 1.0f / kSr);
    age_ += static_cast<float>(n) / kSr; time_ += static_cast<float>(n) / kSr;
    vm_.settle(n);
    vm_.clock = static_cast<double>(time_);
    vm_.play(mem_, n, now.held);
    const float* x = vm_.slot[static_cast<size_t>(m_.out)].data();
    for (int i = 0; i < n; ++i) out[i] = safe(x[i]);
  }

 private:
  const Module& m_;
  Machine vm_;
  Memory mem_;
  float hit_ = 1, age_ = 0, time_ = 0, press_ = 0;
};
struct Script final : dsp::DrumScript {
  explicit Script(const Module& mod) : m(mod) {}
  const Module& m;  // the library never lets go of one
  std::unique_ptr<dsp::DrumVoice> voice() const override { return std::make_unique<ScriptDrum>(m); }
  const char* name() const override { return m.spec.name; }
  const std::vector<std::pair<std::string, float>>& starts() const override { return m.starts; }
};

}  // namespace

dsp::SamplePtr Library::drum(std::string_view file) const {
  const auto* m = drum_module(file);
  if (!m) return nullptr;
  for (const auto& [mod, s] : drums_) if (mod == m) return s;
  auto s = std::make_shared<dsp::Sample>();
  s->drum = std::make_shared<Script>(*m);
  s->path = m->file;
  drums_.push_back({m, s});
  return s;
}

std::unique_ptr<dsp::Device> Library::make(std::string_view id) const {
  const auto* m = find(id);
  if (!m) return nullptr;
  if (m->synth) return std::make_unique<ModuleSynth>(*m);
  return std::make_unique<ModuleEffect>(*m);
}

}  // namespace magpie::modules
