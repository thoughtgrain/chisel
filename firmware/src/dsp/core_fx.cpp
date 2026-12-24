// The four core stages: GRAINS, RESONATOR, DRIVE, ECHO.
#include <cmath>

#include "dsp/effects.hpp"

namespace chisel::dsp {

/* ---------------------------------------------------------------- GRAINS */

Grains::Grains() : Device(*params::find("grains")) {
  pitch_ = P("PITCH"); rate_ = P("RATE"); size_ = P("SIZE"); contour_ = P("CONTOUR"); scan_ = P("SCAN"); spray_ = P("SPRAY");
  pattern_ = P("PATTERN"); wet_ = P("WET"); rpitch_ = P("R.PITCH"); rrate_ = P("R.RATE"); rsize_ = P("R.SIZE"); ramp_ = P("R.AMP");
  rrev_ = P("R.REV"); feedback_ = P("FEEDBACK");
  bl_.assign(static_cast<size_t>(4 * kSr), 0.0f);
  br_.assign(bl_.size(), 0.0f);
}

void Grains::process(float* l, float* r, int n, const Ctx& c) {
  const auto len = static_cast<double>(bl_.size());
  const int scan_mode = vi(scan_);  // STRTCH FREEZE SCAN RANDOM
  const float wet = pct(wet_), spray = pct(spray_), contour = pct(contour_), fbk = pct(feedback_) * 0.9f;
  const float base_ms = lerp(10.0f, 500.0f, pct(size_));
  const double interval = std::max(64.0, static_cast<double>(params::div_beats(name_at(rate_)) * c.samples_per_beat()));
  const float pitch = v(pitch_), pattern = pct(pattern_);
  for (int s = 0; s < n; ++s) {
    if (scan_mode != 1) {  // FREEZE stops writing
      bl_[w_] = l[s] + fb_l_ * fbk;
      br_[w_] = r[s] + fb_r_ * fbk;
      w_ = (w_ + 1) % bl_.size();
    }
    // where grains read from
    double head;
    switch (scan_mode) {
      case 0: head = static_cast<double>(w_) - ms_samples(base_ms) - 1024; break;                      // STRTCH: just behind the write head
      case 2: scan_pos_ += 0.5; head = scan_pos_; break;                                              // SCAN: half speed through the buffer
      case 3: head = static_cast<double>(rng_.uni()) * len; break;                                    // RANDOM
      default: head = static_cast<double>(w_) - len * 0.5; break;                                     // FREEZE: the middle of what's held
    }
    if (--next_ <= 0) {
      Rng& rr = lock_ ? lock_rng_ : rng_;
      if (lock_ && (step_ % 16) == 0) lock_rng_.s = 91;  // LOCK: the same random pattern every bar of 16
      ++step_;
      bool skip = pattern > 0 && rr.uni() < pattern * 0.7f;
      next_ = interval * static_cast<double>(1.0f + rr.bi() * pct(rrate_) * 0.5f);
      if (!skip)
        for (auto& g : g_) {
          if (g.on) continue;
          g.on = true; g.age = 0;
          g.len = static_cast<int>(ms_samples(base_ms * (1.0f + rr.bi() * pct(rsize_) * 0.8f)));
          g.pos = head - static_cast<double>(rr.uni() * spray) * kSr;
          g.rate = semis(pitch + rr.bi() * pct(rpitch_) * 12.0f) * (rr.uni() < pct(rrev_) ? -1.0f : 1.0f);
          g.amp = 1.0f - rr.uni() * pct(ramp_);
          g.pan = rr.bi() * 0.6f;
          break;
        }
    }
    float ol = 0, orr = 0;
    for (auto& g : g_) {
      if (!g.on) continue;
      float w = window(static_cast<float>(g.age) / static_cast<float>(g.len), contour) * g.amp;
      double p = std::fmod(g.pos, len);
      if (p < 0) p += len;
      auto i0 = static_cast<size_t>(p);
      size_t i1 = (i0 + 1) % bl_.size();
      float f = static_cast<float>(p - static_cast<double>(i0));
      float a = lerp(bl_[i0], bl_[i1], f), b = lerp(br_[i0], br_[i1], f);
      ol += a * w * (1.0f - g.pan); orr += b * w * (1.0f + g.pan);
      g.pos += static_cast<double>(g.rate);
      if (++g.age >= g.len) g.on = false;
    }
    fb_l_ = softclip(ol); fb_r_ = softclip(orr);
    l[s] = lerp(l[s], ol * 0.7f, wet);
    r[s] = lerp(r[s], orr * 0.7f, wet);
  }
}

void Grains::visual(Visual& v) const {
  v.kind = Visual::Kind::Grains;
  v.na = 64;
  size_t len = bl_.size();
  for (int i = 0; i < 64; ++i) {
    float peak = 0;
    size_t a = len * static_cast<size_t>(i) / 64, b = len * static_cast<size_t>(i + 1) / 64;
    for (size_t k = a; k < b; k += 64) peak = std::max(peak, std::fabs(bl_[(k + w_) % len]));
    v.a[static_cast<size_t>(i)] = std::min(1.0f, peak * 1.5f);
  }
  v.nb = 0;
  for (const auto& g : g_)
    if (g.on && v.nb < 64) {
      double p = std::fmod(g.pos - static_cast<double>(w_), static_cast<double>(len));
      if (p < 0) p += static_cast<double>(len);
      v.b[static_cast<size_t>(v.nb++)] = static_cast<float>(p / static_cast<double>(len));
    }
  v.nmark = 2;
  v.mark[0] = 1.0f - pct(spray_) * 0.25f;  // spray region starts here (fraction of the buffer)
  v.mark[1] = 1.0f;
}

/* ---------------------------------------------------------------- RESONATOR */

namespace {
// Scales as semitone sets, repeated up the bands.
const std::vector<int>& scale_steps(int s) {
  static const std::vector<int> scales[15] = {{0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11},
                                             {0, 3, 5, 7, 10}, {0, 7}, {0}, {0, 2, 4, 6, 8, 10}, {0, 12, 19, 24, 28, 31, 34, 36},
                                             {0, 2, 4, 6, 7, 9, 11}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 10}, {0, 1, 3, 5, 6, 8, 10}, {0, 2, 3, 5, 7, 9, 11}, {0, 3, 5, 6, 7, 10}};
  return scales[std::clamp(s, 0, 14)];
}
}  // namespace

