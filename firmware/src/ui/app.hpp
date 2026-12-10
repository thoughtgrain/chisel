// CHISEL's user interface: turns panel events into engine changes and the
// engine's state into a screen model, button lights and pad colours.
//
// The views follow docs/04-navigation.md and docs/05-pads.md:
//   SAMPLE = TRACK, SEQ = SCENE (SHIFT = STEP), PAD FX = PERFORM,
//   KNOB FX = MOD, MUTE = MIX, 16 LEVELS = KEYS.
// SHIFT held + a control does what's printed under it. SHIFT tapped alone
// toggles HELP. Every hold has a latch (B2 MOVE, B1 MAP, B1 LATCH...).
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/engine.hpp"
#include "hal/surface.hpp"
#include "ui/screen.hpp"

namespace chisel {

enum class View { Track, Scene, Perform, Mod, Mix, Keys, Step, Project, Browser };

class App {
 public:
  App(engine::Engine& e, surface::Port& out);

  void start();
  void shutdown();
  void handle(const surface::Event& ev, int64_t now_ms);
  void tick(int64_t now_ms);           // timers, note repeat, lights; call every frame
  screen::Model model();               // takes the engine lock
  bool quit_requested() const { return quit_; }

  // for tests and the simulator
  View view() const { return view_; }
  bool help() const { return help_; }
  int track() const { return t_; }
  int pos() const { return pos_; }
  std::string overlay() const { return overlay_; }

  static constexpr int64_t kQuitHoldMs = 1000;

 private:
  // Catch (docs/04-navigation.md): a knob or the fader changes a value only once it has
  // reached it, so nothing ever jumps. One rule for every view.
  struct Pickup { const void* target = nullptr; int idx = -1; float last = -1; bool locked = false; float cur = 0; };
  struct KnobTarget { const void* key = nullptr; int idx = 0; float cur = 0; };  // cur: the value now, 0-1
  struct ListState {
    enum class Mode { None, Source, Core, Insert, Add, Browser, Project } mode = Mode::None;
    std::vector<std::string> items, notes, ids;
    std::vector<int> flags;
    int index = 0, pos = 0;
    std::string title;
  };
  // An undo entry: a device's settings before an edit, or (PRINT) the whole pattern
  // and GEN's MODE before it was printed.
  struct Edit {
    int t = 0, pos = 0; std::string id; std::array<float, 16> before{};
    std::shared_ptr<engine::Pattern> pattern; int gen_mode = 0;
  };
  struct PadLook { uint32_t rgb = 0; int tier = 0; };  // tier: 0 off, 1 low, 2 mid, 3 full

  // input
  void button(surface::Button b, bool down, int64_t now);
  void pad(int pad, bool down, int value, int64_t now);
  void pad_pressure(int pad, int value);
  void absolute(surface::Control c, int value);
  void encoder(int delta);
  void b_button(int i);
  void minus_plus(int dir);
  void set_view(View v);
  void say(std::string s, int64_t ms = 1500);
  void explain(const std::string& id, const std::string& title);  // HELP: takes the lock

  // TRACK view
  dsp::Device* dev();
  int page(const dsp::Device* d) const;
  int row(const dsp::Device* d) const;
  int param_at(const dsp::Device* d, int col) const;  // on the active row
  void open_list(ListState::Mode mode);
  void list_select();
  void lane_pad(int pos);
  void erase_lane(int pos);
  void copy_paste();
  void begin_edit(dsp::Device* d);
  void undo(bool redo);
  std::optional<KnobTarget> knob_target(int col);  // nullptr key: nothing to catch (relative, or no target)
  std::optional<KnobTarget> fader_target();
  std::optional<KnobTarget> arp_knob_target(int col);
  std::optional<KnobTarget> step_knob_target(int col);
  bool catches(Pickup& p, const KnobTarget& k, float pos01);
  void turn_param(dsp::Device* d, int idx, float pos01, Pickup& p, bool fine, float delta);

