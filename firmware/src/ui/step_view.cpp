// STEPS (SEQ): the track's pattern, with its sound still under the knobs. On STRIKE it opens on
// the drum I hit last.
//
//   pads 1-16     the steps on this page: tap to add or take away. Dark is empty, bright plays
//   hold one      the knobs change that step only, whatever they were set to do; tap a later
//                 step meanwhile and the note lasts until there. Stopped, it sounds while held
//   B1 B2 B3      what the knobs change, the one that's lit: NOTE (the step's), the sound, or VALUES
//                 (values_view.cpp). The lit one again turns its page; the sound's go on into the effects that are on
//   the title     whose it is: ALL STEPS, or STEP 5 ONLY
//   playing       the pads and the grid follow, sixteen at a time, until I touch a step or a knob; some
//                 seconds after I've stopped they follow again (STEPS FOLLOW, in METRONOME, says how many)
//   ENCODER       the step before or after; push toggles it; held, it holds the step
//   - / +         the 16 steps before or after; + twice on the last ones adds 16, ERASE + - takes 16 off
//   hold SAMPLE   the pads play the sound: what I play is what the next step writes
//   SHIFT + B1-B3 FILL, ROWS, GEN
//
// STEP EDIT (SHIFT + SEQ) is the same screen with one step held for me: a pad picks the step
// instead of adding or taking away.
//
// STREAM and LOOPER run on their own clock and take no steps; an EMPTY track has none.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/params.hpp"
#include "dsp/sources.hpp"
#include "dsp/scales.hpp"
#include "dsp/tuning.hpp"
#include "ui/app.hpp"

namespace magpie {
using surface::Button;

namespace {
screen::Cell cell(std::string label, std::string value, float bar = -1) { return {std::move(label), std::move(value), bar}; }
std::string signed_num(int v) { return (v > 0 ? "+" : "") + std::to_string(v); }
constexpr const char* kGateNames[engine::kGateCount] = {"1/8", "1/4", "1/2", "3/4", "90%", "1", "1.5", "2", "3", "4", "6", "8", "12", "16", "24", "32", "48", "64"};
std::string length_text(const engine::Step& st) { return st.span > 0 ? std::to_string(st.span) : kGateNames[std::clamp(st.gate, 0, engine::kGateCount - 1)]; }
}  // namespace

bool App::step_sequenced() { return engine::Engine::sequenced(e_.track(t_).source()); }

int App::step_row() const {
  const auto* s = e_.track(t_).source();
  return s && s->id() == "strike" ? strike_row_ : 0;
}

bool App::step_plays(int s, int pos) const {
  const auto& rows = e_.track(t_).pattern.rows;
  if (pos <= 0) return rows[static_cast<size_t>(step_row())][static_cast<size_t>(s)].on;
  for (const auto& r : rows) if (r[static_cast<size_t>(s)].on) return true;
  return false;
}

int App::held_from(int s) const {
  const auto& row = e_.track(t_).pattern.rows[static_cast<size_t>(step_row())];
  if (row[static_cast<size_t>(s)].on) return -1;
  for (int from = s - 1; from >= 0; --from)
    if (const auto& st = row[static_cast<size_t>(from)]; st.on) return static_cast<float>(from) + st.steps() > static_cast<float>(s) ? from : -1;
  return -1;
}

std::string App::step_text(int s) const {
  const auto& tr = e_.track(t_);
  const auto& rows = tr.pattern.rows;
  const auto* src = tr.source();
  const auto k = static_cast<size_t>(s);
  if (src && src->id() == "strike") {  // the drum I'm on first
    std::string out;
    int more = 0;
    for (int i = 0; i < 8; ++i) {
      const int v = i == 0 ? strike_row_ : i <= strike_row_ ? i - 1 : i;
      if (!rows[static_cast<size_t>(v)][k].on) continue;
      const std::string name = params::kStrikeVoices[v].name;
      if (out.size() + name.size() > 11) ++more; else out += (out.empty() ? "" : " ") + name;
    }
    if (more) out += " +" + std::to_string(more);
    if (out.empty() && held_from(s) >= 0) return std::string(params::kStrikeVoices[strike_row_].name) + " HELD";
    return out.empty() ? "EMPTY" : out;
  }
  auto named = [&](const engine::Step& st) {
    if (src && src->id() == "stretch") return std::string("A HIT");
    std::string out = note_name(st.note);
    int more = 0;
    for (int c : st.chord) if (c != engine::kNoNote) { if (out.size() > 9) ++more; else out += " " + note_name(c); }
    return out + (more ? " +" + std::to_string(more) : "");
  };
  if (rows[0][k].on) return named(rows[0][k]);
  if (const int from = held_from(s); from >= 0) return named(rows[0][static_cast<size_t>(from)]) + " HELD";
  return "EMPTY";
}

engine::Step& App::sel_step() {
  auto& pat = e_.track(t_).pattern;
  step_sel_ = std::clamp(step_sel_, 0, engine::kSteps - 1);
  return pat.rows[static_cast<size_t>(step_row())][static_cast<size_t>(step_sel_)];
}

int App::lock_voice(const dsp::Device* d, int idx) const {
  const auto* st = dynamic_cast<const dsp::Strike*>(d);
  return st && st->voice_param(idx) ? strike_row_ : -1;
}

// Chord notes follow the step's note. Shapes are in 12-TET semitones, scaled to
// the track's tuning so a fifth stays (close to) a fifth in 19- or 31-EDO.
void App::set_chord(engine::Step& st, int shape) {
  if (shape == engine::kChordRec) { st.shape = shape; return; }
  st.shape = std::clamp(shape, 0, engine::kChordShapeCount - 1);
  st.chord.fill(engine::kNoNote);
  const auto* s = e_.track(t_).source();
  const int per = s && s->tuning() >= 0 ? dsp::degrees_per_period(s->tuning()) : 12;
  const auto& cs = engine::kChordShapes[st.shape];
  for (int i = 0; i < cs.n; ++i)
    st.chord[static_cast<size_t>(i)] = st.note + static_cast<int>(std::lround(static_cast<float>(cs.semis[i]) * static_cast<float>(per) / 12.0f));
}

void App::open_steps(bool edit) {
  const View from = view_;
  const int was_pos = pos_;
  if (view_ != View::Step) set_view(View::Step);
  auto g = e_.lock();
  let_go_of_step();
  step_edit_ = edit;
  if (!step_sequenced() || edit) gen_page_ = false;
  if (from != View::Step) {  // what I was shaping is what the knobs still do
    step_note_ = step_vals_ = false;
    step_more_ = 0;
    pos_ = from == View::Effects && !mod_edit_ ? std::clamp(was_pos, 0, static_cast<int>(e_.track(t_).lane.size()) - 1) : 0;
  }
  if (auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source())) strike_row_ = st->selected();  // the drum I was just playing
  if (auto* d = dev(); d && page(d) >= dev_pages(d)) page_[page_key(d)] = 0;  // from TOUCH, 2ND or LEAN, which aren't here: the sound's first page
  step_sel_ = std::clamp(step_sel_, 0, std::max(0, e_.track(t_).pattern.length - 1));
  step_page_ = step_sel_ / engine::kPageSteps;
  for (auto& k : knob_) k = Pickup{};
}

