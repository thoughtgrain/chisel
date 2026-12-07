// The engine: four tracks, each a lane of devices, plus the mixer, clock,
// step sequencer, scenes, modulators and macros. The UI thread changes it
// while holding lock(); the audio thread renders it with try-lock, so a
// structural edit can never be seen half-done (worst case: one silent period).
#pragma once
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "dsp/device.hpp"

namespace chisel::engine {

inline constexpr int kTracks = 4, kSteps = 16, kScenes = 128, kMods = 4, kMacros = 12, kModTargets = 8;  // macros 1-8 + 4 P-mods

struct Step { bool on = false; bool accent = false; int note = 0; float vel = 0.8f; };

// One pattern per track. STRIKE uses a row per voice; other sources use row 0
// with a note per step (a tuning degree, or semitones from C for SAMPLER).
struct Pattern {
  int length = 16;
  std::array<std::array<Step, kSteps>, 8> rows{};
};

struct ModTarget { int pos = -1; int param = -1; float amount = 0; };  // pos = lane position

struct Modulator {
  enum Type { Wave, Random, Follow, Adsr } type = Wave;
  int shape = 0;          // WAVE: sine, triangle, saw, square
  int rate = 7;           // index into the division list (1/4)
  float depth = 1.0f;
  bool bipolar = true;
  std::array<ModTarget, kModTargets> targets{};
  // state
  float phase = 0, out = 0, held = 0, env = 0;
  bool gate = false;
};

struct MacroTarget { std::string device; int param = -1; float amount = 0; int track = -1; };  // track -1 = every track
struct Macro {
  float value = 0;
  bool latched = false;
  std::array<MacroTarget, 4> targets{};
};

struct Mix {
  float level_db = 0, filter = 0, pan = 0;  // filter: -1 lowpass .. 0 off .. +1 highpass
  bool mute = false, playing = true, monitor = false;
  std::array<float, kTracks> send{};         // ROUTE: to other tracks' lanes, one period later
};

struct Track {
  std::vector<std::unique_ptr<dsp::Device>> lane;  // [0] is the source
  std::vector<bool> bypass;
  Mix mix;
  Pattern pattern;
  std::array<Modulator, kMods> mods{};
  dsp::Svf dj_l, dj_r;
  float meter = 0;
  std::array<float, dsp::kBlock> out_l{}, out_r{}, mono{};
  std::array<float, dsp::kBlock> route_l{}, route_r{};  // what other tracks sent here last period
  std::vector<std::pair<int, double>> pending_off, pending_on;  // note, beat
  dsp::Device* source() const { return lane.empty() ? nullptr : lane[0].get(); }
};

struct Scene {
  bool stored = false;
  // per track: each lane device's id and its 16 knob positions, plus mix
  std::array<std::vector<std::pair<std::string, std::array<float, 16>>>, kTracks> devices;
  std::array<Mix, kTracks> mix;
};

class Engine {
 public:
  Engine();
  std::unique_lock<std::mutex> lock() { return std::unique_lock<std::mutex>(m_); }

  // Audio thread. in may be null.
  void render(float* out_l, float* out_r, const float* in_l, const float* in_r, int n);

  // Everything below: UI thread, with lock() held.
  Track& track(int t) { return tracks_[static_cast<size_t>(t)]; }
  const Track& track(int t) const { return tracks_[static_cast<size_t>(t)]; }
  int lane_cost(int t) const;
  int project_cost() const;
  bool can_afford(int extra) const { return project_cost() + extra <= params::kBudget; }
  bool add(int t, std::string_view id);              // append an insert (or nothing if not allowed)
  bool replace(int t, int pos, std::string_view id); // swap the source, or an insert
  bool remove(int t, int pos);                       // inserts only
  bool move(int t, int pos, int dir);                // never into or out of position 0
  void toggle_bypass(int t, int pos);
  int insert_count(int t) const;
  bool has_room(int t) const;

  void note_on(int t, int note, float vel);
  void note_off(int t, int note);
  void pressure(int t, int note, float p);

  void play();
  void stop();
  bool playing() const { return playing_; }
  void tap_tempo(int64_t now_ms);
  float bpm() const { return bpm_; }
  void set_bpm(float b) { bpm_ = dsp::clampf(b, 40.0f, 240.0f); }
  double beat() const { return beat_; }
  int step_index() const;  // current 1/16 step 0-15, -1 when stopped

  // scenes
  void store_scene(int i);
  void recall_scene(int i);                // applies at once
  void cue_scene(int i);                   // applies at the next bar (launch quantize)
  void clear_scene(int i) { scenes_[static_cast<size_t>(i)] = Scene{}; }
  void morph(float t);                     // 0 = playing scene, 1 = cued scene; at 1 the cue takes over
  bool scene_stored(int i) const { return scenes_[static_cast<size_t>(i)].stored; }
  int playing_scene() const { return playing_scene_; }
  int cued_scene() const { return cued_scene_; }

  std::array<Macro, kMacros>& macros() { return macros_; }

  // TEMP: a snapshot to snap back to
  void store_temp();
  void recall_temp();

  // SEQ RECORD: the main output into memory; the UI reserves the space first,
  // so the audio thread only ever appends without allocating.
  void start_main_record(size_t max_frames);
  void stop_main_record(std::vector<float>& l, std::vector<float>& r);
  bool main_recording() const { return main_rec_; }
  float rec_seconds() const { return static_cast<float>(rec_l_.size()) / dsp::kSr; }
  int launch_quantize = 0;  // 0 = 1 bar, 1 = 1 beat, 2 = off (SHIFT + pad 10)
  float main_db = 0, main_comp = 0.2f, main_volume = 0.8f;  // MAIN VOLUME is a knob, so the app does the volume
  float load() const { return load_.load(); }     // measured DSP load, 0-1 of the period
  float main_meter() const { return main_meter_; }

 private:
  void init_default_project();
  void run_sequencer(double from, double to);
  void apply_modulation(int n);
  void apply_scene(const Scene& s, const Scene* b, float t);

  std::mutex m_;
  std::array<Track, kTracks> tracks_;
  std::array<Scene, kScenes> scenes_;
  Scene temp_;
  bool main_rec_ = false;
  std::vector<float> rec_l_, rec_r_;
  std::array<Macro, kMacros> macros_{};
  int playing_scene_ = 0, cued_scene_ = -1;
  float bpm_ = 92.0f;
  double beat_ = 0;
  bool playing_ = false;
  int64_t taps_[4] = {};
  int ntaps_ = 0;
  dsp::Follower main_env_;
  float main_meter_ = 0;
  std::atomic<float> load_{0};
  std::array<float, dsp::kBlock> zeros_{};
  dsp::Rng rng_{8};
};

// A short sample generated at start-up, so SAMPLER and STREAM make sound on a fresh unit.
dsp::SamplePtr make_init_sample();

}  // namespace chisel::engine
