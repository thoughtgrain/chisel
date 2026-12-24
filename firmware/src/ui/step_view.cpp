// STEPS (SEQ): the step sequencer, page by page, and parameter locks. On STRIKE it opens on the
// drum I hit last.
//
//   pads 1-16     the steps on this page; tap to toggle, hold and turn a knob to lock
//   K1-K3         NOTE VEL LENGTH; SHIFT: CHANCE COND NUDGE
//                 with B3 MORE: RATCHET CHORD ACCENT; SHIFT: STEPS SPEED SWING
//                 B3 again, PRESSURE: how hard the step leans on its note, and the SHAPE
//   ENCODER       select a step;  −/+  the STRIKE voice
//   B1 B2 B3      STEPS 1-16 / 17-32... · GEN · MORE
//   SHIFT + B1    ROWS: the grid shows every row, or 4, 2 or 1 larger
//   SHIFT + B3    FILL
//   hold a step   K1-K3 lock the focused lane device's settings on that step;
//                 ENCODER picks the device, −/+ its page; ERASE + knob unlocks
//
// STEP EDIT (SHIFT + SEQ): one step in detail. A pad picks a step and plays it, and never turns
// it on or off, so nothing changes by accident:
//
//   ENCODER       the step before or after; push, or B3: the step on or off
//   B1            the settings' page: the note, the extras, PRESSURE
//   B2            LOCKS: the sound's own settings on this step, until B3 DONE
//
// STREAM and LOOPER run on their own clock and take no steps; an EMPTY track has none.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/params.hpp"
#include "dsp/sources.hpp"
#include "dsp/tuning.hpp"
#include "ui/app.hpp"

namespace chisel {

namespace {
screen::Cell cell(std::string label, std::string value, float bar = -1) { return {std::move(label), std::move(value), bar}; }
std::string signed_num(int v) { return (v > 0 ? "+" : "") + std::to_string(v); }
constexpr const char* kGateNames[engine::kGateCount] = {"1/8", "1/4", "1/2", "3/4", "90%", "1", "1.5", "2", "3", "4", "6", "8", "12", "16", "24", "32", "48", "64"};
constexpr const char* kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
}  // namespace

bool App::step_sequenced() { return engine::Engine::sequenced(e_.track(t_).source()); }

int App::step_row() const {
  const auto* s = e_.track(t_).source();
  return s && s->id() == "strike" ? strike_row_ : 0;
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
  if (view_ != View::Step) set_view(View::Step);
  auto g = e_.lock();
  if (lock_latched_) lock_latch(false);
  step_edit_ = edit;
  step_more_ = 0;
  if (!step_sequenced()) gen_page_ = false;
  pos_ = 0;  // locks start at the sound, not at whatever effect was open last
  if (edit) gen_page_ = false;
  if (auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source())) strike_row_ = st->selected();  // the drum I was just playing
  step_sel_ = std::clamp(step_sel_, 0, std::max(0, e_.track(t_).pattern.length - 1));
  step_page_ = step_sel_ / engine::kPageSteps;
  for (auto& k : knob_) k = Pickup{};
}

void App::lock_latch(bool on) {  // engine lock held
  lock_latched_ = on;
  held_step_ = on ? step_sel_ : -1;
  held_edited_ = on;
  for (auto& k : knob_) k = Pickup{};
  if (!on && !e_.playing()) e_.release_locks(t_);
  if (auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source()); st && on) st->select(strike_row_);
  say(on ? "LOCK STEP " + std::to_string(step_sel_ + 1) : std::string("LOCK DONE"), 800);
}

void App::toggle_step(int idx) {  // engine lock held
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  auto& st = tr.pattern.rows[static_cast<size_t>(step_row())][static_cast<size_t>(idx)];
  keep_steps("STEP");
  st.on = !st.on;
  if (st.on && src->id() != "strike") {
    st.note = last_key_note_ != engine::kNoNote ? last_key_note_ : (src->id() == "sampler" ? 60 : 0);
    set_chord(st, st.shape);
  }
}

