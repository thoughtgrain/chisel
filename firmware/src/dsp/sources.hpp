// Source devices. See sources.cpp for what each does.
#pragma once
#include <array>
#include <cmath>
#include <span>

#include "dsp/device.hpp"
#include "dsp/tuning.hpp"

namespace chisel::dsp {

class SampleSource : public Device {
 public:
  using Device::Device;
  bool uses_sample() const override { return true; }
  void set_sample(SamplePtr s) override;
  SamplePtr sample() const override;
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
  std::vector<float> own_l_, own_r_;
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
  bool recording() const override { return record_; }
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
  static constexpr double kMaxSeconds = 30.0;  // the tape: a loop (recorded or loaded) is at most this long
  Looper();
  bool capped() const { return capped_; }
  void set_sample(SamplePtr s) override;
  void visual(Visual& v) const override;
  void process(float* l, float* r, int n, const Ctx& c) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return (i == 1 && reverse_) || (i == 2 && monitor_) || (i == 3 && state_ != Rec::Off); }
  std::string action_label(int i) const override { return i == 3 ? (buf_l_.empty() ? "REC" : state_ == Rec::Overdub ? "OVDB" : "REC/OVDB") : Device::action_label(i); }
  bool recording() const override { return state_ != Rec::Off; }

 private:
  enum class Rec { Off, Record, Overdub } state_ = Rec::Off;
  int speed_, rotate_, length_, level_, sos_, xfade_;
  bool reverse_ = false, monitor_ = false, arm_ = false, capped_ = false;  // capped_: the loop hit the time limit
  size_t loop_len_ = 0;
};

class Sampler final : public SampleSource {
 public:
  Sampler();
  void visual(Visual& v) const override;
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int note, float vel) override;
  void note_off(int note) override;
  void all_off() override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 1 && const_cast<Sampler*>(this)->vi(loop_) == 1; }

  double zoom_centre() const override { return static_cast<double>(v(start_)); }

 private:
  struct Voice { bool on = false; int note = 0; float vel = 1; double pos = 0; Env env, fenv; Svf fl, fr; };
  int pitch_, start_, length_, level_, loop_, xfade_, attack_, decay_, sustain_, curve_, velocity_, flt_amt_, flt_shp_;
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
  struct Grain { double pos = 0; int len = 0, age = 0; float rate = 1; };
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
  bool action_on(int i) const override { return i == 2 && fill_; }
  void visual(Visual& v) const override;
  int selected() const { return sel_; }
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
    float mph[6] = {}; Svf svf; Rng rng; Apx apx;
  };
  bool per_voice(int i) const;
  float pv(int vx, int i) const;
  int model_of(int vx) const;
  float voice_sample(int vx, Voice& vc);
  int voice_, model_, tune_, decay_, tone_, snap_, level_, apx_, accent_, apx_all_, swing_, ratchet_, choke_, drive_, comp_, kit_;
  std::array<std::array<float, 8>, 8> per_{};
  std::array<std::array<float, 8>, 8> pv_lock_{};
  std::array<uint8_t, 8> pv_mask_{};
  std::array<Voice, 8> voices_{};
  int sel_ = 0;
  bool fill_ = false;
  Follower comp_env_;
};

class Lattice final : public Device {
 public:
  Lattice();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int degree, float vel) override;
  void note_off(int degree) override;
  void all_off() override;
  void pressure(int degree, float p) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 2 && hold_; }
  void visual(Visual& v) const override;
  int tuning() const override { return vi(tuning_); }

 private:
  struct Voice {
    bool on = false; int degree = 0; float vel = 1, press = 0, hz = 220, from_hz = 220, target_hz = 220;
    float p1 = 0, p2 = 0, p3 = 0, fb = 0, drift_v = 0; Env env; Svf filt; Delay ks; Rng rng; Apx apx;
  };
  int model_, timbre_, color_, morph_, attack_, decay_, release_, apx_, tuning_, root_, drift_, detune_, glide_, voices_n_, velocity_, level_;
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
  void pressure(int degree, float p) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 2 && hold_; }
  void visual(Visual& v) const override;
  int tuning() const override { return vi(tuning_); }

 private:
  struct Voice { bool on = false; int degree = 0; float vel = 1, press = 0, hz = 220, p1 = 0, p2 = 0, pa = 0, pb = 0; uint32_t age = 0; Env env; Apx apx; };
  int table_a_, pos_a_, table_b_, pos_b_, blend_, animate_, arate_, apx_, tuning_, root_, detune_, octave_, attack_, decay_, release_, level_;
  std::array<Voice, 8> voices_{};
  size_t next_ = 0;
  bool hold_ = false;
  float anim_phase_ = 0, anim_held_ = 0.5f, anim_state_ = 0.1f;
  Rng rng_{21};
};

class Swarm final : public Device {
 public:
  static constexpr int kCopies = 16;
  Swarm();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int degree, float vel) override;
  void note_off(int degree) override;
  void all_off() override;
  void pressure(int degree, float p) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 2 && hold_; }
  void visual(Visual& v) const override;
  int tuning() const override { return vi(tuning_); }

 private:
  struct Voice { bool on = false; int degree = 0; float vel = 1, press = 0, hz = 220, pos = 0; uint32_t age = 0; std::array<float, kCopies> ph{}; Env env; Apx apx; };
  int table_, pos_, animate_, arate_, swarm_, detune_, noise_, apx_, tuning_, root_, octave_, blend_, phase_m_, retrig_, release_, level_;
  std::array<Voice, 4> voices_{};
  size_t next_ = 0;
  bool hold_ = false;
  float anim_phase_ = 0, anim_held_ = 0.5f, anim_state_ = 0.1f;
  OnePole noise_lp_;
  Rng rng_{31};
};

}  // namespace chisel::dsp
