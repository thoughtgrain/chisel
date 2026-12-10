// STEP view: the step sequencer, page by page, and parameter locks.
//
//   pads 1-16     the steps on this page; tap to toggle, hold to lock
//   PAD BANK      next page of 16 (up to 64 steps)
//   K1-K3         the selected step's settings, on four knob rows (−/+):
//                   NOTE VEL GATE · PROB COND MICRO · RATCHET CHORD ACCENT · LENGTH SPEED SWING
//   ENCODER       select a step
//   B1 B2 B3      VOICE (STRIKE) or ROWS · GEN (SHIFT: ACCENT the next step) · FILL
//   SHIFT + B1    ROWS on STRIKE: the grid shows every row, or 4, 2 or 1 larger
//   hold a step   K1-K3 lock the focused lane device's parameters on that step;
//                 ENCODER picks the lane device, −/+ its row, B1 its page;
//                 ERASE + knob removes a lock; let go to finish
//   ENCODER PUSH  the same LOCK page as a latch, on the selected step (no holding)
//
// STREAM and LOOPER run on their own clock and take no steps.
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
constexpr const char* kGateNames[engine::kGateCount] = {"1/8", "1/4", "1/2", "3/4", "90%", "1", "1.5", "2", "3", "4", "6", "8", "12", "16"};
constexpr const char* kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr int kPressMs = 500;  // shorter than this, with no knob turned, toggles the step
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

void App::step_pad(int p, bool down) {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  if (!step_sequenced()) { if (down) say(std::string(src ? src->spec().name : "SOURCE") + " RUNS FREE: NO STEPS"); return; }
  auto& pat = tr.pattern;
  const bool strike = src->id() == "strike";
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
      pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)] = engine::Step{};
      bool any = false;
      for (const auto& r : pat.rows) any |= r[static_cast<size_t>(idx)].on;
      if (!any) pat.locks[static_cast<size_t>(idx)].fill(engine::Lock{});
      say("CLEARED STEP " + std::to_string(idx + 1));
      return;
    }
    held_step_ = idx; held_step_t_ = now_; held_edited_ = false;
    if (auto* st = dynamic_cast<dsp::Strike*>(src)) st->select(strike_row_);
    for (auto& k : knob_) k = Pickup{};
    return;
  }
  if (held_step_ != idx) return;
  held_step_ = -1;
  if (!e_.playing()) e_.release_locks(t_);  // stopped: the audition ends when you let go
  if (held_edited_ || now_ - held_step_t_ > kPressMs) return;  // a hold for locks doesn't toggle
  auto& st = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)];
  if (accent_next_ && st.on) { st.accent = !st.accent; accent_next_ = false; return; }
  st.on = !st.on;
  if (st.on) {
    st.accent = accent_next_;
    accent_next_ = false;
    if (!strike) {
      st.note = last_key_note_ != engine::kNoNote ? last_key_note_ : (src->id() == "sampler" ? 60 : 0);
      set_chord(st, st.shape);
    }
  }
}

