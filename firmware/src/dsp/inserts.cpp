// The insert library: 23 effects in seven families. Each family reads its
// parameters by label at the start of every period, so an effect only needs
// the labels its page in the map actually has.
#include <cmath>
#include <cstring>

#include "dsp/effects.hpp"

namespace magpie::dsp {

namespace {
bool in(std::string_view id, std::initializer_list<const char*> ids) {
  for (const char* s : ids) if (id == s) return true;
  return false;
}
// 16-step gate patterns for the GATE insert (bit 15 = step 1).
constexpr uint16_t kGatePatterns[8] = {0xAAAA, 0x8888, 0xEEEE, 0xA5A5, 0x9249, 0xF0F0, 0xB6DB, 0xDB6D};

// A two-tap granular pitch shifter over a delay line.
float shift(Delay& d, double& ph, float ratio, float window_samples) {
  ph += static_cast<double>(1.0f - ratio) / static_cast<double>(window_samples);
  ph -= std::floor(ph);
  float p1 = static_cast<float>(ph), p2 = p1 + 0.5f;
  if (p2 >= 1) p2 -= 1;
  float a = d.read(1.0f + p1 * window_samples), b = d.read(1.0f + p2 * window_samples);
  return a * std::sin(kPi * p1) + b * std::sin(kPi * p2);
}
}  // namespace

InsertFx::InsertFx(const params::DeviceSpec& s) : Device(s) {
  std::string_view id = s.id;
  if (in(id, {"filter", "lowpass", "comb", "fold"})) fam_ = Family::Filter;
  else if (in(id, {"eq", "paraeq"})) fam_ = Family::Eq;
  else if (in(id, {"chorus", "flanger", "phaser", "wow", "pitch", "shifter"})) fam_ = Family::Mod;
  else if (in(id, {"gate", "transient", "comp"})) fam_ = Family::Dyn;
  else if (in(id, {"crush", "shaper"})) fam_ = Family::Dirt;
  else if (in(id, {"delay", "tapedly"})) fam_ = Family::Delay;
  else fam_ = Family::Reverb;
  int max_delay = fam_ == Family::Delay ? static_cast<int>(kSr * 4) : static_cast<int>(kSr * 0.25f);
  for (auto& d : dl_) d.init(max_delay);
  if (fam_ == Family::Reverb) fdn_.init();
  fol_.set(2, 200); fol2_.set(20, 300);
}

void InsertFx::process(float* l, float* r, int n, const Ctx& c) {
  for (int s = 0; s < n; ++s) peak_in_ = std::max(peak_in_, std::max(std::fabs(l[s]), std::fabs(r[s])));
  beat_ = c.beat; spb_ = c.samples_per_beat();
  switch (fam_) {
    case Family::Filter: filter(l, r, n, c); break;
    case Family::Eq: eq(l, r, n); break;
    case Family::Mod: mod(l, r, n, c); break;
    case Family::Dyn: dyn(l, r, n, c); break;
    case Family::Dirt: dirt(l, r, n); break;
    case Family::Delay: delay(l, r, n, c); break;
    case Family::Reverb: reverb(l, r, n); break;
  }
  for (int s = 0; s < n; ++s) peak_out_ = std::max(peak_out_, std::max(std::fabs(l[s]), std::fabs(r[s])));
  if (++hist_sub_ >= 4) {
    hist_sub_ = 0;
    hist_in_[static_cast<size_t>(hist_pos_)] = std::min(1.0f, peak_in_);
    hist_out_[static_cast<size_t>(hist_pos_)] = std::min(1.0f, peak_out_);
    hist_pos_ = (hist_pos_ + 1) % 64;
    peak_in_ = peak_out_ = 0;
  }
}

#define V(label, fallback) val(p(label), fallback)
#define PCT(label, fallback) (V(label, fallback) * 0.01f)

void InsertFx::filter(float* l, float* r, int n, const Ctx& c) {
  std::string_view id = spec_.id;
  const float wet = PCT("WET", 100);
  if (id == "comb") {
    const float hz = V("FREQ", 220), fb = PCT("FDBK", 60) * 0.97f * (V("POLARITY", 0) > 0.5f ? -1.0f : 1.0f);
    const float spread = PCT("SPREAD", 0), lfo_amt = PCT("LFO AMT", 0);
    const float lfo_rate = 1.0f / std::max(64.0f, params::div_beats(spec_.params[p("LFO RATE")].names[static_cast<size_t>(vi(p("LFO RATE")))]) * c.samples_per_beat());
    op_[0].set_hz(lerp(16000.0f, 1500.0f, PCT("DAMP", 30))); op_[1].set_hz(lerp(16000.0f, 1500.0f, PCT("DAMP", 30)));
    for (int s = 0; s < n; ++s) {
      phase_ += lfo_rate; phase_ -= std::floor(phase_);
      float m = 1.0f + lfo_amt * 0.3f * std::sin(kTwoPi * static_cast<float>(phase_));
      float dl = kSr / hz * m, dr = dl * (1.0f + spread * 0.05f);
      float yl = op_[0].lp(dl_[0].read(dl)), yr = op_[1].lp(dl_[1].read(dr));
      dl_[0].push(softclip(l[s] + yl * fb)); dl_[1].push(softclip(r[s] + yr * fb));
      l[s] = lerp(l[s], yl, wet); r[s] = lerp(r[s], yr, wet);
    }
    return;
  }
  const float cutoff = V("CUTOFF", 1000), q = lerp(0.6f, 18.0f, PCT("RESO", 30)), drive = 1.0f + PCT("DRIVE", 0) * 6.0f;
  const float envamt = PCT("ENV AMT", 0);
  fol_.set(V("ATTACK", 5), V("DECAY", 200));
  const int type = id == "filter" ? vi(p("TYPE")) : 0;
  key_ += (c.key - key_) * (1 - coef_ms(8.0f / static_cast<float>(kBlock) * 1.0f));  // no zipper when the note changes
  const float track = std::exp2((key_ - 60.0f) / 12.0f * PCT("KEYTRK", 0));  // KEYTRK: at 100 the filter moves with the notes, from middle C
  const float fold = PCT("FOLD", 0), bias = PCT("BIAS", 0), tone = PCT("TONE", 0);
  for (int s = 0; s < n; s += 8) {  // update the filter every 8 samples: cheap and still smooth
    int m = std::min(8, n - s);
    float e = envamt != 0 ? fol_.tick((l[s] + r[s]) * 0.5f) : 0.0f;
    float hz = clampf(cutoff * track * std::exp2(envamt * e * 6.0f) * (1.0f + tone * 0.5f), 20.0f, 18000.0f);
    live_ = hz;
    for (int k = 0; k < 4; ++k) svf_[static_cast<size_t>(k)].set(hz, k < 2 ? q : 0.707f);
    for (int j = s; j < s + m; ++j) {
      for (int ch = 0; ch < 2; ++ch) {
        float x = (ch ? r : l)[j];
        if (fold > 0) {  // FOLD: wavefold before the filter
          x = (x + bias * 0.5f) * (1.0f + fold * 6.0f);
          x = std::sin(x * kPi * 0.5f);
        }
        x = softclip(x * drive);
        auto& f = svf_[static_cast<size_t>(ch)];
        f.tick(x);
        float y = type == 1 ? f.bp : type == 2 ? f.hp : type == 3 ? f.notch() : f.lp;
        if (id == "lowpass") { auto& f2 = svf_[static_cast<size_t>(2 + ch)]; f2.tick(y); y = f2.lp; }
        float& out = (ch ? r : l)[j];
        out = lerp(out, y, wet);
      }
    }
  }
}

void InsertFx::eq(float* l, float* r, int n) {
  std::string_view id = spec_.id;
  const float out_gain = params::db_to_gain(V("GAIN", 0));
  if (id == "eq") {
    const float gl = params::db_to_gain(V("LOW", 0)) - 1, gm = params::db_to_gain(V("MID", 0)) - 1, gh = params::db_to_gain(V("HIGH", 0)) - 1;
    for (int ch = 0; ch < 2; ++ch) {
      svf_[static_cast<size_t>(ch * 4 + 0)].set(250, 0.707f);
      svf_[static_cast<size_t>(ch * 4 + 1)].set(V("MID FRQ", 1000), 1.0f);
      svf_[static_cast<size_t>(ch * 4 + 2)].set(4000, 0.707f);
      svf_[static_cast<size_t>(ch * 4 + 3)].set(V("LOW CUT", 20), 0.707f);
      op_[static_cast<size_t>(ch)].set_hz(V("HI CUT", 20000));
    }
    for (int s = 0; s < n; ++s)
      for (int ch = 0; ch < 2; ++ch) {
        float& x = (ch ? r : l)[s];
        auto* f = &svf_[static_cast<size_t>(ch * 4)];
        f[3].tick(x); float y = f[3].hp;
        f[0].tick(y); f[1].tick(y); f[2].tick(y);
        y = y + gl * f[0].lp + gm * f[1].bp * f[1].k + gh * f[2].hp;
        x = op_[static_cast<size_t>(ch)].lp(y) * out_gain;
      }
    return;
  }
  // PARA EQ: band 1 can be a bell, shelf or cut; band 2 is a bell
  const float g1 = params::db_to_gain(V("GAIN 1", 0)) - 1, g2 = params::db_to_gain(V("GAIN 2", 0)) - 1;
  const int shape = vi(p("SHAPE 1"));
  for (int ch = 0; ch < 2; ++ch) {
    svf_[static_cast<size_t>(ch * 2)].set(V("FREQ 1", 120), V("Q 1", 0.7f));
    svf_[static_cast<size_t>(ch * 2 + 1)].set(V("FREQ 2", 2500), V("Q 2", 0.7f));
  }
  for (int s = 0; s < n; ++s)
    for (int ch = 0; ch < 2; ++ch) {
      float& x = (ch ? r : l)[s];
      auto& a = svf_[static_cast<size_t>(ch * 2)];
      auto& b = svf_[static_cast<size_t>(ch * 2 + 1)];
      a.tick(x);
      float y = shape == 0 ? x + g1 * a.bp * a.k : shape == 1 ? x + g1 * a.lp : a.hp;
      b.tick(y);
      x = (y + g2 * b.bp * b.k) * out_gain;
    }
}

void InsertFx::mod(float* l, float* r, int n, const Ctx& c) {
  std::string_view id = spec_.id;
  const float wet = PCT("WET", 50), tone = PCT("TONE", 0);
  op_[0].set_hz(lerp(3000.0f, 18000.0f, 0.5f + tone * 0.5f)); op_[1].set_hz(lerp(3000.0f, 18000.0f, 0.5f + tone * 0.5f));
  if (id == "pitch" || id == "shifter") {
    float st = id == "pitch" ? V("TUNE", 12) + V("FINE", 0) * 0.01f : V("SHIFT", 0);
    if (id == "shifter") {  // RATE: step the shift by up to DEPTH semitones each division
      int ri = p("RATE");
      float beats = params::div_beats(spec_.params[ri].names[static_cast<size_t>(vi(ri))]);
      if (beats > 0) {
        double step = std::floor(c.beat / static_cast<double>(beats));
        if (step != static_cast<double>(st_[0])) {
          st_[0] = static_cast<float>(step); st_[1] = std::round(rng_.bi() * PCT("DEPTH", 0) * 12.0f);
          shift_hist_[static_cast<size_t>(shift_pos_)] = st_[1]; shift_pos_ = (shift_pos_ + 1) % 16;
        }
        st += st_[1];
      }
    }
    const float ratio = semis(st), win = ms_samples(id == "pitch" ? lerp(20.0f, 100.0f, PCT("WINDOW", 40)) : 50.0f);
    const float fb = PCT("FDBK", 0) * 0.8f, spread = PCT("SPREAD", 0);
    for (int s = 0; s < n; ++s) {
      float yl = shift(dl_[0], phase_, ratio, win);
      double ph2 = phase_ + 0.25 * static_cast<double>(spread);
      float yr = shift(dl_[1], ph2, ratio, win);
      dl_[0].push(l[s] + yl * fb); dl_[1].push(r[s] + yr * fb);
      l[s] = lerp(l[s], op_[0].lp(yl), wet); r[s] = lerp(r[s], op_[1].lp(yr), wet);
    }
    return;
  }
  if (id == "phaser") {
    const float rate = V("RATE", 0.3f), depth = PCT("DEPTH", 50), fb = PCT("FDBK", 40) * 0.9f, centre = V("CENTER", 800), spread = PCT("SPREAD", 30);
    const int stages = std::clamp(static_cast<int>(V("STAGES", 8)), 2, 12);
    for (int s = 0; s < n; ++s) {
      phase_ += rate / kSr; phase_ -= std::floor(phase_);
      for (int ch = 0; ch < 2; ++ch) {
        float lfo = std::sin(kTwoPi * static_cast<float>(phase_ + (ch ? 0.25 * static_cast<double>(spread) : 0.0)));
        float hz = centre * std::exp2(lfo * depth * 2.0f);
        float t = std::tan(kPi * clampf(hz, 20, 18000) / kSr), a = (t - 1) / (t + 1);
        float x = (ch ? r : l)[s] + st_[static_cast<size_t>(14 + ch)] * fb;
        for (int k = 0; k < stages; ++k) {  // first-order allpasses
          float& z = ap_[static_cast<size_t>(ch * 12 + k)];
          float y = a * x + z;
          z = x - a * y;
          x = y;
        }
        st_[static_cast<size_t>(14 + ch)] = x;
        float& out = (ch ? r : l)[s];
        out = lerp(out, (out + x) * 0.5f, wet * 2.0f > 1 ? 1.0f : wet * 2.0f);
      }
    }
    return;
  }
  if (id == "wow") {
    const float wow = PCT("WOW", 30), flutter = PCT("FLUTTER", 20), sat = 1.0f + PCT("SAT", 15) * 4.0f, age = PCT("AGE", 40), nz = PCT("NOISE", 5);
    const float colour = PCT("TONE", 0);  // left takes the top off, right the bottom
    const float top = lerp(18000.0f, 3000.0f, age) * std::exp2(std::min(0.0f, colour) * 3.5f);
    op_[2].set_hz(top); op_[3].set_hz(top);
    op_[0].set_hz(20.0f * std::exp2(std::max(0.0f, colour) * 5.0f)); op_[1].set_hz(20.0f * std::exp2(std::max(0.0f, colour) * 5.0f));
    for (int s = 0; s < n; ++s) {
      phase_ += 0.6 / static_cast<double>(kSr); phase_ -= std::floor(phase_);
      st_[0] += 8.0f / kSr; st_[0] -= std::floor(st_[0]);
      float d = 200.0f + wow * 150.0f * std::sin(kTwoPi * static_cast<float>(phase_)) + flutter * 12.0f * std::sin(kTwoPi * st_[0]);
      dl_[0].push(l[s]); dl_[1].push(r[s]);
      float yl = op_[2].lp(softclip(dl_[0].read(d) * sat) / std::sqrt(sat)) + rng_.bi() * nz * 0.02f;
      float yr = op_[3].lp(softclip(dl_[1].read(d) * sat) / std::sqrt(sat)) + rng_.bi() * nz * 0.02f;
      if (colour > 0) { yl = op_[0].hp(yl); yr = op_[1].hp(yr); }
      l[s] = lerp(l[s], yl, wet); r[s] = lerp(r[s], yr, wet);
    }
    return;
  }
  // chorus and flanger: modulated short delays
  const bool flanger = id == "flanger";
  const float rate = V("RATE", 0.5f), depth = PCT("DEPTH", 40), fb = PCT("FDBK", 0) * (flanger ? 0.9f : 0.5f), spread = PCT("SPREAD", 50);
  const float base = flanger ? 1.0f : V("DELAY", 8);
  const int voices = flanger ? 1 : std::clamp(static_cast<int>(V("VOICES", 3)), 1, 4);
  const float dir = flanger && vi(p("DIR")) == 1 ? -1.0f : 1.0f;
  for (int s = 0; s < n; ++s) {
    phase_ += rate / kSr; phase_ -= std::floor(phase_);
    float yl = 0, yr = 0;
    for (int k = 0; k < voices; ++k) {
      float off = static_cast<float>(k) / static_cast<float>(voices);
      float ml = std::sin(kTwoPi * (static_cast<float>(phase_) + off)) * dir;
      float mr = std::sin(kTwoPi * (static_cast<float>(phase_) + off + spread * 0.25f)) * dir;
      float span = flanger ? 6.0f : 6.0f;
      yl += dl_[0].read(ms_samples(base + depth * span * (0.5f + 0.5f * ml)));
      yr += dl_[1].read(ms_samples(base + depth * span * (0.5f + 0.5f * mr)));
    }
    yl /= static_cast<float>(voices); yr /= static_cast<float>(voices);
    dl_[0].push(l[s] + yl * fb); dl_[1].push(r[s] + yr * fb);
    l[s] = lerp(l[s], op_[0].lp(yl), wet); r[s] = lerp(r[s], op_[1].lp(yr), wet);
  }
}

void InsertFx::dyn(float* l, float* r, int n, const Ctx& c) {
  std::string_view id = spec_.id;
  if (id == "gate") {
    int ri = p("RATE");
    const float beats = params::div_beats(spec_.params[ri].names[static_cast<size_t>(vi(ri))]);
    const uint16_t pat = kGatePatterns[static_cast<size_t>(vi(p("PATTERN")))];
    const float duty = PCT("DUTY", 50), depth = PCT("DEPTH", 100), swing = PCT("SWING", 50), wet = PCT("WET", 100);
    const float sm = coef_ms(std::max(0.5f, V("SMOOTH", 10) * 0.3f));
    const double spb = static_cast<double>(c.samples_per_beat());
    for (int s = 0; s < n; ++s) {
      double pos = (c.beat + s / spb) / static_cast<double>(beats);
      auto step = static_cast<int64_t>(std::floor(pos));
      double frac = pos - std::floor(pos);
      if (step % 2 == 1) frac -= static_cast<double>(swing - 0.5f);  // late odd steps
      bool on = ((pat >> (15 - (step % 16))) & 1) && frac >= 0 && frac < static_cast<double>(duty);
      float target = on ? 1.0f : 1.0f - depth;
      st_[0] = target + (st_[0] - target) * sm;
      live_ = st_[0];
      l[s] = lerp(l[s], l[s] * st_[0], wet); r[s] = lerp(r[s], r[s] * st_[0], wet);
    }
    return;
  }
  if (id == "transient") {
    const float att = PCT("ATTACK", 30), sus = PCT("SUSTAIN", -10), out = params::db_to_gain(V("OUT", 0));
    const float speed = PCT("SPEED", 50);
    fol_.set(lerp(0.5f, 5.0f, 1 - speed), 50); fol2_.set(lerp(10.0f, 60.0f, 1 - speed), 300);
    for (int s = 0; s < n; ++s) {
      float x = (l[s] + r[s]) * 0.5f;
      float fast = fol_.tick(x), slow = fol2_.tick(x);
      float tr = clampf((fast - slow) / (slow + 1e-4f), 0.0f, 4.0f);
      float g = std::max(0.05f, 1.0f + att * tr * 0.5f) * (1.0f + sus * (1.0f - std::min(1.0f, tr)) * 0.7f);
      l[s] *= g * out; r[s] *= g * out;
      live_ = g;
    }
    return;
  }
  // COMP: feed-forward, soft knee, optional sidechain from another track
  static constexpr float ratios[5] = {1.5f, 2, 4, 8, 20};
  const float thresh = V("THRESH", -18), ratio = ratios[static_cast<size_t>(std::clamp(vi(p("RATIO")), 0, 4))];
  const float knee = V("KNEE", 6), makeup = params::db_to_gain(V("MAKEUP", 3)), mix = PCT("MIX", 100);
  const int side = vi(p("SIDECH"));
  fol_.set(V("ATTACK", 10), V("RELEASE", 120));
  const float* other = side > 0 ? c.heard(side - 1) : nullptr;
  for (int s = 0; s < n; ++s) {
    float key = other ? other[s] : (l[s] + r[s]) * 0.5f;
    float lvl = 20.0f * std::log10(fol_.tick(key) + 1e-6f);
    float over = lvl - thresh, gr = 0;
    if (over > knee * 0.5f) gr = over * (1 - 1 / ratio);
    else if (over > -knee * 0.5f && knee > 0) { float k = over + knee * 0.5f; gr = (1 - 1 / ratio) * k * k / (2 * knee); }
    float g = params::db_to_gain(-gr) * makeup;
    st_[0] = gr;
    st_[1] = lvl;
    live_ = gr;
    l[s] = lerp(l[s], l[s] * g, mix); r[s] = lerp(r[s], r[s] * g, mix);
  }
}

void InsertFx::dirt(float* l, float* r, int n) {
  std::string_view id = spec_.id;
  const float wet = PCT("WET", 100);
  if (id == "crush") {
    const float steps = std::exp2(V("BITS", 8) - 1.0f), hold = std::max(1.0f, kSr / V("RATE", 11000));
    const float drop = PCT("DROPOUT", 0), jit = PCT("JITTER", 0), nz = PCT("NOISE", 0);
    const bool freeze = vi(p("FREEZE")) == 1;
    for (int s = 0; s < n; ++s) {
      st_[0] += 1.0f;
      if (st_[0] >= hold * (1.0f + rng_.bi() * jit) && !freeze) {
        st_[0] = 0;
        st_[1] = std::round(l[s] * steps) / steps; st_[2] = std::round(r[s] * steps) / steps;
      }
      if (st_[3] <= 0 && rng_.uni() < drop * 8.0f / kSr) st_[3] = ms_samples(20 + rng_.uni() * 80);  // up to eight a second, whatever RATE is
      float g = st_[3] > 0 ? 0.0f : 1.0f;
      if (st_[3] > 0) st_[3] -= 1;
      float hiss = rng_.bi() * nz * 0.05f;
      l[s] = lerp(l[s], st_[1] * g + hiss, wet); r[s] = lerp(r[s], st_[2] * g + hiss, wet);
    }
    return;
  }
  const float drive = 1.0f + PCT("DRIVE", 40) * 10.0f, bias = PCT("BIAS", 0) * 0.5f, tone = PCT("TONE", 0);
  const int shape = vi(p("SHAPE"));
  svf_[0].set(V("LOW CUT", 40), 0.707f); svf_[1].set(V("LOW CUT", 40), 0.707f);
  op_[0].set_hz(V("HI CUT", 12000) * (1.0f + tone * 0.5f)); op_[1].set_hz(V("HI CUT", 12000) * (1.0f + tone * 0.5f));
  for (int s = 0; s < n; ++s)
    for (int ch = 0; ch < 2; ++ch) {
      float& o = (ch ? r : l)[s];
      float x = (o + bias) * drive, y;
      switch (shape) {
        case 1: y = clampf(x, -1, 1); break;
        case 2: y = std::sin(x * 0.5f * kPi) ; break;
        case 3: y = std::sin(x); break;
        default: y = softclip(x); break;
      }
      y = (y - softclip(bias * drive)) / std::sqrt(drive) * 1.5f;
      auto& f = svf_[static_cast<size_t>(ch)];
      f.tick(y);
      o = lerp(o, op_[static_cast<size_t>(ch)].lp(f.hp), wet);
    }
}

void InsertFx::delay(float* l, float* r, int n, const Ctx& c) {
  std::string_view id = spec_.id;
  const bool tape = id == "tapedly";
  int ti = p("TIME");
  const float t = std::min(kSr * 3.9f, params::div_beats(spec_.params[ti].names[static_cast<size_t>(vi(ti))]) * c.samples_per_beat());
  const float fb = PCT("FDBK", 40) * 0.95f, wet = PCT("WET", 30), tone = PCT("TONE", 0);
  const int spread = tape ? 0 : vi(p("SPREAD"));
  const float modamt = tape ? PCT("WOW", 20) : PCT("MOD", 0), sat = tape ? 1.0f + PCT("SAT", 30) * 3.0f : 1.0f, age = tape ? PCT("AGE", 30) : 0.0f;
  const float hicut = tape ? lerp(14000.0f, 2500.0f, age) : V("HI CUT", 10000);
  op_[0].set_hz(hicut * (1.0f + tone * 0.5f)); op_[1].set_hz(hicut * (1.0f + tone * 0.5f));
  svf_[0].set(tape ? 80.0f : V("LOW CUT", 80), 0.707f); svf_[1].set(tape ? 80.0f : V("LOW CUT", 80), 0.707f);
  for (int s = 0; s < n; ++s) {
    phase_ += 0.5 / static_cast<double>(kSr); phase_ -= std::floor(phase_);
    float m = modamt * ms_samples(4.0f) * std::sin(kTwoPi * static_cast<float>(phase_));
    float tl = t + m, tr = spread == 2 ? t * 0.98f + m : t + m;
    float yl = dl_[0].read(tl), yr = dl_[1].read(tr);
    float fl = op_[0].lp(yl), fr = op_[1].lp(yr);
    svf_[0].tick(fl); svf_[1].tick(fr);
    fl = softclip(svf_[0].hp * sat) / sat; fr = softclip(svf_[1].hp * sat) / sat;
    if (spread == 1) { dl_[0].push((l[s] + r[s]) * 0.5f + fr * fb); dl_[1].push(fl * fb); }
    else if (spread == 0) { float mono = (fl + fr) * 0.5f; dl_[0].push((l[s] + r[s]) * 0.5f + mono * fb); dl_[1].push((l[s] + r[s]) * 0.5f + mono * fb); }
    else { dl_[0].push(l[s] + fl * fb); dl_[1].push(r[s] + fr * fb); }
    l[s] += yl * wet; r[s] += yr * wet;
  }
}

void InsertFx::reverb(float* l, float* r, int n) {
  std::string_view id = spec_.id;
  const float size = PCT("SIZE", 50), decay = V("DECAY", 2), damp = PCT("DAMP", 30), pre = V("PRE DLY", 10);
  const float modv = PCT("MOD", id == "plate" ? 15 : 10), width = PCT("WIDTH", 100), wet = PCT("WET", 30);
  const bool freeze = id == "ambient" && vi(p("FREEZE")) == 1;
  const float shimmer = PCT("SHIMMER", 0), metal = PCT("METAL", 0);
  if (id == "plate") { fdn_.lens[0] = 1013 - 400 * metal; fdn_.lens[1] = 1103 - 420 * metal; fdn_.lens[2] = 937 - 380 * metal; fdn_.lens[3] = 877 - 360 * metal; }
  if (id == "room") { const float e = PCT("EARLY", 60); fdn_.lens[0] = 557 + 200 * e; fdn_.lens[1] = 617 + 180 * e; fdn_.lens[2] = 491 + 220 * e; fdn_.lens[3] = 422 + 210 * e; }
  if (shimmer > 0) {  // feed an octave-up copy of the tail back in
    for (int s = 0; s < n; ++s) {
      float up = shift(dl_[0], phase_, 2.0f, ms_samples(60));
      dl_[0].push((l[s] + r[s]) * 0.5f);
      l[s] += up * shimmer * 0.5f; r[s] += up * shimmer * 0.5f;
    }
  }
  fdn_.process(l, r, n, size, decay, damp, pre, modv, width, wet, freeze);
}

#undef V
#undef PCT

void InsertFx::visual(Visual& v) const {
  v.kind = Visual::Kind::Effect;
  v.effect = spec_.id;  // every insert draws its own picture (ui/pictures.cpp)
  v.params_from(*this);
  v.na = v.nb = 64;
  for (int i = 0; i < 64; ++i) {  // oldest first
    size_t k = static_cast<size_t>((hist_pos_ + i) % 64);
    v.a[static_cast<size_t>(i)] = hist_in_[k];
    v.b[static_cast<size_t>(i)] = hist_out_[k];
  }
  if (spec_.id == std::string_view("shifter"))  // the last 16 random steps instead of the output level
    for (int i = 0; i < 16; ++i) v.b[static_cast<size_t>(i)] = shift_hist_[static_cast<size_t>((shift_pos_ + i) % 16)];
  v.nmark = 6;
  v.mark[0] = static_cast<float>(phase_);
  v.mark[1] = live_;
  v.mark[2] = static_cast<float>(std::fmod(beat_, 64.0));
  v.mark[3] = spb_;
  v.mark[4] = st_[0];
  v.mark[5] = st_[1];
}

}  // namespace magpie::dsp
