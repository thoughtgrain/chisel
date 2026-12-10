// Every view's pads, screen, lights and HELP text.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "dsp/sources.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"
#include "ui/palette.hpp"

namespace chisel {

using surface::Button;
using surface::Level;

namespace {
constexpr const char* kGlyph[4] = {"△", "□", "⬡", "○"};
constexpr uint32_t kWhite = 0xF2F0EA;
constexpr const char* kDivs[] = {"1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "3/16", "1/4", "3/8", "1/2", "1/1", "2/1", "4/1"};
constexpr const char* kModTypes[] = {"WAVE", "RANDOM", "FOLLOW", "ADSR", "SEQ"};
constexpr const char* kShapes[] = {"SIN", "TRI", "SAW", "SQR"};
constexpr const char* kNotes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr int kMinor[7] = {0, 2, 3, 5, 7, 8, 10};

screen::Cell cell(std::string label, std::string value, float bar = -1) { return {std::move(label), std::move(value), bar}; }
std::string db(float v) { char b[16]; if (v <= -59.5f) return "-INF"; std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v)); return b; }
std::string pct(float v) { return std::to_string(static_cast<int>(std::lround(v * 100))); }
std::string bip(float v) { char b[16]; std::snprintf(b, sizeof b, "%+d", static_cast<int>(std::lround(v * 100))); return b; }
bool is_tuned(const dsp::Device* s) { return s && s->tuning() >= 0; }
bool is_slices(const dsp::Device* s) { return s && (s->id() == "stream" || s->id() == "looper" || s->id() == "stretch"); }
}  // namespace

/* ---------------------------------------------------------------- pads, per view */

void App::track_pad(int p, bool down, float vel) {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  if (p <= 4) {  // action pads follow the focused device
    auto* d = dev();
    if (std::string(d->action_label(p - 1)) == "—") return;
    if (d->id() == "strike" && p == 2 && down) { set_view(View::Step); return; }  // STEP opens step edit
    if (p == 1 && down && d->uses_sample() && std::string(d->action_label(0)) == "LOAD") { set_view(View::Browser); open_list(ListState::Mode::Browser); return; }
    if (p == 4 && pos_ == 0 && (d->id() == "looper" || d->id() == "stream")) { if (down) looper_or_stream_rec(d, g); return; }
    d->action(p - 1, down, vel);
    if (down) say(std::string(kGlyph[p - 1]) + " " + d->action_label(p - 1) + (d->action_on(p - 1) ? " ON" : ""), 900);
    return;
  }
  if (p == 8) {  // TEMP toggles when you let go, so holding it can set TEMP FADE with the ENCODER instead
    if (down) { temp_held_ = true; temp_fade_edited_ = false; return; }
    temp_held_ = false;
    if (temp_fade_edited_) return;
    temp_ = !temp_;
    if (temp_) { e_.store_temp(); say("TEMP ON · CHANGES ARE TEMPORARY"); }
    else {
      e_.recall_temp();
      say(e_.temp_fading() ? std::string("TEMP OFF · FADING ") + engine::kTempFadeNames[e_.temp_fade] : "TEMP OFF · REVERTED");
    }
    return;
  }
  if (!down) return;
  if (p >= 13) {
    if (erase_) { e_.track(p - 13).pattern = engine::Pattern{}; say("CLEARED PATTERN " + std::to_string(p - 12)); return; }
    t_ = p - 13; pos_ = 0; move_ = false; list_ = ListState{};
    return;
  }
  int lane_pos = p >= 9 ? p - 9 : p - 1;  // 9-12 = positions 1-4, 5-7 = positions 5-7
  list_ = ListState{};
  (void)tr;
  lane_pad(lane_pos);
}

void App::scene_pad(int p, bool down) {
  if (!down) return;
  auto g = e_.lock();
  int s = scene_bank_ * 16 + p - 1;
  if (erase_) { if (!locked_[static_cast<size_t>(s)]) { e_.clear_scene(s); say("CLEARED SCENE " + std::to_string(s + 1)); } else say("SCENE IS LOCKED"); return; }
  if (lock_) { locked_[static_cast<size_t>(s)] = !locked_[static_cast<size_t>(s)]; say(std::string(locked_[static_cast<size_t>(s)] ? "LOCKED " : "UNLOCKED ") + std::to_string(s + 1)); return; }
  if (chain_) { if (e_.scene_stored(s)) { chain_list_.push_back(s); chain_pos_ = 0; say("CHAIN " + std::to_string(chain_list_.size()) + " SCENES"); } return; }
  if (e_.scene_stored(s)) { e_.cue_scene(s); say(e_.playing() ? "CUED " + std::to_string(s + 1) : "SCENE " + std::to_string(s + 1)); }
  else if (!locked_[static_cast<size_t>(s)]) { e_.store_scene(s); say("STORED SCENE " + std::to_string(s + 1)); }
}

void App::perform_pad(int p, bool down, float vel) {
  auto g = e_.lock();
  if (p <= 4) {  // action macros: the focused track's source actions, with pressure
    auto* s = e_.track(t_).source();
    if (s && p == 4 && (s->id() == "looper" || s->id() == "stream")) { if (down) looper_or_stream_rec(s, g); return; }
    if (s && std::string(s->action_label(p - 1)) != "—") s->action(p - 1, down, vel);
    return;
  }
  int m = p <= 12 ? p - 5 : 8 + (p - 13);
  if (p <= 12) macro_sel_ = m;
  auto& mc = e_.macros()[static_cast<size_t>(m)];
  if (down) mc.value = latch_ ? (mc.value > 0 ? 0.0f : vel) : vel;
  else if (!latch_) mc.value = 0;
}