// What I last played together, up to four notes, is what a step writes.
void App::remember_note(int i, int note) {  // engine lock held
  bool alone = true;
  for (int k = 0; k < 16; ++k) alone &= k == i || held_notes_[static_cast<size_t>(k)] == -9999;
  const std::string of = std::to_string(t_) + std::string(e_.track(t_).source()->id());
  if (alone || of != hand_of_) hand_n_ = 0;
  hand_of_ = of;
  for (int k = 0; k < hand_n_; ++k) if (hand_[static_cast<size_t>(k)] == note) return;
  if (hand_n_ < engine::kChord) hand_[static_cast<size_t>(hand_n_++)] = note;
  std::sort(hand_.begin(), hand_.begin() + hand_n_);
}

void App::put_hand(engine::Step& st) {  // engine lock held
  const auto* src = e_.track(t_).source();
  if (!src || src->id() == "strike" || src->id() == "stretch") return;
  if (hand_n_ == 0 || hand_of_ != std::to_string(t_) + std::string(src->id())) {  // nothing played yet
    st.note = src->id() == "sampler" ? 60 : 0;
    if (st.shape == engine::kChordRec) st.shape = 0;
    set_chord(st, st.shape);
    return;
  }
  st.note = hand_[0];
  if (hand_n_ == 1) { if (st.shape == engine::kChordRec) st.shape = 0; set_chord(st, st.shape); return; }
  st.shape = engine::kChordRec;
  for (int k = 1; k < engine::kChord; ++k) st.chord[static_cast<size_t>(k - 1)] = k < hand_n_ ? hand_[static_cast<size_t>(k)] : engine::kNoNote;
}

std::string App::hand_text() const {
  const auto* src = e_.track(t_).source();
  if (!src || src->id() == "stretch") return "A HIT";
  if (src->id() == "strike") return params::kStrikeVoices[strike_row_].name;
  const bool any = hand_n_ > 0 && hand_of_ == std::to_string(t_) + std::string(src->id());
  std::string s;
  for (int k = 0; k < std::max(1, any ? hand_n_ : 0); ++k) {
    const int n = any ? hand_[static_cast<size_t>(k)] : src->id() == "sampler" ? 60 : 0;
    s += (k ? " " : "") + note_name(n);
  }
  return s;
}

void App::toggle_step(int idx) {  // engine lock held
  auto& st = e_.track(t_).pattern.rows[static_cast<size_t>(step_row())][static_cast<size_t>(idx)];
  keep_steps("STEP");
  st.on = !st.on;
  if (st.on) put_hand(st);
}

// Stopped, a held step sounds with its own settings, so a lock is something I hear as I turn it.
void App::hear_step(bool on) {  // engine lock held
  for (int n : hearing_) e_.note_off(t_, n);
  hearing_.clear();
  if (!on) { if (!e_.playing()) e_.release_locks(t_); return; }
  if (e_.playing() || held_step_ < 0) return;
  const auto& st = e_.track(t_).pattern.rows[static_cast<size_t>(step_row())][static_cast<size_t>(held_step_)];
  e_.hear_locks(t_, held_step_);
  if (!st.on) return;
  const std::string id(e_.track(t_).source()->id());
  if (id == "strike") hearing_.push_back(strike_row_ + (st.accent ? 8 : 0));
  else { hearing_.push_back(st.note); for (int c : st.chord) if (c != engine::kNoNote) hearing_.push_back(c); }
  for (int n : hearing_) e_.note_on(t_, n, st.vel);
}

// SEQ RECORD here with the sequencer stopped: what I played goes in the selected step when the last
// pad comes up, and the next thing I play goes after it.
void App::write_down() {  // engine lock held
  auto& pat = e_.track(t_).pattern;
  const int idx = std::clamp(step_sel_, 0, pat.length - 1), len = std::min(write_len_, pat.length - idx);
  keep_steps("WRITE");
  auto put = [&](engine::Step& st, float vel) {
    st = engine::Step{};
    st.on = true;
    st.vel = vel;
    const uint8_t most = write_press_.empty() ? uint8_t{0} : *std::max_element(write_press_.begin(), write_press_.end());
    if (most < 8) return;  // a hit, not a lean
    for (size_t i = 0; i < st.curve.size(); ++i) st.curve[i] = write_press_[i * (write_press_.size() - 1) / (st.curve.size() - 1)];
    st.lean = 100; st.lean_shape = 0;  // PLAYED
  };
  std::string what = hand_text();
  if (e_.track(t_).source()->id() == "strike") {
    int n = 0;
    for (int note = 0; note < 16; ++note) if (write_hits_[static_cast<size_t>(note)] > 0) {
      auto& st = pat.rows[static_cast<size_t>(note % 8)][static_cast<size_t>(idx)];
      put(st, write_hits_[static_cast<size_t>(note)]);
      st.accent = note >= 8;
      if (len > 1) st.span = len;  // held: a roll, a choke, a bend
      ++n;
    }
    if (n > 1) what = std::to_string(n) + " DRUMS";
  } else {
    float vel = 0;
    for (float v : write_hits_) vel = std::max(vel, v);
    auto& st = pat.rows[0][static_cast<size_t>(idx)];
    put(st, vel);
    st.shape = 0;
    put_hand(st);
    if (len > 1) st.span = len;
  }
  write_hits_.fill(0); write_press_.clear();
  step_sel_ = (idx + len) % pat.length;
  step_page_ = step_sel_ / engine::kPageSteps;
  say("STEP " + std::to_string(idx + 1) + ": " + what + (len > 1 ? " · " + std::to_string(len) + " STEPS" : "") + " · NEXT IS " + std::to_string(step_sel_ + 1), 1200);
}

void App::let_go_of_step() {  // engine lock held
  if (held_step_ < 0) return;
  hear_step(false);
  held_step_ = -1;
  held_pad_ = 0;
  for (auto& k : knob_) k = Pickup{};
}