Resonator::Resonator() : Device(*params::find("resonator")) {
  cutoff_ = P("CUTOFF"); reso_ = P("RESO"); decay_ = P("DECAY"); pitch_ = P("PITCH"); slope_ = P("SLOPE"); tone_ = P("TONE");
  scale_ = P("SCALE"); wet_ = P("WET"); waves_ = P("WAVES"); noise_ = P("NOISE"); tilt_ = P("TILT"); detune_ = P("DETUNE");
  waves_r_ = P("WAVES R"); noise_r_ = P("NOISE R");
}

void Resonator::process(float* l, float* r, int n, const Ctx& c) {
  const auto& sc = scale_steps(vi(scale_));
  const float base_hz = v(cutoff_) * semis(v(pitch_)) / 8.0f;  // CUTOFF sets the centre; bands spread around it
  const float q = lerp(2.0f, 40.0f, pct(reso_)) * lerp(0.5f, 1.5f, pct(decay_));
  const float slope = pct(slope_), tilt = pct(tilt_), tone = pct(tone_), det = pct(detune_);
  const float wet = pct(wet_), waves = pct(waves_), nz = pct(noise_);
  const float wr = 1.0f / std::max(64.0f, params::div_beats(name_at(waves_r_)) * c.samples_per_beat());
  const float nr = 1.0f / std::max(64.0f, params::div_beats(name_at(noise_r_)) * c.samples_per_beat());
  std::array<float, kBands> gain{};
  for (int b = 0; b < kBands; ++b) {
    int deg = b % static_cast<int>(sc.size()), oct = b / static_cast<int>(sc.size());
    float st = static_cast<float>(sc[static_cast<size_t>(deg)] + 12 * oct) + det * static_cast<float>(b % 3 - 1) * 0.3f;
    float hz = base_hz * semis(st);
    bl_[static_cast<size_t>(b)].set(hz, q);
    br_[static_cast<size_t>(b)].set(hz * (1.0f + det * 0.003f), q);
    float pos = static_cast<float>(b) / (kBands - 1);
    gain[static_cast<size_t>(b)] = (1.0f - slope * pos) * (1.0f + tilt * (pos - 0.5f)) * (hz < 18000.0f ? 1.0f : 0.0f);
  }
  for (int s = 0; s < n; ++s) {
    wave_ph_ += wr; wave_ph_ -= std::floor(wave_ph_);
    noise_ph_ += nr; noise_ph_ -= std::floor(noise_ph_);
    float xin_l = l[s] + (nz > 0 ? rng_.bi() * nz * 0.3f * (noise_ph_ < 0.1f ? 1.0f : 0.0f) : 0.0f);
    float xin_r = r[s] + (nz > 0 ? rng_.bi() * nz * 0.3f * (noise_ph_ < 0.1f ? 1.0f : 0.0f) : 0.0f);
    float ol = 0, orr = 0;
    for (int b = 0; b < kBands; ++b) {
      float wv = waves > 0 ? 1.0f - waves * 0.5f * (1.0f + std::sin(kTwoPi * (wave_ph_ + static_cast<float>(b) / kBands))) : 1.0f;
      auto& fl = bl_[static_cast<size_t>(b)];
      auto& fr = br_[static_cast<size_t>(b)];
      fl.tick(xin_l); fr.tick(xin_r);
      float g = gain[static_cast<size_t>(b)] * wv;
      ol += fl.bp * g; orr += fr.bp * g;
      level_[static_cast<size_t>(b)] = level_[static_cast<size_t>(b)] * 0.999f + std::fabs(fl.bp) * 0.001f;
    }
    float norm = 4.0f / std::sqrt(q);
    ol = softclip(ol * norm * (1.0f + tone * 0.5f));
    orr = softclip(orr * norm * (1.0f + tone * 0.5f));
    l[s] = lerp(l[s], ol, wet);
    r[s] = lerp(r[s], orr, wet);
  }
}