void App::mod_pad(int p, bool down) {
  if (!down) return;
  auto g = e_.lock();
  if (p >= 14) { say("TRACK GROUP ONLY IN THIS VERSION"); return; }
  if (p >= 9) { e_.track(t_).mods[static_cast<size_t>(mod_sel_)].type = static_cast<engine::Modulator::Type>(p - 9); if (p != 13) mod_steps_ = false; return; }
  if (p >= 5) { t_ = p - 5; pos_ = 0; return; }
  mod_sel_ = p - 1;
}

void App::mix_pad(int p, bool down) {
  if (!down) return;
  auto g = e_.lock();
  int t = (p - 1) % 4;
  auto& mix = e_.track(t).mix;
  if (p >= 13) { t_ = t; pos_ = 0; }
  else if (p >= 9) { mix.playing = !mix.playing; if (!mix.playing && e_.track(t).source()) e_.track(t).source()->all_off(); }
  else if (p >= 5) mix.mute = !mix.mute;
  else mix.monitor = !mix.monitor;
}

int App::keys_note(int p) const {
  const auto* s = e_.track(t_).source();
  if (!s) return 0;
  if (s->id() == "strike") return p <= 8 ? p - 1 : p - 9 + 8;
  if (is_tuned(s)) return (p - 1) + keys_oct_ * dsp::degrees_per_period(s->tuning());
  if (is_slices(s)) return p - 1;
  return 60 + keys_oct_ * 12 + kMinor[(p - 1) % 7] + 12 * ((p - 1) / 7);
}

void App::keys_pad(int p, bool down, float vel) {
  auto g = e_.lock();
  auto* s = e_.track(t_).source();
  if (!s) return;
  const auto i = static_cast<size_t>(p - 1);
  if (!down) {
    if (held_notes_[i] != -9999 && !is_slices(s)) { e_.note_off(t_, held_notes_[i]); e_.record_release(t_, held_notes_[i]); }
    held_notes_[i] = -9999;
    return;
  }
  int note = keys_note(p);
  if (is_slices(s)) {  // CHOP: 16 slices, by moving START and retriggering
    int si = params::param_index(s->spec(), "START");
    if (si >= 0) s->set(si, static_cast<float>(note) / 16.0f);
    if (s->id() == "stretch") s->action(3, true, vel);
    last_key_text_ = "SLICE " + std::to_string(note + 1);
    held_notes_[i] = note; held_vel_[i] = vel;
    return;
  }
  e_.note_on(t_, note, vel);
  e_.record_note(t_, note, vel);  // SEQ RECORD while playing: written to the nearest step
  held_notes_[i] = note; held_vel_[i] = vel;
  last_key_note_ = note;
  if (s->id() == "strike") last_key_text_ = std::to_string(note % 8 + 1) + " " + params::kStrikeVoices[note % 8].name + (note >= 8 ? " ACC" : "");
  else if (is_tuned(s)) {
    int per = dsp::degrees_per_period(s->tuning());
    int deg = ((note % per) + per) % per;
    last_key_text_ = "DEGREE " + std::to_string(deg) + " · " + params::kTuningShort[s->tuning()];
  } else last_key_text_ = std::string(kNotes[note % 12]) + std::to_string(note / 12 - 1);
}

void App::shift_pad(int p) {
  auto g = e_.lock();
  auto* s = e_.track(t_).source();
  auto& pat = e_.track(t_).pattern;
  switch (p) {
    case 1: full_level_ = !full_level_; say(full_level_ ? "FULL LEVEL ON" : "FULL LEVEL OFF"); break;
    case 2: pat.length = std::max(1, pat.length / 2); say("PATTERN " + std::to_string(pat.length) + " STEPS"); break;
    case 3: pat.length = std::min(engine::kSteps, pat.length * 2); say("PATTERN " + std::to_string(pat.length) + " STEPS"); break;
    case 4: count_in_ = !count_in_; say(count_in_ ? "COUNT-IN ON" : "COUNT-IN OFF"); break;
    case 5: e_.main_comp = e_.main_comp >= 0.79f ? 0.0f : e_.main_comp + 0.2f; say("MAIN COMPRESSOR " + pct(e_.main_comp)); break;
    case 6: case 7: {
      int si = s ? params::param_index(s->spec(), "SPEED") : -1;
      if (si < 0) { say("SPEED: STREAM OR LOOPER"); break; }
      const auto& ps = s->spec().params[si];
      float sp = params::to_real(ps, s->get(si)) * (p == 6 ? 0.5f : 2.0f);
      s->set(si, params::to_norm(ps, sp));
      say(p == 6 ? "HALF SPEED" : "DOUBLE SPEED");
      break;
    }
    case 8: say("MIDI: TRACK n ON CHANNEL n"); break;
    case 9: fader_pin_ = !fader_pin_; say(fader_pin_ ? "FDR PIN · TRACK LEVEL EVERYWHERE" : "FDR UNPINNED · A JOB PER VIEW"); break;
    case 10: e_.launch_quantize = (e_.launch_quantize + 1) % 3; say(std::string("LAUNCH ") + (e_.launch_quantize == 0 ? "1 BAR" : e_.launch_quantize == 1 ? "1 BEAT" : "NOW")); break;
    case 11: {  // RESAMPLE: what the focused LOOPER or STREAM records from
      if (!s || (s->id() != "looper" && s->id() != "stream")) { say("RESAMPLE: FOCUS A LOOPER OR STREAM TRACK"); break; }
      e_.cycle_rec_from(t_);
      say(std::string(s->spec().name) + " RECORDS FROM " + engine::rec_from_name(e_.track(t_).rec_from), 1800);
      break;
    }
    case 12: set_view(View::Scene); chain_ = true; chain_list_.clear(); say("SONG: TAP SCENES IN ORDER"); break;
    case 13: set_view(View::Track); pos_ = 0; say("TRIM: START AND LENGTH ARE ON THIS PAGE"); break;
    case 14: { int ti = s ? params::param_index(s->spec(), "TEMPO") : -1; if (ti >= 0) { s->set(ti, 0); say("TIME CORRECT: SYNC"); } else say("TIME CORRECT: STREAM OR STRETCH"); break; }
    case 15: {
      for (auto& d : e_.track(t_).lane)
        if (d->id() == "grains") { int si = params::param_index(d->spec(), "SCAN"); d->set(si, 1.0f); say("WARP: GRAINS SCAN RANDOM"); }
      break;
    }
    case 16: set_view(View::Project); open_list(ListState::Mode::Project); break;
    default: break;
  }
}

