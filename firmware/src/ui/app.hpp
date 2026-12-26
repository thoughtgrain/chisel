// MAGPIE's user interface: turns panel events into engine changes and the
// engine's state into a screen model, button lights and pad colours.
//
// The screens follow the interaction design (docs/04-navigation.md), built on the
// stock MPC Sample's own grammar:
//   SAMPLE = SOUND (home: the pads play the focused track), KNOB FX = EFFECTS,
//   PAD FX = PERFORM, SEQ = SCENES (SHIFT = STEPS), MUTE = MIX,
//   SAMPLE RECORD = RECORD, SAMPLE SELECT = BROWSE.
// A button does what's printed on it; SHIFT + a control does what's printed under
// it. PAD BANK picks the track. K1-K3 edit three settings, SHIFT + K1-K3 the next
// three; B1/B2, the ENCODER and −/+ turn pages or step through things.
// CHOP, 16 LEVELS and NOTE REPEAT light up and change how the pads play.
#pragma once
#include <cctype>
#include <atomic>
#include <set>
#include <thread>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/engine.hpp"
#include "engine/files.hpp"
#include "engine/midi_router.hpp"
#include "hal/surface.hpp"
#include "modules/module.hpp"
#include "ui/screen.hpp"
#include "ui/speak.hpp"

namespace magpie {

enum class View { Sound, Effects, Perform, Scene, Step, Mix, Record, Project, Browser };
// What the knobs show on the SOUND screen while a pad-play mode is lit.
enum class Panel { None, Chop, Levels, Arp };

inline std::string shouted(std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }  // for the screen

class App {
 public:
  enum class Takeover { Catch, Scaled, Instant };
  App(engine::Engine& e, surface::Port& out);
  ~App() { bounce_stop_ = export_stop_ = true; for (auto* t : {&saving_, &bouncing_, &exporting_}) if (t->joinable()) t->join(); }

  void start();
  void shutdown();
  void handle(const surface::Event& ev, int64_t now_ms);
  void housekeeping();
  void tick(int64_t now_ms);           // timers, note repeat, lights; call every frame
  screen::Model model();               // takes the engine lock
  void guard(bool on) { guard_ = on; }  // off for tests, which press things faster than hands can
  void take_knobs(Takeover how) { take_knobs_ = how; }
  void note(const std::string& s) { say(s, 4000); }  // something to know from before the first screen
  void trace(bool on) { trace_ = on; }
  void power_pressed();                     // POWER: asks, and again means yes
  bool switch_off() const { return off_; }  // quit_requested(), and then the unit goes off
  void slices_to_steps_for_test() { slices_to_steps(); }
  void open_export_for_test() { open_export(); }
  void autosave(bool on) { autosave_ = on; }  // the unit turns it on; tests and the simulator don't write unless they ask
  struct PadLook { uint32_t rgb = 0; int tier = 0; };  // tier: 0 off, 1 low, 2 mid, 3 full
  std::array<PadLook, 16> pad_lights() { return pad_looks(); }  // engine lock held
  int moves() const { return moves_; }  // say on stderr what moved the screen, and why (last-run.log on a unit)
  bool quit_requested() const { return quit_; }
  // A .syn or .efx as text, straight onto the focused track: for the browser. "" when it's
  // playing, or what's wrong with it ("4 · I DON'T KNOW NITE", the line first).
  // Speaking on or off, and the last thing said with how many there have been (so a page knows it's new).
  void set_speak(bool on) { auto g = e_.lock(); midi_.speak = on; speaker_.from_the_top(); }
  const std::string& spoken() const { return spoken_; }
  int spoken_count() const { return spoken_n_; }
  std::string try_module(const std::string& file, const std::string& text);

  // for tests and the simulator
  View view() const { return view_; }
  bool help() const { return help_; }
  int track() const { return t_; }
  int pos() const { return pos_; }
  Panel panel() const { return panel_; }
  std::string overlay() const { return overlay_; }
  bool flex_page() const { return flex_page_; }
  int scene_cursor() const { return scene_cur_; }
  int levels_type() const { return levels_type_; }

  // External MIDI: the MIDI thread hands incoming messages to this, with the engine
  // lock held. The App keeps it told which track has focus and which macro is picked.
  engine::MidiRouter& midi() { return midi_; }
  // Settings kept on the card (MAGPIE/settings.txt): MIDI CONFIG, takeover, metronome,
  // input. Loaded at start, saved whenever a settings page changes something.
  void load_settings();
  void save_settings();

  static constexpr int64_t kQuitHoldMs = 1000;