std::optional<App::KnobTarget> App::step_knob_target(int col) {
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  if (!step_sequenced() || held_step_ >= 0) return std::nullopt;  // locks turn relative to the value
  if (gen_page_) {
    const int i = gen_row_ * 4 + col;
    if (i < 0 || i >= engine::kGenParams) return std::nullopt;
    return KnobTarget{&tr.gen.v[static_cast<size_t>(i)], 0, engine::Gen::to01(i, tr.gen.v[static_cast<size_t>(i)])};
  }
  auto& st = sel_step();
  auto& pat = tr.pattern;
  auto norm = [](float v, float lo, float hi) { return (v - lo) / (hi - lo); };
  const bool strike = src->id() == "strike";
  switch (step_knob_row_ * 3 + col) {
    case 0: if (strike || src->id() == "stretch") return std::nullopt;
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
  const bool shift = held_[static_cast<size_t>(surface::Button::Shift)];
  if (gen_page_) { gen_knob(col, pos01, delta * (shift ? 0.125f : 1.0f)); return; }
  if (held_step_ >= 0) {  // parameter lock on the held step, for the focused lane device
    auto* d = dev();
    const int idx = param_at(d, col);
    if (idx < 0) return;
    const int voice = lock_voice(d, idx);
    const std::string label = d->label(idx);
    if (erase_) { pat.clear_lock(held_step_, pos_, idx, voice); held_edited_ = true; say(label + " UNLOCKED"); return; }
    const auto* l = pat.find_lock(held_step_, pos_, idx, voice);
    const float cur = l ? l->value : d->get(idx);
    const float nv = std::clamp(cur + delta * (shift ? 0.125f : 1.0f), 0.0f, 1.0f);
    if (!pat.set_lock(held_step_, pos_, idx, voice, nv)) { say("8 LOCKS ON THIS STEP"); return; }
    held_edited_ = true;
    d->set_lock(idx, nv, voice);  // hear it now; the sequencer re-applies it each pass
    tr.locked = true;
    say("STEP " + std::to_string(held_step_ + 1) + " · " + label + " " + params::format(d->spec().params[idx], nv), 900);
    return;
  }
  auto& st = sel_step();
  const bool strike = src->id() == "strike";
  switch (step_knob_row_ * 3 + col) {
    case 0: {  // NOTE
      if (strike) { say("STRIKE: THE ROW IS THE VOICE · B1"); break; }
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
  if (gen_page_) { gen_encoder(delta); return; }
  if (held_step_ >= 0) {  // pick the lane device to lock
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
  const bool shift = held_[static_cast<size_t>(surface::Button::Shift)];
  if (held_step_ >= 0) {
    if (i == 0 && !gen_page_) { auto* d = dev(); if (d->spec().pages > 1) page_[d] = (page(d) + 1) % d->spec().pages; for (auto& k : knob_) k = Pickup{}; }
    return;
  }
  if (i == 1 && !shift) { gen_page_ = !gen_page_; for (auto& k : knob_) k = Pickup{}; return; }  // B2: the GEN page (SHIFT + B2 accents the next step)
  if (gen_page_) {
    auto& g = e_.track(t_).gen;
    if (i == 0) { g.v[0] = (g.v[0] + 1) % 6; say(std::string("GEN ") + engine::kGenModes[g.v[0]], 800); }
    if (i == 2 && shift) {  // SHIFT + B3: PRINT, undoable with SHIFT + −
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
  const bool strike = src && src->id() == "strike";
  if (i == 0 && (!strike || shift)) {  // ROWS: fewer, larger rows
    static constexpr int kZoom[] = {0, 4, 2, 1};
    int k = 0;
    while (k < 3 && kZoom[k] != step_rows_) ++k;
    step_rows_ = kZoom[(k + 1) % 4];
    say(step_rows_ ? "ROWS " + std::to_string(step_rows_) : std::string("ROWS ALL"), 800);
    return;
  }
  if (i == 0) {
    strike_row_ = (strike_row_ + 1) % 8;
    if (auto* st = dynamic_cast<dsp::Strike*>(src)) st->select(strike_row_);
    say("VOICE " + std::to_string(strike_row_ + 1) + " " + params::kStrikeVoices[strike_row_].name);
  }
  if (i == 1) { accent_next_ = !accent_next_; say(accent_next_ ? "ACCENT NEXT STEP" : "ACCENT OFF"); }  // SHIFT + B2
  if (i == 2) { e_.fill = !e_.fill; say(e_.fill ? "FILL ON" : "FILL OFF"); }
}

void App::step_minus_plus(int dir) {
  if (gen_page_) { gen_row_ = std::clamp(gen_row_ + dir, 0, 5); for (auto& k : knob_) k = Pickup{}; return; }
  if (held_step_ >= 0) { row_[dev()] = dir < 0 ? 0 : 1; for (auto& k : knob_) k = Pickup{}; return; }
  step_knob_row_ = std::clamp(step_knob_row_ + dir, 0, 3);
  for (auto& k : knob_) k = Pickup{};
}

void App::step_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  auto* src = tr.source();
  m.view = "STEP";
  if (!step_sequenced()) {
    const std::string name = src ? src->spec().name : "SOURCE";
    m.device = name;
    m.vis = screen::Model::Vis::Text;
    m.visual_big = "RUNS FREE";
    m.visual_lines = {name + " plays on its own clock,", "so it takes no steps or locks.", "SAMPLE RECORD captures into it."};
    m.b = {"—", "—", "—"};
    m.acts = {"—", "—", "—", "—"};
    return;
  }
  if (gen_page_) { gen_model(m); return; }
  auto& pat = tr.pattern;
  const bool strike = src->id() == "strike";
  const int pages = (pat.length + engine::kPageSteps - 1) / engine::kPageSteps;
  step_page_ = std::clamp(step_page_, 0, pages - 1);
  m.acts = {"—", "—", "—", "—"};
  if (held_step_ >= 0) {  // LOCK: the focused device's knobs, as this step will play them
    auto* d = dev();
    const int pg = page(d);
    m.view = "LOCK";
    m.device = "STEP " + std::to_string(held_step_ + 1) + " · " + d->spec().name;
    m.page = std::to_string(pg + 1) + "/" + std::to_string(d->spec().pages);
    m.b = {d->spec().pages > 1 ? (pg ? "PAGE 1" : "PAGE 2") : "—", "—", "—"};
    int locks = 0;
    for (const auto& l : pat.locks[static_cast<size_t>(held_step_)]) locks += l.pos >= 0;
    m.right = std::to_string(locks) + "/8 LOCKS";
    for (int r = 0; r < 2; ++r)
      for (int c = 0; c < 4; ++c) {
        int idx = params::at_slot(d->spec(), pg * 8 + r * 4 + c);
        if (idx < 0) continue;
        const auto* l = pat.find_lock(held_step_, pos_, idx, lock_voice(d, idx));
        m.rows[static_cast<size_t>(r)][static_cast<size_t>(c)] =
            l ? cell(d->label(idx) + "*", params::format(d->spec().params[idx], l->value), l->value) : cell(d->label(idx), d->text(idx), d->get(idx));
      }
    m.active_row = row(d);
    m.vis = screen::Model::Vis::Device;
    d->visual(m.dv);
    return;
  }
  m.device = strike ? std::to_string(strike_row_ + 1) + " " + params::kStrikeVoices[strike_row_].name : src->spec().name;
  m.page = std::to_string(step_page_ + 1) + "/" + std::to_string(pages);
  m.right = e_.fill ? "FILL" : "";  // REC shows in red in the status bar
  const std::string rows_label = step_rows_ ? "ROWS " + std::to_string(step_rows_) : std::string("ROWS ALL");
  m.b = {strike ? (held_[static_cast<size_t>(surface::Button::Shift)] ? rows_label : "VOICE") : rows_label, held_[static_cast<size_t>(surface::Button::Shift)] ? (accent_next_ ? "ACCENT ON" : "ACCENT") : (tr.gen.on() ? std::string("GEN ") + engine::kGenModes[tr.gen.v[0]] : std::string("GEN")), e_.fill ? "FILL ON" : "FILL"};
  m.b_on = accent_next_ ? 1 : e_.fill ? 2 : -1;
  // The grid shows more than the page under your fingers: all four pages of a synth
  // pattern (64 steps), or all eight STRIKE voices on the current page.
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
    const int n = step_rows_ ? std::min(step_rows_, 8) : 8;
    const int first = std::clamp(row - n / 2, 0, 8 - n);
    m.grid_rows = n;
    for (int r = first; r < first + n; ++r) {
      if (n <= 4) m.grid_labels.push_back(params::kStrikeVoices[r].name);
      for (int i = 0; i < engine::kPageSteps; ++i) m.grid.push_back(state_of(r, step_page_ * engine::kPageSteps + i, r == row));
    }
    m.grid_row_sel = row - first;
  } else {
    const int pages_all = engine::kSteps / engine::kPageSteps;
    const int n = step_rows_ ? std::min(step_rows_, pages_all) : pages_all;
    const int first = std::clamp(step_page_ - (n - 1) / 2, 0, pages_all - n);
    m.grid_rows = n;
    for (int pg = first; pg < first + n; ++pg) {
      m.grid_labels.push_back(std::to_string(pg * engine::kPageSteps + 1));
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
  const std::array<std::array<screen::Cell, 4>, 4> rows = {{
      {cell(strike ? "VOICE" : "NOTE", note.substr(0, 6), -1), cell("VEL", std::to_string(static_cast<int>(st.vel * 100)), st.vel),
       cell("GATE", kGateNames[std::clamp(st.gate, 0, engine::kGateCount - 1)], static_cast<float>(st.gate) / (engine::kGateCount - 1)),
       cell("STEP", std::to_string(step_sel_ + 1), static_cast<float>(step_sel_) / static_cast<float>(std::max(1, pat.length - 1)))},
      {cell("PROB", std::to_string(st.prob) + "%", static_cast<float>(st.prob) / 100), cell("COND", engine::kConds[std::clamp(st.cond, 0, engine::kCondCount - 1)], -1),
       cell("MICRO", signed_num(st.micro), (static_cast<float>(st.micro) + 12) / 24), screen::Cell{}},
      {cell("RATCHET", std::to_string(st.ratchet), static_cast<float>(st.ratchet - 1) / 7),
       cell("CHORD", st.shape == engine::kChordRec ? "REC" : engine::kChordShapes[std::clamp(st.shape, 0, engine::kChordShapeCount - 1)].name, -1),
       cell("ACCENT", st.accent ? "ON" : "OFF", -1), cell("LOCKS", std::to_string(locks), -1)},
      {cell("LENGTH", std::to_string(pat.length), static_cast<float>(pat.length) / engine::kSteps),
       cell("SPEED", engine::kSpeedNames[std::clamp(pat.speed, 0, engine::kSpeedCount - 1)], -1),
       cell("SWING", std::to_string(static_cast<int>(pat.swing)), (pat.swing - 50) / 25), cell("PAGE", m.page, -1)},
  }};
  const int pair = step_knob_row_ / 2;
  m.rows[0] = rows[static_cast<size_t>(pair * 2)];
  m.rows[1] = rows[static_cast<size_t>(pair * 2 + 1)];
  m.active_row = step_knob_row_ % 2;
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