/* ---------------------------------------------------------------- screen */

screen::Model App::model() {
  auto g = e_.lock();
  screen::Model m = view_model();
  m.rec = e_.seq_rec || e_.main_recording();
  for (int t = 0; t < engine::kTracks; ++t) if (auto* s = e_.track(t).source(); s && s->recording()) m.rec = true;
  if (!overlay_.empty() && !help_) { m.overlay = overlay_; m.overlay_low = view_ == View::Track && move_; }
  if (map_ && view_ == View::Track) {  // MAP changes what the knobs do: say so where they're being turned
    static constexpr const char* kSym[] = {"△", "□", "⬡", "○"};
    m.view = std::string("MAP ") + kSym[std::clamp(mod_sel_, 0, 3)];
    m.acts_wide = "KNOBS SET HOW MUCH MOD " + std::string(kSym[std::clamp(mod_sel_, 0, 3)]) + " MOVES EACH ONE · KNOB FX: DONE";
  }
  // Catch: a hollow marker where each knob physically sits, until it reaches its value
  for (int col = 0; col < 3; ++col) {
    const auto& p = knob_[static_cast<size_t>(col)];
    if (p.target && !p.locked && knob_pos_[static_cast<size_t>(col)] >= 0 && m.active_row >= 0 && m.active_row < 2) {
      auto& cell = m.rows[static_cast<size_t>(m.active_row)][static_cast<size_t>(col)];
      if (!cell.label.empty()) { cell.knob = knob_pos_[static_cast<size_t>(col)]; if (cell.bar < 0) cell.bar = p.cur; }
    }
  }
  if (help_) fill_help(m);  // HELP owns the screen: no messages over the drawing
  // chained scenes: cue the next one each time the playing one is reached
  if (!chain_list_.empty() && e_.playing() && e_.cued_scene() < 0 && !chain_) {
    chain_pos_ = (chain_pos_ + 1) % chain_list_.size();
    e_.cue_scene(chain_list_[chain_pos_]);
  }
  return m;
}

