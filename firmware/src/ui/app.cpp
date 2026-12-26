// Input handling: buttons, pads, knobs, the ENCODER and the fader, lists and undo.
// Screens, pads per screen and lights are in views.cpp.
#include "dsp/scales.hpp"
#include "ui/app.hpp"
#include "dsp/slicers.hpp"

#include <filesystem>
#include <algorithm>
#include <cmath>

#include "dsp/sources.hpp"
#include "engine/disk.hpp"
#include <sys/stat.h>
#include "engine/files.hpp"

namespace magpie {

using surface::Button;
using surface::Event;

App::App(engine::Engine& e, surface::Port& out) : e_(e), out_(out), midi_(e) {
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

void App::start() { scan_modules(); load_settings(); if (engine::Engine::classic_tracks && !touched_) { auto g = e_.lock(); e_.dress_tracks(true); } offer_recovery(); update_lights(); }

void App::shutdown() {
  if (trace_) for (const auto& [what, n] : phantoms_) std::fprintf(stderr, "magpie: nobody did these, %d times: %s\n", n, what.c_str());
  for (const auto& b : surface::buttons()) { auto bytes = surface::button_light(b.id, surface::Level::Off); if (!bytes.empty()) out_.write(bytes); }
  for (int p = 1; p <= 16; ++p) out_.write(surface::pad_colour(p, 0, 0, 0));
  for (int k = 0; k < 8; ++k) out_.write(surface::bank_light(k, surface::Level::Off));
  auto g = e_.lock();
  e_.stop();
  g.unlock();
  std::string err;  // leaving mustn't lose anything: it's in PROJECT next time, and so is the one before
#if !defined(__wasm__)  // the browser has no card
  if (touched_) {
    std::error_code ec;
    const std::filesystem::path dir = files::projects_dir();
    if (std::filesystem::exists(dir / "LAST-SESSION", ec)) {
      std::filesystem::remove_all(dir / "LAST-SESSION-2", ec);
      std::filesystem::rename(dir / "LAST-SESSION", dir / "LAST-SESSION-2", ec);
    }
  }
#endif
  bounce_stop_ = export_stop_ = true;
  if (exporting_.joinable()) exporting_.join();
  if (bouncing_.joinable()) bouncing_.join();
  if (touched_ && !files::save_project(e_, "LAST-SESSION", &err)) std::fprintf(stderr, "magpie: last session not saved: %s\n", err.c_str());
  else autosave_done();  // if that didn't work, AUTOSAVE stays, and the next start offers it
  if (saving_.joinable()) saving_.join();
  g.lock();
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

// While K1-K3 are really turning, nothing else may turn the page or change the screen: a hand on
// a knob is easily on a button too, and the panel may send things nobody pressed.
bool App::stray(const Event& ev, int64_t now) {
  using T = Event::Type;
  if (ev.type == T::Absolute) {
    const int c = ev.control == surface::Control::K1 ? 0 : ev.control == surface::Control::K2 ? 1 : ev.control == surface::Control::K3 ? 2 : -1;
    if (c < 0) return false;
    // A value this knob hasn't just had is a turn, however small. A resting pot flickers between two
    // values, and those it has just had.
    auto& v = turn_from_[static_cast<size_t>(c)];
    if (v[0] < 0) { v = {ev.value, ev.value}; return false; }  // where it was when MAGPIE started
    if (ev.value != v[0] && ev.value != v[1]) {
      v = {v[1], ev.value};
      const int64_t gap = now - turned_at_;
      turned_ = true;
      turned_at_ = now;
      quiet_at_ = now + (gap < 1200 ? std::clamp<int64_t>(gap * 5 / 2, 300, 1500) : 1000);  // a slow turn is still a turn between its clicks. After the first one I can't know how slow it is, so I wait longest; quick clicks shorten it
    }
    return false;
  }
  if (!guard_) return false;
  if (ev.type == T::ButtonUp) { bool& s = stray_[static_cast<size_t>(ev.button)]; const bool was = s; s = false; return was; }
  if (ev.type == T::PadDown) pad_at_ = now;
  if (ev.type == T::ButtonDown) stray_[static_cast<size_t>(ev.button)] = false;  // a new press: whatever came of the last one is over, or its release would be lost and the button stuck down
  // the ENCODER and −/+ are right beside the pads: a hard hit brushes them
  // A brush is one click, or comes with the hit. Holding a pad to hear a sound while I turn through its effects
  // is on purpose, and shows as a second click the same way: from there on it turns as usual. A pad that says
  // nothing any more (no hit, no pressure) isn't a hand, so it holds nothing back.
  if (ev.type == T::PadPressure && ev.value > 0) leaned_at_ = now;
  const bool free = view_ == View::Step || taps_[static_cast<size_t>(Button::Seq)].down || list_.mode != ListState::Mode::None || fx_down_ || bank_held(now);
  const bool just_hit = !free && now - pad_at_ < 250, playing_pads = just_hit || (!free && any_note_held() && now - std::max(pad_at_, leaned_at_) < 600);
  if (ev.type == T::Encoder && playing_pads) {
    if (held_[static_cast<size_t>(Button::TapTempo)]) return false;
    const int way = ev.delta > 0 ? 1 : -1;
    const bool again = !just_hit && way == nudge_ && now - nudge_at_ < 700;
    nudge_ = just_hit ? 0 : way; nudge_at_ = now;
    if (!again) return true;
  }
  if (playing_pads && ev.type == T::ButtonDown && (ev.button == Button::EncoderPush || ev.button == Button::Minus || ev.button == Button::Plus)) return stray_[static_cast<size_t>(ev.button)] = true;
  if (now >= quiet_at_) return false;
  if (ev.type == T::Encoder) return !held_[static_cast<size_t>(Button::TapTempo)];
  if (ev.type != T::ButtonDown) return false;
  if (ev.button == Button::TapTempo && shift()) return stray_[static_cast<size_t>(ev.button)] = true;  // tapping is fine; SHIFT + TAP opens METRONOME
  switch (ev.button) {
    case Button::B1: case Button::B2: case Button::B3: case Button::EncoderPush: case Button::Minus: case Button::Plus: case Button::PadBank:
    case Button::Sample: case Button::Seq: case Button::PadFx: case Button::KnobFx: case Button::Mute: case Button::SampleSelect: case Button::SampleRecord:
    case Button::Levels16: case Button::Chop: case Button::NoteRepeat: case Button::Loop:
      stray_[static_cast<size_t>(ev.button)] = true;
      return true;
    default: return false;  // SHIFT, ERASE, PLAY, STOP, TAP and SEQ RECORD belong with a turning knob
  }
}

bool App::phantom(const Event& ev, int64_t now) {
  if (!guard_) return false;
  using T = Event::Type;
  auto out = [&](const char* what) { ++phantoms_[what]; return true; };
  if (ev.type == T::Absolute) {
    const int c = ev.control == surface::Control::K1 ? 0 : ev.control == surface::Control::K2 ? 1 : ev.control == surface::Control::K3 ? 2 : ev.control == surface::Control::Fader ? 3 : -1;
    if (c < 0) return false;
    auto& r = readings_[static_cast<size_t>(c)];
    const int by = ev.value - r.last, dir = by > 0 ? 1 : by < 0 ? -1 : 0;
    const bool near = r.last < 0 || std::abs(by) <= 16, going = dir == r.dir && now - r.at < 150;  // a real turn passes through what's between
    const bool agreed = r.held >= 0 && (std::abs(ev.value - r.held) <= 16 || (r.held - r.last) * (ev.value - r.held) > 0);
    if (!near && !going && !agreed) { r.held = ev.value; return out("knob readings far from the last, alone"); }
    r = Reading{ev.value, -1, dir ? dir : r.dir, now};
    return false;
  }
  if (ev.type == T::ButtonDown || ev.type == T::ButtonUp) {
    bool& in = pressed_[static_cast<size_t>(ev.button)];
    const bool was = in;
    in = ev.type == T::ButtonDown;
    return !in && !was && out("buttons let go that were never pressed");
  }
  if (ev.type != T::PadDown && ev.type != T::PadUp && ev.type != T::PadPressure) return false;
  if (ev.type != T::PadPressure) shook_at_ = now;  // even one too light to count
  bool& gone = pad_out_[static_cast<size_t>(ev.pad - 1)];
  if (ev.type == T::PadDown) {
    const bool light_hands = pad_touch_ == 0;  // TEXT AND TOUCH: LIGHT. Then a light hit is meant
    const bool turning = now - turned_at_ < 400;
    const bool picks = view_ == View::Record || list_.mode != ListState::Mode::None || bank_held(now);  // it would record over something, or change track. That takes a hit nobody could doubt
    const bool light = ev.value < (light_hands ? 5 : 10) || (turning && ev.value < (picks ? light_hands ? 25 : 50 : light_hands ? 20 : 30));
    gone = light && held_notes_[static_cast<size_t>(ev.pad - 1)] == -9999;  // one that's already down keeps its release, or its note would never end
    if (gone) light_[static_cast<size_t>(ev.pad - 1)] = {ev.value, now};
    return light && out(turning ? "light pad hits while a knob turned" : "pad hits too light to be one");
  }
  if (gone && ev.type == T::PadPressure && ev.value >= 12 && now - light_[static_cast<size_t>(ev.pad - 1)].at >= 8) {  // a shaken pad isn't pressed: there's a finger on it after all, so it plays
    gone = false;
    now_ = now;
    ++phantoms_["light hits that turned out to be a finger"];
    if (!help_) pad(ev.pad, true, std::max(light_[static_cast<size_t>(ev.pad - 1)].vel, ev.value), now);
    return false;
  }
  const bool was = gone;
  if (ev.type == T::PadUp) gone = false;
  return was;
}

bool App::deferred(const Event& ev, int64_t now) {
  using T = Event::Type;
  if (guard_ && b2_held_ && !b2_used_ && !map_latch_ && now - b2_down_ > 4000 && (turned_ || ev.type == T::Encoder)) b2_held_ = false;  // held this long and never used: nobody's holding it
  const bool is_button = ev.type == T::ButtonDown || ev.type == T::ButtonUp;
  bool taps = false;  // the buttons that take me somewhere
  if (is_button) switch (ev.button) {
    case Button::B1: case Button::B2: case Button::B3: case Button::Sample: case Button::Seq: case Button::PadFx: case Button::KnobFx:
    case Button::Mute: case Button::SampleSelect: case Button::SampleRecord: case Button::Levels16: case Button::Chop: case Button::Loop: taps = true; break;
    default: break;
  }
  auto press = [&](Button b) {  // as things were when it went down
    auto& t = taps_[static_cast<size_t>(b)];
    auto& sh = held_[static_cast<size_t>(Button::Shift)];
    const bool was_shift = sh, was_erase = erase_;
    sh = t.shift; erase_ = t.erase;
    now_ = now;
    button(b, true, now);
    sh = was_shift; erase_ = was_erase;
  };
  if (!taps && pick_scene(ev, now)) return true;
  if (!taps) {
    auto& fx = taps_[static_cast<size_t>(Button::KnobFx)];
    // Only in EFFECTS: from anywhere else, one KNOB FX nobody pressed would make the next pad I hit open this screen
    if (fx.down && !fx.spoiled && !fx_down_ && view_ == View::Effects && held_for_pads(fx.doubt, fx.at, now) && (ev.type == T::PadDown || ev.type == T::Encoder)) { press(Button::KnobFx); fx_used_ = true; }  // held for a pad or a turn: that's its other use, so it opens now
    if (ev.type == T::PadDown || ev.type == T::Encoder || turned_ || (ev.type == T::ButtonDown && ev.button != Button::Shift && ev.button != Button::Erase))
      for (auto& t : taps_) t.spoiled = true;
    if (turned_ && push_held_ && view_ == View::Effects) push_used_ = true;
    return false;
  }
  auto& t = taps_[static_cast<size_t>(ev.button)];
  if (auto& seq = taps_[static_cast<size_t>(Button::Seq)]; ev.type == T::ButtonDown && (ev.button == Button::Sample || ev.button == Button::KnobFx || ev.button == Button::Loop) && seq.down && !seq.shift && !seq.erase && !help_ && held_for_pads(seq.doubt, seq.at, now)) {
    quick_used_ = seq_steps_ = seq.spoiled = true;  // SEQ + the button of what the steps should show
    seq.at = now - 250;
    now_ = now;
    if (ev.button == Button::Loop) capture(); else steps_of(ev.button == Button::KnobFx);
    return true;
  }
  if (ev.type == T::ButtonDown) {
    for (auto& o : taps_) o.spoiled = true;  // two at once: neither, except the last
    // B2 has a use while it's held on these three: mapping, and TEMP's fade
    // (but not one that came along with a pad: a hit may have done it, and the next knob I turn would map a modulator)
    if (ev.button == Button::B2 && !(guard_ && now - shook_at_ < 100) && !help_ && list_.mode == ListState::Mode::None && (view_ == View::Effects || view_ == View::Mix || view_ == View::Perform)) { t = Tap{}; return false; }
    t = Tap{true, false, shift(), erase_, now - shook_at_ < 100, now};
    if (ev.button == Button::Seq) quick_used_ = seq_steps_ = false;
    return true;
  }
  if (!t.down) return false;
  t.down = false;
  if (ev.button == Button::KnobFx && fx_down_) return false;  // it opened already: letting go is its own business
  if (t.spoiled) return true;
  if (ev.button == Button::Seq && !t.shift && !t.erase && !help_ && now - t.at > 700) return true;  // held to look at the scenes, and let go without picking one
  if (!whole(t.at, now)) { ++phantoms_[std::string(surface::info(ev.button).name) + ", not a whole press"]; return true; }
  press(ev.button);
  button(ev.button, false, now);
  return true;
}

std::string App::place() const {
  const auto& tr = e_.track(t_);
  const auto& d = *tr.lane[static_cast<size_t>(std::clamp(view_ == View::Sound ? 0 : pos_, 0, static_cast<int>(tr.lane.size()) - 1))];
  return std::to_string(static_cast<int>(view_)) + "/" + std::to_string(t_) + "/" + std::string(d.id()) + "/" + std::to_string(page(&d)) + "/" + std::to_string(static_cast<int>(panel_)) + std::to_string(static_cast<int>(list_.mode)) +
         std::to_string(mod_edit_ ? 1 + mod_sel_ : 0) + "/" + std::to_string(view_ == View::Step ? (gen_page_ ? 1000 + gen_page_n_ : step_vals_ ? 3000 : step_note_ ? 2000 + step_more_ : 0) + 10000 * (lock_step() + 1) : view_ == View::Mix ? mix_page_ : view_ == View::Sound ? arp_page_ : 0);
}

void App::handle(const Event& ev, int64_t now) {
  turned_ = false;
  if (phantom(ev, now)) return;
  if (stray(ev, now)) {
    ++moves_;  // so the log shows what the panel sent
    if (ev.type == Event::Type::ButtonDown) { held_[static_cast<size_t>(ev.button)] = false; taps_[static_cast<size_t>(ev.button)].down = false; }  // pressed again, so whatever held it before is over
    if (ev.type != Event::Type::ButtonUp) {  // said out loud, so that a press nobody made can be seen
      now_ = now;
      if (ev.type != Event::Type::Encoder || now < quiet_at_ || now - pad_at_ < 250) say("IGNORED " + (ev.type == Event::Type::Encoder ? std::string("THE ENCODER") : std::string(surface::info(ev.button).name)) + (now < quiet_at_ ? " · A KNOB WAS TURNING" : " · A PAD WAS HELD"), 1200);
    }
    if (trace_) std::fprintf(stderr, "magpie: left alone, %d ms after a knob turned: %s\n", static_cast<int>(now - turned_at_), ev.type == Event::Type::Encoder ? "ENCODER" : std::string(surface::info(ev.button).name).c_str());
    return;
  }
  now_ = now;
  using T = Event::Type;
  input_at_ = now;
  if (ev.type != T::ButtonUp && ev.type != T::PadUp) changed_ = true;
  if (ev.type == T::PadDown || ev.type == T::Absolute) touched_ = true;  // something worth keeping when MAGPIE closes
  const View was = view_;
  const auto was_list = list_.mode;
  const int was_track = t_, was_page = shown_page();
  if (ev.type != T::ButtonUp && ev.type != T::PadUp && (ev.type != T::Absolute || turned_)) {  // used together with something: letting go does nothing more
    if (fx_down_ && !(ev.type == T::ButtonDown && ev.button == Button::KnobFx)) fx_used_ = true;
    if (held_[static_cast<size_t>(Button::PadBank)] && !(ev.type == T::ButtonDown && (ev.button == Button::PadBank || ev.button == Button::Shift))) bank_used_ = true;
  }
  if (!deferred(ev, now)) switch (ev.type) {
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
  const int is_page = shown_page();
  const bool moved = view_ != was || list_.mode != was_list || t_ != was_track || is_page != was_page;
  if (moved) ++moves_;
  if (trace_ && moved) {
    static constexpr const char* kViews[] = {"SOUND", "EFFECTS", "PERFORM", "SCENES", "STEPS", "MIX", "RECORD", "PROJECT", "BROWSE"};
    std::string by = ev.type == T::PadDown || ev.type == T::PadUp ? "pad " + std::to_string(ev.pad) : ev.type == T::ButtonDown || ev.type == T::ButtonUp ? std::string(surface::info(ev.button).name) : ev.type == T::Encoder ? "ENCODER" : "a knob";
    if (ev.type == T::PadUp || ev.type == T::ButtonUp) by += " let go";
    for (const auto& b : surface::buttons()) if (held_[static_cast<size_t>(b.id)] && b.id != ev.button) by += " with " + std::string(b.name);
    std::fprintf(stderr, "magpie: %s track %d page %d%s -> %s track %d page %d%s, by %s\n", kViews[static_cast<int>(was)], was_track + 1, was_page + 1, was_list != ListState::Mode::None ? " list" : "", kViews[static_cast<int>(view_)], t_ + 1,
                 is_page + 1, list_.mode != ListState::Mode::None ? " list" : "", by.c_str());
  }
  tick(now);
}

void App::tick(int64_t now) {
  now_ = now;
  if (overlay_until_ && now >= overlay_until_) { overlay_.clear(); overlay_until_ = 0; }
  const bool quit_combo = held_[static_cast<size_t>(Button::Shift)] && held_[static_cast<size_t>(Button::Stop)];
  if (quit_combo) {
    if (quit_since_ < 0) { quit_since_ = now; say("KEEP HOLDING FOR AKAI'S OS · THIS IS KEPT AS LAST-SESSION", 1500); }
    if (now - quit_since_ >= kQuitHoldMs) quit_ = true;
  } else quit_since_ = -1;
  {
    std::array<dsp::SamplePtr, 32> old;  // freed here, not while the audio thread waits
    {
      auto g = e_.lock();
      old = e_.sweep();
      if (e_.main_full()) {  // eight minutes: as long as it gets, and it's saved while the song plays on
        main_stop_ = -1;
        finish_main_record(g);
        say("8 MINUTES IS THE MOST · " + overlay_ + " · MENU, EXPORT THE SONG HAS NO LIMIT", 4000);
      } else if (e_.main_recording() && !e_.playing()) {  // a recording ends two seconds after the music, so echoes finish
        if (main_stop_ < 0) main_stop_ = now;
        if (now - main_stop_ > 2000) { main_stop_ = -1; finish_main_record(g); }
      } else main_stop_ = -1;
    }
  }
  if (view_ == View::Step && e_.seq_rec && any_note_held() && write_press_.size() < 4000) write_press_.push_back(*std::max_element(press_now_.begin(), press_now_.end()));
  if (heard_note_ != -9999 && heard_next_ && now >= heard_next_ && now < heard_until_) {  // an engine with pieces: a few of them, one after another
    auto g = e_.lock(); e_.note_off(heard_track_, heard_note_); heard_note_ += heard_by_; e_.note_on(heard_track_, heard_note_, 0.75f); heard_next_ += heard_every_;
  }
  if (heard_note_ != -9999 && now >= heard_until_) { auto g = e_.lock(); e_.note_off(heard_track_, heard_note_); heard_note_ = -9999; }
  if (view_ == View::Step && held_step_ >= 0 && hearing_.empty() && now - held_at_ >= 250) {
    auto g = e_.lock();
    if (!e_.playing() && step_sequenced() && !gen_page_ && e_.track(t_).pattern.rows[static_cast<size_t>(step_row())][static_cast<size_t>(held_step_)].on) hear_step(true);
  }
  draw_wave();
  run_pads();
  {
    auto g = e_.lock();
    e_.focus = t_;
    watch_capture();
    follow_steps();
    midi_.focus = t_; midi_.macro = macro_sel_; midi_.chop = chop_; midi_.chop_n = chop_n_;
    if (midi_.last_learned != learned_shown_) {
      learned_shown_ = midi_.last_learned;
      if (!learned_shown_.empty()) { say("LEARNED " + learned_shown_, 1800); if (list_.mode == ListState::Mode::Settings) refresh_settings(); }
      save_settings();
    }
  }
  housekeeping();
  bring_samples();
  bounce_tick();
  export_tick();
  autosave_tick();
  measure_next();
  compare_next();
  speak_next();
  update_lights();
}

// What the audio thread leaves for this one, so it never copies audio or makes a device itself.
void App::housekeeping() {
  dsp::SampleSource* rec;
  { auto g = e_.lock(); rec = e_.to_settle(); }
  if (rec) {  // a finished recording becomes a sample scenes can hold. Only this thread starts recordings or
    auto s = rec->sample();  // deletes devices, so its buffer stays put while it's copied without the lock
    std::pair<dsp::AudioBuf, dsp::AudioBuf> old;
    auto g = e_.lock();
    if (rec->can_settle()) old = rec->settle(std::move(s));
    g.unlock();
  }
  int t = 0;
  std::string id;
  bool stale;
  { auto g = e_.lock(); stale = e_.stale_spare(&t, &id); }
  if (stale) {  // an effect a scene put away with its echo still inside: a clean one takes its place
    auto fresh = dsp::make_device(id);
    { auto g = e_.lock(); fresh = e_.freshen(t, std::move(fresh)); }
  }
  auto g = e_.lock();
  if (main_was_ && list_.mode != ListState::Mode::Main) end_main(true);
  if (pads_was_ && list_.mode != ListState::Mode::Pads) end_pads(true);
  if (preset_was_ && list_.mode != ListState::Mode::Presets) keep_preset();  // the list was left some other way: what's playing stays
  const bool open = e_.track(t_).open;
  if (take_open_ && !open) say_take(t_);
  take_open_ = open;
}

void App::say_take(int t) {  // engine lock held
  const auto& pat = e_.track(t).pattern;
  const int bars = static_cast<int>(std::lround(pat.length * pat.step_beats() / 4));
  say("TAKE · " + std::to_string(bars) + (bars == 1 ? " BAR" : " BARS") + (e_.playing() ? ", GOING ROUND" : "") + " · SHIFT + − UNDOES", 1800);
}

void App::set_view(View v) {
  if (v == view_ && v != View::Sound) v = View::Sound;  // the lit button again comes home
  if (held_step_ >= 0) { auto g = e_.lock(); let_go_of_step(); }
  if (view_ != View::Project && view_ != View::Browser) prev_view_ = view_;
  view_ = v;
  mix_page_ = 0;  // MIX opens on the tracks
  list_ = ListState{};
  slot_held_ = mod_held_ = -1;
  mod_edit_ = mod_steps_ = false;  // KNOB FX always opens on the chain, never on a modulator I had open last time
  if (map_latch_) map_latch_ = b2_held_ = false;
  fx_add_ = false;
  if (v != View::Perform) flex_page_ = false;
  if (v != View::Scene) chain_ = false;  // coming back is coming back to the scenes
  if (v != View::Sound) panel_ = Panel::None;  // coming back to SOUND is coming back to the sound: 16 LEVELS and CHOP stay lit, and their button shows their page
  if (v != View::Step) step_edit_ = false;
  b2_held_ = false;
  if (v == View::Sound) pos_ = 0;
  if (v == View::Effects) { auto g = e_.lock(); if (pos_ == 0) land_on_effects(); }
  for (auto& k : knob_) k = Pickup{};  // new targets: the knobs catch again
}

// EFFECTS shows the first one, or where one can be added when there are none.
void App::land_on_effects() {  // engine lock held
  pos_ = e_.track(t_).lane.size() > 1 ? 1 : 0;
  fx_add_ = e_.fx_count(t_) == 0;
  if (fx_add_) pos_ = static_cast<int>(e_.track(t_).lane.size()) - 1;
}

// A new sound is what I'm about to work on, whatever screen I started it from.
void App::sound_first() {  // engine lock held
  view_ = View::Sound;
  panel_ = Panel::None;
  pos_ = 0;
  step_edit_ = gen_page_ = mod_edit_ = mod_steps_ = fx_add_ = false;
  for (auto& k : knob_) k = Pickup{};
}

// PAD BANK onto an empty track: there are no steps, effects or levels to see yet, so its sound comes first.
// RECORD and the list of samples stay, because an empty track is what they fill.
void App::bank_to_sound() {
  const auto* s = e_.track(t_).source();
  if (!s || s->id() != "empty" || view_ == View::Sound || view_ == View::Record || view_ == View::Browser || view_ == View::Project) return;
  set_view(View::Sound);
  say("TRACK " + std::to_string(t_ + 1) + " IS EMPTY · PICK A SOUND", 1600);
}

void App::set_track(int t) {
  const int was = t_;
  if (held_step_ >= 0) { auto g0 = e_.lock(); let_go_of_step(); }
  if ((((t % engine::kTracks) + engine::kTracks) % engine::kTracks) != was) {  // notes still held end on the track they were played on
    auto g0 = e_.lock();
    for (int& n : held_notes_) if (n != -9999) { e_.note_off(was, n); e_.record_release(was, n); n = -9999; }
  }
  { auto g0 = e_.lock(); if (preset_was_) keep_preset(); }
  take_open_ = false;
  t_ = ((t % engine::kTracks) + engine::kTracks) % engine::kTracks;
  if (t_ != was) { step_sel_ = step_page_ = 0; write_len_ = 1; }  // another pattern: from its first step, not from where I was in the last one
  if (t_ != was) { last_key_note_ = engine::kNoNote; last_key_text_.clear(); }  // a note played on another track means nothing here
  fx_add_ = false;
  slot_held_ = -1;
  auto g = e_.lock();
  pos_ = 0;
  if (view_ == View::Effects) land_on_effects();
  const auto was_list = list_;
  list_ = ListState{};
  mod_steps_ = false;
  for (auto& k : knob_) k = Pickup{};
  auto* s = e_.track(t_).source();
  if (auto* st = dynamic_cast<dsp::Strike*>(s)) strike_row_ = st->selected();
  if (view_ == View::Browser) {  // the same files, for this track now
    if (load_to_ != 1 && load_to_ != 2) load_to_ = load_first();
    open_list(ListState::Mode::Browser);
    list_.index = std::min(was_list.index, std::max(0, static_cast<int>(list_.items.size()) - 1));
  } else if (view_ == View::Project) list_ = was_list;  // a project is all four tracks
  say("TRACK " + std::to_string(t_ + 1) + " · " + (s ? s->spec().name : ""), 900);
}

/* ---------------------------------------------------------------- where a sample goes */

std::vector<int> App::load_places() const {  // engine lock held
  std::vector<int> out;
  const auto& tr = e_.track(t_);
  const auto* s = tr.source();
  if (s && (s->uses_sample() || s->id() == "empty")) out.push_back(0);
  for (size_t p = 0; p < tr.lane.size(); ++p) {
    if (const auto* st = dynamic_cast<const dsp::Strike*>(tr.lane[p].get())) { out.push_back(kSlot + static_cast<int>(p) * 1000 + st->selected()); continue; }  // the pads pick which drum
    for (int k = 0; k < tr.lane[p]->slots(); ++k) out.push_back(kSlot + static_cast<int>(p) * 1000 + k);
  }
  out.push_back(1);
  out.push_back(2);
  if (tr.second() && tr.second()->uses_sample()) out.push_back(3);
  return out;
}

std::string App::load_name(int place) const {  // engine lock held
  if (place < kSlot) { static constexpr const char* kTo[] = {"ENGINE", "TAPE", "DISC", "2ND"}; return kTo[std::clamp(place, 0, 3)]; }
  const auto& tr = e_.track(t_);
  const auto p = static_cast<size_t>((place - kSlot) / 1000);
  const int k = (place - kSlot) % 1000;
  return p < tr.lane.size() && k < tr.lane[p]->slots() ? tr.lane[p]->slot_name(k) : "—";
}

bool App::fresh_slot(int place) const {
  const auto& tr = e_.track(t_);
  const auto p = static_cast<size_t>((place - kSlot) / 1000), k = static_cast<size_t>((place - kSlot) % 1000);
  if (p >= tr.lane.size()) return false;
  const auto b = tr.lane[p]->bundle();
  return !b || k >= b->size() || !(*b)[k] || (*b)[k]->path == "(init)";
}

int App::load_first() const {  // engine lock held
  const auto places = load_places();
  if (const auto* st = dynamic_cast<const dsp::Strike*>(e_.track(t_).source()); st && (view_ != View::Effects || pos_ == 0)) return kSlot + st->selected();  // the drum last played
  const int here = kSlot + (view_ == View::Sound ? 0 : pos_) * 1000;
  for (int p : places) if (p >= here && p < here + 1000 && fresh_slot(p)) return p;
  for (int p : places) if (p >= here && p < here + 1000) return p;
  for (int p : places) if (p >= kSlot && fresh_slot(p)) return p;
  return places.front();
}

/* ---------------------------------------------------------------- buttons */

void App::button(Button b, bool down, int64_t now) {
  const auto bi = static_cast<size_t>(b);
  held_[bi] = down;
  const bool sh = shift();
  if (b == Button::Shift) { shift_turned_ = false; for (auto& k : knob_) k = Pickup{}; return; }  // SHIFT changes what K1-K3 reach
  if (b == Button::Erase && !down) { erase_ = false; return; }
  if (!down) {
    if (b == Button::NoteRepeat && repeat_was_off_ && now - repeat_down_ > 500) {  // held: the arp lasts as long as the hold
      auto g = e_.lock();
      auto& a = e_.track(t_).arp;
      a.on = false; a.clear();
      for (int p = 0; p < 16; ++p) if (held_notes_[static_cast<size_t>(p)] != -9999) e_.note_off(t_, held_notes_[static_cast<size_t>(p)]);
      if (panel_ == Panel::Arp) panel_ = Panel::None;
    }
    if (b == Button::NoteRepeat) repeat_was_off_ = false;
    if (b == Button::EncoderPush && push_held_) {  // EFFECTS and STEPS act on release: a turn while held moved or locked
      push_held_ = false;
      if (view_ == View::Step && list_.mode == ListState::Mode::None && !help_) {
        step_pad(1, false, true);
        return;
      }
      if (view_ == View::Effects && list_.mode == ListState::Mode::None && !push_used_ && !help_ && whole(push_at_, now)) {
        auto g = e_.lock();
        if (erase_) { erase_lane(pos_); return; }
        if (fx_add_) { add_at_ = static_cast<int>(e_.track(t_).lane.size()); open_list(ListState::Mode::Add); return; }
        auto& tr = e_.track(t_);
        (void)tr;
        open_slot_list();
      }
      return;
    }
    if (b == Button::PadBank && !bank_used_ && !help_ && whole(bank_at_, now)) {
      if (erase_ && view_ != View::Scene) { clear_track(); return; }
      if (view_ == View::Scene) { scene_bank_ = (scene_bank_ + (sh ? 7 : 1)) % 8; say(std::string("SCENE BANK ") + "ABCDEFGH"[scene_bank_]); }
      else {
        set_track(t_ + (sh ? -1 : 1));
        bank_to_sound();
      }
      return;
    }
    if (b == Button::KnobFx && fx_down_) {  // the lit button again comes home, unless it was held to pick a slot
      fx_down_ = false;
      if (!fx_used_ && view_ == View::Effects) set_view(View::Effects);
      return;
    }
    if (b == Button::B2 && map_latch_) return;
    if (b == Button::B2 && b2_held_ && !b2_used_ && !whole(b2_down_, now)) { b2_held_ = false; return; }
    if (b == Button::B2 && b2_held_ && view_ == View::Mix) {  // MIX: solo, unless it was held to map a modulator
      b2_held_ = false;
      for (auto& k : knob_) k = Pickup{};
      if (!b2_used_ && now - b2_down_ < 600) b_button(1);
      return;
    }
    if (b == Button::B2 && b2_held_) {  // EFFECTS: B2 shows the modulators, unless it was held to map one
      b2_held_ = false;
      if (b2_used_) { mod_held_ = -1; for (auto& k : knob_) k = Pickup{}; return; }
      mod_edit_ = !mod_edit_; mod_steps_ = false;
      for (auto& k : knob_) k = Pickup{};
      static constexpr const char* kSym[] = {"△", "□", "⬡", "○", "LEAN"};
      say(mod_edit_ ? std::string("MODULATOR ") + kSym[mod_sel_] + " · ENCODER PICKS · HOLD B2, TURN A KNOB TO MAP" : "THE CHAIN", 1200);
      return;
    }
    if (b == Button::B2 && view_ == View::Perform && temp_held_) {  // TEMP toggles when you let go, so the hold can set the fade
      temp_held_ = false;
      if (!whole(temp_down_, now)) return;
      if (temp_fade_edited_) return;
      auto g = e_.lock();
      temp_ = !temp_;
      if (temp_) { e_.store_temp(); say("TEMP ON · CHANGES ARE TEMPORARY"); }
      else { e_.recall_temp(); say(e_.temp_fading() ? std::string("TEMP OFF · FADING ") + engine::kTempFadeNames[e_.temp_fade] : "TEMP OFF · REVERTED"); }
    }
    return;
  }
  if (help_ && !(b == Button::EncoderPush && sh)) { explain(std::string(surface::info(b).name), std::string(surface::info(b).name)); return; }
  switch (b) {
    case Button::Sample:
      if (erase_) { clear_track(); break; }
      if (sh) { toggle_settings(Page::Input); break; }  // INPUT CONFIG, as on stock; the engine is B3 or a push
      if (view_ == View::Sound) { panel_ = Panel::None; list_ = ListState{}; { auto g = e_.lock(); page_.erase(page_key(dev())); } for (auto& k : knob_) k = Pickup{}; break; }  // home: back to the sound's first page
      set_view(View::Sound);
      break;
    case Button::Seq:
      if (erase_) { clear_steps(); break; }
      if (sh) { open_steps(!(view_ == View::Step && step_edit_)); break; }  // STEP EDIT: one step in detail; again, back to the grid
      if (view_ == View::Step && (step_edit_ || gen_page_)) { gen_page_ = false; open_steps(false); break; }
      if (view_ == View::Step) { set_view(View::Scene); break; }  // SEQ goes back and forth: STEPS, SCENES, STEPS. SAMPLE is home
      open_steps(false);
      break;
    case Button::PadFx:
      if (sh) {  // FLEX BEAT: repeats, reverse, half speed and stops on the main output
        if (view_ != View::Perform) set_view(View::Perform);
        flex_page_ = !flex_page_;
        if (!flex_page_) { auto g = e_.lock(); e_.flex(engine::Engine::kFlexOff); }
        say(flex_page_ ? "FLEX BEAT · HOLD PADS 1-8 · OR PUSH" : "MACROS", 1200);
        break;
      }
      if (view_ == View::Perform && flex_page_) { flex_page_ = false; auto g = e_.lock(); e_.flex(engine::Engine::kFlexOff); say("MACROS", 700); break; }
      set_view(View::Perform);
      break;
    case Button::KnobFx:
      if (erase_) { clear_effects(); break; }
      if (sh) {  // FX SELECT: what goes in the selected slot
        if (view_ != View::Effects) set_view(View::Effects);
        auto g = e_.lock();
        auto& tr = e_.track(t_);
        mod_edit_ = false;
        (void)tr;
        open_slot_list();
        break;
      }
      fx_used_ = view_ != View::Effects;  // just opened it: letting go stays
      fx_down_ = true; fx_at_ = now - 12;
      if (view_ != View::Effects) set_view(View::Effects);
      break;
    case Button::Mute:
      if (erase_) { clear_mix(); break; }
      if (sh) { auto g = e_.lock(); for (int t = 0; t < engine::kTracks; ++t) { e_.track(t).mix.mute = false; e_.track(t).mix.solo = false; } say("UNMUTE ALL"); break; }
      set_view(View::Mix); break;
    case Button::Levels16:
      if (sh) {  // TYPE, as on stock: the pads play a scale, one note at 16 velocities, or 16 tunings of it
        static constexpr const char* kTypes[] = {"SCALE", "VELOCITY", "TUNE"};
        levels_type_ = (levels_type_ + 1) % 3;
        if (!levels_) toggle_panel(Panel::Levels);
        if (levels_) say(std::string("16 LEVELS · ") + kTypes[levels_type_] + (levels_type_ == 0 ? "" : " · OF THE LAST NOTE PLAYED"), 1400);
        break;
      }
      toggle_panel(Panel::Levels);
      break;
    case Button::Chop:
      if (sh) { chop_gate_ = !chop_gate_; say(chop_gate_ ? "CHOP NOTE ON · SLICES PLAY WHILE HELD" : "CHOP NOTE ON · SLICES PLAY TO THE END"); break; }
      toggle_panel(Panel::Chop);
      break;
    case Button::NoteRepeat: {  // the focused track's arp; hold it to play it only while held. SHIFT = TRIPLET
      auto g = e_.lock();
      auto& tr = e_.track(t_);
      if (!engine::Engine::sequenced(tr.source())) { say(tr.source() && tr.source()->id() == "empty" ? "ARP: PICK A SOUND FIRST" : "ARP: NOT ON STREAM OR LOOPER"); break; }
      auto& a = tr.arp;
      if (sh) {
        static constexpr int kSwap[engine::kArpRateCount] = {1, 0, 1, 4, 3, 6, 5, 7, 8};  // straight <-> triplet
        a.rate = kSwap[a.rate];
        say(std::string("ARP RATE ") + engine::kArpRates[a.rate]);
        break;
      }
      if (!a.on) {
        a.on = true;
        if (!a.chosen) a.mode = tr.source()->id() == "strike" ? 8 : 0;  // drums repeat together; notes go one after another. One held note repeats either way
        for (int p = 0; p < 16; ++p) if (held_notes_[static_cast<size_t>(p)] != -9999) a.hold(held_notes_[static_cast<size_t>(p)], held_vel_[static_cast<size_t>(p)]);
        repeat_down_ = now; repeat_was_off_ = true;
        if (view_ == View::Sound) { panel_ = Panel::Arp; panel_page_ = 0; for (auto& k : knob_) k = Pickup{}; }
        say(std::string("ARP ON · ") + engine::kArpModes[a.mode] + " " + engine::kArpRates[a.rate], 900);
      } else if (view_ == View::Sound && panel_ != Panel::Arp) {
        panel_ = Panel::Arp; for (auto& k : knob_) k = Pickup{};  // on already: show its settings
      } else {
        a.on = false; a.clear();
        for (int p = 0; p < 16; ++p) if (held_notes_[static_cast<size_t>(p)] != -9999) e_.note_off(t_, held_notes_[static_cast<size_t>(p)]);
        if (panel_ == Panel::Arp) panel_ = Panel::None;
        say("ARP OFF", 700);
      }
      break;
    }
    case Button::PadBank:
      bank_at_ = now; bank_doubt_ = now - shook_at_ < 100;
      bank_used_ = false;  // acts when let go, unless a pad or the ENCODER picked one meanwhile
      break;
    case Button::Erase:
      if (sh) { copy_paste(); break; }
      erase_ = true;
      overlay_.clear();  // what it can clear is what I need to read now
      break;
    case Button::Loop: {
      auto g = e_.lock();
      if (erase_) { const int n = e_.capture_count(); e_.capture_forget(); say(n ? "FORGOT WHAT YOU PLAYED: " + std::to_string(n) + (n == 1 ? " NOTE" : " NOTES") : "NOTHING CAPTURED TO FORGET", 1200); break; }
      auto* s = e_.track(t_).source();
      if (!s) break;
      if (sh) { s->action(2, true, 0); say("REVERSE"); break; }
      int li = params::param_index(s->spec(), "LOOP");
      if (li >= 0) { s->set(li, s->get(li) > 0.5f ? 0.0f : 1.0f); say(s->get(li) > 0.5f ? "LOOP ON" : "LOOP OFF"); }
      else {  // engines with no loop of their own: once shows the tape, again presses and goes back to SOUND to play over it
        g.unlock();
        if (view_ == View::Record) press_tape(true);
        else { set_view(View::Record); say("LOOP AGAIN PRESSES THIS TRACK ONTO ITS TAPE", 1800); }
      }
      break;
    }
    case Button::SampleSelect: {
      if (sh) {  // SAVE SAMPLE: the focused engine's buffer to the card
        auto g = e_.lock();
        auto* s = e_.track(t_).source();
        auto smp = s ? s->sample() : nullptr;
        if (!smp) { say("NO SAMPLE ON THIS TRACK"); break; }
        std::string err, path = files::samples_dir() + "/" + files::free_name(files::samples_dir(), "TRACK" + std::to_string(t_ + 1) + "-", ".wav");
        say(files::save_wav(path, smp->l, smp->r, &err) ? "SAVED " + path.substr(path.rfind('/') + 1) : "SAVE FAILED: " + err, 2500);
        break;
      }
      bool second_first;  // from the 2ND page, or its slot, the file is for the second sound
      { auto g = e_.lock(); second_first = (view_ == View::Sound || view_ == View::Effects) && (pos_ == 1 || on_second(dev())); }
      set_view(View::Browser);
      if (view_ == View::Browser) {  // pressed again from here, it went home
        auto g = e_.lock();
        auto* s = e_.track(t_).source();
        const auto* two = e_.track(t_).second();
        if (second_first) pos_ = 1;
        load_to_ = two && two->uses_sample() && second_first ? 3 : load_first(); (void)s;  // an engine that takes no samples: the tape does. An empty track gets a SAMPLER
        open_list(ListState::Mode::Browser);
      }
      break;
    }
    case Button::TapTempo: {
      if (sh) { toggle_settings(Page::Metronome); break; }
      auto g = e_.lock();
      const float was = e_.bpm();
      e_.tap_tempo(now);
      say(e_.bpm() == was ? "TAP AGAIN IN TIME · OR HOLD IT AND TURN THE ENCODER" : "TEMPO " + std::to_string(static_cast<int>(e_.bpm() + 0.5f)), 1200);
      break;
    }
    case Button::B1: b_button(0); break;
    case Button::B2:
      if (map_latch_) {  // MAP was left on: this ends it
        map_latch_ = b2_held_ = false; mod_held_ = -1;
        for (auto& k : knob_) k = Pickup{};
        say("MAP OFF", 700);
        break;
      }
      if (sh && (view_ == View::Effects || view_ == View::Mix || (view_ == View::Sound && panel_ == Panel::None && step_sequenced_or_loop())) && list_.mode == ListState::Mode::None) {  // SHIFT + B2: as if B2 were held, with both hands free
        map_latch_ = b2_held_ = b2_used_ = true;
        say("MAP STAYS ON · TURN KNOBS · B2 ENDS IT", 1500);
        break;
      }
      if ((view_ == View::Effects || view_ == View::Mix) && list_.mode == ListState::Mode::None && !help_) { b2_held_ = true; b2_used_ = false; b2_down_ = now; break; }  // acts on release
      b_button(1);
      break;
    case Button::B3: b_button(2); break;
    case Button::EncoderPush:
      if (!sh && list_.mode == ListState::Mode::None && (view_ == View::Effects || view_ == View::Step)) {  // act on release
        push_held_ = true; push_at_ = now; push_used_ = false;
        if (view_ == View::Step) {
          { auto g = e_.lock(); step_page_ = step_sel_ / engine::kPageSteps; }
          step_pad(step_sel_ % engine::kPageSteps + 1, true, true);
        }
        break;
      }
      encoder_push();
      break;
    case Button::Minus: if (sh) undo(false); else minus_plus(-1); break;
    case Button::Plus: if (sh) undo(true); else minus_plus(1); break;
    case Button::SampleRecord: {
      if (erase_) { clear_tape_here(); break; }
      auto g = e_.lock();
      auto* s = e_.track(t_).source();
      if (s && s->recording()) { looper_or_stream_rec(s, g); break; }  // a take running on this track: stop it
      g.unlock();
      if (sh) { recall_take(); break; }  // RECALL: the last 25 seconds of input
      set_view(View::Record);
      break;
    }
    case Button::SeqRecord: {
      auto g = e_.lock();
      if (!sh) {  // the sequencer's record: pads write notes, knobs write locks, while playing
        e_.seq_rec = !e_.seq_rec;
        rec_last_ = -1;
        if (!e_.seq_rec) for (int t = 0; t < engine::kTracks; ++t) e_.end_take(t);
        if (!e_.seq_rec && take_open_) { take_open_ = false; say_take(t_); break; }
        if (writing() && !e_.playing()) { for (auto& k : knob_) k = Pickup{}; say("PLAY A NOTE OR A CHORD: IT GOES IN STEP " + std::to_string(step_sel_ + 1) + ", THEN ON TO THE NEXT", 2400); break; }
        if (e_.seq_rec && e_.runs_on(t_)) { say(e_.playing() ? "REC · RUNS ON UNTIL YOU PRESS REC AGAIN" : "REC ARMED · PRESS PLAY · RUNS ON UNTIL REC AGAIN", 1800); break; }
        const auto& pat = e_.track(t_).pattern;
        const double bars = pat.length * pat.step_beats() / 4.0;
        char len[24];
        std::snprintf(len, sizeof len, std::fabs(bars - std::round(bars)) < 0.01 ? "%.0f" : "%.2f", bars);  // notes past the end wrap round, so say where it is
        say(e_.seq_rec ? std::string(e_.playing() ? "REC · " : "REC ARMED · PRESS PLAY · ") + len + (bars == 1 ? " BAR" : " BARS") + (e_.playing() ? " · PLAY PADS, TURN KNOBS" : "") : "REC OFF", 1400);
        break;
      }
      if (e_.main_recording()) { finish_main_record(g); break; }
      if (e_.main_armed) { cancel_song_record(g); break; }
      start_song_record();
      if (e_.playing()) say(stems_on_ ? "RECORDING MAIN OUT AND STEMS" : "RECORDING MAIN OUT");
      else { e_.stop_main_hold(); say(std::string("MAIN OUT") + (stems_on_ ? " AND STEMS" : "") + " ARMED · PLAY STARTS IT, STOP SAVES IT", 1800); }  // no silence at the front
      break;
    }
    case Button::Play: {
      step_touch_at_ = -100000;  // STEPS follow from the start
      auto g = e_.lock();
      if (sh) { e_.resume(); say("CONTINUE", 700); break; }  // CONTINUE: from where it stopped
      if (e_.playing()) break;
      e_.play(count_in_ && e_.seq_rec ? 4 : 0);  // COUNT-IN counts a bar in before recording
      if (e_.count_in_left() > 0) say("COUNT-IN", 900);
      break;
    }
    case Button::Stop:
      if (!sh) { auto g = e_.lock(); if (!e_.playing()) say("ALL SOUND OFF", 700); e_.stop(); }  // stopped already: every note ends, here and on what we play
      break;
    default: break;
  }
}

// CHOP, 16 LEVELS and NOTE REPEAT light up and change how the pads play on SOUND;
// while one's settings are open, K1-K3 reach them. Press it again to turn it off.
void App::toggle_panel(Panel p) {
  auto g = e_.lock();
  auto* s = e_.track(t_).source();
  bool& on = p == Panel::Chop ? chop_ : levels_;
  list_ = ListState{};
  if (p == Panel::Levels && !levels_ && (!s || s->id() == "empty")) { say("16 LEVELS: PICK A SOUND FIRST"); return; }
  if (p == Panel::Chop && !(s && (s->id() == "sampler" || s->id() == "stretch")) && !chop_) { say(s && s->slices() ? (s->id() == "slicer" || s->id() == "crumbs" ? "IT'S CUT ALREADY: SLICES AND SENSE SAY HOW" : "IT'S CUT ALREADY") : "CHOP: SAMPLER AND STRETCH", 1600); return; }
  if (view_ != View::Sound) { g.unlock(); set_view(View::Sound); g.lock(); }
  if (on && panel_ != p) { panel_ = p; for (auto& k : knob_) k = Pickup{}; return; }  // on already: show its settings
  on = !on;
  panel_ = on ? p : Panel::None;
  panel_page_ = 0;
  for (auto& k : knob_) k = Pickup{};
  if (p == Panel::Chop) say(on ? std::to_string(chop_n_) + " SLICES ON THE PADS" : "CHOP OFF", 900);
  else if (!on) { end_loop_levels(); say("16 LEVELS OFF", 900); }
  else say(s && (s->id() == "looper" || s->id() == "stream") ? "16 LEVELS · THE PADS PLAY THE LOOP AT 16 PITCHES" : "16 LEVELS · THE PADS PLAY A SCALE", 900);
}

void App::b_button(int i) {
  auto g = e_.lock();
  if (list_.mode == ListState::Mode::Settings) {
    if (i == 0) { list_ = ListState{}; midi_.cancel_learn(); return; }
    settings_step(i == 1 ? -1 : 1);
    return;
  }
  if (list_.mode == ListState::Mode::Name) {
    if (i == 1) { name_delete(); return; }
    if (i == 2) { g.unlock(); name_done(); return; }
    list_ = ListState{};
    if (name_.what == Naming::What::SaveProject || name_.what == Naming::What::RenameProject) { view_ = View::Project; open_list(ListState::Mode::Project); }
    return;
  }
  if (list_.mode != ListState::Mode::None) {
    if (list_.mode == ListState::Mode::Pads && i == 0) { list_ = ListState{}; end_pads(false); say(std::string(engine::kPadSets[e_.pad_set()].name) + " IS BACK", 900); return; }
    if (i == 1 && (list_.mode == ListState::Mode::Project || list_.mode == ListState::Mode::Presets || list_.mode == ListState::Mode::Main)) { rename_selected(); return; }
    if (i == 0 && list_.mode == ListState::Mode::Main) end_main(false);
    if (i == 0 && list_.mode == ListState::Mode::Recover) say("IT'S IN PROJECT, AS RECOVERED", 2000);
    if (i == 0 && list_.mode == ListState::Mode::Presets && preset_was_) {  // back to the sound I had
      e_.restore(*preset_was_);
      e_.track(t_).mix.send = preset_sends_;
      preset_was_.reset();
      if (chain_locks_) { e_.track(t_).pattern.locks = chain_locks_->locks; chain_locks_.reset(); land_on_effects(); say("YOUR EFFECTS ARE BACK", 900); }
      else say("YOUR SOUND IS BACK", 900);
    }
    if (i == 0) { list_ = ListState{}; if (view_ == View::Browser || view_ == View::Project) view_ = prev_view_; }
    if (i == 1 && list_.mode == ListState::Mode::Browser) {
      const auto places = load_places();
      const auto now = std::find(places.begin(), places.end(), load_to_);
      load_to_ = now == places.end() || now + 1 == places.end() ? places.front() : *(now + 1);
      static constexpr const char* kSays[] = {"INTO THE ENGINE", "ONTO THE TAPE, FITTED TO WHOLE BARS", "DISC: PLAYED FROM THE CARD (STREAM)", "THE SECOND SOUND: COMES IN WHEN HELD"};
      say(load_to_ >= kSlot ? "INTO " + load_name(load_to_) + " · ONE OF " + std::string(e_.track(t_).lane[static_cast<size_t>((load_to_ - kSlot) / 1000)]->spec().name) + (e_.track(t_).lane[static_cast<size_t>((load_to_ - kSlot) / 1000)]->id() == "strike" ? "'S DRUMS" : "'S SAMPLES") : kSays[load_to_], 1200);
    }
    if (i == 2) { g.unlock(); list_select(); }
    return;
  }
  auto turn_page = [&](int dir) {
    auto* d = dev();
    const int n = dev_pages(d);
    if (n <= 1) return;
    page_[page_key(d)] = ((page(d) + dir) % n + n) % n;
    for (auto& k : knob_) k = Pickup{};
  };
  switch (view_) {
    case View::Sound: {
      auto& a = e_.track(t_).arp;
      if (panel_ == Panel::Arp) {
        if (i == 1) a.rate = std::max(0, a.rate - 1);
        if (i == 0) a.rate = std::min(engine::kArpRateCount - 1, a.rate + 1);
        if (i == 2) { static constexpr int kSwap[engine::kArpRateCount] = {1, 0, 1, 4, 3, 6, 5, 7, 8}; a.rate = kSwap[a.rate]; }
        say(std::string("ARP RATE ") + engine::kArpRates[a.rate], 700);
        break;
      }
      if (panel_ == Panel::Levels) {
        if (i < 2) { keys_oct_ = std::clamp(keys_oct_ + (i == 0 ? -1 : 1), -2, 4); say("OCTAVE " + std::string(keys_oct_ >= 0 ? "+" : "") + std::to_string(keys_oct_), 700); }
        else if (shift()) {  // the same key everywhere
          const auto* s = e_.track(t_).source();
          if (!s || s->id() == "strike" || s->counts_pieces() || !dsp::takes_scales(s->tuning())) { say("NO SCALE HERE TO SHARE"); break; }
          const int ri = params::param_index(s->spec(), "ROOT"), sc = e_.track(t_).scale_now();
          for (int k = 0; k < engine::kTracks; ++k) {
            e_.track(k).scale = sc;
            if (ri >= 0) e_.key_root = params::to_index(s->spec().params[ri], s->get(ri));  // and the next synth I pick
            auto* other = e_.track(k).source();
            const int to = other ? params::param_index(other->spec(), "ROOT") : -1;
            if (k != t_ && ri >= 0 && to >= 0) other->set(to, s->get(ri));
          }
          say(std::string(dsp::scale(sc).name) + (ri >= 0 ? " IN " + s->text(ri) : std::string()) + " ON EVERY TRACK", 1500);
        }
        else next_tuning();
        break;
      }
      if (panel_ == Panel::Chop) { static constexpr int kN[] = {4, 8, 16}; chop_n_ = kN[i]; say(std::to_string(chop_n_) + " SLICES", 700); break; }
      if (map_latch_) {  // MAP on: B2 ends it before this is reached
        if (i == 0) turn_page(1);
        if (i == 2) { g.unlock(); set_view(View::Effects); mod_edit_ = true; say("SET IT UP HERE · SAMPLE GOES BACK", 1400); }
        break;
      }
      if (i < 2) turn_page(i == 0 ? -1 : 1);
      else if (shift()) { pos_ = 0; open_presets(); }
      else { pos_ = 0; open_list(ListState::Mode::Source); }
      break;
    }
    case View::Effects: {
      auto& tr = e_.track(t_);
      if (mod_edit_) {
        auto& m = tr.mods[static_cast<size_t>(mod_sel_)];
        if (i == 0 && m.type == engine::Modulator::Seq && !erase_) { mod_steps_ = !mod_steps_; say(mod_steps_ ? "SEQ STEPS: HIT PADS 1-12 TO SET THEM" : "SEQ STEPS OFF"); }
        else if (i == 0) { for (auto& tg : m.targets) tg = engine::ModTarget{}; say("UNMAPPED"); }  // ERASE + B1 on a SEQ
        if (i == 2) { m.bipolar = !m.bipolar; say(m.bipolar ? "BIPOLAR" : "UNIPOLAR"); }
        break;
      }
      if (i == 0 && fx_add_) { open_chains(); break; }
      if (i == 0) { turn_page(1); break; }  // B1 PAGE (B2 is MODS, on release)
      if (fx_add_) { add_at_ = static_cast<int>(e_.track(t_).lane.size()); open_list(ListState::Mode::Add); break; }  // on + ADD, B3 adds
      if (shift()) { open_presets(); break; }
      if (pos_ == 0) { open_chains(); break; }
      const bool was = tr.bypass[static_cast<size_t>(pos_)];
      e_.toggle_bypass(t_, pos_);
      if (was == static_cast<bool>(tr.bypass[static_cast<size_t>(pos_)])) say("NOT ENOUGH DSP");
      else say(std::string(dev()->spec().name) + (was ? " IS ON" : " IS OFF"), 800);
      break;
    }
    case View::Perform:
      if (flex_page_) {  // FLEX BEAT: B1/B2 pick, B3 holds it on or lets go
        if (i < 2) { flex_sel_ = std::clamp(flex_sel_ + (i == 0 ? -1 : 1), 1, engine::Engine::kFlexCount - 1); say(std::string("FLEX ") + engine::kFlexNames[flex_sel_], 700); }
        else { const bool on = e_.flex_mode() != engine::Engine::kFlexOff; e_.flex(on ? engine::Engine::kFlexOff : flex_sel_); say(on ? "FLEX OFF" : std::string("FLEX ") + engine::kFlexNames[flex_sel_], 700); }
        break;
      }
      if (i == 0) { latch_ = !latch_; say(latch_ ? "LATCH: MACROS HOLD" : "LATCH OFF"); if (!latch_) for (auto& m : e_.macros()) m.value = 0; }
      if (i == 1) { temp_held_ = true; temp_fade_edited_ = false; temp_down_ = now_; }  // TEMP: toggles when you let go
      if (i == 2 && !shift()) { open_pads(); break; }
      if (i == 2) { for (auto& m : e_.macros()) m.value = 0; say("EVERY PAD IS OFF"); }
      break;
    case View::Scene:
      if (chain_) { song_button(i); break; }
      if (i == 0) { open_song(); break; }
      if (i == 1 && shift()) { sound_everywhere(); break; }
      if (i == 1) { e_.launch_quantize = (e_.launch_quantize + 1) % 3; say(std::string("LAUNCH ") + (e_.launch_quantize == 0 ? "1 BAR" : e_.launch_quantize == 1 ? "1 BEAT" : "NOW")); }
      if (i == 2) {
        std::vector<int> stored;
        for (int s = 0; s < engine::kScenes; ++s) if (e_.scene_stored(s) && s != e_.playing_scene()) stored.push_back(s);
        if (!stored.empty()) { int s = stored[static_cast<size_t>(now_ % static_cast<int64_t>(stored.size()))]; e_.cue_scene(s); say("RANDOM → " + std::to_string(s + 1)); }
      }
      break;
    case View::Mix: {  // pages like SOUND's: TRACKS, MAIN, EQ, OTT. B3 mutes the track (SHIFT: solo), or is the mix's PRESETS
      if (i < 2) { mix_page_ = (mix_page_ + (i ? 1 : 3)) % 4; for (auto& k : knob_) k = Pickup{}; break; }
      if (mix_page_ > 0) { open_main_presets(); break; }
      auto& mx = e_.track(t_).mix;
      if (!shift()) { mx.mute = !mx.mute; say("TRACK " + std::to_string(t_ + 1) + (mx.mute ? " MUTED" : " ON"), 700); }
      else { mx.solo = !mx.solo; say("TRACK " + std::to_string(t_ + 1) + (mx.solo ? " SOLO" : " SOLO OFF"), 700); }
      break;
    }
    case View::Record:
      if (i == 0) { auto& mx = e_.track(t_).mix; mx.monitor = !mx.monitor; say(std::string("MONITOR ") + (mx.monitor ? "ON" : "OFF")); }
      if (i == 1 && erase_) { if (e_.track(t_).tape.empty()) say("THE TAPE IS EMPTY"); else { e_.clear_tape(t_); say("TAPE WIPED · B2 BRINGS IT BACK", 1500); } break; }
      if (i == 1) { g.unlock(); lift_tape(); break; }
      if (i == 2) { const bool cut = shift(); g.unlock(); if (cut) tape_to_kit(); else press_tape(); break; }
      break;
    case View::Step: step_b(i); break;
    case View::Project: case View::Browser: break;
  }
}

void App::minus_plus(int dir) {
  auto g = e_.lock();
  if (list_.mode == ListState::Mode::Name) { name_move(dir); return; }
  if (list_.mode != ListState::Mode::None) { list_.index = std::clamp(list_.index + dir, 0, std::max(0, static_cast<int>(list_.items.size()) - 1)); hear_list(); return; }
  if (view_ == View::Step) { step_minus_plus(dir); return; }
  g.unlock();
  step_through(dir);
}

void App::encoder(int delta) {
  if (help_) { explain("ENCODER", "ENCODER"); return; }
  if (held_[static_cast<size_t>(Button::TapTempo)]) { auto g = e_.lock(); e_.set_bpm(e_.bpm() + static_cast<float>(delta) * (shift() ? 0.1f : 1.0f)); say("TEMPO " + std::to_string(static_cast<int>(e_.bpm() + 0.5f))); return; }
  auto g = e_.lock();
  if (list_.mode == ListState::Mode::Name) { name_turn(delta); return; }
  if (list_.mode != ListState::Mode::None) { list_.index = std::clamp(list_.index + delta, 0, std::max(0, static_cast<int>(list_.items.size()) - 1)); hear_list(); return; }
  if ((view_ == View::Effects || view_ == View::Mix || map_latch_) && b2_held_) {  // B2 held: which modulator the knobs will map
    b2_used_ = true;
    mod_sel_ = (mod_sel_ + (delta > 0 ? 1 : -1) + engine::kMods) % engine::kMods;
    mod_steps_ = false;
    static constexpr const char* kPick[] = {"△", "□", "⬡", "○", "LEAN · PRESSURE"};
    say(std::string("MAP ") + kPick[mod_sel_] + " · TURN A KNOB", 1200);
    return;
  }
  if (view_ == View::Effects && push_held_ && !mod_edit_) {  // push held and turned: move the selected effect
    push_used_ = true;
    if (pos_ == 0 || (pos_ == 1 && e_.track(t_).second())) { say("THE ENGINES STAY FIRST"); return; }
    const int dir = delta > 0 ? 1 : -1, to = pos_ + dir;
    if (to >= 1 && to < static_cast<int>(e_.track(t_).lane.size()) && e_.move(t_, pos_, dir)) { pos_ = to; say(std::string(dev()->spec().name) + " → " + std::to_string(pos_ + 1), 900); }
    return;
  }
  if (shift()) { say("SHIFT + K1-K3: THE BOTTOM ROW", 900); return; }  // SHIFT is held to reach the bottom row: brushing the ENCODER then must not take me anywhere
  if (bank_held(now_)) {  // PAD BANK held: the track, or in SCENES the bank
    const int dir = delta > 0 ? 1 : -1;
    bank_used_ = true;
    if (view_ == View::Scene) { scene_bank_ = (scene_bank_ + dir + 8) % 8; say(std::string("SCENE BANK ") + "ABCDEFGH"[scene_bank_]); return; }
    g.unlock();
    set_track(t_ + dir);
    return;
  }
  if (view_ == View::Perform && temp_held_) {  // TEMP held: how long TEMP off takes to glide back
    e_.temp_fade = std::clamp(e_.temp_fade + delta, 0, engine::kTempFadeCount - 1);
    temp_fade_edited_ = true;
    say(std::string("TEMP FADE ") + engine::kTempFadeNames[e_.temp_fade]);
    return;
  }
  if (view_ == View::Step) { step_encoder(delta); return; }
  g.unlock();
  step_through(delta);
}

// The ENCODER and −/+ step through whatever the screen is a list of.
void App::step_through(int dir) {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  switch (view_) {
    case View::Sound: {
      if (panel_ == Panel::Arp) { arp_page_ = std::clamp(arp_page_ + dir, 0, 2); for (auto& k : knob_) k = Pickup{}; break; }
      if (panel_ == Panel::Levels) { keys_oct_ = std::clamp(keys_oct_ + dir, -2, 4); say("OCTAVE " + std::string(keys_oct_ >= 0 ? "+" : "") + std::to_string(keys_oct_), 700); break; }
      if (panel_ == Panel::Chop) { chop_n_ = dir > 0 ? std::min(16, chop_n_ * 2) : std::max(4, chop_n_ / 2); say(std::to_string(chop_n_) + " SLICES", 700); break; }
      if (panel_ != Panel::None) break;
      auto* d = dev();
      const int n = dev_pages(d), was = std::min(page(d), n - 1), to = std::clamp(was + dir, 0, n - 1);  // it stops at the ends: one click back from the sound isn't TOUCH
      if (to == was) say(dir < 0 ? "THE FIRST PAGE" : "THE LAST PAGE", 600);
      else { page_[page_key(d)] = to; for (auto& k : knob_) k = Pickup{}; }
      break;
    }
    case View::Effects: {
      if (mod_edit_) { mod_sel_ = (mod_sel_ + dir + engine::kMods) % engine::kMods; mod_steps_ = false; for (auto& k : knob_) k = Pickup{}; break; }
      const int n = static_cast<int>(tr.lane.size());
      if (fx_add_) { if (dir < 0) fx_add_ = false; break; }
      if (pos_ + dir >= n && e_.has_room(t_)) { fx_add_ = true; pos_ = n - 1; say("+ ADD · PUSH TO PICK AN EFFECT", 900); break; }
      pos_ = std::clamp(pos_ + dir, 0, n - 1);
      for (auto& k : knob_) k = Pickup{};
      break;
    }
    case View::Perform:
      if (flex_page_) { flex_sel_ = std::clamp(flex_sel_ + dir, 1, engine::Engine::kFlexCount - 1); if (e_.flex_mode()) e_.flex(flex_sel_); say(std::string("FLEX ") + engine::kFlexNames[flex_sel_], 700); break; }
      macro_sel_ = ((macro_sel_ + dir) % 12 + 12) % 12; for (auto& k : knob_) k = Pickup{}; break;
    case View::Scene:  // a cursor over the cells; push cues a stored scene or stores an empty one
      if (chain_) { song_sel_ = std::clamp(song_sel_ + dir, 0, static_cast<int>(e_.song.size())); for (auto& k : knob_) k = Pickup{}; break; }
      scene_cur_ = ((scene_cur_ + dir) % engine::kScenes + engine::kScenes) % engine::kScenes;
      scene_bank_ = scene_cur_ / 16;
      break;
    case View::Mix:
      if (mix_page_ > 0) { const int p = std::clamp(mix_page_ + dir, 1, 3); if (p != mix_page_) for (auto& k : knob_) k = Pickup{}; mix_page_ = p; break; }  // the whole mix has no track to pick: its pages
      g.unlock(); set_track(t_ + dir); break;
    case View::Record: g.unlock(); set_track(t_ + dir); say("RECORD INTO TRACK " + std::to_string(t_ + 1) + " · PUSH", 700); break;
    default: break;
  }
}

void App::encoder_push() {
  if (shift()) {  // SHIFT + ENCODER PUSH: the MENU (HELP first); in HELP, it leaves
    if (help_) { help_ = false; help_hit_.clear(); help_title_.clear(); help_body_.clear(); say("HELP OFF"); return; }
    if (list_.mode == ListState::Mode::Menu) { list_ = ListState{}; return; }
    open_menu();
    return;
  }
  if (list_.mode == ListState::Mode::Settings) { auto g = e_.lock(); settings_step(1); return; }
  if (list_.mode == ListState::Mode::Name) { auto g = e_.lock(); name_move(1); return; }
  if (list_.mode != ListState::Mode::None) { list_select(); return; }
  auto g = e_.lock();
  if (view_ == View::Sound && e_.track(t_).source() && e_.track(t_).source()->id() == "empty") { pos_ = 0; open_list(ListState::Mode::Source); return; }
  if (view_ == View::Scene) {
    const int s = scene_cur_;
    if (chain_) { song_push(); return; }
    if (erase_) { if (!locked_[static_cast<size_t>(s)]) { e_.clear_scene(s); say("CLEARED SCENE " + std::to_string(s + 1)); } else say("SCENE IS LOCKED"); return; }
    if (e_.scene_stored(s)) go_to_scene(s);
    else if (!locked_[static_cast<size_t>(s)]) { back_scene_ = -1; e_.store_scene(s); say("STORED SCENE " + std::to_string(s + 1)); }
    return;
  }
  if (view_ == View::Record) { g.unlock(); record_pad(t_ + 1, true); return; }
  if (view_ == View::Mix) { auto& mx = e_.track(t_).mix; mx.mute = !mx.mute; say("TRACK " + std::to_string(t_ + 1) + (mx.mute ? " MUTED" : " ON"), 700); return; }
  if (view_ == View::Perform && flex_page_) { const bool on = e_.flex_mode() != engine::Engine::kFlexOff; e_.flex(on ? engine::Engine::kFlexOff : flex_sel_); say(on ? "FLEX OFF" : std::string("FLEX ") + engine::kFlexNames[flex_sel_], 700); return; }
  if (view_ == View::Perform) {  // as a tap on its pad with LATCH: full, or back to nothing
    auto& mc = e_.macros()[static_cast<size_t>(macro_sel_)];
    mc.value = mc.value > 0 ? 0.0f : 1.0f;
    for (auto& k : knob_) k = Pickup{};
    say("MACRO " + std::to_string(macro_sel_ + 1) + (mc.value > 0 ? " FULL" : " OFF"), 700);
    return;
  }
  if (view_ == View::Sound && panel_ != Panel::None) { say(panel_ == Panel::Levels ? "TURN: OCTAVE" : panel_ == Panel::Chop ? "TURN: SLICES" : "TURN: MORE SETTINGS", 900); return; }
  if (view_ == View::Effects) {  // choose what goes in the selected slot
    auto& tr = e_.track(t_);
    (void)tr;
    open_slot_list();
    return;
  }
  if (view_ == View::Sound && panel_ == Panel::None && !dev()->uses_sample()) { say("B3 PICKS THE ENGINE", 900); return; }  // only a sample has a picture to zoom; a push by accident shouldn't open the list that swaps the sound
  if (view_ == View::Sound && panel_ == Panel::None) {  // ZOOM the sample engine's picture: x1 → x2 → x4 → x8 → x16
    auto* d = dev();
    if (d->uses_sample()) {
      int& z = zoom_[std::to_string(t_) + std::string(d->id())];
      z = z >= 16 ? 1 : std::max(1, z) * 2;
      say("ZOOM x" + std::to_string(z), 700);
    }
  }
}

/* ---------------------------------------------------------------- knobs */

// A device's settings in reading order (the slots of its pages), shown six at a time.
std::vector<int> App::plist(const dsp::Device* d) const {
  std::vector<std::pair<int, int>> by_slot;
  for (int i = 0; i < d->count(); ++i) if (d->spec().params[i].slot >= 0) by_slot.push_back({d->spec().params[i].slot, i});
  std::sort(by_slot.begin(), by_slot.end());
  std::vector<int> out;
  for (auto& p : by_slot) {
    if (p.first == params::kEnvelopePage || p.first == params::kEqPage) while (out.size() % kPerPage) out.push_back(-1);  // EQ and ENVELOPE start on a fresh one
    out.push_back(p.second);
  }
  return out;
}
int App::dev_pages(const dsp::Device* d) const {
  const int n = std::max(1, (static_cast<int>(plist(d).size()) + kPerPage - 1) / kPerPage);
  return n + (d->has_touch() && (view_ == View::Sound || view_ == View::Effects) ? 1 : 0) + (has_second_page(d) ? 1 : 0) + (has_lean_page(d) ? 1 : 0);
}
bool App::on_touch(const dsp::Device* d) const {
  return d && d->has_touch() && (view_ == View::Sound || view_ == View::Effects) && std::min(page(d), dev_pages(d) - 1) == dev_pages(d) - 1;
}
std::vector<screen::Cell> App::device_cells(const dsp::Device* d) const {
  std::vector<screen::Cell> cells;
  dsp::Device::Shape shape;
  // the times each kind has no use for: bits for ATTACK, DECAY, SUSTAIN, RELEASE
  static constexpr int kUnused[dsp::Env::kKinds] = {0, 0b0110, 0, 0, 0b0100, 0b1100, 0, 0};
  const int unused = d->envelope(&shape) ? kUnused[std::clamp(shape.kind, 0, dsp::Env::kKinds - 1)] : 0;
  for (int idx : plist(d)) {
    if (idx < 0) { cells.push_back(screen::Cell{}); continue; }
    cells.push_back(screen::Cell{d->label(idx), d->text(idx), d->get(idx)});
    const int which = d->spec().params[idx].slot - params::kEnvelopePage - 1;
    if (which >= 0 && which < 4 && (unused >> which & 1)) cells.back().value = "—";
    int pos = -1;
    for (size_t k = 0; k < e_.track(t_).lane.size(); ++k) if (e_.track(t_).lane[k].get() == d) pos = static_cast<int>(k);
    for (int k = 0; k < engine::kMods; ++k)  // which modulators move it
      for (const auto& tg : e_.track(t_).mods[static_cast<size_t>(k)].targets) if (tg.pos == pos && tg.param == idx && std::fabs(tg.amount) > 0.004f) {
        cells.back().mods |= 1 << k;
        if (map_latch_ && k == mod_sel_) cells.back().value = (tg.amount > 0 ? "+" : "") + std::to_string(static_cast<int>(std::lround(tg.amount * 100)));
      }
  }
  const bool touch = d->has_touch() && (view_ == View::Sound || view_ == View::Effects), second = has_second_page(d), lean = has_lean_page(d);
  if (touch || second || lean) cells.resize(static_cast<size_t>((dev_pages(d) - touch - second - lean) * kPerPage));  // those pages start on a fresh one
  if (lean) { for (auto& c : lean_cells()) cells.push_back(c); }
  if (second) { for (auto& c : second_cells()) cells.push_back(c); }
  if (touch) for (int i = 0; i < dsp::kTouchParams; ++i) cells.push_back(screen::Cell{d->touch_label(i), d->touch_text(i), d->touch_get(i)});
  return cells;
}
int App::dev_param(const dsp::Device* d, int col) const {
  const auto l = plist(d);
  const size_t i = static_cast<size_t>(std::min(page(d), dev_pages(d) - 1) * kPerPage + slot(col));
  return i < l.size() ? l[i] : -1;
}
void App::fill_six(screen::Model& m, const std::vector<screen::Cell>& cells, int pg) {
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 3; ++c) {
      const size_t i = static_cast<size_t>(pg * kPerPage + r * 3 + c);
      m.rows[static_cast<size_t>(r)][static_cast<size_t>(c)] = i < cells.size() ? cells[i] : screen::Cell{};
    }
  m.active_row = shift() ? 1 : 0;
}

void App::turn_param(dsp::Device* d, int idx, float pos01) {
  if (!d || idx < 0) return;
  if (edit_target_ != d) begin_edit(d);
  const std::string was_text = d->text(idx);
  d->set(idx, pos01);
  if (d->text(idx) == "USER" && was_text != "USER") {  // whose?
    const bool scl = d->label(idx) == "TUNING";
    const auto& f = scl ? files::user_tuning() : files::user_table();
    say(f.name.empty() ? std::string("USER · LOAD ONE FROM THE MENU: ") + (scl ? "YOUR TUNINGS" : "YOUR WAVETABLES") : "USER · " + f.name, 1500);
  }
  if (loop_was_[static_cast<size_t>(t_)].d == d) loop_was_[static_cast<size_t>(t_)] = LoopWas{};  // set by hand: that's where it starts from now
  if (midi_.learning()) {  // MIDI LEARN: this is the setting the next controller moves
    midi_.learn_target(t_, pos_, idx);
    say("LEARN " + d->label(idx) + " · NOW MOVE A CONTROLLER", 1500);
  }
}

void App::map_turn(int col, float delta) {
  auto* d = dev();
  const int idx = dev_param(d, col);
  if (idx < 0) { say("A MODULATOR CAN'T MOVE THIS ONE", 900); return; }
  auto& m = e_.track(t_).mods[static_cast<size_t>(mod_held_)];
  engine::ModTarget* slot = nullptr;
  for (auto& tg : m.targets) if (tg.pos == pos_ && tg.param == idx) slot = &tg;
  if (!slot) for (auto& tg : m.targets) if (tg.pos < 0) { slot = &tg; tg.pos = pos_; tg.param = idx; tg.amount = 0; break; }
  if (!slot) { say("8 TARGETS ALREADY"); return; }
  slot->amount = dsp::clampf(slot->amount + delta * 2.0f, -1, 1);
  static constexpr const char* kSym[] = {"△", "□", "⬡", "○", "LEAN"};
  say(std::string(mod_held_ == engine::kLeanMod ? "" : "MOD ") + kSym[std::clamp(mod_held_, 0, 4)] + " → " + d->label(idx) + " " + std::to_string(static_cast<int>(slot->amount * 100)) + (e_.track(t_).bypass[static_cast<size_t>(pos_)] ? " · IT'S OFF: B3" : ""), 900);
}

// Takeover, as on stock: CATCH waits for the knob to reach the value; SCALED moves the
// value toward the knob in proportion until they meet; INSTANT jumps.
bool App::catches(Pickup& p, const KnobTarget& k, float& pos01, Takeover how) {
  constexpr float kNear = 0.02f;
  if (how == Takeover::Instant) { p = Pickup{k.key, k.idx, pos01, true, k.cur}; return true; }
  if (p.target != k.key || p.idx != k.idx) {
    p = Pickup{k.key, k.idx, pos01, std::fabs(pos01 - k.cur) < kNear, k.cur, k.cur};
    return p.locked;
  }
  p.cur = k.cur;
  const float knob = pos01;
  if (!p.locked) {
    const float cur = how == Takeover::Scaled ? p.val : k.cur;  // a setting with four choices would round small turns away
    const float a = p.last - cur, b = knob - cur;
    if (std::fabs(b) < kNear || (a < 0) != (b < 0)) p.locked = true;  // reached or crossed it
    else if (how == Takeover::Scaled && knob != p.last) {
      // the value covers the room left on its side in the same proportion as the knob
      const float room_k = knob > p.last ? 1.0f - p.last : p.last, room_v = knob > p.last ? 1.0f - cur : cur;
      const float v = room_k > 1e-4f ? cur + (knob - p.last) * room_v / room_k : knob;
      p.last = knob;
      pos01 = p.val = std::clamp(v, 0.0f, 1.0f);
      if (std::fabs(pos01 - knob) < kNear) p.locked = true;
      return true;
    }
  }
  p.last = knob;
  return p.locked;
}

std::optional<App::KnobTarget> App::knob_target(int col) {
  auto norm = [](int v, int lo, int hi) { return hi > lo ? static_cast<float>(v - lo) / static_cast<float>(hi - lo) : 0.0f; };
  auto bin = [](int v, int n) { return (static_cast<float>(v) + 0.5f) / static_cast<float>(n); };  // for floor(pos * n) setters
  auto device = [&]() -> std::optional<KnobTarget> {
    auto* d = dev();
    if (on_lean(d)) return KnobTarget{&e_.track(t_).lean, slot(col), e_.track(t_).lean[static_cast<size_t>(slot(col))] * 0.5f + 0.5f};
    if (on_second(d)) return second_target(slot(col));
    if (on_touch(d)) {
      const int sel = d->id() == "strike" ? static_cast<dsp::Strike*>(d)->selected() : 0;  // INTO is per drum
      return KnobTarget{&d->touch, slot(col) + 10 * (slot(col) == dsp::kInto ? sel : 0), d->touch_get(slot(col))};
    }
    const int idx = dev_param(d, col);
    if (idx < 0) return std::nullopt;
    if (auto* st = dynamic_cast<dsp::Strike*>(d); st && st->own(idx)) return KnobTarget{d, idx + 1000 * (st->selected() + 1), d->get(idx)};  // another drum: catch again
    return KnobTarget{d, idx, d->get(idx)};
  };
  auto& tr = e_.track(t_);
  auto* s = tr.source();
  const int k = slot(col);
  switch (view_) {
    case View::Sound:
      if (panel_ == Panel::Arp) return arp_knob_target(col);
      if (panel_ == Panel::Levels) {
        const int ri = s ? params::param_index(s->spec(), "ROOT") : -1, ai = s ? params::param_index(s->spec(), "APX") : -1;
        if (k == 0 && ri >= 0) return KnobTarget{s, ri, s->get(ri)};
        if (k == 1) return s && s->id() != "strike" && !s->counts_pieces() && dsp::takes_scales(s->tuning()) ? std::optional<KnobTarget>(KnobTarget{&tr.scale, 0, bin(tr.scale_now(), dsp::kScaleCount)}) : std::nullopt;
        if (k == 2) return KnobTarget{&keys_oct_, 0, bin(keys_oct_ + 2, 7)};
        if (k == 3) return KnobTarget{&full_level_, 0, full_level_ ? 1.0f : 0.0f};
        const int vi = s ? params::param_index(s->spec(), "LEVEL") : -1;
        if (k == 4 && vi >= 0) return KnobTarget{s, vi, s->get(vi)};
        if (k == 5 && ai >= 0) return KnobTarget{s, ai, s->get(ai)};
        return std::nullopt;
      }
      if (panel_ == Panel::Chop) {
        const int si = s ? params::param_index(s->spec(), "START") : -1, li = s ? params::param_index(s->spec(), "LENGTH") : -1;
        if (k == 0) return KnobTarget{&chop_n_, 0, chop_n_ == 4 ? 0.0f : chop_n_ == 8 ? 0.5f : 1.0f};
        if (k == 1 && si >= 0) return KnobTarget{s, si, s->get(si)};
        if (k == 2 && li >= 0) return KnobTarget{s, li, s->get(li)};
        return std::nullopt;
      }
      return device();
    case View::Effects: {
      if (mod_held_ >= 0) return std::nullopt;  // mapping turns are relative
      if (!mod_edit_) return device();
      auto& m = tr.mods[static_cast<size_t>(mod_sel_)];
      if (m.type == engine::Modulator::Seq && mod_steps_) {
        if (k == 0) return KnobTarget{&m.steps[static_cast<size_t>(mod_step_sel_)], 0, m.steps[static_cast<size_t>(mod_step_sel_)]};
        if (k == 1) return KnobTarget{&m.seq_len, 0, norm(m.seq_len, 1, engine::kSeqSteps)};
        if (k == 2) return KnobTarget{&m.glide, 0, m.glide};
        return std::nullopt;
      }
      if (m.type == engine::Modulator::Lean) {
        if (k == 0) return KnobTarget{&m.shape, 0, bin(m.shape, engine::kLeanByCount)};
        if (k == 3) return KnobTarget{&m.curve, 0, bin(m.curve, 3)};
      }
      if (k == 0) return KnobTarget{&m.type, 0, bin(static_cast<int>(m.type), engine::Modulator::kTypes)};
      if (k == 1) return KnobTarget{&m.rate, 0, bin(m.rate, 13)};
      if (k == 2) return KnobTarget{&m.depth, 0, m.depth};
      if (k == 3) return KnobTarget{&m.shape, 0, bin(m.shape, 4)};
      if (k == 5) return KnobTarget{&m.glide, 0, m.glide};
      return std::nullopt;
    }
    case View::Mix: {
      if (mix_page_ > 0) {
        return main_target(k);
      }
      if (k == 0) return KnobTarget{&tr.mix.level_db, 0, (tr.mix.level_db + 60.0f) / 66.0f};
      if (k == 1) return KnobTarget{&tr.mix.pan, 0, (tr.mix.pan + 1.0f) / 2.0f};
      if (k == 2) return KnobTarget{&tr.mix.filter, 0, (tr.mix.filter + 1.0f) / 2.0f};
      auto& snd = tr.mix.send[static_cast<size_t>((t_ + 1 + (k - 3)) % 4)];
      return KnobTarget{&snd, 0, snd};
    }
    case View::Perform: {
      auto& m = e_.macros()[static_cast<size_t>(macro_sel_)];
      if (k == 0) return KnobTarget{&m.value, 0, m.value};
      if (k == 2) return KnobTarget{&m.targets[0].amount, 0, (m.targets[0].amount + 1.0f) / 2.0f};
      return std::nullopt;
    }
    case View::Scene: {
      auto& pat = tr.pattern;
      if (chain_) return song_target(k);
      if (k == 0) return KnobTarget{&pat.length, 0, norm(pat.length, 1, engine::kSteps)};
      if (k == 1) return KnobTarget{&pat.speed, 0, norm(pat.speed, 0, engine::kSpeedCount - 1)};
      if (k == 2) return KnobTarget{&pat.swing, 0, (pat.swing - 50.0f) / 25.0f};
      static const int kBpmKey = 0;  // the tempo lives in the engine; any fixed address will do
      if (k == 3) return KnobTarget{&kBpmKey, 0, (e_.bpm() - 40.0f) / 200.0f};
      return std::nullopt;
    }
    case View::Step: return step_knob_target(col);
    case View::Record:
      if (k == 0) return KnobTarget{&rec_src_, 0, bin(rec_src_, 6)};
      if (k == 1) return KnobTarget{&e_.press_bars, 0, bin(e_.press_bars == 0 ? 0 : e_.press_bars == 1 ? 1 : e_.press_bars == 2 ? 2 : e_.press_bars == 4 ? 3 : 4, 5)};
      if (k == 2) return KnobTarget{&tr.tape.level, 0, tr.tape.level};
      return std::nullopt;
    default: return std::nullopt;
  }
}

void App::absolute(surface::Control c, int value) {
  const int col = c == surface::Control::K1 ? 0 : c == surface::Control::K2 ? 1 : 2;
  float pos01 = static_cast<float>(value) / 127.0f;
  const float delta = knob_pos_[static_cast<size_t>(col)] < 0 ? 0.0f : pos01 - knob_pos_[static_cast<size_t>(col)];
  knob_pos_[static_cast<size_t>(col)] = pos01;
  if (help_) { std::string k = col == 0 ? "K1" : col == 1 ? "K2" : "K3"; explain(k, k); return; }
  auto g = e_.lock();
  if (guard_) {  // a turn stays with the setting it began on: if the page has changed under it, the knob waits for me to stop
    const auto c1 = static_cast<size_t>(col);
    const std::string here = place();
    const bool same_turn = now_ - turning_at_[c1] < 400;
    turning_at_[c1] = now_;
    if (!same_turn) turning_[c1] = here;
    else if (turning_[c1] != here) { say("THE PAGE CHANGED · STOP, THEN TURN AGAIN", 900); return; }
  }
  if (list_.mode == ListState::Mode::Settings) { if (col == 0) settings_knob(pos01); return; }
  if (list_.mode == ListState::Mode::Name) { if (col == 0 && std::fabs(delta) > 0) name_knob(pos01); return; }
  if (list_.mode != ListState::Mode::None && (list_.mode != ListState::Mode::Presets || chain_locks_)) return;  // the screen is a list: what the knobs would change is hidden behind it
  if (shift() && pads_play() && std::fabs(delta) > 0) shift_turned_ = true;  // reaching the bottom row: the pads play, so I can hear it
  if (view_ == View::Effects && b2_held_) { b2_used_ = true; mod_held_ = mod_sel_; map_turn(col, delta); return; }  // B2 held: map the selected modulator
  if (view_ == View::Mix && b2_held_) { b2_used_ = true; map_mix(slot(col), delta); return; }
  if (view_ == View::Effects && mod_held_ >= 0) { map_turn(col, delta); return; }
  if (view_ == View::Sound && map_latch_) { mod_held_ = mod_sel_; map_turn(col, delta); return; }  // MAP, as in EFFECTS
  const bool device_knobs = (view_ == View::Sound && panel_ == Panel::None) || (view_ == View::Effects && !mod_edit_);
  if (erase_ && device_knobs) {  // ERASE + knob: back to the default
    auto* d = dev();
    int idx = dev_param(d, col);
    if (on_lean(d)) { lean_knob(slot(col), 0.5f); say(lean_cells()[static_cast<size_t>(slot(col))].label + ": LEANING LEAVES IT ALONE"); return; }
    if (on_second(d)) {
      auto* two = e_.track(t_).second();
      if (!two) return;
      if (slot(col) == 0) { e_.set_second(t_, ""); say("THE SECOND SOUND IS GONE"); return; }
      second_knob(slot(col), slot(col) == 1 ? 0.83f : slot(col) == 2 ? 0.3f : slot(col) == 3 ? 0.7f : slot(col) == 4 ? 1.0f : 0.0f);
      return;
    }
    if (on_touch(d)) {
      begin_edit(d);
      d->touch_set(slot(col), dsp::make_device(d->id())->touch_get(slot(col)));
      say(d->touch_label(slot(col)) + " DEFAULT");
      return;
    }
    if (idx >= 0) { begin_edit(d); d->set(idx, params::default_norm(d->spec().params[idx])); say(d->label(idx) + " DEFAULT"); }
    return;
  }
  if (!erase_) {  // Catch: wait until the knob reaches the value
    if (auto k = knob_target(col); k && k->key) {
      k->cur = std::clamp(k->cur, 0.0f, 1.0f);  // a value from outside this knob's range (another engine's note) is caught at the end
      auto& p = knob_[static_cast<size_t>(col)];
      if (take_knobs_ == Takeover::Scaled && (p.target != k->key || p.idx != k->idx) && std::fabs(delta) > 0) p = Pickup{k->key, k->idx, pos01 - delta, false, k->cur, k->cur};  // where the knob was is known, so the first click counts too
      if (!catches(p, *k, pos01, take_knobs_)) {
        if (take_knobs_ == Takeover::Scaled) return;  // the first word from this knob since MAGPIE started: from the next click it moves the value
        const std::string kn = col == 0 ? "K1" : col == 1 ? "K2" : "K3";
        say(kn + (k->cur > pos01 ? " · TURN UP TO CATCH" : " · TURN DOWN TO CATCH"), 700);
        return;
      }
    }
  }
  auto& tr = e_.track(t_);
  auto* s = tr.source();
  const int k = slot(col);
  auto at = [&](int lo, int hi) { return lo + static_cast<int>(std::lround(pos01 * static_cast<float>(hi - lo))); };
  switch (view_) {
    case View::Sound: {
      if (panel_ == Panel::Arp) { arp_knob(col, pos01); break; }
      if (panel_ == Panel::Levels) {
        const int ri = s ? params::param_index(s->spec(), "ROOT") : -1, ai = s ? params::param_index(s->spec(), "APX") : -1;
        if (k == 0 && ri >= 0) s->set(ri, pos01);
        if (k == 1 && s && s->id() != "strike" && !s->counts_pieces()) {
          if (dsp::takes_scales(s->tuning())) set_scale(static_cast<int>(pos01 * (static_cast<float>(dsp::kScaleCount) - 0.01f)));
          else say(std::string(params::kTuningNames[s->tuning()]) + " IS A SCALE ALREADY", 1200);
        }
        if (k == 2) keys_oct_ = std::clamp(static_cast<int>(pos01 * 6.99f) - 2, -2, 4);
        if (k == 3) full_level_ = pos01 > 0.5f;
        if (k == 4 && s && params::param_index(s->spec(), "LEVEL") >= 0) s->set(params::param_index(s->spec(), "LEVEL"), pos01);
        if (k == 5 && ai >= 0) s->set(ai, pos01);
        break;
      }
      if (panel_ == Panel::Chop) {
        const int si = s ? params::param_index(s->spec(), "START") : -1, li = s ? params::param_index(s->spec(), "LENGTH") : -1;
        if (k == 0) chop_n_ = pos01 < 0.34f ? 4 : pos01 < 0.67f ? 8 : 16;
        if (k == 1 && si >= 0) s->set(si, pos01);
        if (k == 2 && li >= 0) s->set(li, pos01);
        break;
      }
      [[fallthrough]];
    }
    case View::Effects: {
      if (view_ == View::Effects && mod_edit_) {
        auto& m = tr.mods[static_cast<size_t>(mod_sel_)];
        if (m.type == engine::Modulator::Seq && mod_steps_) {
          if (k == 0) m.steps[static_cast<size_t>(mod_step_sel_)] = pos01;
          if (k == 1) m.seq_len = at(1, engine::kSeqSteps);
          if (k == 2) m.glide = pos01;
          break;
        }
        if (m.type == engine::Modulator::Lean && (k == 0 || k == 3)) { (k == 0 ? m.shape : m.curve) = std::clamp(static_cast<int>(pos01 * 2.99f), 0, 2); break; }
        if (k == 0) { m.type = static_cast<engine::Modulator::Type>(std::clamp(static_cast<int>(pos01 * (engine::Modulator::kTypes - 0.01f)), 0, engine::Modulator::kTypes - 1)); if (m.type != engine::Modulator::Seq) mod_steps_ = false; }
        if (k == 1) m.rate = std::clamp(static_cast<int>(pos01 * 12.99f), 0, 12);
        if (k == 2) m.depth = pos01;
        if (k == 3) m.shape = std::clamp(static_cast<int>(pos01 * 3.99f), 0, 3);
        if (k == 4) say("HOW MANY SETTINGS IT MOVES · HOLD B2 AND TURN ONE TO ADD IT", 1200);
        if (k == 5) m.glide = pos01;
        break;
      }
      auto* d = dev();
      if (on_lean(d)) { lean_knob(slot(col), pos01); break; }
      if (on_second(d)) { second_knob(slot(col), pos01); break; }
      if (on_touch(d)) {
        if (edit_target_ != d) begin_edit(d);
        d->touch_set(slot(col), pos01);
        break;
      }
      const int idx = dev_param(d, col);
      turn_param(d, idx, pos01);
      if (view_ == View::Effects && idx >= 0 && tr.bypass[static_cast<size_t>(pos_)]) say(std::string(d->spec().name) + " IS OFF · B3 TURNS IT ON", 900);
      if (e_.seq_rec && e_.playing() && idx >= 0 && engine::Engine::sequenced(s)) {  // motion recording
        const int voice = lock_voice(d, idx);
        e_.record_lock(t_, pos_, idx, voice, d->get(idx));
        d->set_lock(idx, d->get(idx), voice);
        tr.locked = true;
      }
      break;
    }
    case View::Mix:
      if (mix_page_ > 0) { main_knob(k, pos01); break; }
      if (k == 0 && tr.mix.level_db > -61) tr.mix.level_db = dsp::lerp(-60.0f, 6.0f, pos01);
      if (k == 1) tr.mix.pan = pos01 * 2 - 1;
      if (k == 2) tr.mix.filter = pos01 * 2 - 1;
      if (k >= 3) tr.mix.send[static_cast<size_t>((t_ + 1 + (k - 3)) % 4)] = pos01;
      break;
    case View::Perform: {
      auto& m = e_.macros()[static_cast<size_t>(macro_sel_)];
      if (k == 0) m.value = pos01;
      if (k == 1 || k == 3) say("WHAT THIS MACRO MOVES: NOTHING TO SET", 900);
      if (k == 2) m.targets[0].amount = pos01 * 2 - 1;
      break;
    }
    case View::Scene:
      if (chain_) { song_knob(k, pos01); break; }
      if (k == 0) { tr.pattern.length = at(1, engine::kSteps); step_page_ = std::min(step_page_, (tr.pattern.length - 1) / engine::kPageSteps); }
      if (k == 1) tr.pattern.speed = at(0, engine::kSpeedCount - 1);
      if (k == 2) tr.pattern.swing = 50.0f + std::round(pos01 * 25.0f);
      if (k == 3) e_.set_bpm(dsp::lerp(40.0f, 240.0f, pos01));
      break;
    case View::Step: step_knob(col, pos01, delta); break;
    case View::Record: {
      static constexpr int kBars[] = {0, 1, 2, 4, 8};
      if (k == 0) rec_src_ = std::clamp(static_cast<int>(pos01 * 5.99f), 0, 5);
      if (k == 1) e_.press_bars = kBars[std::clamp(static_cast<int>(pos01 * 4.99f), 0, 4)];
      if (k == 2) tr.tape.level = pos01;
      break;
    }
    default: break;
  }
}

/* ---------------------------------------------------------------- the fader */

std::optional<App::KnobTarget> App::fader_target() {
  switch (fader_job_) {
    case FaderJob::Level: { auto& tr = e_.track(t_); return KnobTarget{&tr.mix.level_db, 0, (tr.mix.level_db + 60.0f) / 66.0f}; }
    case FaderJob::Macro: { auto& m = e_.macros()[static_cast<size_t>(macro_sel_)]; return KnobTarget{&m.value, 0, m.value}; }
    case FaderJob::Main: return KnobTarget{&e_.main_db, 0, (e_.main_db + 24.0f) / 30.0f};
    case FaderJob::Apx: {
      auto* s = e_.track(t_).source();
      const int ai = s ? params::param_index(s->spec(), "APX") : -1;
      if (ai >= 0) return KnobTarget{s, ai, s->get(ai)};
      return std::nullopt;
    }
    default: return std::nullopt;  // MORPH starts from wherever the fader is
  }
}

void App::fader(int value) {
  float pos01 = static_cast<float>(value) / 127.0f;
  if (help_) { explain("FADER", "FADER"); return; }
  auto g = e_.lock();
  if (list_.mode != ListState::Mode::None && (view_ == View::Project || view_ == View::Browser) && !list_.items.empty()) {  // lists scroll
    list_.index = std::clamp(static_cast<int>(std::lround(pos01 * static_cast<float>(list_.items.size() - 1))), 0, static_cast<int>(list_.items.size()) - 1);
    return;
  }
  if (auto k = fader_target(); k && k->key && !catches(fader_pick_, *k, pos01, take_fader_)) {
    say(k->cur > pos01 ? "FADER · PUSH UP TO CATCH" : "FADER · PULL DOWN TO CATCH", 700);
    return;
  }
  switch (fader_job_) {
    case FaderJob::Level: { auto& tr = e_.track(t_); tr.mix.level_db = dsp::lerp(-60.0f, 6.0f, pos01); say("FADER · LEVEL " + std::to_string(t_ + 1), 600); break; }
    case FaderJob::Morph: e_.morph(pos01); say("MORPH " + std::to_string(static_cast<int>(pos01 * 100)) + "%", 600); break;
    case FaderJob::Macro: e_.macros()[static_cast<size_t>(macro_sel_)].value = pos01; say("FADER · MACRO " + std::to_string(macro_sel_ + 1), 600); break;
    case FaderJob::Main: e_.main_db = dsp::lerp(-24.0f, 6.0f, pos01); say("FADER · MAIN", 600); break;
    case FaderJob::Apx: {
      auto* s = e_.track(t_).source();
      int ai = s ? params::param_index(s->spec(), "APX") : -1;
      if (ai >= 0) { s->set(ai, pos01); say("FADER · APX " + std::to_string(static_cast<int>(pos01 * 100)), 600); }
      break;
    }
  }
}

/* ---------------------------------------------------------------- the focused device */

dsp::Device* App::dev() {
  auto& tr = e_.track(t_);
  if (view_ == View::Sound) pos_ = 0;
  pos_ = std::clamp(pos_, 0, static_cast<int>(tr.lane.size()) - 1);
  return tr.lane[static_cast<size_t>(pos_)].get();
}
int App::page(const dsp::Device* d) const { auto it = page_.find(page_key(d)); return it == page_.end() ? 0 : it->second; }
// By track and name, never by address: a scene brings another copy of the same engine, and I'm still on the same page of it.
std::string App::page_key(const dsp::Device* d) const { return std::to_string(t_) + " " + std::string(d->id()); }

void App::begin_edit(dsp::Device* d) {
  edit_target_ = d;
  Edit e;
  e.t = t_; e.pos = pos_; e.id = std::string(d->id());
  d->read(e.before);
  undo_.push_back(e);
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
}

void App::keep_steps(const char* what) {  // engine lock held
  Edit u;
  u.t = t_;
  u.pattern = std::make_shared<engine::Pattern>(e_.track(t_).pattern);
  u.gen_mode = e_.track(t_).gen.v[0];
  u.what = what;
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
}

void App::clear_steps() {  // ERASE + SEQ
  auto g = e_.lock();
  auto& pat = e_.track(t_).pattern;
  bool any = false;
  for (const auto& row : pat.rows) for (const auto& s : row) any |= s.on;
  if (!any) { say("TRACK " + std::to_string(t_ + 1) + " HAS NO STEPS"); return; }
  keep_steps("CLEAR");
  engine::Pattern empty;
  empty.length = pat.length; empty.speed = pat.speed; empty.swing = pat.swing;
  e_.release_locks(t_);
  pat = empty;
  say("CLEARED TRACK " + std::to_string(t_ + 1) + "'S STEPS · SHIFT + − UNDOES", 1500);
}

// Scenes have engines and effects of their own. This is for the sound the whole song shares:
// the focused track's, with everything it's set to, into every scene there is.
void App::sound_everywhere() {  // engine lock held
  auto was = std::make_shared<std::vector<engine::SceneSound>>();
  int over = 0;
  const int n = e_.everywhere(t_, was.get(), &over);
  if (n == 0) { say(over ? "NO DSP LEFT FOR IT IN THE OTHER SCENES" : "THERE'S ONLY THIS SCENE SO FAR", 1500); return; }
  Edit u;
  u.t = t_; u.sounds = was;
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
  say("TRACK " + std::to_string(t_ + 1) + "'S SOUND IS IN " + std::to_string(n) + " MORE SCENE" + (n == 1 ? "" : "S") + (over ? " · " + std::to_string(over) + " HAD NO DSP LEFT" : "") + " · SHIFT + − UNDOES", 2200);
}

void App::play_note(int note, float vel) {  // engine lock held
  auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source());
  e_.note_on(t_, note, vel);
  if (st) st->select(((note % 8) + 8) % 8);  // the drum I hit is the one the knobs edit
  if (e_.seq_rec && e_.playing() && engine::Engine::sequenced(e_.track(t_).source())) {
    if (rec_last_ < 0 || now_ - rec_last_ > 4000) keep_steps("TAKE");  // a pause of four seconds starts another take
    rec_last_ = now_;
  }
  e_.record_note(t_, note, vel);
}

void App::undo(bool redo) {
  auto g = e_.lock();
  auto& from = redo ? redo_ : undo_;
  auto& to = redo ? undo_ : redo_;
  if (from.empty()) { say(redo ? "NOTHING TO REDO" : "NOTHING TO UNDO"); return; }
  Edit e = from.back();
  from.pop_back();
  auto& tr = e_.track(e.t);
  if (e.lift) {  // a press to tape: LIFT it, wherever I am now
    bool steps = false;
    say(e_.lift(e.t, &steps) ? "LIFTED TRACK " + std::to_string(e.t + 1) + (steps ? " · ITS STEPS ARE BACK" : "") : "NOTHING TO UNDO");
    return;
  }
  if (e.sound && e.mix) {  // ERASE: the track, or a part of it
    Edit now_state = e;
    now_state.sound = std::make_shared<engine::SceneSound>(e_.sound_of(e.t));
    now_state.pattern = std::make_shared<engine::Pattern>(tr.pattern);
    now_state.gen = std::make_shared<engine::Gen>(tr.gen);
    now_state.mix = std::make_shared<engine::Mix>(tr.mix);
    if (e.t == t_) let_go_of_step();
    e_.restore(*e.sound);
    tr.pattern = *e.pattern; tr.gen = *e.gen;
    const bool playing = tr.mix.playing;
    tr.mix = *e.mix; tr.mix.playing = playing;
    if (e.tape && redo) e_.clear_tape(e.t);
    else if (e.tape && tr.tape.empty() && tr.tape.was) { tr.tape.audio.swap(tr.tape.was); std::swap(tr.tape.beats, tr.tape.was_beats); tr.tape.layers = 1; tr.tape.fade = engine::kTapeFade; }
    to.push_back(std::move(now_state));
    edit_target_ = nullptr;
    if (e.t == t_) pos_ = std::min(pos_, static_cast<int>(tr.lane.size()) - 1);
    for (auto& k : knob_) k = Pickup{};
    say(std::string(redo ? "REDO " : "UNDO ") + e.what + " · TRACK " + std::to_string(e.t + 1));
    return;
  }
  if (e.sound) {  // LEAN: the sound and its sends as they were
    Edit now_state = e;
    now_state.sound = std::make_shared<engine::SceneSound>(e_.sound_of(e.t));
    now_state.sends = tr.mix.send;
    e_.restore(*e.sound);
    tr.mix.send = e.sends;
    to.push_back(std::move(now_state));
    edit_target_ = nullptr;
    say(std::string(redo ? "REDO" : "UNDO") + " LEAN · TRACK " + std::to_string(e.t + 1));
    return;
  }
  if (e.sounds) {  // EVERYWHERE: each scene gets its own sound back
    e_.put_back(*e.sounds);
    say("THE OTHER SCENES HAVE THEIR OWN SOUNDS BACK", 1400);
    return;
  }
  if (e.pattern) {  // a PRINT: swap the pattern and GEN's MODE back
    Edit now_state = e;
    now_state.pattern = std::make_shared<engine::Pattern>(tr.pattern);
    now_state.gen_mode = tr.gen.v[0];
    e_.release_locks(e.t);
    tr.open = false;
    if (e.t == t_) take_open_ = false;
    tr.pattern = *e.pattern;
    tr.gen.v[0] = e.gen_mode;
    to.push_back(now_state);
    say(std::string(redo ? "REDO " : "UNDO ") + e.what + " · TRACK " + std::to_string(e.t + 1));
    return;
  }
  if (e.pos >= static_cast<int>(tr.lane.size()) || tr.lane[static_cast<size_t>(e.pos)]->id() != e.id) { say("CAN'T UNDO: LANE CHANGED"); return; }
  auto* d = tr.lane[static_cast<size_t>(e.pos)].get();
  Edit now_state = e;
  d->read(now_state.before);
  d->write(e.before);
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
  auto cur = mode != ListState::Mode::Add && pos_ < static_cast<int>(tr.lane.size()) ? tr.lane[static_cast<size_t>(pos_)].get() : nullptr;
  const int freed = cur && !tr.bypass[static_cast<size_t>(pos_)] ? cur->spec().cost : 0;
  auto add_device = [&](const params::DeviceSpec& s, int budget) {
    list_.items.push_back(s.name);
    list_.ids.push_back(s.id);
    bool over = s.cost > budget;
    list_.notes.push_back(std::to_string(s.cost) + "%" + (over ? " OVER" : ""));
    list_.flags.push_back((cur && s.id == cur->id() ? 1 : 0) | (over ? 2 : 0));
  };
  auto from_files = [&](bool synths, int budget) {  // MAGPIE/modules: yours, after the built-in ones
    for (const auto& en : modules::Library::get().entries()) {
      if (en.file.ends_with(".drm") || en.file.ends_with(".syn") != synths) continue;
      if (en.module) {
        bool there = false;
        for (auto& d : tr.lane) there |= d->id() == en.module->spec.id && d.get() != cur;
        if (!there || synths) add_device(en.module->spec, budget);
        if (!there || synths) list_.notes.back() = "FILE " + list_.notes.back();
      } else if (en.preset) {
        const auto* s = params::find(en.preset->engine);
        list_.items.push_back(en.preset->name); list_.ids.push_back("=" + en.file);
        list_.notes.push_back("FILE " + std::to_string(s->cost) + "%"); list_.flags.push_back(s->cost > budget ? 2 : 0);
      } else {
        std::string name = en.file;
        for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        list_.items.push_back(name); list_.ids.push_back("!" + en.file);
        list_.notes.push_back(en.problem.line ? "LINE " + std::to_string(en.problem.line) : "CAN'T LOAD"); list_.flags.push_back(0);
      }
    }
  };
  switch (mode) {
    case ListState::Mode::Source:
      list_.title = "ENGINES";
      if (pos_ == 1) list_.title = "SECOND SOUNDS";
      if (pos_ == 0) {  // by what it's for, first: I know I want a bass before I know which engine makes one
        list_.title = "SOUNDS AND ENGINES";
        for (const char* kind : {"YOURS", "KIT", "BASS", "LEAD", "PAD", "KEYS", "PLUCK", "MALLET", "BREAK", "TEXTURE"}) {
          const size_t n = modules::Library::get().of_kind(kind).size();
          if (!n) continue;
          const std::string k = kind;
          list_.items.push_back(k == "YOURS" || k == "KEYS" ? k : k == "BASS" ? "BASSES" : k + "S"); list_.ids.push_back("?" + k);
          list_.notes.push_back(std::to_string(n) + " SOUNDS"); list_.flags.push_back(0);
        }
      }
      for (int i = 0; i < params::kDeviceCount; ++i) if (params::kDevices[i].kind == params::DeviceKind::Source && (pos_ != 1 || engine::Engine::can_join(params::kDevices[i].id))) add_device(params::kDevices[i], left + freed);
      from_files(true, left + freed);
      if (pos_ == 0 && cur && cur->id() == "strike")  // and drums from files, for the one I played last
        for (const auto& en : modules::Library::get().entries()) {
          if (!en.file.ends_with(".drm")) continue;
          if (en.module) { list_.items.push_back(en.module->spec.name); list_.ids.push_back("#" + en.file); list_.notes.push_back("ONE DRUM"); }
          else { list_.items.push_back(shouted(en.file)); list_.ids.push_back("!" + en.file); list_.notes.push_back("LINE " + std::to_string(en.problem.line)); }
          list_.flags.push_back(0);
        }
      break;
    case ListState::Mode::Insert: case ListState::Mode::Add:
      list_.title = "EFFECTS";
      scan_chains();
      list_.items.push_back("CHAINS"); list_.ids.push_back("CHAINS"); list_.notes.push_back(std::to_string(engine::kChainCount + static_cast<int>(own_chains_.size())) + " READY"); list_.flags.push_back(0);
      for (int i = 0; i < params::kDeviceCount; ++i) {
        const auto& s = params::kDevices[i];
        if (s.kind == params::DeviceKind::Source) continue;
        bool in_lane = false;
        for (auto& d : tr.lane) if (d->id() == s.id && d.get() != cur) in_lane = true;
        if (!in_lane) add_device(s, left + (mode == ListState::Mode::Insert ? freed : 0));
      }
      from_files(false, left + (mode == ListState::Mode::Insert ? freed : 0));
      if (mode == ListState::Mode::Insert) { list_.items.push_back("REMOVE"); list_.ids.push_back("REMOVE"); list_.notes.push_back(""); list_.flags.push_back(0); }
      list_.items.push_back("AKAI'S KNOB FX PLUGINS"); list_.ids.push_back("STOCKFX"); list_.notes.push_back("STOCK"); list_.flags.push_back(0);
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
    case ListState::Mode::Tuning: case ListState::Mode::Table: {
      const bool scl = mode == ListState::Mode::Tuning;
      list_.title = scl ? "TUNINGS" : "WAVETABLES";
      const auto dir = scl ? files::tunings_dir() : files::wavetables_dir();
      const auto& now = scl ? files::user_tuning() : files::user_table();
      for (auto& f : files::list_dir(dir, scl ? ".scl" : ".wav")) {
        if (f.back() == '/') continue;
        list_.items.push_back(f); list_.ids.push_back(dir + "/" + f); list_.notes.push_back(""); list_.flags.push_back(f == now.name ? 1 : 0);
      }
      if (list_.items.empty()) { list_.items.push_back(scl ? "PUT .SCL IN MAGPIE/TUNINGS" : "PUT .WAV IN MAGPIE/WAVETABLES"); list_.ids.push_back(""); list_.notes.push_back(""); list_.flags.push_back(0); }
      break;
    }
    case ListState::Mode::Project: {
      list_.title = "PROJECT";
      if (!project_.empty()) { list_.items.push_back("SAVE " + project_); list_.ids.push_back("="); list_.notes.push_back(""); list_.flags.push_back(0); }
      list_.items.push_back("SAVE AS NEW"); list_.ids.push_back("+"); list_.notes.push_back(""); list_.flags.push_back(0);
      list_.items.push_back("SD CARD ACCESS"); list_.ids.push_back("SD"); list_.notes.push_back("STOCK"); list_.flags.push_back(0);
      for (auto& f : files::list_dir(files::projects_dir(), "\x01")) {
        if (f.back() != '/') continue;
        std::string n = f.substr(0, f.size() - 1);
        list_.items.push_back(n); list_.ids.push_back(n); list_.notes.push_back("LOAD"); list_.flags.push_back(0);
      }
      break;
    }
    case ListState::Mode::None: case ListState::Mode::Menu: case ListState::Mode::Settings: case ListState::Mode::Presets: case ListState::Mode::Main: case ListState::Mode::Recover: case ListState::Mode::Power: case ListState::Mode::Export: case ListState::Mode::Name: case ListState::Mode::Pads: break;
  }
  if (mode == ListState::Mode::Add || mode == ListState::Mode::Insert) list_.index = 1;  // the first effect: CHAINS is one click up
  for (size_t i = 0; i < list_.flags.size(); ++i) if (list_.flags[i] & 1) list_.index = static_cast<int>(i);
  if (mode == ListState::Mode::Source && cur && cur->id() == "empty") list_.index = 0;  // an empty track: start at the first real sound
  if (mode == ListState::Mode::Source && cur && pos_ == 0)  // and any other at the kinds, or they're out of sight above the engines (the one in use is marked)
    for (size_t i = 0; i < list_.ids.size(); ++i) if (list_.ids[i] == (cur->id() == "strike" ? "?KIT" : cur->slices() ? "?BREAK" : "?BASS")) list_.index = static_cast<int>(i);
}

// A drum from a file, onto the one that was played last. Everything else about the drum stays STRIKE's.
bool App::put_drum(const std::string& file) {  // engine lock held
  auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source());
  const auto drum = modules::Library::get().drum(file);
  if (!st || !drum) return false;
  keep_track("A DRUM FROM A FILE");
  const int k = st->selected();
  st->kill();
  st->put_slot(k, drum);
  st->fit(k);
  strike_row_ = k;
  if (view_ != View::Step) view_ = View::Sound;
  say(std::string(drum->drum->name()) + " IS " + st->slot_name(k) + " NOW · MODEL GOES BACK", 2200);
  return true;
}

void App::list_select() {
  touched_ = true;
  auto g = e_.lock();
  if (list_.items.empty()) return;
  const auto i = static_cast<size_t>(list_.index);
  const std::string id = list_.ids[i];
  if (list_.mode == ListState::Mode::Main) {
    if (i == 0) {
      const std::string file = files::free_name(files::presets_dir(), "MAIN-", ".main");
      end_main(true);
      open_name(Naming::What::SaveMain, file.substr(0, file.rfind('.')), "");
      return;
    }
    list_ = ListState{};
    end_main(true);
    say(e_.main_name + " · TURN A KNOB TO MAKE IT YOURS", 1800);
    return;
  }
  if (list_.mode == ListState::Mode::Presets) {
    if (id == "+" && chain_locks_) {
      std::string stem = files::free_name(files::presets_dir(), "CHAIN-", ".chain");
      preset_was_.reset();
      chain_locks_.reset();
      open_name(Naming::What::SaveChain, stem.substr(0, stem.rfind('.')), "");
      return;
    }
    if (id == "+") {
      std::string stem(e_.track(t_).lane[static_cast<size_t>(preset_pos_)]->id());
      for (char& ch : stem) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
      stem = files::free_name(files::presets_dir(), stem.substr(0, stem.find('.')) + "-", ".preset");
      preset_was_.reset();
      open_name(Naming::What::SavePreset, stem.substr(0, stem.rfind('.')), "");
      return;
    }
    const std::string name = list_.items[i];
    const bool first = preset_was_ && !preset_was_->devices.empty() && preset_was_->devices[0].id == "empty";
    if (chain_locks_) {
      list_ = ListState{};
      keep_preset();
      view_ = View::Effects;
      land_on_effects();
      say(i == 0 ? "NO EFFECTS" : name + " · IT'S YOURS TO CHANGE · SHIFT + − GOES BACK", 1800);
      return;
    }
    const bool whole = list_.title != "PRESETS";  // picked by kind (BASSES, KITS...): a sound of its own
    list_ = ListState{};
    keep_preset();
    if (first || (whole && preset_pos_ == 0)) sound_first();
    say(name + (first ? " · THE PADS PLAY IT · SEQ: STEPS" : " · SHIFT + − GOES BACK"), 1800);
    return;
  }
  if (id.size() > 1 && id[0] == '!') {  // a file that can't be loaded: say which line, and stay in the list
    for (const auto& en : modules::Library::get().entries())
      if (en.file == id.substr(1)) say((en.problem.line ? "LINE " + std::to_string(en.problem.line) + ": " : "") + en.problem.text, 6000);
    return;
  }
  if (list_.mode == ListState::Mode::Recover) { list_ = ListState{}; recover(id); return; }
  if (list_.mode == ListState::Mode::Pads) { const std::string name = list_.items[i]; list_ = ListState{}; end_pads(true); say(name + " · AMOUNT IS K3, FOR ONE PAD AT A TIME", 1800); return; }
  if (id == "CHAINS") { open_chains(); return; }
  if (list_.mode == ListState::Mode::Export) { list_ = ListState{}; g.unlock(); if (id == "stop") export_stop_ = true; else if (!id.empty()) start_export(id); return; }
  if (list_.mode == ListState::Mode::Power) { list_ = ListState{}; if (!id.empty()) off_ = quit_ = true; return; }
  if (list_.mode == ListState::Mode::Menu) { list_ = ListState{}; g.unlock(); menu_select(static_cast<int>(i)); return; }
  if (id == "STOCKFX") { say("AKAI'S PLUGINS RUN ONLY IN THE STOCK APP · SHIFT+STOP 1 S QUITS TO IT", 2600); return; }
  if (id == "SD") { say("SD CARD ACCESS IS THE STOCK APP'S · QUIT WITH SHIFT+STOP 1 S, THEN MENU › SD CARD ACCESS", 3000); return; }
  if (list_.flags[i] & 2) { say("NOT ENOUGH DSP · " + std::to_string(params::kBudget - e_.project_cost()) + "% LEFT"); return; }
  auto& tr = e_.track(t_);
  auto mode = list_.mode;
  list_ = ListState{};
  switch (mode) {
    case ListState::Mode::Source: case ListState::Mode::Insert:
      if (id[0] == '?') { open_kind(id.substr(1)); return; }
      if (id == "REMOVE") { erase_lane(pos_); break; }
      if (id[0] == '#') { put_drum(id.substr(1)); break; }
      if (id.size() > 1 && id[0] == '=') {  // a .syn that begins FROM: the engine, with its settings
        for (const auto& en : modules::Library::get().entries()) if (en.preset && en.file == id.substr(1)) { apply_preset(*en.preset, pos_); if (pos_ == 0) sound_first(); say("LOADED " + en.preset->name); break; }
        break;
      }
      if (id == "empty" && pos_ == 0) { g.unlock(); clear_track(); return; }  // no sound is no track: its steps would only surprise whatever comes next
      page_.erase(std::to_string(t_) + " " + id);  // chosen anew: its first page
      if (pos_ == 0 && dsp::cuts_samples(id) && !tr.tape.empty()) {  // an engine that cuts samples, on a track with a loop on its tape: that's what it's for
        const auto loop = tr.tape.audio;
        keep_track("TAPE TO SLICES");
        let_go_of_step();
        if (!e_.replace(t_, 0, id)) { undo_.pop_back(); say("NOT ENOUGH DSP"); break; }
        tr.source()->set_sample(loop);
        e_.clear_tape(t_); undo_.back().tape = true;
        sound_first();
        say("THE LOOP ON THE TAPE IS IN " + std::string(params::find(id)->name) + " NOW · SHIFT + − UNDOES", 2800);
        break;
      }
      if (e_.replace(t_, pos_, id)) {
        if (auto* d = pos_ == 0 ? tr.source() : nullptr; d && e_.key_root >= 0)
          if (const int ri = params::param_index(d->spec(), "ROOT"); ri >= 0) d->set(ri, static_cast<float>(e_.key_root) / static_cast<float>(d->spec().params[ri].count - 1));
        if (pos_ == 0) sound_first();
        say("LOADED " + std::string(params::find(id)->name) + (pos_ != 0 || !step_sequenced() ? "" : e_.has_steps(tr) ? " · THE OLD STEPS PLAY IT · ERASE + SEQ CLEARS THEM" : " · THE PADS PLAY IT · SEQ: STEPS"), 2200);
      }
      break;
    case ListState::Mode::Add:
      fx_add_ = false;
      if (e_.add(t_, id, add_at_)) {
        const int n = static_cast<int>(tr.lane.size());
        pos_ = add_at_ >= 1 && add_at_ < n ? add_at_ : n - 1;
        const std::string before = pos_ > 0 ? std::string(tr.lane[static_cast<size_t>(pos_ - 1)]->spec().name) : "";
        say("ADDED " + std::string(params::find(id)->name) + " AFTER " + before + " · HOLD ITS PAD, TAP ANOTHER TO MOVE IT", 1800);
      }
      add_at_ = -1;
      break;
    case ListState::Mode::Browser: {
      view_ = prev_view_;
      const bool to_second = load_to_ == 3 && tr.second();
      auto* s = to_second ? tr.second() : tr.source();
      if (id.empty()) break;
      if (load_to_ >= kSlot) {
        const int where = (load_to_ - kSlot) / 1000, k = (load_to_ - kSlot) % 1000, t = t_;
        const std::string into = load_name(load_to_);
        const size_t used = files::memory_in_use(e_);
        g.unlock();
        auto got = files::prepare_sample(id, false, files::kMemoryBudget > used ? files::kMemoryBudget - used : 0, 0);
        g.lock();
        if (where >= static_cast<int>(e_.track(t).lane.size()) || k >= e_.track(t).lane[static_cast<size_t>(where)]->slots()) break;  // it changed while the file was read
        if (!got.sample) { say("LOAD FAILED: " + got.error, 2500); break; }
        auto* into_it = e_.track(t).lane[static_cast<size_t>(where)].get();
        auto* st = dynamic_cast<dsp::Strike*>(into_it);
        const bool was_one = st && st->sampled(k);
        into_it->put_slot(k, got.sample);
        if (st) {  // a drum: its knobs stay as they are if it was a sample already
          if (!was_one) st->fit(k);
          st->select(k); strike_row_ = k;
          say(id.substr(id.rfind('/') + 1) + " → " + into + (was_one ? "" : " · MODEL GOES BACK TO THE SYNTH"), 2200);
          break;
        }
        const int next = load_first();
        const bool more = next >= kSlot && next != load_to_ && fresh_slot(next);
        say(id.substr(id.rfind('/') + 1) + " → " + into + (more ? " · SAMPLE SELECT: " + load_name(next) + " NEXT" : ""), 2200);
        break;
      }
      if (load_to_ != 0 && !to_second) { g.unlock(); load_to(id); return; }
      const bool fresh = !to_second && s && s->id() == "empty";
      if (fresh) { if (!e_.replace(t_, 0, "sampler")) { say("NOT ENOUGH DSP FOR A SAMPLER"); break; } s = tr.source(); pos_ = 0; }
      if (!s || !s->uses_sample()) { say("THIS ENGINE TAKES NO SAMPLES"); break; }
      // the budget counts what's loaded now, minus what this load replaces
      const size_t used = files::memory_in_use(e_) - s->memory_bytes();
      const size_t free_bytes = files::kMemoryBudget > used ? files::kMemoryBudget - used : 0;
      const bool stream = s->id() == "stream";
      g.unlock();  // reading the card can take a while; don't hold the audio thread up
      auto* lp = dynamic_cast<dsp::Looper*>(s);
      const double max_s = lp ? lp->tape_seconds() : 0;  // LOOPER keeps its first TAPE seconds
      auto got = files::prepare_sample(id, stream, free_bytes, max_s);
      g.lock();
      s = to_second ? tr.second() : tr.source();  // the lane may have changed while the file was read
      if (!s || !s->uses_sample()) break;
      const std::string name = id.substr(id.rfind('/') + 1);
      if (got.disk && s->set_disk(got.disk)) { sound_first(); say("STREAMING " + name + " FROM THE CARD", 1800); break; }
      if (!got.sample) { say("LOAD FAILED: " + got.error, 2500); break; }
      s->set_sample(got.sample);
      sound_first();
      const size_t left = files::kMemoryBudget - std::min(files::kMemoryBudget, files::memory_in_use(e_));
      if (fresh) { say("LOADED " + name + " · THE PADS PLAY IT · SEQ: STEPS", 2200); break; }
      say(got.trimmed ? "LOADED THE FIRST " + params::format(lp->spec().params[params::param_index(lp->spec(), "TAPE")], params::to_norm(lp->spec().params[params::param_index(lp->spec(), "TAPE")], static_cast<float>(max_s))) + " OF " + name + " · TAPE" : "LOADED " + name + " · " + std::to_string(left >> 20) + " MB FREE", got.trimmed ? 2200 : 1500);
      break;
    }
    case ListState::Mode::Tuning: case ListState::Mode::Table: {
      if (id.empty()) break;
      const bool scl = mode == ListState::Mode::Tuning;
      const std::string name = id.substr(id.rfind('/') + 1);
      g.unlock();  // the card, and then a second or so of sums for a wavetable
      std::string err;
      if (working()) return;
      const bool ok = scl ? files::load_tuning(e_, id, &err) : files::load_table(e_, id, &err);
      g.lock();
      if (!ok) { say(name + ": " + err, 4000); break; }
      auto* d = e_.track(t_).source();  // the track I'm on plays it, if it can
      int pi = -1;
      for (const char* label : {scl ? "TUNING" : "TABLE A", scl ? "TUNING" : "TABLE"}) if (d && pi < 0) pi = params::param_index(d->spec(), label);
      if (pi >= 0) {
        const auto& ps = d->spec().params[pi];
        for (int k = 0; k < ps.count; ++k) if (std::string_view(ps.names[k]) == "USER") { begin_edit(d); d->set(pi, static_cast<float>(k) / static_cast<float>(ps.count - 1)); }
      }
      say((scl ? "TUNING · " : "WAVETABLE · ") + name + (pi >= 0 ? "" : scl ? " · IT'S USER ON LATTICE, WAVETABLE AND SWARM" : " · IT'S USER ON WAVETABLE AND SWARM"), 2500);
      break;
    }
    case ListState::Mode::Project: {
      view_ = prev_view_;
      std::string err;
      if (id == "+") { open_name(Naming::What::SaveProject, files::free_name(files::projects_dir(), "PROJECT-", ""), ""); }
      else if (id == "=") { g.unlock(); save_project_as(project_); }
      else {
        if (working()) return;
        bool ok = files::load_project(e_, id, &err);
        page_.clear(); pos_ = 0;
        undo_.clear(); redo_.clear(); edit_target_ = nullptr;
        if (ok) { project_ = id; while (!project_.empty() && project_.back() == '/') project_.pop_back(); }
        say(ok ? "LOADED " + id + (err.empty() ? "" : " · " + err) : "LOAD FAILED: " + err, err.empty() ? 2500 : 4500);
      }
      break;
    }
    case ListState::Mode::None: case ListState::Mode::Menu: case ListState::Mode::Settings: case ListState::Mode::Presets: case ListState::Mode::Main: case ListState::Mode::Recover: case ListState::Mode::Power: case ListState::Mode::Export: case ListState::Mode::Name: case ListState::Mode::Pads: break;
  }
}

// EFFECTS: a slot pad selects that position (pad 1 is the engine). The pad after the
// last effect adds one; holding a slot and tapping another moves it there.
void App::effects_slot(int p) {
  auto& tr = e_.track(t_);
  const int n = static_cast<int>(tr.lane.size());
  mod_edit_ = false; mod_steps_ = false;
  if (p >= n) {
    if (p == n && e_.has_room(t_)) { add_at_ = std::clamp(pos_ + 1, tr.second() ? 2 : 1, n); open_list(ListState::Mode::Add); }  // straight after the selected slot
    else say(e_.has_room(t_) ? "EMPTY · THE NEXT PAD ADDS AN EFFECT" : "FOUR EFFECTS IS THE MOST · ERASE + ITS PAD TAKES ONE OUT");
    return;
  }
  if (erase_) { erase_lane(p); return; }
  pos_ = p;
  for (auto& k : knob_) k = Pickup{};
}

void App::erase_lane(int p) {
  auto& tr = e_.track(t_);
  pos_ = p;
  if (p == 0) { say("THE ENGINE STAYS · A PUSH SWAPS IT"); return; }
  auto* d = tr.lane[static_cast<size_t>(p)].get();
  std::string name = d->spec().name;
  e_.remove(t_, p);
  pos_ = p - 1;
  if (e_.fx_count(t_) == 0) land_on_effects();
  else if (pos_ == 0 || (pos_ == 1 && e_.track(t_).second())) ++pos_;  // the next one along, rather than the sound
  for (auto& k : knob_) k = Pickup{};
  say("REMOVED " + name);
}

void App::copy_paste() {
  auto g = e_.lock();
  if (view_ != View::Sound && view_ != View::Effects) {  // in other views, COPY takes the focused track's pattern
    static engine::Pattern clip_pattern;
    static bool have = false;
    if (!have) { clip_pattern = e_.track(t_).pattern; have = true; say("COPIED PATTERN " + std::to_string(t_ + 1)); }
    else { keep_steps("PASTE"); e_.track(t_).pattern = clip_pattern; have = false; say("PASTED PATTERN → " + std::to_string(t_ + 1)); }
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
  if (s && s->kind != params::DeviceKind::Source && e_.add(t_, clip_.id)) {
    auto& tr = e_.track(t_);
    auto* nd = tr.lane.back().get();
    for (int k = 0; k < nd->count(); ++k) nd->set(k, clip_.v[static_cast<size_t>(k)]);
    pos_ = static_cast<int>(tr.lane.size()) - 1;
    clip_.full = false;
    say("PASTED " + std::string(s->name) + " AT THE END");
    return;
  }
  say("PASTE: FOCUS " + std::string(s ? s->name : "?") + (s && s->kind != params::DeviceKind::Source ? " OR A TRACK WITH ROOM" : ""));
}

/* ---------------------------------------------------------------- pads */

// PAD TOUCH: LIGHT gets a hard hit or a full lean out of less force, FIRM asks for more.
float App::touch_curve(int value) const {
  const float x = std::clamp(static_cast<float>(value) / 127.0f, 0.0f, 1.0f);
  return pad_touch_ == 0 ? std::pow(x, 0.55f) : pad_touch_ == 2 ? std::pow(x, 1.6f) : x;
}

void App::pad(int p, bool down, int value, int64_t now) {
  const float vel = full_level_ ? 1.0f : std::max(0.05f, touch_curve(value));
  if (!down && perform_on_[static_cast<size_t>(p - 1)]) { let_go_of_perform(p); return; }  // whatever screen I'm on by now
  if (!down && fx_pad_[static_cast<size_t>(p - 1)]) { fx_pad_[static_cast<size_t>(p - 1)] = false; effects_pad(p, false); return; }
  if (!down && shift_job_ == p) {  // SHIFT + pad does what's printed under it when the pad's let go: some of those jobs open screens
    shift_job_ = 0;
    if (whole(shift_job_at_, now) && turned_at_ < shift_job_at_) shift_pad(p);
    else ++phantoms_["SHIFT + pad, not a whole press"];
    return;
  }
  if (down && shift() && !(shift_turned_ && pads_play())) {
    if (guard_ && now < quiet_at_) { say("IGNORED SHIFT + PAD " + std::to_string(p) + " · A KNOB WAS TURNING", 1200); return; }
    shift_job_ = p; shift_job_at_ = now;
    return;
  }
  const bool ends = !down && held_notes_[static_cast<size_t>(p - 1)] != -9999;  // whatever screen it was played on, and whatever's open now
  if (help_ && !ends) { if (down) explain("P" + std::to_string(p), "PAD " + std::to_string(p)); return; }
  if (down && bank_held(now)) {  // PAD BANK + pad: jump to a track (or a scene bank)
    bank_used_ = true; bank_at_ = now;
    if (view_ == View::Scene && p <= 8) { scene_bank_ = p - 1; say(std::string("SCENE BANK ") + "ABCDEFGH"[scene_bank_]); }
    else if (view_ != View::Scene && p <= 4) { set_track(p - 1); bank_to_sound(); }
    return;
  }
  if (!down && view_ != View::Sound && held_notes_[static_cast<size_t>(p - 1)] != -9999) {
    sound_pad(p, false, 0);
    auto g = e_.lock();
    if (writing() && !e_.playing() && !any_note_held()) write_down();
    return;
  }  // played on another screen: it still ends here
  if (view_ == View::Browser && list_.mode == ListState::Mode::Browser) {  // choosing a file for a drum: its pad says which, and plays it
    auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source());
    if (!st || !down) return;
    auto g = e_.lock();
    st->select((p - 1) % 8); strike_row_ = (p - 1) % 8;
    load_to_ = kSlot + strike_row_;
    st->note_on(p - 1, vel); st->note_off(p - 1);
    say("INTO " + load_name(load_to_), 900);
    return;
  }
  switch (view_) {
    case View::Sound:
      if (down && erase_ && e_.track(t_).source()->id() != "empty" && !runs_free_now()) { clear_note(p); break; }
      sound_pad(p, down, vel);
      break;
    case View::Effects:
      if (mod_steps_ && p <= 12) { mod_seq_pad(p, down, vel); break; }
      if (down && fx_down_ && !held_for_pads(false, fx_at_, now)) fx_down_ = false;
      if (down && fx_down_) { fx_at_ = now - 12; fx_used_ = fx_pad_[static_cast<size_t>(p - 1)] = true; effects_pad(p, true); break; }  // KNOB FX held: the chain and the modulators
      if (down && erase_) { clear_note(p); break; }
      sound_pad(p, down, vel);  // the pads play here too, so I can hear what I turn
      break;
    case View::Scene: scene_pad(p, down); break;
    case View::Perform: if (down) { perform_on_[static_cast<size_t>(p - 1)] = flex_page_ ? 2 : 1; perform_t_ = t_; perform_pad(p, true, vel); } break;  // the release is let_go_of_perform's
    case View::Mix: mix_pad(p, down); break;
    case View::Record: record_pad(p, down); break;
    case View::Step:
      if (down && borrowed(now)) {  // SAMPLE held: the pads are the sound's, for picking what the steps write
        taps_[static_cast<size_t>(Button::Sample)].at = now - 12;
        sound_pad(p, true, vel);
        auto g = e_.lock();
        if (auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source())) strike_row_ = st->selected();
        break;
      }
      if (down && !erase_ && writing()) {
        auto g = e_.lock();
        auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source());
        const int note = st ? ((keys_note(p) % 16) + 16) % 16 : 0;
        if (!any_note_held()) { write_hits_.fill(0); write_press_.clear(); press_now_.fill(0); }
        write_hits_[static_cast<size_t>(note)] = vel;
        if (e_.track(t_).source()->id() == "stretch") { g.unlock(); step_pad(p, down); break; }  // it has no notes: its steps are hits
        g.unlock();
        sound_pad(p, true, vel);
        g.lock();
        if (st) strike_row_ = st->selected();
        break;
      }
      step_pad(p, down);
      break;
    default: break;
  }
}

