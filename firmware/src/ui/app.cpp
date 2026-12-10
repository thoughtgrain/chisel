// Input handling, the TRACK view's lane editing, lists and undo.
// Screen models, pads and lights for every view are in views.cpp.
#include "ui/app.hpp"

#include <algorithm>
#include <cmath>

#include "dsp/sources.hpp"
#include "engine/disk.hpp"
#include <sys/stat.h>
#include "engine/files.hpp"

namespace chisel {

using surface::Button;
using surface::Event;

App::App(engine::Engine& e, surface::Port& out) : e_(e), out_(out) {
  held_notes_.fill(-9999);
  for (auto& l : sent_led_) l = surface::Level::Off;
  for (auto& p : sent_pads_) p.tier = -1;
}

void App::say(std::string s, int64_t ms) { overlay_ = std::move(s); overlay_until_ = now_ + ms; }

void App::explain(const std::string& id, const std::string& title) {
  auto g = e_.lock();
  help_hit_ = id;
  help_title_ = title;
  screen::Model base = view_model();
  help_body_ = help_text(id, base);
}

void App::start() { update_lights(); }

void App::shutdown() {
  for (const auto& b : surface::buttons()) { auto bytes = surface::button_light(b.id, surface::Level::Off); if (!bytes.empty()) out_.write(bytes); }
  for (int p = 1; p <= 16; ++p) out_.write(surface::pad_colour(p, 0, 0, 0));
  for (int k = 0; k < 8; ++k) out_.write(surface::bank_light(k, surface::Level::Off));
  auto g = e_.lock();
  for (int t = 0; t < engine::kTracks; ++t) {
    auto* s = e_.track(t).source();
    if (!s) continue;
    s->all_off();
    if (auto rec = s->take_recorder()) {  // a take still going: finish the file so its header is right
      g.unlock();
      std::static_pointer_cast<files::DiskRecorder>(rec)->finish(nullptr);
      g.lock();
    }
  }
}

/* ---------------------------------------------------------------- dispatch */

void App::handle(const Event& ev, int64_t now) {
  now_ = now;
  using T = Event::Type;
  const bool shift = held_[static_cast<size_t>(Button::Shift)];
  if (shift && !(ev.type == T::ButtonDown && ev.button == Button::Shift) && ev.type != T::ButtonUp) shift_combo_ = true;
  switch (ev.type) {
    case T::ButtonDown: case T::ButtonUp: button(ev.button, ev.type == T::ButtonDown, now); break;
    case T::PadDown: pad(ev.pad, true, ev.value, now); break;
    case T::PadUp: pad(ev.pad, false, 0, now); break;
    case T::PadPressure: pad_pressure(ev.pad, ev.value); break;
    case T::Absolute:
      if (ev.control == surface::Control::MainVolume) { auto g = e_.lock(); e_.main_volume = static_cast<float>(ev.value) / 127.0f; break; }
      if (ev.control == surface::Control::Fader) { fader(ev.value); break; }
      absolute(ev.control, ev.value);
      break;
    case T::Encoder: encoder(ev.delta); break;
  }
  tick(now);
}

void App::tick(int64_t now) {
  now_ = now;
  if (overlay_until_ && now >= overlay_until_) { overlay_.clear(); overlay_until_ = 0; }
  const bool quit_combo = held_[static_cast<size_t>(Button::Shift)] && held_[static_cast<size_t>(Button::Stop)];
  if (quit_combo) {
    if (quit_since_ < 0) quit_since_ = now;
    if (now - quit_since_ >= kQuitHoldMs) quit_ = true;
  } else quit_since_ = -1;
  update_lights();
}

void App::set_view(View v) {
  if (v == view_ && v != View::Track) v = View::Track;  // press a view's button again to get home
  if (lock_latched_ || held_step_ >= 0) { lock_latched_ = false; held_step_ = -1; }
  if (view_ != View::Project && view_ != View::Browser) prev_view_ = view_;
  view_ = v;
  list_ = ListState{};
  move_ = false;
  route_ = false;
  if (v != View::Track && v != View::Mod) map_ = false;  // MAP only means something between MOD and TRACK
  for (auto& k : knob_) k = Pickup{};  // new targets: the knobs catch again
  fader_pick_ = Pickup{};
}

/* ---------------------------------------------------------------- buttons */

void App::button(Button b, bool down, int64_t now) {
  const auto bi = static_cast<size_t>(b);
  held_[bi] = down;
  const bool shift = held_[static_cast<size_t>(Button::Shift)];
  if (b == Button::Shift) {
    if (down) { shift_combo_ = false; return; }
    if (!shift_combo_ && quit_since_ < 0) {  // tapped alone: HELP
      help_ = !help_;
      help_hit_.clear(); help_title_.clear(); help_body_.clear();
      say(help_ ? "HELP ON · PRESS ANYTHING" : "HELP OFF");
    }
    return;
  }
  if (b == Button::Erase && !down) { erase_ = false; return; }
  if (b == Button::TapTempo && !down) { tap_hold_since_ = -1; return; }
  if (!down) {
    if (b == Button::KnobFx && map_ && view_ != View::Mod) map_ = false;  // KNOB FX held to map: let go to stop
    return;
  }
  if (help_) { explain(std::string(surface::info(b).name), std::string(surface::info(b).name)); return; }  // explain instead of acting
  switch (b) {
    case Button::Sample:
      if (shift) { say("INPUT: STEREO IN"); break; }
      set_view(View::Track); break;
    case Button::Seq: set_view(shift ? View::Step : View::Scene); break;
    case Button::PadFx: set_view(View::Perform); break;
    case Button::KnobFx:
      if (shift) { auto g = e_.lock(); auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)]; m.type = static_cast<engine::Modulator::Type>((m.type + 1) % engine::Modulator::kTypes); mod_steps_ = false; break; }
      if (view_ != View::Mod) map_ = true;  // held: turn a knob in TRACK view to map it
      set_view(View::Mod);
      break;
    case Button::Mute:
      if (shift) { auto g = e_.lock(); for (int t = 0; t < engine::kTracks; ++t) e_.track(t).mix.mute = false; say("UNMUTE ALL"); break; }
      set_view(View::Mix); break;
    case Button::Levels16:
      if (shift) {  // TYPE: next tuning on the focused synth
        auto g = e_.lock();
        auto* s = e_.track(t_).source();
        int ti = s ? params::param_index(s->spec(), "TUNING") : -1;
        if (ti >= 0) { int c = s->spec().params[ti].count; int cur = params::to_index(s->spec().params[ti], s->get(ti)); s->set(ti, static_cast<float>((cur + 1) % c) / static_cast<float>(c - 1)); say(std::string("TYPE ") + params::kTuningNames[(cur + 1) % c]); }
        else say("TYPE: SCALE IS MINOR");
        break;
      }
      set_view(View::Keys); break;
    case Button::Erase:
      if (shift) { copy_paste(); break; }
      erase_ = true;
      say("ERASE: TAP A TARGET", 800);
      break;
    case Button::NoteRepeat: {  // the focused track's ARP (its default is the classic note repeat); SHIFT = TRIPLET
      auto g = e_.lock();
      auto& tr = e_.track(t_);
      if (!engine::Engine::sequenced(tr.source())) { say("ARP: NOT ON STREAM OR LOOPER"); break; }
      auto& a = tr.arp;
      if (shift) {
        static constexpr int kSwap[engine::kArpRateCount] = {1, 0, 1, 4, 3, 6, 5, 7, 8};  // straight ↔ triplet
        a.rate = kSwap[a.rate];
        say(std::string("ARP RATE ") + engine::kArpRates[a.rate]);
        break;
      }
      a.on = !a.on;
      if (!a.on) { a.clear(); for (int p = 0; p < 16; ++p) if (held_notes_[static_cast<size_t>(p)] != -9999) e_.note_off(t_, held_notes_[static_cast<size_t>(p)]); }
      else for (int p = 0; p < 16; ++p) if (held_notes_[static_cast<size_t>(p)] != -9999) a.hold(held_notes_[static_cast<size_t>(p)], held_vel_[static_cast<size_t>(p)]);
      say(a.on ? std::string("ARP ON · ") + engine::kArpModes[a.mode] + " " + engine::kArpRates[a.rate] + " · B3 IN KEYS" : "ARP OFF");
      break;
    }
    case Button::PadBank:
      if (view_ == View::Scene) { scene_bank_ = (scene_bank_ + (shift ? 7 : 1)) % 8; say(std::string("BANK ") + "ABCDEFGH"[scene_bank_]); }
      else if (view_ == View::Keys) { keys_oct_ = keys_oct_ >= 3 ? -2 : keys_oct_ + 1; say("PERIOD " + std::to_string(keys_oct_)); }
      else if (view_ == View::Step) {
        auto g = e_.lock();
        const int pages = (e_.track(t_).pattern.length + engine::kPageSteps - 1) / engine::kPageSteps;
        step_page_ = (step_page_ + (shift ? pages - 1 : 1)) % std::max(1, pages);
        say("STEPS " + std::to_string(step_page_ * 16 + 1) + "-" + std::to_string(std::min(e_.track(t_).pattern.length, step_page_ * 16 + 16)));
      }
      else say("PAD BANK: SCENES, KEYS AND STEPS");
      break;
    case Button::Chop: {
      set_view(View::Keys);
      say("CHOP: 16 SLICES ON THE PADS");
      break;
    }
    case Button::Loop: {
      auto g = e_.lock();
      auto* s = e_.track(t_).source();
      if (!s) break;
      if (shift) { s->action(2, true, 0); say("REVERSE"); break; }  // REVERSE is action ⬡ on STREAM, □ on LOOPER
      int li = params::param_index(s->spec(), "LOOP");
      if (li >= 0) { s->set(li, s->get(li) > 0.5f ? 0.0f : 1.0f); say(s->get(li) > 0.5f ? "LOOP ON" : "LOOP OFF"); }
      else say("LOOP: SAMPLER AND STRETCH");
      break;
    }
    case Button::SampleSelect:
      if (shift) {  // SAVE SAMPLE: the focused source's buffer to the card
        auto g = e_.lock();
        auto* s = e_.track(t_).source();
        auto smp = s ? s->sample() : nullptr;
        if (!smp) { say("NO SAMPLE ON THIS TRACK"); break; }
        std::string err, path = files::samples_dir() + "/chisel-track" + std::to_string(t_ + 1) + "-" + std::to_string(now / 1000) + ".wav";
        say(files::save_wav(path, smp->l, smp->r, &err) ? "SAVED " + path.substr(path.rfind('/') + 1) : "SAVE FAILED: " + err, 2500);
        break;
      }
      set_view(View::Browser);
      { auto g = e_.lock(); open_list(ListState::Mode::Browser); }
      break;
    case Button::TapTempo:
      if (shift) { say("METRONOME: NOT IN THIS VERSION"); break; }
      tap_hold_since_ = now;
      { auto g = e_.lock(); e_.tap_tempo(now); }
      break;
    case Button::B1: b_button(0); break;
    case Button::B2: b_button(1); break;
    case Button::B3: b_button(2); break;
    case Button::EncoderPush:
      if (list_.mode != ListState::Mode::None) { list_select(); break; }
      if (view_ == View::Step) {  // the latch for hold-to-lock: LOCK on the selected step, push again to finish
        auto g = e_.lock();
        if (!step_sequenced()) break;
        if (lock_latched_) { lock_latched_ = false; held_step_ = -1; if (!e_.playing()) e_.release_locks(t_); say("LOCK DONE", 700); }
        else { lock_latched_ = true; held_step_ = step_sel_; held_edited_ = true; for (auto& k : knob_) k = Pickup{}; say("LOCK STEP " + std::to_string(step_sel_ + 1), 900); }
        break;
      }
      if (view_ == View::Track) {  // ZOOM the focused sample engine's picture: x1 → x2 → x4 → x8 → x16
        auto g = e_.lock();
        auto* d = dev();
        if (d->uses_sample()) {
          int& z = zoom_[std::to_string(t_) + std::string(d->id())];
          z = z >= 16 ? 1 : std::max(1, z) * 2;
          say("ZOOM x" + std::to_string(z), 700);
          break;
        }
      }
      say("ENCODER: COLUMN 4", 800);
      break;
    case Button::Minus: if (shift) undo(false); else minus_plus(-1); break;
    case Button::Plus: if (shift) undo(true); else minus_plus(1); break;
    case Button::SampleRecord: {
      auto g = e_.lock();
      auto* s = e_.track(t_).source();
      if (s && (s->id() == "stream" || s->id() == "looper")) looper_or_stream_rec(s, g);
      else say("SAMPLE RECORD: LOOPER OR STREAM");
      break;
    }
    case Button::SeqRecord: {
      auto g = e_.lock();
      if (!shift) {  // the sequencer's record: pads write notes, knobs write locks, while playing
        e_.seq_rec = !e_.seq_rec;
        say(e_.seq_rec ? (e_.playing() ? "REC: PLAY PADS, TURN KNOBS" : "REC ARMED · PRESS PLAY") : "REC OFF");
        break;
      }
      if (!e_.main_recording()) { e_.start_main_record(static_cast<size_t>(dsp::kSr * 300)); say("RECORDING MAIN OUT"); }
      else {
        std::vector<float> l, r;
        e_.stop_main_record(l, r);
        std::string err, path = files::samples_dir() + "/chisel-main-" + std::to_string(now / 1000) + ".wav";
        say(files::save_wav(path, l, r, &err) ? "SAVED " + path.substr(path.rfind('/') + 1) : "SAVE FAILED: " + err, 2500);
      }
      break;
    }
    case Button::Play: { auto g = e_.lock(); e_.play(); break; }
    case Button::Stop: if (!shift) { auto g = e_.lock(); e_.stop(); } break;
    default: break;
  }
}