screen::Model App::view_model() {  // engine lock held
  screen::Model m;
  m.track = t_;
  char bpm[16];
  std::snprintf(bpm, sizeof bpm, "%.1f", static_cast<double>(e_.bpm()));
  m.right = bpm;
  m.meter = std::min(4, static_cast<int>(e_.main_meter() * 5.0f));
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  switch (view_) {
    case View::Track: {
      auto* d = dev();
      const int pg = page(d), rw = row(d);
      const bool off = tr.bypass[static_cast<size_t>(pos_)];
      m.view = "TRACK";
      m.device = std::string(d->spec().name) + (off ? " OFF" : "");
      m.page = std::to_string(pg + 1) + "/" + std::to_string(d->spec().pages);
      m.right = "DSP " + std::to_string(e_.project_cost()) + "%";
      m.b = {d->spec().pages > 1 ? (pg ? "PAGE 1" : "PAGE 2") : "—", move_ ? "MOVE ON" : "MOVE", "DEVICES"};
      m.b_on = move_ ? 1 : -1;
      for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 4; ++c) {
          int idx = params::at_slot(d->spec(), pg * 8 + r * 4 + c);
          if (idx < 0) continue;
          m.rows[static_cast<size_t>(r)][static_cast<size_t>(c)] = cell(d->label(idx), d->text(idx), d->get(idx));
        }
      m.active_row = rw;
      for (int i = 0; i < 4; ++i) m.acts[static_cast<size_t>(i)] = d->action_label(i);
      if (move_) {
        m.vis = screen::Model::Vis::Lane;
        for (int i = 0; i < 8; ++i) {
          if (i == 7) { m.items.push_back(""); m.notes.push_back(""); m.flags.push_back(4); continue; }
          if (i < static_cast<int>(tr.lane.size())) {
            auto* ld = tr.lane[static_cast<size_t>(i)].get();
            bool b = tr.bypass[static_cast<size_t>(i)];
            m.items.push_back(ld->spec().name);
            m.notes.push_back(std::to_string(i + 1) + " · " + (b ? "OFF" : std::to_string(ld->spec().cost) + "%"));
            m.flags.push_back((i == pos_ ? 1 : 0) | (b ? 2 : 0));
          } else {
            m.items.push_back(i == static_cast<int>(tr.lane.size()) && e_.has_room(t_) ? "+ ADD" : "—");
            m.notes.push_back(""); m.flags.push_back(4);
          }
        }
      } else {
        m.vis = screen::Model::Vis::Device;
        if (auto it = zoom_.find(std::to_string(t_) + std::string(d->id())); it != zoom_.end()) m.dv.zoom = it->second;
        d->visual(m.dv);
        if (m.dv.zoom > 1) m.right = "ZOOM x" + std::to_string(m.dv.zoom);
        if (pos_ == 0 && (d->id() == "looper" || d->id() == "stream")) m.dv.flags |= tr.rec_from << 16;  // RESAMPLE source, for the picture (bits 16+)
      }
      break;
    }
    case View::Scene: {
      m.view = "SCENE";
      m.device = std::string("BANK ") + "ABCDEFGH"[scene_bank_];
      m.b = {chain_ ? "CHAIN ON" : "CHAIN", lock_ ? "LOCK ON" : "LOCK", "RANDOM"};
      m.b_on = chain_ ? 0 : lock_ ? 1 : -1;
      m.vis = screen::Model::Vis::Scenes;
      m.tag = std::string(1, "ABCDEFGH"[scene_bank_]);
      for (int i = 0; i < 16; ++i) {
        int s = scene_bank_ * 16 + i;
        m.states[static_cast<size_t>(i)] = s == e_.playing_scene() && e_.scene_stored(s) ? 2 : s == e_.cued_scene() ? 3 : e_.scene_stored(s) ? 1 : 0;
      }
      const char* q[3] = {"1 BAR", "1 BEAT", "NOW"};
      m.rows[0] = {cell("QUANT", q[e_.launch_quantize], static_cast<float>(e_.launch_quantize) / 2), cell("TEMPO", bpm, (e_.bpm() - 40) / 200),
                   cell("CHAIN", std::to_string(chain_list_.size()), -1), cell("SCENE", std::to_string(e_.playing_scene() + 1), -1)};
      m.rows[1] = {cell("MAIN", db(e_.main_db), (e_.main_db + 24) / 30), cell("COMP", pct(e_.main_comp), e_.main_comp), cell("LENGTH", std::to_string(tr.pattern.length), -1), screen::Cell{}};
      m.acts = {"—", "—", "—", "—"};
      break;
    }
    case View::Perform: {
      m.view = "PERFORM";
      m.device = "MACRO " + std::to_string(macro_sel_ + 1);
      m.b = {latch_ ? "LATCH ON" : "LATCH", "—", "RESET"};
      m.b_on = latch_ ? 0 : -1;
      m.vis = screen::Model::Vis::Macros;
      for (int i = 0; i < 8; ++i) { m.vals[static_cast<size_t>(i)] = e_.macros()[static_cast<size_t>(i)].value; m.items.push_back(std::to_string(i + 1)); }
      m.index = macro_sel_;
      const auto& mc = e_.macros()[static_cast<size_t>(macro_sel_)];
      const auto& tg = mc.targets[0];
      const auto* spec = params::find(tg.device);
      m.rows[0] = {cell("VALUE", pct(mc.value), mc.value), cell("DEVICE", spec ? spec->name : "—", -1),
                   cell("AMOUNT", bip(tg.amount), tg.amount * 0.5f + 0.5f), cell("MACRO", std::to_string(macro_sel_ + 1), -1)};
      m.rows[1] = {cell("PARAM", spec && tg.param >= 0 ? spec->params[tg.param].label : "—", -1), screen::Cell{}, screen::Cell{}, screen::Cell{}};
      for (int i = 0; i < 4; ++i) m.acts[static_cast<size_t>(i)] = src ? src->action_label(i) : "—";
      break;
    }
    case View::Mod: {
      auto& md = tr.mods[static_cast<size_t>(mod_sel_)];
      m.view = "MOD";
      m.device = std::string(kGlyph[mod_sel_]) + " " + kModTypes[md.type];
      m.b = {map_ ? "MAP ON" : "MAP", "UNMAP", md.bipolar ? "BIPOLAR" : "UNIPOL"};
      m.b_on = map_ ? 0 : -1;
      m.vis = screen::Model::Vis::Mod;
      m.index = md.type;
      int n = 0;
      for (const auto& tg : md.targets) {
        if (tg.pos < 0 || tg.pos >= static_cast<int>(tr.lane.size()) || tg.param < 0) continue;
        auto* d = tr.lane[static_cast<size_t>(tg.pos)].get();
        m.items.push_back(std::string(d->spec().name).substr(0, 6) + " " + d->label(tg.param) + " " + bip(tg.amount));
        ++n;
      }
      if (n == 0) m.items.push_back(map_ ? "TURN A KNOB IN TRACK" : "NO TARGETS · B1 MAP");
      m.rows[0] = {cell("TYPE", kModTypes[md.type], static_cast<float>(md.type) / 4), cell("RATE", kDivs[md.rate], static_cast<float>(md.rate) / 12),
                   cell("AMOUNT", pct(md.depth), md.depth), cell("SHAPE", kShapes[md.shape], static_cast<float>(md.shape) / 3)};
      m.rows[1] = {cell("POLARITY", md.bipolar ? "BI" : "UNI", -1), cell("TARGETS", std::to_string(n), -1), screen::Cell{}, screen::Cell{}};
      if (md.type == engine::Modulator::Seq) {  // 16 values: bars, playhead, the step being edited
        m.b[1] = mod_steps_ ? "STEPS ON" : "STEPS";
        if (mod_steps_ && !map_) m.b_on = 1;
        for (int i = 0; i < engine::kSeqSteps; ++i) {
          m.vals[static_cast<size_t>(i)] = md.steps[static_cast<size_t>(i)];
          m.states[static_cast<size_t>(i)] = i >= md.seq_len ? 6 : (i == md.seq_pos ? 2 : 0) | (mod_steps_ && i == mod_step_sel_ ? 8 : 0);
        }
        const float sv = md.steps[static_cast<size_t>(mod_step_sel_)];
        if (mod_steps_)
          m.rows[0] = {cell("VALUE", md.bipolar ? bip(sv * 2 - 1) : pct(sv), sv), cell("LENGTH", std::to_string(md.seq_len), static_cast<float>(md.seq_len) / 16),
                       cell("GLIDE", pct(md.glide), md.glide), cell("STEP", std::to_string(mod_step_sel_ + 1), static_cast<float>(mod_step_sel_) / 15)};
        else
          m.rows[1] = {cell("POLARITY", md.bipolar ? "BI" : "UNI", -1), cell("TARGETS", std::to_string(n), -1),
                       cell("LENGTH", std::to_string(md.seq_len), static_cast<float>(md.seq_len) / 16), cell("GLIDE", pct(md.glide), md.glide)};
        if (!mod_steps_) m.rows[0][3] = screen::Cell{};
      }
      m.acts = {"MOD △", "MOD □", "MOD ⬡", "MOD ○"};
      break;
    }
    case View::Mix: {
      m.view = "MIX";
      m.track = route_ ? t_ : -1;
      m.device = route_ ? "ROUTE" : "";
      m.page = route_ ? "" : std::to_string(mix_page_ + 1) + "/2";
      m.b = {"PAGE 1", "PAGE 2", route_ ? "ROUTE ON" : "ROUTE"};
      m.b_on = route_ ? 2 : mix_page_;
      m.vis = screen::Model::Vis::Meters;
      for (int t = 0; t < 4; ++t) {
        const auto& mx = e_.track(t).mix;
        m.vals[static_cast<size_t>(t)] = std::min(1.0f, e_.track(t).meter * 1.5f);
        m.items.push_back(std::string(kGlyph[t]) + std::to_string(t + 1) + (mx.mute ? " MUTE" : !mx.playing ? " STOP" : ""));
      }
      m.index = t_;
      if (route_) {
        for (int c = 0; c < 3; ++c) {
          int to = (t_ + 1 + c) % 4;
          float sv = tr.mix.send[static_cast<size_t>(to)];
          m.rows[0][static_cast<size_t>(c)] = cell(std::string("TO ") + kGlyph[to] + std::to_string(to + 1), pct(sv), sv);
        }
        m.rows[0][3] = cell("SELF", "—", -1);
      } else if (mix_page_ == 0) {
        for (int t = 0; t < 4; ++t) {
          const auto& mx = e_.track(t).mix;
          m.rows[0][static_cast<size_t>(t)] = cell("LEVEL " + std::to_string(t + 1), db(mx.level_db), (mx.level_db + 60) / 66);
          m.rows[1][static_cast<size_t>(t)] = cell("FILTER " + std::to_string(t + 1), bip(mx.filter), mx.filter * 0.5f + 0.5f);
        }
      } else {
        for (int t = 0; t < 4; ++t) { const auto& mx = e_.track(t).mix; m.rows[0][static_cast<size_t>(t)] = cell("PAN " + std::to_string(t + 1), bip(mx.pan), mx.pan * 0.5f + 0.5f); }
        m.rows[1] = {cell("COMP", pct(e_.main_comp), e_.main_comp), cell("MAIN", db(e_.main_db), (e_.main_db + 24) / 30), cell("DSP", pct(e_.load()), e_.load()), screen::Cell{}};
      }
      m.acts = {"MONITOR", "MONITOR", "MONITOR", "MONITOR"};
      break;
    }
    case View::Keys: {
      if (arp_page_) { arp_model(m); break; }
      m.view = "KEYS";
      m.device = src ? src->spec().name : "";
      m.b = {"OCT -", "OCT +", "ARP"};
      m.vis = screen::Model::Vis::Text;
      m.visual_big = last_key_text_.empty() ? "PLAY THE PADS" : last_key_text_;
      m.visual_lines = {is_slices(src) ? "16 slices of the sample." : src && src->id() == "strike" ? "Pads 1-8 voices, 9-16 accented." : "Pressure adds APX. The fader sets it."};
      std::string type = is_tuned(src) ? params::kTuningShort[src->tuning()] : src && src->id() == "sampler" ? "MINOR" : "—";
      int ri = src ? params::param_index(src->spec(), "ROOT") : -1;
      m.rows[0] = {cell("TYPE", type, -1), cell("ROOT", ri >= 0 ? src->text(ri) : "C", ri >= 0 ? src->get(ri) : 0),
                   cell("OCTAVE", (keys_oct_ >= 0 ? "+" : "") + std::to_string(keys_oct_), static_cast<float>(keys_oct_ + 2) / 6), cell("VELO", full_level_ ? "FULL" : "DYN", -1)};
      int ai = src ? params::param_index(src->spec(), "APX") : -1;
      m.rows[1] = {cell("PRESSURE", "APX", -1), cell("APX", ai >= 0 ? src->text(ai) : "—", ai >= 0 ? src->get(ai) : -1),
                   cell("ARP", tr.arp.on ? std::string(engine::kArpModes[tr.arp.mode]) : "OFF", -1), cell("RATE", engine::kArpRates[tr.arp.rate], -1)};
      m.acts = {"—", "—", "—", "—"};
      break;
    }
    case View::Step: step_model(m); break;
    case View::Project: case View::Browser:
      m.view = view_ == View::Project ? "PROJECT" : "SAMPLES";
      m.b = {"BACK", "—", view_ == View::Project ? "OK" : "LOAD"};
      m.acts = {"—", "—", "—", "—"};
      m.rows[0] = {cell("DSP", pct(e_.load()), e_.load()), cell("BUDGET", std::to_string(e_.project_cost()) + "%", static_cast<float>(e_.project_cost()) / 100), cell("TEMPO", bpm, -1), screen::Cell{}};
      break;
  }
  if (list_.mode != ListState::Mode::None) {
    m.vis = screen::Model::Vis::List;
    m.items = list_.items; m.notes = list_.notes; m.flags = list_.flags; m.index = list_.index;
    m.device = list_.title;
    m.page = std::to_string(list_.index + 1) + "/" + std::to_string(list_.items.size());
    m.b = {"BACK", "—", "SELECT"};
    m.b_on = -1;
  }
  if (erase_) m.overlay = "ERASE: TAP A TARGET";
  return m;
}

