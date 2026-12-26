// Settings pages, the MENU, RECALL and the settings file.
//
//   MIDI CONFIG   SHIFT + pad 8      ports, channels, notes out, clock, thru, program
//                                    change, MIDI LEARN, knob and fader takeover
//   INPUT CONFIG  SHIFT + SAMPLE     which inputs, gain, monitoring
//   METRONOME     SHIFT + TAP TEMPO  click, level, count-in, rec quantize
//   MENU          SHIFT + ENCODER PUSH: every SHIFT job by name, HELP first, so
//                 nothing on this panel is reachable only by a pad
//
// A settings page is a list: the ENCODER (or −/+) picks a line, K1 sets it directly,
// push or B3 steps it on, B2 steps it back, B1 closes. Every change is saved to
// MAGPIE/settings.txt on the card at once.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "dsp/sources.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"

namespace magpie {

namespace {
std::string settings_path() { return files::sd_root() + "/MAGPIE/settings.txt"; }

struct MenuItem { const char* label; const char* how; int code; };  // code: 1-16 a SHIFT pad, 100+ the rest
constexpr MenuItem kMenu[] = {
    {"HELP", "S+PUSH", 100},       {"MIDI CONFIG", "S+PAD 8", 101},   {"INPUT CONFIG", "S+SAMPLE", 102},
    {"TEXT AND TOUCH", "", 121}, {"METRONOME", "S+TAP", 103},   {"FLEX BEAT", "S+PAD FX", 104},    {"TOUCH", "SOUND, B1", 108}, {"SECOND SOUND", "SOUND, B1x2", 112}, {"LEAN: PRESSURE", "SOUND, B1x3", 113}, {"ENVELOPE", "SOUND, B1x4", 117}, {"EQ: THIS SOUND", "SOUND, B1x5", 127}, {"EQ: THE WHOLE MIX", "MUTE, B1x2", 128}, {"MAIN PRESETS", "MUTE, B2, B3", 129}, {"OTT", "MUTE, B1", 130}, {"PRESS TO TAPE", "LOOP x2", 109}, {"LIFT FROM TAPE", "SMP REC,B2", 110}, {"RECALL", "S+SMP REC", 105},
    {"CONTINUE", "S+PLAY", 106},   {"UNMUTE ALL", "S+MUTE", 107},     {"SCALE", "16 LEVELS,K2", 126}, {"FULL LEVEL", "S+PAD 1", 1},
    {"PATTERN ÷2", "S+PAD 2", 2},  {"PATTERN ×2", "S+PAD 3", 3},      {"COUNT-IN", "S+PAD 4", 4},
    {"MAIN COMPRESSOR", "S+PAD 5", 5}, {"HALF SPEED", "S+PAD 6", 6},  {"DOUBLE SPEED", "S+PAD 7", 7},
    {"FADER JOB", "S+PAD 9", 9},   {"REC QUANTIZE", "S+PAD 10", 10}, {"REC LENGTH", "S+TAP", 103}, {"STEPS FOLLOW", "S+TAP", 103}, {"SOUND TO ALL SCENES", "SEQ,S+B2", 111},  {"RESAMPLE", "S+PAD 11", 11},
    {"SOUND TO FILE", "", 131}, {"TAPE TO KIT", "RECORD,S+B3", 132}, {"SLICES TO STEPS", "", 137}, {"EXPORT THE SONG", "", 136}, {"RECORD THE SONG", "S+SEQ REC", 133}, {"STEMS", "", 134},      {"SONG", "S+PAD 12", 12},      {"TRIM", "S+PAD 13", 13},          {"TIME CORRECT", "S+PAD 14", 14},
    {"WARP", "S+PAD 15", 15},      {"PROJECT", "S+PAD 16", 16},          {"PRESETS", "S+B3", 114},     {"YOUR TUNINGS", "", 118}, {"YOUR WAVETABLES", "", 119}, {"READ MODULES AGAIN", "", 115}, {"MEASURE DSP", "", 120}, {"SOUND CORES: 1 OR 3", "", 138}, {"COMPARE CORES", "", 139},
    {"CLEAR TRACK", "ERASE+BANK", 124}, {"CLEAR STEPS", "ERASE+SEQ", 125}, {"SCENES", "SEQ AGAIN", 122}, {"STEP EDIT", "S+SEQ", 123}, {"SWITCH OFF", "POWER", 135}, {"BACK TO AKAI'S OS", "HOLD S+STOP", 116},
};
}  // namespace

std::vector<App::Setting> App::settings(Page p) {  // engine lock held
  std::vector<Setting> out;
  auto choice = [&](std::string label, std::vector<std::string> names, std::function<int()> get, std::function<void(int)> set) {
    out.push_back({std::move(label), static_cast<int>(names.size()), std::move(get), std::move(set), [names](int v) { return names[static_cast<size_t>(std::clamp(v, 0, static_cast<int>(names.size()) - 1))]; }});
  };
  auto action = [&](std::string label, std::function<std::string(int)> text, std::function<void(int)> run) {
    out.push_back({std::move(label), 0, [] { return 0; }, std::move(run), std::move(text)});
  };
  const std::vector<std::string> takeover = {"CATCH", "SCALED", "INSTANT"};
  switch (p) {
    case Page::Midi: {
      {  // the three groups, then every port by its own name: which name is which jack isn't documented
        std::vector<std::string> names = {"TRS JACKS", "USB", "BOTH"};
        for (const auto& n : midi_.port_names) names.push_back(n);
        if (midi_.port == 3 && std::find(names.begin() + 3, names.end(), midi_.port_name) == names.end()) names.push_back(midi_.port_name);  // chosen, not plugged in
        choice("PORT", names,
               [this, names] { return midi_.port < 3 ? midi_.port : static_cast<int>(std::find(names.begin() + 3, names.end(), midi_.port_name) - names.begin()); },
               [this, names](int v) { midi_.port = std::min(v, 3); midi_.port_name = v >= 3 ? names[static_cast<size_t>(v)] : ""; });
      }
      choice("MIDI IN", {"PER TRACK", "ALL → FOCUS"}, [this] { return midi_.all_to_focus ? 1 : 0; }, [this](int v) { midi_.all_to_focus = v; });
      std::vector<std::string> chans;
      for (int c = 1; c <= 16; ++c) chans.push_back("CH " + std::to_string(c));
      for (int t = 0; t < engine::kTracks; ++t)
        choice("TRACK " + std::to_string(t + 1), chans, [this, t] { return e_.midi.channel[static_cast<size_t>(t)]; }, [this, t](int v) { e_.midi.channel[static_cast<size_t>(t)] = v; });
      choice("NOTES OUT", {"OFF", "PLAYED", "ALL"}, [this] { return e_.midi.notes_out; }, [this](int v) { e_.midi.notes_out = v; });
      choice("SYNC IN", {"OFF", "MIDI CLOCK", "MTC"}, [this] { return e_.midi.clock_in; }, [this](int v) { e_.midi.clock_in = v; });
      choice("SYNC OUT", {"OFF", "MIDI CLOCK", "MTC"}, [this] { return e_.midi.clock_out; }, [this](int v) { e_.midi.clock_out = v; });
      choice("MIDI THRU", {"OFF", "ON"}, [this] { return midi_.thru ? 1 : 0; }, [this](int v) { midi_.thru = v; });
      choice("PROGRAM CHANGE", {"OFF", "SCENES"}, [this] { return midi_.program_change ? 1 : 0; }, [this](int v) { midi_.program_change = v; });
      action("MIDI LEARN", [this](int) { return midi_.learning() ? std::string("TURN A KNOB") : std::to_string(midi_.bindings().size()) + " LEARNED"; },
             [this](int) {
               if (midi_.learning()) { midi_.cancel_learn(); say("LEARN OFF"); return; }
               midi_.arm_learn();
               list_ = ListState{};  // back to the screen, so a knob can be turned
               say("LEARN · TURN A KNOB, THEN MOVE A CONTROLLER", 2500);
             });
      action("FORGET LEARNED", [](int) { return std::string("DO IT"); }, [this](int) { midi_.clear_bindings(); say("FORGOT EVERY LEARNED CONTROLLER"); });
      choice("KNOB TAKEOVER", takeover, [this] { return static_cast<int>(take_knobs_); }, [this](int v) { take_knobs_ = static_cast<Takeover>(v); for (auto& k : knob_) k = Pickup{}; });
      choice("FADER TAKEOVER", takeover, [this] { return static_cast<int>(take_fader_); }, [this](int v) { take_fader_ = static_cast<Takeover>(v); fader_pick_ = Pickup{}; });
      break;
    }
    case Page::Input: {
      choice("INPUT", {"STEREO", "LEFT", "RIGHT", "L+R MONO"}, [this] { return e_.input_mode; }, [this](int v) { e_.input_mode = v; });
      std::vector<std::string> gains;
      for (int g = -12; g <= 24; ++g) gains.push_back((g > 0 ? "+" : "") + std::to_string(g) + " dB");
      choice("GAIN", gains, [this] { return static_cast<int>(std::lround(e_.input_gain_db)) + 12; }, [this](int v) { e_.input_gain_db = static_cast<float>(v - 12); });
      for (int t = 0; t < engine::kTracks; ++t)
        choice("MONITOR " + std::to_string(t + 1), {"OFF", "ON"}, [this, t] { return e_.track(t).mix.monitor ? 1 : 0; }, [this, t](int v) { e_.track(t).mix.monitor = v; });
      break;
    }
    case Page::Ease: {
      choice("TEXT SIZE", {"NORMAL", "LARGE"}, [this] { return large_ ? 1 : 0; }, [this](int v) { large_ = v; });
      choice("PAD TOUCH", {"LIGHT", "NORMAL", "FIRM"}, [this] { return pad_touch_; }, [this](int v) { pad_touch_ = v; });
      choice("SCREEN READER", {"OFF", "ON"}, [this] { return midi_.speak ? 1 : 0; }, [this](int v) { midi_.speak = v; speaker_.from_the_top(); });
      break;
    }
    case Page::Metronome: {
      choice("CLICK", {"OFF", "ON"}, [this] { return e_.metronome ? 1 : 0; }, [this](int v) { e_.metronome = v; });
      std::vector<std::string> lv;
      for (int l = 0; l <= 10; ++l) lv.push_back(std::to_string(l * 10) + "%");
      choice("LEVEL", lv, [this] { return static_cast<int>(std::lround(e_.metro_level * 10)); }, [this](int v) { e_.metro_level = static_cast<float>(v) / 10.0f; });
      choice("COUNT-IN", {"OFF", "1 BAR"}, [this] { return count_in_ ? 1 : 0; }, [this](int v) { count_in_ = v; });
      choice("REC LENGTH", {"AUTO", "PATTERN", "AS PLAYED"}, [this] { return e_.rec_length; }, [this](int v) { e_.rec_length = v; });
      choice("STEMS", {"OFF", "FINISHED", "PLAIN"}, [this] { return stems_on_; }, [this](int v) { stems_on_ = v; });
      choice("STEPS FOLLOW", {"OFF", "ALWAYS", "AFTER 2 S", "AFTER 4 S", "AFTER 8 S"}, [this] { return follow_; }, [this](int v) { follow_ = v; });
      choice("NEW TRACKS", {"NO EFFECTS", "CLASSIC FOUR"}, [] { return engine::Engine::classic_tracks ? 1 : 0; }, [this](int v) { engine::Engine::classic_tracks = v; e_.dress_tracks(); if (view_ == View::Effects) land_on_effects(); });
      choice("REC QUANTIZE", {"OFF", "ON"}, [this] { return e_.rec_quantize ? 1 : 0; }, [this](int v) { e_.rec_quantize = v; });
      break;
    }
  }
  return out;
}

void App::open_settings(Page p) {
  auto g = e_.lock();
  page_open_ = p;
  list_ = ListState{};
  list_.mode = ListState::Mode::Settings;
  list_.title = p == Page::Midi ? "MIDI CONFIG" : p == Page::Ease ? "TEXT AND TOUCH" : p == Page::Input ? "INPUT CONFIG" : "METRONOME";
  refresh_settings();
  for (auto& k : knob_) k = Pickup{};
}

// The button that opened a page of settings closes it too.
void App::toggle_settings(Page p) {
  if (list_.mode == ListState::Mode::Settings && page_open_ == p) { auto g = e_.lock(); list_ = ListState{}; midi_.cancel_learn(); return; }
  open_settings(p);
}

void App::refresh_settings() {  // engine lock held
  const auto ss = settings(page_open_);
  list_.items.clear(); list_.notes.clear(); list_.ids.clear(); list_.flags.clear();
  for (const auto& st : ss) {
    list_.items.push_back(st.label);
    list_.notes.push_back(st.text(st.get()));
    list_.ids.push_back(st.label);
    list_.flags.push_back(0);
  }
  list_.index = std::clamp(list_.index, 0, std::max(0, static_cast<int>(list_.items.size()) - 1));
}

void App::settings_step(int dir) {  // engine lock held
  auto ss = settings(page_open_);
  if (ss.empty()) return;
  auto& st = ss[static_cast<size_t>(list_.index)];
  if (st.count == 0) { st.set(0); if (list_.mode == ListState::Mode::Settings) refresh_settings(); save_settings(); return; }
  const int v = ((st.get() + dir) % st.count + st.count) % st.count;
  st.set(v);
  refresh_settings();
  say(st.label + " · " + st.text(v), 900);
  save_settings();
}

void App::settings_knob(float pos01) {  // engine lock held
  auto ss = settings(page_open_);
  if (ss.empty()) return;
  auto& st = ss[static_cast<size_t>(list_.index)];
  if (st.count == 0) return;
  const int v = std::clamp(static_cast<int>(pos01 * static_cast<float>(st.count)), 0, st.count - 1);
  if (v == st.get()) return;
  st.set(v);
  refresh_settings();
  save_settings();
}

void App::open_menu() {
  auto g = e_.lock();
  list_ = ListState{};
  list_.mode = ListState::Mode::Menu;
  list_.title = "S = SHIFT";
  for (const auto& m : kMenu) { list_.items.push_back(m.label); list_.notes.push_back(m.how); list_.ids.push_back(m.label); list_.flags.push_back(0); }
}

void App::menu_select(int i) {
  if (i < 0 || i >= static_cast<int>(std::size(kMenu))) return;
  const int code = kMenu[i].code;
  if (code <= 16) { shift_pad(code); return; }
  switch (code) {
    case 100: help_ = true; help_hit_.clear(); help_title_.clear(); help_body_.clear(); say("HELP ON · PRESS ANYTHING"); break;
    case 101: open_settings(Page::Midi); break;
    case 102: open_settings(Page::Input); break;
    case 103: open_settings(Page::Metronome); break;
    case 121: open_settings(Page::Ease); break;
    case 122: if (view_ != View::Scene) set_view(View::Scene); break;
    case 123: open_steps(true); break;
    case 124: clear_track(); break;
    case 125: clear_steps(); break;
    case 126: { if (view_ != View::Sound) set_view(View::Sound); levels_type_ = 0; if (!levels_ || panel_ != Panel::Levels) toggle_panel(Panel::Levels); break; }
    case 104: if (view_ != View::Perform) set_view(View::Perform); flex_page_ = true; say("FLEX BEAT · HOLD PADS 1-8 · OR PUSH", 1200); break;
    case 105: recall_take(); break;
    case 106: { auto g = e_.lock(); e_.resume(); say("CONTINUE", 700); break; }
    case 107: { auto g = e_.lock(); for (int t = 0; t < engine::kTracks; ++t) { e_.track(t).mix.mute = false; e_.track(t).mix.solo = false; } say("UNMUTE ALL"); break; }
    case 108: open_touch(); break;
    case 109: press_tape(); break;
    case 131: sound_to_file(); break;
    case 132: tape_to_kit(); break;
    case 136: open_export(); break;
    case 137: slices_to_steps(); break;
    case 135: power_pressed(); break;
    case 133: { auto g = e_.lock(); if (e_.main_recording()) finish_main_record(g); else if (e_.main_armed) cancel_song_record(g); else { start_song_record(); if (!e_.playing()) e_.stop_main_hold(); say(std::string("MAIN OUT") + (stems_on_ ? " AND STEMS" : "") + (e_.playing() ? " RECORDING" : " ARMED · PLAY STARTS IT, STOP SAVES IT"), 1800); } break; }
    case 134: stems_on_ = (stems_on_ + 1) % 3; save_settings(); say(stems_on_ == 1 ? "FINISHED STEMS · WITH THE MIX'S EQ, OTT AND COMPRESSOR" : stems_on_ == 2 ? "PLAIN STEMS · WITHOUT THE MIX'S EFFECTS" : "STEMS OFF", 2200); break;
    case 110: lift_tape(); break;
    case 114: if (view_ != View::Sound) set_view(View::Sound); { auto g = e_.lock(); pos_ = 0; open_presets(); } break;
    case 115: {
      if (working()) break;
      scan_modules();
      int good = 0, bad = 0;
      for (const auto& en : modules::Library::get().entries()) (en.module || en.preset ? good : bad)++;
      say(std::to_string(good) + " SYNTHS AND EFFECTS FROM FILES" + (bad ? " · " + std::to_string(bad) + " WITH A MISTAKE: SEE THE LIST" : ""), 2000);
      break;
    }
    case 116: quit_ = true; break;  // shutdown() keeps the session first
    case 117: open_envelope(); break;
    case 127: open_eq(); break;
    case 128: case 129: case 130: set_view(View::Mix); { auto g = e_.lock(); mix_page_ = code == 130 ? 3 : 2; if (code == 129) open_main_presets(); } break;
    case 118: case 119: { auto g = e_.lock(); open_list(code == 118 ? ListState::Mode::Tuning : ListState::Mode::Table); break; }
    case 138: {  // not remembered: MAGPIE always starts on one, so if three ever goes wrong, switching off and on is the way out
      if (comparing_ >= 0) { say("COMPARING · WAIT A MOMENT", 1200); break; }
      e_.set_cores(e_.cores() == 1 ? 3 : 1);
      say(e_.cores() == 3 ? "THE TRACKS SHARE THREE CORES NOW · TRYING IT OUT" : "ALL THE SOUND IS ON ONE CORE", 2400);
      break;
    }
    case 139: compare_cores(); break;
    case 120: measuring_ = 0; measured_.clear(); say("MEASURING · THIS TAKES A FEW SECONDS", 1500); break;
    case 113: open_lean(); break;
    case 112: open_second(); break;
    case 111: { auto g = e_.lock(); sound_everywhere(); break; }
    default: break;
  }
}

// RECALL, as on stock: the input is always being kept, so a take you didn't arm is
// still there. The last 25 seconds (leading silence trimmed) land on the focused
// track, saved to the card so the project can find them again. A track whose engine
// takes no sample becomes a SAMPLER.
void App::recall_take() {
  auto g = e_.lock();
  std::vector<float> l, r;
  if (!e_.take_recall(l, r)) { say("RECALL · NOTHING HEARD IN THE LAST 25 S"); return; }
  auto* s = e_.track(t_).source();
  if (s && s->slots()) {}  // a synth from a file: into one of its samples. STRIKE: onto the drum last played
  else if (!s || !s->uses_sample() || s->id() == "stream" || s->id() == "looper") {
    if (!e_.replace(t_, 0, "sampler")) { say("RECALL · NOT ENOUGH DSP FOR A SAMPLER"); return; }
  }
  const int t = t_;
  g.unlock();
  std::string err, path = files::samples_dir() + "/" + files::free_name(files::samples_dir(), "RECALL-T" + std::to_string(t + 1) + "-", ".wav");
  const bool saved = files::save_wav(path, l, r, &err);
  auto smp = std::make_shared<dsp::Sample>();
  smp->l = std::move(l); smp->r = std::move(r);
  if (saved) smp->path = path;
  const double secs = static_cast<double>(smp->frames()) / dsp::kSr;
  g.lock();
  if (auto* now = e_.track(t).source(); now && now->uses_sample()) now->set_sample(smp);
  else if (now && now->slots()) { const int p = load_first(); const int k = p >= kSlot && p < kSlot + 1000 ? p - kSlot : 0; now->put_slot(k, smp); if (auto* st = dynamic_cast<dsp::Strike*>(now); st && !st->sampled(k)) st->fit(k); }
  char b[64];
  std::snprintf(b, sizeof b, "RECALLED %.1f S → TRACK %d%s", secs, t + 1, saved ? "" : " · NOT SAVED");
  say(b, 1800);
}

void App::next_tuning() {  // engine lock held
  auto* s = e_.track(t_).source();
  const int ti = s ? params::param_index(s->spec(), "TUNING") : -1;
  if (ti < 0) { say("TUNINGS: LATTICE, WAVETABLE, SWARM"); return; }
  const int c = s->spec().params[ti].count, cur = params::to_index(s->spec().params[ti], s->get(ti));
  s->set(ti, static_cast<float>((cur + 1) % c) / static_cast<float>(c - 1));
  say(std::string("TUNING ") + params::kTuningNames[(cur + 1) % c]);
}

/* ---------------------------------------------------------------- the settings file */

void App::save_settings() {  // engine lock held
  std::ostringstream o;
  o << "# MAGPIE settings: written by MAGPIE, safe to delete\n";
  o << midi_.to_text();
  o << "takeover2 " << static_cast<int>(take_knobs_) << ' ' << static_cast<int>(take_fader_) << '\n';
  o << "metronome " << e_.metronome << ' ' << e_.metro_level << ' ' << count_in_ << ' ' << e_.rec_quantize << ' ' << e_.rec_length << ' ' << stems_on_ << ' ' << follow_ << '\n';
  o << "newtracks " << engine::Engine::classic_tracks << '\n';
  o << "ease " << large_ << ' ' << pad_touch_ << '\n';
  o << "speak " << midi_.speak << '\n';
  o << "input " << e_.input_mode << ' ' << e_.input_gain_db << '\n';
  (void)files::save_text(settings_path(), o.str());  // no card: the settings last until MAGPIE quits
}

void App::load_settings() {
  FILE* f = std::fopen(settings_path().c_str(), "r");
  if (!f) return;
  std::string text;
  char buf[512];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
  std::fclose(f);
  auto g = e_.lock();
  std::istringstream in(text);
  std::string line;
  midi_.clear_bindings();
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::string key;
    ls >> key;
    if (key == "midi" || key == "port" || key == "learn") midi_.from_text(line);
    else if (key == "takeover2") { int a = 0, b = 0; if (ls >> a >> b) { take_knobs_ = static_cast<Takeover>(std::clamp(a, 0, 2)); take_fader_ = static_cast<Takeover>(std::clamp(b, 0, 2)); } }
    else if (key == "takeover") { int a = 0, b = 0; if (ls >> a >> b) { if (a > 0) take_knobs_ = static_cast<Takeover>(std::min(a, 2)); if (b > 0) take_fader_ = static_cast<Takeover>(std::min(b, 2)); } }  // before SCALED was the default, 0 only meant nobody had chosen
    else if (key == "metronome") { int on = 0, ci = 0, rq = 1; float lv = 0.5f; if (ls >> on >> lv >> ci >> rq) { e_.metronome = on; e_.metro_level = std::clamp(lv, 0.0f, 1.0f); count_in_ = ci; e_.rec_quantize = rq; int len = 0; if (ls >> len) e_.rec_length = std::clamp(len, 0, 2); int st = 0; if (ls >> st) stems_on_ = std::clamp(st, 0, 2); int fo = 3; if (ls >> fo) follow_ = std::clamp(fo, 0, 4); } }
    else if (key == "newtracks") { int c = 0; if (ls >> c) engine::Engine::classic_tracks = c; }
    else if (key == "ease") { int big = 0, feel = 1; if (ls >> big >> feel) { large_ = big; pad_touch_ = std::clamp(feel, 0, 2); } }
    else if (key == "speak") { int on = 0; if (ls >> on) midi_.speak = on; }
    else if (key == "input") { int m = 0; float gdb = 0; if (ls >> m >> gdb) { e_.input_mode = std::clamp(m, 0, 3); e_.input_gain_db = std::clamp(gdb, -12.0f, 24.0f); } }
  }
}

}  // namespace magpie