void App::b_button(int i) {
  auto g = e_.lock();
  if (list_.mode != ListState::Mode::None) {
    if (i == 0) { list_ = ListState{}; if (view_ == View::Browser || view_ == View::Project) view_ = prev_view_; }
    if (i == 2) { g.unlock(); list_select(); }
    return;
  }
  switch (view_) {
    case View::Track: {
      auto* d = dev();
      if (i == 0 && d->spec().pages > 1) { page_[d] = page_[d] ? 0 : 1; row_[d] = 0; for (auto& k : knob_) k = Pickup{}; }
      if (i == 1) {
        if (pos_ == 0 && !move_) { say("SOURCE STAYS FIRST"); break; }
        move_ = !move_;
        say(move_ ? "MOVE: -/+ SLIDES " + std::string(d->spec().name) : "MOVE OFF");
      }
      if (i == 2) {
        move_ = false;
        const auto& tr = e_.track(t_);
        if (pos_ == 0) open_list(ListState::Mode::Source);
        else open_list(tr.lane[static_cast<size_t>(pos_)]->spec().kind == params::DeviceKind::Insert ? ListState::Mode::Insert : ListState::Mode::Core);
      }
      break;
    }
    case View::Scene:
      if (i == 0) { chain_ = !chain_; lock_ = false; if (chain_) chain_list_.clear(); say(chain_ ? "CHAIN: TAP SCENES IN ORDER" : "CHAIN OFF"); }
      if (i == 1) { lock_ = !lock_; chain_ = false; say(lock_ ? "LOCK: TAP SCENES TO PROTECT" : "LOCK OFF"); }
      if (i == 2) {
        std::vector<int> stored;
        for (int s = 0; s < engine::kScenes; ++s) if (e_.scene_stored(s)) stored.push_back(s);
        if (!stored.empty()) { int s = stored[static_cast<size_t>(now_ % static_cast<int64_t>(stored.size()))]; e_.cue_scene(s); say("RANDOM → " + std::to_string(s + 1)); }
      }
      break;
    case View::Perform:
      if (i == 0) { latch_ = !latch_; say(latch_ ? "LATCH: MACROS HOLD" : "LATCH OFF"); if (!latch_) for (auto& m : e_.macros()) m.value = 0; }
      if (i == 2) { for (auto& m : e_.macros()) m.value = 0; say("MACROS RESET"); }
      break;
    case View::Mod: {
      auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
      if (i == 0) { map_ = !map_; say(map_ ? "MAP: TURN A KNOB IN TRACK" : "MAP OFF"); }
      const bool shift = held_[static_cast<size_t>(Button::Shift)];
      if (i == 1 && m.type == engine::Modulator::Seq && !shift) { mod_steps_ = !mod_steps_; say(mod_steps_ ? "SEQ STEPS: HIT PADS TO SET" : "SEQ STEPS OFF"); }
      else if (i == 1) { for (auto& tg : m.targets) tg = engine::ModTarget{}; say("UNMAPPED"); }
      if (i == 2) { m.bipolar = !m.bipolar; say(m.bipolar ? "BIPOLAR" : "UNIPOLAR"); }
      break;
    }
    case View::Mix:
      if (i < 2) { mix_page_ = i; route_ = false; }
      else route_ = !route_;
      for (auto& k : knob_) k = Pickup{};
      break;
    case View::Keys:
      if (i == 0) keys_oct_ = std::max(-3, keys_oct_ - 1);
      if (i == 1) keys_oct_ = std::min(4, keys_oct_ + 1);
      if (i == 2) { arp_page_ = !arp_page_; arp_row_ = 0; for (auto& k : knob_) k = Pickup{}; }  // ARP page (TYPE is SHIFT + 16 LEVELS)
      break;
    case View::Step: step_b(i); break;
    case View::Project: case View::Browser: break;
  }
}

