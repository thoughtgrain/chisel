// Source devices. See sources.cpp for what each does.
#pragma once
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <span>

#include "dsp/device.hpp"
#include "dsp/tuning.hpp"

namespace magpie::dsp {

// A recording buffer. calloc, not std::vector: for a big buffer the OS hands back
// zero pages that only become real memory as they're written, so starting a
// 6-minute LOOPER doesn't stop the audio to fill 127 MB with zeros, and shrink()
// gives back what a FREE loop didn't use without copying.
class AudioBuf {
 public:
  AudioBuf() = default;
  explicit AudioBuf(size_t n) : p_(static_cast<float*>(std::calloc(n ? n : 1, sizeof(float)))), n_(p_ ? n : 0) {}
  AudioBuf(AudioBuf&& o) noexcept : p_(o.p_), n_(o.n_) { o.p_ = nullptr; o.n_ = 0; }
  AudioBuf& operator=(AudioBuf&& o) noexcept { if (this != &o) { std::free(p_); p_ = o.p_; n_ = o.n_; o.p_ = nullptr; o.n_ = 0; } return *this; }
  AudioBuf(const AudioBuf&) = delete;
  AudioBuf& operator=(const AudioBuf&) = delete;
  ~AudioBuf() { std::free(p_); }
  float* data() { return p_; }
  size_t size() const { return n_; }
  std::span<float> span() { return {p_, n_}; }
  void shrink(size_t n) {
    if (n >= n_ || n == 0) return;
    if (auto* q = static_cast<float*>(std::realloc(p_, n * sizeof(float)))) { p_ = q; n_ = n; }
  }

 private:
  float* p_ = nullptr;
  size_t n_ = 0;
};

class SampleSource : public Device {
 public:
  using Device::Device;
  bool uses_sample() const override { return true; }
  void set_sample(SamplePtr s) override;
  SamplePtr sample() const override;
  SamplePtr held() const override { return dirty_ || owned_ ? nullptr : sample_; }
  bool unsettled() const override { return dirty_; }
  // A finished recording becomes a sample like any other, so scenes and projects can hold it.
  // The copy is made without the engine lock (nothing writes the buffer once recording stops),
  // then taken in one move; the old buffers come back to be freed outside the lock too.
  bool can_settle() const { return dirty_ && !recording() && !buf_l_.empty(); }
  std::pair<AudioBuf, AudioBuf> settle(SamplePtr s);
  void visual(Visual& v) const override;
  size_t memory_bytes() const override { return (sample_ ? sample_->frames() * 8 : 0) + (owned_ ? own_l_.size() * 8 : 0); }

 protected:
  virtual double zoom_centre() const;  // where zoom looks: the playhead, or SAMPLER's start
  void ensure_record_buffer(float seconds);
  // Copy on write. buf_l_/buf_r_ are what the engine plays: the shared, loaded sample
  // itself (no copy), or this device's own buffers once it records. A loaded sample is
  // shared by projects, copy and paste, undo and other tracks, so it's never written:
  // the first write into one copies it here (make_writable), once.
  void own(size_t frames);    // fresh, silent buffers of this length (recording into nothing)
  void make_writable();       // copy the shared sample into own buffers before the first write
  std::span<float> buf_l_, buf_r_;
  AudioBuf own_l_, own_r_;
  bool owned_ = false;
  SamplePtr sample_;
  double pos_ = 0;
  bool dirty_ = false;                // recorded into since loading
};

class Stream final : public SampleSource {
 public:
  Stream();
  void visual(Visual& v) const override;
  void process(float* l, float* r, int n, const Ctx& c) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return (i == 1 && freeze_) || (i == 2 && reverse_) || (i == 3 && record_); }
  bool recording() const override { return record_ || recorder_ != nullptr; }
  // A take on the card (engine/disk.hpp): open-ended, it plays back once it's finished.
  bool set_recorder(SinkPtr r) override;
  SinkPtr take_recorder() override { SinkPtr r = std::move(recorder_); recorder_.reset(); return r; }
  bool card_recording() const { return recorder_ != nullptr; }
  // Long files play from the card instead of memory (see engine/disk.hpp).
  bool set_disk(DiskPtr d) override;
  DiskPtr disk() const override { return disk_; }
  void set_sample(SamplePtr s) override { disk_.reset(); SampleSource::set_sample(std::move(s)); }
  SamplePtr sample() const override;

