// The device interface every source and effect implements, plus what the
// engine hands them each period.
#pragma once
#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/params.hpp"
#include "dsp/common.hpp"
#include "dsp/tone.hpp"
#include "dsp/touch.hpp"

namespace magpie::dsp {

// Audio loaded from the SD card or recorded. Stereo, 44.1 kHz, float.
// Where a sample is struck, worked out once and kept with it (dsp/slicers.hpp).
struct Cuts {
  static constexpr size_t kGrain = 256;
  std::vector<uint32_t> at;           // in samples
  std::vector<float> sure;            // 0 to 1, for each
  std::vector<float> energy, high;    // for every kGrain samples: all of it, and what's above 1.5 kHz
};
class CutsBox {  // filled by the app's thread, read by the audio thread, and only ever filled once
 public:
  CutsBox() = default;
  CutsBox(const CutsBox&) {}  // a copy of a sample may be about to change
  CutsBox& operator=(const CutsBox&) { return *this; }
  bool ready() const { return ready_.load(std::memory_order_acquire); }
  const Cuts* get() const { return ready() ? cuts_.get() : nullptr; }
  void put(std::shared_ptr<const Cuts> c) const { if (!ready()) { cuts_ = std::move(c); ready_.store(true, std::memory_order_release); } }

 private:
  mutable std::shared_ptr<const Cuts> cuts_;
  mutable std::atomic<bool> ready_{false};
};

// A drum from a text file (.drm, see src/modules). It goes wherever a drum's sample can go, so
// projects, scenes, undo and copying all carry it without knowing what it is.
struct DrumNow { float tune = 1, decay = 0.2f, tone = 50, snap = 50, press = 0, bpm = 120; bool held = false; };
struct DrumVoice {
  virtual ~DrumVoice() = default;
  virtual void strike(float hit) = 0;
  virtual void render(float* out, int n, const DrumNow& now) = 0;
};
struct DrumScript {
  virtual ~DrumScript() = default;
  virtual std::unique_ptr<DrumVoice> voice() const = 0;
  virtual const char* name() const = 0;
  virtual const std::vector<std::pair<std::string, float>>& starts() const = 0;  // the settings it begins on
};
struct Sample {
  std::vector<float> l, r;
  std::shared_ptr<const DrumScript> drum;  // instead of audio
  std::string path;  // where it came from, for saving projects
  CutsBox cuts;
  size_t frames() const { return l.size(); }
};
using SamplePtr = std::shared_ptr<const Sample>;
// The samples a file asks for by name (see src/modules), all at once: as many as it likes.
using Bundle = std::vector<SamplePtr>;
using BundlePtr = std::shared_ptr<const Bundle>;

// Audio played straight from a file on the card instead of memory: STREAM uses it
// for long files. Another thread reads seconds ahead into a buffer; the audio
// thread only ever takes what's already there, so a slow card never blocks it.
struct DiskSource {
  virtual ~DiskSource() = default;
  virtual size_t pull(float* l, float* r, size_t n) = 0;    // audio thread: up to n frames (fewer if the reader is behind)
  virtual void set_region(int64_t start, int64_t end) = 0;  // audio thread: loop [start, end) frames; a new start jumps there
  virtual int64_t frames() const = 0;                       // at 44.1 kHz
  virtual const std::array<float, 64>& overview() const = 0; // peaks across the whole file, for the picture
  virtual const std::string& path() const = 0;
  virtual size_t underruns() const = 0;                      // times the card didn't keep up
};
using DiskPtr = std::shared_ptr<DiskSource>;

// The other direction: STREAM recording straight to a file on the card. The audio
// thread only copies into a ring; another thread writes the file.
struct DiskSink {
  virtual ~DiskSink() = default;
  virtual void push(const float* l, const float* r, size_t n) = 0;  // audio thread
  virtual double seconds() const = 0;                               // recorded so far
  virtual bool failed() const = 0;                                  // the card filled or refused a write
};
using SinkPtr = std::shared_ptr<DiskSink>;

// Everything a device is set to, for scenes, projects and undo to keep.
struct Settings {
  std::array<float, params::kMaxParams> v{};
  TouchSet touch{};
  std::array<float, 8> into{};    // STRIKE: TOUCH's INTO, a drum each
  std::array<float, 112> drums{}; // STRIKE: its eight drums, eight settings each, then six of EQ each
  std::array<float, 5> join{};    // a second sound: how it comes in (see Join)
};

// What the engine passes to every device each period.
struct Ctx {
  int frames = kBlock;
  float bpm = 120.0f;
  bool playing = false;
  double beat = 0;                 // song position at the start of the period, in beats
  const float* in_l = nullptr;     // the audio input, for recording and monitoring
  const float* in_r = nullptr;
  float key = 60;                  // the track's latest note, as a MIDI note: what KEYTRK follows
  const float* side[4] = {};       // each track's mono output (compressor sidechain): this period's for the tracks before this one, last period's for the rest
  void (*wait_for)(const void*, int) = nullptr;  // with the tracks on several cores, an earlier one may still be playing
  const void* cores = nullptr;
  int self = 0;
  const float* heard(int t) const { if (wait_for && t < self) wait_for(cores, t); return side[t]; }
  float samples_per_beat() const { return kSr * 60.0f / bpm; }
};

// A small description of the device's picture, filled on the UI thread and
// drawn by the screen renderer (docs/06-screen.md, device pictures).
class Device;

// A second sound on a track: another engine beside the first, that comes in when a note is
// held or leaned on. The first keeps sounding (FIRST turns it down underneath, if I want that).
// A tap never brings it in.
enum JoinParam { kJoinBy = 0, kJoinAfter, kJoinLevel, kJoinFirst, kJoinKind };
enum JoinBy { kByHold = 0, kByLean, kByEither, kByCount };
inline constexpr const char* kJoinByNames[] = {"HOLD", "LEAN", "EITHER"};
inline float join_seconds(float x) { return 0.15f * std::pow(20.0f, x); }  // 0.15 to 3 s

struct Visual {
  // A file's own picture: what each of its PICTURE lines draws, in order.
  struct Layer {
    enum class Kind { Line, Dot, Bar, Outline } kind = Kind::Line;
    bool dim = false;
    int half = 0;                  // 0 the whole width, 1 the left, 2 the right
    int bar = 0, bars = 1;         // which bar of how many
    float back = -1;               // one of a stack: 0 at the front, 1 at the far end. It hides what's behind it
    std::array<float, 128> a{}, b{};  // heights 0-1 across the width; an outline has its lowest in b. Dot: a[0] across, b[0] up. Bar: a[0]
  };
  std::vector<Layer> layers;
  enum class Kind { None, Wave, Voices, Tuning, Table, Swarm, Grains, Bands, Curve, Taps, Effect, Stream, Looper, Sampler, Stretch, Touch, Envelope, Eq, Module, Slices } kind = Kind::None;
  std::array<float, 64> a{};   // waveform peaks, band levels, curve points...
  std::array<float, 64> b{};   // a second series (spray region, B oscillator...)
  std::array<float, 150> under{};  // ENVELOPE: the lower half of the sound behind it (wave is the upper)
  std::array<float, 150> wave{};  // the tape's peaks
  int na = 0, nb = 0;  // Eq: a is the curve in dB, b the sound behind it, 0-1
  std::array<float, 48> mark{}; // positions 0-1: playhead, start, length, scan...
  int nmark = 0;
  int sel = -1;                // selected voice or degree
  std::string effect;          // the device id, for pictures drawn per device (inserts)
  std::array<float, params::kMaxParams> k{};   // every parameter's value in spec order: real units, or the index for Enum/Div
  int flags = 0;               // device states: freeze, reverse, record...
  int zoom = 1;                // set by the UI before visual(): sample engines draw 1/zoom of the sample
  float view_lo = 0, view_hi = 1;  // the part of the sample drawn, 0-1 (sample engines fill these in)
  void params_from(const Device& d);
};

class Device {
 public:
  explicit Device(const params::DeviceSpec& s);
  virtual ~Device() = default;