void Resonator::visual(Visual& v) const {
  v.kind = Visual::Kind::Bands;
  v.na = kBands;
  for (int b = 0; b < kBands; ++b) v.a[static_cast<size_t>(b)] = std::min(1.0f, level_[static_cast<size_t>(b)] * 20.0f + 0.05f);
}

/* ---------------------------------------------------------------- DRIVE */

Drive::Drive() : Device(*params::find("drive")) {
  drive_ = P("DRIVE"); compress_ = P("COMPRESS"); crush_ = P("CRUSH"); tilt_ = P("TILT"); noise_ = P("NOISE");
  ndecay_ = P("N.DECAY"); ntone_ = P("N.TONE"); wet_ = P("WET");
  env_.set(5, 120); trans_.set(1, 30);
  low_l_.set_hz(300); low_r_.set_hz(300);
}

void Drive::process(float* l, float* r, int n, const Ctx&) {
  const float d = 1.0f + pct(drive_) * 12.0f, comp = pct(compress_), crush = pct(crush_), wet = pct(wet_);
  const int tilt = vi(tilt_);
  const float nz = pct(noise_), nd = coef_ms(lerp(5.0f, 400.0f, pct(ndecay_)));
  nlp_.set_hz(lerp(800.0f, 12000.0f, pct(ntone_)));
  const float hold = crush > 0 ? 1.0f + crush * 30.0f : 1.0f;
  const float steps = crush > 0 ? std::exp2(lerp(16.0f, 3.0f, crush)) : 0.0f;
  for (int s = 0; s < n; ++s) {
    float a = l[s], b = r[s];
    // TILT: emphasise lows or highs going into the shaper
    float la = low_l_.lp(a), lb = low_r_.lp(b);
    if (tilt == 0) { a += la; b += lb; } else if (tilt == 2) { a = a * 1.5f - la; b = b * 1.5f - lb; }
    float ya = softclip(a * d) / std::sqrt(d) * 1.4f, yb = softclip(b * d) / std::sqrt(d) * 1.4f;
    float e = env_.tick((ya + yb) * 0.5f);
    float g = e > 0.2f ? 1.0f / (1.0f + comp * 4.0f * (e - 0.2f)) : 1.0f;
    ya *= g; yb *= g;
    if (crush > 0) {
      crush_ph_ += 1.0f;
      if (crush_ph_ >= hold) { crush_ph_ -= hold; hold_l_ = std::round(ya * steps) / steps; hold_r_ = std::round(yb * steps) / steps; }
      ya = hold_l_; yb = hold_r_;
    }
    if (nz > 0) {  // NOISE: a burst on each transient, shaped by N.DECAY and N.TONE
      float t = trans_.tick(a + b);
      if (t > 0.3f && noise_env_ < 0.2f) noise_env_ = 1.0f;
      noise_env_ *= nd;
      float x = nlp_.lp(rng_.bi()) * noise_env_ * nz;
      ya += x; yb += x;
    }
    l[s] = lerp(l[s], ya, wet);
    r[s] = lerp(r[s], yb, wet);
  }
}