 private:
  void process_disk(float* l, float* r, int n, const Ctx& c);
  int speed_, pitch_, tempo_, start_, length_, offset_, xfade_, glide_, level_, sos_, density_;
  bool freeze_ = false, reverse_ = false, record_ = false, open_ = true;
  // card playback: a small block from the ring, a fractional read position for SPEED/PITCH,
  // and the last two seconds played, so FREEZE can hold a slice without the card
  DiskPtr disk_;
  SinkPtr recorder_;
  std::array<float, 64> take_peaks_{};  // the take's level, newest last, for the picture
  float take_peak_ = 0;
  int take_tick_ = 0;
  std::array<float, 256> blk_l_{}, blk_r_{};
  size_t blk_n_ = 0, blk_i_ = 0;
  float cur_l_ = 0, cur_r_ = 0, next_l_ = 0, next_r_ = 0;
  double phase_ = 0, played_ = 0;
  std::vector<float> hist_l_, hist_r_;
  size_t hist_w_ = 0, frz_i_ = 0;
  double rate_now_ = 1, last_step_ = -1;
  Rng rng_{11};
};

class Looper final : public SampleSource {
 public:
  static constexpr double kMaxSeconds = 360.0;  // TAPE's longest: 6 minutes
  Looper();
  bool capped() const { return capped_; }
  double tape_seconds() const { return static_cast<double>(v(tape_)); }  // the longest this loop can be now
  bool free_length() const { return name_at(length_) == std::string_view("FREE"); }
  double recorded_seconds() const { return state_ == Rec::Record ? pos_ / kSr : 0.0; }
  double planned_seconds(double bpm) const {  // how long the next new loop will be
    const double cap = std::min(tape_seconds(), kMaxSeconds);
    return free_length() ? cap : std::min(cap, static_cast<double>(params::div_beats(name_at(length_))) * 60.0 / std::max(1.0, bpm));
  }
  void set_sample(SamplePtr s) override;
  void visual(Visual& v) const override;
  void process(float* l, float* r, int n, const Ctx& c) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return (i == 1 && reverse_) || (i == 2 && monitor_) || (i == 3 && state_ != Rec::Off); }
  std::string action_label(int i) const override { return i == 3 ? (buf_l_.empty() ? "REC" : state_ == Rec::Overdub ? "OVDB" : "REC/OVDB") : Device::action_label(i); }
  bool recording() const override { return state_ != Rec::Off; }

 private:
  enum class Rec { Off, Record, Overdub } state_ = Rec::Off;
  void close_free_loop();  // FREE: the loop is as long as what was recorded
  int speed_, rotate_, length_, level_, sos_, xfade_, tape_;
  bool reverse_ = false, monitor_ = false, arm_ = false, capped_ = false;  // capped_: the loop hit TAPE
  bool free_rec_ = false;  // recording a FREE loop: it ends when REC is pressed (or TAPE runs out)
  size_t loop_len_ = 0;
};

class Sampler final : public SampleSource {
 public:
  Sampler();
  void visual(Visual& v) const override;
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int note, float vel) override;
  void note_off(int note) override;
  void kill() override { all_off(); }
  bool envelope(Shape* s) const override;
  void all_off() override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 1 && const_cast<Sampler*>(this)->vi(loop_) == 1; }

  double zoom_centre() const override { return static_cast<double>(v(start_)); }

 private:
  struct Voice { bool on = false; int note = 0; float vel = 1; double pos = 0; Env env, fenv; Svf fl, fr; };
  int pitch_, start_, length_, level_, loop_, xfade_, attack_, decay_, sustain_, release_, curve_, velocity_, flt_amt_, flt_shp_, envelope_;
  std::array<Voice, 8> voices_{};
  size_t next_ = 0;
};