/* ---------------------------------------------------------------- HELP */

std::string App::help_text(const std::string& id, const screen::Model& base) {
  static const std::map<std::string, std::string> kB = {
    {"PAGE 1", "Flip back to page 1 of the device."}, {"PAGE 2", "Flip to page 2 of the device."},
    {"MOVE", "Latch MOVE: then -/+ slide the focused effect along the lane."}, {"MOVE ON", "MOVE is on: -/+ slide the effect. Press again to finish."},
    {"DEVICES", "List what can go in this lane position, with DSP costs."}, {"BACK", "Close the list."}, {"SELECT", "Load the highlighted item."},
    {"CHAIN", "Latch CHAIN: tap scenes to play them in order."}, {"LOCK", "Latch LOCK: tap scenes to protect them."}, {"RANDOM", "Cue a random stored scene."},
    {"LATCH", "Macros keep their value after you let go."}, {"RESET", "Every macro back to zero."},
    {"MAP", "Then turn any knob in TRACK view to map it to this modulator."}, {"UNMAP", "Remove this modulator's targets."},
    {"BIPOLAR", "Switch between moving both ways and one way."}, {"ROUTE", "Send the focused track into the other lanes."},
    {"OCT -", "Down an octave, or one tuning period."}, {"OCT +", "Up an octave, or one tuning period."}, {"TYPE", "Next tuning table."},
    {"VOICE", "Pick the next STRIKE voice to edit."}, {"ACCENT", "Accent the next step you tap."}, {"LENGTH", "Cycle the pattern length."}};
  auto view_name = [&] { for (const auto& v : params::kViews) if (base.view == v.name) return std::string(v.fader); return std::string(); };
  if (id.size() == 2 && id[0] == 'B' && id[1] >= '1' && id[1] <= '3') {
    const std::string& b = base.b[static_cast<size_t>(id[1] - '1')];
    std::string key = b;
    if (key.size() > 3 && key.substr(key.size() - 3) == " ON") key = key.substr(0, key.size() - 3) + " ON";
    auto it = kB.find(key);
    if (it == kB.end()) it = kB.find(b.substr(0, b.find(" ON")));
    return b + ": " + (it != kB.end() ? it->second : (b == "—" ? "nothing in this view." : ""));
  }
  if (id == "K1" || id == "K2" || id == "K3" || id == "ENCODER") {
    int col = id == "ENCODER" ? 3 : id[1] - '1';
    const auto& c = base.rows[static_cast<size_t>(base.active_row)][static_cast<size_t>(col)];
    if (c.label.empty()) return "Nothing on this column of the active row.";
    return "Turns " + c.label + " (" + c.value + ") on the active row. -/+ switch rows." + (col == 3 ? " Scrolls lists." : " SHIFT + turn is fine.");
  }
  if (id == "FADER") return fader_pin_ ? "Pinned to the focused track's level. SHIFT + pad 9 unpins." : "In this view: " + view_name() + ".";
  if (id == "-" || id == "+") return std::string(id == "-" ? "Up" : "Down") + " a row, or through a list; in SCENE, the previous or next scene; with MOVE, slides the effect. SHIFT: " + (id == "-" ? "undo." : "redo.");
  if (id[0] == 'P' && id.size() <= 3 && std::isdigit(static_cast<unsigned char>(id[1]))) {
    int p = std::atoi(id.c_str() + 1);
    switch (view_) {
      case View::Track:
        if (p >= 13) return "Focus track " + std::to_string(p - 12) + ".";
        if (p == 8) return std::string("TEMP: tap to start temporary changes, tap again to go back (fade: ") + engine::kTempFadeNames[e_.temp_fade] + "). Hold it and turn the ENCODER to set the fade.";
        if (p <= 4) return "Action " + std::string(kGlyph[p - 1]) + ": " + base.acts[static_cast<size_t>(p - 1)] + ". Pressure-sensitive.";
        return "Lane position " + std::to_string(p >= 9 ? p - 8 : p - 4 + 4) + ": tap to open, again for page 2. ERASE + pad removes or bypasses.";
      case View::Scene: return "Scene " + std::to_string(scene_bank_ * 16 + p) + ": tap to cue, or to store if empty. ERASE + pad clears.";
      case View::Perform: return p >= 13 ? "P-mod: pressure pushes a performance effect." : p >= 5 ? "Macro " + std::to_string(p - 4) + ": pressure sets it." : "Action macro: the source's action, with pressure.";
      case View::Mod: return p >= 14 ? "Modulator group." : p >= 9 ? std::string("Modulator type: ") + kModTypes[p - 9] + (p == 13 ? ". B2 STEPS edits its 16 values on the pads." : ".") : p >= 5 ? "Pick track " + std::to_string(p - 4) + "." : std::string("Pick modulator ") + kGlyph[p - 1] + ".";
      case View::Mix: return p >= 13 ? "Select track." : p >= 9 ? "Launch or stop the track." : p >= 5 ? "Mute." : "Monitor the input on this track.";
      case View::Keys: return "Plays the focused source. Pressure adds APX.";
      case View::Step: return "Step " + std::to_string(step_page_ * 16 + p) + ": tap to toggle. Hold and turn a knob to lock it. ERASE + pad clears it.";
      default: return "";
    }
  }
  for (const auto& v : params::kViews)
    if (id == v.button) return std::string("Opens ") + v.name + " view. The fader there: " + v.fader + ".";
  for (const auto& l : params::kLabelHelp)
    if (id == l.label) return std::string(l.chisel) + (l.shift[0] ? std::string(". SHIFT: ") + l.shift : "") + ".";
  if (id == "SHIFT") return "Hold for what's printed under each control. Tap it alone to leave HELP.";
  return id;
}