void Drive::visual(Visual& v) const {
  v.kind = Visual::Kind::Curve;
  v.na = 64;
  const float d = 1.0f + pct(drive_) * 12.0f;
  for (int i = 0; i < 64; ++i) {
    float x = static_cast<float>(i) / 31.5f - 1.0f;
    v.a[static_cast<size_t>(i)] = softclip(x * d) / std::sqrt(d) * 1.4f;
  }
}

/* ---------------------------------------------------------------- ECHO */

Echo::Echo() : Device(*params::find("echo")) {
  delay_ = P("DELAY"); time_ = P("TIME"); reverb_ = P("REVERB"); size_ = P("SIZE"); feedback_ = P("FEEDBACK");
  spread_ = P("SPREAD"); tone_ = P("TONE"); decay_ = P("DECAY");
  dl_.init(static_cast<int>(kSr * 4)); dr_.init(static_cast<int>(kSr * 4));
  fdn_.init();
}

void Echo::action(int i, bool down, float) {
  if (!down) return;
  if (i == 0) { dl_.clear(); dr_.clear(); fdn_.clear(); }
  if (i == 3) freeze_ = !freeze_;
}

void Echo::process(float* l, float* r, int n, const Ctx& c) {
  const float dmix = pct(delay_), fb = freeze_ ? 1.0f : pct(feedback_) * 0.95f;
  const float t = std::min(kSr * 3.9f, params::div_beats(name_at(time_)) * c.samples_per_beat());
  const int spread = vi(spread_);  // MONO PING WIDE
  const float tone = v(tone_) * 0.01f;
  tl_.set_hz(lerp(2000.0f, 16000.0f, 0.5f + tone * 0.5f)); tr_.set_hz(lerp(2000.0f, 16000.0f, 0.5f + tone * 0.5f));
  const float rev = pct(reverb_);
  std::array<float, kBlock> vl{}, vr{}, dry{};
  const float glide = 1.0f / static_cast<float>(n), f0 = fed_[0], f1 = fed_[1];
  for (int s = 0; s < n; ++s) {
    const float x = static_cast<float>(s + 1) * glide, a = lerp(f0, feed[0], x), b = lerp(f1, feed[1], x);
    dry[static_cast<size_t>(s)] = 1.0f - rev * 0.6f * b;
    float in_l = freeze_ ? 0.0f : l[s] * a, in_r = freeze_ ? 0.0f : r[s] * a;
    float tl = spread == 2 ? t * 1.02f : t, tr = spread == 2 ? t * 0.98f : t;
    float yl = dl_.read(tl), yr = dr_.read(tr);
    float fl = tl_.lp(yl), fr = tr_.lp(yr);
    if (spread == 1) {  // PING: each side feeds the other
      dl_.push(softclip((in_l + in_r) * 0.5f + fr * fb));
      dr_.push(softclip(fl * fb));
    } else {
      dl_.push(softclip(in_l + (spread == 0 ? (fl + fr) * 0.5f : fl) * fb));
      dr_.push(softclip(in_r + (spread == 0 ? (fl + fr) * 0.5f : fr) * fb));
    }
    vl[static_cast<size_t>(s)] = l[s] * b + yl * dmix;  // the echoes go on into the reverb
    vr[static_cast<size_t>(s)] = r[s] * b + yr * dmix;
    l[s] += yl * dmix;
    r[s] += yr * dmix;
  }
  fed_ = feed;
  if (rev > 0.001f) {
    fdn_.process(vl.data(), vr.data(), n, pct(size_), lerp(0.3f, 12.0f, pct(decay_)), 0.3f, 10.0f, 0.3f, 1.0f, 1.0f, freeze_);
    for (int s = 0; s < n; ++s) { const auto i = static_cast<size_t>(s); l[s] = l[s] * dry[i] + vl[i] * rev * 0.6f; r[s] = r[s] * dry[i] + vr[i] * rev * 0.6f; }
  }
}

void Echo::visual(Visual& v) const {
  v.kind = Visual::Kind::Taps;
  v.na = 8;
  float fb = pct(feedback_);
  for (int i = 0; i < 8; ++i) v.a[static_cast<size_t>(i)] = std::pow(fb, static_cast<float>(i)) * pct(delay_);
  v.mark[0] = pct(decay_); v.mark[1] = pct(reverb_); v.nmark = 2;
}

}  // namespace chisel::dsp