void App::minus_plus(int dir) {
  auto g = e_.lock();
  if (list_.mode != ListState::Mode::None) { list_.index = std::clamp(list_.index + dir, 0, std::max(0, static_cast<int>(list_.items.size()) - 1)); return; }
  if (view_ == View::Track && move_) {
    if (e_.move(t_, pos_, dir)) { pos_ += dir; say(std::string(dev()->spec().name) + " → " + std::to_string(pos_ + 1)); }
    else say(pos_ + dir < 1 ? "START OF LANE" : "END OF LANE");
    return;
  }
  if (view_ == View::Scene) {
    int s = e_.playing_scene();
    for (int k = 1; k <= engine::kScenes; ++k) {
      int c = ((s + dir * k) % engine::kScenes + engine::kScenes) % engine::kScenes;
      if (e_.scene_stored(c)) { e_.cue_scene(c); say("CUE " + std::to_string(c + 1)); break; }
    }
    return;
  }
  if (view_ == View::Step) { step_minus_plus(dir); return; }
  if (view_ == View::Keys && arp_page_) { arp_row_ = std::clamp(arp_row_ + dir, 0, 3); for (auto& k : knob_) k = Pickup{}; return; }
  if (view_ == View::Track) { auto* d = dev(); row_[d] = dir < 0 ? 0 : 1; }
  for (auto& k : knob_) k = Pickup{};
}

/* ---------------------------------------------------------------- knobs */

void App::turn_param(dsp::Device* d, int idx, float pos01, Pickup& p, bool fine, float delta) {
  if (!d || idx < 0) return;
  if (edit_target_ != d) begin_edit(d);
  if (fine) { d->set(idx, d->get(idx) + delta * 0.125f); p = Pickup{}; return; }  // SHIFT: nudge; the knob catches again after
  d->set(idx, pos01);
}

// Catch: the knob does nothing until it reaches the value (or passes it), then follows it.
bool App::catches(Pickup& p, const KnobTarget& k, float pos01) {
  constexpr float kNear = 0.02f;
  if (p.target != k.key || p.idx != k.idx) {
    p = Pickup{k.key, k.idx, pos01, std::fabs(pos01 - k.cur) < kNear, k.cur};
    return p.locked;
  }
  p.cur = k.cur;
  if (!p.locked) {
    const float a = p.last - k.cur, b = pos01 - k.cur;
    if (std::fabs(b) < kNear || (a < 0) != (b < 0)) p.locked = true;  // reached or crossed it
  }
  p.last = pos01;
  return p.locked;
}

namespace { const int kBpmKey = 0; }