  // views: pads, screen, lights (views.cpp)
  void track_pad(int pad, bool down, float vel);
  void scene_pad(int pad, bool down);
  void perform_pad(int pad, bool down, float vel);
  void mod_pad(int pad, bool down);
  void mix_pad(int pad, bool down);
  void keys_pad(int pad, bool down, float vel);
  void step_pad(int pad, bool down);
  // STEP view and the SEQ modulator (step_view.cpp)
  bool step_sequenced();
  int step_row() const;                         // the pattern row being edited (STRIKE voice, else 0)
  engine::Step& sel_step();
  int lock_voice(const dsp::Device* d, int idx) const;
  void step_knob(int col, float pos01, float delta);
  void step_encoder(int delta);
  void step_b(int i);
  void step_minus_plus(int dir);
  void step_model(screen::Model& m);
  void set_chord(engine::Step& st, int shape);
  void mod_seq_pad(int pad, bool down, float vel);
  // KEYS view's ARP page (arp_view.cpp)
  void arp_knob(int col, float pos01);
  void arp_encoder(int delta);
  void arp_model(screen::Model& m);
  // STEP view's GEN page (gen_view.cpp)
  std::string gen_text(int i, int value) const;
  void gen_knob(int col, float pos01, float delta);
  void gen_encoder(int delta);
  void gen_model(screen::Model& m);
  void looper_or_stream_rec(dsp::Device* s, std::unique_lock<std::mutex>& g);
  void shift_pad(int pad);
  int keys_note(int pad) const;
  screen::Model view_model();
  void fill_help(screen::Model& m);
  std::string help_text(const std::string& id, const screen::Model& base);
  std::array<PadLook, 16> pad_looks();
  void update_lights();
  void fader(int value);

  engine::Engine& e_;
  surface::Port& out_;
  View view_ = View::Track, prev_view_ = View::Track;
  int t_ = 0, pos_ = 0;
  std::map<const dsp::Device*, int> page_, row_;
  std::map<std::string, int> zoom_;  // sample engines' picture zoom (1-16), per track and engine
  std::array<Pickup, 4> knob_{};   // K1-K3 and the fader
  Pickup fader_pick_{};
  std::array<float, 3> knob_pos_{{-1, -1, -1}};
  std::array<bool, surface::kButtonCount> held_{};
  bool shift_combo_ = false, help_ = false, move_ = false, erase_ = false, temp_ = false, map_ = false;
  bool full_level_ = false, fader_pin_ = false, count_in_ = false;
  std::string help_hit_, help_title_, help_body_;
  ListState list_;
  std::string overlay_;
  int64_t overlay_until_ = 0, now_ = 0, quit_since_ = -1, tap_hold_since_ = -1;
  bool quit_ = false;
  // per-view state
  int scene_bank_ = 0, macro_sel_ = 0, mod_sel_ = 0, mix_page_ = 0, keys_oct_ = 0, step_sel_ = 0, strike_row_ = 0;
  bool chain_ = false, lock_ = false, latch_ = false, route_ = false, accent_next_ = false;
  std::vector<int> chain_list_;
  size_t chain_pos_ = 0;
  std::array<bool, engine::kScenes> locked_{};
  std::array<int, 16> held_notes_{};          // KEYS: note per pad while held (-9999 = none)
  std::array<float, 16> held_vel_{};
  std::vector<Edit> undo_, redo_;
  const void* edit_target_ = nullptr;
  struct Clip { std::string id; std::array<float, 16> v{}; bool full = false; } clip_;
  std::array<PadLook, 16> sent_pads_{};
  std::array<surface::Level, surface::kButtonCount> sent_led_{};
  int sent_bank_ = -1;
  int last_key_note_ = -9999;
  int add_at_ = -1;  // + ADD puts the new effect straight after the device that was selected
  // STEP view: page of 16, knob row (0-3), the step pad held for locks
  int step_page_ = 0, step_knob_row_ = 0, held_step_ = -1;
  int64_t held_step_t_ = 0;
  bool held_edited_ = false, lock_latched_ = false;
  int step_rows_ = 0;
  bool gen_page_ = false;  // STEP: B2 shows the track's GEN
  int gen_row_ = 0;
  bool arp_page_ = false;  // KEYS: B3 shows the focused track's arp
  int arp_row_ = 0;  // Step grid zoom: 0 = every row, else 4, 2 or 1 larger rows  // ENCODER PUSH latches LOCK on the selected step
  // MOD view: editing a SEQ modulator's steps on the pads
  bool mod_steps_ = false;
  // TRACK view: pad 8 (TEMP) held, so the ENCODER sets TEMP FADE
  bool temp_held_ = false, temp_fade_edited_ = false;
  int mod_step_sel_ = 0;
  std::string last_key_text_;
};

}  // namespace chisel