// One pad, or the ENCODER's push on the selected step. What it does is settled when it's let go,
// because holding it is how one step is edited.
void App::step_pad(int p, bool down, bool push) {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  if (!step_sequenced()) {
    if (!down) return;
    if (src && src->id() == "empty") { pos_ = 0; open_list(ListState::Mode::Source); }  // as on SOUND: an empty track asks for a sound
    else say(std::string(src ? src->spec().name : "SOURCE") + " RUNS FREE: NO STEPS");
    return;
  }
  auto& pat = tr.pattern;
  if (down) {  // the page turned as the finger came down: it was aimed at the one before
    if (!push && flip_from_ >= 0 && now_ - flip_at_ < 200) step_page_ = flip_from_;
    flip_from_ = -1;
  }
  step_touch_at_ = now_;
  const int idx = step_page_ * engine::kPageSteps + p - 1, by = push ? 17 : p;
  const auto row = static_cast<size_t>(step_row());
  if (!down) {
    if (held_step_ < 0 || held_pad_ != by) return;
    const int was = held_step_;
    const bool edited = held_edited_;
    let_go_of_step();
    if (edited) return;  // it was held to change something: that doesn't toggle it
    if (gen_page_) { say("HOLD A STEP AND TURN A KNOB TO LOCK GEN THERE", 1200); return; }  // the steps aren't on this screen: changing one unseen helps nobody
    if ((!step_edit_ && !step_vals_) || push) toggle_step(was);
    return;
  }
  if (idx >= pat.length) { say("PAST THE END · THE PATTERN IS " + std::to_string(pat.length) + " STEPS"); return; }
  if (erase_ && step_vals_) { step_sel_ = idx; value_clear(idx); return; }
  if (erase_) {
    keep_steps("ERASE");
    step_sel_ = idx;
    pat.rows[row][static_cast<size_t>(idx)] = engine::Step{};
    bool any = false;
    for (const auto& r : pat.rows) any |= r[static_cast<size_t>(idx)].on;
    if (!any) pat.locks[static_cast<size_t>(idx)].fill(engine::Lock{});
    say("CLEARED STEP " + std::to_string(idx + 1));
    return;
  }
  if (held_step_ >= 0 && held_step_ != idx) {
    if (now_ - held_at_ >= 250) {  // the start is held: this is where the note ends
      held_edited_ = true;
      if (idx < held_step_) { say("THE END COMES AFTER THE START"); return; }
      keep_steps("LENGTH");
      auto& st = pat.rows[row][static_cast<size_t>(held_step_)];
      if (!st.on) { st.on = true; put_hand(st); }
      const int n = idx - held_step_ + 1;
      if (st.span == n) { st.span = 0; st.gate = engine::Step{}.gate; say("STEP " + std::to_string(held_step_ + 1) + " · ONE STEP", 900); return; }  // the same end again takes it back
      st.span = n;
      say("STEP " + std::to_string(held_step_ + 1) + " TO " + std::to_string(idx + 1), 900);
      return;
    }
    const int was = held_step_;  // a quick run over the pads: the first isn't lost
    const bool edited = held_edited_;
    let_go_of_step();
    if (!edited && !step_edit_ && !step_vals_ && !gen_page_) toggle_step(was);
  }
  held_step_ = step_sel_ = idx; held_pad_ = by; held_at_ = now_; held_edited_ = false;
  if (auto* st = dynamic_cast<dsp::Strike*>(src)) st->select(strike_row_);
  for (auto& k : knob_) k = Pickup{};
  if ((step_edit_ || step_vals_) && !push) hear_step(true);
}

std::optional<App::KnobTarget> App::step_knob_target(int col) {
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  if (!step_sequenced()) return std::nullopt;
  if (gen_page_) {
    const int i = gen_index(gen_page_n_ * kPerPage + slot(col));
    if (held_step_ >= 0 || i < 0 || i >= engine::kGenParams) return std::nullopt;  // GEN's locks turn relative to the value
    return KnobTarget{&tr.gen.v[static_cast<size_t>(i)], 0, engine::Gen::to01(i, tr.gen.v[static_cast<size_t>(i)])};
  }
  if (step_vals_) return value_target(col);
  if (!step_note_) {
    auto* d = dev();
    const int idx = dev_param(d, col), at = lock_step(), voice = lock_voice(d, idx);
    if (idx < 0) return std::nullopt;
    if (at < 0) return KnobTarget{d, idx + 1000 * (voice + 1), d->get(idx)};
    const auto* l = tr.pattern.find_lock(at, pos_, idx, voice);
    return KnobTarget{&tr.pattern.locks[static_cast<size_t>(at)], idx + 1000 * (pos_ + 1), l ? l->value : d->get(idx)};
  }
  auto& st = sel_step();
  auto& pat = tr.pattern;
  auto norm = [](float v, float lo, float hi) { return (v - lo) / (hi - lo); };
  const bool strike = src->id() == "strike";
  if (step_more_ == 2) {
    if (slot(col) == 0) return KnobTarget{&st.lean, 0, static_cast<float>(st.lean) / 100.0f};
    if (slot(col) == 1) return KnobTarget{&st.lean_shape, 0, norm(static_cast<float>(st.lean_shape), 0, engine::kLeanCount - 1)};
    if (slot(col) == 2) return KnobTarget{&st.gate, 0, norm(static_cast<float>(st.gate), 0, engine::kGateCount - 1)};
    return std::nullopt;
  }
  switch ((step_more_ ? 2 : 0) * 3 + slot(col)) {
    case 0: if (strike) return KnobTarget{&strike_row_, 0, (static_cast<float>(strike_row_) + 0.5f) / 8};
            if (src->id() == "stretch") return std::nullopt;
            return KnobTarget{&st.note, 0, norm(static_cast<float>(st.note), src->tuning() >= 0 ? -12.0f : 36.0f, src->tuning() >= 0 ? 36.0f : 84.0f)};
    case 1: return KnobTarget{&st.vel, 0, st.vel};
    case 2: return KnobTarget{&st.gate, 0, norm(static_cast<float>(st.gate), 0, engine::kGateCount - 1)};
    case 3: return KnobTarget{&st.prob, 0, static_cast<float>(st.prob) / 100.0f};
    case 4: return KnobTarget{&st.cond, 0, norm(static_cast<float>(st.cond), 0, engine::kCondCount - 1)};
    case 5: return KnobTarget{&st.micro, 0, norm(static_cast<float>(st.micro), -12, 12)};
    case 6: return KnobTarget{&st.ratchet, 0, norm(static_cast<float>(st.ratchet), 1, 8)};
    case 7: if (strike || src->id() == "stretch" || st.shape == engine::kChordRec) return std::nullopt;
            return KnobTarget{&st.shape, 0, norm(static_cast<float>(st.shape), 0, engine::kChordShapeCount - 1)};
    case 8: return KnobTarget{&st.accent, 0, st.accent ? 1.0f : 0.0f};
    case 9: return KnobTarget{&pat.length, 0, norm(static_cast<float>(pat.length), 1, engine::kSteps)};
    case 10: return KnobTarget{&pat.speed, 0, norm(static_cast<float>(pat.speed), 0, engine::kSpeedCount - 1)};
    case 11: return KnobTarget{&pat.swing, 0, norm(pat.swing, 50, 75)};
    default: return std::nullopt;
  }
}

