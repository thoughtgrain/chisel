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

#include "engine/racks.hpp"
#include "dsp/device.hpp"
#include "engine/cores.hpp"
#include "engine/tape.hpp"
#include "engine/arp.hpp"
#include "engine/gen.hpp"

namespace magpie::dsp { class SampleSource; }
namespace magpie::engine {

inline constexpr int kTracks = 4, kSteps = 128, kPageSteps = 16, kScenes = 128, kMods = 5, kLeanMod = 4, kMacros = 12, kModTargets = 8;  // macros 1-8 + 4 P-mods
inline constexpr int kLocks = 8;      // parameter locks per step
inline constexpr int kChord = 4;      // notes per step (the step's note + 3 more)
inline constexpr int kSeqSteps = 16;  // SEQ modulator values
inline constexpr int kNoNote = -9999;
// Record sources for LOOPER and STREAM: the audio input, a track (its lane before the mixer), or the main mix.
inline constexpr int kFromInput = 0, kFromMain = 5;  // 1-4 = track 1-4
std::string rec_from_name(int from);

// Step conditions: when a step plays. A:B plays on pass A of every B.
inline constexpr const char* kConds[] = {"ALWAYS", "FILL", "!FILL", "FIRST", "!FIRST", "1:2", "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4"};
inline constexpr int kCondCount = 14;
bool cond_passes(int cond, int64_t pass, bool fill);

// Pattern speeds, as multiples of 1/16 steps.
inline constexpr float kSpeeds[] = {0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
inline constexpr const char* kSpeedNames[] = {"1/4X", "1/2X", "3/4X", "1X", "3/2X", "2X"};
inline constexpr int kSpeedCount = 6;

// Gate lengths a step can have, in steps.
inline constexpr float kGates[] = {0.125f, 0.25f, 0.5f, 0.75f, 0.9f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f, 16.0f, 24.0f, 32.0f, 48.0f, 64.0f};
inline constexpr int kGateCount = 18;

// Chord shapes in 12-TET semitones above the step's note (converted to the
// track's tuning when chosen). REC marks notes played in by live recording.
struct ChordShape { const char* name; int n; int semis[3]; };
inline constexpr ChordShape kChordShapes[] = {
    {"—", 0, {0, 0, 0}}, {"5TH", 1, {7, 0, 0}}, {"OCT", 1, {12, 0, 0}}, {"MAJ", 2, {4, 7, 0}}, {"MIN", 2, {3, 7, 0}},
    {"SUS2", 2, {2, 7, 0}}, {"SUS4", 2, {5, 7, 0}}, {"MAJ7", 3, {4, 7, 11}}, {"MIN7", 3, {3, 7, 10}}, {"DOM7", 3, {4, 7, 10}}};
inline constexpr int kChordShapeCount = 10;
inline constexpr int kChordRec = 255;

// TEMP FADE: how long turning TEMP off takes to glide back, in beats.
inline constexpr float kTempFades[] = {0, 1, 2, 4, 8, 16, 32};
inline constexpr const char* kTempFadeNames[] = {"NOW", "1 BEAT", "2 BEATS", "1 BAR", "2 BARS", "4 BARS", "8 BARS"};
inline constexpr const char* kFlexNames[] = {"OFF", "REPEAT 1/4", "REPEAT 1/8", "REPEAT 1/16", "REPEAT 1/32", "REVERSE", "HALF SPEED", "TAPE STOP", "GATE"};
inline constexpr int kTempFadeCount = 7;

// PRESSURE: how a step leans on its note while it's held, as a finger does on a pad.
// Recorded with the note, or one of these shapes, for playing without pressure pads.
inline constexpr const char* kLeans[] = {"PLAYED", "RISE", "FALL", "SWELL", "WAVES"};
inline constexpr int kLeanCount = 5, kLeanPoints = 32;

struct Step {
  bool on = false;
  bool accent = false;
  int note = 0;                    // a tuning degree, or a MIDI note for SAMPLER; STRIKE uses the row
  std::array<int, kChord - 1> chord{kNoNote, kNoNote, kNoNote};  // more notes, absolute
  int shape = 0;                   // index into kChordShapes, or kChordRec
  float vel = 0.8f;
  int gate = 4;                    // index into kGates
  int span = 0;                    // steps from this one to the end I tapped, or 0: gate says
  int prob = 100;                  // percent
  int cond = 0;                    // index into kConds
  int micro = 0;                   // -12..+12, in 24ths of a step
  int ratchet = 1;                 // 1-8 hits inside the step
  int lean = 0;                    // pressure, percent: 0 = none
  int lean_shape = 0;              // index into kLeans
  std::array<uint8_t, kLeanPoints> curve{};  // PLAYED: what the finger did, across the note
  float pressure(float x) const;   // 0-1, x = how far through the note
  float steps() const { return span > 0 ? static_cast<float>(span) : kGates[std::clamp(gate, 0, kGateCount - 1)]; }  // how long it lasts
};

// A parameter lock: one lane device's parameter held at a value while its step plays.
struct Lock {
  int pos = -1;      // lane position (0 = the source)
  int param = -1;
  int voice = -1;    // STRIKE's per-voice parameters: which voice
  float value = 0;   // 0-1, like a knob
};

// One pattern per track, up to 64 steps. STRIKE uses a row per voice; other
// sources use row 0. Locks belong to the step position, so on STRIKE they
// apply whichever voices play there; a step with locks and no notes is a
// trigless lock, which changes the sound without playing anything.
struct Pattern {
  int length = 16;
  int speed = 3;      // index into kSpeeds
  float swing = 50;   // 50 = straight, 75 = heavy
  std::array<std::array<Step, kSteps>, 8> rows{};
  std::array<std::array<Lock, kLocks>, kSteps> locks{};

  bool has_locks(int s) const;
  const Lock* find_lock(int s, int pos, int param, int voice) const;
  bool set_lock(int s, int pos, int param, int voice, float value);  // false when the step's locks are full
  void clear_lock(int s, int pos, int param, int voice);
  void clear_step(int s);           // every row and every lock at s
  void removed_pos(int pos);   // a device left the lane: drop its locks, shift the ones after it
  void inserted_pos(int pos);  // a device arrived at pos: locks from pos on move up one
  void swapped_pos(int a, int b);
  void replaced_pos(int pos);  // a different device at pos: its old locks no longer mean anything
  float step_beats() const { return 0.25f / kSpeeds[std::clamp(speed, 0, kSpeedCount - 1)]; }
};

// A modulator can move the track's mixer strip too: this place in the "lane", and these settings.
inline constexpr int kMixPos = 2000;
enum MixParam { kMixLevel = 0, kMixPan, kMixFilter, kMixSend };  // kMixSend + n: to track n
// LEAN: how hard the pads are leaned on, moving things. Six have a knob of their own.
// FILTER to the right: closed by that much at rest, and leaning opens it to where its own knob
// is; to the left, leaning closes it. The effects and the send, to the right: only there while
// I lean, and the amount is how much; to the left: always there, and leaning takes them away.
enum LeanTo { kLeanFilter = 0, kLeanEcho, kLeanReverb, kLeanDrive, kLeanGrains, kLeanSend, kLeanTargets };
using LeanSet = std::array<float, kLeanTargets>;  // -1 to 1
inline float held_back(float amount, float lean) { return amount > 0 ? amount * (1 - lean) : -amount * lean; }
inline float let_in(float amount, float lean) { return amount == 0 ? 1.0f : amount > 0 ? amount * lean : 1 + amount * lean; }
enum LeanBy { kLeanPress = 0, kLeanHold, kLeanEither, kLeanByCount };
inline constexpr const char* kLeanByNames[] = {"PRESS", "HOLD", "EITHER"};
inline constexpr const char* kLeanCurves[] = {"SOFT", "EVEN", "HARD"};

struct ModTarget { int pos = -1; int param = -1; float amount = 0; };  // pos = lane position

struct Modulator {
  enum Type { Wave, Random, Follow, Adsr, Seq, Lean } type = Wave;
  static constexpr int kTypes = 5;  // the ones to choose from: LEAN is always the fifth modulator, and only it
  int shape = 0;          // WAVE: sine, triangle, saw, square. LEAN: what counts, see LeanBy
  int rate = 7;           // index into the division list (1/4)
  int curve = 1;          // LEAN: index into kLeanCurves
  float depth = 1.0f;
  bool bipolar = true;
  std::array<ModTarget, kModTargets> targets{};
  // SEQ: one value per step (0-1), stepping at RATE, with optional glide into the next
  std::array<float, kSeqSteps> steps{0.5f, 0.75f, 1.0f, 0.75f, 0.5f, 0.25f, 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 0.75f, 0.5f, 0.25f, 0.0f, 0.25f};
  int seq_len = 16;
  float glide = 0;
  // state
  int seq_pos = 0;
  float phase = 0, out = 0, held = 0, slew = 0, env = 0;  // slew: RANDOM on its way to held
  bool gate = false;
};

inline std::array<Modulator, kMods> fresh_mods() {
  std::array<Modulator, kMods> m;
  m[kLeanMod].type = Modulator::Lean;
  m[kLeanMod].bipolar = false;
  return m;
}

struct MacroTarget { std::string device; int param = -1; float amount = 0; int track = -1; };  // track -1 = every track
struct Macro {
  float value = 0;
  bool latched = false;
  int on_track = -1;  // audio thread: where it was pressed
  std::array<MacroTarget, 4> targets{};
};

struct Mix {
  float level_db = 0, filter = 0, pan = 0;  // filter: -1 lowpass .. 0 off .. +1 highpass
  bool mute = false, solo = false, playing = true, monitor = false;  // solo: while any track is soloed, the others are silent
  std::array<float, kTracks> send{};         // ROUTE: to other tracks' lanes, one period later
};

// What PRESS took off the engine, so LIFT can put it back.
struct Lift { std::shared_ptr<Pattern> pattern; int gen_mode = 0; std::string engine; };
// What the tape was before a press, so LIFT can go on, a layer at a time. It counts only while `top` is what's on the tape:
// a scene change swaps the tape on the audio thread, where nothing may be freed, so the others wait here.
struct Under { dsp::SamplePtr top, audio; double beats = 0; Lift lift; };
inline constexpr size_t kUnder = 8;

// A step's pressure while its note sounds.
struct Leaning { bool on = false; int note = 0; double at = 0, len = 1; Step s; };

// A device another scene uses on this track, waiting for it. One of each kind is enough:
// scenes hold the settings, so changing scene is a matter of moving a few pointers.
struct Spare { std::unique_ptr<dsp::Device> d; bool stale = false; };  // stale: it may still hold an echo from when it last played

// An effect that's switched off, in the chain while a PERFORM pad is held.
struct Lent { const dsp::Device* d = nullptr; int cost = 0; float want = 0, send = 0; int rung = 0; int quiet = 0; };
struct Track {
  std::array<Lent, params::kLaneMax + kPadFxMax> lent{};
  std::vector<std::unique_ptr<dsp::Device>> pad_fx;  // the PAD FX set's own effects: heard while a pad is held, never in the chain
  std::array<int, 16> direct = [] { std::array<int, 16> a{}; a.fill(kNoNote); return a; }();  // notes begun without the arp, so they end without it
  std::vector<Spare> spare;
  // Echoes and reverbs only the last scene had, ringing out. The devices are in spare; these point at them, in chain order.
  struct Tail { dsp::Device* d = nullptr; int age = 0; };
  std::array<Tail, 6> tails{};
  int tail_quiet = 0;
  float key = 60;         // the latest note, for KEYTRK
  int home = -1;          // recording when the scene changed: it sat that out, and is still this scene's part (-1: the playing one's)
  bool joined = false;    // the sound just changed: smooth over the first moment
  float last_l = 0, last_r = 0, seam_l = 0, seam_r = 0;
  std::array<Leaning, 12> leaning{};
  double from = 0;        // the beat its steps count from: where the scene or the take began
  std::array<int64_t, 8> skip{{-1, -1, -1, -1, -1, -1, -1, -1}};  // the step just recorded, already heard, per row
  // A take that isn't as long as anything yet: the pattern grows a bar at a time until it ends.
  bool open = false;
  double take_last = 0;   // beats into it: the last note to begin or be let go
  int take_was = 16;      // the length before
  Tape tape;      // a loop beside the engine (engine/tape.hpp)
  Heard heard;
  Lift lift;
  std::vector<Under> under;
  float tape_gain = 1.0f;
  int hush = 0;   // samples left of fading the engine out after a PRESS
  std::vector<std::unique_ptr<dsp::Device>> lane;  // [0] is the source
  std::vector<bool> bypass;
  Mix mix;
  Pattern pattern;
  std::array<Modulator, kMods> mods = fresh_mods();
  LeanSet lean{};
  std::array<bool, kLeanTargets> lean_added{};  // set_lean put the effect there, so it takes it out again
  std::array<float, kLeanTargets> lean_put{};  // what set_lean turned up to have something to let in, to put back at 0
  float lean_now = 0;                        // how hard this track is leaned on, 0-1, smoothed
  std::array<float, kMixSend + kTracks> mix_mod{};
  float gain_was = 1, lean_filter = 0;       // the mixer moves smoothly inside a period
  std::array<float, kTracks> send_was{};
  dsp::Svf dj_l, dj_r;
  float meter = 0;
  std::array<float, dsp::kBlock> out_l{}, out_r{}, mono{};
  std::array<float, dsp::kBlock> route_l{}, route_r{};  // what other tracks sent here last period
  struct Pending { int note; double at; float vel; bool raw = false; };  // raw: straight to the source, past the arp
  Arp arp;
  int scale = -1;  // into dsp::kScales; -1: not chosen, so minor on SAMPLER and loops, and every note on a synth
  int scale_now() const;
  Gen gen;  // the track's algorithmic sequence, combined with its steps by MODE
  std::vector<Pending> pending_off, pending_on;  // beat times
  // RESAMPLE: what this track's LOOPER or STREAM records from.
  int rec_from = kFromInput;
  std::array<float, dsp::kBlock> tap_l{}, tap_r{};  // the lane's output before the mixer, for other tracks to record
  int64_t lock_k = -1;   // the step (absolute) whose locks are applied now
  bool locked = false;   // any lane device has locks applied
  // The second sound, always in place 1, and the notes the hand is holding down for it.
  struct Joining { bool on = false, in = false, loose = false; int note = 0, as = 0; float vel = 0, press = 0, age = 0; };
  std::array<Joining, 16> joining{};
  std::array<bool, 8> finger{};       // STRIKE: a finger is on this drum, so the pattern can hit it but not lift it
  std::array<float, 8> finger_press{};
  float join_gain = 0, first_gain = 1;
  dsp::Device* second() const { return lane.size() > 1 && lane[1]->spec().kind == params::DeviceKind::Source ? lane[1].get() : nullptr; }
  dsp::Device* source() const { return lane.empty() ? nullptr : lane[0].get(); }
};

struct SceneDevice {
  std::string id;
  bool bypass = false;
  dsp::Settings s;
  dsp::SamplePtr sample;
  dsp::DiskPtr disk;
  dsp::BundlePtr bundle;  // for a synth or an effect from a file
};
struct Scene {
  bool stored = false;
  // per track: the engine and its effects with everything they're set to, what moves them, and the mix
  std::array<std::vector<SceneDevice>, kTracks> devices;
  std::array<std::array<Modulator, kMods>, kTracks> mods{fresh_mods(), fresh_mods(), fresh_mods(), fresh_mods()};
  std::array<LeanSet, kTracks> lean{};
  std::array<ArpSettings, kTracks> arp;
  std::array<Mix, kTracks> mix;
  // What each track plays there: its steps, GEN and tape. Made when the scene is stored,
  // so the audio thread can swap them in and out without allocating.
  std::array<std::shared_ptr<Pattern>, kTracks> steps;
  std::array<Gen, kTracks> gen;
  std::array<Tape, kTracks> tape;
};
// SONG: scenes in order, each for so many bars.
// One track's sound in one scene, as it was before EVERYWHERE changed it.
struct SceneSound {
  int scene = 0, track = 0;
  std::vector<SceneDevice> devices;
  std::array<Modulator, kMods> mods;
  LeanSet lean{};
  ArpSettings arp;
  std::shared_ptr<Pattern> steps;
};
struct SongPart { int scene = 0, bars = 4; };
inline constexpr int kSongMax = 64;

class Engine {
 public:
  Engine();
  void ring_out(Track& tr, dsp::Device* d);      // it leaves the chain, but not the air
  void end_tail(Track& tr, const dsp::Device* d);  // it's wanted elsewhere
  void run_tails(Track& tr, float* l, float* r, int n, const dsp::Ctx& c);
  std::unique_lock<std::mutex> lock() { return std::unique_lock<std::mutex>(m_); }

  // Audio thread. in may be null.
  void render(float* out_l, float* out_r, const float* in_l, const float* in_r, int n);

  // Everything below: UI thread, with lock() held.
  Track& track(int t) { return tracks_[static_cast<size_t>(t)]; }
  const Track& track(int t) const { return tracks_[static_cast<size_t>(t)]; }
  int lane_cost(int t) const;
  int project_cost() const;
  bool can_afford(int extra) const { return project_cost() + extra <= params::kBudget; }
  bool add(int t, std::string_view id, int at = -1);  // an insert at lane position at (1..size), or at the end; false if not allowed
  bool replace(int t, int pos, std::string_view id); // swap the source, or an insert
  bool remove(int t, int pos);                       // inserts only
  bool move(int t, int pos, int dir);                // never into or out of position 0
  void toggle_bypass(int t, int pos);
  // A second sound on the track: an engine that takes notes. "" takes it away again.
  static bool can_join(std::string_view id) { return id == "lattice" || id == "wavetable" || id == "swarm" || id == "sampler" || id.ends_with(".syn"); }
  bool set_second(int t, std::string_view id);
  float join_age(int t, float* press) const;  // the newest held note, for the picture; -1: none
  int fx_count(int t) const;      // effects in the chain, on or off
  bool has_room(int t) const;

  // from_midi: a note that arrived over MIDI, so it isn't sent back out
  void note_on(int t, int note, float vel, bool from_midi = false);
  void note_off(int t, int note, bool from_midi = false);
  void pressure(int t, int note, float p);
  void finger_up(int t, int note);  // the pad is up, though the sound plays on (slices): nothing leans on it now

  void play(int count_in_beats = 0);  // count-in: the metronome counts that many beats first
  void resume();                      // CONTINUE: play from where it stopped
  void stop();
  double count_in_left() const { return preroll_; }
  bool playing() const { return playing_; }
  void tap_tempo(int64_t now_ms);
  float bpm() const { return bpm_; }
  void set_bpm(float b) { bpm_ = dsp::clampf(b, 40.0f, 240.0f); }
  double beat() const { return beat_; }
  double top() const { return top_; }      // the beat this scene began on
  int step_index() const;  // current 1/16 step since play, -1 when stopped
  int track_step(int t) const;
  int64_t track_k(int t) const;  // the absolute step track t is on since PLAY, -1 when stopped  // the step track t is on in its own pattern (length, speed), -1 when stopped

  // Sequencing. STREAM and LOOPER run free and take no steps.
  static bool sequenced(const dsp::Device* src);
  static bool takes_second(const dsp::Device* src);  // synths and SAMPLER. STRIKE never: its drums answer a held or leaned-on pad themselves
  // GEN PRINT: write the pass that's playing (or the first, when stopped) into plain
  // steps, as GEN and MODE play it, then turn GEN off. Returns GEN hits written.
  int print_gen(int t);
  bool fill = false;     // FILL conditions (Step view B3, or STRIKE's FILL pad)
  bool seq_rec = false;  // SEQ RECORD: pads write notes, knob moves write locks, while playing
  // Live recording, quantized to the nearest step of the track's pattern.
  void record_note(int t, int note, float vel);
  void record_release(int t, int note);
  void record_lock(int t, int pos, int param, int voice, float value);
  // How long a first take is: AUTO loops the pattern for drums and runs on for the rest.
  enum { kRecAuto = 0, kRecLoop, kRecPlayed };
  int rec_length = kRecAuto;
  // CAPTURE: what was played on the focused track while the song went by, remembered without recording. It forgets
  // when I move to another track, when PLAY starts again, when the scene or the sound changes, and once it's kept.
  int capture_count() const { return static_cast<int>(cap_.notes.size()); }
  int capture_track() const { return cap_.t; }
  bool capture_held() const { for (const auto& n : cap_.notes) if (n.off < 0) return true; return false; }
  int64_t capture_changes() const { return cap_.changes; }
  void capture_forget();
  int capture(int t);          // into the track's steps, as if SEQ RECORD had been on. How many notes; 0: nothing to keep
  bool runs_on(int t) const;   // would a take started now on this track run on?
  void end_take(int t);        // it's as long as what was played: 1, 2, 4 or 8 bars
  void hear_locks(int t, int step) { apply_locks(track(t), step); }  // a step held while stopped: its own sound
  void release_locks(int t);  // drop applied locks (stop, edits)

  // scenes
  void store_scene(int i);
  void recall_scene(int i);                // applies at once
  void cue_scene(int i);                   // applies at the next bar (launch quantize)
  void clear_scene(int i) { scenes_[static_cast<size_t>(i)] = Scene{}; stock(); }
  void stock();                            // have a device waiting for every one the scenes use, and no others
  // The focused sound in every scene. before: what it replaced, for undo. Returns how many
  // scenes took it; over: how many had no DSP left for it.
  int everywhere(int t, std::vector<SceneSound>* before, int* over);
  void put_back(const std::vector<SceneSound>& was);
  SceneSound sound_of(int t);              // the focused scene's sound on a track, for undo
  void restore(const SceneSound& s);
  // LEAN's own six. Turning one up switches its effect on if it was off; false: no DSP for it.
  bool set_lean(int t, int to, float amount);
  // Housekeeping for the UI thread: recordings that need a copy, spares that need clearing.
  dsp::SampleSource* to_settle();
  bool stale_spare(int* t, std::string* id) const;
  std::unique_ptr<dsp::Device> freshen(int t, std::unique_ptr<dsp::Device> d);
  void settle_all();                       // recordings, all at once with the lock held (before saving)
  int made_late = 0;                       // devices the audio thread had to make itself: should stay 0
  // You're always in a scene, and what changes belongs to it: leaving it for another one
  // keeps its sounds, steps and tape as they are now. (Not while TEMP or MORPH have hold
  // of the settings: those are meant to go away again.)
  void keep_scene();
  const Scene& scene(int i) const { return scenes_[static_cast<size_t>(i)]; }
  Scene& scene(int i) { return scenes_[static_cast<size_t>(i)]; }  // for files
  void set_playing_scene(int i) { playing_scene_ = i; }
  std::vector<SongPart> song;            // at most kSongMax; plays when song_on
  bool song_on = false;
  bool song_loop = false;                // the part that's playing goes round
  int song_begin = 0;                    // the part the next PLAY begins with
  void song_jump(int part);              // from the next bar, or where the next PLAY begins
  int song_jumping() const { return song_jump_; }  // -1: nowhere
  void song_edit(int at, bool gone);     // a part was put in at this place, or taken out
  float song_seconds(bool left) const;   // the whole song, or what's left of it
  int focus = 0;                         // the track the panel is on: where a macro may switch an effect in
  int macro_works(int m) const;          // 0 there's no DSP left for it, 1 it comes in while held, 2 it's on already
  // The set the PAD FX pads play. Its effects are made without the lock, swapped in with it, and the old ones freed without it.
  struct PadRack { int set = 0; std::array<std::vector<std::unique_ptr<dsp::Device>>, kTracks> fx; };
  static PadRack make_pads(int set);
  void swap_pads(PadRack& r);
  int pad_set() const { return pad_set_; }
  int late() const { return late_.load(std::memory_order_relaxed); }  // periods that went silent waiting for the lock
  int song_pos() const { return song_pos_; }
  int song_left() const { return song_left_; }  // bars left of this part
  std::array<dsp::SamplePtr, 32> sweep();  // tapes let go of on the audio thread, to be freed on another
  // Record the main output from the next PLAY; STOP, or the song's end, finishes it.
  bool main_armed = false;
  void morph(float t);                     // 0 = playing scene, 1 = cued scene; at 1 the cue takes over
  bool scene_changed();                    // would opening the scene I'm in undo anything?
  void uncue() { cued_scene_ = -1; }       // stay on this one
  bool scene_stored(int i) const { return scenes_[static_cast<size_t>(i)].stored; }
  int playing_scene() const { return playing_scene_; }
  int cued_scene() const { return cued_scene_; }

  std::array<Macro, kMacros>& macros() { return macros_; }

  // TEMP: a snapshot to go back to, at once or faded over TEMP FADE
  void store_temp();
  void recall_temp();
  bool temp_fading() const { return temp_fading_; }
  int temp_fade = 0;  // index into kTempFades

  // SEQ RECORD: the main output into memory; the UI reserves the space first,
  // so the audio thread only ever appends without allocating.
  void start_main_record(size_t max_frames);
  void stop_main_record(std::vector<float>& l, std::vector<float>& r);
  void stop_main_hold() { main_rec_ = false; main_armed = true; }  // ready, waiting for PLAY
  bool main_recording() const { return main_rec_; }
  bool main_full() const { return main_full_; }  // it ran out of room and stopped by itself: it still has to be saved
  // Each track into a file of its own beside it: after its fader, before MAIN, so together they're the mix.
  std::array<dsp::SinkPtr, kTracks> stems{};
  std::array<float, kTracks> stem_peak{};
  // With the mix's own OTT, EQ, compressor and limiter on them too (dsp::MixTrace says how), or without.
  bool stems_mixed = true, make_stems = false;  // make_stems: they're wanted in stem_l and stem_r with nothing recording (EXPORT)
  std::array<std::array<float, dsp::kBlock>, kTracks> stem_l{}, stem_r{};
  float rec_seconds() const { return static_cast<float>(rec_l_.size()) / dsp::kSr; }
  int launch_quantize = 0;  // 0 = 1 bar, 1 = 1 beat, 2 = off (SHIFT + pad 10)
  float main_db = 0, main_comp = 0.2f, main_limit = 0, main_volume = 0.8f;  // MAIN VOLUME is a knob, so the app does the volume
  dsp::MainTone main_tone;     // MIX, MAIN: EQ, bass, width and warmth on everything
  std::string main_name = "FLAT";  // the preset it came from
  float load() const { return load_.load(); }     // measured DSP load, 0-1 of the period
  // One core, or the tracks shared between three. Not with the lock held: it starts threads.
  void set_cores(int n);
  int cores() const { return cores_ ? 3 : 1; }
  struct Tally { double sum = 0; int periods = 0, over = 0; float worst = 0; } tally;  // how long periods took since it was last cleared, 1 being all the time there is

  // METRONOME (SHIFT + TAP TEMPO): a click on every beat while playing and during a count-in
  bool metronome = false;
  float metro_level = 0.5f;
  // INPUT CONFIG (SHIFT + SAMPLE): what the input is and how loud
  int input_mode = 0;          // 0 stereo, 1 left only, 2 right only, 3 left + right summed to mono
  float input_gain_db = 0;
  // REC QUANTIZE (SHIFT + pad 10): live-recorded notes snap to the nearest step, or keep their timing as NUDGE
  int key_root = -1;  // the song's root, once ALL TRACKS has set one: 0-11, C first
  bool rec_quantize = true;
  // RECALL (SHIFT + SAMPLE RECORD): the last 25 s of input, always kept
  static constexpr int kRecallSeconds = 25;
  bool take_recall(std::vector<float>& l, std::vector<float>& r) const;  // false: nothing above silence
  // FLEX BEAT (SHIFT + PAD FX): time effects on the main output while held
  enum Flex { kFlexOff = 0, kFlexRepeat4, kFlexRepeat8, kFlexRepeat16, kFlexRepeat32, kFlexReverse, kFlexHalf, kFlexStop, kFlexGate, kFlexCount };
  void flex(int mode);  // kFlexOff to let go
  int flex_mode() const { return flex_; }

  // MIDI out: what the engine plays, queued for the MIDI thread. Written with the engine
  // lock held (UI and audio threads take turns), read by the MIDI thread without it.
  enum Sync { kSyncOff = 0, kSyncClock, kSyncMtc };
  static constexpr int kMtcFps = 30;  // what MTC out runs at (30, non-drop)
  struct MidiCfg {
    std::array<int, kTracks> channel{{0, 1, 2, 3}};  // each track's channel, 0-15
    int notes_out = 0;     // 0 off, 1 notes you play, 2 those and the sequencer's
    int clock_out = kSyncOff;
    int clock_in = kSyncOff;  // CLOCK: tempo, transport and position come from outside; MTC: transport and position
  } midi;
  struct MidiOut { uint8_t b[10]{}; uint8_t n = 0; };  // 10: an MTC full frame, the longest thing sent
  bool pop_midi(MidiOut& m);
  void pitch_bend(int t, float x);       // -1 to 1
  void locate(double beat);              // move the song to a position, playing or not
  // Following an outside clock: how much faster (or slower) than its own tempo the song
  // runs, to close a small gap without skipping steps. 1 when following nothing.
  void set_trim(double x) { trim_ = x; }
  static bool beside(const Pattern& pat, int step, GenStep& g);
  static void in_key(const Track& tr, GenStep& g);  // GEN's notes, moved to the nearest in the scale I chose
  int midi_note(int t, int note) const;  // a track's note as a MIDI note number
  float main_meter() const { return main_meter_; }
  const dsp::Ott& ott() const { return ott_; }
  const dsp::Scope& main_scope() const { return main_scope_; }

  // TAPE. press() does it in one go; the App does the slow middle part without the lock,
  // so the music doesn't stop: take (locked), make (not), done (locked).
  struct Pressing {
    int t = 0;
    double beats = 0, end = 0, bpm = 120, old_beats = 0, made_beats = 0;
    int64_t from = 0, last = 0;
    float level = 1;
    const Heard* heard = nullptr;
    dsp::SamplePtr old, made;
  };
  int press_bars = 0;                    // 0: worked out from the steps, or the tape already there
  double press_beats(int t, double* end = nullptr) const;
  bool press_take(int t, Pressing& p);   // false: nothing kept yet
  static bool press_make(Pressing& p);   // false: only silence
  void press_done(Pressing& p);
  bool press(int t);
  bool lift(int t, bool* steps_back = nullptr);
  void load_tape(int t, dsp::SamplePtr s, int bars);
  void clear_tape(int t);
  bool has_steps(const Track& tr) const;
  void cycle_rec_from(int t);  // INPUT → the other tracks → MAIN → INPUT

  // NEW TRACKS: no effects, or the four every track used to have, all off.
  static inline bool classic_tracks = false;
  void dress_tracks(bool all = false);   // the setting changed: tracks with no sound yet follow it, or every track without effects

 private:
  void init_default_project();
  void run_sequencer(double from, double to);
  void apply_modulation(int n);
  void apply_scene(const Scene& s, const Scene* b, float t);
  void src_on(Track& tr, int note, float vel);   // every note into a track's sounds goes through these
  void src_off(Track& tr, int note);
  void src_all_off(Track& tr);
  void run_second(Track& tr, int n);
  void run_lean(Track& tr, int n);
  void set_lane(Track& tr, const std::vector<SceneDevice>& want);
  void change_scene(int i, double at);
  void song_scene(int i, double at);  // the song's own: a part that uses the scene I'm in keeps what I've changed
  void song_at(double beat);
  void grow_take(Track& tr, int64_t k);
  void lean(Track& tr, const Step& s, int note, double at, double len);
  void run_leans(double at);
  void lean_on(Track& tr, int note, float p);

  std::mutex m_;
  std::array<Track, kTracks> tracks_;
  std::vector<Scene> scenes_{static_cast<size_t>(kScenes)};  // on the heap: 128 of them are megabytes
  std::array<float, dsp::kBlock> main_prev_l_{}, main_prev_r_{};  // last period's main output (RESAMPLE from MAIN)
  Scene temp_, temp_from_;
  bool temp_fading_ = false;
  float temp_t_ = 0;
  Scene capture();
  bool main_rec_ = false, main_full_ = false;
  std::vector<float> rec_l_, rec_r_;
  std::array<Macro, kMacros> macros_{};
  int playing_scene_ = 0, cued_scene_ = -1;
  bool morphed_ = false, arrived_ = false;  // arrived_: MORPH got there; the fader has to come back before it leaves again
  int song_pos_ = 0, song_left_ = 0, song_jump_ = -1;
  double top_ = 0;
  void song_start();
  void lend(Track& tr, std::string_view id, float want);
  bool lend_this(Track& tr, dsp::Device& d, float want);
  int pad_set_ = 0;
  void run_lent(Track& tr, dsp::Device& d, float* l, float* r, int n, const dsp::Ctx& c);
  void song_bar(double at);
  std::array<dsp::SamplePtr, 32> trash_;
  void drop(dsp::SamplePtr& s);
  void drop(dsp::BundlePtr& b);
  static constexpr int kLeanRes = 8;     // pressure readings a step, while recording
  struct RecNote { int t = -1, note = 0, row = 0, step = 0; double start = 0; int n = 0; uint8_t p = 0; std::array<uint8_t, kSteps * kLeanRes> press{}; };
  void hold_press(RecNote& r);
  struct CapNote { int note = 0; float vel = 0; double on = 0, off = -1; };
  struct CapPress { size_t which = 0; double at = 0; float p = 0; };
  struct Captured { int t = -1; int64_t changes = 0; std::vector<CapNote> notes; std::vector<CapPress> press; } cap_;  // room for them is made at the start: forgetting never frees
  void capture_note(int t, int note, float vel);
  void capture_off(int t, int note);
  std::array<RecNote, 16> rec_open_{};   // notes being held while recording
  std::array<int64_t, kTracks> rec_k_{};  // the absolute step last written per track (for chords)
  void apply_locks(Track& tr, int step);
  // Notes into a track go through its arp when it's on; raw ones (the arp's own) don't.
  void play_on(Track& tr, int note, float vel);
  void play_off(Track& tr, int note);
  void run_pending(double from, double to);
  void run_arps(double from, double to);
  double free_ = 0;  // a clock that runs when stopped too, for the arp
  std::vector<ArpEvent> arp_events_;
  float bpm_ = 92.0f;
  double beat_ = 0;
  bool playing_ = false;
  int64_t taps_[4] = {};
  int ntaps_ = 0;
  dsp::Follower main_env_;
  float limit_now_ = 0;
  dsp::MainEq main_eq_;
  dsp::MixTrace trace_;
  std::array<dsp::Ott, kTracks> stem_ott_;
  std::array<dsp::MainEq, kTracks> stem_eq_;
  dsp::Ott ott_;
  dsp::Scope main_scope_;
  float main_meter_ = 0;
  std::atomic<float> load_{0};
  struct Turn { dsp::Ctx c; const float *in_l = nullptr, *in_r = nullptr; double beats = 0; int n = 0; bool counting = false, any_solo = false, shared = false; };
  void render_track(int t, const Turn& u);
  static void pin(bool one);
  struct Was { std::array<float, dsp::kBlock> mono{}, tap_l{}, tap_r{}; };
  std::array<Was, kTracks> was_{};  // with several cores: last period's, for a track that listens to a later one
  std::unique_ptr<Cores> cores_;
  bool pinned_ = false;
  std::atomic<int> late_{0};
  float end_l_ = 0, end_r_ = 0;  // the last sample out
  bool back_in_ = false;
  std::array<float, dsp::kBlock> zeros_{};
  static void play_tape(Track& tr, float* l, float* r, int n, double beat, double beats);
  void emit(int t, int note, float vel, bool on, bool by_hand);
  void emit_raw(uint8_t a, uint8_t b = 0, uint8_t c = 0, uint8_t n = 1);
  void emit_bytes(const uint8_t* b, uint8_t n);
  void out_off(int t);                   // note off for everything this track still holds on outside gear
  void settle();                         // let go of what the clock left sounding, before it jumps
  void sync_start(uint8_t transport);    // tell what follows us that the song runs from here
  std::array<std::array<uint8_t, 128>, kTracks> out_held_{};  // the channel (+1) each sounding note went out on
  double trim_ = 1, mtc_s_ = 0;
  std::array<MidiOut, 2048> midi_q_{};
  std::atomic<uint32_t> midi_w_{0}, midi_r_{0};
  bool by_hand_ = false;
  double preroll_ = 0;
  int click_left_ = 0;
  float click_hz_ = 1000, click_ph_ = 0;
  std::vector<float> recall_l_, recall_r_;
  size_t recall_w_ = 0;
  bool recall_full_ = false;
  int flex_ = 0;
  std::vector<float> flex_l_, flex_r_;
  size_t flex_w_ = 0;
  double flex_at_ = 0, flex_read_ = 0, flex_speed_ = 1;
  int flex_len_ = 0;
  dsp::Rng rng_{8};
};

// A short sample generated at start-up, so SAMPLER and STREAM make sound on a fresh unit.
dsp::SamplePtr make_init_sample();
dsp::SamplePtr start_sample(std::string_view id);  // what an engine that plays one has before you choose
// A new synth or effect that plays samples starts with something to hear, or with what the last one had under the same names.
void fill_slots(dsp::Device& d, const dsp::Device* was = nullptr);

}  // namespace magpie::engine