void App::fill_help(screen::Model& m) {
  m.vis = screen::Model::Vis::Help;
  m.view = "HELP · " + m.view;
  m.items = {help_title_.empty() ? "PRESS ANY CONTROL" : help_title_ + (help_hit_.size() <= 3 && help_hit_[0] == 'P' ? "" : ""),
             help_body_.empty() ? "Outlined controls have a job here. Each one explains itself instead of acting." : help_body_};
  m.help_hit = help_hit_;
  m.help_on = {"SAMPLE", "SEQ", "PAD FX", "KNOB FX", "MUTE", "16 LEVELS", "SHIFT", "ERASE", "FADER", "-", "+", "PLAY", "STOP", "TAP TEMPO",
               "SEQ RECORD", "SAMPLE SELECT", "SAMPLE RECORD", "LOOP", "CHOP", "DISPLAY"};
  if (view_ == View::Scene || view_ == View::Keys) m.help_on.push_back("PAD BANK");
  if (view_ == View::Keys || view_ == View::Step) m.help_on.push_back("NOTE REPEAT");
  for (int i = 0; i < 3; ++i) if (m.b[static_cast<size_t>(i)] != "—") m.help_on.push_back("B" + std::to_string(i + 1));
  for (int c = 0; c < 4; ++c) if (!m.rows[static_cast<size_t>(m.active_row)][static_cast<size_t>(c)].label.empty()) m.help_on.push_back(c == 3 ? "ENCODER" : "K" + std::to_string(c + 1));
  for (int p = 1; p <= 16; ++p) m.help_on.push_back("P" + std::to_string(p));
  m.acts_wide = "TAP SHIFT TO LEAVE HELP";
  m.overlay.clear();
}