std::optional<App::KnobTarget> App::knob_target(int col) {
  auto norm = [](int v, int lo, int hi) { return hi > lo ? static_cast<float>(v - lo) / static_cast<float>(hi - lo) : 0.0f; };
  auto bin = [](int v, int n) { return (static_cast<float>(v) + 0.5f) / static_cast<float>(n); };  // for floor(pos * n) setters
  switch (view_) {
    case View::Track: {
      if (map_) return std::nullopt;  // MAP turns are relative
      auto* d = dev();
      const int idx = param_at(d, col);
      if (idx < 0) return std::nullopt;
      return KnobTarget{d, idx, d->get(idx)};
    }
    case View::Mix: {
      auto& tr = e_.track(col);
      if (route_) { auto& s = tr.mix.send[static_cast<size_t>((t_ + 1 + col) % 4)]; return KnobTarget{&s, 0, s}; }
      if (mix_page_ == 0) return KnobTarget{&tr.mix.level_db, 0, (tr.mix.level_db + 60.0f) / 66.0f};
      return KnobTarget{&tr.mix.pan, 0, (tr.mix.pan + 1.0f) / 2.0f};
    }
    case View::Perform: {
      auto& m = e_.macros()[static_cast<size_t>(macro_sel_)];
      if (col == 0) return KnobTarget{&m.value, 0, m.value};
      if (col == 2) return KnobTarget{&m.targets[0].amount, 0, (m.targets[0].amount + 1.0f) / 2.0f};
      return std::nullopt;
    }
    case View::Mod: {
      auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
      if (m.type == engine::Modulator::Seq && mod_steps_) {
        if (col == 0) return KnobTarget{&m.steps[static_cast<size_t>(mod_step_sel_)], 0, m.steps[static_cast<size_t>(mod_step_sel_)]};
        if (col == 1) return KnobTarget{&m.seq_len, 0, norm(m.seq_len, 1, engine::kSeqSteps)};
        return KnobTarget{&m.glide, 0, m.glide};
      }
      if (col == 0) return KnobTarget{&m.type, 0, bin(static_cast<int>(m.type), engine::Modulator::kTypes)};
      if (col == 1) return KnobTarget{&m.rate, 0, bin(m.rate, 13)};
      return KnobTarget{&m.depth, 0, m.depth};
    }
    case View::Keys: {
      auto& tr = e_.track(t_);
      if (arp_page_) return arp_knob_target(col);
      auto* s = tr.source();
      const int ri = s ? params::param_index(s->spec(), "ROOT") : -1;
      if (col == 1 && ri >= 0) return KnobTarget{s, ri, s->get(ri)};
      if (col == 2) return KnobTarget{&keys_oct_, 0, bin(keys_oct_ + 2, 7)};
      return std::nullopt;
    }
    case View::Step: return step_knob_target(col);
    case View::Scene:
      if (col == 0) return KnobTarget{&e_.launch_quantize, 0, bin(e_.launch_quantize, 3)};
      if (col == 1) return KnobTarget{&kBpmKey, 0, (e_.bpm() - 40.0f) / 200.0f};  // the tempo lives in the engine; any fixed address will do
      return std::nullopt;
    default: return std::nullopt;
  }
}

std::optional<App::KnobTarget> App::fader_target() {
  switch (fader_pin_ ? View::Track : view_) {
    case View::Track: { auto& tr = e_.track(t_); return KnobTarget{&tr.mix.level_db, 0, (tr.mix.level_db + 60.0f) / 66.0f}; }
    case View::Perform: { auto& m = e_.macros()[static_cast<size_t>(macro_sel_)]; return KnobTarget{&m.value, 0, m.value}; }
    case View::Mod: {
      auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
      if (m.type == engine::Modulator::Seq && mod_steps_) return KnobTarget{&m.steps[static_cast<size_t>(mod_step_sel_)], 0, m.steps[static_cast<size_t>(mod_step_sel_)]};
      return KnobTarget{&m.depth, 0, m.depth};
    }
    case View::Mix: return KnobTarget{&e_.main_db, 0, (e_.main_db + 24.0f) / 30.0f};
    case View::Keys: {
      auto* s = e_.track(t_).source();
      const int ai = s ? params::param_index(s->spec(), "APX") : -1;
      if (ai >= 0) return KnobTarget{s, ai, s->get(ai)};
      return std::nullopt;
    }
    case View::Step: {
      auto& tr = e_.track(t_);
      if (!engine::Engine::sequenced(tr.source())) return std::nullopt;
      auto& st = sel_step();
      return KnobTarget{&st.vel, 0, st.vel};
    }
    default: return std::nullopt;  // SCENE's morph starts from where the fader is; lists scroll
  }
}