 private:
  // Catch (docs/04-navigation.md): a knob or the fader changes a value only once it has
  // reached it, so nothing ever jumps. One rule for every view.
  struct Pickup { const void* target = nullptr; int idx = -1; float last = -1; bool locked = false; float cur = 0; float val = 0; };
  struct KnobTarget { const void* key = nullptr; int idx = 0; float cur = 0; };  // cur: the value now, 0-1
  struct ListState {
    enum class Mode { None, Source, Insert, Add, Browser, Project, Menu, Settings, Presets, Main, Tuning, Table, Recover, Power, Export, Name, Pads } mode = Mode::None;
    std::vector<std::string> items, notes, ids;
    std::vector<int> flags;
    int index = 0, pos = 0;
    std::string title;
  };
  // An undo entry: a device's settings before an edit, or (PRINT) the whole pattern
  // and GEN's MODE before it was printed.
  struct Edit {
    int t = 0, pos = 0; std::string id; dsp::Settings before;
    std::shared_ptr<engine::Pattern> pattern; int gen_mode = 0;
    std::shared_ptr<engine::SceneSound> sound;  // LEAN: the track's whole sound, since a knob can switch an effect on
    std::array<float, engine::kTracks> sends{};
    std::shared_ptr<engine::Gen> gen; std::shared_ptr<engine::Mix> mix; bool tape = false;  // ERASE: with the sound and the pattern, a whole track
    std::shared_ptr<std::vector<engine::SceneSound>> sounds;  // EVERYWHERE: what the other scenes had
    const char* what = "PRINT";  // what the pattern undo undoes
    bool lift = false;           // a press to tape
  };

  // input
  void button(surface::Button b, bool down, int64_t now);
  void pad(int pad, bool down, int value, int64_t now);
  void pad_pressure(int pad, int value);
  void absolute(surface::Control c, int value);
  void encoder(int delta);
  void encoder_push();
  void b_button(int i);
  void minus_plus(int dir);
  void step_through(int dir);  // the ENCODER and −/+: pages, the chain, steps, scenes, tracks
  void set_view(View v);
  void set_track(int t);
  void sound_first();
  void bank_to_sound();
  void say(std::string s, int64_t ms = 1500);
  void explain(const std::string& id, const std::string& title);  // HELP: takes the lock
  bool shift() const { return held_[static_cast<size_t>(surface::Button::Shift)]; }

  // Pages of six: K1-K3 reach three settings, SHIFT + K1-K3 the next three.
  static constexpr int kPerPage = 6;
  int slot(int col) const { return (shift() ? 3 : 0) + col; }       // 0-5 on the page
  std::vector<int> plist(const dsp::Device* d) const;                // a device's settings in order
  int dev_pages(const dsp::Device* d) const;
  int dev_param(const dsp::Device* d, int col) const;                // -1: nothing on that knob
  void fill_six(screen::Model& m, const std::vector<screen::Cell>& cells, int page);

  // the focused device: the engine on SOUND, the selected slot on EFFECTS
  dsp::Device* dev();
  int page(const dsp::Device* d) const;
  std::string page_key(const dsp::Device* d) const;
  void open_list(ListState::Mode mode);
  void list_select();
  void effects_slot(int pos);
  void erase_lane(int pos);
  void copy_paste();
  void begin_edit(dsp::Device* d);
  void undo(bool redo);
  std::optional<KnobTarget> knob_target(int col);  // nullopt: nothing to catch (relative, or no target)
  std::optional<KnobTarget> fader_target();
  std::optional<KnobTarget> arp_knob_target(int col);
  std::optional<KnobTarget> step_knob_target(int col);
  bool catches(Pickup& p, const KnobTarget& k, float& pos01, Takeover how);
  void turn_param(dsp::Device* d, int idx, float pos01);
  void map_turn(int col, float delta);  // a modulator pad held on EFFECTS: the knob sets how much it moves this

