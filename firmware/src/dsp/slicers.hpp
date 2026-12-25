// Four engines that cut a sample up. They share how it's cut and how a piece is played.
//
//   SLICER   the plain one: the pieces on the pads, in order
//   SHUFFLE  the loop goes on playing in time, and it keeps rearranging it
//   MOSAIC   the pieces sorted by what they sound like, and a held pad finds others like it
//   CRUMBS   a piece as a stream of grains, so its length and its pitch come apart
//
// Finding the hits means listening to the whole sample, so it's never done here on the audio
// thread: find_cuts() does it once a sample, on the app's thread, and the sample keeps the answer.
// Until it's there, the cuts are sixteen equal ones.
#pragma once
#include "dsp/sources.hpp"

namespace magpie::dsp {

std::shared_ptr<const Cuts> find_cuts(const Sample& s);
SamplePtr make_init_loop();  // a bar of STRIKE at 120, so they have something to cut from the start
inline bool cuts_samples(std::string_view id) { return id == "slicer" || id == "shuffle" || id == "mosaic" || id == "crumbs"; }
int loop_bars(size_t frames, float bpm);  // 1, 2, 4 or 8: whichever makes the loop's own tempo nearest the song's

struct Piece { double from = 0, to = 0; float bright = 0, loud = 0; };

class Slicing : public SampleSource {
 public:
  using SampleSource::SampleSource;
  static constexpr int kMax = 64;
  SamplePtr wants_cuts() const override { return sample_ && !sample_->cuts.ready() ? sample_ : nullptr; }
  int slices() const override { return std::max(1, n_); }
  int tuning() const override { return 0; }  // a note is a number of pieces, counted from pad 1
  const Piece& piece(int k) const { return piece_[static_cast<size_t>(std::clamp(k, 0, kMax - 1))]; }
  void look() { cut(); }  // for the app: what the pieces are now, without waiting for a note

 protected:
  struct Voice {
    bool on = false, let_go = false, back = false, filling = false, on_time = false;  // on_time: the next piece will carry it on
    double edge = 88;                                                                  // how long before its end it starts to go
    int note = 0, piece = 0;
    double pos = 0, from = 0, to = 0, rate = 1;
    float l = 1, r = 1, up = 1, env = 0, down = 0.99f, ring = 1;  // up and down: how the ends are smoothed, a sample at a time
    int64_t left = -1;                                            // MOSAIC: samples until it begins to fade
  };
  enum Fill { kNone = 0, kRing, kLoop };
  virtual void cut() = 0;
  bool stale(int64_t with);                       // the sample, its cuts or the settings changed since last time
  void cut_as(int how, float sense, double move);  // SLICES: 0 is at the hits, then 4, 8, 16, 32, 64
  void cut_even(int n);
  void cut_hits(float sense, double move);
  void start(Voice& vc, int piece, double rate, bool back, float l, float r, float up_ms, float down_ms);
  bool carry_on(Voice& vc, int piece, double rate, bool back, float l, float r);
  void run(Voice& vc, float* l, float* r, int from, int n, int fill);
  void picture(Visual& v, const Voice* vs, size_t nv) const;
  std::array<Piece, kMax> piece_{};
  int n_ = 0;
  const Sample* was_ = nullptr;
  int64_t with_ = -1;
  bool ready_ = false;
  Rng rng_{29};
};

class Slicer final : public Slicing {
 public:
  Slicer();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int note, float vel) override;
  void note_off(int note) override;
  void all_off() override { for (auto& v : voices_) v.let_go = true; }
  void kill() override { for (auto& v : voices_) v = Voice{}; }
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 1 && flip_; }
  void visual(Visual& v) const override { picture(v, voices_.data(), voices_.size()); }

 private:
  void cut() override;
  int slices_, sense_, pitch_, play_, level_, fill_, attack_, fade_, choke_, reverse_, velocity_, move_;
  std::array<Voice, 8> voices_{};
  size_t next_ = 0;
  bool flip_ = false;
};

class Shuffle final : public Slicing {
 public:
  Shuffle();
  static constexpr int kTheLoop = -1000;  // a note that plays the loop itself while the song's stopped, to hear a preset by
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int note, float vel) override;
  void note_off(int note) override;
  void pressure(int note, float p) override;
  void all_off() override { held_ = kNone; }
  void kill() override { held_ = kNone; for (auto& v : voices_) v = Voice{}; at_ = -1; }
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 2 && plain_; }
  void visual(Visual& v) const override;
  struct Move { int piece = 0, times = 1; bool skip = false, back = false, drop = false; };
  Move move_at(int64_t k) const;  // what it does with step k. The same SEED always answers the same

 private:
  void cut() override;
  int swap_, repeat_, reverse_, skip_, level_, seed_, pieces_, bars_, keep_, every_, pitch_, drop_, fill_, fade_;
  std::array<Voice, 4> voices_{};
  size_t next_ = 0;
  static constexpr int kNone = -9999;
  bool stuck() const { return held_ != kNone && held_ != kTheLoop; }
  int held_ = kNone, per_ = 16;
  float lean_ = 0, vel_ = 1, bpm_ = 120;
  bool plain_ = false;
  int64_t at_ = -1;      // the sub-step it's on
  double free_ = 0;      // its own clock, for a pad held while the song's stopped
  int64_t shown_ = 0;
};

class Mosaic final : public Slicing {
 public:
  Mosaic();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int note, float vel) override;
  void note_off(int note) override;
  void pressure(int note, float p) override;
  void all_off() override { for (auto& h : hands_) h.on = false; }
  void kill() override { all_off(); for (auto& v : voices_) v = Voice{}; }
  void action(int i, bool down, float p) override;
  void visual(Visual& v) const override;

 private:
  void cut() override;
  struct Hand { bool on = false; int note = 0; float vel = 1, press = 0; double next = 0; };
  void lay(const Hand& h);
  int sort_, spread_, rate_, size_, level_, pitch_, scatter_, reverse_, sense_, width_, attack_, fade_, velocity_;
  std::array<Hand, 8> hands_{};
  std::array<Voice, 24> voices_{};
  size_t next_ = 0, next_hand_ = 0;
};

class Crumbs final : public Slicing {
 public:
  Crumbs();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void note_on(int note, float vel) override;
  void note_off(int note) override;
  void pressure(int note, float p) override;
  void all_off() override { for (auto& h : hands_) h.let_go = true; }
  void kill() override { for (auto& h : hands_) h = Hand{}; for (auto& g : grains_) g.on = false; }
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 1 && frozen_; }
  void visual(Visual& v) const override;

 private:
  void cut() override;
  struct Hand { bool on = false, let_go = false, fresh = true; int note = 0, piece = 0; double at = 0, next = 0; float vel = 1, press = 0, env = 0, up = 1, down = 0.99f; };
  struct Grain { bool on = false, struck = false; size_t hand = 0; double pos = 0, rate = 1; float phase = 0, step = 0, l = 1, r = 1; };
  void drop(size_t hand, double speed, int when);
  int speed_, grain_, spray_, pitch_, level_, stray_, once_, drift_, slices_, sense_, play_, reverse_, width_, attack_, fade_, velocity_, smooth_;
  std::array<Hand, 6> hands_{};
  std::array<Grain, 64> grains_{};
  size_t next_ = 0, next_grain_ = 0;
  bool frozen_ = false;
};

}  // namespace magpie::dsp