void App::absolute(surface::Control c, int value) {
  const int col = c == surface::Control::K1 ? 0 : c == surface::Control::K2 ? 1 : 2;
  const float pos01 = static_cast<float>(value) / 127.0f;
  const float delta = knob_pos_[static_cast<size_t>(col)] < 0 ? 0.0f : pos01 - knob_pos_[static_cast<size_t>(col)];
  knob_pos_[static_cast<size_t>(col)] = pos01;
  const bool fine = held_[static_cast<size_t>(Button::Shift)];
  if (help_) { std::string k = col == 0 ? "K1" : col == 1 ? "K2" : "K3"; explain(k, k); return; }
  auto g = e_.lock();
  if (!fine && !erase_) {  // Catch: wait until the knob reaches the value
    if (auto k = knob_target(col); k && k->key) {
      auto& p = knob_[static_cast<size_t>(col)];
      if (!catches(p, *k, pos01)) {
        const std::string kn = col == 0 ? "K1" : col == 1 ? "K2" : "K3";
        say(kn + (k->cur > pos01 ? " · TURN UP TO CATCH" : " · TURN DOWN TO CATCH"), 700);
        return;
      }
    }
  }
  if (erase_ && view_ == View::Track) {  // ERASE + knob: back to the default
    auto* d = dev();
    int idx = param_at(d, col);
    if (idx >= 0) { begin_edit(d); d->set(idx, params::default_norm(d->spec().params[idx])); say(d->label(idx) + " DEFAULT"); }
    return;
  }
  switch (view_) {
    case View::Track: {
      auto* d = dev();
      int idx = param_at(d, col);
      if (map_) {  // MAP: the knob sets how much the selected modulator moves this parameter
        auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
        engine::ModTarget* slot = nullptr;
        for (auto& tg : m.targets) if (tg.pos == pos_ && tg.param == idx) slot = &tg;
        if (!slot) for (auto& tg : m.targets) if (tg.pos < 0) { slot = &tg; tg.pos = pos_; tg.param = idx; tg.amount = 0; break; }
        if (slot && idx >= 0) { slot->amount = dsp::clampf(slot->amount + delta * 2.0f, -1, 1); static constexpr const char* kSym[] = {"△", "□", "⬡", "○"};  // one per modulator, as on the MOD view
          say(std::string("MOD ") + kSym[std::clamp(mod_sel_, 0, 3)] + " → " + d->label(idx) + " " + std::to_string(static_cast<int>(slot->amount * 100))); }
        return;
      }
      turn_param(d, idx, pos01, knob_[static_cast<size_t>(col)], fine, delta);
      if (e_.seq_rec && e_.playing() && idx >= 0 && engine::Engine::sequenced(e_.track(t_).source())) {  // motion recording
        const int voice = lock_voice(d, idx);
        e_.record_lock(t_, pos_, idx, voice, d->get(idx));
        d->set_lock(idx, d->get(idx), voice);
        e_.track(t_).locked = true;
      }
      break;
    }
    case View::Mix: {
      auto& tr = e_.track(col);
      if (route_) { tr.mix.send[static_cast<size_t>((t_ + 1 + col) % 4)] = pos01; break; }  // sends from the focused track
      if (mix_page_ == 0) { if (e_.track(col).mix.level_db > -61) tr.mix.level_db = dsp::lerp(-60.0f, 6.0f, pos01); }
      else tr.mix.pan = pos01 * 2 - 1;
      break;
    }
    case View::Perform: {
      auto& m = e_.macros()[static_cast<size_t>(macro_sel_)];
      if (col == 2) m.targets[0].amount = pos01 * 2 - 1;
      if (col == 0) m.value = pos01;
      break;
    }
    case View::Mod: {
      auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
      if (m.type == engine::Modulator::Seq && mod_steps_) {  // SEQ steps: VALUE, LENGTH, GLIDE
        if (col == 0) m.steps[static_cast<size_t>(mod_step_sel_)] = pos01;
        if (col == 1) m.seq_len = 1 + static_cast<int>(std::lround(pos01 * (engine::kSeqSteps - 1)));
        if (col == 2) m.glide = pos01;
        break;
      }
      if (col == 0) { m.type = static_cast<engine::Modulator::Type>(std::clamp(static_cast<int>(pos01 * (engine::Modulator::kTypes - 0.01f)), 0, engine::Modulator::kTypes - 1)); if (m.type != engine::Modulator::Seq) mod_steps_ = false; }
      if (col == 1) m.rate = std::clamp(static_cast<int>(pos01 * 12.99f), 0, 12);
      if (col == 2) m.depth = pos01;
      break;
    }
    case View::Keys: {
      if (arp_page_) { arp_knob(col, pos01); break; }
      auto* s = e_.track(t_).source();
      int ri = s ? params::param_index(s->spec(), "ROOT") : -1;
      if (col == 1 && ri >= 0) s->set(ri, pos01);
      if (col == 2) keys_oct_ = std::clamp(static_cast<int>(pos01 * 6.99f) - 2, -2, 4);
      break;
    }
    case View::Step: step_knob(col, pos01, delta); break;
    case View::Scene:
      if (col == 1) e_.set_bpm(dsp::lerp(40.0f, 240.0f, pos01));
      if (col == 0) e_.launch_quantize = std::clamp(static_cast<int>(pos01 * 2.99f), 0, 2);
      break;
    default: break;
  }
}

void App::encoder(int delta) {
  if (help_) { explain("ENCODER", "ENCODER"); return; }
  if (held_[static_cast<size_t>(Button::TapTempo)]) { auto g = e_.lock(); e_.set_bpm(e_.bpm() + static_cast<float>(delta) * (held_[static_cast<size_t>(Button::Shift)] ? 0.1f : 1.0f)); say("TEMPO " + std::to_string(static_cast<int>(e_.bpm() + 0.5f))); return; }
  if (list_.mode != ListState::Mode::None) { auto g = e_.lock(); list_.index = std::clamp(list_.index + delta, 0, std::max(0, static_cast<int>(list_.items.size()) - 1)); return; }
  auto g = e_.lock();
  const bool fine = held_[static_cast<size_t>(Button::Shift)];
  switch (view_) {
    case View::Track: {
      if (temp_held_) {  // TEMP held: ENCODER sets how long TEMP off takes to glide back
        e_.temp_fade = std::clamp(e_.temp_fade + delta, 0, engine::kTempFadeCount - 1);
        temp_fade_edited_ = true;
        say(std::string("TEMP FADE ") + engine::kTempFadeNames[e_.temp_fade]);
        return;
      }
      auto* d = dev();
      int idx = param_at(d, 3);
      if (idx < 0) return;
      if (edit_target_ != d) begin_edit(d);
      int steps = params::steps(d->spec().params[idx]);
      float step = steps > 1 ? 1.0f / static_cast<float>(steps - 1) : (fine ? 0.002f : 0.01f);
      d->set(idx, d->get(idx) + static_cast<float>(delta) * step);
      break;
    }
    case View::Mix:
      if (mix_page_ == 0) { auto& tr = e_.track(3); tr.mix.level_db = dsp::clampf(tr.mix.level_db + static_cast<float>(delta) * 0.5f, -60, 6); }
      else e_.main_db = dsp::clampf(e_.main_db + static_cast<float>(delta) * 0.5f, -24, 6);
      break;
    case View::Scene: { int s = std::clamp(e_.playing_scene() + delta, 0, engine::kScenes - 1); if (e_.scene_stored(s)) e_.cue_scene(s); break; }
    case View::Perform: macro_sel_ = std::clamp(macro_sel_ + delta, 0, 7); break;
    case View::Mod: {
      auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
      if (m.type == engine::Modulator::Seq && mod_steps_) { mod_step_sel_ = std::clamp(mod_step_sel_ + delta, 0, engine::kSeqSteps - 1); break; }
      m.shape = (m.shape + delta + 4) % 4;
      break;
    }
    case View::Keys: if (arp_page_) arp_encoder(delta); else full_level_ = delta > 0; break;
    case View::Step: step_encoder(delta); break;
    default: break;
  }
}

void App::fader(int value) {
  const float pos01 = static_cast<float>(value) / 127.0f;
  if (help_) { explain("FADER", "FADER"); return; }
  auto g = e_.lock();
  if (auto k = fader_target(); k && k->key && !catches(fader_pick_, *k, pos01)) {
    say(k->cur > pos01 ? "FADER · PUSH UP TO CATCH" : "FADER · PULL DOWN TO CATCH", 700);
    return;
  }
  View job = fader_pin_ ? View::Track : view_;
  switch (job) {
    case View::Track: { auto& tr = e_.track(t_); tr.mix.level_db = dsp::lerp(-60.0f, 6.0f, pos01); say("FADER · LEVEL " + std::to_string(t_ + 1) + (fader_pin_ ? " · PIN" : ""), 600); break; }
    case View::Scene: e_.morph(pos01); say("MORPH " + std::to_string(static_cast<int>(pos01 * 100)) + "%", 600); break;
    case View::Perform: e_.macros()[static_cast<size_t>(macro_sel_)].value = pos01; break;
    case View::Mod: {
      auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
      if (m.type == engine::Modulator::Seq && mod_steps_) m.steps[static_cast<size_t>(mod_step_sel_)] = pos01;
      else m.depth = pos01;
      break;
    }
    case View::Mix: e_.main_db = dsp::lerp(-24.0f, 6.0f, pos01); break;
    case View::Keys: {
      auto* s = e_.track(t_).source();
      int ai = s ? params::param_index(s->spec(), "APX") : -1;
      if (ai >= 0) { s->set(ai, pos01); say("FADER · APX " + std::to_string(static_cast<int>(pos01 * 100)), 600); }
      break;
    }
    case View::Project: case View::Browser:  // scroll the list
      if (list_.mode != ListState::Mode::None && !list_.items.empty())
        list_.index = std::clamp(static_cast<int>(std::lround(pos01 * static_cast<float>(list_.items.size() - 1))), 0, static_cast<int>(list_.items.size()) - 1);
      break;
    case View::Step: {  // the selected step's velocity
      auto& tr = e_.track(t_);
      if (engine::Engine::sequenced(tr.source())) sel_step().vel = pos01;
      break;
    }
    default: break;
  }
}