  // screens: pads, models, lights (views.cpp)
  void sound_pad(int pad, bool down, float vel);
  void effects_pad(int pad, bool down);
  void scene_pad(int pad, bool down);
  void perform_pad(int pad, bool down, float vel);
  void mix_pad(int pad, bool down);
  void record_pad(int pad, bool down);
  void step_pad(int pad, bool down, bool push = false);
  void sound_model(screen::Model& m);
  void effects_model(screen::Model& m);
  void panel_model(screen::Model& m);
  void toggle_panel(Panel p);
  // STEPS and the SEQ modulator (step_view.cpp)
  bool step_sequenced();
  int step_row() const;
  bool step_plays(int s, int pos) const;     // a sound of this one begins there: this drum, or for an effect, any of them
  int held_from(int s) const;                // the step whose note is still sounding there, -1: none
  std::string step_text(int s) const;        // what's on a step, in a few letters                         // the pattern row being edited (STRIKE voice, else 0)
  engine::Step& sel_step();
  int lock_voice(const dsp::Device* d, int idx) const;
  void step_knob(int col, float pos01, float delta);
  void step_encoder(int delta);
  void step_b(int i);
  void step_minus_plus(int dir);
  void step_model(screen::Model& m);
  void set_chord(engine::Step& st, int shape);
  void mod_seq_pad(int pad, bool down, float vel);
  // the arp's settings (arp_view.cpp)
  void arp_knob(int col, float pos01);
  void arp_model(screen::Model& m);
  // GEN on STEPS (gen_view.cpp)
  std::string gen_text(int i, int value) const;
  void start_gen();
  bool gen_drums() const { const auto* s = e_.track(t_).source(); return s && s->id() == "strike"; }
  int gen_index(int slot) const;  // which of GEN's settings a knob has: drums have fewer, in an order of their own
  int gen_pages() const { return gen_drums() ? 3 : 4; }
  int gen_split() const { return gen_drums() ? 1 : 2; }  // the first page of FEEL
  void gen_knob(int col, float pos01, float delta);
  void gen_model(screen::Model& m);
  void looper_or_stream_rec(dsp::Device* s, std::unique_lock<std::mutex>& g);
  void shift_pad(int pad);
  int keys_note(int pad) const;
  std::string note_name(int note) const;   // C3 where the tuning has twelve notes, or its degree
  void set_scale(int i);
  screen::Model view_model();
  void fill_help(screen::Model& m);
  std::string help_text(const std::string& id, const screen::Model& base);
  std::array<PadLook, 16> pad_looks();
  void update_lights();
  void fader(int value);
  // settings pages and the MENU (settings_view.cpp)
  enum class Page { Midi, Input, Metronome, Ease };
  struct Setting {
    std::string label;
    int count = 0;                       // 0: an action, done with push or B3
    std::function<int()> get;
    std::function<void(int)> set;        // for an action: do it
    std::function<std::string(int)> text;
  };
  std::vector<Setting> settings(Page p);
  void open_settings(Page p);
  int envelope_page(const dsp::Device* d) const;  // -1: it has none
  bool on_envelope(const dsp::Device* d) const;
  void open_envelope();
  // Reading the screen aloud (ui/speak.hpp): over MIDI to the companion page, or straight to the browser.
  void speak_next();
  std::string beside_cursor() const;  // what the cursor is on when it's only a picture. Engine lock held
  bool step_edit_ = false;     // STEP EDIT (SHIFT + SEQ): one step in detail; the pads pick it
  bool bank_used_ = false;  // PAD BANK was held to pick a track, so letting go doesn't move on another
  bool fx_down_ = false, fx_used_ = false;  // KNOB FX held in EFFECTS: a pad picks a slot, and letting go without one comes home
  std::array<bool, 16> fx_pad_{};           // pads that went down as slots, not notes
  int replace_ask_ = -1;       // RECORD: the track whose engine a second tap would swap for a LOOPER
  int64_t replace_at_ = 0;
  int64_t turned_at_ = -100000;               // when K1-K3 last really moved
  int64_t quiet_at_ = -100000;                // and when it counts as over
  std::array<std::array<int, 2>, 3> turn_from_{{{-1, -1}, {-1, -1}, {-1, -1}}};  // the last two values of each
  std::array<bool, surface::kButtonCount> stray_{};
  bool stray(const surface::Event& ev, int64_t now);
  // The buttons that take me somewhere act when they're let go, and not at all if something else happened meanwhile: a finger
  // resting on PAGE - while another hand turns K1 must not take K1's setting away.
  struct Tap { bool down = false, spoiled = false, shift = false, erase = false, doubt = false; int64_t at = 0; };
  std::array<Tap, surface::kButtonCount> taps_{};
  bool deferred(const surface::Event& ev, int64_t now);
  std::array<std::string, 3> turning_{};       // what each knob had hold of when its turn began
  std::array<int64_t, 3> turning_at_{-100000, -100000, -100000};
  // The panel sends things nobody did. Turning a knob or hitting a pad shakes it, and other
  // firmwares for the MPC Sample found the same (docs/11-building.md): so a press has to last, a
  // pad has to be hit, and a knob's reading has to make sense.
  bool phantom(const surface::Event& ev, int64_t now);
  bool whole(int64_t down_at, int64_t now) const { return !guard_ || (now - down_at >= 12 && now - down_at <= 4000); }
  std::map<std::string, int> phantoms_;     // what was left out, counted for last-run.log
  struct Reading { int last = -1, held = -1, dir = 0; int64_t at = -100000; };
  std::array<Reading, 4> readings_{};       // K1-K3 and the fader
  struct Light { int vel = 0; int64_t at = -100000; };
  std::array<Light, 16> light_{};           // a hit too light to count, until pressure says there was a finger behind it
  std::array<int, 16> perform_on_{};        // PERFORM: a pad that's down, and what it holds (0 nothing, 1 a macro or an action, 2 FLEX), wherever I am when it comes up
  int perform_t_ = 0;
  void let_go_of_perform(int pad);
  std::array<bool, 16> pad_out_{};          // pads whose hit was left out: so is the rest of it
  std::array<bool, surface::kButtonCount> pressed_{};  // a release with no press before it is nothing
  int64_t bank_at_ = 0, push_at_ = 0, shook_at_ = -100000, fx_at_ = 0;  // the last: when a pad was last hit or let go
  bool bank_doubt_ = false;                 // PAD BANK or KNOB FX went down along with a pad: maybe the hit did it, so it changes what no pad does
  // Is it still held? A press the panel made up is never let go, so a hold runs out unless it's being used
  bool held_for_pads(bool doubt, int64_t down_at, int64_t now) const { return !guard_ || (!doubt && now - down_at >= 12 && now - down_at <= 4000); }
  bool bank_held(int64_t now) const { return held_[static_cast<size_t>(surface::Button::PadBank)] && held_for_pads(bank_doubt_, bank_at_, now); }
  int shift_job_ = 0;                       // SHIFT + pad: the pad that's down, whose job runs when it's let go
  int64_t shift_job_at_ = 0;
  std::string place() const;                   // the screen, track, page and device the knobs reach
  bool turned_ = false;     // this event was a real turn of K1-K3
  int64_t pad_at_ = -100000, leaned_at_ = -100000;  // the last hit, and the last pressure from a held pad
  int64_t nudge_at_ = -100000; int nudge_ = 0;      // the ENCODER's last click while a pad is held, and which way
  bool guard_ = true;
  int shown_page() { auto g = e_.lock(); return view_ == View::Sound || view_ == View::Effects ? page(dev()) : 0; }
  bool trace_ = false;
  int moves_ = 0;
  bool shift_turned_ = false;  // a knob has moved since SHIFT went down: in SOUND the pads play
  bool map_latch_ = false;   // SHIFT + B2: mapping stays on until B2 is pressed again
  bool large_ = false;       // TEXT SIZE
  int pad_touch_ = 1;        // PAD TOUCH: 0 light, 1 as it comes, 2 firm
  float touch_curve(int value) const;
  Speaker speaker_;
  std::string spoken_;
  int spoken_n_ = 0;
  int64_t input_at_ = 0, spoke_at_ = 0;
  void measure_next();  // MEASURE DSP: one device a tick, so the panel keeps answering
  int measuring_ = -1;
  void compare_cores();  // COMPARE CORES: the song on one core, then on three, and how long each took
  void compare_next();
  int comparing_ = -1, compared_from_ = 1;
  int64_t compare_at_ = 0;
  std::array<std::string, 2> compared_{};
  std::string measured_;
  void draw_wave();
  void envelope_picture(screen::Model& m);
  std::array<float, 150> behind_lo_{}, behind_hi_{};  // what's behind the envelope, and what it was made from
  std::vector<float> behind_key_;
  std::string behind_id_;
  const void* behind_of_ = nullptr;
  struct LoopWas { const dsp::Device* d = nullptr; float speed = 0, level = 0; int pad = 0; };  // a loop before 16 LEVELS moved it
  std::array<LoopWas, engine::kTracks> loop_was_{};
  void loop_level(int p);
  void end_loop_levels();
  void toggle_settings(Page p);  // the same button closes it
  void refresh_settings();               // the list's values, after a change
  void settings_step(int dir);           // B2/B3 and push: the selected setting's next value
  void settings_knob(float pos01);       // K1: the selected setting, directly
  void open_menu();
  void menu_select(int i);
  void recall_take();                    // SHIFT + SAMPLE RECORD
  void next_tuning();
  // TOUCH: SOUND's last page on engines that have it. TAPE: the focused track's loop.
  bool on_touch(const dsp::Device* d) const;
  std::vector<screen::Cell> device_cells(const dsp::Device* d) const;
  void open_touch();
  // 2ND: a second sound that comes in when a note is held or leaned on (second_view.cpp)
  bool on_second(const dsp::Device* d) const;
  bool has_second_page(const dsp::Device* d) const;
  std::vector<screen::Cell> second_cells() const;
  std::optional<KnobTarget> second_target(int k);
  void second_knob(int k, float pos01);
  void second_visual(dsp::Visual& v);
  void open_second();
  // LEAN: what pressure moves (lean_view.cpp)
  bool has_lean_page(const dsp::Device* d) const;
  bool on_lean(const dsp::Device* d) const;
  std::vector<screen::Cell> lean_cells() const;
  void lean_knob(int k, float pos01);
  void lean_picture(screen::Model& m);
  void open_lean();
  std::string target_text(const engine::ModTarget& tg) const;
  void map_mix(int k, float delta);      // MIX, B2 held: the selected modulator moves this strip's setting
  void choose_second(int kind);
  // Presets (preset_view.cpp): the list plays each one as it's turned to.
  void open_presets();
  void open_chains();
  void hear_chain();
  struct OwnChain { std::string name, file; std::vector<engine::SceneDevice> fx; std::string missing; };  // missing: an effect it needs that isn't on this card
  std::vector<OwnChain> own_chains_;
  void scan_chains();
  void save_chain(const std::string& name);
  void open_pads();
  void hear_pads();
  void end_pads(bool keep);
  void run_pads();
  void hear_list();
  void land_on_effects();
  // MAIN (ui/main_view.cpp): the whole mix
  struct MainPreset { std::string name, says; dsp::MainTone tone; std::string file{}; };  // file: empty for the ones that came with it
  std::vector<MainPreset> mains_;
  std::unique_ptr<MainPreset> main_was_;  // while the list is open: what to go back to
  float* main_value(int i, float* lo, float* hi);
  std::optional<KnobTarget> main_target(int k);
  void main_knob(int k, float pos01);
  void main_model(screen::Model& m);
  void behind(dsp::Visual& v, const dsp::Scope& s);  // the sound behind an EQ: up at once, down slowly
  std::array<float, 64> seen_{};
  const void* seen_of_ = nullptr;
  void scan_mains();
  bool main_is(const std::string& name) const;  // nothing's been turned since it was picked
  void open_main_presets();
  void hear_main();
  void end_main(bool keep);
  void save_main(const std::string& name);
  int eq_page(const dsp::Device* d) const;  // -1: it has none
  bool on_eq(const dsp::Device* d) const;
  void open_eq();
  void open_kind(const std::string& kind);  // every BASS, LEAD... whatever engine makes it
  void audition(int64_t ms);                // a note of the sound the list is on, while nothing's playing
  std::vector<const modules::Preset*> found_;
  int heard_note_ = -9999, heard_track_ = 0;
  int64_t heard_until_ = 0, heard_next_ = 0;
  int heard_every_ = 0, heard_by_ = 0;
  void hear_preset();
  void keep_preset();                   // whatever's playing stays, with one undo back to what was there
  void apply_preset(const modules::Preset& p, int pos);
  void save_preset(const std::string& name);
  // Naming (name_view.cpp)
  struct Naming {
    enum class What { SaveProject, RenameProject, SavePreset, RenamePreset, SaveMain, RenameMain, SaveChain, RenameChain } what = What::SaveProject;
    std::string text, from;  // from: the file or folder being renamed
    size_t at = 0;
    bool fresh = false;      // nobody's touched it: the first turn starts over
    size_t most = 16;
    std::string old{};
  } name_;
  void open_name(Naming::What what, std::string text, std::string from);
  void name_turn(int by);
  void name_knob(float pos01);
  void name_move(int by);
  void name_delete();
  void name_done();
  void name_model(screen::Model& m);
  void rename_selected();
  void save_project_as(const std::string& name);
  // The song, and SEQ held (song_view.cpp)
  void go_to_scene(int s);
  bool picking_scene() const;
  bool pick_scene(const surface::Event& ev, int64_t now);
  void open_song();
  void close_song();
  void song_add(int s);
  void song_button(int i);
  void song_push();
  void song_knob(int k, float pos01);
  std::optional<KnobTarget> song_target(int k);
  void song_model(screen::Model& m);
  std::string scene_text();
  int song_sel_ = 0;                  // the part under the cursor; one past the last is + ADD
  bool seq_steps_ = false;            // SEQ held: SAMPLE or KNOB FX said what the steps should show
  void steps_of(bool effects);
  void capture();
  void watch_capture();
  int64_t cap_at_ = 0, cap_seen_ = 0;  // when something was last played, for forgetting it
  bool quick_used_ = false;           // SEQ held: a scene was picked, so letting go does nothing more
  std::array<bool, 16> quick_pad_{};  // pads that went down picking one
  void set_view_quietly();
  bool put_drum(const std::string& file);
  void scan_modules();                  // reads MAGPIE/modules and MAGPIE/presets
  int preset_pos_ = 0;
  std::shared_ptr<engine::SceneSound> preset_was_;
  std::shared_ptr<engine::Pattern> chain_locks_;  // CHAINS is open: the steps' own values, which were for the effects I had
  struct PadsWas { int set = 0; std::array<engine::Macro, engine::kMacros> macros; };
  std::shared_ptr<PadsWas> pads_was_;             // the list of PAD FX sets is open
  int pads_want_ = -1;                            // a set to make, without the lock
  bool pads_back_ = false, pads_demo_ = false;
  int demo_ = -1; int64_t demo_until_ = 0;        // the pad I'm on, pressed for me so a set can be heard
  std::array<float, engine::kTracks> preset_sends_{};
  void open_slot_list();                // what can go in the selected slot
  void press_tape(bool back_to_sound = false);  // LOOP goes back to the pads, so I can play over it. B3 PRESS stays on RECORD
  void keep_steps(const char* what);     // the focused track's steps as they are now, for SHIFT + −
  void clear_steps();
  // ERASE + the button of what should go (erase_view.cpp)
  void keep_track(const char* what);
  void clear_track();
  void clear_effects();
  void clear_mix();
  void clear_tape_here();
  void clear_note(int pad);
  std::string erase_text() const;
  void sound_everywhere();               // SCENES, SHIFT + B2: this track's sound in every scene
  void say_take(int t);
  bool pads_play() const { return view_ == View::Sound || view_ == View::Effects; }
  void open_steps(bool edit);
  void toggle_step(int idx);
  int lock_step() const { return held_step_ >= 0 ? held_step_ : step_edit_ ? step_sel_ : -1; }  // the one step the knobs change, or -1: the sound itself
  bool step_shapes() const { return view_ == View::Step && !gen_page_ && !step_note_; }          // STEPS, and the knobs are the sound's
  void hear_step(bool on);
  // VALUES (values_view.cpp): one setting across the steps
  struct ValueOf { int pos = -1, param = 0; bool operator==(const ValueOf&) const = default; };  // pos -1: the notes' own
  std::vector<ValueOf> values() const;
  ValueOf value_now() const;
  void value_step(int dir);
  std::optional<KnobTarget> value_target(int col);
  void value_knob(int col, float pos01);
  void value_clear(int step);
  void value_model(screen::Model& m);
  bool writing() { return view_ == View::Step && e_.seq_rec && !gen_page_ && step_sequenced(); }  // SEQ RECORD in STEPS: the pads are the sound, and what they play is written
  void write_down();
  bool any_note_held() const { return std::any_of(held_notes_.begin(), held_notes_.end(), [](int n) { return n != -9999; }); }
  bool runs_free_now() { const auto* s = e_.track(t_).source(); return s && (s->id() == "stream" || s->id() == "looper"); }
  bool step_sequenced_or_loop() { const auto* s = e_.track(t_).source(); return s && s->id() != "empty"; }
  void let_go_of_step();                 // whatever pad or push held a step doesn't any more
  void remember_note(int i, int note);
  void put_hand(engine::Step& st);
  std::string hand_text() const;
  bool borrowed(int64_t now) const {     // STEPS with SAMPLE held: the pads are the instrument again, for picking a note or a drum
    const auto& t = taps_[static_cast<size_t>(surface::Button::Sample)];
    return view_ == View::Step && t.down && held_for_pads(t.doubt, t.at, now);
  }
  void chain_strip(screen::Model& m);
  void play_note(int note, float vel);   // plays it, and records it when SEQ RECORD is on
  void finish_main_record(std::unique_lock<std::mutex>& g);
  // keep_view.cpp
  void autosave_tick();
  void save_now();
  void autosave_done();
  void offer_recovery();
  void recover(const std::string& id);
  void start_song_record();
  void cancel_song_record(std::unique_lock<std::mutex>& g);
  int finish_stems(std::unique_lock<std::mutex>& g, bool keep);
  // bounce_view.cpp
  void sound_to_file();
  void bounce_tick();
  void bring_samples();
  void tape_to_kit();
  void slices_to_steps();
  // export_view.cpp
  void open_export();
  void start_export(const std::string& what);
  void export_tick();
  bool working();  // something's being made on another thread that reads the files' list: says so
  void lift_tape();
  void load_to(const std::string& path);
  void tape_model(screen::Model& m);