class Stretch final : public SampleSource {
 public:
  Stretch();
  void visual(Visual& v) const override;
  void process(float* l, float* r, int n, const Ctx& c) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return (i == 1 && freeze_) || (i == 2 && reverse_) || (i == 3 && running_); }

  double zoom_centre() const override { return buf_l_.empty() ? 0.0 : std::fmod(std::fmod(read_, static_cast<double>(buf_l_.size())) + static_cast<double>(buf_l_.size()), static_cast<double>(buf_l_.size())) / static_cast<double>(buf_l_.size()); }

 private:
  struct Grain {
    double pos = 0; int len = 0, age = 0; float rate = 1;
    double from = 0;          // where it began
    float period = 0;         // FORMANT: how long one wave is there
    float gone = 1;           // fading out early, for a hit
    bool struck = false, away = false;
  };
  void look_ahead(double st, double end, double want);
  float period_at(double pos) const;
  double ear_ = -1e9, ear_st_ = 0, next_hit_ = -1, last_hit_ = -1e9;  // TRANSNT: how far it's looked, the next hit and the last
  float floor_ = 0;
  unsigned hit_ = 0;
  int tempo_, stretch_, pitch_, formant_, grain_, smear_, start_, level_, length_, loop_, xfade_, random_, transnt_, stereo_;
  bool freeze_ = false, reverse_ = false, running_ = false;
  double read_ = 0;
  std::array<Grain, 2> grains_{};
  Rng rng_{5};
};