  const params::DeviceSpec& spec() const { return spec_; }
  std::string_view id() const { return spec_.id; }
  int count() const { return spec_.count; }

  // UI side: knob positions 0-1. Devices with per-voice pages override these.
  virtual float get(int i) const { return norm_[i]; }
  virtual void set(int i, float n);
  virtual std::string text(int i) const { return format(i, get(i)); }
  virtual std::string label(int i) const { return spec_.params[i].label; }

  // Audio side. Sources add into l/r; effects process in place.
  virtual void process(float* l, float* r, int n, const Ctx& c) = 0;
  virtual void note_on(int /*note*/, float /*vel*/) {}
  virtual void note_off(int /*note*/) {}
  virtual void pressure(int /*note*/, float /*p*/) {}
  virtual void all_off() {}
  virtual void action(int /*i*/, bool /*down*/, float /*pressure*/) {}
  virtual std::string action_label(int i) const { return spec_.actions[i]; }
  virtual bool action_on(int /*i*/) const { return false; }
  virtual void visual(Visual& /*v*/) const {}
  float value(int i) const { return v(i); }      // real value, modulation included
  int index(int i) const { return vi(i); }

  // Settings that belong to one of STRIKE's drums: get and set only reach the selected one.
  virtual bool per_drum(int /*i*/) const { return false; }
  virtual float* drums(int* n) { *n = 0; return nullptr; }
  // All of it at once. b and t: part of the way to another set (MORPH).
  void read(Settings& s);
  void write(const Settings& a, const Settings* b = nullptr, float t = 0);