// STEP EDIT: a pad picks the step, and plays it when the sequencer is stopped.
void App::step_edit_pad(int p, bool down) {
  if (!down) return;  // a note it started ends in pad()
  auto g = e_.lock();
  const int idx = step_page_ * engine::kPageSteps + p - 1;
  if (!step_sequenced() || erase_) { g.unlock(); step_pad(p, true); return; }
  const auto& pat = e_.track(t_).pattern;
  if (idx >= pat.length) { say("PAST THE END · LENGTH " + std::to_string(pat.length)); return; }
  step_sel_ = idx;
  for (auto& k : knob_) k = Pickup{};
  const auto& st = sel_step();
  if (!st.on || e_.playing()) return;
  const int note = e_.track(t_).source()->id() == "strike" ? strike_row_ : st.note;
  e_.note_on(t_, note, st.vel);
  held_notes_[static_cast<size_t>(p - 1)] = note;
  held_vel_[static_cast<size_t>(p - 1)] = st.vel;
}

void App::step_pad(int p, bool down) {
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
  const int idx = step_page_ * engine::kPageSteps + p - 1;
  const int row = step_row();
  if (lock_latched_) {  // latched LOCK: a pad moves the lock to that step
    if (down && idx < pat.length) { held_step_ = step_sel_ = idx; for (auto& k : knob_) k = Pickup{}; say("LOCK STEP " + std::to_string(idx + 1), 700); }
    return;
  }
  if (down) {
    if (idx >= pat.length) { say("PAST THE END · LENGTH " + std::to_string(pat.length)); return; }
    step_sel_ = idx;
    if (erase_) {
      keep_steps("ERASE");
      pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)] = engine::Step{};
      bool any = false;
      for (const auto& r : pat.rows) any |= r[static_cast<size_t>(idx)].on;
      if (!any) pat.locks[static_cast<size_t>(idx)].fill(engine::Lock{});
      say("CLEARED STEP " + std::to_string(idx + 1));
      return;
    }
    held_step_ = idx; held_edited_ = false;
    if (auto* st = dynamic_cast<dsp::Strike*>(src)) st->select(strike_row_);
    for (auto& k : knob_) k = Pickup{};
    return;
  }
  if (held_step_ != idx) return;
  held_step_ = -1;
  if (!e_.playing()) e_.release_locks(t_);  // stopped: the audition ends when you let go
  if (held_edited_) return;  // it was held to lock something: that doesn't toggle it
  if (gen_page_) { say("HOLD A STEP AND TURN A KNOB TO LOCK GEN THERE", 1200); return; }  // the steps aren't on this screen: changing one unseen helps nobody
  toggle_step(idx);
}