void App::step_knob(int col, float pos01, float delta) {
  if (std::fabs(delta) > 0) {
    if ((step_note_ || step_vals_) && follow_ && !busy_with_steps()) step_page_ = step_sel_ / engine::kPageSteps;  // back to the step it changes
    step_touch_at_ = now_;
  }
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  if (!step_sequenced()) return;
  auto& pat = tr.pattern;
  if (gen_page_) { gen_knob(col, pos01, delta); return; }
  if (step_vals_) { if (held_step_ >= 0) held_edited_ = true; value_knob(col, pos01); return; }
  if (!step_note_) {
    auto* d = dev();
    const int idx = dev_param(d, col), at = lock_step();
    if (idx < 0) return;
    value_ = {pos_, idx};
    const int voice = lock_voice(d, idx);
    const std::string label = d->label(idx);
    lane_param_ = idx; lane_of_ = page_key(d);
    if (at < 0 && erase_) {  // ERASE + a knob: the setting is the same on every step again
      keep_steps("LOCKS");
      for (int s = 0; s < engine::kSteps; ++s) pat.clear_lock(s, pos_, idx, voice);
      e_.release_locks(t_);
      say(label + ": THE SAME ON EVERY STEP");
      return;
    }
    if (at < 0) {  // nothing held: the sound itself, as on SOUND
      turn_param(d, idx, pos01);
      if (e_.seq_rec && e_.playing()) { e_.record_lock(t_, pos_, idx, voice, d->get(idx)); d->set_lock(idx, d->get(idx), voice); tr.locked = true; }
      return;
    }
    if (held_step_ >= 0) held_edited_ = true;
    if (erase_) {
      pat.clear_lock(at, pos_, idx, voice);
      if (!e_.playing()) e_.hear_locks(t_, at);
      say("STEP " + std::to_string(at + 1) + ": " + label + " AS THE REST");
      return;
    }
    if (!pat.set_lock(at, pos_, idx, voice, pos01)) { say("8 SETTINGS A STEP IS ALL IT HOLDS"); return; }
    if (held_step_ >= 0 || !e_.playing()) { d->set_lock(idx, pos01, voice); tr.locked = true; }  // heard now; the sequencer applies it again each pass
    if (!pat.has_locks(at)) return;
    bool any = false;
    for (const auto& r : pat.rows) any |= r[static_cast<size_t>(at)].on;
    if (!any) say("STEP " + std::to_string(at + 1) + " HAS NO NOTE · IT CHANGES THE SOUND FROM THERE", 1200);
    else if (tr.bypass[static_cast<size_t>(pos_)]) say(std::string(d->spec().name) + " IS OFF · TURN IT ON IN EFFECTS", 1200);
    return;
  }
  if (held_step_ >= 0) held_edited_ = true;
  if (step_more_ == 0) note_lane_ = slot(col);
  if (step_more_ == 0 && slot(col) != 0 && slot(col) != 4) value_ = {-1, slot(col) == 1 ? 0 : slot(col) == 2 ? 1 : slot(col) == 3 ? 2 : 4};
  if (step_more_ == 1 && slot(col) == 0) value_ = {-1, 3};
  if (step_more_ == 2 && slot(col) == 0) value_ = {-1, 5};
  auto& st = sel_step();
  const bool strike = src->id() == "strike";
  if (step_more_ == 2) {
    if (!st.on) { say("PRESSURE: PICK A STEP THAT PLAYS"); return; }
    const bool played = std::any_of(st.curve.begin(), st.curve.end(), [](uint8_t c) { return c > 0; });
    if (slot(col) == 0) {
      st.lean = static_cast<int>(std::lround(pos01 * 100));
      if (!played && st.lean_shape == 0) st.lean_shape = 1;  // nothing recorded to scale: start with a rise
      if (strike && st.steps() <= 1.0f) say("A TAP CAN'T LEAN · TURN LENGTH PAST 1", 1200);
    }
    if (slot(col) == 1) {
      const int s = static_cast<int>(std::lround(pos01 * (engine::kLeanCount - 1)));
      if (s == 0 && !played) say("NOTHING PLAYED HERE · SEQ RECORD WRITES IT", 1200);
      st.lean_shape = s == 0 && !played ? 1 : s;
    }
    if (slot(col) == 2) st.span = 0, st.gate = static_cast<int>(std::lround(pos01 * (engine::kGateCount - 1)));
    return;
  }
  if (!st.on && !(step_more_ && slot(col) >= 3) && !(strike && !step_more_ && slot(col) == 0)) say("STEP " + std::to_string(step_sel_ + 1) + " IS EMPTY · TAP IT TO ADD A NOTE", 1200);
  switch ((step_more_ ? 2 : 0) * 3 + slot(col)) {
    case 0: {  // NOTE
      if (strike) { strike_row_ = std::clamp(static_cast<int>(pos01 * 7.99f), 0, 7); static_cast<dsp::Strike*>(src)->select(strike_row_); break; }
      if (src->id() == "stretch") { say("STRETCH: STEPS RETRIGGER IT"); break; }
      const int old = st.note;
      st.note = src->tuning() >= 0 ? static_cast<int>(std::lround(pos01 * 48.0f)) - 12 : 36 + static_cast<int>(std::lround(pos01 * 48.0f));
      {  // it stops at the scale's notes
        const int base = src->tuning() >= 0 ? 0 : 60;
        st.note = base + dsp::scale_snap(tr.scale < 0 ? dsp::kChromatic : tr.scale, src->tuning(), st.note - base);
      }
      if (st.shape == engine::kChordRec) { for (int& c : st.chord) if (c != engine::kNoNote) c += st.note - old; }
      else set_chord(st, st.shape);
      break;
    }
    case 1: st.vel = pos01; break;
    case 2: st.span = 0; st.gate = static_cast<int>(std::lround(pos01 * (engine::kGateCount - 1))); break;
    case 3: st.prob = static_cast<int>(std::lround(pos01 * 20.0f)) * 5; break;
    case 4: st.cond = static_cast<int>(std::lround(pos01 * (engine::kCondCount - 1))); break;
    case 5: st.micro = static_cast<int>(std::lround(pos01 * 24.0f)) - 12; break;
    case 6: st.ratchet = 1 + static_cast<int>(std::lround(pos01 * 7.0f)); break;
    case 7:
      if (strike || src->id() == "stretch") { say("CHORDS: LATTICE, WAVETABLE, SWARM, SAMPLER"); break; }
      set_chord(st, static_cast<int>(std::lround(pos01 * (engine::kChordShapeCount - 1))));
      break;
    case 8: st.accent = pos01 > 0.5f; break;
    case 9:
      pat.length = 1 + static_cast<int>(std::lround(pos01 * (engine::kSteps - 1)));
      step_page_ = std::min(step_page_, (pat.length - 1) / engine::kPageSteps);
      step_sel_ = std::min(step_sel_, pat.length - 1);
      break;
    case 10: pat.speed = static_cast<int>(std::lround(pos01 * (engine::kSpeedCount - 1))); break;
    case 11: pat.swing = 50.0f + std::round(pos01 * 25.0f); break;
    default: break;
  }
}