/* ---------------------------------------------------------------- TRACK view helpers */

dsp::Device* App::dev() {
  auto& tr = e_.track(t_);
  pos_ = std::clamp(pos_, 0, static_cast<int>(tr.lane.size()) - 1);
  return tr.lane[static_cast<size_t>(pos_)].get();
}
int App::page(const dsp::Device* d) const { auto it = page_.find(d); return it == page_.end() ? 0 : it->second; }
int App::row(const dsp::Device* d) const { auto it = row_.find(d); return it == row_.end() ? 0 : it->second; }
int App::param_at(const dsp::Device* d, int col) const { return params::at_slot(d->spec(), page(d) * 8 + row(d) * 4 + col); }

void App::begin_edit(dsp::Device* d) {
  edit_target_ = d;
  Edit e;
  e.t = t_; e.pos = pos_; e.id = std::string(d->id());
  for (int k = 0; k < d->count(); ++k) e.before[static_cast<size_t>(k)] = d->get(k);
  undo_.push_back(e);
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
}

void App::undo(bool redo) {
  auto g = e_.lock();
  auto& from = redo ? redo_ : undo_;
  auto& to = redo ? undo_ : redo_;
  if (from.empty()) { say(redo ? "NOTHING TO REDO" : "NOTHING TO UNDO"); return; }
  Edit e = from.back();
  from.pop_back();
  auto& tr = e_.track(e.t);
  if (e.pattern) {  // a PRINT: swap the pattern and GEN's MODE back
    Edit now_state = e;
    now_state.pattern = std::make_shared<engine::Pattern>(tr.pattern);
    now_state.gen_mode = tr.gen.v[0];
    tr.pattern = *e.pattern;
    tr.gen.v[0] = e.gen_mode;
    to.push_back(now_state);
    say(redo ? "REDO PRINT" : "UNDO PRINT");
    return;
  }
  if (e.pos >= static_cast<int>(tr.lane.size()) || tr.lane[static_cast<size_t>(e.pos)]->id() != e.id) { say("CAN'T UNDO: LANE CHANGED"); return; }
  auto* d = tr.lane[static_cast<size_t>(e.pos)].get();
  Edit now_state = e;
  for (int k = 0; k < d->count(); ++k) { now_state.before[static_cast<size_t>(k)] = d->get(k); d->set(k, e.before[static_cast<size_t>(k)]); }
  to.push_back(now_state);
  edit_target_ = nullptr;
  say(redo ? "REDO" : "UNDO");
}

void App::open_list(ListState::Mode mode) {  // engine lock held by the caller
  list_ = ListState{};
  list_.mode = mode;
  list_.pos = pos_;
  auto& tr = e_.track(t_);
  const int left = params::kBudget - e_.project_cost();
  auto cur = pos_ < static_cast<int>(tr.lane.size()) ? tr.lane[static_cast<size_t>(pos_)].get() : nullptr;
  const int freed = cur && !tr.bypass[static_cast<size_t>(pos_)] ? cur->spec().cost : 0;
  auto add_device = [&](const params::DeviceSpec& s, int budget) {
    list_.items.push_back(s.name);
    list_.ids.push_back(s.id);
    bool over = s.cost > budget;
    list_.notes.push_back(std::to_string(s.cost) + "%" + (over ? " OVER" : ""));
    list_.flags.push_back((cur && s.id == cur->id() ? 1 : 0) | (over ? 2 : 0));
  };
  switch (mode) {
    case ListState::Mode::Source:
      list_.title = "SOURCES";
      for (int i = 0; i < params::kDeviceCount; ++i) if (params::kDevices[i].kind == params::DeviceKind::Source) add_device(params::kDevices[i], left + freed);
      break;
    case ListState::Mode::Core:
      list_.title = cur->spec().name;
      add_device(cur->spec(), left + freed);
      list_.items.push_back("OFF"); list_.ids.push_back("OFF"); list_.notes.push_back("0%"); list_.flags.push_back(tr.bypass[static_cast<size_t>(pos_)] ? 1 : 0);
      list_.flags[0] = tr.bypass[static_cast<size_t>(pos_)] ? 0 : 1;
      if (tr.bypass[static_cast<size_t>(pos_)] && cur->spec().cost > left) list_.flags[0] |= 2;
      break;
    case ListState::Mode::Insert: case ListState::Mode::Add:
      list_.title = "EFFECTS";
      for (int i = 0; i < params::kDeviceCount; ++i) {
        const auto& s = params::kDevices[i];
        if (s.kind != params::DeviceKind::Insert) continue;
        bool in_lane = false;
        for (auto& d : tr.lane) if (d->id() == s.id && d.get() != cur) in_lane = true;
        if (!in_lane) add_device(s, left + (mode == ListState::Mode::Insert ? freed : 0));
      }
      if (mode == ListState::Mode::Insert) { list_.items.push_back("REMOVE"); list_.ids.push_back("REMOVE"); list_.notes.push_back(""); list_.flags.push_back(0); }
      break;
    case ListState::Mode::Browser: {
      list_.title = "SAMPLES";
      auto dir = files::samples_dir();
      for (auto& f : files::list_dir(dir)) {
        if (f.back() == '/') continue;
        list_.items.push_back(f); list_.ids.push_back(dir + "/" + f); list_.notes.push_back(""); list_.flags.push_back(0);
      }
      if (list_.items.empty()) { list_.items.push_back("NO .WAV FILES ON THE CARD"); list_.ids.push_back(""); list_.notes.push_back(""); list_.flags.push_back(2); }
      break;
    }
    case ListState::Mode::Project: {
      list_.title = "PROJECT";
      list_.items.push_back("SAVE AS NEW"); list_.ids.push_back("+"); list_.notes.push_back(""); list_.flags.push_back(0);
      for (auto& f : files::list_dir(files::projects_dir(), "\x01")) {
        if (f.back() != '/') continue;
        std::string n = f.substr(0, f.size() - 1);
        list_.items.push_back(n); list_.ids.push_back(n); list_.notes.push_back("LOAD"); list_.flags.push_back(0);
      }
      break;
    }
    case ListState::Mode::None: break;
  }
  for (size_t i = 0; i < list_.flags.size(); ++i) if (list_.flags[i] & 1) list_.index = static_cast<int>(i);
}

