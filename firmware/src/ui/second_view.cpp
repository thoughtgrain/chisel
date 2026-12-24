// 2ND: a second sound on the track, that comes in when a note is held or leaned on.
//
//   2ND           OFF, or how the second one starts out: PAD GLITCH GLASS DRONE SAMPLE
//   BY  AFTER     what brings it in, and how long a hold has to be
//   LEVEL  FIRST  how loud it comes in, and how much of the first sound stays (100: all of it)
//   GLITCH        its APX
//
// The five are starting points. It's a whole engine in slot 2 of EFFECTS, so everything
// about it can be changed there. SAMPLE takes a file from BROWSE.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "ui/app.hpp"

namespace magpie {

namespace {
enum Kind { kOff = 0, kPad, kGlitch, kGlass, kDrone, kSample };
constexpr int kKinds = 6;
constexpr const char* kKindNames[] = {"OFF", "PAD", "GLITCH", "GLASS", "DRONE", "SAMPLE"};
constexpr const char* kKindSays[] = {"", "A SLOW PAD", "A BROKEN, FLICKERING PAD", "HIGH, GLASSY BELLS", "A LOW DRONE", "A SAMPLE · SMP SELECT PICKS IT"};
constexpr const char* kEngine[] = {"", "wavetable", "wavetable", "lattice", "swarm", "sampler"};

struct Set { const char* label; float value; };
void starting_point(dsp::Device& d, int kind) {
  auto put = [&](std::initializer_list<Set> sets) {
    for (const auto& s : sets) { const int i = params::param_index(d.spec(), s.label); if (i >= 0) d.set(i, params::to_norm(d.spec().params[i], s.value)); }
  };
  using namespace dsp;
  d.touch.fill(0);
  switch (kind) {
    case kPad: put({{"POS A", 15}, {"POS B", 45}, {"BLEND", 50}, {"APX", 0}, {"DETUNE", 24}, {"ATTACK", 380}, {"DECAY", 4000}, {"RELEASE", 2200}});
      d.touch = {pick_at(kIntoBright, kIntoCount), 0, 0.5f, 0, 0.6f, 0}; break;
    case kGlitch: put({{"TABLE A", 0}, {"TABLE B", 6}, {"POS A", 12}, {"POS B", 20}, {"BLEND", 55}, {"A.RATE", 3}, {"APX", 90}, {"DETUNE", 26}, {"ATTACK", 180}, {"DECAY", 5000}, {"RELEASE", 1500}, {"LEVEL", 4}});
      d.touch = {pick_at(kIntoBreak, kIntoCount), 0, 0.6f, 0, 0.6f, 0}; break;
    case kGlass: put({{"TIMBRE", 5}, {"COLOR", 30}, {"MORPH", 35}, {"APX", 0}, {"DETUNE", 14}, {"ATTACK", 260}, {"DECAY", 4000}, {"RELEASE", 2600}});
      d.touch = {pick_at(kIntoOctave, kIntoCount), 0.8f, 0.4f, 0, 0.7f, 0}; break;
    case kDrone: put({{"OCTAVE", -1}, {"LEVEL", 5}, {"POS", 12}, {"SWARM", 7}, {"DETUNE", 14}, {"NOISE", 6}, {"APX", 0}, {"BLEND", 40}, {"ATTACK", 250}, {"RELEASE", 1800}});
      d.touch = {pick_at(kIntoGrowl, kIntoCount), 0, 0.5f, 0, 0.7f, 0}; break;
    case kSample: put({{"LOOP", 1}, {"XFADE", 40}, {"ATTACK", 200}, {"DECAY", 1500}, {"SUSTAIN", 100}}); break;
    default: break;
  }
  d.join[kJoinKind] = pick_at(kind, kKinds);
}
int kind_of(const dsp::Device* d) {
  if (!d) return kOff;
  const int k = dsp::pick(d->join[dsp::kJoinKind], kKinds);
  if (k != kOff && d->id() == kEngine[k]) return k;
  for (int i = 1; i < kKinds; ++i) if (d->id() == kEngine[i]) return i;  // another engine was put there since
  return kPad;
}
std::string pct(float x) { return std::to_string(static_cast<int>(std::lround(x * 100))); }
}  // namespace

bool App::has_second_page(const dsp::Device* d) const { return view_ == View::Sound && d && d == e_.track(t_).source() && engine::Engine::takes_second(d); }
bool App::on_second(const dsp::Device* d) const {
  return has_second_page(d) && std::min(page(d), dev_pages(d) - 1) == dev_pages(d) - 1 - (d->has_touch() ? 1 : 0);
}

std::vector<screen::Cell> App::second_cells() const {
  const auto* s = e_.track(t_).second();
  const int kind = kind_of(s);
  std::vector<screen::Cell> c(6);
  c[0] = {"2ND", kKindNames[kind], (static_cast<float>(kind) + 0.5f) / kKinds};
  if (!s) return c;
  char after[16];
  const float secs = dsp::join_seconds(s->join[dsp::kJoinAfter]);
  std::snprintf(after, sizeof after, secs < 1 ? "%.2fS" : "%.1fS", static_cast<double>(secs));
  c[1] = {"BY", dsp::kJoinByNames[dsp::pick(s->join[dsp::kJoinBy], dsp::kByCount)], s->join[dsp::kJoinBy]};
  c[2] = {"AFTER", after, s->join[dsp::kJoinAfter]};
  c[3] = {"LEVEL", pct(s->join[dsp::kJoinLevel]), s->join[dsp::kJoinLevel]};
  c[4] = {"FIRST", s->join[dsp::kJoinFirst] >= 0.995f ? "STAYS" : pct(s->join[dsp::kJoinFirst]), s->join[dsp::kJoinFirst]};
  if (const int i = params::param_index(s->spec(), "APX"); i >= 0) c[5] = {"GLITCH", pct(s->get(i)), s->get(i)};
  return c;
}

std::optional<App::KnobTarget> App::second_target(int k) {
  auto* s = e_.track(t_).second();
  if (k == 0) return KnobTarget{&e_.track(t_).joining, 0, (static_cast<float>(kind_of(s)) + 0.5f) / kKinds};
  if (!s) return std::nullopt;
  if (k == 5) { const int i = params::param_index(s->spec(), "APX"); return i >= 0 ? std::optional(KnobTarget{s, i, s->get(i)}) : std::nullopt; }
  return KnobTarget{&s->join, k, s->join[static_cast<size_t>(k - 1)]};
}

void App::choose_second(int kind) {
  auto* s = e_.track(t_).second();
  if (kind == kind_of(s)) return;
  auto& first = *e_.track(t_).source();
  if (kind == kOff && first.id() != "strike" && first.has_touch() && first.touch[dsp::kHold] == 0 && first.touch[dsp::kPress] == 0) {  // holding shapes the first one again
    const auto usual = dsp::make_device(first.id())->touch;
    first.touch[dsp::kHold] = usual[dsp::kHold]; first.touch[dsp::kPress] = usual[dsp::kPress];
  }
  if (kind == kOff) { e_.set_second(t_, ""); say("ONE SOUND: HOLDING CHANGES IT, AS TOUCH SAYS", 1400); return; }
  const bool was = s != nullptr;
  const auto join = was ? s->join : std::array<float, 5>{};
  if (!(was && s->id() == kEngine[kind]) && !e_.set_second(t_, kEngine[kind])) { say("NOT ENOUGH DSP FOR A SECOND SOUND"); return; }
  s = e_.track(t_).second();
  if (was) s->join = join;
  // The first sound stays what it is while the other comes in. TOUCH can still be turned up
  // to have both. (A drum keeps its hand: damping and rolling are the drum.)
  else if (first.id() != "strike") first.touch[dsp::kHold] = first.touch[dsp::kPress] = 0;
  starting_point(*s, kind);
  edit_target_ = nullptr;
  say(std::string("COMES IN WHEN HELD: ") + kKindSays[kind], 1600);
  return;
}

void App::second_knob(int k, float pos01) {
  auto* s = e_.track(t_).second();
  if (k == 0) { choose_second(dsp::pick(pos01, kKinds)); return; }
  if (!s) { say("K1 PICKS A SECOND SOUND FIRST"); return; }
  if (edit_target_ != s) {  // one undo for a run of turns
    edit_target_ = s;
    Edit e;
    e.t = t_; e.pos = 1; e.id = std::string(s->id());
    s->read(e.before);
    undo_.push_back(std::move(e));
    if (undo_.size() > 64) undo_.erase(undo_.begin());
    redo_.clear();
  }
  if (k == 5) { const int i = params::param_index(s->spec(), "APX"); if (i >= 0) s->set(i, pos01); return; }
  s->join[static_cast<size_t>(k - 1)] = std::clamp(pos01, 0.0f, 1.0f);
}

// Two lives of one note: the first sound (dim), and the second coming in over it (bright).
void App::second_visual(dsp::Visual& v) {
  auto& tr = e_.track(t_);
  const auto* s = tr.second();
  v.kind = dsp::Visual::Kind::Touch;
  v.na = v.nb = 64;
  const float after = s ? dsp::join_seconds(s->join[dsp::kJoinAfter]) : 0.5f, secs = std::max(1.4f, after * 2.5f);
  const int by = s ? dsp::pick(s->join[dsp::kJoinBy], dsp::kByCount) : 0;
  const float first = s ? s->join[dsp::kJoinFirst] : 1.0f, level = s ? s->join[dsp::kJoinLevel] : 0.0f;
  std::array<float, 64> tap{}, hold{};
  tr.source()->touch_curve(tap.data(), hold.data(), 64, secs);
  const bool drawn = tr.source()->has_touch();
  for (size_t i = 0; i < 64; ++i) {
    const float x = static_cast<float>(i) / 63 * secs;
    const float in = s ? dsp::smoothstep((x - after) / 0.4f) : 0.0f;
    v.b[i] = (drawn ? hold[i] : x < 0.01f ? 0.0f : 0.35f + 0.65f * std::exp(-x * 3)) * (1 - (1 - first) * in);
    v.a[i] = in * level;
  }
  float press = 0;
  const float live = e_.join_age(t_, &press);
  v.mark[0] = s && live >= 0 ? std::min(1.0f, live / secs) : -1.0f;
  v.mark[1] = press;
  v.nmark = 2;
  v.effect = !s ? "K1: A SOUND THAT COMES IN WHEN HELD" : std::string(by == dsp::kByHold ? "HOLD" : by == dsp::kByLean ? "LEAN" : "HOLD OR LEAN") + ": " + kKindNames[kind_of(s)] + " JOINS IN";
}

void App::open_second() {
  { auto g = e_.lock(); const auto* s = e_.track(t_).source(); if (!engine::Engine::takes_second(s)) { say(s && s->id() == "strike" ? "NOT ON STRIKE: HOLD OR PRESS A DRUM INSTEAD" : "2ND: AN ENGINE THAT PLAYS NOTES", 1500); return; } }
  if (view_ != View::Sound) set_view(View::Sound);
  auto g = e_.lock();
  panel_ = Panel::None;
  auto* d = dev();
  page_[page_key(d)] = dev_pages(d) - 1 - (d->has_touch() ? 1 : 0);
  for (auto& k : knob_) k = Pickup{};
}

void App::open_slot_list() {  // engine lock held
  const auto kind = e_.track(t_).lane[static_cast<size_t>(pos_)]->spec().kind;
  open_list(kind == params::DeviceKind::Source ? ListState::Mode::Source : kind == params::DeviceKind::Insert ? ListState::Mode::Insert : ListState::Mode::Core);
}

}  // namespace magpie