/* ---------------------------------------------------------------- lights */

std::array<App::PadLook, 16> App::pad_looks() {  // engine lock held
  std::array<PadLook, 16> L{};
  auto set = [&](int pad, uint32_t rgb, int tier) { L[static_cast<size_t>(pad - 1)] = {rgb, tier}; };
  const uint32_t tc = palette::kTrack[t_];
  if (held_[static_cast<size_t>(Button::Shift)]) { for (int p = 1; p <= 16; ++p) set(p, kWhite, 1); return L; }
  auto& tr = e_.track(t_);
  switch (view_) {
    case View::Track: {
      for (int t = 0; t < 4; ++t) {
        auto* src = e_.track(t).source();
        set(13 + t, src && src->recording() ? palette::kRecPad : palette::kTrack[t], t == t_ ? 3 : 2);  // red: recording
      }
      for (int i = 0; i < 7; ++i) {
        int pad = i < 4 ? 9 + i : 5 + (i - 4);
        if (i < static_cast<int>(tr.lane.size())) set(pad, tc, i == pos_ ? 3 : tr.bypass[static_cast<size_t>(i)] ? 1 : 2);
        else if (i == static_cast<int>(tr.lane.size()) && e_.has_room(t_)) set(pad, kWhite, 1);
      }
      set(8, kWhite, temp_ ? 3 : 1);
      auto* d = dev();
      for (int i = 0; i < 4; ++i) {
        if (std::string(d->action_label(i)) == "—") continue;
        const bool rec_action = i == 3 && pos_ == 0 && d->recording();
        set(1 + i, rec_action ? palette::kRecPad : kWhite, d->action_on(i) ? 3 : 2);
      }
      break;
    }
    case View::Scene:
      for (int i = 0; i < 16; ++i) {
        int s = scene_bank_ * 16 + i;
        int tier = s == e_.playing_scene() && e_.scene_stored(s) ? 3 : s == e_.cued_scene() ? 2 : e_.scene_stored(s) ? 1 : 0;
        set(i + 1, locked_[static_cast<size_t>(s)] ? palette::kTrack[3] : kWhite, tier);
      }
      break;
    case View::Perform:
      for (int i = 0; i < 8; ++i) { float v = e_.macros()[static_cast<size_t>(i)].value; set(5 + i, kWhite, v > 0.6f ? 3 : v > 0.05f ? 2 : 1); }
      for (int i = 0; i < 4; ++i) { set(13 + i, palette::kTrack[i], e_.macros()[static_cast<size_t>(8 + i)].value > 0.05f ? 3 : 1); set(1 + i, kWhite, 2); }
      break;
    case View::Mod:
      set(13, kWhite, 3); for (int i = 1; i < 4; ++i) set(13 + i, kWhite, 1);
      for (int i = 0; i < 4; ++i) {
        set(9 + i, kWhite, tr.mods[static_cast<size_t>(mod_sel_)].type == i ? 3 : 1);
        set(5 + i, palette::kTrack[i], i == t_ ? 3 : 2);
        set(1 + i, tc, i == mod_sel_ ? 3 : 1);
      }
      break;
    case View::Mix:
      for (int t = 0; t < 4; ++t) {
        const auto& mx = e_.track(t).mix;
        set(13 + t, palette::kTrack[t], t == t_ ? 3 : 2);
        set(9 + t, palette::kTrack[t], mx.playing ? 3 : 1);
        set(5 + t, palette::kTrack[t], mx.mute ? 3 : 1);
        set(1 + t, kWhite, mx.monitor ? 3 : 1);
      }
      break;
    case View::Keys: {
      auto* s = tr.source();
      int per = is_tuned(s) ? dsp::degrees_per_period(s->tuning()) : 7;
      for (int p = 1; p <= 16; ++p) {
        bool held = held_notes_[static_cast<size_t>(p - 1)] != -9999;
        int note = keys_note(p);
        bool root = is_tuned(s) ? ((note % per) + per) % per == 0 : s && s->id() == "sampler" ? (p - 1) % 7 == 0 : false;
        set(p, held && e_.seq_rec && e_.playing() ? palette::kRecPad : tc, held ? 3 : root ? 2 : 1);  // red: being recorded
      }
      break;
    }
    case View::Step: {
      auto* s = tr.source();
      if (!engine::Engine::sequenced(s)) break;
      const int r = s && s->id() == "strike" ? strike_row_ : 0;
      const int ph = e_.track_step(t_);
      for (int i = 0; i < 16; ++i) {
        const int k = step_page_ * engine::kPageSteps + i;
        const auto& st = tr.pattern.rows[static_cast<size_t>(r)][static_cast<size_t>(k)];
        if (k == ph) set(i + 1, e_.seq_rec ? palette::kRecPad : kWhite, 3);  // recording: the step being written is red
        else if (k >= tr.pattern.length) set(i + 1, tc, 0);
        else if (st.on) set(i + 1, tc, st.accent ? 3 : 2);
        else set(i + 1, tr.pattern.has_locks(k) ? kWhite : tc, 1);
      }
      break;
    }
    default: break;
  }
  return L;
}