void App::list_select() {
  auto g = e_.lock();
  if (list_.items.empty()) return;
  const auto i = static_cast<size_t>(list_.index);
  const std::string id = list_.ids[i];
  if (list_.flags[i] & 2) { say("NOT ENOUGH DSP · " + std::to_string(params::kBudget - e_.project_cost()) + "% LEFT"); return; }
  auto& tr = e_.track(t_);
  auto mode = list_.mode;
  list_ = ListState{};
  switch (mode) {
    case ListState::Mode::Source: case ListState::Mode::Insert:
      if (id == "REMOVE") { e_.remove(t_, pos_); pos_ = std::max(0, pos_ - 1); say("REMOVED"); break; }
      if (e_.replace(t_, pos_, id)) say("LOADED " + std::string(params::find(id)->name));
      break;
    case ListState::Mode::Core:
      if ((id == "OFF") != static_cast<bool>(tr.bypass[static_cast<size_t>(pos_)])) e_.toggle_bypass(t_, pos_);
      say(std::string(dev()->spec().name) + (tr.bypass[static_cast<size_t>(pos_)] ? " OFF" : " ON"));
      break;
    case ListState::Mode::Add:
      if (e_.add(t_, id, add_at_)) {
        const int n = static_cast<int>(tr.lane.size());
        pos_ = add_at_ >= 1 && add_at_ < n ? add_at_ : n - 1;
        const std::string before = pos_ > 0 ? std::string(tr.lane[static_cast<size_t>(pos_ - 1)]->spec().name) : "";
        say("ADDED " + std::string(params::find(id)->name) + " AFTER " + before + " · B2 MOVE");
      }
      add_at_ = -1;
      break;
    case ListState::Mode::Browser: {
      view_ = prev_view_;
      auto* s = tr.source();
      if (!s || !s->uses_sample() || id.empty()) { say("PICK A STREAM, LOOPER, SAMPLER OR STRETCH TRACK"); break; }
      // the budget counts what's loaded now, minus what this load replaces
      const size_t used = files::memory_in_use(e_) - s->memory_bytes();
      const size_t free_bytes = files::kMemoryBudget > used ? files::kMemoryBudget - used : 0;
      const bool stream = s->id() == "stream";
      g.unlock();  // reading the card can take a while; don't hold the audio thread up
      auto* lp = dynamic_cast<dsp::Looper*>(s);
      const double max_s = lp ? lp->tape_seconds() : 0;  // LOOPER keeps its first TAPE seconds
      auto got = files::prepare_sample(id, stream, free_bytes, max_s);
      g.lock();
      s = tr.source();  // the lane may have changed while the file was read
      if (!s || !s->uses_sample()) break;
      const std::string name = id.substr(id.rfind('/') + 1);
      if (got.disk && s->set_disk(got.disk)) { say("STREAMING " + name + " FROM THE CARD", 1800); break; }
      if (!got.sample) { say("LOAD FAILED: " + got.error, 2500); break; }
      s->set_sample(got.sample);
      const size_t left = files::kMemoryBudget - std::min(files::kMemoryBudget, files::memory_in_use(e_));
      say(got.trimmed ? "LOADED THE FIRST " + params::format(lp->spec().params[params::param_index(lp->spec(), "TAPE")], params::to_norm(lp->spec().params[params::param_index(lp->spec(), "TAPE")], static_cast<float>(max_s))) + " OF " + name + " · TAPE" : "LOADED " + name + " · " + std::to_string(left >> 20) + " MB FREE", got.trimmed ? 2200 : 1500);
      break;
    }
    case ListState::Mode::Project: {
      view_ = prev_view_;
      std::string err;
      if (id == "+") {
        std::string name = "PROJECT-" + std::to_string(files::list_dir(files::projects_dir(), "\x01").size() + 1);
        say(files::save_project(e_, name, &err) ? "SAVED " + name : "SAVE FAILED: " + err, 2500);
      } else {
        bool ok = files::load_project(e_, id, &err);
        page_.clear(); row_.clear(); pos_ = 0;
        say(ok ? "LOADED " + id : "LOAD FAILED: " + err, 2500);
      }
      break;
    }
    case ListState::Mode::None: break;
  }
}

void App::lane_pad(int p) {
  auto& tr = e_.track(t_);
  const int n = static_cast<int>(tr.lane.size());
  if (p >= n) {
    if (p == n && e_.has_room(t_)) { add_at_ = std::clamp(pos_ + 1, 1, n); pos_ = p; open_list(ListState::Mode::Add); }
    return;
  }
  if (erase_) { erase_lane(p); return; }
  if (pos_ == p && !move_) {
    auto* d = tr.lane[static_cast<size_t>(p)].get();
    if (d->spec().pages > 1) { page_[d] = page_[d] ? 0 : 1; row_[d] = 0; }
  }
  pos_ = p;
  if (move_ && p == 0) { move_ = false; say("SOURCE STAYS FIRST · MOVE OFF"); }
  for (auto& k : knob_) k = Pickup{};
}

void App::erase_lane(int p) {
  auto& tr = e_.track(t_);
  pos_ = p;
  if (p == 0) { say("SOURCE STAYS · B3 SWAPS IT"); return; }
  auto* d = tr.lane[static_cast<size_t>(p)].get();
  std::string name = d->spec().name;
  if (d->spec().kind == params::DeviceKind::Insert) { e_.remove(t_, p); pos_ = p - 1; say("REMOVED " + name); return; }
  bool was_off = tr.bypass[static_cast<size_t>(p)];
  e_.toggle_bypass(t_, p);
  if (was_off == static_cast<bool>(tr.bypass[static_cast<size_t>(p)])) say("NOT ENOUGH DSP");
  else say(name + (tr.bypass[static_cast<size_t>(p)] ? " OFF" : " ON"));
}

