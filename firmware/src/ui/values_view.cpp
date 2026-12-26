// VALUES (STEPS, B3): one setting across the sixteen steps, to see and to edit. It can be the
// notes' (VEL, LENGTH...), the sound's, or any effect's on the track.
//
//   K1, B3        which setting
//   pads, ENCODER which step. A pad never adds a step or takes one away here
//   K2            that step's value
//   K3            the value the other steps have
//   ERASE + pad   that step as the rest; ERASE + K2: all of them
#include <algorithm>
#include <cmath>

#include "core/params.hpp"
#include "dsp/sources.hpp"
#include "ui/app.hpp"

namespace magpie {

namespace {
enum NoteValue { kVel = 0, kLen, kChance, kRatchet, kNudge, kPress, kNoteValues };
constexpr const char* kNames[kNoteValues] = {"VEL", "LENGTH", "CHANCE", "RATCHET", "NUDGE", "PRESS"};
float note_get(const engine::Step& s, int which) {
  switch (which) {
    case kVel: return s.vel;
    case kLen: return static_cast<float>(s.gate) / (engine::kGateCount - 1);
    case kChance: return static_cast<float>(s.prob) / 100;
    case kRatchet: return static_cast<float>(s.ratchet - 1) / 7;
    case kNudge: return static_cast<float>(s.micro + 12) / 24;
    default: return static_cast<float>(s.lean) / 100;
  }
}
void note_set(engine::Step& s, int which, float v) {
  auto at = [&](int n) { return static_cast<int>(std::lround(v * static_cast<float>(n))); };
  switch (which) {
    case kVel: s.vel = v; break;
    case kLen: s.span = 0; s.gate = at(engine::kGateCount - 1); break;
    case kChance: s.prob = at(20) * 5; break;
    case kRatchet: s.ratchet = 1 + at(7); break;
    case kNudge: s.micro = at(24) - 12; break;
    default:
      s.lean = at(100);
      if (s.lean_shape == 0 && std::none_of(s.curve.begin(), s.curve.end(), [](uint8_t c) { return c > 0; })) s.lean_shape = 1;  // nothing recorded to scale: a rise
  }
}
std::string note_text(const engine::Step& s, int which) {
  switch (which) {
    case kVel: return std::to_string(static_cast<int>(s.vel * 100));
    case kLen: { char b[16]; std::snprintf(b, sizeof b, "%.3g", static_cast<double>(s.steps())); return b; }
    case kChance: return std::to_string(s.prob) + "%";
    case kRatchet: return std::to_string(s.ratchet);
    case kNudge: return (s.micro > 0 ? "+" : "") + std::to_string(s.micro);
    default: return s.lean ? std::to_string(s.lean) : "OFF";
  }
}
}  // namespace

// Everything a step can have a value of its own for.
std::vector<App::ValueOf> App::values() const {
  std::vector<ValueOf> out;
  for (int k = 0; k < kNoteValues; ++k) out.push_back({-1, k});
  const auto& lane = e_.track(t_).lane;
  for (size_t p = 0; p < lane.size(); ++p) for (int i : plist(lane[p].get())) if (i >= 0) out.push_back({static_cast<int>(p), i});
  return out;
}

App::ValueOf App::value_now() const {
  for (const auto& v : values()) if (v == value_) return v;
  return {-1, kVel};
}

void App::value_step(int dir) {
  const auto all = values();
  const auto now = value_now();
  const int at = static_cast<int>(std::find(all.begin(), all.end(), now) - all.begin());
  value_ = all[static_cast<size_t>((at + dir + static_cast<int>(all.size())) % static_cast<int>(all.size()))];
  for (auto& k : knob_) k = Pickup{};
}

std::optional<App::KnobTarget> App::value_target(int col) {
  auto& tr = e_.track(t_);
  const auto v = value_now();
  if (shift()) return std::nullopt;
  if (col == 0) {
    const auto all = values();
    return KnobTarget{&value_, 0, static_cast<float>(std::find(all.begin(), all.end(), v) - all.begin()) / static_cast<float>(all.size() - 1)};
  }
  const int s = held_step_ >= 0 ? held_step_ : step_sel_;
  if (v.pos < 0) return col == 1 ? std::optional<KnobTarget>(KnobTarget{&sel_step(), 100 + v.param, note_get(sel_step(), v.param)}) : std::nullopt;
  auto* d = tr.lane[static_cast<size_t>(v.pos)].get();
  const int voice = lock_voice(d, v.param);
  if (col == 2) return KnobTarget{d, v.param + 1000 * (voice + 1), d->get(v.param)};
  const auto* l = tr.pattern.find_lock(s, v.pos, v.param, voice);
  return KnobTarget{&tr.pattern.locks[static_cast<size_t>(s)], v.param + 1000 * (v.pos + 1), l ? l->value : d->get(v.param)};
}

void App::value_knob(int col, float pos01) {
  auto& tr = e_.track(t_);
  auto& pat = tr.pattern;
  if (shift()) return;
  if (col == 0) {
    const auto all = values();
    value_ = all[static_cast<size_t>(std::lround(pos01 * static_cast<float>(all.size() - 1)))];
    knob_[1] = knob_[2] = Pickup{};
    return;
  }
  const auto v = value_now();
  const int s = held_step_ >= 0 ? held_step_ : step_sel_;
  if (v.pos < 0) {
    if (col == 2) { say("EACH NOTE HAS ITS OWN · K2 SETS THIS ONE", 900); return; }
    auto& st = sel_step();
    if (erase_) {
      keep_steps("VALUES");
      for (auto& e : pat.rows[static_cast<size_t>(step_row())]) if (e.on) note_set(e, v.param, note_get(engine::Step{}, v.param));
      say(std::string(kNames[v.param]) + ": EVERY STEP AS NEW");
      return;
    }
    if (!st.on) { say("STEP " + std::to_string(s + 1) + " IS EMPTY · PUSH ADDS A NOTE", 900); return; }
    note_set(st, v.param, pos01);
    return;
  }
  auto* d = tr.lane[static_cast<size_t>(v.pos)].get();
  const int voice = lock_voice(d, v.param);
  if (col == 2) { const int was = pos_; pos_ = v.pos; turn_param(d, v.param, pos01); pos_ = was; return; }
  if (erase_) {
    keep_steps("VALUES");
    for (int k = 0; k < engine::kSteps; ++k) pat.clear_lock(k, v.pos, v.param, voice);
    e_.release_locks(t_);
    say(d->label(v.param) + ": THE SAME ON EVERY STEP");
    return;
  }
  if (!pat.set_lock(s, v.pos, v.param, voice, pos01)) { say("8 SETTINGS A STEP IS ALL IT HOLDS"); return; }
  if (held_step_ >= 0) { d->set_lock(v.param, pos01, voice); tr.locked = true; }
  if (!step_plays(s, v.pos)) say("NOTHING PLAYS ON STEP " + std::to_string(s + 1) + " · IT CHANGES THE SOUND FROM THERE", 1200);
}

void App::value_clear(int s) {  // ERASE + a pad
  auto& pat = e_.track(t_).pattern;
  const auto v = value_now();
  keep_steps("VALUES");
  if (v.pos < 0) note_set(pat.rows[static_cast<size_t>(step_row())][static_cast<size_t>(s)], v.param, note_get(engine::Step{}, v.param));
  else { pat.clear_lock(s, v.pos, v.param, lock_voice(e_.track(t_).lane[static_cast<size_t>(v.pos)].get(), v.param)); e_.release_locks(t_); }
  say("STEP " + std::to_string(s + 1) + (v.pos < 0 ? ": AS NEW" : ": AS THE REST"), 900);
}

void App::value_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  const auto& pat = tr.pattern;
  const auto all = values();
  const auto v = value_now();
  const int s = held_step_ >= 0 ? held_step_ : step_sel_, n = static_cast<int>(std::find(all.begin(), all.end(), v) - all.begin());
  const auto& row = pat.rows[static_cast<size_t>(step_row())];
  auto* d = v.pos >= 0 ? tr.lane[static_cast<size_t>(v.pos)].get() : nullptr;
  const int voice = d ? lock_voice(d, v.param) : -1;
  const std::string label = d ? d->label(v.param) : kNames[v.param];
  const bool plays = step_plays(s, v.pos);
  m.view = "STEP " + std::to_string(s + 1);
  m.device = step_text(s);
  m.page = pat.length > engine::kPageSteps ? std::to_string(step_page_ * engine::kPageSteps + 1) + "-" + std::to_string(std::min(pat.length, (step_page_ + 1) * engine::kPageSteps)) : "";
  const int from = held_from(s);
  m.right = m.page.empty() ? std::to_string(n + 1) + "/" + std::to_string(all.size()) : m.page;
  m.page.clear();
  m.vis = screen::Model::Vis::Values;
  const int ph = e_.track_step(t_);
  m.lane.clear();
  for (int i = 0; i < engine::kPageSteps; ++i) {
    const int k = step_page_ * engine::kPageSteps + i;
    const auto& st = row[static_cast<size_t>(k)];
    const auto* l = d && k < pat.length ? pat.find_lock(k, v.pos, v.param, voice) : nullptr;
    m.lane.push_back(k >= pat.length || (!l && !step_plays(k, v.pos)) ? -2.0f : d ? (l ? l->value : -1.0f) : note_get(st, v.param));
    m.states[static_cast<size_t>(i)] = (k == s ? 8 : 0) | (k == ph ? 2 : 0) | (step_plays(k, v.pos) ? 1 : 0) | (k < pat.length && held_from(k) >= 0 ? 4 : 0);
  }
  m.lane_base = d ? d->get(v.param) : 0;
  const auto& st = row[static_cast<size_t>(s)];
  const auto* l = d ? pat.find_lock(s, v.pos, v.param, voice) : nullptr;
  const float now = d ? (l ? l->value : d->get(v.param)) : note_get(st, v.param);
  fill_six(m, {screen::Cell{d ? (voice >= 0 ? std::string(params::kStrikeVoices[voice].name) : std::string(d->spec().name).substr(0, 9)) : step_row() || tr.source()->id() == "strike" ? std::string(params::kStrikeVoices[step_row()].name) + " NOTE" : "NOTE", label, static_cast<float>(n) / static_cast<float>(all.size() - 1)},
               screen::Cell{"STEP " + std::to_string(s + 1), !plays && !l ? "—" : d ? params::format(d->spec().params[v.param], now) + (l ? "*" : "") : note_text(st, v.param), !plays && !l ? -1 : now},
               d ? screen::Cell{"THE REST", d->text(v.param), d->get(v.param)} : screen::Cell{}}, 0);
  m.active_row = 0;
  m.acts_wide = plays ? "K1 WHICH · PADS OR ENCODER: STEP · K2 SETS"
                      : (tr.source()->id() == "strike" && v.pos <= 0 ? "NO " + std::string(params::kStrikeVoices[step_row()].name) + " HERE" : "NOTHING PLAYS HERE") + " · PUSH ADDS " + hand_text();
  if (!plays && from >= 0 && v.pos <= 0) m.acts_wide = "HELD FROM STEP " + std::to_string(from + 1) + " · SET ITS LENGTH THERE";
}

}  // namespace magpie