class Strike final : public Device {
 public:
  Strike();
  float get(int i) const override;
  void set(int i, float n) override;
  std::string text(int i) const override;
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int note, float vel) override;  // note 0-7 = voice, 8-15 = the same voice accented
  void pressure(int note, float p) override;
  void action(int i, bool down, float p) override;
  void note_off(int note) override;
  void all_off() override { for (auto& vc : voices_) vc.down = false; }
  void kill() override { for (auto& vc : voices_) { vc.on = vc.down = false; } }
  bool has_touch() const override { return true; }
  std::string touch_says() const override;
  void touch_curve(float* tap, float* hold, int n, float seconds) const override;
  float touch_live(float* press) const override;
  // What the stick, mallet or hand does while the pad stays down
  enum class Held { Damp, Bend, Roll, Bounce, Stir, Hands, Freeze };
  static Held natural(int voice, int model);
  Held held_kind(int voice, int model) const;
  float touch_get(int i) const override { return i == kInto ? into_[static_cast<size_t>(sel_)] : touch[static_cast<size_t>(i)]; }
  void touch_set(int i, float x) override { (i == kInto ? into_[static_cast<size_t>(sel_)] : touch[static_cast<size_t>(i)]) = clampf(x, 0, 1); }
  float* touch_more(int* n) override { *n = 8; return into_.data(); }
  bool per_drum(int i) const override { return i <= 7 || (i >= eq_at_ && i < eq_at_ + 6); }  // VOICE (which one is shown) and the seven after it
  float* drums(int* n) override { *n = static_cast<int>(per_.size()); return per_.data(); }
  static size_t drum_at(int vx, int i, int eq_at) { return static_cast<size_t>(i < 8 ? vx * 8 + i : 64 + vx * 6 + i - eq_at); }  // where one drum's setting is in it
  ToneSet eq_shown() const override { return eq_set([this](int i) { return pv(sel_, i); }); }
  bool action_on(int i) const override { return i == 2 && fill_; }
  // Any drum can be a sample instead: it's one more MODEL, at the end of that drum's list, and
  // everything else about the drum (HOLD, pressure, DECAY, APX, its EQ) works on it the same way.
  int slots() const override { return 8; }
  std::string slot_name(int k) const override { return params::kStrikeVoices[std::clamp(k, 0, 7)].name; }
  BundlePtr bundle() const override { return held_; }
  void set_bundle(BundlePtr b) override;
  const DrumScript* script_of(int vx) const { return held_ && static_cast<size_t>(vx) < held_->size() && (*held_)[static_cast<size_t>(vx)] ? (*held_)[static_cast<size_t>(vx)]->drum.get() : nullptr; }
  bool scripted(int vx) const { return script_of(vx) && model_of(vx) == params::kStrikeVoices[vx].count; }
  const Sample* sample_of(int vx) const {
    if (!held_ || static_cast<size_t>(vx) >= held_->size()) return nullptr;
    const auto* s = (*held_)[static_cast<size_t>(vx)].get();
    return s && s->frames() > 1 ? s : nullptr;
  }
  bool sampled(int vx) const { return sample_of(vx) && model_of(vx) == params::kStrikeVoices[vx].count; }
  void fit(int vx);  // a sample just landed on this drum: play it, as it was recorded
  void visual(Visual& v) const override;
  int selected() const { return sel_; }
  bool own(int i) const { return per_voice(i); }  // a setting each drum has its own of
  void select(int vx) { sel_ = std::clamp(vx, 0, 7); norm_[static_cast<size_t>(voice_)] = static_cast<float>(sel_) / 7.0f; }
  bool fill() const { return fill_; }
  float swing() const { return v(swing_); }
  int ratchet() const { return vi(ratchet_) == 0 ? 1 : vi(ratchet_) + 1; }
  void set_lock(int i, float n, int voice) override;  // per-voice parameters lock one voice
  bool voice_param(int i) const { return per_voice(i); }
  void clear_locks() override { Device::clear_locks(); pv_mask_.fill(0); }

 private:
  struct Voice {
    int t = 0; bool on = false; float vel = 1, press = 0, ph1 = 0, ph2 = 0, held = 0;
    float accent = 0; bool down = false; float down_t = 0, grab = 0, et = 0, stroke = 1, next = 0, gap = 0, p = 0, swirl = 0; OnePole dull;
    double at = 0; float env = 0, was_m = 0, was_s = 0, seam_m = 0, seam_s = 0; double stuck = -1; OnePole low_m, low_s; bool again = false;  // playing a sample
    float mph[6] = {}; Svf svf; Rng rng; Apx apx;
  };
  bool per_voice(int i) const;
  float pv(int vx, int i) const;
  int model_of(int vx) const;
  int models(int vx) const { return params::kStrikeVoices[vx].count + (sample_of(vx) || script_of(vx) ? 1 : 0); }
  float voice_sample(int vx, Voice& vc, float* side);
  BundlePtr held_;
  std::array<std::unique_ptr<DrumVoice>, 8> players_;          // the drums from files
  std::array<std::shared_ptr<const DrumScript>, 8> playing_;   // which file each is
  std::array<std::array<float, kBlock>, 8> made_{};            // what they made this period
  int at_ = 0;                                                 // and how far through it we are
  int voice_, model_, tune_, decay_, tone_, snap_, level_, apx_, accent_, apx_all_, swing_, ratchet_, choke_, drive_, comp_, kit_;
  std::array<float, 8> into_{};  // TOUCH's INTO, one per drum
  float& per(int vx, int i) { return per_[drum_at(vx, i, eq_at_)]; }
  float per(int vx, int i) const { return per_[drum_at(vx, i, eq_at_)]; }
  static constexpr size_t kPer = 14;  // settings a drum has: the first eight, and its EQ
  size_t col(int i) const { return static_cast<size_t>(i < 8 ? i : 8 + i - eq_at_); }
  std::array<float, 112> per_{};
  std::array<std::array<float, kPer>, 8> pv_lock_{};
  std::array<uint32_t, 8> pv_mask_{};
  std::array<SoundEq, 8> eqs_{};
  std::array<Voice, 8> voices_{};
  int sel_ = 0;
  bool fill_ = false;
  Follower comp_env_;
};

std::string synth_says(const Device& d);  // TOUCH in words, for the three synths