void App::step_encoder(int delta) {
  step_touch_at_ = now_;
  auto& tr = e_.track(t_);
  if (!step_sequenced()) { say("NO STEPS ON THIS TRACK", 900); return; }
  if (borrowed(now_)) {  // SAMPLE held: the drum, or the note a step will write
    taps_[static_cast<size_t>(Button::Sample)].at = now_ - 12;
    if (auto* st = dynamic_cast<dsp::Strike*>(tr.source())) { strike_row_ = ((strike_row_ + delta) % 8 + 8) % 8; st->select(strike_row_); }
    else {
      const std::string of = std::to_string(t_) + std::string(tr.source()->id());
      if (hand_n_ == 0 || hand_of_ != of) { hand_of_ = of; hand_n_ = 1; hand_[0] = tr.source()->id() == "sampler" ? 60 : 0; }
      for (int k = 0; k < hand_n_; ++k) {  // up and down the scale, each note on its own, so a chord stays in key
        const int base = tr.source()->tuning() >= 0 ? 0 : 60, sc = tr.scale_now(), tu = tr.source()->tuning();
        auto& n = hand_[static_cast<size_t>(k)];
        n = base + dsp::scale_note(sc, tu, dsp::scale_index(sc, tu, n - base) + delta);
      }
    }
    say("STEPS WRITE " + hand_text(), 900);
    return;
  }
  if (gen_page_) { gen_page_n_ = std::clamp(gen_page_n_ + delta, 0, gen_pages() - 1); for (auto& k : knob_) k = Pickup{}; return; }
  if (writing() && !e_.playing() && any_note_held()) {  // still holding what I'm writing: how long it lasts
    write_len_ = std::clamp(write_len_ + delta, 1, std::min(64, tr.pattern.length));
    say(write_len_ == 1 ? std::string("LASTS 1 STEP") : "LASTS " + std::to_string(write_len_) + " STEPS", 900);
    return;
  }
  if (held_step_ >= 0 && step_vals_) { held_edited_ = true; value_step(delta); return; }
  if (held_step_ >= 0) {  // which device this step changes
    held_edited_ = true;
    const int n = static_cast<int>(tr.lane.size());
    pos_ = ((pos_ + delta) % n + n) % n;
    step_note_ = false;
    for (auto& k : knob_) k = Pickup{};
    return;
  }
  step_sel_ = std::clamp(step_sel_ + delta, 0, std::max(0, tr.pattern.length - 1));
  step_page_ = step_sel_ / engine::kPageSteps;
  for (auto& k : knob_) k = Pickup{};
}

void App::step_b(int i) {
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  const bool sh = shift();
  if (src && src->id() == "empty") { if (i == 2) { pos_ = 0; open_list(ListState::Mode::Source); } return; }
  if (!step_sequenced()) { say(std::string(src ? src->spec().name : "SOURCE") + " RUNS FREE: NO STEPS", 900); return; }
  if (held_step_ >= 0) held_edited_ = true;  // a page turned while a step is held: it was held for that
  for (auto& k : knob_) k = Pickup{};
  if (gen_page_) {
    auto& g = tr.gen;
    if (i < 2) {  // NOTES and FEEL
      const int lo = i == 0 ? 0 : gen_split(), hi = i == 0 ? gen_split() : gen_pages();
      gen_page_n_ = gen_page_n_ >= lo && gen_page_n_ + 1 < hi ? gen_page_n_ + 1 : lo;
      return;
    }
    if (sh) {  // SHIFT + B3: PRINT, undoable with SHIFT + −
      if (g.v[0] == engine::kGenOff) { say("GEN IS OFF: NOTHING TO PRINT"); return; }
      Edit u;
      u.t = t_;
      u.pattern = std::make_shared<engine::Pattern>(tr.pattern);
      u.gen_mode = g.v[0];
      const int n = e_.print_gen(t_);
      undo_.push_back(std::move(u));
      if (undo_.size() > 64) undo_.erase(undo_.begin());
      redo_.clear();
      gen_page_ = false;
      say("PRINTED " + std::to_string(n) + " STEPS · SHIFT + − UNDOES", 1400);
      return;
    }
    ++g.seed;
    if (g.v[0] == engine::kGenOff) start_gen();
    else say("GEN · NEW SEED " + std::to_string(g.seed), 800);
    return;
  }
  if (sh && i == 0) { e_.fill = !e_.fill; say(e_.fill ? "FILL ON" : "FILL OFF"); return; }
  if (sh && i == 1 && e_.track(t_).source()->id() != "strike") { say("ROWS IS FOR STRIKE'S DRUMS", 900); return; }
  if (sh && i == 1) {  // ROWS: fewer, larger rows
    static constexpr int kZoom[] = {0, 4, 2, 1};
    int k = 0;
    while (k < 3 && kZoom[k] != step_rows_) ++k;
    step_rows_ = kZoom[(k + 1) % 4];
    say(step_rows_ ? "ROWS " + std::to_string(step_rows_) : std::string("ROWS ALL"), 800);
    return;
  }
  if (sh) { gen_page_ = true; step_edit_ = false; return; }
  if (i == 0) {
    if (step_note_) step_more_ = (step_more_ + 1) % 3;
    else { step_note_ = true; step_vals_ = false; step_more_ = 0; }
    return;
  }
  if (i == 2) {
    if (step_vals_) value_step(1);
    else { step_vals_ = true; step_note_ = false; }
    return;
  }
  if (step_note_ || step_vals_) { step_note_ = step_vals_ = false; return; }
  auto* d = dev();
  if (page(d) + 1 < dev_pages(d)) { page_[page_key(d)] = page(d) + 1; return; }
  const int n = static_cast<int>(tr.lane.size());
  for (int k = 1; k <= n; ++k) {  // past its last page: the next effect that's on, and round to the engine
    pos_ = (pos_ + 1) % n;
    if (pos_ == 0 || !tr.bypass[static_cast<size_t>(pos_)]) break;
  }
  page_[page_key(dev())] = 0;
  if (n > 1) say(std::string(dev()->spec().name), 700);
}

// SEQ + SAMPLE: the steps, with the sound under the knobs. SEQ + KNOB FX: with an effect, and again for the next one.
void App::steps_of(bool effects) {
  const bool here = view_ == View::Step && !step_note_ && !step_vals_ && !gen_page_;
  if (view_ != View::Step) open_steps(false);
  auto g = e_.lock();
  let_go_of_step();
  if (!step_sequenced()) return;
  step_note_ = step_vals_ = gen_page_ = false;
  for (auto& k : knob_) k = Pickup{};
  const auto& tr = e_.track(t_);
  const int n = static_cast<int>(tr.lane.size()), was = pos_;
  if (!effects) { pos_ = 0; return; }
  const int first = tr.second() ? 2 : 1;
  if (first >= n) { say("NO EFFECTS ON THIS TRACK", 1200); return; }
  bool any = false;
  for (int k = first; k < n; ++k) any |= !tr.bypass[static_cast<size_t>(k)];
  int at = here && was >= first ? was : first - 1;
  for (int k = 0; k < n; ++k) { at = at + 1 >= n ? first : at + 1; if (!any || !tr.bypass[static_cast<size_t>(at)]) break; }  // the ones that are on; all of them if none is
  pos_ = at;
  page_[page_key(dev())] = 0;
  say(std::string(dev()->spec().name) + (any ? "" : " IS OFF · KNOB FX TURNS IT ON"), 1200);
}