void App::update_lights() {
  auto g = e_.lock();
  auto led = [&](Button b, Level l) {
    auto i = static_cast<size_t>(b);
    if (sent_led_[i] == l) return;
    sent_led_[i] = l;
    auto bytes = surface::button_light(b, l);
    if (!bytes.empty()) out_.write(bytes);
  };
  auto view_led = [&](Button b, bool on) { led(b, on ? Level::Full : Level::Dim); };
  view_led(Button::Sample, view_ == View::Track);
  view_led(Button::Seq, view_ == View::Scene || view_ == View::Step);
  view_led(Button::PadFx, view_ == View::Perform);
  view_led(Button::KnobFx, view_ == View::Mod || map_);
  view_led(Button::Mute, view_ == View::Mix);
  view_led(Button::Levels16, view_ == View::Keys);
  view_led(Button::Shift, help_ || held_[static_cast<size_t>(Button::Shift)]);
  view_led(Button::Erase, erase_);
  view_led(Button::NoteRepeat, e_.track(t_).arp.on);
  view_led(Button::Play, e_.playing());
  view_led(Button::SeqRecord, e_.main_recording() || e_.seq_rec);
  auto* s = e_.track(t_).source();
  view_led(Button::SampleRecord, s && s->recording());
  // TAP TEMPO blinks on the beat, but never more than 3 times a second (WCAG 2.3.1)
  bool beat = e_.playing() && e_.bpm() <= 180.0f && std::fmod(e_.beat(), 1.0) < 0.25;
  view_led(Button::TapTempo, beat);
  for (Button b : {Button::Chop, Button::Loop, Button::SampleSelect, Button::PadBank, Button::Minus, Button::Plus, Button::Stop}) led(b, Level::Dim);
  if (sent_bank_ != scene_bank_) {
    for (int k = 0; k < 8; ++k) out_.write(surface::bank_light(k, k == scene_bank_ ? Level::Full : Level::Off));
    sent_bank_ = scene_bank_;
  }
  auto looks = pad_looks();
  for (int p = 0; p < 16; ++p) {
    auto& now = looks[static_cast<size_t>(p)];
    auto& was = sent_pads_[static_cast<size_t>(p)];
    if (now.rgb == was.rgb && now.tier == was.tier) continue;
    was = now;
    static constexpr float kTier[4] = {0.0f, 0.15f, 0.45f, 1.0f};  // three brightness tiers, never hue alone
    float k = kTier[std::clamp(now.tier, 0, 3)];
    auto ch = [&](int sh) { return static_cast<uint8_t>(static_cast<float>((now.rgb >> sh) & 0xFF) * k); };
    out_.write(surface::pad_colour(p + 1, ch(16), ch(8), ch(0)));
  }
}

}  // namespace chisel