std::optional<App::KnobTarget> App::step_knob_target(int col) {
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  if (!step_sequenced() || held_step_ >= 0) return std::nullopt;  // locks turn relative to the value
  if (gen_page_) {
    const int i = gen_page_n_ * kPerPage + slot(col);
    if (i < 0 || i >= engine::kGenParams) return std::nullopt;
    return KnobTarget{&tr.gen.v[static_cast<size_t>(i)], 0, engine::Gen::to01(i, tr.gen.v[static_cast<size_t>(i)])};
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
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  if (!step_sequenced()) return;
  auto& pat = tr.pattern;
  if (gen_page_) { gen_knob(col, pos01, delta); return; }
  if (held_step_ >= 0) {  // parameter lock on the held step, for the focused lane device
    auto* d = dev();
    const int idx = dev_param(d, col);
    if (idx < 0) return;
    const int voice = lock_voice(d, idx);
    const std::string label = d->label(idx);
    if (erase_) { pat.clear_lock(held_step_, pos_, idx, voice); held_edited_ = true; say(label + " UNLOCKED"); return; }
    const auto* l = pat.find_lock(held_step_, pos_, idx, voice);
    const float cur = l ? l->value : d->get(idx);
    const float nv = std::clamp(cur + delta, 0.0f, 1.0f);
    if (!pat.set_lock(held_step_, pos_, idx, voice, nv)) { say("8 LOCKS ON THIS STEP"); return; }
    held_edited_ = true;
    d->set_lock(idx, nv, voice);  // hear it now; the sequencer re-applies it each pass
    tr.locked = true;
    say("STEP " + std::to_string(held_step_ + 1) + " · " + label + " " + params::format(d->spec().params[idx], nv), 900);
    return;
  }
  auto& st = sel_step();
  const bool strike = src->id() == "strike";
  if (step_more_ == 2) {
    if (!st.on) { say("PRESSURE: PICK A STEP THAT PLAYS"); return; }
    const bool played = std::any_of(st.curve.begin(), st.curve.end(), [](uint8_t c) { return c > 0; });
    if (slot(col) == 0) {
      st.lean = static_cast<int>(std::lround(pos01 * 100));
      if (!played && st.lean_shape == 0) st.lean_shape = 1;  // nothing recorded to scale: start with a rise
      if (strike && engine::kGates[st.gate] <= 1.0f) say("A TAP CAN'T LEAN · TURN LENGTH PAST 1", 1200);
    }
    if (slot(col) == 1) {
      const int s = static_cast<int>(std::lround(pos01 * (engine::kLeanCount - 1)));
      if (s == 0 && !played) say("NOTHING PLAYED HERE · SEQ RECORD WRITES IT", 1200);
      st.lean_shape = s == 0 && !played ? 1 : s;
    }
    if (slot(col) == 2) st.gate = static_cast<int>(std::lround(pos01 * (engine::kGateCount - 1)));
    return;
  }
  if (step_edit_ && !st.on && !(step_more_ && slot(col) >= 3) && !(strike && !step_more_ && slot(col) == 0)) say("STEP " + std::to_string(step_sel_ + 1) + " IS OFF · B3 TURNS IT ON", 900);
  switch ((step_more_ ? 2 : 0) * 3 + slot(col)) {
    case 0: {  // NOTE
      if (strike) { strike_row_ = std::clamp(static_cast<int>(pos01 * 7.99f), 0, 7); static_cast<dsp::Strike*>(src)->select(strike_row_); break; }
      if (src->id() == "stretch") { say("STRETCH: STEPS RETRIGGER IT"); break; }
      const int old = st.note;
      st.note = src->tuning() >= 0 ? static_cast<int>(std::lround(pos01 * 48.0f)) - 12 : 36 + static_cast<int>(std::lround(pos01 * 48.0f));
      if (st.shape == engine::kChordRec) { for (int& c : st.chord) if (c != engine::kNoNote) c += st.note - old; }
      else set_chord(st, st.shape);
      break;
    }
    case 1: st.vel = pos01; break;
    case 2: st.gate = static_cast<int>(std::lround(pos01 * (engine::kGateCount - 1))); break;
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
  auto& tr = e_.track(t_);
  if (!step_sequenced()) { say("NO STEPS ON THIS TRACK", 900); return; }
  if (gen_page_) { gen_page_n_ = std::clamp(gen_page_n_ + delta, 0, 3); for (auto& k : knob_) k = Pickup{}; return; }
  if (held_step_ >= 0) {  // pick the lane device to lock
    held_edited_ = true;
    const int n = static_cast<int>(tr.lane.size());
    pos_ = ((pos_ + delta) % n + n) % n;
    for (auto& k : knob_) k = Pickup{};
    say("LOCK " + std::string(dev()->spec().name), 700);
    return;
  }
  step_sel_ = std::clamp(step_sel_ + delta, 0, std::max(0, tr.pattern.length - 1));
  step_page_ = step_sel_ / engine::kPageSteps;
}

void App::step_b(int i) {
  auto* src = e_.track(t_).source();
  const bool sh = shift();
  if (src && src->id() == "empty") { if (i == 2) { pos_ = 0; open_list(ListState::Mode::Source); } return; }
  if (!step_sequenced()) { say(std::string(src ? src->spec().name : "SOURCE") + " RUNS FREE: NO STEPS", 900); return; }
  if (held_step_ >= 0) {
    if (i < 2 && !gen_page_) { held_edited_ = true; auto* d = dev(); const int n = dev_pages(d); page_[page_key(d)] = ((page(d) + (i == 0 ? -1 : 1)) % n + n) % n; for (auto& k : knob_) k = Pickup{}; }
    if (i == 2 && lock_latched_) lock_latch(false);
    return;
  }
  if (step_edit_ && step_sequenced() && !(i == 2 && sh)) {
    if (i == 0) { step_more_ = (step_more_ + 1) % 3; for (auto& k : knob_) k = Pickup{}; }
    if (i == 1) lock_latch(true);
    if (i == 2) toggle_step(step_sel_);
    return;
  }
  if (i == 1) { gen_page_ = !gen_page_; for (auto& k : knob_) k = Pickup{}; return; }  // B2: GEN
  if (gen_page_) {
    auto& g = e_.track(t_).gen;
    if (i == 0) { gen_page_n_ = (gen_page_n_ + 1) % 4; for (auto& k : knob_) k = Pickup{}; return; }
    if (i == 2 && sh) {  // SHIFT + B3: PRINT, undoable with SHIFT + −
      if (g.v[0] == engine::kGenOff) { say("GEN IS OFF: NOTHING TO PRINT"); return; }
      Edit u;
      u.t = t_;
      u.pattern = std::make_shared<engine::Pattern>(e_.track(t_).pattern);
      u.gen_mode = g.v[0];
      const int n = e_.print_gen(t_);
      undo_.push_back(std::move(u));
      if (undo_.size() > 64) undo_.erase(undo_.begin());
      redo_.clear();
      gen_page_ = false;
      say("PRINTED " + std::to_string(n) + " HITS · SHIFT + − UNDOES", 1400);
      return;
    }
    if (i == 2) { ++g.seed; say("GEN · NEW SEED " + std::to_string(g.seed), 800); }
    return;
  }
  (void)src;
  if (i == 0 && sh) {  // ROWS: fewer, larger rows
    static constexpr int kZoom[] = {0, 4, 2, 1};
    int k = 0;
    while (k < 3 && kZoom[k] != step_rows_) ++k;
    step_rows_ = kZoom[(k + 1) % 4];
    say(step_rows_ ? "ROWS " + std::to_string(step_rows_) : std::string("ROWS ALL"), 800);
    return;
  }
  if (i == 0) {  // the next page of 16 steps
    const int pages = (e_.track(t_).pattern.length + engine::kPageSteps - 1) / engine::kPageSteps;
    step_page_ = (step_page_ + 1) % std::max(1, pages);
    step_sel_ = step_page_ * engine::kPageSteps + step_sel_ % engine::kPageSteps;
    say("STEPS " + std::to_string(step_page_ * 16 + 1) + "-" + std::to_string(std::min(e_.track(t_).pattern.length, step_page_ * 16 + 16)), 700);
    return;
  }
  if (i == 2 && sh) { e_.fill = !e_.fill; say(e_.fill ? "FILL ON" : "FILL OFF"); return; }
  if (i == 2) { step_more_ = (step_more_ + 1) % 3; for (auto& k : knob_) k = Pickup{}; }
}

void App::step_minus_plus(int dir) {
  if (gen_page_) { gen_page_n_ = std::clamp(gen_page_n_ + dir, 0, 3); for (auto& k : knob_) k = Pickup{}; return; }
  if (held_step_ >= 0) { held_edited_ = true; auto* d = dev(); const int n = dev_pages(d); page_[page_key(d)] = ((page(d) + dir) % n + n) % n; for (auto& k : knob_) k = Pickup{}; return; }
  auto* src = e_.track(t_).source();
  if (src && src->id() == "strike") {  // the voice being edited
    strike_row_ = (strike_row_ + dir + 8) % 8;
    if (auto* st = dynamic_cast<dsp::Strike*>(src)) st->select(strike_row_);
    say("VOICE " + std::to_string(strike_row_ + 1) + " " + params::kStrikeVoices[strike_row_].name, 700);
    return;
  }
  step_encoder(dir);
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
  m.acts = {"—", "—", "—", "—"};
  if (held_step_ >= 0 && held_edited_) {  // LOCK: the focused device's knobs, as this step will play them. Only once a knob turns: a pad alone never changes the screen
    auto* d = dev();
    const int n = dev_pages(d), pg = std::min(page(d), n - 1);
    m.view = "LOCK";
    m.device = "STEP " + std::to_string(held_step_ + 1) + " · " + d->spec().name;
    m.page = std::to_string(pg + 1) + "/" + std::to_string(n);
    m.b = {n > 1 ? "PAGE −" : "—", n > 1 ? "PAGE +" : "—", lock_latched_ ? "DONE" : "—"};
    int locks = 0;
    for (const auto& l : pat.locks[static_cast<size_t>(held_step_)]) locks += l.pos >= 0;
    m.right = std::to_string(locks) + "/8 LOCKS";
    std::vector<screen::Cell> cells;
    for (int idx : plist(d)) {
      if (idx < 0) { cells.push_back(screen::Cell{}); continue; }
      const auto* l = pat.find_lock(held_step_, pos_, idx, lock_voice(d, idx));
      cells.push_back(l ? cell(d->label(idx) + "*", params::format(d->spec().params[idx], l->value), l->value) : cell(d->label(idx), d->text(idx), d->get(idx)));
    }
    fill_six(m, cells, pg);
    m.acts_wide = lock_latched_ ? "PADS: STEP · ENCODER: DEVICE" : "KNOBS LOCK THIS STEP · ENCODER: DEVICE";
    m.vis = screen::Model::Vis::Device;
    d->visual(m.dv);
    return;
  }
  m.device = strike ? std::to_string(strike_row_ + 1) + " " + params::kStrikeVoices[strike_row_].name : src->spec().name;
  m.page = std::to_string(step_page_ + 1) + "/" + std::to_string(pages);
  m.right = e_.fill ? "FILL" : "";  // REC shows in red in the status bar
  const std::string rows_label = step_rows_ ? "ROWS " + std::to_string(step_rows_) : std::string("ROWS ALL");
  const std::string page_label = "STEPS " + std::to_string(step_page_ * 16 + 1) + "-" + std::to_string(std::min(pat.length, step_page_ * 16 + 16));
  m.b = {shift() ? rows_label : page_label, tr.gen.on() ? std::string("GEN ") + engine::kGenModes[tr.gen.v[0]] : std::string("GEN"), shift() ? (e_.fill ? "FILL ON" : "FILL") : (step_more_ == 2 ? "PRESSURE" : step_more_ ? "MORE ON" : "MORE")};
  m.b_on = step_more_ ? 2 : -1;
  m.acts_wide = strike ? "PADS STEPS · HOLD + KNOB LOCKS · −/+ VOICE" : "PADS STEPS · HOLD ONE + TURN A KNOB: LOCK";
  // The grid shows more than the page under your fingers: every page of a synth
  // pattern (four to a screen, or eight once it's longer than that), or all eight STRIKE voices on the current page.
  if (held_step_ >= 0) m.acts_wide = "HOLDING STEP " + std::to_string(held_step_ + 1) + " · TURN A KNOB TO LOCK IT";
  m.vis = screen::Model::Vis::Grid;
  const int row = step_row(), ph = e_.track_step(t_);
  const bool gen_on = tr.gen.on() && tr.gen.v[0] != engine::kGenAnd && tr.gen.v[0] != engine::kGenMask;
  const int64_t kk = e_.track_k(t_);
  const int64_t pass_base = kk >= 0 ? kk - kk % pat.length : 0;
  auto state_of = [&](int r, int s, bool show_locks) {
    const auto& st = pat.rows[static_cast<size_t>(r)][static_cast<size_t>(s)];
    const bool locks = show_locks && pat.has_locks(s);
    int v = s >= pat.length ? 6 : st.on ? (st.accent ? 3 : locks ? 4 : 2) : locks ? 5 : 0;
    if (v == 0 && gen_on && show_locks && tr.gen.pulse(pass_base + s)) v = 7;  // where GEN has a pulse this pass
    if (s == ph) v += 16;
    return v;
  };
  m.grid.clear(); m.grid_labels.clear();
  if (strike) {
    // ROWS zoom: a window of voices that always holds the one being edited
    const int n = step_edit_ ? 1 : step_rows_ ? std::min(step_rows_, 8) : 8;
    const int first = std::clamp(row - n / 2, 0, 8 - n);
    m.grid_rows = n;
    for (int r = first; r < first + n; ++r) {
      if (n <= 4) m.grid_labels.push_back(params::kStrikeVoices[r].name);
      for (int i = 0; i < engine::kPageSteps; ++i) m.grid.push_back(state_of(r, step_page_ * engine::kPageSteps + i, r == row));
    }
    m.grid_row_sel = row - first;
  } else {
    const int pages_all = engine::kSteps / engine::kPageSteps;
    const int n = step_edit_ ? 1 : step_rows_ ? std::min(step_rows_, pages_all) : pat.length > pages_all / 2 * engine::kPageSteps ? pages_all : pages_all / 2;
    const int first = std::clamp(step_page_ - (n - 1) / 2, 0, pages_all - n);
    m.grid_rows = n;
    for (int pg = first; pg < first + n; ++pg) {
      if (n <= 4) m.grid_labels.push_back(std::to_string(pg * engine::kPageSteps + 1));
      for (int i = 0; i < engine::kPageSteps; ++i) m.grid.push_back(state_of(0, pg * engine::kPageSteps + i, true));
    }
    m.grid_row_sel = step_page_ - first;
  }
  m.grid_col_sel = step_sel_ / engine::kPageSteps == step_page_ ? step_sel_ % engine::kPageSteps : -1;
  const auto& st = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(std::clamp(step_sel_, 0, engine::kSteps - 1))];
  std::string note;
  if (strike) note = params::kStrikeVoices[strike_row_].name;
  else if (src->id() == "stretch") note = "TRIG";
  else if (src->tuning() >= 0) note = signed_num(st.note);
  else note = std::string(kNoteNames[((st.note % 12) + 12) % 12]) + std::to_string(st.note / 12 - 1);
  int locks = 0;
  for (const auto& l : pat.locks[static_cast<size_t>(std::clamp(step_sel_, 0, engine::kSteps - 1))]) locks += l.pos >= 0;
  const std::vector<screen::Cell> six = step_more_ ? std::vector<screen::Cell>{
      cell("RATCHET", std::to_string(st.ratchet), static_cast<float>(st.ratchet - 1) / 7),
      cell("CHORD", st.shape == engine::kChordRec ? "REC" : engine::kChordShapes[std::clamp(st.shape, 0, engine::kChordShapeCount - 1)].name, -1),
      cell("ACCENT", st.accent ? "ON" : "OFF", -1),
      cell("STEPS", std::to_string(pat.length), static_cast<float>(pat.length) / engine::kSteps),
      cell("SPEED", engine::kSpeedNames[std::clamp(pat.speed, 0, engine::kSpeedCount - 1)], -1),
      cell("SWING", std::to_string(static_cast<int>(pat.swing)), (pat.swing - 50) / 25)} : std::vector<screen::Cell>{
      cell(strike ? "VOICE" : "NOTE", note.substr(0, 6), -1), cell("VEL", std::to_string(static_cast<int>(st.vel * 100)), st.vel),
      cell("LENGTH", kGateNames[std::clamp(st.gate, 0, engine::kGateCount - 1)], static_cast<float>(st.gate) / (engine::kGateCount - 1)),
      cell("CHANCE", std::to_string(st.prob) + "%", static_cast<float>(st.prob) / 100), cell("COND", engine::kConds[std::clamp(st.cond, 0, engine::kCondCount - 1)], -1),
      cell("NUDGE", signed_num(st.micro), (static_cast<float>(st.micro) + 12) / 24)};
  if (step_edit_) {
    m.view = "STEP EDIT";
    m.device = std::to_string(step_sel_ + 1) + (strike ? " " + std::string(params::kStrikeVoices[strike_row_].name) : "");
    m.page = std::to_string(step_more_ + 1) + "/3";
    m.b = {"PAGE", "LOCKS", shift() ? (e_.fill ? "FILL ON" : "FILL") : st.on ? "TURN OFF" : "TURN ON"};
    m.b_on = -1;
    m.acts_wide = strike ? "PADS OR ENCODER: STEP · −/+ DRUM" : "PADS OR ENCODER: STEP · PUSH: ON OR OFF";
  }
  if (step_more_ == 2) {  // the step's note from start to end, and how hard it's leaned on
    fill_six(m, {cell("PRESS", st.lean ? std::to_string(st.lean) : "OFF", static_cast<float>(st.lean) / 100), cell("SHAPE", engine::kLeans[std::clamp(st.lean_shape, 0, engine::kLeanCount - 1)], -1),
                 cell("LENGTH", kGateNames[std::clamp(st.gate, 0, engine::kGateCount - 1)], static_cast<float>(st.gate) / (engine::kGateCount - 1))}, 0);
    m.vis = screen::Model::Vis::Press;
    for (size_t i = 0; i < m.dv.wave.size(); ++i) m.dv.wave[i] = st.on ? st.pressure(static_cast<float>(i) / static_cast<float>(m.dv.wave.size() - 1)) : 0;
    const double len = static_cast<double>(engine::kGates[std::clamp(st.gate, 0, engine::kGateCount - 1)]);
    m.index = static_cast<int>(std::ceil(len));
    m.visual_big = "STEP " + std::to_string(step_sel_ + 1) + " · " + (!st.on ? "OFF" : st.lean == 0 ? "NO PRESSURE" : strike && len <= 1 ? "A TAP: TOO SHORT TO LEAN" : "PRESSURE OVER " + std::string(kGateNames[std::clamp(st.gate, 0, engine::kGateCount - 1)]) + (len > 1 ? " STEPS" : " STEP"));
    if (!step_edit_) m.acts_wide = "ENCODER: STEP · OR SEQ RECORD AND LEAN";
    m.right = "";
    return;
  }
  fill_six(m, six, 0);
  m.right = (e_.fill ? std::string("FILL · ") : std::string()) + (step_edit_ && !st.on ? "OFF · " : "") + std::to_string(locks) + " LOCKS";
}

void App::mod_seq_pad(int p, bool down, float vel) {
  if (!down) return;
  auto g = e_.lock();
  auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
  mod_step_sel_ = p - 1;
  m.steps[static_cast<size_t>(p - 1)] = vel;  // how hard you hit is the step's value
  say("SEQ STEP " + std::to_string(p) + " · " + std::to_string(static_cast<int>(vel * 100)), 700);
}

}  // namespace chisel