// SEQ + LOOP: what I just played becomes steps, though nothing was recording. LOOP on its own keeps the sound of it.
void App::capture() {
  {
    auto g = e_.lock();
    if (!step_sequenced()) { say("NO STEPS ON THIS TRACK", 1200); return; }
    if (!e_.capture_count()) { say(e_.playing() ? "PLAY SOMETHING FIRST, THEN SEQ + LOOP KEEPS IT" : "CAPTURE LISTENS WHILE THE SONG PLAYS · PRESS PLAY", 2200); return; }
    let_go_of_step();
    keep_steps("CAPTURE");
    const int n = e_.capture(t_);
    if (!n) { undo_.pop_back(); return; }
    say(std::to_string(n) + (n == 1 ? " NOTE IS A STEP NOW" : " NOTES ARE STEPS NOW") + " · SHIFT + − UNDOES", 2200);
  }
  const std::string said = overlay_; const int64_t until = overlay_until_;
  if (view_ != View::Step) open_steps(false);
  overlay_ = said; overlay_until_ = until;
}

// Forgotten when I move to another track, and half a minute after I last played.
void App::watch_capture() {  // engine lock held
  if (e_.capture_changes() != cap_seen_ || e_.capture_held()) { cap_seen_ = e_.capture_changes(); cap_at_ = now_; }
  if (e_.capture_count() && (e_.capture_track() != t_ || now_ - cap_at_ > 30000)) { e_.capture_forget(); cap_seen_ = e_.capture_changes(); }
}

// Playing: the sixteen on the pads are the sixteen being heard, unless I'm busy with some.
void App::follow_steps() {  // engine lock held
  if (view_ != View::Step || !follow_ || !e_.playing() || gen_page_ || held_step_ >= 0 || step_edit_ || !step_sequenced() || list_.mode != ListState::Mode::None || busy_with_steps()) return;
  const int at = e_.track_step(t_);
  if (at < 0 || at / engine::kPageSteps == step_page_) return;
  flip_from_ = step_page_; flip_at_ = now_;
  step_page_ = at / engine::kPageSteps;
  if (step_note_ || step_vals_) { step_sel_ = std::min(step_page_ * engine::kPageSteps + step_sel_ % engine::kPageSteps, e_.track(t_).pattern.length - 1); for (auto& k : knob_) k = Pickup{}; }  // the step I'm on is always one I can see
}
bool App::following() const { return follow_ && e_.playing() && e_.track(t_).pattern.length > engine::kPageSteps && !step_edit_ && !busy_with_steps(); }

void App::step_minus_plus(int dir) {
  step_touch_at_ = now_;
  if (!step_sequenced()) { say("NO STEPS ON THIS TRACK", 900); return; }
  if (gen_page_) { gen_page_n_ = std::clamp(gen_page_n_ + dir, 0, gen_pages() - 1); for (auto& k : knob_) k = Pickup{}; return; }
  auto& pat = e_.track(t_).pattern;
  const int len = pat.length, pages = std::max(1, (len + engine::kPageSteps - 1) / engine::kPageSteps);
  const int to = std::clamp(step_page_ + dir, 0, pages - 1);
  if (dir < 0 && erase_) {  // ERASE + -: the last sixteen come off
    if (len <= engine::kPageSteps) { say("16 STEPS OR FEWER: NOTHING TO TAKE OFF"); return; }
    keep_steps("LENGTH");
    pat.length = (len - 1) / engine::kPageSteps * engine::kPageSteps;
    step_sel_ = std::min(step_sel_, pat.length - 1);
    step_page_ = std::min(step_page_, (pat.length - 1) / engine::kPageSteps);
    say(std::to_string(pat.length) + " STEPS NOW · SHIFT + − UNDOES", 1500);
    return;
  }
  if (to == step_page_) {
    if (dir < 0) { say("THE FIRST STEPS", 900); return; }
    if (len >= engine::kSteps) { say(std::to_string(engine::kSteps) + " STEPS IS THE LONGEST", 1200); return; }
    if (now_ - longer_at_ > 3000) { longer_at_ = now_; say("THESE ARE THE LAST · + AGAIN ADDS 16 STEPS", 3000); return; }
    longer_at_ = -100000;
    keep_steps("LENGTH");
    pat.length = std::min(engine::kSteps, pages * engine::kPageSteps + engine::kPageSteps);
    step_page_ = pages;
    if (held_step_ >= 0) held_edited_ = true;
    else { step_sel_ = step_page_ * engine::kPageSteps; for (auto& k : knob_) k = Pickup{}; }
    say(std::to_string(pat.length) + " STEPS NOW", 1200);
    return;
  }
  step_page_ = to;
  if (held_step_ >= 0) held_edited_ = true;  // held on, so its end can be on another page
  else { step_sel_ = std::min(len - 1, step_page_ * engine::kPageSteps + step_sel_ % engine::kPageSteps); for (auto& k : knob_) k = Pickup{}; }
}