  engine::Engine& e_;
  surface::Port& out_;
  bool off_ = false;
  int64_t asked_off_ = 0;
  bool autosave_ = false, changed_ = false, save_told_ = false;
  int stems_on_ = 0;  // with the song recorded: 0 none, 1 finished, 2 plain
  int64_t autosave_at_ = 0;
  files::SavedAudio autosave_audio_;
  std::thread saving_, bouncing_, exporting_;
  std::atomic<bool> export_stop_{false}, export_over_{false};
  std::atomic<float> export_done_{0};
  int export_stems_ = 0;
  int64_t export_from_ = 0;
  std::string export_name_, export_error_;
  std::atomic<bool> saved_{false}, bounce_over_{false}, bounce_stop_{false};
  std::atomic<int> bounce_done_{0};
  int bounce_told_ = -1;
  std::string save_error_, song_file_, bounce_name_, bounce_from_, bounce_error_;  // save_error_ and bounce_error_ are the threads' until they say they're done
  std::set<std::string> missing_;  // samples a file asked for that aren't on the card
  View view_ = View::Sound, prev_view_ = View::Sound;
  Panel panel_ = Panel::None;
  int t_ = 0, pos_ = 0;
  std::map<std::string, int> page_;
  std::map<std::string, int> zoom_;  // sample engines' picture zoom (1-16), per track and engine
  std::array<Pickup, 4> knob_{};   // K1-K3
  Pickup fader_pick_{};
  std::array<float, 3> knob_pos_{{-1, -1, -1}};
  std::array<bool, surface::kButtonCount> held_{};
  bool help_ = false, erase_ = false, temp_ = false;
  bool full_level_ = false, count_in_ = false, chop_ = false, levels_ = false;
  int chop_n_ = 16;               // CHOP: slices on the pads (4, 8 or 16)
  // The fader keeps one job everywhere, picked with SHIFT + pad 9 (FADER), as on stock.
  enum class FaderJob { Level, Morph, Macro, Apx, Main } fader_job_ = FaderJob::Level;
  std::string help_hit_, help_title_, help_body_;
  ListState list_;
  std::string overlay_;
  int64_t overlay_until_ = 0, now_ = 0, quit_since_ = -1, repeat_down_ = -1;
  bool quit_ = false, repeat_was_off_ = false;
  bool touched_ = false;  // anything played or changed since the start: worth keeping on the way out
  // per-screen state
  int scene_bank_ = 0, macro_sel_ = 0, mod_sel_ = 0, mix_page_ = 0, keys_oct_ = 0, step_sel_ = 0, strike_row_ = 0;
  bool chain_ = false, latch_ = false;
  std::string project_;        // the one last saved or loaded, for SAVE
  int song_bars_ = 4;          // SONG: how long the next scene tapped lasts
  int64_t rec_last_ = -1;      // when a note was last recorded, so a take is one undo
  int64_t main_stop_ = -1;     // the transport stopped while the main output was recording
  std::array<bool, engine::kScenes> locked_{};
  std::array<int, 16> held_notes_{};          // SOUND: note per pad while held (-9999 = none)
  std::array<float, 16> held_vel_{};
  std::vector<Edit> undo_, redo_;
  const void* edit_target_ = nullptr;
  struct Clip { std::string id; std::array<float, params::kMaxParams> v{}; bool full = false; } clip_;
  std::array<PadLook, 16> sent_pads_{};
  std::array<surface::Level, surface::kButtonCount> sent_led_{};
  int sent_bank_ = -1;
  int last_key_note_ = -9999;
  int add_at_ = -1;      // EFFECTS: a new effect goes into this position
  int slot_held_ = -1;   // EFFECTS: a slot pad held, so tapping another moves it there
  bool slot_moved_ = false;
  int mod_held_ = -1;    // EFFECTS: a modulator pad held, so knobs map it
  bool mod_edit_ = false;  // EFFECTS: the knobs edit the selected modulator, not the slot
  int arp_page_ = 0, gen_page_n_ = 0, panel_page_ = 0;
  int rec_src_ = 0;      // RECORD: what the next take records (engine::kFrom...)
  // STEPS: page of 16, the step pad held for locks
  int step_page_ = 0, held_step_ = -1;
  int follow_ = 3;                   // STEPS FOLLOW, in METRONOME: which of the waits below, 0 for never
  static constexpr std::array<int, 5> kFollowWait{0, 0, 2000, 4000, 8000};
  bool busy_with_steps() const { return now_ - step_touch_at_ < kFollowWait[static_cast<size_t>(follow_)]; }
  int64_t step_touch_at_ = -100000;  // the last time a step, or what the knobs change in one, was touched
  int64_t flip_at_ = -100000; int flip_from_ = -1;  // when following last turned the page, and from which
  void follow_steps();
  bool following() const;
  int step_more_ = 0;  // B3 MORE: 1 = RATCHET CHORD ACCENT / STEPS SPEED SWING, 2 = PRESSURE
  bool take_open_ = false; // a take is running on: say so when it ends
  bool held_edited_ = false;
  int held_pad_ = 0;             // the pad holding it, or 17: the ENCODER's push
  int64_t held_at_ = 0;
  std::vector<int> hearing_;     // the held step's notes, while it's heard
  std::array<uint8_t, 16> press_now_{};     // how hard each pad is leaned on
  std::vector<uint8_t> write_press_;        // the same, while a step is being written
  int note_lane_ = 1;            // STEPS, NOTE: the setting drawn across the steps
  int64_t longer_at_ = -100000;  // + on the last steps: again soon adds sixteen
  int write_len_ = 1;            // SEQ RECORD in STEPS, stopped: how many steps each note I play lasts
  std::array<float, 16> write_hits_{};  // and on STRIKE, the drums hit together: how hard, 0 = not
  bool step_vals_ = false;       // STEPS: VALUES
  ValueOf value_{};
  bool step_note_ = false;       // STEPS: the knobs set the step's note, not the sound
  int lane_param_ = -1;          // STEPS: the setting drawn across the steps, the last one turned
  std::string lane_of_;
  std::array<int, engine::kChord> hand_{};  // what I last played together: what a step writes
  int hand_n_ = 0;
  std::string hand_of_;
  int step_rows_ = 0;
  bool gen_page_ = false;  // STEPS: B2 shows the track's GEN
  bool mod_steps_ = false;  // EFFECTS: a SEQ modulator's 16 values on the pads
  bool temp_held_ = false, temp_fade_edited_ = false;  // PERFORM: B2 TEMP held, the ENCODER sets TEMP FADE
  int mod_step_sel_ = 0;
  std::string last_key_text_;
  // MIDI, settings, parity and pad-free paths
  engine::MidiRouter midi_;
  Page page_open_ = Page::Midi;
  Takeover take_knobs_ = Takeover::Scaled, take_fader_ = Takeover::Catch;
  std::string learned_shown_;
  bool flex_page_ = false;       // PERFORM: SHIFT + PAD FX, Flex Beat on pads 1-8
  int flex_sel_ = engine::Engine::kFlexRepeat8;
  int levels_type_ = 0;          // 16 LEVELS: 0 SCALE, 1 VELOCITY, 2 TUNE
  int load_to_ = 0;              // BROWSE loads into: 0 the engine, 1 the tape, 2 the disc (STREAM, from the card), 3 the second sound,
                                 // or one of the samples a file asks for: kSlot, the place in the chain in thousands, and which
  static constexpr int kSlot = 10000;
  std::vector<int> load_places() const;   // where a file could go on this track, in the order B2 goes through them
  std::string load_name(int place) const;
  bool fresh_slot(int place) const;       // nothing chosen for it yet
  int load_first() const;                 // and the likeliest: a sample not chosen yet, on the device I came from
  const dsp::Sample* wave_of_ = nullptr;  // whose peaks wave_ holds
  std::array<float, 150> wave_{};
  bool chop_gate_ = true;        // CHOP NOTE ON: slices play while held (or to the end)
  int back_scene_ = -1; int64_t back_at_ = 0;  // asked whether to put this scene back, and when
  int scene_cur_ = 0;            // SCENES: the cell the ENCODER points at
  bool fx_add_ = false;          // EFFECTS: the ENCODER is past the last slot, on + ADD
  bool push_held_ = false, push_used_ = false;  // ENCODER PUSH held: a turn while held is a move or a lock
  int64_t b2_down_ = 0, temp_down_ = 0;
  bool b2_held_ = false, b2_used_ = false;      // EFFECTS and MIX: B2 held maps the selected modulator
};

}  // namespace magpie