void App::let_go_of_perform(int p) {
  auto g = e_.lock();
  auto& what = perform_on_[static_cast<size_t>(p - 1)];
  if (what == 2) { if (e_.flex_mode() == p) e_.flex(engine::Engine::kFlexOff); }
  else if (p <= 12) { if (!latch_) e_.macros()[static_cast<size_t>(p - 1)].value = 0; }
  else if (auto* s = e_.track(perform_t_).source(); s && !(p == 16 && runs_free_now()) && std::string(s->action_label(p - 13)) != "—") s->action(p - 13, false, 0);
  what = 0;
}

void App::pad_pressure(int p, int value) {
  const float pr = touch_curve(value);
  auto g = e_.lock();
  press_now_[static_cast<size_t>(p - 1)] = static_cast<uint8_t>(std::lround(pr * 127));
  if ((view_ == View::Sound || view_ == View::Effects || view_ == View::Step) && held_notes_[static_cast<size_t>(p - 1)] != -9999) e_.pressure(t_, held_notes_[static_cast<size_t>(p - 1)], pr);
  if (view_ == View::Perform && !flex_page_) {
    if (p <= 12) e_.macros()[static_cast<size_t>(p - 1)].value = latch_ ? std::max(e_.macros()[static_cast<size_t>(p - 1)].value, pr) : pr;
    else if (auto* s = e_.track(t_).source()) s->pressure(0, pr);
  }
}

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
    // start: a new file in MAGPIE/samples, named for the track and numbered
    const std::string dir = files::sd_root() + "/MAGPIE/samples";
    std::string path;
    for (int n = 1; n < 10000; ++n) {
      char b[48]; std::snprintf(b, sizeof b, "/TAKE-T%d-%03d.wav", t_ + 1, n);
      struct stat sb {};
      if (::stat((dir + b).c_str(), &sb) != 0) { path = dir + b; break; }
    }
    g.unlock();
    ::mkdir((files::sd_root() + "/MAGPIE").c_str(), 0755); ::mkdir(dir.c_str(), 0755);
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

}  // namespace magpie