class Lattice final : public Device {
 public:
  Lattice();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int degree, float vel) override;
  void note_off(int degree) override;
  void all_off() override;
  void kill() override { for (auto& vc : voices_) { vc.env = Env{}; vc.on = false; } }
  bool envelope(Shape* s) const override;
  bool has_touch() const override { return true; }
  std::string touch_says() const override { return synth_says(*this); }
  void touch_curve(float* tap, float* hold, int n, float seconds) const override;
  float touch_live(float* press) const override;
  void pressure(int degree, float p) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 2 && hold_; }
  void visual(Visual& v) const override;
  int tuning() const override { return vi(tuning_); }

 private:
  struct Voice {
    bool on = false; int degree = 0; float vel = 1, press = 0, hz = 220, from_hz = 220, target_hz = 220, wheel = 1, hit = 1;
    float p1 = 0, p2 = 0, p3 = 0, fb = 0, fb2 = 0; Wander drift{0.4f}; Env env; Svf filt; Delay ks; Rng rng; Apx apx; Hand hand; float now = 0;
  };
  void let_go(Voice& vc);
  float sustain_of(int model) const;
  int model_, timbre_, color_, morph_, attack_, decay_, sustain_, release_, apx_, tuning_, root_, drift_, detune_, glide_, voices_n_, velocity_, level_, envelope_;
  std::array<Voice, 8> voices_{};
  size_t next_ = 0;
  bool hold_ = false;
};

class Wavetable final : public Device {
 public:
  Wavetable();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int degree, float vel) override;
  void note_off(int degree) override;
  void all_off() override;
  void kill() override { for (auto& vc : voices_) { vc.env = Env{}; vc.on = false; } }
  bool envelope(Shape* s) const override;
  bool has_touch() const override { return true; }
  std::string touch_says() const override { return synth_says(*this); }
  void touch_curve(float* tap, float* hold, int n, float seconds) const override;
  float touch_live(float* press) const override;
  void pressure(int degree, float p) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 2 && hold_; }
  void visual(Visual& v) const override;
  int tuning() const override { return vi(tuning_); }

 private:
  struct Voice { bool on = false; int degree = 0; float vel = 1, press = 0, hz = 220, wheel = 1, p1 = 0, p2 = 0, pa = 0, pb = 0; uint32_t age = 0; Env env; Apx apx; Hand hand; float now = 0; float p3 = 0, p4 = 0.4f; };
  void let_go(Voice& vc);
  int table_a_, pos_a_, table_b_, pos_b_, blend_, animate_, arate_, apx_, tuning_, root_, detune_, octave_, attack_, decay_, sustain_, release_, level_, envelope_;
  std::array<Voice, 8> voices_{};
  size_t next_ = 0;
  bool hold_ = false;
  float anim_phase_ = 0, anim_held_ = 0.5f, anim_state_ = 0.1f;
  Wander anim_drift_;
  Rng rng_{21};
};

// EMPTY: a track with no sound yet. It plays nothing and takes no steps; picking an
// engine replaces it.
class Empty final : public Device {
 public:
  Empty() : Device(*params::find("empty")) {}
  void process(float* l, float* r, int n, const Ctx&) override { std::fill(l, l + n, 0.0f); std::fill(r, r + n, 0.0f); }
};

class Swarm final : public Device {
 public:
  static constexpr int kCopies = 16;
  Swarm();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int degree, float vel) override;
  void note_off(int degree) override;
  void all_off() override;
  void kill() override { for (auto& vc : voices_) { vc.env = Env{}; vc.on = false; } }
  bool envelope(Shape* s) const override;
  bool has_touch() const override { return true; }
  std::string touch_says() const override { return synth_says(*this); }
  void touch_curve(float* tap, float* hold, int n, float seconds) const override;
  float touch_live(float* press) const override;
  void pressure(int degree, float p) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 2 && hold_; }
  void visual(Visual& v) const override;
  int tuning() const override { return vi(tuning_); }

 private:
  struct Voice { bool on = false; int degree = 0; float vel = 1, press = 0, hz = 220, wheel = 1, pos = 0, pushed = 0; uint32_t age = 0; std::array<float, kCopies> ph{}; Env env; Apx apx; Hand hand; float now = 0; };
  void let_go(Voice& vc);
  int table_, pos_, animate_, arate_, swarm_, detune_, noise_, apx_, tuning_, root_, octave_, blend_, phase_m_, retrig_, attack_, decay_, sustain_, release_, level_, envelope_;
  std::array<Voice, 4> voices_{};
  size_t next_ = 0;
  bool hold_ = false;
  float anim_phase_ = 0, anim_held_ = 0.5f, anim_state_ = 0.1f;
  Wander anim_drift_;
  OnePole noise_lp_;
  Rng rng_{31};
};

}  // namespace magpie::dsp