void App::step_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  m.view = "STEP";
  if (!step_sequenced()) {
    const std::string name = src ? src->spec().name : "SOURCE";
    m.device = name;
    m.vis = screen::Model::Vis::Text;
    const bool empty = src && src->id() == "empty";
    m.visual_big = empty ? "NO SOUND YET" : "RUNS FREE";
    m.visual_lines = empty ? std::vector<std::string>{"This track is empty.", "Push the ENCODER, B3 or a", "pad to pick a sound for it."}
                           : std::vector<std::string>{name + " plays on its own clock,", "so it takes no steps or locks.", "SAMPLE RECORD captures into it."};
    m.b = {"—", "—", empty ? "ENGINE" : "—"};
    m.acts = {"—", "—", "—", "—"};
    return;
  }
  if (gen_page_) { gen_model(m); return; }
  auto& pat = tr.pattern;
  const bool strike = src->id() == "strike";
  const int pages = (pat.length + engine::kPageSteps - 1) / engine::kPageSteps;
  step_page_ = std::clamp(step_page_, 0, pages - 1);
  step_sel_ = std::clamp(step_sel_, 0, pat.length - 1);
  m.acts = {"—", "—", "—", "—"};
  const int at = lock_step();
  auto* d = dev();
  const int n_pages = dev_pages(d), pg_now = std::min(page(d), n_pages - 1);
  const std::string drum = strike ? params::kStrikeVoices[strike_row_].name : "";
  const std::string sound = pos_ == 0 ? (strike ? drum : std::string(src->spec().name)) : std::string(d->spec().name);
  const bool one = at >= 0 || step_note_;  // a note is always one step's; the sound is every step's until one is held
  const int looking = at >= 0 ? at : step_sel_;
  m.view = one ? "STEP " + std::to_string(looking + 1) : "ALL STEPS";
  m.device = one ? step_text(looking) : sound;  // which tab it is, the tabs say
  m.page = step_note_ ? std::to_string(step_more_ + 1) + "/3" : std::to_string(pg_now + 1) + "/" + std::to_string(n_pages);
  const bool sh = shift();
  m.b = {sh ? (e_.fill ? "FILL ON" : "FILL") : "NOTE", sh ? (!strike ? std::string("—") : step_rows_ ? "ROWS " + std::to_string(step_rows_) : std::string("ROWS ALL")) : pos_ > 0 ? std::string(d->spec().name) : strike ? drum : "SOUND",
         sh ? (tr.gen.on() ? std::string("GEN ") + engine::kGenModes[tr.gen.v[0]] : std::string("GEN")) : "VALUES"};
  m.b_on = sh ? -1 : step_vals_ ? 2 : step_note_ ? 0 : 1;
  m.right = e_.fill ? "FILL" : pages > 1 ? std::to_string(step_page_ * 16 + 1) + "-" + std::to_string(std::min(pat.length, step_page_ * 16 + 16)) + (e_.playing() && follow_ && !following() ? " STAY" : "") : "";  // REC shows in red in the status bar
  m.acts_wide = borrowed(now_) ? "PADS PLAY · STEPS WRITE " + hand_text() : "TAP ADDS " + hand_text() + (hand_text().size() > 8 ? " · HOLD: EDIT ONE" : step_note_ ? " · ENCODER: WHICH STEP" : " · HOLD ONE: ONLY IT");
  if (held_step_ >= 0) m.acts_wide = "ONLY STEP " + std::to_string(at + 1) + " · TAP WHERE ITS NOTE ENDS";
  else if (writing()) m.acts_wide = e_.playing() ? "RECORDING WHAT THE PADS PLAY" : any_note_held() ? "ENCODER: LONGER OR SHORTER · NOW " + std::to_string(write_len_) : "PLAY: INTO STEP " + std::to_string(step_sel_ + 1) + " · HOLD + ENCODER: LENGTH";
  else if (step_edit_) m.acts_wide = "PADS PICK A STEP · PUSH: ON OR OFF";
  const bool plays = step_plays(looking, step_note_ ? 0 : pos_);
  const std::string missing = strike && (step_note_ || pos_ == 0) ? "NO " + drum + " HERE" : "NOTHING PLAYS HERE";
  if (one && !plays && !writing() && !borrowed(now_)) m.acts_wide = held_step_ >= 0 ? missing + " · TAP IT TO ADD " + hand_text() : missing + " · PUSH ADDS " + hand_text();
  if (const int from = one ? held_from(looking) : -1; from >= 0 && !writing() && !borrowed(now_)) m.acts_wide = "HELD FROM STEP " + std::to_string(from + 1) + " · SET ITS LENGTH THERE";
  if (one && !e_.fill) {  // how long it lasts, whichever tab I'm on
    const auto& st0 = pat.rows[static_cast<size_t>(step_row())][static_cast<size_t>(looking)];
    if (st0.on && st0.steps() > 1.0f) m.right = length_text(st0) + " LONG";
  }
  // Every tab has the sixteen steps that are on the pads, in the same columns, and STRIKE has all its drums there.
  // The whole pattern is the strip above them.
  m.vis = screen::Model::Vis::Grid;
  const int row = step_row(), ph = e_.track_step(t_);
  const bool gen_on = tr.gen.on() && tr.gen.v[0] != engine::kGenAnd && tr.gen.v[0] != engine::kGenMask;
  const int64_t kk = e_.track_k(t_);
  const int64_t pass_base = kk >= 0 ? kk - kk % pat.length : 0;
  auto state_of = [&](int r, int s, bool show_locks) {
    const auto& st = pat.rows[static_cast<size_t>(r)][static_cast<size_t>(s)];
    const bool locks = show_locks && pat.has_locks(s);
    int v = s >= pat.length ? 6 : st.on ? (st.accent ? 3 : locks ? 4 : 2) : locks ? 5 : 0;
    if (v == 0 && s < pat.length) for (int from = s - 1; from >= 0; --from) {  // still sounding from an earlier step
      const auto& e = pat.rows[static_cast<size_t>(r)][static_cast<size_t>(from)];
      if (e.on) { if (static_cast<float>(from) + e.steps() > static_cast<float>(s)) v = 8; break; }
    }
    if (v == 0 && gen_on && show_locks && tr.gen.pulse(pass_base + s)) v = 7;  // where GEN has a pulse this pass
    if (s == ph) v += 16;
    if (st.on && st.lean > 0) v += 32;  // leaned on
    return v;
  };
  m.grid.clear(); m.grid_labels.clear(); m.grid_notes.clear(); m.grid_lo.clear(); m.grid_hi.clear(); m.strip.clear();
  m.steps_left = 34;
  if (pages > 1 && !(step_note_ && step_more_ == 2)) {
    m.strip_page = step_page_;
    for (int k = 0; k < pat.length; ++k) m.strip.push_back((step_plays(k, 0) ? 2 : step_plays(k, 1) ? 1 : 0) | (k == ph ? 4 : 0));
  }
  // The setting under the grid is there when there's something to see: a step held, or steps with values
  // of their own. Until then the pattern has the room.
  int lane_idx = -1;
  if (!step_note_ && !step_vals_) {
    lane_idx = lane_of_ == page_key(d) ? lane_param_ : -1;
    if (lane_idx < 0) for (int i : plist(d)) if (i >= 0 && d->label(i) != "DRUM") { lane_idx = i; break; }
    bool any = at >= 0;
    if (lane_idx >= 0) for (int i = 0; i < engine::kPageSteps; ++i) any |= pat.find_lock(step_page_ * engine::kPageSteps + i, pos_, lane_idx, lock_voice(d, lane_idx)) != nullptr;
    if (!any || strike) lane_idx = -1;  // the drums need the room for their names: VALUES has it
  }
  if (strike) {
    // ROWS zoom: a window of voices that always holds the one being edited
    const int n = step_rows_ ? std::min(step_rows_, 8) : 8;
    const int first = std::clamp(row - n / 2, 0, 8 - n);
    m.grid_rows = n;
    for (int r = first; r < first + n; ++r) {
      m.grid_labels.push_back(params::kStrikeVoices[r].name);
      for (int i = 0; i < engine::kPageSteps; ++i) m.grid.push_back(state_of(r, step_page_ * engine::kPageSteps + i, r == row));
    }
    m.grid_row_sel = row - first;
  } else {
    const int n = 1, first = step_page_;  // the sixteen on the pads: the strip has the rest
    m.grid_rows = n;
    for (int i = 0; i < engine::kPageSteps; ++i) m.grid.push_back(state_of(0, first * engine::kPageSteps + i, true));
    m.grid_row_sel = 0;
    if (src->id() != "stretch") {  // the tune: each note as high as it is among the ones in the pattern
      int lo = 999, hi = -999;
      auto each = [](const engine::Step& st, auto f) { f(0, st.note); for (size_t c = 0; c < st.chord.size() && c < 4; ++c) if (st.chord[c] != engine::kNoNote) f(c + 1, st.chord[c]); };
      for (int k = 0; k < pat.length; ++k) if (const auto& st = pat.rows[0][static_cast<size_t>(k)]; st.on) each(st, [&](size_t, int x) { lo = std::min(lo, x); hi = std::max(hi, x); });
      if (hi >= lo) {
        for (int k = first * engine::kPageSteps; k < (first + n) * engine::kPageSteps; ++k) {
          std::array<int8_t, 5> at_height; at_height.fill(-1);
          const engine::Step* sounding = nullptr;
          for (int from = k; from >= 0 && k < pat.length; --from) if (const auto& st = pat.rows[0][static_cast<size_t>(from)]; st.on) { if (from == k || static_cast<float>(from) + st.steps() > static_cast<float>(k)) sounding = &st; break; }
          if (sounding) each(*sounding, [&](size_t c, int x) { at_height[c] = static_cast<int8_t>(hi == lo ? 50 : (x - lo) * 100 / (hi - lo)); });
          m.grid_notes.push_back(at_height);
        }
        {
          auto brief = [&](int x) { auto s = note_name(x); return s.rfind("PIECE ", 0) == 0 ? s.substr(6) : s; };  // there's room for four letters
          m.grid_lo = brief(lo); m.grid_hi = hi == lo ? "" : brief(hi);
        }
      }
    }
  }
  m.grid_col_sel = step_sel_ / engine::kPageSteps == step_page_ ? step_sel_ % engine::kPageSteps : -1;
  const auto& st = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(std::clamp(step_sel_, 0, engine::kSteps - 1))];
  std::string note;
  if (strike) note = params::kStrikeVoices[strike_row_].name;
  else if (src->id() == "stretch") note = "TRIG";
  else note = note_name(st.note);
  if (step_vals_) {
    value_model(m);
    if (writing()) m.acts_wide = "THE PADS ARE RECORDING · ENCODER: STEP";
    return;
  }
  if (!step_note_) {  // the sound, and one of its settings across the steps
    auto cells = device_cells(d);
    const auto list = plist(d);
    if (at >= 0) for (size_t i = 0; i < list.size() && i < cells.size(); ++i) {
      if (list[i] < 0) continue;
      if (const auto* l = pat.find_lock(at, pos_, list[i], lock_voice(d, list[i]))) { cells[i].value = params::format(d->spec().params[list[i]], l->value); cells[i].bar = l->value; cells[i].label += "*"; }
    }
    fill_six(m, cells, pg_now);
    if (at >= 0) { int k = 0; for (const auto& l : pat.locks[static_cast<size_t>(at)]) k += l.pos >= 0; if (k) m.right = std::to_string(k) + " CHANGED"; }
    const int idx = lane_idx;
    if (idx >= 0) {
      const int voice = lock_voice(d, idx);
      m.lane_label = d->label(idx);
      for (int i = 0; i < engine::kPageSteps; ++i) {
        const int s = step_page_ * engine::kPageSteps + i;
        const auto* l = s < pat.length ? pat.find_lock(s, pos_, idx, voice) : nullptr;
        m.lane.push_back(s >= pat.length || (!l && !step_plays(s, pos_)) ? -2.0f : l ? l->value : -1.0f);
      }
      m.lane_base = d->get(idx);
    }
    return;
  }
  const std::vector<screen::Cell> six = step_more_ ? std::vector<screen::Cell>{
      cell("RATCHET", std::to_string(st.ratchet), static_cast<float>(st.ratchet - 1) / 7),
      cell("CHORD", st.shape == engine::kChordRec ? "REC" : engine::kChordShapes[std::clamp(st.shape, 0, engine::kChordShapeCount - 1)].name, -1),
      cell("ACCENT", st.accent ? "ON" : "OFF", -1),
      cell("STEPS", std::to_string(pat.length), static_cast<float>(pat.length) / engine::kSteps),
      cell("SPEED", engine::kSpeedNames[std::clamp(pat.speed, 0, engine::kSpeedCount - 1)], -1),
      cell("SWING", std::to_string(static_cast<int>(pat.swing)), (pat.swing - 50) / 25)} : std::vector<screen::Cell>{
      cell(strike ? "DRUM" : "NOTE", strike || st.on ? note.substr(0, 6) : "—", -1), cell("VEL", std::to_string(static_cast<int>(st.vel * 100)), st.vel),
      cell("LENGTH", length_text(st), static_cast<float>(st.gate) / (engine::kGateCount - 1)),
      cell("CHANCE", std::to_string(st.prob) + "%", static_cast<float>(st.prob) / 100), cell("COND", engine::kConds[std::clamp(st.cond, 0, engine::kCondCount - 1)], -1),
      cell("NUDGE", signed_num(st.micro), (static_cast<float>(st.micro) + 12) / 24)};
  auto blank = [&](std::initializer_list<int> which) {  // nothing there to set
    if (!st.on) for (int k : which) { auto& c = m.rows[static_cast<size_t>(k / 3)][static_cast<size_t>(k % 3)]; c.value = "—"; c.bar = -1; }
  };
  if (step_more_ == 2) {  // the step's note from start to end, and how hard it's leaned on
    fill_six(m, {cell("PRESS", st.lean ? std::to_string(st.lean) : "OFF", static_cast<float>(st.lean) / 100), cell("SHAPE", engine::kLeans[std::clamp(st.lean_shape, 0, engine::kLeanCount - 1)], -1),
                 cell("LENGTH", length_text(st), static_cast<float>(st.gate) / (engine::kGateCount - 1))}, 0);
    blank({0, 1, 2});
    m.vis = screen::Model::Vis::Press;
    for (size_t i = 0; i < m.dv.wave.size(); ++i) m.dv.wave[i] = st.on ? st.pressure(static_cast<float>(i) / static_cast<float>(m.dv.wave.size() - 1)) : 0;
    const double len = static_cast<double>(st.steps());
    m.index = static_cast<int>(std::ceil(len));
    m.visual_big = "STEP " + std::to_string(step_sel_ + 1) + " · " + (!st.on ? "OFF" : st.lean == 0 ? "NO PRESSURE" : strike && len <= 1 ? "A TAP: TOO SHORT TO LEAN" : "PRESSURE OVER " + length_text(st) + (len > 1 ? " STEPS" : " STEP"));
    if (at < 0) m.acts_wide = "ENCODER: STEP · OR SEQ RECORD AND LEAN";
    return;
  }
  fill_six(m, six, 0);
  if (step_more_ == 1) blank({0, 1, 2}); else blank({1, 2, 3, 4, 5});
  if (step_more_ == 0 && !strike) {  // one of the three that say most, across the steps
    const int which = note_lane_ == 2 || note_lane_ == 3 ? note_lane_ : 1;
    m.lane_label = which == 1 ? "VEL" : which == 2 ? "LENGTH" : "CHANCE";
    for (int i = 0; i < engine::kPageSteps; ++i) {
      const int s = step_page_ * engine::kPageSteps + i;
      const auto& e = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(s)];
      m.lane.push_back(s >= pat.length || !e.on ? -2.0f : which == 1 ? e.vel : which == 2 ? std::sqrt(std::min(1.0f, e.steps() / 16.0f)) : static_cast<float>(e.prob) / 100);
    }
  }
}

void App::mod_seq_pad(int p, bool down, float vel) {
  if (!down) return;
  auto g = e_.lock();
  auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
  mod_step_sel_ = p - 1;
  m.steps[static_cast<size_t>(p - 1)] = vel;  // how hard you hit is the step's value
  say("SEQ STEP " + std::to_string(p) + " · " + std::to_string(static_cast<int>(vel * 100)), 700);
}

}  // namespace magpie