void App::copy_paste() {
  auto g = e_.lock();
  if (view_ != View::Track) {  // in other views, COPY takes the focused track's pattern
    static engine::Pattern clip_pattern;
    static bool have = false;
    if (!have) { clip_pattern = e_.track(t_).pattern; have = true; say("COPIED PATTERN " + std::to_string(t_ + 1)); }
    else { e_.track(t_).pattern = clip_pattern; have = false; say("PASTED PATTERN → " + std::to_string(t_ + 1)); }
    return;
  }
  auto* d = dev();
  if (!clip_.full) {
    clip_.id = std::string(d->id()); clip_.full = true;
    for (int k = 0; k < d->count(); ++k) clip_.v[static_cast<size_t>(k)] = d->get(k);
    say("COPIED " + std::string(d->spec().name) + " · SHIFT+ERASE TO PASTE");
    return;
  }
  if (clip_.id == d->id()) {
    begin_edit(d);
    for (int k = 0; k < d->count(); ++k) d->set(k, clip_.v[static_cast<size_t>(k)]);
    clip_.full = false;
    say("PASTED " + std::string(d->spec().name) + " → " + std::to_string(t_ + 1));
    return;
  }
  const auto* s = params::find(clip_.id);
  if (s && s->kind == params::DeviceKind::Insert && e_.add(t_, clip_.id)) {
    auto& tr = e_.track(t_);
    auto* nd = tr.lane.back().get();
    for (int k = 0; k < nd->count(); ++k) nd->set(k, clip_.v[static_cast<size_t>(k)]);
    pos_ = static_cast<int>(tr.lane.size()) - 1;
    clip_.full = false;
    say("PASTED " + std::string(s->name) + " AT THE END");
    return;
  }
  say("PASTE: FOCUS " + std::string(s ? s->name : "?") + (s && s->kind == params::DeviceKind::Insert ? " OR A LANE WITH ROOM" : ""));
}

/* ---------------------------------------------------------------- pads */

void App::pad(int p, bool down, int value, int64_t now) {
  (void)now;
  const float vel = full_level_ ? 1.0f : std::max(0.05f, static_cast<float>(value) / 127.0f);
  if (down && held_[static_cast<size_t>(Button::Shift)]) { shift_pad(p); return; }
  if (help_) { if (down) explain("P" + std::to_string(p), "PAD " + std::to_string(p)); return; }
  switch (view_) {
    case View::Track: track_pad(p, down, vel); break;
    case View::Scene: scene_pad(p, down); break;
    case View::Perform: perform_pad(p, down, vel); break;
    case View::Mod:
      if (mod_steps_ && e_.track(t_).mods[static_cast<size_t>(mod_sel_)].type == engine::Modulator::Seq && p <= 16) mod_seq_pad(p, down, vel);
      else mod_pad(p, down);
      break;
    case View::Mix: mix_pad(p, down); break;
    case View::Keys: keys_pad(p, down, vel); break;
    case View::Step: step_pad(p, down); break;
    default: break;
  }
}

void App::pad_pressure(int p, int value) {
  const float pr = static_cast<float>(value) / 127.0f;
  auto g = e_.lock();
  if (view_ == View::Keys && held_notes_[static_cast<size_t>(p - 1)] != -9999) e_.pressure(t_, held_notes_[static_cast<size_t>(p - 1)], pr);
  if (view_ == View::Perform) {
    int m = p >= 5 && p <= 12 ? p - 5 : p >= 13 ? 8 + (p - 13) : -1;
    if (m >= 0) e_.macros()[static_cast<size_t>(m)].value = latch_ ? std::max(e_.macros()[static_cast<size_t>(m)].value, pr) : pr;
  }
  if ((view_ == View::Track || view_ == View::Perform) && p <= 4) {
    if (auto* s = e_.track(t_).source()) s->pressure(0, pr);
  }
}

// REC on STREAM or LOOPER (SAMPLE RECORD, or the track's REC pad). A new LOOPER loop
// reserves its tape first, so it's checked against the sample memory budget here.
// STREAM, when it's empty or already playing from the card, records a take straight
// to the card instead: as long as you like, played back once it's finished.
void App::looper_or_stream_rec(dsp::Device* s, std::unique_lock<std::mutex>& g) {
  if (auto* st = dynamic_cast<dsp::Stream*>(s); st && (st->card_recording() || st->memory_bytes() == 0 || st->disk())) {
    if (st->card_recording()) {  // stop: finish the file (without the lock), then play it like any loaded file
      auto rec = std::static_pointer_cast<files::DiskRecorder>(st->take_recorder());
      const size_t used = files::memory_in_use(e_);
      const size_t free_bytes = files::kMemoryBudget > used ? files::kMemoryBudget - used : 0;
      const double secs = rec->seconds();
      const bool full = rec->failed();
      g.unlock();
      std::string err;
      const bool ok = rec->finish(&err);
      files::Loaded got;
      if (ok) got = files::prepare_sample(rec->path(), true, free_bytes);
      g.lock();
      const std::string name = rec->path().substr(rec->path().rfind('/') + 1);
      if (!ok) { say("TAKE FAILED: " + err, 2500); return; }
      if (e_.track(t_).source() == st) {
        if (got.disk) st->set_disk(got.disk);
        else if (got.sample) st->set_sample(got.sample);
      }
      const int t = static_cast<int>(secs);
      char len[24]; std::snprintf(len, sizeof len, "%d:%02d", t / 60, t % 60);
      say(std::string(full ? "CARD FULL · " : "") + "TAKE " + len + " SAVED AS " + name, 2500);
      return;
    }
    // start: a new file in CHISEL/samples, named for the track and numbered
    const std::string dir = files::sd_root() + "/CHISEL/samples";
    std::string path;
    for (int n = 1; n < 10000; ++n) {
      char b[48]; std::snprintf(b, sizeof b, "/TAKE-T%d-%03d.wav", t_ + 1, n);
      struct stat sb {};
      if (::stat((dir + b).c_str(), &sb) != 0) { path = dir + b; break; }
    }
    g.unlock();
    ::mkdir((files::sd_root() + "/CHISEL").c_str(), 0755); ::mkdir(dir.c_str(), 0755);
    std::string err;
    auto rec = path.empty() ? nullptr : files::DiskRecorder::open(path, &err);
    g.lock();
    if (!rec) { say("CAN'T RECORD TO THE CARD: " + (err.empty() ? std::string("NO FREE NAME") : err), 2500); return; }
    if (e_.track(t_).source() != st) return;
    st->set_recorder(rec);
    say("RECORDING TO THE CARD · " + path.substr(path.rfind('/') + 1), 1500);
    return;
  }
  auto* lp = dynamic_cast<dsp::Looper*>(s);
  if (lp && !s->recording() && s->memory_bytes() == 0) {
    const double secs = lp->planned_seconds(static_cast<double>(e_.bpm()));
    const auto need = static_cast<size_t>(secs * dsp::kSr) * 8;
    const size_t used = files::memory_in_use(e_);
    const size_t free_bytes = files::kMemoryBudget > used ? files::kMemoryBudget - used : 0;
    if (need > free_bytes) { say("TAPE NEEDS " + std::to_string(need >> 20) + " MB, " + std::to_string(free_bytes >> 20) + " MB FREE · SHORTEN TAPE", 2500); return; }
  }
  const bool was_free = lp && lp->free_length() && s->recording();
  s->action(3, true, 1);
  if (lp && lp->recording()) say(lp->free_length() ? "RECORDING · REC AGAIN SETS THE LOOP" : "RECORDING", 1500);
  else if (was_free) say("LOOP SET", 900);
  else say(s->recording() ? "RECORDING" : "RECORD STOPPED");
}

}  // namespace chisel