  // Sample-based sources.
  virtual SamplePtr held() const { return nullptr; }  // what it plays, without copying; null while it's an unsaved recording
  virtual bool unsettled() const { return false; }    // holds audio nothing else has a copy of yet
  virtual bool uses_sample() const { return false; }
  virtual void set_sample(SamplePtr) {}
  virtual bool set_disk(DiskPtr) { return false; }  // only STREAM plays from the card
  virtual DiskPtr disk() const { return nullptr; }
  virtual bool set_recorder(SinkPtr) { return false; }  // only STREAM records to the card
  virtual SinkPtr take_recorder() { return nullptr; }
  virtual size_t memory_bytes() const { return 0; }  // audio this device holds in memory
  virtual SamplePtr sample() const { return nullptr; }
  virtual bool recording() const { return false; }

  // Synths and effects from files: any number of samples, each with a name.
  virtual int slots() const { return 0; }
  virtual std::string slot_name(int /*k*/) const { return ""; }
  virtual std::string slot_from(int /*k*/) const { return ""; }  // the file it asks for itself, under MAGPIE/samples
  virtual BundlePtr bundle() const { return nullptr; }
  virtual void set_bundle(BundlePtr) {}
  void put_slot(int k, SamplePtr s) {  // not on the audio thread: it makes a new set
    if (k < 0 || k >= slots()) return;
    auto was = bundle();
    auto b = was ? std::make_shared<Bundle>(*was) : std::make_shared<Bundle>();
    b->resize(static_cast<size_t>(slots()));
    (*b)[static_cast<size_t>(k)] = std::move(s);
    set_bundle(std::move(b));
  }

  // Tuned sources: tuning table index and root, for KEYS.
  virtual int tuning() const { return -1; }

  // Parameter locks: while a step plays, the sequencer holds parameters at the
  // step's values instead of the knobs'. The knob position (get) is untouched,
  // so the lock lifts cleanly. voice is for STRIKE's per-voice parameters.
  virtual void set_lock(int i, float n, int /*voice*/) {
    if (i < 0 || i >= params::kMaxParams) return;
    lock_[static_cast<size_t>(i)] = n;
    lock_mask_ |= 1u << i;
  }
  virtual void clear_locks() { lock_mask_ = 0; }
  bool locked(int i) const { return i >= 0 && i < params::kMaxParams && (lock_mask_ >> i & 1u); }

