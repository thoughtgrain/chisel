// The eight sources: STREAM, LOOPER, SAMPLER, STRETCH (sample-based) and
// STRIKE, LATTICE, WAVETABLE, SWARM (instruments). Sources add into the buffer.
#include <array>
#include <cmath>

#include "dsp/sources.hpp"

#include <algorithm>
#include <cstdio>
#include "dsp/tuning.hpp"

namespace magpie::dsp {

namespace {
float sread(std::span<const float> d, double pos) {
  if (d.empty()) return 0;
  auto n = static_cast<double>(d.size());
  pos = std::fmod(pos, n);
  if (pos < 0) pos += n;
  auto i = static_cast<size_t>(pos);
  float f = static_cast<float>(pos - static_cast<double>(i));
  return lerp(d[i], d[(i + 1) % d.size()], f);
}

// How much of a loop XFADE smooths, in samples: gentle at first, half the loop at most.
double xfade_len(float pct01, double loop) { return static_cast<double>(pct01 * pct01) * 0.5 * loop; }

// A loop [st, end) read at p, with its seam smoothed over the last xf samples without changing how
// long it is. It fades into what comes before the start, so the wrap lands on the very next sample.
// With nothing before the start it fades into the start played backwards, which meets it there too.
float loop_read(std::span<const float> d, double p, double st, double end, double xf) {
  const float x = sread(d, p);
  if (xf < 1 || p < end - xf) return x;
  const float t = smoothstep(static_cast<float>((p - (end - xf)) / xf));
  const double other = st >= xf ? p - (end - st) : st + (end - p);
  return lerp(x, sread(d, std::clamp(other, 0.0, static_cast<double>(d.size()) - 1.0)), t);
}
}  // namespace

/* ---------------------------------------------------------------- sample base */

void SampleSource::set_sample(SamplePtr s) {
  sample_ = s;
  own_l_ = AudioBuf{}; own_r_ = AudioBuf{};  // release any recording buffers
  owned_ = false;
  dirty_ = false;
  // play the shared sample directly; const_cast is safe because nothing writes before make_writable()
  if (s) { buf_l_ = {const_cast<float*>(s->l.data()), s->l.size()}; buf_r_ = {const_cast<float*>(s->r.data()), s->r.size()}; }
  else { buf_l_ = {}; buf_r_ = {}; }
  pos_ = 0;
}

void SampleSource::own(size_t frames) {
  own_l_ = AudioBuf(frames); own_r_ = AudioBuf(frames);
  buf_l_ = own_l_.span(); buf_r_ = own_r_.span();
  owned_ = true;
}

void SampleSource::make_writable() {
  if (owned_ || buf_l_.empty()) return;
  AudioBuf l(buf_l_.size()), r(buf_r_.size());
  std::memcpy(l.data(), buf_l_.data(), buf_l_.size() * sizeof(float));
  std::memcpy(r.data(), buf_r_.data(), buf_r_.size() * sizeof(float));
  own_l_ = std::move(l); own_r_ = std::move(r);
  buf_l_ = own_l_.span(); buf_r_ = own_r_.span();
  owned_ = true;
}

SamplePtr SampleSource::sample() const {
  if (buf_l_.empty()) return nullptr;
  if (!dirty_ && sample_) return sample_;
  auto s = std::make_shared<Sample>();  // recorded audio becomes a fresh sample (UI thread only)
  s->l.assign(buf_l_.begin(), buf_l_.end()); s->r.assign(buf_r_.begin(), buf_r_.end());
  return s;  // no path: it isn't the file it started from any more
}

std::pair<AudioBuf, AudioBuf> SampleSource::settle(SamplePtr s) {
  const size_t n = std::min(buf_l_.size(), s->l.size());
  sample_ = std::move(s);
  buf_l_ = {const_cast<float*>(sample_->l.data()), n}; buf_r_ = {const_cast<float*>(sample_->r.data()), n};
  owned_ = dirty_ = false;
  return {std::move(own_l_), std::move(own_r_)};
}

void SampleSource::ensure_record_buffer(float seconds) {
  if (!buf_l_.empty()) { make_writable(); return; }  // recording over a loaded sample: copy it first, once
  own(static_cast<size_t>(seconds * kSr));
}

double SampleSource::zoom_centre() const {
  return buf_l_.empty() ? 0.0 : std::fmod(pos_, static_cast<double>(buf_l_.size())) / static_cast<double>(buf_l_.size());
}

void SampleSource::visual(Visual& v) const {
  v.kind = Visual::Kind::Wave;
  v.na = 64;
  size_t n = buf_l_.size();
  // zoom: 1/zoom of the sample around the centre, kept inside the sample
  const double span = 1.0 / static_cast<double>(std::clamp(v.zoom, 1, 64));
  const double lo = std::clamp(zoom_centre() - span / 2, 0.0, 1.0 - span);
  v.view_lo = static_cast<float>(lo); v.view_hi = static_cast<float>(lo + span);
  for (int i = 0; i < 64; ++i) {
    float peak = 0;
    if (n) {
      auto a = static_cast<size_t>((lo + span * i / 64) * static_cast<double>(n)), b = static_cast<size_t>((lo + span * (i + 1) / 64) * static_cast<double>(n));
      const size_t stride = std::max<size_t>(1, (b - a) / 64);
      for (size_t k = a; k < std::min(b, n); k += stride) peak = std::max(peak, std::fabs(buf_l_[k]) + std::fabs(buf_r_[k]) * 0.5f);
    }
    v.a[static_cast<size_t>(i)] = std::min(1.0f, peak);
  }
  v.nmark = 1;
  v.mark[0] = n ? static_cast<float>(std::fmod(pos_, static_cast<double>(n)) / static_cast<double>(n)) : 0;
}

// Each sample engine keeps the base waveform but marks what's particular to it:
// STREAM its tape head, LOOPER its loop and rotation, SAMPLER its region and
// voices, STRETCH its grains.
void Stream::visual(Visual& v) const {
  SampleSource::visual(v);
  v.kind = Visual::Kind::Stream;
  v.params_from(*this);
  v.flags = (freeze_ ? 1 : 0) | (reverse_ ? 2 : 0) | (record_ ? 4 : 0);
  v.mark[1] = static_cast<float>(rate_now_);
  if (recorder_) {  // recording to the card: the take's level scrolling in, and its length
    v.a = take_peaks_;
    v.view_lo = 0; v.view_hi = 1;
    v.flags = 4 | 64 | 512 | (recorder_->failed() ? 1024 : 0);
    v.mark[0] = 1.0f;
    v.mark[2] = static_cast<float>(recorder_->seconds());
    return;
  }
  if (disk_) {  // from the card: the file's overview, no zoom (the audio isn't in memory)
    v.a = disk_->overview();
    v.view_lo = 0; v.view_hi = 1;
    v.mark[0] = static_cast<float>(pos_ / std::max<double>(1.0, static_cast<double>(disk_->frames())));
    v.flags |= 64;
  }
}

void Looper::visual(Visual& v) const {
  SampleSource::visual(v);
  v.kind = Visual::Kind::Looper;
  v.params_from(*this);
  v.flags = (reverse_ ? 2 : 0) | (state_ == Rec::Record ? 4 : 0) | (state_ == Rec::Overdub ? 8 : 0) | (buf_l_.empty() ? 16 : 0) | (monitor_ ? 32 : 0);
  if (capped_) v.flags |= 128;  // at TAPE's limit
  if (free_length()) v.flags |= 256;
  v.mark[2] = static_cast<float>(recorded_seconds());
  if (free_rec_ && state_ == Rec::Record && !buf_l_.empty()) {  // FREE, recording: draw what's recorded so far, not the whole tape
    const double span = std::max(pos_, 2.0 * kSr);
    for (int i = 0; i < 64; ++i) {
      const auto a = static_cast<size_t>(span * i / 64), b = std::min(buf_l_.size(), static_cast<size_t>(span * (i + 1) / 64));
      float peak = 0;
      for (size_t k = a; k < b; k += std::max<size_t>(1, (b - a) / 64)) peak = std::max(peak, std::fabs(buf_l_[k]) + std::fabs(buf_r_[k]) * 0.5f);
      v.a[static_cast<size_t>(i)] = std::min(1.0f, peak);
    }
    v.mark[0] = static_cast<float>(std::min(0.999, pos_ / span));  // the record head, at the newest audio
    v.mark[1] = 0;
    v.view_lo = 0; v.view_hi = 1;
  }
  // where in the drawn loop sound is heard: the read position includes ROTATE
  const double frames = static_cast<double>(buf_l_.size());
  if (frames > 0) {
    double rot = frames / 16.0 * static_cast<double>(v.k[static_cast<size_t>(rotate_)]);
    double p = std::fmod(pos_ + rot, frames);
    if (p < 0) p += frames;
    v.mark[0] = static_cast<float>(p / frames);
    v.mark[1] = static_cast<float>(std::fmod(rot / frames, 1.0));
  }
}

void Sampler::visual(Visual& v) const {
  SampleSource::visual(v);
  v.kind = Visual::Kind::Sampler;
  v.params_from(*this);
  const double frames = static_cast<double>(std::max<size_t>(1, buf_l_.size()));
  v.nmark = 8;
  for (size_t i = 0; i < 8; ++i) v.mark[i] = voices_[i].env.active() ? static_cast<float>(voices_[i].pos / frames) : -1.0f;
  v.flags = vi(loop_) == 1 ? 1 : 0;
}

void Stretch::visual(Visual& v) const {
  SampleSource::visual(v);
  v.kind = Visual::Kind::Stretch;
  v.params_from(*this);
  const double frames = static_cast<double>(std::max<size_t>(1, buf_l_.size()));
  auto wrap = [&](double p) { p = std::fmod(p, frames); return static_cast<float>((p < 0 ? p + frames : p) / frames); };
  v.nmark = 5;
  v.mark[0] = wrap(read_);
  for (size_t g = 0; g < 2; ++g) {
    v.mark[1 + g] = wrap(grains_[g].pos);
    v.mark[3 + g] = grains_[g].len > 0 ? static_cast<float>(grains_[g].age) / static_cast<float>(grains_[g].len) : 0.0f;
  }
  v.b[0] = static_cast<float>(grains_[0].len) / static_cast<float>(kSr);  // grain length in seconds
  v.b[1] = static_cast<float>(frames) / static_cast<float>(kSr);           // sample length in seconds
  v.flags = (freeze_ ? 1 : 0) | (reverse_ ? 2 : 0) | (running_ ? 4 : 0);
}

/* ---------------------------------------------------------------- STREAM */

Stream::Stream() : SampleSource(*params::find("stream")) {
  speed_ = P("SPEED"); pitch_ = P("PITCH"); tempo_ = P("TEMPO"); start_ = P("START"); length_ = P("LENGTH");
  offset_ = P("OFFSET"); xfade_ = P("XFADE"); glide_ = P("GLIDE"); level_ = P("LEVEL"); sos_ = P("SOS"); density_ = P("DENSITY");
}

void Stream::action(int i, bool down, float) {
  if (!down) return;
  if (i == 1) freeze_ = !freeze_;
  if (i == 2) reverse_ = !reverse_;
  if (disk_ && (i == 2 || i == 3)) return;  // from the card: forward only, no recording
  if (i == 3) { record_ = !record_; if (record_) { ensure_record_buffer(30); dirty_ = true; } }
}

bool Stream::set_disk(DiskPtr d) {
  SampleSource::set_sample(nullptr);  // the memory copy goes; the card takes over
  disk_ = std::move(d);
  record_ = false; reverse_ = false;
  blk_n_ = blk_i_ = 0; phase_ = played_ = 0;
  if (hist_l_.empty()) { hist_l_.assign(static_cast<size_t>(kSr * 2), 0.0f); hist_r_.assign(static_cast<size_t>(kSr * 2), 0.0f); }
  return true;
}

bool Stream::set_recorder(SinkPtr r) {
  SampleSource::set_sample(nullptr);  // a new take replaces what was here
  disk_.reset();
  record_ = false;
  recorder_ = std::move(r);
  take_peaks_.fill(0); take_peak_ = 0; take_tick_ = 0;
  return true;
}

SamplePtr Stream::sample() const {
  if (!disk_) return SampleSource::sample();
  auto s = std::make_shared<Sample>();  // no audio in memory: just where it lives, for projects
  s->path = disk_->path();
  return s;
}

// STREAM from the card: forward only (REVERSE and RECORD need the file in memory),
// SPEED and PITCH by reading the ring at a fractional rate, the region looped by
// the reader, FREEZE from the last two seconds played.
void Stream::process_disk(float* l, float* r, int n, const Ctx& c) {
  const double frames = static_cast<double>(disk_->frames());
  const double rate = std::clamp(static_cast<double>(v(speed_) * semis(v(pitch_) + 2 * bend)), 0.0, 4.0);
  double region_start = static_cast<double>(v(start_)) * frames;
  double region = frames - region_start;
  if (vi(tempo_) == 0) region = std::min(region, static_cast<double>(params::div_beats(name_at(length_)) * c.samples_per_beat()) * std::max(rate, 1e-3));
  region = std::max(region, 64.0);
  region_start += region / 16.0 * static_cast<double>(v(offset_));
  disk_->set_region(static_cast<int64_t>(region_start), static_cast<int64_t>(region_start + region));
  const float gain = params::db_to_gain(v(level_));
  const float density = pct(density_);
  const size_t hist_n = hist_l_.size();
  const auto frz = static_cast<size_t>(std::clamp(static_cast<double>(c.samples_per_beat()) * 0.25, 64.0, static_cast<double>(hist_n - 1)));
  for (int s = 0; s < n; ++s) {
    float a, b;
    if (freeze_ && hist_n) {  // hold the last quarter beat played, looping it
      const size_t i = (hist_w_ + hist_n - frz + frz_i_ % frz) % hist_n;
      a = hist_l_[i]; b = hist_r_[i];
      ++frz_i_;
    } else {
      frz_i_ = 0;
      phase_ += rate;
      while (phase_ >= 1.0) {  // step through the ring at SPEED
        if (blk_i_ >= blk_n_) { blk_n_ = disk_->pull(blk_l_.data(), blk_r_.data(), blk_l_.size()); blk_i_ = 0; if (blk_n_ == 0) break; }
        cur_l_ = next_l_; cur_r_ = next_r_;
        next_l_ = blk_l_[blk_i_]; next_r_ = blk_r_[blk_i_]; ++blk_i_;
        phase_ -= 1.0;
        played_ += 1.0;
      }
      if (phase_ >= 1.0) phase_ = 0;  // the card fell behind: hold (silence comes from an empty ring)
      const float t = static_cast<float>(phase_);
      a = cur_l_ + (next_l_ - cur_l_) * t; b = cur_r_ + (next_r_ - cur_r_) * t;
      if (hist_n) { hist_l_[hist_w_] = a; hist_r_[hist_w_] = b; hist_w_ = (hist_w_ + 1) % hist_n; }
    }
    double step = std::floor((c.beat + s / static_cast<double>(c.samples_per_beat())) * 4.0);
    if (step != last_step_) { last_step_ = step; open_ = rng_.uni() < density; }
    const float g = open_ ? gain : 0.0f;
    l[s] += a * g; r[s] += b * g;
  }
  pos_ = region_start + std::fmod(played_, region);  // for the picture
}

void Stream::process(float* l, float* r, int n, const Ctx& c) {
  if (recorder_) {  // a take on the card: hand the input to the writer; nothing plays until it's finished
    recorder_->push(c.in_l, c.in_r, static_cast<size_t>(n));
    for (int s = 0; s < n; ++s) take_peak_ = std::max(take_peak_, std::max(std::fabs(c.in_l ? c.in_l[s] : 0.0f), std::fabs(c.in_r ? c.in_r[s] : 0.0f)));
    if (++take_tick_ >= 16) {  // about every 46 ms, one more bar on the picture
      std::rotate(take_peaks_.begin(), take_peaks_.begin() + 1, take_peaks_.end());
      take_peaks_.back() = std::min(1.0f, take_peak_);
      take_peak_ = 0; take_tick_ = 0;
    }
    return;
  }
  if (disk_) { process_disk(l, r, n, c); return; }
  if (buf_l_.empty()) return;
  const double frames = static_cast<double>(buf_l_.size());
  double rate = static_cast<double>(v(speed_) * semis(v(pitch_) + 2 * bend)) * (reverse_ ? -1.0 : 1.0);
  double region_start = static_cast<double>(v(start_)) * frames;
  double region = frames - region_start;
  if (vi(tempo_) == 0) {  // SYNC: the region lasts LENGTH beats at this speed
    region = std::min(region, static_cast<double>(params::div_beats(name_at(length_)) * c.samples_per_beat()) * std::fabs(rate));
  }
  region = std::max(region, 64.0);
  region_start += region / 16.0 * static_cast<double>(v(offset_));
  if (freeze_) region = std::min(region, static_cast<double>(c.samples_per_beat()) * 0.25);
  const float gain = params::db_to_gain(v(level_));
  const float sos = clampf(1.0f + v(sos_) * 0.01f, 0.0f, 1.0f);  // existing audio kept while recording
  const double xf = std::max(1.0, ms_samples(v(xfade_)) * 1.0);
  float glide_c = coef_ms(v(glide_) * 10.0f);
  const float density = pct(density_);
  for (int s = 0; s < n; ++s) {
    rate_now_ = glide_c > 0 ? rate + (rate_now_ - rate) * static_cast<double>(glide_c) : rate;
    double rel = std::fmod(pos_ - region_start, region);
    if (rel < 0) rel += region;
    double p = region_start + rel;
    float a = sread(buf_l_, p), b = sread(buf_r_, p);
    if (rel > region - xf) {  // crossfade the loop seam with the region's start
      float t = static_cast<float>((rel - (region - xf)) / xf);
      a = lerp(a, sread(buf_l_, p - region), t);
      b = lerp(b, sread(buf_r_, p - region), t);
    }
    if (record_ && c.in_l) {
      double at = std::fmod(p, frames);
      if (at < 0) at += frames;  // OFFSET below zero starts before the sample, which is its end
      const size_t w = std::min(static_cast<size_t>(at), buf_l_.size() - 1);
      buf_l_[w] = buf_l_[w] * sos + c.in_l[s];
      buf_r_[w] = buf_r_[w] * sos + c.in_r[s];
    }
    // DENSITY drops 1/16 steps at random, decided at each step boundary
    double step = std::floor((c.beat + s / static_cast<double>(c.samples_per_beat())) * 4.0);
    if (step != last_step_) { last_step_ = step; open_ = rng_.uni() < density; }
    float g = open_ ? gain : 0.0f;
    l[s] += a * g; r[s] += b * g;
    pos_ += rate_now_;
  }
}

/* ---------------------------------------------------------------- LOOPER */

Looper::Looper() : SampleSource(*params::find("looper")) {
  speed_ = P("SPEED"); rotate_ = P("ROTATE"); length_ = P("LENGTH"); level_ = P("LEVEL"); sos_ = P("SOS"); xfade_ = P("XFADE"); tape_ = P("TAPE");
}

void Looper::close_free_loop() {
  const auto len = static_cast<size_t>(std::clamp(pos_, 64.0, static_cast<double>(buf_l_.size())));
  own_l_.shrink(len); own_r_.shrink(len);  // give back the tape that wasn't used (no copy)
  buf_l_ = own_l_.span(); buf_r_ = own_r_.span();
  loop_len_ = len;
  free_rec_ = false;
  pos_ = 0;
}

// A loaded file longer than TAPE plays its first TAPE seconds (the loader trims it, so this only guards).
void Looper::set_sample(SamplePtr s) {
  SampleSource::set_sample(s);
  free_rec_ = false;
  const auto cap = static_cast<size_t>(std::min(tape_seconds(), kMaxSeconds) * kSr);
  capped_ = s && s->frames() > cap;
  if (capped_) { buf_l_ = buf_l_.first(cap); buf_r_ = buf_r_.first(cap); }
}

void Looper::action(int i, bool down, float) {
  if (!down) return;
  if (i == 1) reverse_ = !reverse_;
  if (i == 2) monitor_ = !monitor_;
  if (i == 3) {
    if (state_ == Rec::Off && buf_l_.empty()) { arm_ = true; dirty_ = true; }  // first press: record a new loop
    else if (state_ == Rec::Record) { if (free_rec_) close_free_loop(); state_ = Rec::Off; }  // FREE: this press sets the length
    else { if (state_ != Rec::Overdub) make_writable(); state_ = state_ == Rec::Overdub ? Rec::Off : Rec::Overdub; }  // overdub writes: copy a loaded loop once
    dirty_ = true;
  }
}

void Looper::process(float* l, float* r, int n, const Ctx& c) {
  if (arm_) {  // allocate on the audio thread only at the very first record: one resize, then never again
    // LENGTH in bars at this tempo, or FREE (the whole TAPE, closed by the next REC). Never longer than TAPE.
    const double cap = std::min(tape_seconds(), kMaxSeconds) * kSr;
    free_rec_ = free_length();
    const double want = free_rec_ ? cap : static_cast<double>(params::div_beats(name_at(length_)) * c.samples_per_beat());
    capped_ = !free_rec_ && want > cap;
    loop_len_ = static_cast<size_t>(std::max(64.0, std::min(want, cap)));
    own(loop_len_);  // calloc: big tapes become real memory only as they're written
    pos_ = 0; state_ = Rec::Record; arm_ = false;
  }
  const float gain = params::db_to_gain(v(level_));
  if (monitor_ && c.in_l) for (int s = 0; s < n; ++s) { l[s] += c.in_l[s]; r[s] += c.in_r[s]; }
  if (buf_l_.empty()) return;
  const double frames = static_cast<double>(buf_l_.size());
  const double rate = static_cast<double>(v(speed_)) * (reverse_ ? -1.0 : 1.0);
  const double rot = frames / 16.0 * static_cast<double>(v(rotate_));
  const float sosv = v(sos_) * 0.01f;
  const float keep = 1.0f - std::max(0.0f, -sosv), add = 1.0f - std::max(0.0f, sosv);
  const double xf = state_ == Rec::Record ? 0.0 : xfade_len(pct(xfade_), frames);
  for (int s = 0; s < n; ++s) {
    double p = std::fmod(pos_ + rot, frames);
    if (p < 0) p += frames;
    auto w = static_cast<size_t>(p);
    if (state_ != Rec::Off && c.in_l) {
      float k = state_ == Rec::Record ? 0.0f : keep;
      buf_l_[w] = buf_l_[w] * k + c.in_l[s] * add;
      buf_r_[w] = buf_r_[w] * k + c.in_r[s] * add;
    }
    l[s] += loop_read(buf_l_, p, 0, frames, xf) * gain;
    r[s] += loop_read(buf_r_, p, 0, frames, xf) * gain;
    pos_ += rate;
    if (state_ == Rec::Record && pos_ >= frames) { if (free_rec_) capped_ = true; free_rec_ = false; state_ = Rec::Off; }  // one pass (or the whole TAPE), then play
  }
}

/* ---------------------------------------------------------------- SAMPLER */

namespace {
// A voice that's finished, then the quietest of those let go, and only then one that's still held. Going round in
// turn took a held note's voice while others stood idle.
template <class V, class N> auto& free_voice(V& voices, size_t n, N& next) {
  const size_t from = next++ % n;
  size_t best = from;
  float least = 1e9f;
  for (size_t k = 0; k < n; ++k) {
    const size_t i = (from + k) % n;
    if (voices[i].on) continue;
    if (!voices[i].env.active()) return voices[i];
    if (voices[i].env.v < least) { least = voices[i].env.v; best = i; }
  }
  return voices[best];
}
template <class V> float loudest(const V& voices) {
  float best = -1;
  for (const auto& vc : voices) if (vc.env.active()) best = std::max(best, vc.env.v);
  return best;
}
}  // namespace

Sampler::Sampler() : SampleSource(*params::find("sampler")) {
  pitch_ = P("PITCH"); start_ = P("START"); length_ = P("LENGTH"); level_ = P("LEVEL"); loop_ = P("LOOP"); xfade_ = P("XFADE");
  attack_ = P("ATTACK"); decay_ = P("DECAY"); sustain_ = P("SUSTAIN"); release_ = P("RELEASE"); curve_ = P("CURVE"); velocity_ = P("VELOCITY");
  flt_amt_ = P("FLT AMT"); flt_shp_ = P("FLT SHP"); envelope_ = P("ENVELOPE");
}

void Sampler::note_on(int note, float vel) {
  auto& vc = free_voice(voices_, voices_.size(), next_);
  vc.on = true; vc.note = note; vc.vel = vel;
  vc.pos = static_cast<double>(v(start_)) * static_cast<double>(buf_l_.size());
  vc.env.set(v(attack_), v(decay_), pct(sustain_), v(release_), vi(envelope_), v(curve_) * 0.01f);
  vc.env.gate(true);
  vc.fenv.set(1, v(decay_) * 0.5f, 0, 50);
  vc.fenv.gate(true);
}

void Sampler::note_off(int note) {
  for (auto& vc : voices_) if (vc.on && vc.note == note) { vc.env.gate(false); vc.fenv.gate(false); vc.on = false; }
}

bool Sampler::envelope(Shape* s) const {
  *s = {vi(envelope_), v(attack_), v(decay_), pct(sustain_), v(release_), v(curve_) * 0.01f, loudest(voices_)};
  return true;
}
void Sampler::all_off() { for (auto& vc : voices_) { vc.env = Env{}; vc.on = false; } }

void Sampler::action(int i, bool down, float p) {
  if (i == 1 && down) set(loop_, vi(loop_) ? 0.0f : 1.0f);
  if (i == 3) { if (down) note_on(60, 0.5f + p * 0.5f); else note_off(60); }
}

void Sampler::process(float* l, float* r, int n, const Ctx&) {
  if (buf_l_.empty()) return;
  const double frames = static_cast<double>(buf_l_.size());
  const double st = static_cast<double>(v(start_)) * frames;
  const double end = std::min(frames, st + std::max(64.0, frames * static_cast<double>(pct(length_))));
  const bool loop = vi(loop_) == 1;
  const double xf = loop ? xfade_len(pct(xfade_), end - st) : 0.0;
  const float gain = params::db_to_gain(v(level_)), velsens = pct(velocity_), famt = pct(flt_amt_);
  const int shape = vi(flt_shp_);
  for (auto& vc : voices_) {
    if (!vc.env.active()) continue;
    double rate = static_cast<double>(semis(static_cast<float>(vc.note - 60) + v(pitch_) + 2 * bend));
    float vg = lerp(1.0f, vc.vel, velsens) * gain;
    for (int s = 0; s < n; ++s) {
      if (vc.pos >= end) { if (loop) vc.pos = st + std::fmod(vc.pos - st, std::max(1.0, end - st)); else { vc.env = Env{}; break; } }
      float e = vc.env.tick();
      float a = loop_read(buf_l_, vc.pos, st, end, xf), b = loop_read(buf_r_, vc.pos, st, end, xf);
      if (famt > 0.001f) {
        float cutoff = 200.0f * std::exp2(7.0f * vc.fenv.tick() * famt);
        vc.fl.set(cutoff, 0.9f); vc.fr.set(cutoff, 0.9f);
        vc.fl.tick(a); vc.fr.tick(b);
        a = shape == 0 ? vc.fl.lp : shape == 1 ? vc.fl.bp : vc.fl.hp;
        b = shape == 0 ? vc.fr.lp : shape == 1 ? vc.fr.bp : vc.fr.hp;
      }
      l[s] += a * e * vg; r[s] += b * e * vg;
      vc.pos += rate;
    }
  }
}

/* ---------------------------------------------------------------- STRETCH */

Stretch::Stretch() : SampleSource(*params::find("stretch")) {
  tempo_ = P("TEMPO"); stretch_ = P("STRETCH"); pitch_ = P("PITCH"); formant_ = P("FORMANT"); grain_ = P("GRAIN");
  smear_ = P("SMEAR"); start_ = P("START"); level_ = P("LEVEL"); length_ = P("LENGTH"); loop_ = P("LOOP");
  xfade_ = P("XFADE"); random_ = P("RANDOM"); transnt_ = P("TRANSNT"); stereo_ = P("STEREO");
}

void Stretch::action(int i, bool down, float) {
  if (!down) return;
  if (i == 1) freeze_ = !freeze_;
  if (i == 2) reverse_ = !reverse_;
  if (i == 3) { read_ = static_cast<double>(v(start_)) * static_cast<double>(buf_l_.size()); running_ = true; }
}

// The next place something is struck, at or after the read head: where a short stretch is suddenly
// much louder than the one before it. Looks a little further on each period, never the whole sample.
void Stretch::look_ahead(double st, double end, double want) {
  constexpr int kStep = 64;
  if (ear_ < read_ - kStep * 4 || ear_ > want + 4.0 * kSr || ear_st_ != st) { ear_ = read_; floor_ = 1; next_hit_ = -1; ear_st_ = st; }
  for (int k = 0; k < 24 && next_hit_ < 0 && ear_ < std::min(want, end - kStep); ++k) {
    const auto at = static_cast<size_t>(std::max(0.0, ear_));
    float peak = 0;
    for (size_t i = at; i < std::min(at + kStep, buf_l_.size()); ++i) peak = std::max(peak, std::fabs(buf_l_[i]) + std::fabs(buf_r_[i]));
    if (peak > 0.04f && peak > floor_ * 2.5f && ear_ > last_hit_ + 0.03 * kSr) {
      size_t i = at;
      while (i + 1 < std::min(at + kStep, buf_l_.size()) && std::fabs(buf_l_[i]) + std::fabs(buf_r_[i]) < peak * 0.3f) ++i;
      next_hit_ = static_cast<double>(i);
    }
    floor_ = std::max(peak, floor_ * 0.94f);
    ear_ += kStep;
  }
}

// How long one wave of the sound at pos lasts, in samples: where it's most like itself a little
// later. 0: it has no pitch. Every fourth sample is plenty, and it's done once a grain.
float Stretch::period_at(double pos) const {
  constexpr int kN = 256, kLo = 11, kHi = 220;  // 1 kHz down to 50 Hz
  std::array<float, kN + kHi> x;
  for (int i = 0; i < kN + kHi; ++i) { const double p = std::min(pos + i * 4.0, static_cast<double>(buf_l_.size()) - 1.0); x[static_cast<size_t>(i)] = sread(buf_l_, p) + sread(buf_r_, p); }
  float e0 = 1e-9f;
  for (int i = 0; i < kN; ++i) e0 += x[static_cast<size_t>(i)] * x[static_cast<size_t>(i)];
  std::array<float, kHi + 1> like{};
  float best = 0;
  for (int lag = kLo; lag < kHi; ++lag) {
    float c = 0, e1 = 1e-9f;
    for (int i = 0; i < kN; ++i) { const float a = x[static_cast<size_t>(i)], b = x[static_cast<size_t>(i + lag)]; c += a * b; e1 += b * b; }
    best = std::max(best, like[static_cast<size_t>(lag)] = c / std::sqrt(e0 * e1));
  }
  if (best < 0.6f) return 0;
  for (int lag = kLo + 1; lag < kHi - 1; ++lag) {  // the first peak nearly as good as the best: not an octave below
    const float a = like[static_cast<size_t>(lag - 1)], b = like[static_cast<size_t>(lag)], d = like[static_cast<size_t>(lag + 1)];
    if (b > best * 0.9f && b >= a && b >= d) return 4 * (static_cast<float>(lag) + 0.5f * (a - d) / std::min(-1e-6f, a - 2 * b + d));
  }
  return 0;
}

void Stretch::process(float* l, float* r, int n, const Ctx& c) {
  if (buf_l_.empty() || !(running_ || c.playing)) return;
  const double frames = static_cast<double>(buf_l_.size());
  const double st = static_cast<double>(v(start_)) * frames;
  const double region = std::max(1024.0, frames - st);
  double advance;  // input samples per output sample
  if (vi(tempo_) == 0) advance = region / std::max(1.0f, params::div_beats(name_at(length_)) * c.samples_per_beat());
  else advance = 1.0 / static_cast<double>(v(stretch_));
  if (freeze_) advance = 0;
  if (reverse_) advance = -advance;
  const float pr = semis(v(pitch_) + 2 * bend), shape = semis(v(formant_));
  const int glen = static_cast<int>(ms_samples(lerp(20.0f, 250.0f, pct(grain_))));
  const float gain = params::db_to_gain(v(level_)), width = pct(stereo_), smear = pct(smear_), rnd = pct(random_);
  const bool loop = vi(loop_) == 1, voices = std::fabs(shape - 1) > 0.01f;
  const double xf = loop ? xfade_len(pct(xfade_), region) : 0.0;
  // KEEP plays each hit once, whole and at its own speed. Otherwise a stretched hit is spread over
  // several grains: softened, and heard more than once.
  const bool keep = vi(transnt_) == 0 && advance > 0 && smear < 0.5f && rnd < 0.5f;
  if (!keep) { next_hit_ = -1; ear_ = -1e9; }
  for (int s = 0; s < n; ++s) {
    if (keep && (s & 31) == 0) look_ahead(st, st + region, read_ + static_cast<double>(static_cast<float>(glen) * pr) + 512);
    float out_l = 0, out_r = 0;
    if (keep && next_hit_ >= 0 && read_ >= next_hit_ - 48) {  // there: one grain starts right on it, and the other gets out of the way
      auto& g = grains_[hit_ & 1];
      grains_[(hit_ + 1) & 1].away = true;
      ++hit_;
      g.len = glen; g.age = 0; g.pos = next_hit_ - 48; g.rate = pr; g.struck = true; g.away = false; g.gone = 1;
      g.period = voices ? period_at(g.pos) : 0; g.from = g.pos;
      last_hit_ = next_hit_; next_hit_ = -1;
    }
    for (auto& g : grains_) {  // two grains, half a grain apart: overlap-add
      if (g.age >= g.len) {
        g.len = glen; g.age = 0; g.struck = g.away = false; g.gone = 1;
        g.pos = read_ + (rng_.bi() * smear + rng_.bi() * rnd * 0.5f) * static_cast<double>(glen);
        if (keep && last_hit_ >= 0 && std::fabs(g.pos - last_hit_) < 0.02 * kSr) g.pos = last_hit_ + 0.02 * kSr;  // just after the hit, not on it again
        g.rate = pr * semis(rng_.bi() * rnd * 0.5f);
        g.from = g.pos;
        g.period = voices ? period_at(st + std::fmod(std::fmod(g.pos - st, region) + region, region)) : 0;
      }
      const float x = static_cast<float>(g.age) / static_cast<float>(g.len);
      float w = g.struck && x < 0.5f ? std::min(1.0f, static_cast<float>(g.age) / 40.0f) : window(x, 0.0f);
      if (g.away || (keep && next_hit_ >= 0 && g.pos > next_hit_ - 96)) g.gone = std::max(0.0f, g.gone - 1.0f / 88);  // 2 ms: never play a hit before its time
      w *= g.gone;
      if (w > 0) {
        auto put = [&](double at, float k) {
          const double p = st + std::fmod(std::fmod(at - st, region) + region, region);
          out_l += loop_read(buf_l_, p, st, st + region, xf) * k;
          out_r += loop_read(buf_r_, p, st, st + region, xf) * k;
        };
        if (!voices) put(g.pos, w);
        else {
          // FORMANT: the pitch is how often the wave comes round, the formants are its shape. So single
          // waves are cut out as often as before, and each is played faster or slower.
          const double wave = g.period > 0 ? static_cast<double>(g.period) : 0.008 * kSr, gone_by = (g.pos - g.from) / wave;
          const double k0 = std::floor(gone_by);
          for (int k = 0; k < 2; ++k) {
            const double off = gone_by - (k0 + k);  // -1 to 1 waves from this one's middle
            const float hann = 0.5f + 0.5f * std::cos(kPi * static_cast<float>(off));
            put(g.from + (k0 + k) * wave + off * wave * static_cast<double>(shape), w * hann);
          }
        }
      }
      g.pos += static_cast<double>(g.rate);
      ++g.age;
    }
    float mid = (out_l + out_r) * 0.5f, side = (out_l - out_r) * 0.5f * width;
    l[s] += (mid + side) * gain;
    r[s] += (mid - side) * gain;
    read_ += advance;
    if (loop && advance > 0 && read_ >= st + region) { read_ -= region; last_hit_ = -1e9; next_hit_ = -1; ear_ = -1e9; }
    if (!loop && (read_ > st + region || read_ < st)) { running_ = false; read_ = st; }
  }
  if (grains_[1].len == 0) grains_[1].age = grains_[1].len = glen / 2;  // stagger at start
}

/* ---------------------------------------------------------------- STRIKE */

namespace {
// Base pitch per voice: BD, SD, TOM, RIM, HH C, HH O, CLAP, PERC.
constexpr float kStrikeHz[8] = {52, 185, 110, 1700, 7000, 7000, 1100, 620};
}

Strike::Strike() : Device(*params::find("strike")) {
  voice_ = P("DRUM"); model_ = P("MODEL"); tune_ = P("TUNE"); decay_ = P("DECAY"); tone_ = P("TONE"); snap_ = P("SNAP");
  level_ = P("LEVEL"); apx_ = P("APX"); accent_ = P("ACCENT"); apx_all_ = P("APX ALL"); swing_ = P("SWING");
  ratchet_ = P("RATCHET"); choke_ = P("CHOKE"); drive_ = P("DRIVE"); comp_ = P("COMP"); kit_ = P("KIT LVL");
  touch = {0, 0.75f, 0.45f, 0.5f, 0.8f, 0.2f};
  into_.fill(pick_at(kNatural, kDrumIntoCount));
  // per-voice defaults: the map's page shows voice 1; other voices start from voice-appropriate values
  for (int vx = 0; vx < 8; ++vx) {
    for (int k = 0; k < 8; ++k) per(vx, k) = norm_[static_cast<size_t>(k)];
    for (int k = eq_at_; k < eq_at_ + 6; ++k) per(vx, k) = norm_[static_cast<size_t>(k)];
    per(vx, decay_) = params::to_norm(spec_.params[decay_], vx == 4 ? 60.0f : vx == 5 ? 600.0f : vx == 3 ? 80.0f : 300.0f);
    voices_[vx].apx.init();
    voices_[vx].apx.rng.s = 77u + static_cast<uint32_t>(vx) * 131u;
  }
}

bool Strike::per_voice(int i) const { return (i >= 1 && i <= 7) || (i >= eq_at_ && i < eq_at_ + 6); }
float Strike::get(int i) const { return per_voice(i) ? per(sel_, i) : norm_[static_cast<size_t>(i)]; }
void Strike::set(int i, float n) {
  n = std::clamp(n, 0.0f, 1.0f);
  if (i == voice_) { Device::set(i, n); sel_ = vi(voice_); return; }
  if (per_voice(i)) {
    if (i == model_) {  // each voice has its own model list
      int cnt = models(sel_);
      int idx = std::clamp(static_cast<int>(std::lround(n * static_cast<float>(cnt - 1))), 0, cnt - 1);
      n = cnt > 1 ? static_cast<float>(idx) / static_cast<float>(cnt - 1) : 0.0f;
    }
    per(sel_, i) = n;
    return;
  }
  Device::set(i, n);
}
std::string Strike::text(int i) const {
  if (i == model_) {
    const auto& vm = params::kStrikeVoices[sel_];
    const int n = models(sel_), idx = std::clamp(static_cast<int>(std::lround(per(sel_, i) * static_cast<float>(n - 1))), 0, n - 1);
    return idx == vm.count ? (script_of(sel_) ? script_of(sel_)->name() : "SAMPLE") : vm.models[idx];
  }
  if (per_voice(i)) return format(i, per(sel_, i));
  return Device::text(i);
}

float Strike::pv(int vx, int i) const {
  const float b = (pv_mask_[static_cast<size_t>(vx)] >> col(i) & 1u) ? pv_lock_[static_cast<size_t>(vx)][col(i)] : per(vx, i);
  return params::to_real(spec_.params[i], std::clamp(b + mod[static_cast<size_t>(i)], 0.0f, 1.0f));
}

void Strike::set_lock(int i, float n, int voice) {
  if (per_voice(i) && voice >= 0 && voice < 8) {
    pv_lock_[static_cast<size_t>(voice)][col(i)] = n;
    pv_mask_[static_cast<size_t>(voice)] |= 1u << col(i);
    return;
  }
  Device::set_lock(i, n, voice);
}

int Strike::model_of(int vx) const {
  int cnt = models(vx);
  const float b = (pv_mask_[static_cast<size_t>(vx)] >> model_ & 1u) ? pv_lock_[static_cast<size_t>(vx)][static_cast<size_t>(model_)] : per(vx, model_);
  return std::clamp(static_cast<int>(std::lround(b * static_cast<float>(cnt - 1))), 0, cnt - 1);
}

void Strike::set_bundle(BundlePtr b) {
  held_ = std::move(b);
  for (int vx = 0; vx < 8; ++vx) {
    const auto k = static_cast<size_t>(vx);
    std::shared_ptr<const DrumScript> now = held_ && k < held_->size() && (*held_)[k] ? (*held_)[k]->drum : nullptr;
    if (now == playing_[k]) continue;
    playing_[k] = now;
    players_[k] = now ? now->voice() : nullptr;
  }
}
void Strike::fit(int vx) {
  vx = std::clamp(vx, 0, 7);
  if (const auto* s = script_of(vx)) {  // a drum from a file: where it says to begin
    per(vx, model_) = 1;
    per(vx, tone_) = per(vx, snap_) = 0.5f;
    per(vx, tune_) = params::to_norm(spec_.params[tune_], 0);
    per(vx, decay_) = params::to_norm(spec_.params[decay_], 200);
    per(vx, apx_) = 0;
    for (const auto& [label, v] : s->starts()) if (const int i = params::param_index(spec_, label); i > 0 && per_drum(i)) per(vx, i) = params::to_norm(spec_.params[i], v);
    return;
  }
  per(vx, model_) = per(vx, decay_) = 1;       // SAMPLE, and all of it
  per(vx, tone_) = per(vx, snap_) = 0.5f;      // the middle of both leaves it alone
  per(vx, tune_) = params::to_norm(spec_.params[tune_], 0);
  per(vx, apx_) = 0;
}

void Strike::note_on(int note, float vel) {
  int vx = ((note % 8) + 8) % 8;
  bool accent = note >= 8;
  auto& vc = voices_[vx];
  vc.t = 0; vc.on = true;
  // An accent is a little louder and a good deal brighter, however hard the hit is. Its extra level goes on
  // after the kit's drive and compressor (process), because they'd take it straight off again.
  vc.accent = accent ? pct(accent_) : 0.0f;
  vc.vel = std::min(1.0f, vel);
  vc.ph1 = vc.ph2 = 0; vc.held = 0;
  vc.down = true; vc.down_t = 0; vc.grab = 0; vc.et = 0; vc.stroke = 1; vc.gap = 0; vc.next = 0; vc.press = 0; vc.p = 0;
  vc.again = true; vc.stuck = -1;
  vc.apx.amount = clampf(pv(vx, apx_) + v(apx_all_) + vc.press * 100.0f, 0, 100);
  vc.apx.on_note(vx + (accent ? 8 : 0), 1, false, 2.5f, 0.35f);  // sixteen pads, sixteen tunings
  if (vi(choke_) == 1 && vx == 4) voices_[5].on = false;  // closed hat chokes open hat
  if (vi(choke_) == 2) for (int k = 0; k < 8; ++k) if (k != vx && (k == 4 || k == 5)) voices_[k].on = false;
}  // which drum the knobs edit is up to the hands (App::play_note), never to the pattern

void Strike::note_off(int note) { voices_[((note % 8) + 8) % 8].down = false; }

// What holding the pad means on each drum, from what the player's hand would do.
Strike::Held Strike::natural(int vx, int m) {
  switch (vx) {
    case 0: return Held::Damp;                        // the beater stays against the head
    case 1: return m == 3 ? Held::Stir : Held::Roll;  // a press roll; the brush stirs
    case 2: return Held::Bend;                        // a hand leans on the head: shorter, and higher the harder it leans
    case 3: return Held::Bounce;                      // the stick is let bounce
    case 6: return Held::Hands;                       // more hands join in
    case 7: return m == 0 ? Held::Roll : m == 3 ? Held::Freeze : Held::Damp;  // ZAP repeats, GLITCH sticks, COWBEL and BELL are held
    default: return Held::Damp;                       // hats: closed by the foot, or grabbed
  }
}
Strike::Held Strike::held_kind(int vx, int m) const {
  switch (pick(into_[static_cast<size_t>(vx)], kDrumIntoCount)) {
    case kDrumDamp: return Held::Damp;
    case kDrumRoll: return vx == 6 ? Held::Hands : Held::Roll;
    case kDrumBounce: return Held::Bounce;
    case kDrumStir: return Held::Stir;
    case kDrumBend: return Held::Bend;
    case kDrumFreeze: return Held::Freeze;
    default: return natural(vx, m);
  }
}

std::string Strike::touch_says() const {
  static constexpr const char* kDampSays[] = {"BEATER STAYS ON THE HEAD", "HAND ON THE HEAD", "HAND ON THE HEAD", "HAND ON THE SHELL", "FOOT PRESSES THE HATS SHUT", "HAND CLOSES THE HATS", "HAND STOPS IT", "HAND HOLDS THE METAL"};
  if (touch[kHold] <= 0.01f) return "HOLD: NOTHING, IT RINGS AS HIT";
  switch (held_kind(sel_, model_of(sel_))) {
    case Held::Bend: return "HOLD: HAND LEANS ON THE HEAD";
    case Held::Roll: return sel_ == 1 ? "HOLD: STICKS BUZZ, A PRESS ROLL" : "HOLD: IT ROLLS";
    case Held::Bounce: return "HOLD: THE STICK BOUNCES";
    case Held::Stir: return "HOLD: A BRUSH STIRS THE HEAD";
    case Held::Hands: return "HOLD: MORE HANDS JOIN IN";
    case Held::Freeze: return "HOLD: THE SOUND STICKS";
    default: return std::string("HOLD: ") + kDampSays[sel_];
  }
}

void Strike::pressure(int note, float p) { voices_[((note % 8) + 8) % 8].press = p; }

void Strike::action(int i, bool down, float p) {
  if (i == 0 && down) { sel_ = (sel_ + 1) % 8; norm_[static_cast<size_t>(voice_)] = static_cast<float>(sel_) / 7.0f; }
  if (i == 2 && down) fill_ = !fill_;
  if (i == 3) { if (down) note_on(sel_, 0.6f + 0.4f * p); else note_off(sel_); }
}

float Strike::voice_sample(int vx, Voice& vc, float* side) {
  const int m = model_of(vx);
  const Sample* smp = m == params::kStrikeVoices[vx].count ? sample_of(vx) : nullptr;
  // VEL: a harder hit is brighter, snappier and rings a little longer, not only louder
  const float hard = touch[kHit] * (vc.vel - 0.7f) + 0.7f * vc.accent;
  const float dec = pv(vx, decay_) * 0.001f * (1.0f + hard * 0.6f);
  const float tone = clampf(pv(vx, tone_) * 0.01f + hard * 0.6f, 0, 1), snap = clampf(pv(vx, snap_) * 0.01f * (1.0f + hard * 1.4f), 0, 1);
  // HOLD: once the pad has been down longer than a tap, the hand or stick stays on the drum.
  // et is the drum's own time: a damped drum lives through its decay faster, a frozen one stops.
  const Held kind = held_kind(vx, m);
  if (vc.down) vc.down_t += 1.0f / kSr;
  const bool holding = vc.down && vc.down_t * 1000.0f > hold_after_ms(touch[kTail]);
  vc.p += (vc.press - vc.p) * 0.002f;
  const float lean = vc.p * touch[kPress];
  float speed = 1.0f;
  if (kind == Held::Damp || kind == Held::Bend) {
    const float grip = holding ? touch[kHold] * clampf(0.55f + lean, 0, 1) : 0.0f;
    vc.grab += (grip - vc.grab) * 0.0015f;  // about 15 ms for the hand to land
    const float shortest = kind == Held::Bend ? 0.06f : 0.022f;
    speed = lerp(1.0f, std::max(1.0f, dec / shortest), vc.grab * vc.grab);
  } else if (holding && touch[kHold] > 0) {
    if (kind == Held::Freeze) speed = lerp(1.0f, 0.02f, touch[kHold]);
    else if (kind != Held::Stir && (vc.next -= 1.0f / kSr) <= 0) {  // the next stroke
      const float hz = roll_hz(touch[kTime]) * (1.0f + 0.9f * lean);
      const bool first = vc.gap == 0;
      if (kind == Held::Bounce) {  // each bounce sooner and softer, as gravity has it; pressing keeps it going
        vc.gap = first ? 2.2f / hz : std::max(0.02f, vc.gap * 0.84f);
        vc.stroke = first ? 0.7f : vc.stroke * lerp(0.8f, 1.0f, clampf(lean * 1.5f, 0, 1));
      } else {
        vc.gap = (1.0f + vc.rng.bi() * (kind == Held::Hands ? 0.45f : 0.12f)) / hz;
        // no weight on the sticks and the roll dies away; lean and it follows the hand, softer or louder
        const float weight = touch[kHold] * (0.15f + 1.0f * lean);
        vc.stroke = first ? 0.45f * touch[kHold] : lean > 0.04f ? vc.stroke + (weight - vc.stroke) * 0.35f : vc.stroke * 0.93f;
      }
      vc.next = vc.gap;
      vc.et = 0;
      vc.held = 0;
      vc.again = true;
      if (kind == Held::Bounce) vc.stroke = std::max(vc.stroke, touch[kHold] * lean * 0.9f);
      if (vc.stroke < 0.02f) vc.down = false;
    }
  }
  vc.et += speed;
  const float strokes = vc.gap > 0 ? lerp(1.0f, vc.stroke * (0.85f + 0.15f * vc.rng.uni()), 1.0f) : 1.0f;
  const float t = vc.et / kSr;
  const float stretch = kind == Held::Bend ? vc.grab * (1.0f + 6.0f * lean) : vc.grab * 0.7f;  // a leaned-on head is tighter: semitones
  const float f = kStrikeHz[vx] * semis(pv(vx, tune_) + 2 * bend + stretch) * std::exp2(vc.apx.pitch_cents() / 1200.0f);
  float amp = std::exp(-t / std::max(0.005f, dec));
  float y = 0, wide = 0;
  bool round = false, over = false;  // a sample that's played to its end
  auto osc = [&](float& ph, float hz) { ph += hz / kSr; ph -= std::floor(ph); return std::sin(kTwoPi * ph); };
  if (smp) {
    // The recording, at TUNE's speed. A hand on it, a roll or a bounce does what it does to the synth's drums.
    if (vc.again) { vc.at = 0; vc.env = 1; vc.seam_m = vc.was_m; vc.seam_s = vc.was_s; vc.again = false; vc.stuck = -1; }  // what was still sounding dies away under the new hit
    if (kind == Held::Freeze && holding && touch[kHold] > 0.01f) { if (vc.stuck < 0) vc.stuck = std::max(0.0, vc.at - 0.06 * kSr); }
    else vc.stuck = -1;
    const auto end = static_cast<double>(smp->frames());
    const float whole = clampf((pv(vx, decay_) - 3500.0f) / 400.0f, 0, 1);  // DECAY all the way up lets it play out
    amp = lerp(amp, 1.0f, whole * (1.0f - clampf(vc.grab * 4.0f, 0, 1)));
    amp = vc.env = std::min(vc.env, amp);  // letting go of a drum doesn't bring back what the hand stopped
    auto heard = [&](const std::vector<float>& x, double at) {
      const auto i = static_cast<size_t>(at);
      if (i + 1 >= x.size()) return 0.0f;
      const auto fr = static_cast<float>(at - static_cast<double>(i));
      const float a = x[i ? i - 1 : 0], b = x[i], c = x[i + 1], d = x[std::min(i + 2, x.size() - 1)];
      return b + 0.5f * fr * (c - a + fr * (2 * a - 5 * b + 4 * c - d + fr * (3 * (b - c) + d - a)));
    };
    if (vc.stuck >= 0 && vc.at >= vc.stuck + 0.06 * kSr) { vc.at -= 0.06 * kSr; round = true; }  // the last 60 ms, round and round
    float ml = 0, sd = 0;
    if (vc.at < end - 1) { const float a = heard(smp->l, vc.at), b = heard(smp->r, vc.at); ml = (a + b) * 0.5f; sd = (a - b) * 0.5f; }
    else over = true;
    vc.at += static_cast<double>(semis(pv(vx, tune_) + 2 * bend + stretch) * std::exp2(vc.apx.pitch_cents() / 1200.0f));
    // TONE: down closes a lowpass, up lifts what's above 2 kHz. SNAP: down softens the start, up digs it out
    if (tone < 0.49f) { vc.low_m.set_hz(300.0f * std::exp2(tone * 12.0f)); vc.low_s = {vc.low_s.z, vc.low_m.a}; ml = vc.low_m.lp(ml); sd = vc.low_s.lp(sd); }
    else if (tone > 0.51f) { vc.low_m.set_hz(2000.0f); vc.low_s = {vc.low_s.z, vc.low_m.a}; const float up = (tone - 0.5f) * 3.0f; ml += (ml - vc.low_m.lp(ml)) * up; sd += (sd - vc.low_s.lp(sd)) * up; }
    float edge = 1;
    if (snap < 0.49f) edge = std::min(1.0f, static_cast<float>(vc.t + 1) / (1.0f + (0.5f - snap) * 0.16f * kSr));
    else if (snap > 0.51f) edge = 1.0f + (snap - 0.5f) * 3.0f * std::exp(-t * 90.0f);
    y = ml * edge * amp; wide = sd * edge * amp;
  } else if (m == params::kStrikeVoices[vx].count && players_[static_cast<size_t>(vx)]) {
    // From a file. It looks after its own dying away; a hand on it still stops it.
    y = made_[static_cast<size_t>(vx)][static_cast<size_t>(at_)];
    if (vc.t == 0) vc.env = 1;
    vc.env *= std::exp(-(speed - 1.0f) / (std::max(0.005f, dec) * kSr));
    y *= vc.env;
  } else switch (vx) {
    case 0: {  // BD: ANALOG FM 808 SUB
      float sweep = std::exp(-t * (40.0f + 80.0f * snap));
      float hz = f * (1.0f + (m == 3 ? 0.5f : 3.0f) * snap * sweep);
      if (m == 1) { float fm = osc(vc.ph2, hz * 1.5f) * 3.0f * sweep; vc.ph1 += (hz + fm * hz) / kSr; vc.ph1 -= std::floor(vc.ph1); y = std::sin(kTwoPi * vc.ph1); }
      else y = osc(vc.ph1, hz);
      if (m == 2) y = softclip(y * (1.5f + tone * 3.0f));
      else y = softclip(y * (1.0f + tone * 2.0f));
      y += (m != 3 ? snap * 0.6f * vc.rng.bi() * std::exp(-t * 400.0f) : 0.0f);
      y *= m == 2 ? std::exp(-t / std::max(0.005f, dec * 2.0f)) : amp;
      break;
    }
    case 1: case 2: {  // SD, TOM
      float body = osc(vc.ph1, f * (1.0f + 0.5f * snap * std::exp(-t * 60.0f))) + 0.5f * osc(vc.ph2, f * (m == 1 ? 1.59f : 1.47f));
      vc.svf.set(lerp(1500.0f, 7000.0f, tone), 0.8f);
      vc.svf.tick(vc.rng.bi());
      float noise = vx != 1 ? 0.0f : m == 2 ? vc.svf.hp : m == 1 ? (vc.svf.bp + 0.25f * vc.svf.hp) * std::min(1.0f, t * 700.0f) : vc.svf.bp;  // MODAL: the head, then the wires under it
      if (vx == 2 && m == 2) body = osc(vc.ph1, f * 2.0f * (1.0f + std::exp(-t * 30.0f)));  // CONGA
      float brush = (vx == 1 && m == 3) ? std::min(1.0f, t * 40.0f) : 1.0f;
      y = (body * (1.0f - tone * 0.6f) * std::exp(-t / std::max(0.005f, dec * 0.6f)) + noise * snap * 1.2f * amp) * brush;
      break;
    }
    case 3: {  // RIM: CLICK WOOD CLAVE
      float hz = m == 2 ? 2500.0f * semis(pv(vx, tune_) + 2 * bend) : f;
      y = osc(vc.ph1, hz) * std::exp(-t / std::max(0.003f, dec * 0.3f));
      if (m == 1) y += 0.6f * osc(vc.ph2, hz * 2.3f) * std::exp(-t * 80.0f);
      y += (m == 0 ? snap : 0.2f) * vc.rng.bi() * std::exp(-t * 900.0f);
      break;
    }
    case 4: case 5: {  // HH C, HH O: METAL NOISE FM
      float metal = 0;
      if (m == 0) {
        static constexpr float r[6] = {1.0f, 1.342f, 1.2312f, 1.6532f, 1.9523f, 2.1523f};
        for (int k = 0; k < 6; ++k) { vc.mph[k] += 410.0f * r[k] * semis(pv(vx, tune_) + 2 * bend) / kSr; vc.mph[k] -= std::floor(vc.mph[k]); metal += vc.mph[k] < 0.5f ? 1.0f : -1.0f; }
        metal /= 6.0f;
      } else if (m == 1) metal = vc.rng.bi();
      else { float mm = osc(vc.ph2, f * 1.41f); vc.ph1 += f * (1.0f + mm * 2.0f) / kSr; vc.ph1 -= std::floor(vc.ph1); metal = std::sin(kTwoPi * vc.ph1); }
      vc.svf.set(lerp(6000.0f, 11000.0f, tone), 1.2f);
      vc.svf.tick(metal);
      y = vc.svf.hp * amp * (1.0f + snap * std::exp(-t * 300.0f));
      break;
    }
    case 6: {  // CLAP: BURST ROOM SNAP
      float env = 0;
      if (m == 2) env = std::exp(-t * 60.0f);
      else {
        for (int k = 0; k < 3; ++k) { float tk = t - 0.011f * static_cast<float>(k); if (tk >= 0) env = std::max(env, std::exp(-tk * 180.0f)); }
        env = std::max(env, (t > 0.022f ? std::exp(-(t - 0.022f) / std::max(0.01f, dec * (m == 1 ? 1.6f : 0.5f))) * 0.7f : 0.0f));
      }
      vc.svf.set(f * (0.8f + tone), 1.6f);
      vc.svf.tick(vc.rng.bi());
      y = vc.svf.bp * env * 2.0f;
      break;
    }
    default: {  // PERC: ZAP COWBEL BELL GLITCH
      if (m == 0) y = osc(vc.ph1, f * (1.0f + 6.0f * std::exp(-t * (30.0f + 100.0f * snap)))) * amp;
      else if (m == 1) { vc.svf.set(800.0f + tone * 1200.0f, 2.0f); float sq = (osc(vc.ph1, 540.0f * semis(pv(vx, tune_) + 2 * bend)) > 0 ? 1.0f : -1.0f) + (osc(vc.ph2, 800.0f * semis(pv(vx, tune_) + 2 * bend)) > 0 ? 1.0f : -1.0f); vc.svf.tick(sq * 0.5f); y = vc.svf.bp * amp * 2.0f; }
      else if (m == 2) { float mm = osc(vc.ph2, f * 3.5f) * (2.0f + tone * 4.0f) * amp; vc.ph1 += f * (1.0f + mm) / kSr; vc.ph1 -= std::floor(vc.ph1); y = std::sin(kTwoPi * vc.ph1) * amp; }
      else { if (vc.t % (16 + static_cast<int>(tone * 400.0f)) == 0) vc.held = vc.rng.bi(); y = vc.held * amp; }
      break;
    }
  }
  if (kind == Held::Stir && holding) {  // the brush circles: wire noise that swells round each turn, louder the harder it's pushed
    vc.swirl += roll_hz(touch[kTime]) * 0.16f / kSr; vc.swirl -= std::floor(vc.swirl);
    vc.gap += (1.0f - vc.gap) * 0.0002f;
    if (vx != 1) { vc.svf.set(3000.0f, 0.8f); vc.svf.tick(vc.rng.bi()); }  // drums without wires of their own
    y += vc.svf.bp * touch[kHold] * vc.gap * (0.35f + 0.9f * lean) * (0.55f + 0.45f * std::sin(kTwoPi * vc.swirl));
  }
  if (vc.grab > 0.001f) {  // a hand on it takes the top off as well as the ring
    vc.dull.set_hz(lerp(16000.0f, vx >= 4 ? 5200.0f : 1400.0f, clampf(vc.grab * 1.2f, 0, 1)));
    y = lerp(y, vc.dull.lp(y), clampf(vc.grab * 1.2f, 0, 1));
    wide *= 1.0f - clampf(vc.grab, 0, 1);
  } else vc.dull.z = y;
  if (kind != Held::Stir) { y *= strokes; wide *= strokes; }
  ++vc.t;
  const bool working = holding && kind != Held::Damp && kind != Held::Bend && touch[kHold] > 0;  // a roll isn't over while it's rolling
  if (smp) {  // starting again never clicks: the difference dies away in 3 ms
    if (round) { vc.seam_m = vc.was_m - y; vc.seam_s = vc.was_s - wide; }
    y += vc.seam_m; wide += vc.seam_s;
    vc.was_m = y; vc.was_s = wide;
    vc.seam_m *= 0.98f; vc.seam_s *= 0.98f;
  }
  const float gain = vc.vel * params::db_to_gain(pv(vx, level_));
  if (smp) {
    if (!working && (over || (t > 0.05f && amp < 0.0005f)) && std::fabs(vc.was_m) + std::fabs(vc.was_s) < 1e-4f) { vc.on = false; vc.was_m = vc.was_s = 0; }
    *side = wide * gain;
  } else if (m == params::kStrikeVoices[vx].count) {
    vc.was_s = std::fabs(y) < 1e-4f ? vc.was_s + 1 : 0;  // how long it's been quiet
    if (!working && !vc.down && vc.was_s > 0.25f * kSr) { vc.on = false; vc.was_s = 0; }
    if (!vc.down && vc.t > static_cast<int>(20 * kSr)) vc.on = false;
  } else {
    if (!working && t > 0.05f && amp < 0.0005f && vx != 0 && vx != 6) vc.on = false;
    if (!working && t > 6.0f) vc.on = false;
  }
  return vc.apx.process(y * gain);
}

void Strike::process(float* l, float* r, int n, const Ctx& c) {
  for (int vx = 0; vx < 8; ++vx) {
    auto& vc = voices_[vx];
    auto* player = players_[static_cast<size_t>(vx)].get();
    if (!player || !vc.on || model_of(vx) != params::kStrikeVoices[vx].count) continue;
    const float strength = vc.vel * (vc.gap > 0 ? vc.stroke : 1.0f), hard = touch[kHit] * (vc.vel - 0.7f) + 0.7f * vc.accent;
    if (vc.again) { player->strike(clampf(strength, 0, 1)); vc.again = false; }
    DrumNow now;
    now.tune = semis(pv(vx, tune_) + 2 * bend) * std::exp2(vc.apx.pitch_cents() / 1200.0f);
    now.decay = pv(vx, decay_) * 0.001f * (1.0f + hard * 0.6f);
    now.tone = clampf(pv(vx, tone_) + hard * 60.0f, 0, 100);
    now.snap = clampf(pv(vx, snap_) * (1.0f + hard * 1.4f), 0, 100);
    now.press = vc.down ? vc.press : 0; now.held = vc.down; now.bpm = c.bpm;
    player->render(made_[static_cast<size_t>(vx)].data(), std::min(n, kBlock), now);
  }
  const float drive = 1.0f + pct(drive_) * 4.0f, kit = params::db_to_gain(v(kit_)), comp = pct(comp_);
  for (int vx = 0; vx < 8; ++vx) if (voices_[vx].on || eqs_[static_cast<size_t>(vx)].busy()) eqs_[static_cast<size_t>(vx)].aim(eq_set([&](int i) { return pv(vx, i); }));
  for (int s = 0; s < n; ++s) {
    at_ = std::min(s, kBlock - 1);
    float y = 0, mine = 0, wide = 0, more = 0;
    for (int vx = 0; vx < 8; ++vx) {
      float x = 0, side = 0;
      if (auto& eq = eqs_[static_cast<size_t>(vx)]; eq.busy()) { eq.step(); x = eq.tick(voices_[vx].on ? voice_sample(vx, voices_[vx], &side) : 0.0f, 0); side = eq.tick(side, 1); }
      else if (voices_[vx].on) x = voice_sample(vx, voices_[vx], &side);
      const float up = 1.0f + 0.66f * voices_[vx].accent;  // 2.5 dB at 50
      y += x; more += x * (up - 1.0f); wide += side * up;
      if (vx == sel_) mine = x;
    }
    scope_.add(mine);  // the drum whose EQ I'm looking at
    const float dry = y;
    y = softclip(y * drive) / std::sqrt(drive);
    more *= std::fabs(dry) > 1e-5f ? y / dry : std::sqrt(drive);
    float e = comp_env_.tick(y);
    float g = e > 0.25f ? 1.0f / (1.0f + comp * 3.0f * (e - 0.25f)) : 1.0f;
    y = (y + more) * g * kit;
    wide *= g * kit;  // only samples have any
    l[s] += y + wide; r[s] += y - wide;
  }
}

void Strike::touch_curve(float* tap, float* hold, int n, float seconds) const {
  const int m = model_of(sel_);
  const Held kind = held_kind(sel_, m);
  const float dec = pv(sel_, decay_) * 0.001f, after = hold_after_ms(touch[kTail]) * 0.001f, dt = seconds / static_cast<float>(n);
  float et = 0, gap = 0, next = after, stroke = 1;
  for (int k = 0; k < n; ++k) {
    const float t = static_cast<float>(k) * dt;
    tap[k] = std::exp(-t / dec);
    if (t < after) { et = t; hold[k] = tap[k]; continue; }
    if (kind == Held::Damp || kind == Held::Bend) {
      const float g = touch[kHold] * 0.75f;
      et += dt * lerp(1.0f, std::max(1.0f, dec / (kind == Held::Bend ? 0.06f : 0.022f)), g * g);
      hold[k] = std::exp(-et / dec);
    } else if (kind == Held::Freeze) { et += dt * lerp(1.0f, 0.02f, touch[kHold]); hold[k] = std::exp(-et / dec); }
    else if (kind == Held::Stir) hold[k] = std::max(tap[k], touch[kHold] * 0.4f * (0.6f + 0.4f * std::sin(t * roll_hz(touch[kTime]))));
    else {
      et += dt;
      if (touch[kHold] > 0 && t >= next) {
        const float hz = roll_hz(touch[kTime]);
        if (kind == Held::Bounce) { stroke = gap == 0 ? 0.7f : stroke * 0.86f; gap = gap == 0 ? 2.2f / hz : std::max(0.03f, gap * 0.84f); }
        else { stroke = gap == 0 ? 0.55f + 0.3f * touch[kHold] : stroke * 0.98f; gap = 1.0f / hz; }
        next += gap; et = 0;
      }
      hold[k] = (gap > 0 ? stroke : 1.0f) * std::exp(-et / std::min(dec, 0.12f));
    }
  }
}
float Strike::touch_live(float* press) const {
  const auto& vc = voices_[static_cast<size_t>(sel_)];
  *press = vc.p;
  return vc.down ? vc.down_t : -1.0f;
}

void Strike::visual(Visual& v) const {
  v.kind = Visual::Kind::Voices;
  v.sel = sel_;
  v.na = 8;
  for (int k = 0; k < 8; ++k) v.a[static_cast<size_t>(k)] = voices_[k].on ? 1.0f : 0.2f;
  v.b[0] = pv(sel_, apx_) / 100.0f;
  v.nb = 1;
  if (sampled(sel_)) {  // its shape, and where it's playing
    const auto& s = *sample_of(sel_);
    for (size_t i = 0; i < v.wave.size(); ++i) {
      const size_t a = i * s.frames() / v.wave.size(), b = std::max(a + 1, (i + 1) * s.frames() / v.wave.size()), hop = std::max<size_t>(1, (b - a) / 32);
      float pk = 0;
      for (size_t k = a; k < b && k < s.frames(); k += hop) pk = std::max(pk, std::max(std::fabs(s.l[k]), std::fabs(s.r[k])));
      v.wave[i] = pk;
    }
    const auto& vc = voices_[static_cast<size_t>(sel_)];
    v.mark[0] = vc.on ? static_cast<float>(std::min(1.0, vc.at / static_cast<double>(s.frames()))) : -1.0f;
    v.nmark = 1;
    const auto at = s.path.rfind('/');
    v.effect = at == std::string::npos ? s.path : s.path.substr(at + 1);
    if (v.effect.empty()) v.effect = "RECORDED";
    if (const auto dot = v.effect.rfind('.'); dot != std::string::npos && dot > 0) v.effect.resize(dot);
  }
}

/* ---------------------------------------------------------------- shared synth voice helpers */

namespace {
struct TableBank {
  static constexpr int kTables = 10, kFrames = 32, kLen = 512;
  std::vector<float> data;  // [table][frame][sample]
  TableBank() : data(static_cast<size_t>(kTables * kFrames * kLen)) {
    Rng rng(42);
    for (int t = 0; t < kTables; ++t)
      for (int f = 0; f < kFrames; ++f) {
        float m = static_cast<float>(f) / (kFrames - 1);
        std::array<float, 40> amp{};
        std::array<float, 40> ph{};
        for (int h = 1; h <= 40; ++h) {
          auto hf = static_cast<float>(h);
          float a = 0;
          switch (t) {
            case 0: a = std::pow(hf, -lerp(1.6f, 0.9f, m)) * (h % 2 ? 1.0f : 0.4f); break;                 // GLASS
            case 1: { float f1 = lerp(700, 300, m) / 110, f2 = lerp(1200, 2300, m) / 110;                   // VOCAL a -> i
                      a = std::exp(-(hf - f1) * (hf - f1) / 8.0f) + 0.6f * std::exp(-(hf - f2) * (hf - f2) / 12.0f) + 0.1f / hf; break; }
            case 2: { float w = lerp(0.5f, 0.05f, m); a = std::sin(kPi * hf * w) / hf; break; }            // PULSE
            case 3: { float fc = lerp(2, 24, m); a = std::exp(-(hf - fc) * (hf - fc) / 6.0f) + 0.2f / hf; break; }  // FORMNT
            case 4: a = (h == 1 || h == 3 || h == 5 || h == 9 || h == 14) ? std::pow(hf, -0.4f) * lerp(1, 0.6f, m) : 0.02f * m; break;  // BELL
            case 5: a = rng.uni() * m / std::sqrt(hf) + (h == 1 ? 0.5f : 0.0f); break;                     // METAL
            case 6: { static constexpr int bars[6] = {1, 2, 3, 4, 6, 8}; for (int b2 : bars) if (h == b2) a = 0.6f + 0.4f * std::sin(m * 6 + hf); break; }  // ORGAN
            case 7: a = rng.uni() / hf * 2.0f; ph[static_cast<size_t>(h - 1)] = rng.uni(); break;           // NOISE
            case 8: a = (h % 2 ? 1.0f : lerp(1.0f, 0.0f, m)) / hf; break;                                   // USER: saw -> square
            default: a = 1.0f / hf; break;                                                                   // SAW
          }
          amp[static_cast<size_t>(h - 1)] = a;
        }
        float peak = 1e-6f;
        float* out = &data[static_cast<size_t>((t * kFrames + f) * kLen)];
        for (int s = 0; s < kLen; ++s) {
          float x = 0;
          for (int h = 1; h <= 40; ++h) x += amp[static_cast<size_t>(h - 1)] * std::sin(kTwoPi * (static_cast<float>(h * s) / kLen + ph[static_cast<size_t>(h - 1)]));
          out[s] = x;
          peak = std::max(peak, std::fabs(x));
        }
        for (int s = 0; s < kLen; ++s) out[s] /= peak;
      }
  }
  float read(int table, float pos, float phase) const {
    float fp = clampf(pos, 0.0f, 1.0f) * (kFrames - 1);
    int f0 = static_cast<int>(fp);
    int f1 = std::min(f0 + 1, kFrames - 1);
    float ff = fp - static_cast<float>(f0);
    float sp = (phase - std::floor(phase)) * kLen;
    int s0 = static_cast<int>(sp) & (kLen - 1), s1 = (s0 + 1) & (kLen - 1);
    float sf = sp - std::floor(sp);
    const float* a = &data[static_cast<size_t>((table * kFrames + f0) * kLen)];
    const float* b = &data[static_cast<size_t>((table * kFrames + f1) * kLen)];
    return lerp(lerp(a[s0], a[s1], sf), lerp(b[s0], b[s1], sf), ff);
  }
};
TableBank& the_bank() { static TableBank b; return b; }
const TableBank& bank() { return the_bank(); }

// Wavetable and swarm table names map onto the bank's tables.
int table_index(std::string_view name) {
  static constexpr const char* names[] = {"GLASS", "VOCAL", "PULSE", "FORMNT", "BELL", "METAL", "ORGAN", "NOISE", "USER", "SAW"};
  for (int i = 0; i < 10; ++i) if (name == names[i]) return i;
  return 0;
}

// Animations move table positions over time: returns an offset in -0.5..0.5.
// Where RANDOM and CHAOS go at the start of a cycle. CHAOS is the logistic map: each place decides
// the next, so it wanders in patterns that almost repeat.
constexpr int kChaos = 11;
float next_place(int mode, float held, Rng& rng) {
  if (mode != kChaos) return rng.uni();
  const float x = clampf(held, 0.03f, 0.97f);
  return 3.9f * x * (1 - x);
}
float animate(int mode, float phase, float note_age_beats, float held, float& state, float drift) {
  float p = phase - std::floor(phase);
  switch (mode) {
    case 0: return p - 0.5f;                                            // SCAN
    case 1: return (p < 0.5f ? p * 2 : 2 - p * 2) - 0.5f;               // BOUNCE
    case 2: state += (std::floor(p * 4) / 4 - 0.375f - state) * 0.01f; return state;  // STEP: in 2 ms, so a step doesn't click
    case 3: return 0.42f * drift;                                        // DRIFT
    case 4: return 0.5f * std::sin(kTwoPi * p) * std::min(1.0f, note_age_beats / 4);  // SPIRAL
    case 5: state += (held - 0.5f - state) * 0.01f; return state;       // RANDOM (held per cycle)
    case 6: return 0.15f * std::sin(kTwoPi * p * 4);                     // WOBBLE
    case 7: return std::min(1.0f, note_age_beats / 2) - 0.5f;            // SWEEP
    case 8: return std::min(0.5f, note_age_beats / 8);                   // RISE
    case 9: return -std::min(0.5f, note_age_beats / 8);                  // FALL
    case 10: state += ((p < 0.5f ? 0.4f : -0.4f) - state) * 0.01f; return state;  // PULSE
    default: state += (clampf(held, 0, 1) - 0.5f - state) * 0.0008f; return state;  // CHAOS: a new place each cycle, and a glide to it
  }
}
}  // namespace

std::vector<float> make_user_table(const std::vector<std::vector<float>>& frames) {
  constexpr int kLen = TableBank::kLen, kFrames = TableBank::kFrames, kHarmonics = 64;
  if (frames.empty()) return {};
  std::vector<std::vector<float>> clean;
  for (const auto& f : frames) {
    const size_t n = f.size();
    std::vector<float> out(static_cast<size_t>(kLen), 0.0f);
    std::vector<double> cs(n), sn(n);  // one turn, so harmonic h is every h-th entry
    for (size_t i = 0; i < n; ++i) { const double a = 2 * 3.14159265358979 * static_cast<double>(i) / static_cast<double>(n); cs[i] = std::cos(a); sn[i] = std::sin(a); }
    for (int h = 1; h <= std::min(kHarmonics, static_cast<int>(n / 2) - 1); ++h) {
      double a = 0, b = 0;
      for (size_t i = 0; i < n; ++i) { const size_t k = i * static_cast<size_t>(h) % n; a += static_cast<double>(f[i]) * cs[k]; b += static_cast<double>(f[i]) * sn[k]; }
      const float af = static_cast<float>(2 * a / static_cast<double>(n)), bf = static_cast<float>(2 * b / static_cast<double>(n));
      if (std::fabs(af) + std::fabs(bf) < 1e-6f) continue;
      for (int s = 0; s < kLen; ++s) { const float x = kTwoPi * static_cast<float>(h * s % kLen) / kLen; out[static_cast<size_t>(s)] += af * std::cos(x) + bf * std::sin(x); }
    }
    clean.push_back(std::move(out));
  }
  float peak = 1e-6f;
  for (const auto& f : clean) for (float x : f) peak = std::max(peak, std::fabs(x));
  std::vector<float> table;
  for (int k = 0; k < kFrames; ++k) {
    const float at = static_cast<float>(k) / (kFrames - 1) * static_cast<float>(clean.size() - 1);
    const auto a = static_cast<size_t>(at), b = std::min(a + 1, clean.size() - 1);
    for (int s = 0; s < kLen; ++s) table.push_back(lerp(clean[a][static_cast<size_t>(s)], clean[b][static_cast<size_t>(s)], at - static_cast<float>(a)) / peak);
  }
  return table;
}
void set_user_table(const std::vector<float>& table) {
  auto& b = the_bank();
  constexpr size_t kSize = static_cast<size_t>(TableBank::kFrames * TableBank::kLen), kAt = 8 * kSize;
  static const std::vector<float> own(b.data.begin() + static_cast<std::ptrdiff_t>(kAt), b.data.begin() + static_cast<std::ptrdiff_t>(kAt + kSize));
  const auto& from = table.size() == kSize ? table : own;
  std::copy(from.begin(), from.end(), b.data.begin() + static_cast<std::ptrdiff_t>(kAt));
}

/* ---------------------------------------------------------------- TOUCH */

std::string Device::touch_label(int i) const {
  static constexpr const char* kLabels[] = {"INTO", "HOLD", "TIME", "HIT", "PRESS", "TAIL"};
  if (id() == "strike" && i == kTime) return "RATE";
  if (id() == "strike" && i == kTail) return "AFTER";
  return kLabels[i];
}
std::string Device::touch_text(int i) const {
  const float x = touch_get(i);
  const bool drum = id() == "strike";
  char b[16];
  if (i == kInto) return drum ? kDrumIntoNames[pick(x, kDrumIntoCount)] : kIntoNames[pick(x, kIntoCount)];
  if (i == kTime) { const float v = drum ? roll_hz(x) : hold_seconds(x); std::snprintf(b, sizeof b, drum ? "%.0f/S" : v < 1 ? "%.2fS" : "%.1fS", static_cast<double>(v)); return b; }
  if (i == kTail && drum) { std::snprintf(b, sizeof b, "%.0fMS", static_cast<double>(hold_after_ms(x))); return b; }
  return std::to_string(static_cast<int>(std::lround(x * 100)));
}
void Device::envelope_visual(Visual& v) const {
  Shape s;
  if (!envelope(&s)) return;
  v.kind = Visual::Kind::Envelope;
  v.na = 64;
  v.mark[1] = env_curve(s.kind, s.a, s.d, s.s, s.r, s.curve, v.a.data(), 64, &v.mark[0]);
  v.mark[2] = s.now;
  v.nmark = 3;
  static constexpr const char* kSays[] = {"STAYS WHILE IT'S HELD", "FULL WHILE IT'S HELD", "RISES SLOWLY AT FIRST", "GOES ROUND WHILE IT'S HELD", "DIES AWAY, HELD OR NOT", "A PUNCH, THEN GONE", "A STRIKE, THEN A RING", "A TAP PLAYS ALL OF IT"};
  v.effect = kSays[std::clamp(s.kind, 0, Env::kKinds - 1)];
}
void Device::touch_visual(Visual& v) const {
  v.kind = Visual::Kind::Touch;
  const bool drum = id() == "strike";
  const float secs = drum ? 0.9f : std::max(1.2f, hold_seconds(touch[kTime]) * 1.6f);
  v.na = v.nb = 64;
  touch_curve(v.b.data(), v.a.data(), 64, secs);
  float press = 0;
  const float live = touch_live(&press);
  v.mark[0] = live < 0 ? -1.0f : std::min(1.0f, live / secs);
  v.mark[1] = press;
  v.mark[2] = secs;
  v.nmark = 3;
  v.effect = touch_says();
}
std::string synth_says(const Device& d) {
  if (d.touch[kHold] <= 0.01f && d.touch[kPress] <= 0.01f) return "HOLDING ONLY SUSTAINS";
  return std::string(d.touch[kHold] > 0.01f ? "HOLD" : "PRESS") + (d.touch[kHold] > 0.01f && d.touch[kPress] > 0.01f ? " OR PRESS: " : ": ") + kIntoSays[pick(d.touch[kInto], kIntoCount)];
}
namespace {
// The shape of a note, for the picture: a tap let go at once, and one held.
void synth_curves(const TouchSet& t, float a_ms, float d_ms, float sus, float r_ms, int kind, float* tap, float* hold, int n, float seconds) {
  const float s = sus * under(t), dt = seconds / static_cast<float>(n);
  Hand h; h.held = 0.1f;
  const float rel = h.release_ms(r_ms, t) * 0.001f;
  auto env = [&](float x) { return env_at(kind, x, a_ms, d_ms, s, r_ms); };
  for (int k = 0; k < n; ++k) {
    const float x = static_cast<float>(k) * dt, e = env(x);
    const int into = pick(t[kInto], kIntoCount);
    const float b = t[kHold] * Hand::grown(x, t);
    hold[k] = (e + 0.8f * (1 - e) * b) * (into == kIntoSwell ? 1.0f - 0.85f * t[kHold] * (1.0f - b) : 1.0f);
    if (into == kIntoVibrato) hold[k] *= 1.0f - 0.15f * b * (1.0f + std::sin(x * 34.0f));
    tap[k] = x < 0.1f || Env::rings(kind) ? e : env(0.1f) * std::exp(-(x - 0.1f) / std::max(0.01f, rel));
  }
}
template <class V> float newest_held(const V& voices, float* press) {
  float best = -1;
  for (const auto& vc : voices) if (vc.on && (best < 0 || vc.hand.held < best)) { best = vc.hand.held; *press = vc.hand.press; }
  return best;
}
}  // namespace

/* ---------------------------------------------------------------- LATTICE */

Lattice::Lattice() : Device(*params::find("lattice")) {
  model_ = P("MODEL"); timbre_ = P("TIMBRE"); color_ = P("COLOR"); morph_ = P("MORPH"); attack_ = P("ATTACK"); decay_ = P("DECAY");
  release_ = P("RELEASE"); apx_ = P("APX"); tuning_ = P("TUNING"); root_ = P("ROOT"); drift_ = P("DRIFT"); detune_ = P("DETUNE");
  sustain_ = P("SUSTAIN"); glide_ = P("GLIDE"); voices_n_ = P("VOICES"); velocity_ = P("VELOCITY"); level_ = P("LEVEL"); envelope_ = P("ENVELOPE");
  touch = {pick_at(kIntoPad, kIntoCount), 0.65f, 0.5f, 0.6f, 0.7f, 0.85f};
  for (auto& vc : voices_) { vc.apx.init(); vc.ks.init(4096); }
}

// KEYS and PLUCK die away by nature, so SUSTAIN only holds them up once it's turned above
// where it starts; FM and SOFT take it as it is.
float Lattice::sustain_of(int model) const {
  const float s = pct(sustain_);
  return model == 2 || model == 3 ? std::max(0.0f, (s - 0.6f) / 0.4f) : s;
}

void Lattice::note_on(int degree, float vel) {
  int maxv = std::clamp(static_cast<int>(v(voices_n_)), 1, 8);
  auto& vc = free_voice(voices_, static_cast<size_t>(maxv), next_);
  float hz = dsp::tuning(vi(tuning_)).hz(degree, 48.0f + static_cast<float>(vi(root_)));
  vc.from_hz = vc.on ? vc.hz : hz;
  vc.target_hz = hz; vc.hz = v(glide_) > 0.5f ? vc.from_hz : hz;
  vc.degree = degree; vc.on = true; vc.vel = lerp(1.0f, vel, pct(velocity_)); vc.hit = vel;
  int m = vi(model_);
  float sus = sustain_of(m) * under(touch);  // TOUCH: going INTO a pad, it starts as a pluck
  vc.press = 0; vc.hand.on();
  vc.env.set(v(attack_), v(decay_), sus, v(release_), vi(envelope_));
  vc.env.gate(true);
  vc.apx.amount = clampf(v(apx_) + vc.press * 100.0f, 0, 100);
  vc.apx.on_note(degree, 2, hold_);
  if (m == 3) {  // PLUCK: fill the string with filtered noise
    float len = kSr / std::max(20.0f, hz);
    vc.ks.clear();
    OnePole lp; lp.set_hz(lerp(800.0f, 12000.0f, clampf(pct(color_) + touch[kHit] * (vel - 0.65f), 0, 1)));
    for (int k = 0; k < static_cast<int>(len) + 2; ++k) vc.ks.push(lp.lp(vc.rng.bi()));
  }
}

void Lattice::note_off(int degree) {
  if (hold_) return;
  for (auto& vc : voices_) if (vc.on && vc.degree == degree) let_go(vc);
}
void Lattice::let_go(Voice& vc) {
  if (touched(touch)) {
    vc.env.r = coef_ms(vc.hand.release_ms(v(release_), touch));
    vc.hand.off(vc.env, vc.now);
  }
  vc.env.gate(false);
  vc.on = false;
}
void Lattice::all_off() { for (auto& vc : voices_) { if (vc.on) let_go(vc); vc.env.stop(); } }
void Lattice::pressure(int degree, float p) { for (auto& vc : voices_) if (vc.on && vc.degree == degree) vc.press = p; }

void Lattice::action(int i, bool down, float p) {
  if (!down) { if (i == 3) note_off(0); return; }
  if (i == 0) set(model_, static_cast<float>((vi(model_) + 1) % 4) / 3.0f);
  if (i == 1) { int c = spec_.params[tuning_].count; set(tuning_, static_cast<float>((vi(tuning_) + 1) % c) / static_cast<float>(c - 1)); }
  if (i == 2) { hold_ = !hold_; if (!hold_) all_off(); }
  if (i == 3) note_on(0, 0.6f + 0.4f * p);
}

void Lattice::process(float* l, float* r, int n, const Ctx&) {
  const int m = vi(model_), kind = vi(envelope_);
  const float timbre = v(timbre_), base_color = pct(color_), morph = pct(morph_), drift = pct(drift_), det = pct(detune_) * 30.0f;
  const float gain = params::db_to_gain(v(level_)) * 0.35f;
  const float gc = coef_ms(v(glide_) * 10.0f);
  for (auto& vc : voices_) vc.wheel = bend_ratio(vi(tuning_), vc.degree, bend);  // the pitch wheel
  for (auto& vc : voices_) {
    if (!vc.env.active()) continue;
    vc.hand.begin(touch, vc.on, vc.hit, vc.press, n);
    vc.apx.amount = clampf(v(apx_) + vc.hand.apx, 0, 100);  // live: pressing harder pushes further while it sounds
    const float color = clampf(base_color + vc.hand.bright, 0, 1);
    vc.filt.set(lerp(400.0f, 14000.0f, color * color), 0.7f);
    for (int s = 0; s < n; ++s) {
      vc.hz = vc.target_hz + (vc.hz - vc.target_hz) * gc;
      float cents = vc.apx.pitch_cents() + vc.drift.tick(vc.rng) * 25.0f * drift + vc.hand.cents;
      float hz = vc.hz * vc.wheel * std::exp2(cents / 1200.0f);
      const float pluck = vc.env.tick();
      float e = vc.hand.next(pluck, vc.on, touch);
      vc.now = e;
      float y = 0;
      switch (m) {
        case 0: {  // FM: ratio TIMBRE, index from COLOR, MORPH feeds back
          vc.p2 += hz * timbre / kSr; vc.p2 -= std::floor(vc.p2);
          // It hears itself before COLOR, never after: scaled by the index as well, a bright sound fed back
          // so much that it stopped being a note and became noise. The last two together keep it steady.
          const float self = std::sin(kTwoPi * vc.p2 + (vc.fb + vc.fb2) * 0.5f * morph * 1.3f);
          vc.fb2 = vc.fb; vc.fb = self;
          const float modv = self * color * 6.0f * (0.3f + 0.7f * pluck);
          vc.p1 += hz / kSr; vc.p1 -= std::floor(vc.p1);
          y = std::sin(kTwoPi * vc.p1 + modv);
          break;
        }
        case 1: {  // SOFT: detuned triangles through a gentle lowpass
          vc.p1 += hz / kSr; vc.p1 -= std::floor(vc.p1);
          vc.p2 += hz * std::exp2((det + morph * 15.0f) / 1200.0f) / kSr; vc.p2 -= std::floor(vc.p2);
          float t1 = 4.0f * std::fabs(vc.p1 - 0.5f) - 1.0f, t2 = 4.0f * std::fabs(vc.p2 - 0.5f) - 1.0f;
          vc.filt.tick((t1 + t2) * 0.5f);
          y = vc.filt.lp;
          break;
        }
        case 2: {  // KEYS: tine FM, a quick bright attack that settles into a bell
          vc.p2 += hz * 14.0f * timbre / 2.0f / kSr; vc.p2 -= std::floor(vc.p2);
          vc.p3 += hz / kSr; vc.p3 -= std::floor(vc.p3);
          float tine = std::sin(kTwoPi * vc.p2) * (0.2f + color * 3.0f) * pluck * pluck;
          vc.p1 += hz / kSr; vc.p1 -= std::floor(vc.p1);
          y = std::sin(kTwoPi * vc.p1 + tine) * 0.8f + std::sin(kTwoPi * vc.p3 * 2.0f) * 0.15f * morph;
          break;
        }
        default: {  // PLUCK: Karplus-Strong
          float len = kSr / std::max(20.0f, hz);
          float a = vc.ks.read(len), b = vc.ks.read(len + 1.0f);
          float damp = lerp(0.35f, 0.5f, color);
          float fb = (a * (1 - damp) + b * damp) * (0.990f + 0.0099f * std::min(1.0f, v(decay_) / 4000.0f));
          if (vc.on && vc.hand.along > 0) fb += (a - fb) * 0.9f * vc.hand.along;  // still held: the string is kept ringing
          vc.ks.push(fb);
          y = a;
          if (vc.env.st == Env::Release) y *= vc.hand.from < 1 ? vc.hand.gone : vc.env.v * 4.0f;
          if (kind == Env::Adsr) { e = 1.0f; vc.now = std::max(0.25f, vc.now); }  // the string dies away by itself; any other kind shapes it too
          if (std::fabs(a) < 1e-5f && vc.env.st != Env::Attack && vc.hand.along * vc.hand.gone < 1e-3f && !(vc.on && touched(touch))) vc.env = Env{};
          break;
        }
      }
      y = vc.apx.process(vc.hand.shape(y * e) * vc.hand.gain * vc.vel * gain);
      float pl = 0, pr = 0;
      if (vc.hand.layered()) vc.hand.layer(hz, color, pl, pr);
      const float pg = 0.42f * vc.vel * gain;
      l[s] += y + pl * pg; r[s] += y + pr * pg;
    }
  }
}
bool Lattice::envelope(Shape* s) const {
  *s = {vi(envelope_), v(attack_), v(decay_), sustain_of(vi(model_)), v(release_), 0, loudest(voices_)};
  return true;
}
void Lattice::touch_curve(float* tap, float* hold, int n, float seconds) const {
  synth_curves(touch, v(attack_), v(decay_), sustain_of(vi(model_)), v(release_), vi(envelope_), tap, hold, n, seconds);
}
float Lattice::touch_live(float* press) const { return newest_held(voices_, press); }

void Lattice::visual(Visual& v) const {
  v.kind = Visual::Kind::Tuning;
  const auto& t = dsp::tuning(vi(tuning_));
  v.na = std::min(t.size(), 64);
  for (int k = 0; k < v.na; ++k) v.a[static_cast<size_t>(k)] = (k == 0 ? 0.0f : t.cents[static_cast<size_t>(k - 1)]) / t.period();
  v.nb = 0;
  for (const auto& vc : voices_)
    if (vc.on && v.nb < 64) {
      int n = t.size(), d = ((vc.degree % n) + n) % n;
      v.b[static_cast<size_t>(v.nb++)] = static_cast<float>(d);
    }
}

/* ---------------------------------------------------------------- WAVETABLE */

Wavetable::Wavetable() : Device(*params::find("wavetable")) {
  table_a_ = P("TABLE A"); pos_a_ = P("POS A"); table_b_ = P("TABLE B"); pos_b_ = P("POS B"); blend_ = P("BLEND");
  animate_ = P("ANIMATE"); arate_ = P("A.RATE"); apx_ = P("APX"); tuning_ = P("TUNING"); root_ = P("ROOT"); detune_ = P("DETUNE");
  octave_ = P("OCTAVE"); attack_ = P("ATTACK"); decay_ = P("DECAY"); sustain_ = P("SUSTAIN"); release_ = P("RELEASE"); level_ = P("LEVEL"); envelope_ = P("ENVELOPE");
  bank();
  touch = {pick_at(kIntoBright, kIntoCount), 0.6f, 0.45f, 0.6f, 0.8f, 0.8f};
  for (auto& vc : voices_) vc.apx.init();
}

void Wavetable::note_on(int degree, float vel) {
  auto& vc = free_voice(voices_, voices_.size(), next_);
  vc.hz = dsp::tuning(vi(tuning_)).hz(degree, 48.0f + static_cast<float>(vi(root_)) + 12.0f * v(octave_));
  vc.degree = degree; vc.on = true; vc.vel = vel; vc.age = 0;
  vc.press = 0; vc.hand.on();
  vc.env.set(v(attack_), v(decay_), pct(sustain_) * under(touch), v(release_), vi(envelope_));
  vc.env.gate(true);
  vc.apx.amount = clampf(v(apx_) + vc.press * 100.0f, 0, 100);
  vc.apx.on_note(degree, 3, hold_);
}
void Wavetable::note_off(int degree) {
  if (hold_) return;
  for (auto& vc : voices_) if (vc.on && vc.degree == degree) let_go(vc);
}
void Wavetable::let_go(Voice& vc) {
  if (touched(touch)) {
    vc.env.r = coef_ms(vc.hand.release_ms(v(release_), touch));
    vc.hand.off(vc.env, vc.now);
  }
  vc.env.gate(false);
  vc.on = false;
}
void Wavetable::all_off() { for (auto& vc : voices_) { if (vc.on) let_go(vc); vc.env.stop(); } }
void Wavetable::pressure(int degree, float p) { for (auto& vc : voices_) if (vc.on && vc.degree == degree) vc.press = p; }
void Wavetable::action(int i, bool down, float p) {
  if (!down) { if (i == 3) note_off(0); return; }
  int tc = spec_.params[table_a_].count;
  if (i == 0) set(table_a_, static_cast<float>((vi(table_a_) + 1) % tc) / static_cast<float>(tc - 1));
  if (i == 1) { int c = spec_.params[tuning_].count; set(tuning_, static_cast<float>((vi(tuning_) + 1) % c) / static_cast<float>(c - 1)); }
  if (i == 2) { hold_ = !hold_; if (!hold_) all_off(); }
  if (i == 3) note_on(0, 0.6f + 0.4f * p);
}

void Wavetable::process(float* l, float* r, int n, const Ctx& c) {
  const auto& b = bank();
  const int ta = table_index(name_at(table_a_)), tb = table_index(name_at(table_b_));
  const float pa = pct(pos_a_), pb = pct(pos_b_), blend = pct(blend_), det = pct(detune_) * 25.0f;
  const int mode = vi(animate_);
  const float beats = params::div_beats(name_at(arate_));
  const float rate = 1.0f / std::max(0.01f, beats * c.samples_per_beat());
  for (auto& vc : voices_) vc.wheel = bend_ratio(vi(tuning_), vc.degree, bend);  // the pitch wheel
  const float gain = params::db_to_gain(v(level_)) * 0.3f;
  for (auto& vc : voices_) if (vc.env.active()) { vc.hand.begin(touch, vc.on, vc.vel, vc.press, n); vc.apx.amount = clampf(v(apx_) + vc.hand.apx, 0, 100); }
  for (int s = 0; s < n; ++s) {
    anim_phase_ += rate;
    if (anim_phase_ >= 1) { anim_phase_ -= 1; anim_held_ = next_place(mode, anim_held_, rng_); }
    const float wander = mode == 3 ? anim_drift_.tick(rng_) : 0.0f;
    for (auto& vc : voices_) {
      if (!vc.env.active()) continue;
      float age_beats = static_cast<float>(vc.age++) / c.samples_per_beat();
      float off = animate(mode, anim_phase_, age_beats, anim_held_, anim_state_, wander);
      off += vc.hand.bright * 0.6f;  // harder, or pressed: further into the table
      vc.pa = clampf(pa + off, 0, 1); vc.pb = clampf(pb - off * 0.5f, 0, 1);
      float hz = vc.hz * vc.wheel * std::exp2((vc.apx.pitch_cents() + vc.hand.cents) / 1200.0f);
      vc.p1 += hz / kSr; vc.p2 += hz * std::exp2(det / 1200.0f) / kSr;
      vc.p1 -= std::floor(vc.p1); vc.p2 -= std::floor(vc.p2);
      float y = lerp(b.read(ta, vc.pa, vc.p1), b.read(tb, vc.pb, vc.p2), blend);
      vc.now = vc.hand.next(vc.env.tick(), vc.on, touch);
      y = vc.apx.process(vc.hand.shape(y * vc.now) * vc.hand.gain * vc.vel * gain);
      float pl = 0, pr = 0;
      if (vc.hand.layered()) {
        vc.hand.layer(vc.hand.into == kIntoPad ? hz * 0.5f : hz, 0.2f, pl, pr);
        if (vc.hand.into == kIntoPad) {  // both tables again, spread to the sides, over a warm body
          vc.p3 += hz * 0.9947f / kSr; vc.p3 -= std::floor(vc.p3);
          vc.p4 += hz * 1.0053f / kSr; vc.p4 -= std::floor(vc.p4);
          const float g = vc.hand.along * vc.hand.gone;
          pl = pl * 0.35f + b.read(ta, vc.pa * 0.6f, vc.p3) * g; pr = pr * 0.35f + b.read(tb, vc.pb * 0.6f, vc.p4) * g;
        }
      }
      const float pg = 0.55f * vc.vel * gain;
      l[s] += y + pl * pg; r[s] += y + pr * pg;
    }
  }
}
bool Wavetable::envelope(Shape* s) const {
  *s = {vi(envelope_), v(attack_), v(decay_), pct(sustain_), v(release_), 0, loudest(voices_)};
  return true;
}
void Wavetable::touch_curve(float* tap, float* hold, int n, float seconds) const { synth_curves(touch, v(attack_), v(decay_), pct(sustain_), v(release_), vi(envelope_), tap, hold, n, seconds); }
float Wavetable::touch_live(float* press) const { return newest_held(voices_, press); }

void Wavetable::visual(Visual& v) const {
  v.kind = Visual::Kind::Table;
  const auto& b = bank();
  const int ta = table_index(name_at(table_a_)), tb = table_index(name_at(table_b_));
  float pa = pct(pos_a_), pb = pct(pos_b_);
  for (const auto& vc : voices_) if (vc.on) { pa = vc.pa; pb = vc.pb; break; }
  v.na = v.nb = 64;
  for (int k = 0; k < 64; ++k) {
    v.a[static_cast<size_t>(k)] = b.read(ta, pa, static_cast<float>(k) / 64);
    v.b[static_cast<size_t>(k)] = b.read(tb, pb, static_cast<float>(k) / 64);
  }
  v.nmark = 3; v.mark[0] = pa; v.mark[1] = pb; v.mark[2] = pct(blend_);
}

/* ---------------------------------------------------------------- SWARM */

Swarm::Swarm() : Device(*params::find("swarm")) {
  table_ = P("TABLE"); pos_ = P("POS"); animate_ = P("ANIMATE"); arate_ = P("A.RATE"); swarm_ = P("SWARM"); detune_ = P("DETUNE");
  noise_ = P("NOISE"); apx_ = P("APX"); tuning_ = P("TUNING"); root_ = P("ROOT"); octave_ = P("OCTAVE"); blend_ = P("BLEND");
  phase_m_ = P("PHASE M"); retrig_ = P("RETRIG"); attack_ = P("ATTACK"); decay_ = P("DECAY"); sustain_ = P("SUSTAIN"); release_ = P("RELEASE"); level_ = P("LEVEL"); envelope_ = P("ENVELOPE");
  bank();
  touch = {pick_at(kIntoPad, kIntoCount), 0.65f, 0.5f, 0.6f, 0.7f, 0.85f};
  for (auto& vc : voices_) { vc.apx.init(); for (auto& p : vc.ph) p = rng_.uni(); }
}

void Swarm::note_on(int degree, float vel) {
  auto& vc = free_voice(voices_, voices_.size(), next_);
  vc.hz = dsp::tuning(vi(tuning_)).hz(degree, 48.0f + static_cast<float>(vi(root_)) + 12.0f * v(octave_));
  vc.degree = degree; vc.on = true; vc.vel = vel; vc.age = 0;
  if (vi(retrig_) == 1) for (auto& p : vc.ph) p = 0;
  vc.press = 0; vc.hand.on();
  vc.env.set(std::max(v(attack_), 1.0f), v(decay_), pct(sustain_) * under(touch), v(release_), vi(envelope_));
  vc.env.gate(true);
  vc.apx.amount = clampf(v(apx_) + vc.press * 100.0f, 0, 100);
  vc.apx.on_note(degree, 4, hold_);
}
void Swarm::note_off(int degree) {
  if (hold_) return;
  for (auto& vc : voices_) if (vc.on && vc.degree == degree) let_go(vc);
}
void Swarm::let_go(Voice& vc) {
  if (touched(touch)) {
    vc.env.r = coef_ms(vc.hand.release_ms(v(release_), touch));
    vc.hand.off(vc.env, vc.now);
  }
  vc.env.gate(false);
  vc.on = false;
}
void Swarm::all_off() { for (auto& vc : voices_) { if (vc.on) let_go(vc); vc.env.stop(); } }
void Swarm::pressure(int degree, float p) { for (auto& vc : voices_) if (vc.on && vc.degree == degree) vc.press = p; }
void Swarm::action(int i, bool down, float p) {
  if (!down) { if (i == 3) note_off(0); return; }
  int tc = spec_.params[table_].count;
  if (i == 0) set(table_, static_cast<float>((vi(table_) + 1) % tc) / static_cast<float>(tc - 1));
  if (i == 1) { int c = spec_.params[tuning_].count; set(tuning_, static_cast<float>((vi(tuning_) + 1) % c) / static_cast<float>(c - 1)); }
  if (i == 2) { hold_ = !hold_; if (!hold_) all_off(); }
  if (i == 3) note_on(0, 0.6f + 0.4f * p);
}

void Swarm::process(float* l, float* r, int n, const Ctx& c) {
  const auto& b = bank();
  const int t = table_index(name_at(table_));
  const int count = std::clamp(static_cast<int>(v(swarm_)), 1, kCopies);
  const float spread = pct(detune_) * 50.0f, nz = pct(noise_), pm = pct(phase_m_), blend = pct(blend_), base_pos = pct(pos_);
  const int mode = vi(animate_);
  const float rate = 1.0f / std::max(0.01f, params::div_beats(name_at(arate_)) * c.samples_per_beat());
  const float gain = params::db_to_gain(v(level_)) * 0.3f;
  noise_lp_.set_hz(2500.0f);
  for (auto& vc : voices_) vc.wheel = bend_ratio(vi(tuning_), vc.degree, bend);  // the pitch wheel
  std::array<float, kCopies> ratio{};  // each copy's detune, worked out once per period
  for (int k = 0; k < count; ++k) {
    float off = count > 1 ? (static_cast<float>(k) / static_cast<float>(count - 1) - 0.5f) * 2.0f : 0.0f;
    ratio[static_cast<size_t>(k)] = std::exp2(off * spread / 1200.0f);
  }
  for (auto& vc : voices_) if (vc.env.active()) { vc.hand.begin(touch, vc.on, vc.vel, vc.press, n); vc.apx.amount = clampf(v(apx_) + vc.hand.apx, 0, 100); }
  for (int s = 0; s < n; ++s) {
    anim_phase_ += rate;
    if (anim_phase_ >= 1) { anim_phase_ -= 1; anim_held_ = next_place(mode, anim_held_, rng_); }
    const float wander = mode == 3 ? anim_drift_.tick(rng_) : 0.0f;
    for (auto& vc : voices_) {
      if (!vc.env.active()) continue;
      float pos = clampf(base_pos + vc.hand.bright * 0.6f + animate(mode, anim_phase_, static_cast<float>(vc.age++) / c.samples_per_beat(), anim_held_, anim_state_, wander), 0, 1);
      vc.pos = pos;
      float hz = vc.hz * vc.wheel * std::exp2((vc.apx.pitch_cents() + vc.hand.cents) / 1200.0f);
      float main = 0, swarm = 0, side = 0;
      const float inc = hz / kSr, push = vc.pushed * pm * 0.15f;
      for (int k = 0; k < count; ++k) {
        vc.ph[k] += inc * ratio[static_cast<size_t>(k)];
        vc.ph[k] -= std::floor(vc.ph[k]);
        float at = vc.ph[k] + push;  // PHASE M: the middle one leans on the others' phase
        float x = b.read(t, pos, at - std::floor(at));
        if (k == count / 2) main = x;
        swarm += x;
        side += k & 1 ? x : -x;
      }
      vc.pushed += (main - vc.pushed) * 0.2f;
      swarm /= std::sqrt(static_cast<float>(count));
      float grit = nz > 0 ? noise_lp_.lp(rng_.bi()) * nz * (0.5f + std::fabs(swarm)) : 0.0f;
      vc.now = vc.hand.next(vc.env.tick(), vc.on, touch);
      const bool pad = vc.hand.into == kIntoPad;
      const float bl = pad ? vc.hand.along : 0.0f;
      // INTO a pad: a tap is mostly the one oscillator in the middle; holding lets the swarm gather and spread
      float y = lerp(main, swarm, lerp(blend * (pad ? 1.0f - 0.8f * touch[kHold] : 1.0f), std::max(blend, 0.9f), bl)) + grit;
      const float amp = vc.now * vc.vel * gain;
      y = vc.apx.process(vc.hand.shape(y * vc.now) * vc.hand.gain * vc.vel * gain);
      float pl = 0, pr = 0;
      if (vc.hand.into == kIntoOctave && vc.hand.layered()) vc.hand.layer(hz, 0, pl, pr);
      const float pg = 0.4f * vc.vel * gain;
      side *= bl * 0.6f * amp / std::sqrt(static_cast<float>(count));
      l[s] += y + side + pl * pg; r[s] += y - side + pr * pg;
    }
  }
}
bool Swarm::envelope(Shape* s) const {
  *s = {vi(envelope_), v(attack_), v(decay_), pct(sustain_), v(release_), 0, loudest(voices_)};
  return true;
}
void Swarm::touch_curve(float* tap, float* hold, int n, float seconds) const { synth_curves(touch, v(attack_), v(decay_), pct(sustain_), v(release_), vi(envelope_), tap, hold, n, seconds); }
float Swarm::touch_live(float* press) const { return newest_held(voices_, press); }

void Swarm::visual(Visual& v) const {
  v.kind = Visual::Kind::Swarm;
  const auto& b = bank();
  const int t = table_index(name_at(table_));
  float pos = pct(pos_);
  for (const auto& vc : voices_) if (vc.on) { pos = vc.pos; break; }
  v.na = 64;
  for (int k = 0; k < 64; ++k) v.a[static_cast<size_t>(k)] = b.read(t, pos, static_cast<float>(k) / 64);
  v.sel = std::clamp(static_cast<int>(this->v(swarm_)), 1, kCopies);  // copies to draw
  v.mark[0] = pct(detune_); v.mark[1] = pct(noise_); v.nmark = 2;
}

}  // namespace magpie::dsp