  // Modulation offsets in knob units, written once per period by the engine.
  std::array<float, params::kMaxParams> mod{};
  float meter = 0;  // output level for the screen
  // How much of the sound gets into ECHO's delay and into its reverb, 0-1. Turned down (LEAN),
  // nothing new goes in and what's already there rings out, like a send on a desk.
  std::array<float, 2> feed{1, 1};
  // The pitch wheel, -1 to 1: 2 semitones each way, or 2 degrees on a tuned engine.
  float bend = 0;
  // TOUCH: how the engine answers velocity, holding and pressure (dsp/touch.hpp).
  TouchSet touch{};
  // The ENVELOPE page: its shape, and how loud the loudest note's envelope is now (-1: nothing playing).
  struct Shape { int kind = 0; float a = 5, d = 400, s = 0.6f, r = 500, curve = 0, now = -1; };
  virtual bool envelope(Shape*) const { return false; }
  void envelope_visual(Visual& v) const;
  // The EQ page. tone() puts it on what process() made; STRIKE does its own, a drum at a time.
  bool has_eq() const { return eq_at_ >= 0; }
  void tone(float* l, float* r, int n);
  void eq_visual(Visual& v) const;
  const Scope& scope() const { return scope_; }
  virtual ToneSet eq_shown() const { return eq_set([this](int i) { return v(i); }); }  // the one the screen draws
  virtual bool has_touch() const { return false; }
  virtual int slices() const { return 0; }                       // it plays pieces of a sample: how many
  bool counts_pieces() const { return slices() > 0; }            // so no scale and no key: note 5 is the sixth piece
  virtual SamplePtr wants_cuts() const { return nullptr; }       // a sample nobody's listened to yet
  virtual float touch_get(int i) const { return touch[static_cast<size_t>(i)]; }
  virtual void touch_set(int i, float x) { touch[static_cast<size_t>(i)] = std::clamp(x, 0.0f, 1.0f); }
  virtual float* touch_more(int* n) { *n = 0; return nullptr; }  // settings beyond the six, to save (STRIKE's per-drum INTO)
  std::array<float, 5> join{pick_at(kByEither, kByCount), 0.3f, 0.7f, 1.0f, 0.0f};
  std::string touch_label(int i) const;
  std::string touch_text(int i) const;
  void touch_visual(Visual& v) const;          // the picture: a tap, a hold, and the note under the finger
  virtual std::string touch_says() const { return ""; }   // what holding does, in a few words
  virtual void touch_curve(float* tap, float* hold, int n, float seconds) const { (void)tap; (void)hold; (void)n; (void)seconds; }
  virtual float touch_live(float* press) const { (void)press; return -1; }  // seconds the newest held note has been down
  virtual void kill() { all_off(); }           // silence at once, no release

 protected:
  template <class F> ToneSet eq_set(F&& real) const { return {real(eq_at_), real(eq_at_ + 1), real(eq_at_ + 2), real(eq_at_ + 3), real(eq_at_ + 4), real(eq_at_ + 5)}; }
  std::string format(int i, float n) const { return eq_at_ >= 0 && ((i == eq_at_ + 3 && n <= 0.002f) || (i == eq_at_ + 5 && n >= 0.998f)) ? "OFF" : params::format(spec_.params[i], n); }
  int eq_at_ = -1;  // the first of its six settings
  SoundEq eq_;
  Scope scope_;  // what it just played, after its EQ
  int P(std::string_view label) const;  // param index by label; aborts in debug if missing
  float base(int i) const { return (lock_mask_ >> i & 1u) ? lock_[static_cast<size_t>(i)] : norm_[static_cast<size_t>(i)]; }
  float v(int i) const { return params::to_real(spec_.params[i], std::clamp(base(i) + mod[i], 0.0f, 1.0f)); }
  int vi(int i) const { return params::to_index(spec_.params[i], std::clamp(base(i) + mod[i], 0.0f, 1.0f)); }
  float n01(int i) const { return std::clamp(base(i) + mod[i], 0.0f, 1.0f); }  // raw position
  const char* name_at(int i) const { return spec_.params[i].names[vi(i)]; }
  float pct(int i) const { return v(i) * 0.01f; }  // Pct/Bip as -1..1 or 0..1
  std::array<float, params::kMaxParams> norm_{};
  std::array<float, params::kMaxParams> lock_{};
  uint32_t lock_mask_ = 0;
  const params::DeviceSpec& spec_;
};

// Builds a device by its map id ("grains", "strike", "plate"...). nullptr if unknown.
std::unique_ptr<Device> make_device(std::string_view id);
extern std::unique_ptr<Device> (*make_more)(std::string_view id);  // the ones from files

}  // namespace magpie::dsp
