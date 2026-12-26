#include "engine/engine.hpp"
#include "dsp/scales.hpp"

#if defined(__linux__)
#include <pthread.h>
#include <time.h>
#endif

#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "modules/module.hpp"

namespace magpie::engine {

using dsp::kBlock;
using dsp::kSr;

namespace {
constexpr size_t kCapNotes = 512, kCapPress = 8192;
bool is_effect(const params::DeviceSpec& s) { return s.kind != params::DeviceKind::Source; }
}  // namespace

dsp::SamplePtr make_init_sample() {
  // Two bars at 92 BPM: a soft chord stab every half bar over a muted pulse.
  auto s = std::make_shared<dsp::Sample>();
  const auto frames = static_cast<size_t>(8 * 60.0 / 92.0 * kSr);
  s->l.assign(frames, 0); s->r.assign(frames, 0);
  s->path = "(init)";
  const float chord[4] = {57, 60, 64, 67};
  const float bar = 4 * 60.0f / 92.0f;
  for (size_t i = 0; i < frames; ++i) {
    float t = static_cast<float>(i) / kSr;
    float tb = std::fmod(t, bar / 2), tp = std::fmod(t, bar / 8);
    float x = 0;
    for (int k = 0; k < 4; ++k) x += std::sin(dsp::kTwoPi * dsp::midi_hz(chord[k]) * t + 0.3f * std::sin(dsp::kTwoPi * 2 * t)) * 0.12f;
    x *= std::exp(-tb * 2.5f);
    x += std::sin(dsp::kTwoPi * 55.0f * t) * std::exp(-tp * 18.0f) * 0.3f;
    s->l[i] = x; s->r[i] = x * 0.92f + 0.08f * std::sin(dsp::kTwoPi * dsp::midi_hz(72) * t) * std::exp(-tb * 4.0f);
  }
  return s;
}

dsp::SamplePtr start_sample(std::string_view id) { return dsp::cuts_samples(id) ? dsp::make_init_loop() : make_init_sample(); }

void fill_slots(dsp::Device& d, const dsp::Device* was) {
  if (!d.slots()) return;
  static const dsp::SamplePtr start = make_init_sample();
  if (d.id() == "strike") { if (was && was->id() == "strike") d.set_bundle(was->bundle()); return; }  // its drums are synths until a sample is chosen
  auto b = std::make_shared<dsp::Bundle>(static_cast<size_t>(d.slots()), start);
  if (const auto had = was ? was->bundle() : nullptr)
    for (int k = 0; k < d.slots(); ++k)
      for (int j = 0; j < was->slots() && j < static_cast<int>(had->size()); ++j)
        if (was->slot_name(j) == d.slot_name(k) && (*had)[static_cast<size_t>(j)]) (*b)[static_cast<size_t>(k)] = (*had)[static_cast<size_t>(j)];
  d.set_bundle(std::move(b));
}

Engine::Engine() {
#if defined(__linux__)
  // Whoever holds the lock while the audio waits for it runs at the audio's priority until it lets go. Without
  // this, Linux may pause the screen halfway through something to write to the card, and the audio waits for both.
  pthread_mutexattr_t a;
  pthread_mutexattr_init(&a);
  if (pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT) == 0) {
    pthread_mutex_destroy(m_.native_handle());
    if (pthread_mutex_init(m_.native_handle(), &a) != 0) pthread_mutex_init(m_.native_handle(), nullptr);
  }
  pthread_mutexattr_destroy(&a);
#endif
  modules::Library::get();  // devices from files answer to their names from here on
  main_env_.set(10, 200);
  arp_events_.reserve(256);
  cap_.notes.reserve(kCapNotes); cap_.press.reserve(kCapPress);
  recall_l_.assign(static_cast<size_t>(kRecallSeconds * kSr), 0.0f);
  recall_r_.assign(static_cast<size_t>(kRecallSeconds * kSr), 0.0f);
  flex_l_.assign(static_cast<size_t>(4 * kSr), 0.0f);
  flex_r_.assign(static_cast<size_t>(4 * kSr), 0.0f);
  init_default_project();
}

void Engine::init_default_project() {
  auto init = make_init_sample();
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    tr.lane.clear(); tr.bypass.clear();
    tr.lane.push_back(dsp::make_device(params::kDefaultSources[t]));
    tr.bypass.push_back(false);
    if (classic_tracks) for (const char* id : params::kClassicEffects) { tr.lane.push_back(dsp::make_device(id)); tr.bypass.push_back(true); }
    if (tr.source() && tr.source()->uses_sample()) tr.source()->set_sample(init);
    for (auto& m : tr.mods) if (m.type != Modulator::Lean) { m.depth = 0.5f; m.rate = 7; }
    tr.pending_on.reserve(512); tr.pending_off.reserve(512);  // the audio thread only appends within this
    tr.lane.reserve(static_cast<size_t>(params::kLaneMax) + 1); tr.bypass.reserve(static_cast<size_t>(params::kLaneMax) + 1); tr.spare.reserve(64);
  }
  // A starting beat on track 1, so PLAY does something straight away.
  auto& kick = tracks_[0].pattern.rows;
  for (int s : {0, 4, 8, 12}) kick[0][static_cast<size_t>(s)].on = true;
  for (int s : {4, 12}) kick[1][static_cast<size_t>(s)].on = true;
  for (int s = 2; s < 16; s += 4) kick[4][static_cast<size_t>(s)].on = true;
  kick[5][14].on = true;
  kick[0][10].on = true; kick[0][10].vel = 0.5f;
  // Tracks 2-4 start with a sound on their pads and no steps: PLAY is one clear beat.
  auto pads = make_pads(0);
  swap_pads(pads);
  store_scene(0);
}

void Engine::dress_tracks(bool all) {
  const int late = made_late;  // nobody's waiting for these
  for (int t = 0; t < kTracks; ++t) {
    auto s = sound_of(t);
    if (s.devices.empty() || (s.devices[0].id != "empty" && !(all && s.devices.size() == 1))) continue;
    bool untouched = s.devices.size() == 1 || s.devices.size() == 1 + std::size(params::kClassicEffects);
    for (size_t i = 1; i < s.devices.size() && untouched; ++i) untouched = s.devices[i].bypass && s.devices[i].id == params::kClassicEffects[i - 1];
    if (!untouched) continue;
    s.devices.resize(1);
    if (classic_tracks)
      for (const char* id : params::kClassicEffects) { SceneDevice d; d.id = id; d.bypass = true; dsp::make_device(id)->read(d.s); s.devices.push_back(std::move(d)); }
    restore(s);
  }
  made_late = late;
  keep_scene();
}

/* ---------------------------------------------------------------- what the PAD FX pads play */

Engine::PadRack Engine::make_pads(int set) {
  PadRack r;
  r.set = std::clamp(set, 0, kPadSetCount - 1);
  for (auto& fx : r.fx) for (const auto& f : kPadSets[r.set].fx) if (f.id) fx.push_back(make_rack_fx(f));
  return r;
}

void Engine::swap_pads(PadRack& r) {
  const auto& set = kPadSets[r.set];
  for (size_t t = 0; t < tracks_.size(); ++t) {
    auto& tr = tracks_[t];
    for (auto& ln : tr.lent) for (const auto& d : tr.pad_fx) if (ln.d == d.get()) { ln = Lent{}; tr.joined = true; break; }
    std::swap(tr.pad_fx, r.fx[t]);
  }
  std::swap(pad_set_, r.set);
  for (size_t m = 0; m < macros_.size(); ++m)  // how hard each is pressed stays as it is: a held pad changes under my finger
    for (size_t k = 0; k < macros_[m].targets.size(); ++k) {
      const auto& mv = set.pads[m].moves[k];
      const auto* spec = params::find(mv.device);
      macros_[m].targets[k] = spec ? MacroTarget{mv.device, params::param_index(*spec, mv.param), mv.amount, -1} : MacroTarget{};
    }
}

/* ---------------------------------------------------------------- patterns */

bool cond_passes(int cond, int64_t pass, bool fill) {
  static constexpr int kA[] = {0, 0, 0, 0, 0, 1, 2, 1, 2, 3, 1, 2, 3, 4};
  static constexpr int kB[] = {0, 0, 0, 0, 0, 2, 2, 3, 3, 3, 4, 4, 4, 4};
  switch (cond) {
    case 0: return true;
    case 1: return fill;
    case 2: return !fill;
    case 3: return pass == 0;
    case 4: return pass != 0;
    default:
      if (cond < 0 || cond >= kCondCount) return true;
      return pass % kB[cond] == kA[cond] - 1;
  }
}

float Step::pressure(float x) const {
  if (lean <= 0) return 0;
  x = std::clamp(x, 0.0f, 1.0f);
  float p = 0;
  switch (lean_shape) {
    case 1: p = x; break;
    case 2: p = 1 - x; break;
    case 3: p = std::sin(0.5f * dsp::kTwoPi * x); break;
    case 4: p = 0.5f - 0.5f * std::cos(dsp::kTwoPi * 4 * x); break;
    default: {
      const float at = x * (kLeanPoints - 1);
      const auto i = std::min(static_cast<size_t>(at), curve.size() - 2);
      p = dsp::lerp(static_cast<float>(curve[i]), static_cast<float>(curve[i + 1]), at - static_cast<float>(i)) / 255.0f;
    }
  }
  return p * static_cast<float>(lean) / 100.0f;
}

bool Pattern::has_locks(int s) const {
  for (const auto& l : locks[static_cast<size_t>(s)]) if (l.pos >= 0) return true;
  return false;
}
const Lock* Pattern::find_lock(int s, int pos, int param, int voice) const {
  for (const auto& l : locks[static_cast<size_t>(s)]) if (l.pos == pos && l.param == param && l.voice == voice) return &l;
  return nullptr;
}
bool Pattern::set_lock(int s, int pos, int param, int voice, float value) {
  auto& ls = locks[static_cast<size_t>(s)];
  for (auto& l : ls) if (l.pos == pos && l.param == param && l.voice == voice) { l.value = value; return true; }
  for (auto& l : ls) if (l.pos < 0) { l = Lock{pos, param, voice, value}; return true; }
  return false;
}
void Pattern::clear_lock(int s, int pos, int param, int voice) {
  for (auto& l : locks[static_cast<size_t>(s)]) if (l.pos == pos && l.param == param && l.voice == voice) l = Lock{};
}
void Pattern::clear_step(int s) {
  for (auto& r : rows) r[static_cast<size_t>(s)] = Step{};
  locks[static_cast<size_t>(s)].fill(Lock{});
}
void Pattern::removed_pos(int pos) {  // GEN's locks (kGenPos) aren't in the lane and never move
  for (auto& ls : locks) for (auto& l : ls) { if (l.pos == kGenPos) continue; if (l.pos == pos) l = Lock{}; else if (l.pos > pos) --l.pos; }
}
void Pattern::inserted_pos(int pos) {
  for (auto& ls : locks) for (auto& l : ls) if (l.pos >= pos && l.pos != kGenPos) ++l.pos;
}
void Pattern::swapped_pos(int a, int b) {
  for (auto& ls : locks) for (auto& l : ls) { if (l.pos == a) l.pos = b; else if (l.pos == b) l.pos = a; }
}
void Pattern::replaced_pos(int pos) {
  for (auto& ls : locks) for (auto& l : ls) if (l.pos == pos) l = Lock{};
}

std::string rec_from_name(int from) {
  if (from == kFromMain) return "MAIN";
  if (from >= 1 && from <= kTracks) return "TRACK " + std::to_string(from);
  return "INPUT";
}

void Engine::cycle_rec_from(int t) {
  auto& tr = track(t);
  do tr.rec_from = (tr.rec_from + 1) % (kFromMain + 1);
  while (tr.rec_from == t + 1);  // never itself
}

bool Engine::takes_second(const dsp::Device* src) { return sequenced(src) && src->id() != "strike"; }
bool Engine::sequenced(const dsp::Device* src) { return src && src->id() != "stream" && src->id() != "looper" && src->id() != "empty"; }

/* ---------------------------------------------------------------- lanes and budget */

int Engine::lane_cost(int t) const {
  const auto& tr = track(t);
  int c = 0;
  for (size_t i = 0; i < tr.lane.size(); ++i)
    if (!tr.bypass[i]) c += tr.lane[i]->spec().cost;
  return c;
}

int Engine::project_cost() const {
  int c = 0;
  for (int t = 0; t < kTracks; ++t) c += lane_cost(t);
  return c;
}

int Engine::fx_count(int t) const { return static_cast<int>(track(t).lane.size()) - (track(t).second() ? 2 : 1); }

// Three is the most for adding one. A project from before that keeps all it had.
bool Engine::has_room(int t) const { return fx_count(t) < params::kFxMax; }

bool Engine::add(int t, std::string_view id, int at) {
  const auto* spec = params::find(id);
  if (!spec || !is_effect(*spec) || !has_room(t) || !can_afford(spec->cost)) return false;
  for (const auto& d : track(t).lane) if (d->id() == id) return false;  // one of each per lane
  auto& tr = track(t);
  const int n = static_cast<int>(tr.lane.size());
  if (at < 1 || at > n) at = n;
  if (tr.second()) at = std::max(at, 2);  // the second sound stays beside the first
  tr.lane.insert(tr.lane.begin() + at, dsp::make_device(id));
  fill_slots(*tr.lane[static_cast<size_t>(at)]);
  tr.bypass.insert(tr.bypass.begin() + at, false);
  if (at < n) {  // devices after it moved up one: their mappings and locks go with them
    for (auto& m : tr.mods) for (auto& tg : m.targets) if (tg.pos >= at && tg.pos != kMixPos) ++tg.pos;
    tr.pattern.inserted_pos(at);
  }
  stock();
  return true;
}

bool Engine::replace(int t, int pos, std::string_view id) {
  auto& tr = track(t);
  if (pos < 0 || pos >= static_cast<int>(tr.lane.size())) return false;
  const auto* spec = params::find(id);
  if (!spec) return false;
  auto& cur = tr.lane[static_cast<size_t>(pos)];
  const bool source_slot = pos == 0 || cur->spec().kind == params::DeviceKind::Source;
  if (pos > 0 && source_slot && !can_join(id)) return false;
  if (source_slot != (spec->kind == params::DeviceKind::Source)) return false;
  if (!source_slot) for (size_t i = 1; i < tr.lane.size(); ++i) if (static_cast<int>(i) != pos && tr.lane[i]->id() == id) return false;  // one of each per lane
  int freed = tr.bypass[static_cast<size_t>(pos)] ? 0 : cur->spec().cost;
  if (project_cost() - freed + spec->cost > params::kBudget) return false;
  auto old_sample = cur->sample();
  cur->all_off();
  const auto join = cur->join;
  if (pos == 0 && cap_.t == t) capture_forget();
  if (pos == 0) out_off(t);  // the new engine maps notes its own way: let go under the old one
  tr.spare.push_back({std::move(cur), true});  // another scene may use it; stock() decides
  cur = dsp::make_device(id);
  fill_slots(*cur, tr.spare.back().d.get());
  if (pos > 0) cur->join = join;
  for (auto& j : tr.joining) j.on = false;
  if (cur->uses_sample()) cur->set_sample(old_sample && !(dsp::cuts_samples(cur->id()) && old_sample->path == "(init)") ? old_sample : start_sample(cur->id()));
  tr.bypass[static_cast<size_t>(pos)] = false;
  for (auto& m : tr.mods) for (auto& tg : m.targets) if (tg.pos == pos) tg = ModTarget{};
  tr.pattern.replaced_pos(pos);
  if (pos == 0 && tr.second() && !takes_second(tr.source())) remove(t, 1);  // no notes, or drums: nothing to join
  stock();
  return true;
}

bool Engine::remove(int t, int pos) {
  auto& tr = track(t);
  if (pos <= 0 || pos >= static_cast<int>(tr.lane.size())) return false;
  tr.lane[static_cast<size_t>(pos)]->all_off();
  tr.spare.push_back({std::move(tr.lane[static_cast<size_t>(pos)]), true});
  tr.lane.erase(tr.lane.begin() + pos);
  tr.bypass.erase(tr.bypass.begin() + pos);
  for (auto& m : tr.mods)
    for (auto& tg : m.targets) {
      if (tg.pos == pos) tg = ModTarget{};
      else if (tg.pos > pos && tg.pos != kMixPos) --tg.pos;
    }
  tr.pattern.removed_pos(pos);
  stock();
  return true;
}

bool Engine::move(int t, int pos, int dir) {
  auto& tr = track(t);
  int to = pos + dir;
  if (pos <= 0 || to <= 0 || to >= static_cast<int>(tr.lane.size())) return false;
  if (tr.second() && (pos == 1 || to == 1)) return false;
  std::swap(tr.lane[static_cast<size_t>(pos)], tr.lane[static_cast<size_t>(to)]);
  bool b = tr.bypass[static_cast<size_t>(pos)];
  tr.bypass[static_cast<size_t>(pos)] = tr.bypass[static_cast<size_t>(to)];
  tr.bypass[static_cast<size_t>(to)] = b;
  for (auto& m : tr.mods)  // a device keeps its modulation when it moves
    for (auto& tg : m.targets) {
      if (tg.pos == pos) tg.pos = to;
      else if (tg.pos == to) tg.pos = pos;
    }
  tr.pattern.swapped_pos(pos, to);
  return true;
}

void Engine::toggle_bypass(int t, int pos) {
  auto& tr = track(t);
  if (pos <= 0 || pos >= static_cast<int>(tr.lane.size())) return;
  size_t p = static_cast<size_t>(pos);
  if (tr.bypass[p] && !can_afford(tr.lane[p]->spec().cost)) return;
  tr.bypass[p] = !tr.bypass[p];
}

/* ---------------------------------------------------------------- the second sound */

bool Engine::set_second(int t, std::string_view id) {
  auto& tr = track(t);
  if (id.empty()) return tr.second() && remove(t, 1);
  if (!can_join(id) || !takes_second(tr.source())) return false;
  if (tr.second()) return replace(t, 1, id);
  const auto* spec = params::find(id);
  if (!spec || !can_afford(spec->cost)) return false;
  tr.lane.insert(tr.lane.begin() + 1, dsp::make_device(id));
  fill_slots(*tr.lane[1]);
  tr.bypass.insert(tr.bypass.begin() + 1, false);
  if (tr.lane[1]->uses_sample()) tr.lane[1]->set_sample(make_init_sample());
  for (auto& m : tr.mods) for (auto& tg : m.targets) if (tg.pos >= 1 && tg.pos != kMixPos) ++tg.pos;
  tr.pattern.inserted_pos(1);
  tr.join_gain = 0; tr.first_gain = 1;
  for (auto& j : tr.joining) j.on = false;
  stock();
  return true;
}

namespace {
// The same key on the second engine. Between tuned engines the tuning is shared, so a degree is
// a degree; a drum holds the root; SAMPLER counts semitones from middle C.
int joined_note(const dsp::Device& a, const dsp::Device& b, int note) {
  const double octaves = a.id() == "strike" || a.counts_pieces() ? 0.0 : a.tuning() >= 0 ? static_cast<double>(note) / dsp::degrees_per_period(a.tuning()) : (note - 60) / 12.0;
  return b.tuning() >= 0 ? static_cast<int>(std::lround(octaves * dsp::degrees_per_period(b.tuning()))) : 60 + static_cast<int>(std::lround(octaves * 12));
}
}  // namespace

// The pitch of a track's note as a MIDI note, whatever its engine counts in.
static float key_of(const dsp::Device& s, int note) {
  auto real = [&](const char* label) { const int i = params::param_index(s.spec(), label); return i < 0 ? 0.0f : params::to_real(s.spec().params[i], s.get(i)); };
  if (s.counts_pieces()) return 60.0f;
  if (s.tuning() >= 0) return 69.0f + 12.0f * std::log2(dsp::tuning(s.tuning()).hz(note, 48.0f + std::round(real("ROOT"))) / 440.0f) + 12.0f * std::round(real("OCTAVE"));
  return s.id() == "sampler" ? static_cast<float>(note) : 60.0f;
}

static size_t drum_of(int note) { return static_cast<size_t>(((note % 8) + 8) % 8); }

void Engine::src_on(Track& tr, int note, float vel) {
  if (const auto* s = tr.source()) tr.key = key_of(*s, note);
  auto* s = tr.source();
  if (!s) return;
  s->note_on(note, vel);
  if (s->id() == "strike") {
    const size_t d = drum_of(note);
    if (by_hand_) { tr.finger[d] = true; tr.finger_press[d] = 0; }
    else if (tr.finger[d]) s->pressure(note, tr.finger_press[d]);  // struck again under my finger: it goes on being held
  }
  Track::Joining* to = &tr.joining[0];
  for (auto& j : tr.joining) { if (j.on && !j.loose && j.note == note) { to = &j; break; } if (!j.on) to = &j; }
  if (to->on && to->in && tr.second()) tr.second()->note_off(to->as);
  *to = Track::Joining{true, false, false, note, 0, vel, 0, 0};
}
void Engine::src_off(Track& tr, int note) {
  if (auto* s = tr.source(); s && s->id() == "strike") {
    if (by_hand_) tr.finger[drum_of(note)] = false;
    else if (tr.finger[drum_of(note)]) return;
  }
  if (auto* s = tr.source()) s->note_off(note);
  for (auto& j : tr.joining) {
    if (!j.on || j.loose || j.note != note) continue;
    if (j.in && tr.second()) tr.second()->note_off(j.as);
    j.on = false;
  }
}
void Engine::src_all_off(Track& tr) {
  tr.direct.fill(kNoNote);
  tr.finger.fill(false);
  if (auto* s = tr.source()) s->all_off();
  if (auto* s = tr.second()) s->all_off();
  for (auto& j : tr.joining) j.on = false;
}

float Engine::join_age(int t, float* press) const {
  float best = -1;
  for (const auto& j : track(t).joining) if (j.on && (best < 0 || j.age < best)) { best = j.age; if (press) *press = j.press; }
  return best;
}

// Bring the second sound in under the notes that have earned it, once a period.
void Engine::run_second(Track& tr, int n) {
  auto& s = *tr.second();
  const auto& a = *tr.source();
  const float dt = static_cast<float>(n) / kSr, after = dsp::join_seconds(s.join[dsp::kJoinAfter]);
  const int by = dsp::pick(s.join[dsp::kJoinBy], dsp::kByCount);
  float want = -1;
  for (auto& j : tr.joining) {
    if (!j.on || j.loose) continue;
    const bool held = by != dsp::kByLean && j.age >= after, leaned = by != dsp::kByHold && j.press > 0.12f;
    if (!j.in && (held || leaned)) {
      if (a.tuning() >= 0 && s.tuning() >= 0)  // one tuning and root for both
        for (const char* p : {"TUNING", "ROOT"}) s.set(params::param_index(s.spec(), p), a.get(params::param_index(a.spec(), p)));
      j.as = joined_note(a, s, j.note);
      s.note_on(j.as, std::max(j.vel, j.press));
      j.in = true;
    }
    if (!j.in) continue;
    s.pressure(j.as, j.press);
    want = std::max(want, held ? 1.0f : std::min(1.0f, j.press * 1.25f));
  }
  // let go: it stays as loud as it was while it dies away, and the first comes back up
  if (want >= 0) tr.join_gain += (want - tr.join_gain) * std::min(1.0f, dt * 12.0f);
  const float first = want >= 0 ? 1.0f - (1.0f - s.join[dsp::kJoinFirst]) * tr.join_gain : 1.0f;
  tr.first_gain += (first - tr.first_gain) * std::min(1.0f, dt * 12.0f);
}

/* ---------------------------------------------------------------- notes and transport */

void Engine::note_on(int t, int note, float vel, bool from_midi) {
  by_hand_ = !from_midi;
  play_on(track(t), note, vel);
  by_hand_ = false;
  for (auto& m : track(t).mods) if (m.type == Modulator::Adsr) m.gate = true;
}
void Engine::note_off(int t, int note, bool from_midi) {
  by_hand_ = !from_midi;
  play_off(track(t), note);
  capture_off(t, note);
  by_hand_ = false;
  for (auto& m : track(t).mods) if (m.type == Modulator::Adsr) m.gate = false;
}

void Engine::play_on(Track& tr, int note, float vel) {
  auto* s = tr.source();
  if (!s) return;
  if (playing_ && preroll_ <= 0) tr.heard.note(beat_ - top_);
  if (tr.arp.on && sequenced(s)) {
    if (!playing_ && !tr.arp.busy()) tr.arp.start_at(free_ + 0.02);  // now, give or take the moment it takes to put a chord down
    tr.arp.hold(note, vel);
    return;
  }
  src_on(tr, note, vel);
  if (std::find(tr.direct.begin(), tr.direct.end(), note) == tr.direct.end())
    if (auto free = std::find(tr.direct.begin(), tr.direct.end(), kNoNote); free != tr.direct.end()) *free = note;
  emit(static_cast<int>(&tr - tracks_.data()), note, vel, true, by_hand_);
}
void Engine::play_off(Track& tr, int note) {
  auto* s = tr.source();
  if (!s) return;
  if (playing_ && preroll_ <= 0 && tr.heard.note_first >= 0) tr.heard.note(beat_ - top_);
  for (auto& j : tr.joining) if (j.loose && j.note == note) j.on = j.loose = false;
  // It ends where it began. A scene can switch the arp on or off while a pad is down, and a release that only
  // reached the arp left the note itself sounding for ever.
  const auto began = std::find(tr.direct.begin(), tr.direct.end(), note);
  const bool direct = began != tr.direct.end();
  if (direct) *began = kNoNote;
  if (tr.arp.busy() || tr.arp.on) tr.arp.release(note);
  if (tr.arp.on && sequenced(s) && !direct) return;
  src_off(tr, note);
  emit(static_cast<int>(&tr - tracks_.data()), note, 0, false, by_hand_);
}

/* ---------------------------------------------------------------- MIDI out */

// A track's note as MIDI: STRIKE voices 36-43 (accented 44-51), synths' degrees around 60,
// SAMPLER's notes as they are. The same map MIDI in uses, so a round trip lands where it left.
int Track::scale_now() const {
  if (scale >= 0) return scale;
  return source() && source()->tuning() >= 0 ? dsp::kChromatic : dsp::kMinorScale;
}

// JOIN on drums: GEN plays around the drums I placed on this step, not instead of the whole step.
bool Engine::beside(const Pattern& pat, int step, GenStep& g) {
  int n = 0;
  for (int j = 0; j < g.nnotes; ++j) {
    const auto k = static_cast<size_t>(j);
    const int d = g.notes[k] & 7;
    if (pat.rows[static_cast<size_t>(d)][static_cast<size_t>(step)].on) continue;
    if (d == 4 && pat.rows[5][static_cast<size_t>(step)].on) continue;  // my open hat stays open
    g.notes[static_cast<size_t>(n)] = g.notes[k]; g.level[static_cast<size_t>(n++)] = g.level[k];
  }
  g.nnotes = n;
  return n > 0;
}

void Engine::in_key(const Track& tr, GenStep& g) {
  const auto* s = tr.source();
  if (tr.scale <= 0 || !s || s->id() == "strike" || s->counts_pieces()) return;
  int n = 0;
  for (int j = 0; j < g.nnotes; ++j) {  // two that land on the same note are one
    const int note = dsp::scale_snap(tr.scale, s->tuning(), g.notes[static_cast<size_t>(j)]);
    if (std::find(g.notes.begin(), g.notes.begin() + n, note) == g.notes.begin() + n) g.notes[static_cast<size_t>(n++)] = note;
  }
  g.nnotes = n;
}

int Engine::midi_note(int t, int note) const {
  const auto* s = track(t).source();
  if (!s) return note;
  if (s->id() == "strike") return 36 + std::clamp(note, 0, 15);
  if (s->slices()) return std::clamp(36 + note, 0, 127);
  if (s->tuning() >= 0) return std::clamp(60 + note, 0, 127);
  return std::clamp(note, 0, 127);
}
void Engine::emit_raw(uint8_t a, uint8_t b, uint8_t c, uint8_t n) {
  const uint8_t bytes[3] = {a, b, c};
  emit_bytes(bytes, n);
}
void Engine::emit_bytes(const uint8_t* b, uint8_t n) {
  const uint32_t w = midi_w_.load(std::memory_order_relaxed);
  if (w - midi_r_.load(std::memory_order_acquire) >= midi_q_.size()) return;  // full: drop rather than wait
  auto& m = midi_q_[w % midi_q_.size()];
  std::copy(b, b + n, m.b);
  m.n = n;
  midi_w_.store(w + 1, std::memory_order_release);
}
void Engine::emit(int t, int note, float vel, bool on, bool by_hand) {
  if (t < 0 || t >= kTracks) return;
  if (!on) {  // off goes out whenever its on did, on the same channel, whatever the settings say by now
    auto& held = out_held_[static_cast<size_t>(t)][static_cast<size_t>(midi_note(t, note))];
    if (held) emit_raw(static_cast<uint8_t>(0x80 | (held - 1)), static_cast<uint8_t>(midi_note(t, note)), 0, 3);
    held = 0;
    return;
  }
  if (midi.notes_out == 0 || (midi.notes_out == 1 && !by_hand)) return;
  const auto ch = static_cast<uint8_t>(midi.channel[static_cast<size_t>(t)] & 15);
  const auto nn = static_cast<uint8_t>(midi_note(t, note));
  auto& held = out_held_[static_cast<size_t>(t)][nn];
  if (held && held != ch + 1) emit_raw(static_cast<uint8_t>(0x80 | (held - 1)), nn, 0, 3);  // the channel changed under it
  held = static_cast<uint8_t>(ch + 1);
  emit_raw(static_cast<uint8_t>(0x90 | ch), nn, static_cast<uint8_t>(std::clamp(static_cast<int>(vel * 127.0f + 0.5f), 1, 127)), 3);
}
void Engine::out_off(int t) {
  auto& row = out_held_[static_cast<size_t>(t)];
  for (size_t n = 0; n < row.size(); ++n)
    if (row[n]) { emit_raw(static_cast<uint8_t>(0x80 | (row[n] - 1)), static_cast<uint8_t>(n), 0, 3); row[n] = 0; }
}
bool Engine::pop_midi(MidiOut& m) {
  const uint32_t r = midi_r_.load(std::memory_order_relaxed);
  if (r == midi_w_.load(std::memory_order_acquire)) return false;
  m = midi_q_[r % midi_q_.size()];
  midi_r_.store(r + 1, std::memory_order_release);
  return true;
}

void Engine::run_pending(double from, double to) {
  for (auto& tr : tracks_) {
    auto* src = tr.source();
    if (!src) continue;
    for (size_t i = 0; i < tr.pending_off.size();) {
      if (tr.pending_off[i].at < to) {
        if (tr.pending_off[i].raw) { src_off(tr, tr.pending_off[i].note); emit(static_cast<int>(&tr - tracks_.data()), tr.pending_off[i].note, 0, false, false); } else play_off(tr, tr.pending_off[i].note);
        tr.pending_off[i] = tr.pending_off.back(); tr.pending_off.pop_back();
      } else ++i;
    }
    for (size_t i = 0; i < tr.pending_on.size();) {
      if (tr.pending_on[i].at < to) {
        if (tr.pending_on[i].raw) { src_on(tr, tr.pending_on[i].note, tr.pending_on[i].vel); emit(static_cast<int>(&tr - tracks_.data()), tr.pending_on[i].note, tr.pending_on[i].vel, true, false); } else play_on(tr, tr.pending_on[i].note, tr.pending_on[i].vel);
        tr.pending_on[i] = tr.pending_on.back(); tr.pending_on.pop_back();
      } else ++i;
    }
  }
  (void)from;
}

void Engine::run_arps(double from, double to) {
  for (auto& tr : tracks_) {
    auto* src = tr.source();
    if (!tr.arp.on || !sequenced(src) || !tr.arp.busy()) continue;
    const bool drums = src->id() == "strike";
    const int period = drums ? 0 : src->tuning() >= 0 ? dsp::degrees_per_period(src->tuning()) : 12;
    arp_events_.clear();
    tr.arp.run(from, to, period, drums, arp_events_);
    for (const auto& ev : arp_events_) {
      if (ev.at < to) { src_on(tr, ev.note, ev.vel); emit(static_cast<int>(&tr - tracks_.data()), ev.note, ev.vel, true, false); }
      else if (tr.pending_on.size() < tr.pending_on.capacity()) tr.pending_on.push_back({ev.note, ev.at, ev.vel, true});
      if (tr.pending_off.size() < tr.pending_off.capacity()) tr.pending_off.push_back({ev.note, drums ? ev.at + 0.02 : ev.off, 0, true});  // drums: taps, not holds
      for (auto& m : tr.mods) if (m.type == Modulator::Adsr) m.gate = true;
    }
  }
}
void Engine::pressure(int t, int note, float p) {
  if (track(t).finger[drum_of(note)]) track(t).finger_press[drum_of(note)] = p;
  lean_on(track(t), note, p);
  if (cap_.t == t && playing_ && cap_.press.size() < kCapPress)
    for (size_t i = cap_.notes.size(); i-- > 0;) if (cap_.notes[i].note == note && cap_.notes[i].off < 0) { cap_.press.push_back({i, beat_, p}); break; }
  for (auto& r : rec_open_) if (r.t == t && r.note == note) { hold_press(r); r.p = static_cast<uint8_t>(std::lround(std::clamp(p, 0.0f, 1.0f) * 255)); }
}

void Engine::finger_up(int t, int note) {
  auto& tr = track(t);
  for (auto& j : tr.joining) {
    if (!j.on || j.note != note) continue;
    if (j.in && tr.second()) tr.second()->note_off(j.as);
    j.on = j.loose = false;
  }
}

// The finger's pressure, up to now: readings only arrive when it changes.
void Engine::hold_press(RecNote& r) {
  const double sd = track(r.t).pattern.step_beats();
  const int to = std::clamp(static_cast<int>((beat_ - r.start) / sd * kLeanRes), 0, static_cast<int>(r.press.size()));
  while (r.n < to) r.press[static_cast<size_t>(r.n++)] = r.p;
}

void Engine::lean_on(Track& tr, int note, float p) {
  if (auto* s = tr.source()) s->pressure(note, p);
  p = std::clamp(p, 0.0f, 1.0f);
  bool known = false;
  const bool arped = tr.arp.on;  // the arp's notes come and go under a finger that stays: keep the finger by itself
  for (auto& j : tr.joining) {
    if (!j.on || j.note != note) continue;
    j.press = p;
    known |= j.loose || !arped;
    if (j.loose && p <= 0) j.on = j.loose = false;
  }
  if (known) return;
  // A finger on something that isn't sounding under its own number: a slice, or a key the arp
  // is playing. It leans on the track all the same.
  if (p > 0) for (auto& j : tr.joining) if (!j.on) { j = Track::Joining{true, false, true, note, 0, 0, p, 0}; return; }
}

// How hard a track is being leaned on: the hardest pressed note, or the longest held, and
// smoothed so a pad's steps can't be heard. It comes back a little slower than it goes.
void Engine::run_lean(Track& tr, int n) {
  const auto& m = tr.mods[kLeanMod];
  const float dt = static_cast<float>(n) / kSr;
  static constexpr float kTimes[] = {0.1f, 0.15f, 0.25f, 0.35f, 0.5f, 0.75f, 1, 1.5f, 2, 3, 4, 6, 8};
  const float time = kTimes[std::clamp(m.rate, 0, 12)];
  float want = 0;
  for (auto& j : tr.joining) {
    if (!j.on) continue;
    j.age += dt;
    float p = m.shape == kLeanHold ? 0.0f : j.press;
    p = m.curve == 0 ? std::sqrt(p) : m.curve == 2 ? p * p : p;
    if (m.shape != kLeanPress && !j.loose) p = std::max(p, dsp::smoothstep((j.age - 0.12f) / time));  // a tap isn't a hold
    want = std::max(want, p);
  }
  const float ms = (want > tr.lean_now ? 25.0f : 110.0f) * (1.0f + m.glide * 14.0f);
  tr.lean_now += (want - tr.lean_now) * (1.0f - std::exp(-dt * 1000.0f / ms));
  if (tr.lean_now < 1e-4f && want == 0) tr.lean_now = 0;
}

void Engine::lean(Track& tr, const Step& s, int note, double at, double len) {
  if (s.lean <= 0 || len <= 0) return;
  Leaning* free = &tr.leaning[0];
  for (auto& q : tr.leaning) { if (q.on && q.note == note) { free = &q; break; } if (!q.on) free = &q; }
  *free = Leaning{true, note, at, len, s};
}
void Engine::run_leans(double at) {
  for (auto& tr : tracks_)
    for (auto& q : tr.leaning) {
      if (!q.on) continue;
      const double x = (at - q.at) / q.len;
      if (x >= 1) { q.on = false; continue; }
      if (x >= 0 && !tr.finger[drum_of(q.note)]) lean_on(tr, q.note, q.s.pressure(static_cast<float>(x)));
    }
}

void Engine::pitch_bend(int t, float x) { if (auto* s = track(t).source()) s->bend = std::clamp(x, -1.0f, 1.0f); }

void Engine::settle() {
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = track(t);
    if (tr.source()) for (const auto& p : tr.pending_off) { src_off(tr, p.note); emit(t, p.note, 0, false, false); }
    tr.pending_off.clear(); tr.pending_on.clear();
    for (auto& q : tr.leaning) q.on = false;
  }
}

// CLOCK: a start or continue byte. MTC: a full frame with the position, then quarter
// frames from render().
void Engine::sync_start(uint8_t transport) {
  mtc_s_ = beat_ * 60.0 / static_cast<double>(bpm_);
  if (midi.clock_out == kSyncClock) emit_raw(transport);
  if (midi.clock_out == kSyncMtc) {
    const auto f = static_cast<int64_t>(mtc_s_ * kMtcFps);
    const int64_t s = f / kMtcFps;
    const uint8_t full[10] = {0xF0, 0x7F, 0x7F, 0x01, 0x01, static_cast<uint8_t>(0x60 | (s / 3600 % 24)), static_cast<uint8_t>(s / 60 % 60),
                              static_cast<uint8_t>(s % 60), static_cast<uint8_t>(f % kMtcFps), 0xF7};  // 0x60: 30 fps
    emit_bytes(full, 10);
  }
}

void Engine::locate(double beat) {
  capture_forget();
  settle();
  for (int t = 0; t < kTracks; ++t) release_locks(t);
  beat_ = std::max(0.0, beat);
  preroll_ = 0;
  top_ = 0;
  for (auto& tr : tracks_) { tr.from = 0; tr.open = false; tr.skip.fill(-1); }
  if (song_on && !song.empty()) song_at(beat_);
  for (auto& tr : tracks_) tr.heard.forget();
  for (auto& tr : tracks_) tr.arp.resync();
  rec_k_.fill(-1);
  const int six = std::min(16383, static_cast<int>(beat_ * 4));  // song position counts sixteenths
  if (midi.clock_out == kSyncClock) emit_raw(0xF2, static_cast<uint8_t>(six & 127), static_cast<uint8_t>(six >> 7), 3);
  if (midi.clock_out == kSyncMtc) sync_start(0);
}

void Engine::resume() {
  if (playing_) return;
  playing_ = true;  // beat_ stays where STOP left it
  trim_ = 1;
  for (auto& tr : tracks_) tr.arp.resync();
  sync_start(0xFB);
}

void Engine::play(int count_in_beats) {
  if (playing_) return;
  playing_ = true; beat_ = 0; top_ = 0;
  capture_forget();
  for (int t = 0; t < kTracks; ++t) { end_take(t); track(t).from = 0; track(t).skip.fill(-1); }
  preroll_ = std::max(0, count_in_beats);
  trim_ = 1;
  settle();  // the clock jumps to the song's
  if (song_on && !song.empty()) song_start();
  if (main_armed) { main_armed = false; main_rec_ = true; }
  for (auto& tr : tracks_) tr.heard.forget();
  if (preroll_ <= 0) sync_start(0xFA);
  for (auto& tr : tracks_) tr.arp.resync();
  for (int t = 0; t < kTracks; ++t) release_locks(t);  // nothing left over from auditioning a lock
  for (auto& tr : tracks_) for (auto& m : tr.mods) m.seq_pos = 0;
  rec_k_.fill(-1);
}
void Engine::stop() {
  if (!playing_) {  // twice stops all audio, here and on what we play
    for (int t = 0; t < kTracks; ++t) { src_all_off(track(t)); out_off(t); }
  } else if (midi.clock_out == kSyncClock) emit_raw(0xFC);  // MTC has no stop: its quarter frames end
  for (auto& n : cap_.notes) if (n.off < 0) n.off = std::max(n.on, beat_);  // it can still be kept after STOP
  for (int t = 0; t < kTracks; ++t) end_take(t);
  playing_ = false;
  preroll_ = 0;
  trim_ = 1;
  settle();
  for (auto& tr : tracks_) {
    if (!tr.arp.latch) tr.arp.clear();  // the sequencer's notes leave the arp; a latched chord stays
    tr.arp.resync();
  }
  for (int t = 0; t < kTracks; ++t) release_locks(t);
  for (auto& r : rec_open_) r.t = -1;
}

void Engine::release_locks(int t) {
  auto& tr = track(t);
  if (tr.locked) for (auto& d : tr.lane) d->clear_locks();
  tr.locked = false;
  tr.lock_k = -1;
}

void Engine::tap_tempo(int64_t now_ms) {
  if (ntaps_ > 0 && now_ms - taps_[(ntaps_ - 1) % 4] > 2000) ntaps_ = 0;
  taps_[ntaps_ % 4] = now_ms;
  ++ntaps_;
  if (ntaps_ >= 2) {
    int k = std::min(ntaps_, 4);
    int64_t first = taps_[(ntaps_ - k) % 4], last = taps_[(ntaps_ - 1) % 4];
    if (last > first) set_bpm(60000.0f * static_cast<float>(k - 1) / static_cast<float>(last - first));
  }
}

int Engine::step_index() const { return playing_ ? static_cast<int>(std::floor(beat_ * 4.0)) : -1; }

int64_t Engine::track_k(int t) const {
  if (!playing_) return -1;
  return std::max<int64_t>(0, static_cast<int64_t>(std::floor((beat_ - track(t).from) / static_cast<double>(track(t).pattern.step_beats()))));
}

int Engine::track_step(int t) const {
  if (!playing_) return -1;
  return static_cast<int>(track_k(t) % std::clamp(track(t).pattern.length, 1, kSteps));
}

void Engine::apply_locks(Track& tr, int step) {
  if (tr.locked) for (auto& d : tr.lane) d->clear_locks();
  tr.locked = false;
  for (const auto& l : tr.pattern.locks[static_cast<size_t>(step)]) {
    if (l.pos < 0 || l.pos >= static_cast<int>(tr.lane.size())) continue;
    tr.lane[static_cast<size_t>(l.pos)]->set_lock(l.param, l.value, l.voice);
    tr.locked = true;
  }
}

// Steps fire inside [from, to) beats. Each track has its own length, speed
// and swing; a step plays when its row is on and it passes its probability
// and condition. Its locks are applied as it plays and stay until the track's
// next step that plays or carries locks. Ratchets and note-offs are queued
// as pending events in beats. Steps count from the track's `from`, where its scene or take began.
void Engine::run_sequencer(double song_from, double song_to) {
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    const double org = tr.from, from = song_from - org, to = song_to - org;
    if (tr.open) grow_take(tr, static_cast<int64_t>(std::floor(to / static_cast<double>(tr.pattern.step_beats()))));
    auto* src = tr.source();
    if (!src) continue;
    if (!tr.mix.playing || tr.mix.mute || !sequenced(src)) continue;
    auto& pat = tr.pattern;
    const int len = std::clamp(pat.length, 1, kSteps);
    const double sd = pat.step_beats();
    auto* strike = dynamic_cast<dsp::Strike*>(src);
    const double swing = (strike ? static_cast<double>(strike->swing()) : static_cast<double>(pat.swing)) / 100.0;
    const int hats_ratchet = strike ? strike->ratchet() : 1;
    const bool fill_now = fill || (strike && strike->fill());
    const int rows = strike ? 8 : 1;
    const int gen_period = strike ? 8 : src->tuning() >= 0 ? dsp::degrees_per_period(src->tuning()) : 12;
    // one step either side, so micro-timing can pull a step into this period
    for (auto k = static_cast<int64_t>(std::floor(from / sd)) - 1; static_cast<double>(k) * sd < to + sd; ++k) {
      if (k < 0) continue;
      const int idx = static_cast<int>(k % len);
      const int64_t pass = k / len;
      double grid = static_cast<double>(k) * sd;
      if (k % 2 == 1) grid += (swing - 0.5) * 2.0 * sd;  // swing delays odd steps
      bool any_on = false, step_plays = false;  // step_plays: a step here passes its condition (for GEN's MODE)
      for (int row = 0; row < rows; ++row) {
        const auto& s = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)];
        any_on |= s.on;
        step_plays |= s.on && cond_passes(s.cond, pass, fill_now);
      }
      // GEN: its locks for this step only, then what it would play here
      const int mode = tr.gen.v[0];
      GenStep g;
      if (mode != kGenOff) {
        tr.gen.clear_locks();
        for (const auto& l : pat.locks[static_cast<size_t>(idx)]) if (l.pos == kGenPos) tr.gen.set_lock(l.param, l.value);
        g = tr.gen.at(k, gen_period, strike != nullptr);
        in_key(tr, g);
      }
      // MODE: whether the hand-placed steps may play here, and whether GEN's notes do
      const GenMix mix = gen_mix(mode, step_plays, g.hit);
      const bool steps_ok = mix.steps, gen_plays = strike && mode == kGenJoin ? beside(pat, idx, g) : mix.gen;
      if (gen_plays) {
        const double at = grid + static_cast<double>(g.delay) * sd;
        if (at >= from && at < to) {
          if (tr.lock_k != k) { apply_locks(tr, idx); tr.lock_k = k; }
          tr.gen.remember(k, g);
          const int base = strike || src->tuning() >= 0 ? 0 : 60;  // SAMPLER: around middle C
          double gap = sd * static_cast<double>(g.spacing), t_on = at;
          for (int r = 0; r <= g.repeats; ++r) {
            for (int j = 0; j < g.nnotes; ++j) {
              const float v = std::max(0.05f, g.vel * g.level[static_cast<size_t>(j)] * std::pow(0.85f, static_cast<float>(r)));
              const int note = base + g.notes[static_cast<size_t>(j)] + (strike ? 0 : r * g.offset);
              if (r == 0 && t_on < to) play_on(tr, note, v); else tr.pending_on.push_back({note, org + t_on, v});
              tr.pending_off.push_back({note, org + t_on + (strike && g.gate <= 1.0f ? 0.02 : 1.0) * std::max(0.02, static_cast<double>(g.gate) * sd * (g.repeats ? std::min(1.0, static_cast<double>(g.spacing)) : 1.0)), 0});
            }
            t_on += gap;
            gap *= static_cast<double>(g.pace);
          }
          for (auto& m : tr.mods) if (m.type == Modulator::Adsr) m.gate = true;
        }
      }
      // a trigless lock changes the sound on the grid without playing a note
      if (!any_on && pat.has_locks(idx) && grid >= from && grid < to && tr.lock_k != k) { apply_locks(tr, idx); tr.lock_k = k; }
      for (int row = 0; row < rows; ++row) {
        const auto& s = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)];
        bool fill_hat = strike && strike->fill() && row >= 4 && idx % 2 == 1;  // STRIKE FILL: extra hats
        if (!s.on && !fill_hat) continue;
        if (!steps_ok) continue;  // GEN's MODE keeps this step quiet
        if (s.on && tr.skip[static_cast<size_t>(row)] == k) continue;  // just recorded: the pad played it
        const double at = grid + static_cast<double>(s.micro) / 24.0 * sd;
        if (at < from || at >= to) continue;
        if (s.on && (!cond_passes(s.cond, pass, fill_now) || (s.prob < 100 && rng_.uni() * 100.0f >= static_cast<float>(s.prob)))) continue;
        if (tr.lock_k != k) { apply_locks(tr, idx); tr.lock_k = k; }
        const float vel = s.on ? std::min(1.0f, s.vel + (s.accent && !strike ? 0.2f : 0.0f)) : 0.4f;
        const int hits = std::max(s.on ? s.ratchet : 1, strike && row >= 4 ? hats_ratchet : 1);
        if (strike) {
          const int note = row + (s.accent ? 8 : 0);
          play_on(tr, note, vel);
          // A drum step is a tap, let go at once, unless its LENGTH runs past the step: then the pad is held.
          const double steps = s.on ? static_cast<double>(s.steps()) : 0;
          if (steps > 1) lean(tr, s, note, org + at, steps * sd);
          tr.pending_off.push_back({note, org + at + (steps > 1 ? steps * sd : tr.arp.on ? sd * 0.9 : 0.02), 0});
          for (int r = 1; r < hits; ++r) {
            const double hit = org + at + sd * r / hits;
            tr.pending_on.push_back({note, hit, vel * 0.85f});
            if (steps <= 1 && !tr.arp.on) tr.pending_off.push_back({note, hit + 0.02, 0});
          }
          continue;
        }
        const double gate = std::min(static_cast<double>(s.steps()) * sd, hits > 1 ? sd / hits * 0.9 : 1e9);
        int notes[kChord] = {s.note, s.chord[0], s.chord[1], s.chord[2]};
        for (int r = 0; r < hits; ++r) {
          const double on_at = org + at + sd * r / hits;
          for (int n : notes) {
            if (n == kNoNote) continue;
            if (r == 0) play_on(tr, n, vel); else tr.pending_on.push_back({n, on_at, vel * 0.85f});
            tr.pending_off.push_back({n, on_at + gate, 0});
            if (r == 0) lean(tr, s, n, on_at, gate);
          }
        }
        for (auto& m : tr.mods) if (m.type == Modulator::Adsr) m.gate = true;
      }
    }
  }
}

/* ---------------------------------------------------------------- live recording */

bool Engine::has_steps(const Track& tr) const {
  for (const auto& row : tr.pattern.rows) for (const auto& s : row) if (s.on) return true;
  return false;
}

// AUTO: a drum pattern goes round so hits can be piled up on it; anything else runs on until
// it's stopped. A length I set myself is always kept to.
bool Engine::runs_on(int t) const {
  const auto& tr = track(t);
  if (!sequenced(tr.source()) || has_steps(tr) || rec_length == kRecLoop) return false;
  return rec_length == kRecPlayed || (tr.source()->id() != "strike" && tr.pattern.length == kPageSteps);
}

void Engine::grow_take(Track& tr, int64_t k) {  // long enough to hold step k, in whole bars
  const auto bar = static_cast<int64_t>(std::lround(4.0f / tr.pattern.step_beats()));
  const int64_t need = (std::max<int64_t>(k, 0) / bar + 1) * bar;
  if (need > kSteps) { tr.pattern.length = static_cast<int>(kSteps / bar * bar); tr.open = false; return; }  // full: it goes round from here
  tr.pattern.length = std::max(tr.pattern.length, static_cast<int>(need));
}

void Engine::end_take(int t) {
  auto& tr = track(t);
  for (auto& r : rec_open_) if (r.t == t) record_release(t, r.note);
  if (!tr.open) return;
  tr.open = false;
  auto& pat = tr.pattern;
  if (!has_steps(tr)) { pat.length = tr.take_was; return; }
  const int bar = static_cast<int>(std::lround(4.0f / pat.step_beats()));
  const double played = std::max(1.0, std::ceil((tr.take_last - 0.5) / 4.0));  // let go just after the bar line doesn't make another bar
  int bars = 1, last = 0;
  while (bars < played) bars *= 2;
  for (const auto& row : pat.rows) for (int s = 0; s < kSteps; ++s) if (row[static_cast<size_t>(s)].on) last = std::max(last, s);
  while (bars * bar <= last) bars *= 2;
  // Over a form that isn't 4, 8 or 16 bars, a blues for one, the take is as long as the form
  double form = 0;
  for (int o = 0; o < kTracks; ++o) if (o != t && has_steps(tracks_[static_cast<size_t>(o)])) { const auto& p = tracks_[static_cast<size_t>(o)].pattern; form = std::max(form, static_cast<double>(p.length) * static_cast<double>(p.step_beats())); }
  const double form_bars = form / 4;
  if (form_bars < bars && form_bars > bars / 2 && form_bars >= played && form_bars * bar > last && std::fabs(form_bars - std::round(form_bars)) < 1e-6) bars = static_cast<int>(std::lround(form_bars));
  pat.length = std::min(bars * bar, kSteps / bar * bar);
}

/* ---------------------------------------------------------------- capture */

void Engine::capture_forget() { cap_.notes.clear(); cap_.press.clear(); cap_.t = -1; ++cap_.changes; }

void Engine::capture_note(int t, int note, float vel) {
  if (!playing_ || preroll_ > 0 || !sequenced(track(t).source()) || t != focus) return;
  if (cap_.t != t) capture_forget();
  if (!cap_.notes.empty()) {  // two bars of nothing: this is another idea
    const auto& last = cap_.notes.back();
    if (!capture_held() && beat_ - std::max(last.on, last.off) > 8) capture_forget();
  }
  if (cap_.notes.size() >= kCapNotes) {  // the oldest half goes
    const size_t gone = kCapNotes / 2;
    cap_.notes.erase(cap_.notes.begin(), cap_.notes.begin() + static_cast<std::ptrdiff_t>(gone));
    std::erase_if(cap_.press, [&](const CapPress& x) { return x.which < gone; });
    for (auto& x : cap_.press) x.which -= gone;
  }
  cap_.t = t;
  cap_.notes.push_back({note, vel, beat_, -1});
  ++cap_.changes;
}

void Engine::capture_off(int t, int note) {
  if (cap_.t != t) return;
  for (auto& n : cap_.notes) if (n.note == note && n.off < 0) { n.off = std::max(beat_, n.on); ++cap_.changes; }
}

int Engine::capture(int t) {
  if (cap_.t != t || cap_.notes.empty()) return 0;
  auto& tr = track(t);
  if (tr.open) end_take(t);
  const double beat = beat_, pre = preroll_;
  const bool was_playing = playing_, was_rec = seq_rec;
  for (auto& n : cap_.notes) if (n.off < 0) n.off = std::max(n.on, beat);  // still held: until now
  // A track with steps takes the last time round. One without takes all of it, and gets as long as it needs.
  const bool all = runs_on(t);
  const double sd = static_cast<double>(tr.pattern.step_beats());
  const double from = cap_.notes.back().on - (all ? kSteps : std::clamp(tr.pattern.length, 1, kSteps)) * sd + sd * 0.5;
  struct Event { double at; int kind; size_t which; float p; };  // 0 released, 1 played, 2 pressed harder or softer
  std::vector<Event> events;
  int count = 0;
  for (size_t i = 0; i < cap_.notes.size(); ++i) {
    const auto& n = cap_.notes[i];
    if (n.on <= from) continue;
    events.push_back({n.on, 1, i, n.vel}); events.push_back({std::max(n.off, n.on + 1e-6), 0, i, 0});
    ++count;
  }
  for (const auto& x : cap_.press) if (cap_.notes[x.which].on > from) events.push_back({x.at, 2, x.which, x.p});
  std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.at < b.at; });
  playing_ = seq_rec = true; preroll_ = 0;
  rec_k_[static_cast<size_t>(t)] = -1;
  for (const auto& e : events) {  // played again into the recorder, each at its own time
    beat_ = e.at;
    const auto& n = cap_.notes[e.which];
    if (e.kind == 1) record_note(t, n.note, n.vel);
    else if (e.kind == 0) record_release(t, n.note);
    else for (auto& r : rec_open_) if (r.t == t && r.note == n.note) { hold_press(r); r.p = static_cast<uint8_t>(std::lround(std::clamp(e.p, 0.0f, 1.0f) * 255)); }
  }
  end_take(t);
  beat_ = beat; preroll_ = pre; playing_ = was_playing; seq_rec = was_rec;
  rec_k_[static_cast<size_t>(t)] = -1;
  tr.skip.fill(-1);
  capture_forget();
  return count;
}

void Engine::record_note(int t, int note, float vel) {
  if (!seq_rec) capture_note(t, note, vel);
  if (!seq_rec || !playing_ || preroll_ > 0.5) return;
  auto& tr = track(t);
  auto* src = tr.source();
  if (!sequenced(src)) return;
  auto& pat = tr.pattern;
  if (!tr.open && runs_on(t)) {
    // It begins at the bar this note is in, or further back so that it lines up with the
    // longest loop already going: PLAY starts them all together.
    double longest = tr.tape.empty() ? 4.0 : tr.tape.beats;
    for (const auto& o : tracks_) {
      if (&o == &tr) continue;
      if (sequenced(o.source()) && (has_steps(o) || o.gen.on())) longest = std::max(longest, static_cast<double>(o.pattern.length * o.pattern.step_beats()));
      if (!o.tape.empty() && o.tape.on) longest = std::max(longest, o.tape.beats);
    }
    longest = bars_for(longest) * 4.0;
    tr.from = top_ + std::floor((beat_ - top_ + 0.5) / longest) * longest;
    tr.take_was = pat.length;
    tr.open = true; tr.take_last = 0;
    tr.lock_k = -1; tr.skip.fill(-1);
    rec_k_[static_cast<size_t>(t)] = -1;
    pat.length = 1;
    grow_take(tr, 0);
  }
  const double pos = (beat_ - tr.from) / static_cast<double>(pat.step_beats());
  const auto k = std::max<int64_t>(0, std::llround(pos));  // nearest step
  if (tr.open) { grow_take(tr, k); tr.take_last = std::max(tr.take_last, beat_ - tr.from); }
  const int len = std::clamp(pat.length, 1, kSteps);
  const int nudge = rec_quantize ? 0 : std::clamp(static_cast<int>(std::lround((pos - static_cast<double>(k)) * 24.0)), -12, 12);  // REC QUANTIZE off: keep the timing
  const int idx = static_cast<int>(k % len);
  const bool strike = src->id() == "strike";
  const int row = strike ? (note % 8) : 0;
  auto& st = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)];
  const bool same_step = rec_k_[static_cast<size_t>(t)] == k && st.on && !strike;
  if (same_step) {  // more notes on the step this pass: build a chord
    bool have = st.note == note;
    for (int c : st.chord) have |= c == note;
    if (!have) for (auto& c : st.chord) if (c == kNoNote) { c = note; st.shape = kChordRec; break; }
  } else {
    st = Step{};
    st.on = true;
    st.note = strike ? 0 : note;
    st.accent = strike && note >= 8;
    st.vel = vel;
    st.micro = nudge;
  }
  rec_k_[static_cast<size_t>(t)] = k;
  tr.skip[static_cast<size_t>(row)] = k;  // the sequencer hasn't got there yet when I play early: don't sound it twice
  for (auto& r : rec_open_) if (r.t < 0) { r.t = t; r.note = note; r.row = row; r.step = idx; r.start = beat_; r.n = 0; r.p = 0; break; }
}

void Engine::record_release(int t, int note) {
  for (auto& r : rec_open_) {
    if (r.t != t || r.note != note) continue;
    auto& tr = track(t);
    auto& pat = tr.pattern;
    hold_press(r);
    if (tr.open) tr.take_last = std::max(tr.take_last, beat_ - tr.from);
    const double held = (beat_ - r.start) / static_cast<double>(pat.step_beats());  // in steps
    auto& st = pat.rows[static_cast<size_t>(r.row)][static_cast<size_t>(r.step)];
    int best = 0;
    for (int g = 0; g < kGateCount; ++g) if (std::fabs(static_cast<double>(kGates[g]) - held) < std::fabs(static_cast<double>(kGates[best]) - held)) best = g;
    if (st.on) {
      st.gate = best; st.span = 0;
      // how it was leaned on, across the length the step will play
      uint8_t most = 0;
      for (int i = 0; i < r.n; ++i) most = std::max(most, r.press[static_cast<size_t>(i)]);
      if (most >= 8 && st.lean == 0) {
        for (int i = 0; i < kLeanPoints; ++i) {
          const int at = static_cast<int>(static_cast<float>(i) / (kLeanPoints - 1) * kGates[best] * kLeanRes);
          st.curve[static_cast<size_t>(i)] = r.press[static_cast<size_t>(std::clamp(at, 0, r.n - 1))];
        }
        st.lean = 100; st.lean_shape = 0;
      }
    }
    r.t = -1;
  }
}

void Engine::record_lock(int t, int pos, int param, int voice, float value) {
  if (!seq_rec || !playing_) return;
  auto& tr = track(t);
  if (!sequenced(tr.source())) return;
  int idx = track_step(t);
  if (idx < 0) return;
  tr.pattern.set_lock(idx, pos, param, voice, value);
}

/* ---------------------------------------------------------------- modulation */

void Engine::apply_modulation(int n) {
  const double spb = 60.0 / static_cast<double>(bpm_) * static_cast<double>(kSr);
  for (auto& tr : tracks_) {
    for (auto& d : tr.lane) { d->mod.fill(0.0f); d->feed = {1, 1}; }
    for (auto& d : tr.pad_fx) d->mod.fill(0.0f);
  }
  for (auto& tr : tracks_) {
    run_lean(tr, n);
    tr.mix_mod.fill(0);
    {  // LEAN's own six
      const float by = tr.lean_now * tr.mods[kLeanMod].depth;
      auto in = [&](int to) { return let_in(tr.lean[static_cast<size_t>(to)], by); };
      tr.lean_filter = held_back(tr.lean[kLeanFilter], by);
      for (auto& d : tr.lane) {
        if (d->id() == "echo") d->feed = {in(kLeanEcho), in(kLeanReverb)};
        const int wet = d->id() == "drive" || d->id() == "grains" ? params::param_index(d->spec(), "WET") : -1;
        if (wet >= 0) d->mod[static_cast<size_t>(wet)] -= d->get(wet) * (1 - in(d->id() == "drive" ? kLeanDrive : kLeanGrains));
      }
    }
    float follow = 0;
    for (int s = 0; s < n; ++s) follow = std::max(follow, std::fabs(tr.mono[static_cast<size_t>(s)]));
    for (auto& m : tr.mods) {
      static constexpr const char* divs[] = {"1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "3/16", "1/4", "3/8", "1/2", "1/1", "2/1", "4/1"};
      float period = params::div_beats(divs[std::clamp(m.rate, 0, 12)]) * static_cast<float>(spb);
      m.phase += static_cast<float>(n) / std::max(1.0f, period);
      bool wrapped = m.phase >= 1.0f;
      m.phase -= std::floor(m.phase);
      float v = 0;
      switch (m.type) {
        case Modulator::Wave: {
          float p = m.phase;
          v = m.shape == 0 ? std::sin(dsp::kTwoPi * p) : m.shape == 1 ? 1 - 4 * std::fabs(p - 0.5f) : m.shape == 2 ? 2 * p - 1 : (p < 0.5f ? 1.0f : -1.0f);
          break;
        }
        case Modulator::Lean: v = tr.lean_now * 2 - 1; break;
        case Modulator::Random:
          if (wrapped) m.held = rng_.bi();
          m.slew += (m.held - m.slew) * 0.2f;  // not m.out: that's after UNIPOLAR, and feeding it back stuck it at the top
          v = m.slew;
          break;
        case Modulator::Follow:
          m.env = std::max(follow, m.env * 0.9f);
          v = std::min(1.0f, m.env * 2.0f) * 2 - 1;
          break;
        case Modulator::Adsr:
          m.env = m.gate ? std::min(1.0f, m.env + 0.2f) : m.env * 0.9f;
          v = m.env * 2 - 1;
          break;
        case Modulator::Seq: {  // one value per step; synced to the bar while playing, free-running when stopped
          const int len = std::clamp(m.seq_len, 1, kSeqSteps);
          float frac;
          if (playing_) {
            const double div = static_cast<double>(std::max(1e-3f, params::div_beats(divs[std::clamp(m.rate, 0, 12)])));
            const double pos = std::max(0.0, beat_ - top_) / div;
            m.seq_pos = static_cast<int>(static_cast<int64_t>(std::floor(pos)) % len);
            frac = static_cast<float>(pos - std::floor(pos));
          } else {
            if (wrapped) m.seq_pos = (m.seq_pos + 1) % len;
            m.seq_pos %= len;
            frac = m.phase;
          }
          const float a = m.steps[static_cast<size_t>(m.seq_pos)], b = m.steps[static_cast<size_t>((m.seq_pos + 1) % len)];
          const float g = std::clamp(m.glide, 0.0f, 1.0f);
          const float t = g > 0 && frac > 1 - g ? (frac - (1 - g)) / g : 0.0f;  // glide over the last part of the step
          v = dsp::lerp(a, b, t * t * (3 - 2 * t)) * 2 - 1;
          break;
        }
      }
      if (!m.bipolar) v = v * 0.5f + 0.5f;
      m.out = v;
      for (const auto& tg : m.targets) {
        if (tg.pos == kMixPos && tg.param >= 0 && tg.param < static_cast<int>(tr.mix_mod.size())) tr.mix_mod[static_cast<size_t>(tg.param)] += v * tg.amount * m.depth;
        if (tg.pos < 0 || tg.pos >= static_cast<int>(tr.lane.size()) || tg.param < 0) continue;
        tr.lane[static_cast<size_t>(tg.pos)]->mod[static_cast<size_t>(tg.param)] += v * tg.amount * m.depth;
      }
    }
  }
  for (auto& tr : tracks_) for (auto& ln : tr.lent) ln.want = 0;
  for (auto& mc : macros_) {
    if (mc.value <= 0.0001f) { mc.on_track = -1; continue; }
    if (mc.on_track < 0) mc.on_track = std::clamp(focus, 0, kTracks - 1);  // where I was when it was pressed: a latched one stays there
    for (const auto& tg : mc.targets) {
      if (tg.param >= 0 && !tg.device.empty() && (tg.track < 0 || tg.track == mc.on_track)) lend(tracks_[static_cast<size_t>(mc.on_track)], tg.device, std::min(1.0f, mc.value * 2));
      if (tg.param < 0 || tg.device.empty()) continue;
      for (int t = 0; t < kTracks; ++t) {
        if (tg.track >= 0 && tg.track != t) continue;
        for (auto& d : tracks_[static_cast<size_t>(t)].lane)
          if (d->id() == tg.device) d->mod[static_cast<size_t>(tg.param)] += mc.value * tg.amount;
      }
      for (auto& d : tracks_[static_cast<size_t>(mc.on_track)].pad_fx)
        if (d->id() == tg.device) d->mod[static_cast<size_t>(tg.param)] += mc.value * tg.amount;
    }
  }
}

// PERFORM on an effect that's switched off, or not in the chain at all: it's there for as long as the pad is held. What
// goes in follows the pressure, and what's inside it (an echo) finishes by itself after I let go.
void Engine::lend(Track& tr, std::string_view id, float want) {
  for (size_t i = 1; i < tr.lane.size(); ++i) {
    if (tr.lane[i]->id() != id) continue;
    if (tr.bypass[i]) lend_this(tr, *tr.lane[i], want);
    return;
  }
  for (auto& d : tr.pad_fx) if (d->id() == id) { lend_this(tr, *d, want); return; }
}

bool Engine::lend_this(Track& tr, dsp::Device& d, float want) {
  Lent* at = nullptr;
  for (auto& ln : tr.lent) if (ln.d == &d) at = &ln;
  if (!at) {
    int cost = project_cost() + d.spec().cost;
    for (const auto& tk : tracks_) for (const auto& ln : tk.lent) if (ln.d) cost += ln.cost;
    if (cost > params::kBudget) return false;
    for (auto& ln : tr.lent) if (!ln.d) { at = &ln; break; }
    if (!at) return false;
    *at = Lent{&d, d.spec().cost, 0, 0, 0};
  }
  at->want = std::max(at->want, want);
  return true;
}

void Engine::run_lent(Track& tr, dsp::Device& d, float* l, float* r, int n, const dsp::Ctx& c) {
  Lent* at = nullptr;
  for (auto& ln : tr.lent) if (ln.d == &d) at = &ln;
  if (!at) return;
  std::array<float, kBlock> wl{}, wr{};
  const float from = at->send, to = from + std::clamp(at->want - from, -0.2f, 0.2f);  // 15 ms from nothing to all of it
  at->send = to;
  for (int s = 0; s < n; ++s) {
    const float x = dsp::lerp(from, to, static_cast<float>(s + 1) / static_cast<float>(n));
    wl[static_cast<size_t>(s)] = l[s] * x; wr[static_cast<size_t>(s)] = r[s] * x;
    l[s] *= 1 - x; r[s] *= 1 - x;
  }
  d.process(wl.data(), wr.data(), n, c);
  at->rung = to > 0 ? 0 : at->rung + n;
  constexpr int kLongest = 8 * kSr, kFade = kSr / 2;
  float peak = 0;
  for (int s = 0; s < n; ++s) {
    const float out = std::clamp(static_cast<float>(kLongest - at->rung) / static_cast<float>(kFade), 0.0f, 1.0f);
    const float a = wl[static_cast<size_t>(s)] * out, b = wr[static_cast<size_t>(s)] * out;
    l[s] += a; r[s] += b;
    peak = std::max(peak, std::max(std::fabs(a), std::fabs(b)));
  }
  at->quiet = to <= 0 && peak < 1e-4f ? at->quiet + n : 0;
  if (at->quiet > kSr / 2 || at->rung >= kLongest) { d.kill(); *at = Lent{}; }
}

int Engine::macro_works(int m) const {
  const auto& tg = macros_[static_cast<size_t>(m)].targets[0];
  const auto& tr = track(std::clamp(focus, 0, kTracks - 1));
  for (size_t i = 1; i < tr.lane.size(); ++i) if (tr.lane[i]->id() == tg.device && !tr.bypass[i]) return 2;
  const auto* spec = params::find(tg.device);
  if (!spec) return 0;
  for (const auto& ln : tr.lent) if (ln.d && ln.d->id() == tg.device) return 1;
  int cost = project_cost() + spec->cost;
  for (const auto& tk : tracks_) for (const auto& ln : tk.lent) if (ln.d) cost += ln.cost;
  return cost <= params::kBudget ? 1 : 0;
}

/* ---------------------------------------------------------------- render */

/* ---------------------------------------------------------------- one track, or four at once */

void Engine::pin(bool one) {
#if defined(__linux__)
  one ? stay_on(1, 1) : stay_on(1, 3);  // the helpers have 2 and 3
#else
  (void)one;
#endif
}

void Engine::set_cores(int n) {
  std::unique_ptr<Cores> fresh = n > 1 ? std::make_unique<Cores>() : nullptr;  // starting threads takes longer than a period
  auto g = lock();
  if ((n > 1) == (cores_ != nullptr)) { g.unlock(); return; }
  cores_.swap(fresh);
  g.unlock();
}

// Everything a track does in a period, from its engine to its fader. With several cores two of these run at once, so
// nothing in here may write to another track or to the engine.
void Engine::render_track(int t, const Turn& u) {
  dsp::Ctx c = u.c;
  c.self = t;
  for (int k = 0; k < kTracks; ++k) c.side[k] = u.shared && k >= t ? was_[static_cast<size_t>(k)].mono.data() : tracks_[static_cast<size_t>(k)].mono.data();
  const float *in_l = u.in_l, *in_r = u.in_r;
  const int n = u.n;
  const double beats = u.beats;
  const bool counting = u.counting, any_solo = u.any_solo;
  auto& tr = tracks_[static_cast<size_t>(t)];
  float* l = tr.out_l.data();
  float* r = tr.out_r.data();
  std::fill_n(l, n, 0.0f); std::fill_n(r, n, 0.0f);
  if (!tr.lane.empty()) {
    // RESAMPLE: the source hears another track or the main mix instead of the input. Tracks
    // before this one are this period's audio, the rest (and MAIN) the previous period's: 2.9 ms.
    if (tr.rec_from >= 1 && tr.rec_from <= kTracks && tr.rec_from != t + 1) {
      const int f = tr.rec_from - 1;
      if (f < t && c.wait_for) c.wait_for(c.cores, f);
      const bool then = u.shared && f > t;  // it may have started already, so what it was
      c.in_l = then ? was_[static_cast<size_t>(f)].tap_l.data() : tracks_[static_cast<size_t>(f)].tap_l.data();
      c.in_r = then ? was_[static_cast<size_t>(f)].tap_r.data() : tracks_[static_cast<size_t>(f)].tap_r.data();
    } else if (tr.rec_from == kFromMain) {
      c.in_l = main_prev_l_.data(); c.in_r = main_prev_r_.data();
    }
    tr.lane[0]->process(l, r, n, c);
    tr.lane[0]->tone(l, r, n);  // before the tape, so a press keeps it
    if (auto* two = tr.second(); two && !tr.bypass[1]) {
      const float was = tr.join_gain * two->join[dsp::kJoinLevel], f0 = tr.first_gain;
      run_second(tr, n);
      const float now = tr.join_gain * two->join[dsp::kJoinLevel], f1 = tr.first_gain;
      std::array<float, kBlock> l2{}, r2{};
      two->process(l2.data(), r2.data(), n, c);
      two->tone(l2.data(), r2.data(), n);
      for (int s = 0; s < n; ++s) {
        const float x = static_cast<float>(s) / static_cast<float>(n), up = dsp::lerp(was, now, x), f = dsp::lerp(f0, f1, x);
        l[s] = l[s] * f + l2[static_cast<size_t>(s)] * up; r[s] = r[s] * f + r2[static_cast<size_t>(s)] * up;
      }
    }
    c.in_l = in_l ? in_l : zeros_.data(); c.in_r = in_r ? in_r : zeros_.data();
  }
  if (tr.hush > 0) {  // just pressed: the tape has it now
    for (int s = 0; s < n; ++s) { const float h = static_cast<float>(std::max(0, tr.hush--)) / kTapeFade; l[s] *= h; r[s] *= h; }
    if (tr.hush <= 0) { tr.hush = 0; tr.lane[0]->kill(); if (auto* two = tr.second()) two->kill(); for (auto& j : tr.joining) j.on = false; }
  }
  if (playing_ && !counting) {
    if (n == kBlock) tr.heard.add(l, r, beat_ - top_, beats);
    play_tape(tr, l, r, n, beat_ - top_, beats);
  }
  for (int s = 0; s < n; ++s) { l[s] += tr.route_l[static_cast<size_t>(s)]; r[s] += tr.route_r[static_cast<size_t>(s)]; }
  if (tr.mix.monitor && in_l) for (int s = 0; s < n; ++s) { l[s] += in_l[s]; r[s] += in_r[s]; }
  c.key = tr.key;
  for (size_t i = tr.second() ? 2 : 1; i < tr.lane.size(); ++i)
    if (!tr.bypass[i]) tr.lane[i]->process(l, r, n, c);
    else run_lent(tr, *tr.lane[i], l, r, n, c);
  for (auto& d : tr.pad_fx) run_lent(tr, *d, l, r, n, c);
  if (tr.tails[0].d) run_tails(tr, l, r, n, c);
  if (tr.joined && n > 0) { tr.seam_l = tr.last_l - l[0]; tr.seam_r = tr.last_r - r[0]; tr.joined = false; }  // carry on from the last sound's final sample, and let the difference die away in 3 ms
  if (std::fabs(tr.seam_l) + std::fabs(tr.seam_r) > 1e-5f)
    for (int s = 0; s < n; ++s) { l[s] += tr.seam_l; r[s] += tr.seam_r; tr.seam_l *= 0.98f; tr.seam_r *= 0.98f; }
  if (n > 0) { tr.last_l = l[n - 1]; tr.last_r = r[n - 1]; }
  std::copy_n(l, n, tr.tap_l.data()); std::copy_n(r, n, tr.tap_r.data());  // before the fader: a muted track can still be resampled
  // mixer: DJ filter, pan, level, mute
  // LEAN closes the lowpass at rest and opens it to where FILTER is
  const bool moving = tr.lean[kLeanFilter] != 0 || tr.mix_mod[kMixFilter] != 0;  // then it stays in line even fully open, so it can't click in and out
  float f = std::clamp(tr.mix.filter * (1 - tr.lean_filter) - tr.lean_filter * 0.72f + tr.mix_mod[kMixFilter], -1.0f, 1.0f);
  if (std::fabs(f) <= 0.02f && moving) f = -0.001f;
  if (std::fabs(f) > 0.02f || moving) {
    float hz = f < 0 ? 18000.0f * std::exp2(f * 9.0f) : 20.0f * std::exp2(f * 9.0f);
    tr.dj_l.set(hz, 0.9f); tr.dj_r.set(hz, 0.9f);
    for (int s = 0; s < n; ++s) {
      tr.dj_l.tick(l[s]); tr.dj_r.tick(r[s]);
      l[s] = f < 0 ? tr.dj_l.lp : tr.dj_l.hp; r[s] = f < 0 ? tr.dj_r.lp : tr.dj_r.hp;
    }
  }
  const float gain = tr.mix.mute || (any_solo && !tr.mix.solo) ? 0.0f : params::db_to_gain(std::min(6.0f, tr.mix.level_db + 30.0f * tr.mix_mod[kMixLevel]));
  const float gain_from = tr.gain_was;
  tr.gain_was = gain;
  const float pan = std::clamp(tr.mix.pan + tr.mix_mod[kMixPan], -1.0f, 1.0f);
  const float pl = std::sqrt(0.5f * (1 - pan)) * 1.414f, pr = std::sqrt(0.5f * (1 + pan)) * 1.414f;
  float peak = 0;
  for (int s = 0; s < n; ++s) {
    const float gs = dsp::lerp(gain_from, gain, static_cast<float>(s + 1) / static_cast<float>(n));
    l[s] *= gs * std::min(1.0f, pl); r[s] *= gs * std::min(1.0f, pr);
    if (!dsp::finite(l[s]) || !dsp::finite(r[s])) { l[s] = r[s] = 0; }
    tr.mono[static_cast<size_t>(s)] = (l[s] + r[s]) * 0.5f;
    peak = std::max(peak, std::fabs(tr.mono[static_cast<size_t>(s)]));
  }
  tr.meter = std::max(peak, tr.meter * 0.9f);
}

void Engine::render(float* out_l, float* out_r, const float* in_l, const float* in_r, int n) {
  std::unique_lock<std::mutex> g(m_, std::try_to_lock);
#if defined(__linux__)
  // The screen is in the middle of something, usually for a few microseconds. The sound card has two periods
  // (5.8 ms) in hand, so there's time to wait for it.
  if (!g.owns_lock()) {
    timespec until{};
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_nsec += 3000000;
    if (until.tv_nsec >= 1000000000) { until.tv_nsec -= 1000000000; ++until.tv_sec; }
    if (pthread_mutex_timedlock(m_.native_handle(), &until) == 0) g = std::unique_lock<std::mutex>(m_, std::adopt_lock);
  }
#endif
  if (!g.owns_lock()) {  // still going: one silent period rather than a half-built lane, down from the last sample so it isn't a click
    for (int k = 0; k < n; ++k) {
      const float x = std::max(0.0f, 1.0f - static_cast<float>(k + 1) / 48.0f);
      out_l[k] = end_l_ * x; out_r[k] = end_r_ * x;
    }
    end_l_ = end_r_ = 0;
    back_in_ = true;
    late_.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  auto t_start = std::chrono::steady_clock::now();  // the work, not the wait
  n = std::min(n, kBlock);
  const double beats = static_cast<double>(n) / (60.0 / static_cast<double>(bpm_) * static_cast<double>(kSr)) * (playing_ ? trim_ : 1.0);
  // INPUT CONFIG: gain and which channels, then RECALL keeps the last 25 s of it
  std::array<float, kBlock> inl{}, inr{};
  if (in_l && in_r) {
    const float gin = params::db_to_gain(input_gain_db);
    for (int s = 0; s < n; ++s) {
      float a = in_l[s] * gin, b = in_r[s] * gin;
      if (input_mode == 1) b = a;
      else if (input_mode == 2) a = b;
      else if (input_mode == 3) a = b = (a + b) * 0.5f;
      inl[static_cast<size_t>(s)] = a; inr[static_cast<size_t>(s)] = b;
      recall_l_[recall_w_] = a; recall_r_[recall_w_] = b;
      if (++recall_w_ == recall_l_.size()) { recall_w_ = 0; recall_full_ = true; }
    }
    in_l = inl.data(); in_r = inr.data();
  }
  // COUNT-IN: the metronome counts, nothing else moves; then the song starts at beat 0
  const double click_from = preroll_ > 0 ? -preroll_ : beat_;
  const bool counting = playing_ && preroll_ > 0;
  if (counting) {
    preroll_ -= beats;
    if (preroll_ <= 0) { preroll_ = 0; sync_start(0xFA); }
  }
  if (temp_fading_) {  // TEMP off with a fade: on the beat clock, playing or not
    temp_t_ += static_cast<float>(beats) / kTempFades[std::clamp(temp_fade, 1, kTempFadeCount - 1)];
    apply_scene(temp_from_, &temp_, std::min(1.0f, temp_t_));
    if (temp_t_ >= 1.0f) { temp_fading_ = false; temp_ = Scene{}; }
  }
  // A scene changes before the steps that land on its first beat are played, so they're its own.
  if (playing_ && cued_scene_ >= 0 && !(song_on && !song.empty())) {  // launch quantize: a bar, a beat, or at once
    double q = launch_quantize == 0 ? 4.0 : 1.0;
    if (launch_quantize == 2 || std::floor((beat_ + beats) / q) > std::floor(beat_ / q) || beat_ == 0) {
      const int to = cued_scene_;
      cued_scene_ = -1;
      change_scene(to, beat_ + beats);
    }
  }
  if (song_on && !song.empty() && playing_ && !counting && song_left_ > 0 && beat_ > 0 && std::floor((beat_ + beats) / 4) > std::floor(beat_ / 4)) song_bar(beat_ + beats);
  if (playing_ && !counting) run_leans(beat_);
  {  // one clock for pending notes and the arp: the song's while playing, a free one when stopped
    const double from = playing_ && !counting ? beat_ : free_;
    run_pending(from, from + beats);
    if (playing_ && !counting) run_sequencer(beat_, beat_ + beats);
    if (playing_ && !counting && midi.clock_out == kSyncMtc) {  // MTC: four quarter frames a frame, eight to a whole time
      const double to = mtc_s_ + static_cast<double>(n) / static_cast<double>(kSr);
      for (auto k = static_cast<int64_t>(std::ceil(mtc_s_ * kMtcFps * 4)); static_cast<double>(k) < to * kMtcFps * 4; ++k) {
        const int64_t f = (k - k % 8) / 4, s = f / kMtcFps;  // the time when this group of eight began
        const int piece = static_cast<int>(k % 8);
        const auto part = static_cast<int>(piece < 2 ? f % kMtcFps : piece < 4 ? s % 60 : piece < 6 ? s / 60 % 60 : (s / 3600 % 24) | 0x60);
        emit_raw(0xF1, static_cast<uint8_t>(piece << 4 | (piece & 1 ? part >> 4 : part & 15)), 0, 2);
      }
      mtc_s_ = to;
    }
    if (playing_ && !counting && midi.clock_out == kSyncClock)  // MIDI clock: 24 per beat, the first one on beat 0
      for (auto k = static_cast<int64_t>(std::ceil(beat_ * 24)); static_cast<double>(k) < (beat_ + beats) * 24; ++k) emit_raw(0xF8);
    run_arps(from, from + beats);
    free_ += beats;
  }
  apply_modulation(n);

  std::array<float, kBlock> ml{}, mr{};
  Turn u;
  u.c.frames = n; u.c.bpm = bpm_; u.c.playing = playing_; u.c.beat = beat_;
  u.in_l = in_l; u.in_r = in_r; u.beats = beats; u.n = n; u.counting = counting;
  u.c.in_l = in_l ? in_l : zeros_.data();
  u.c.in_r = in_r ? in_r : zeros_.data();
  for (const auto& tk : tracks_) u.any_solo |= tk.mix.solo;
  if (cores_) {  // the same sound to the sample as one after another (test_cores), only sooner
    if (!pinned_) { pin(true); pinned_ = true; }
    u.shared = true;
    for (size_t t = 0; t < kTracks; ++t) { was_[t].mono = tracks_[t].mono; was_[t].tap_l = tracks_[t].tap_l; was_[t].tap_r = tracks_[t].tap_r; }
    u.c.cores = cores_.get();
    u.c.wait_for = [](const void* p, int t) { static_cast<const Cores*>(p)->wait_for(t); };
    std::pair<Engine*, const Turn*> with{this, &u};
    cores_->run([](void* p, int t) { auto& w = *static_cast<std::pair<Engine*, const Turn*>*>(p); w.first->render_track(t, *w.second); }, &with);
  } else {
    if (pinned_) { pin(false); pinned_ = false; }
    for (int t = 0; t < kTracks; ++t) render_track(t, u);
  }
  for (const auto& tr : tracks_)
    for (size_t s = 0; s < static_cast<size_t>(n); ++s) { ml[s] += tr.out_l[s]; mr[s] += tr.out_r[s]; }
  // ROUTE: sends arrive in the other lanes next period
  for (auto& tr : tracks_) { tr.route_l.fill(0); tr.route_r.fill(0); }
  for (int a = 0; a < kTracks; ++a)
    for (int b = 0; b < kTracks; ++b) {
      if (a == b) continue;
      auto& from = tracks_[static_cast<size_t>(a)];
      float to = from.mix.send[static_cast<size_t>(b)];
      if (b == (a + 1) % kTracks) to *= let_in(from.lean[kLeanSend], from.lean_now * from.mods[kLeanMod].depth);
      to = std::clamp(to + from.mix_mod[static_cast<size_t>(kMixSend + b)], 0.0f, 1.0f);
      const float was = from.send_was[static_cast<size_t>(b)];
      from.send_was[static_cast<size_t>(b)] = to;
      if (was <= 0 && to <= 0) continue;
      for (int s = 0; s < n; ++s) {
        const float amt = dsp::lerp(was, to, static_cast<float>(s + 1) / static_cast<float>(n));
        tracks_[static_cast<size_t>(b)].route_l[static_cast<size_t>(s)] += tracks_[static_cast<size_t>(a)].out_l[static_cast<size_t>(s)] * amt;
        tracks_[static_cast<size_t>(b)].route_r[static_cast<size_t>(s)] += tracks_[static_cast<size_t>(a)].out_r[static_cast<size_t>(s)] * amt;
      }
    }
  // main: OTT, EQ, bass, width and warmth, bus compressor (MIX, MAIN), level, MAIN VOLUME, a soft limiter
  const bool stemming = make_stems || (main_rec_ && std::any_of(stems.begin(), stems.end(), [](const auto& s) { return s != nullptr; }));
  dsp::MixTrace* tr_mix = stemming && stems_mixed ? &trace_ : nullptr;
  ott_.aim(main_tone);
  ott_.run(ml.data(), mr.data(), n, tr_mix);
  main_eq_.aim(main_tone);
  main_eq_.run(ml.data(), mr.data(), n, tr_mix);
  const float mg = params::db_to_gain(main_db) * main_volume * main_volume;
  limit_now_ += (main_limit - limit_now_) * 0.1f;
  const float from = 0.7f * (1 - std::clamp(limit_now_, 0.0f, 1.0f));  // LIMIT: where it starts to round
  float peak = 0;
  for (int s = 0; s < n; ++s) {
    float e = main_env_.tick((ml[static_cast<size_t>(s)] + mr[static_cast<size_t>(s)]) * 0.5f);
    float g2 = e > 0.3f ? 1.0f / (1.0f + main_comp * 4.0f * (e - 0.3f)) : 1.0f;
    out_l[s] = dsp::ceiling(ml[static_cast<size_t>(s)] * g2 * mg, from);
    out_r[s] = dsp::ceiling(mr[static_cast<size_t>(s)] * g2 * mg, from);
    if (tr_mix) trace_.last[static_cast<size_t>(s)] = {dsp::MixTrace::times(out_l[s], ml[static_cast<size_t>(s)], g2 * mg), dsp::MixTrace::times(out_r[s], mr[static_cast<size_t>(s)], g2 * mg)};
    peak = std::max(peak, std::fabs(out_l[s]));
    main_scope_.add((out_l[s] + out_r[s]) * 0.5f);
  }
  main_meter_ = std::max(peak, main_meter_ * 0.9f);
  if (stemming)
    for (size_t t = 0; t < kTracks; ++t) {
      auto &a = stem_l[t], &b = stem_r[t];
      a = tracks_[t].out_l; b = tracks_[t].out_r;
      if (stems_mixed) {
        stem_ott_[t].follow(ott_, trace_, a.data(), b.data(), n);
        stem_eq_[t].follow(main_eq_, trace_, a.data(), b.data(), n);
        for (size_t s = 0; s < static_cast<size_t>(n); ++s) { a[s] *= trace_.last[s][0]; b[s] *= trace_.last[s][1]; }
      }
      float pk = 0;
      for (size_t s = 0; s < static_cast<size_t>(n); ++s) pk = std::max(pk, std::max(std::fabs(a[s]), std::fabs(b[s])));
      stem_peak[t] = std::max(stem_peak[t], pk);
      if (main_rec_ && stems[t]) stems[t]->push(a.data(), b.data(), static_cast<size_t>(n));
    }
  // FLEX BEAT: the main output, repeated, reversed, slowed, stopped or gated while held
  for (int s = 0; s < n; ++s) {
    flex_l_[flex_w_] = out_l[s]; flex_r_[flex_w_] = out_r[s];
    flex_w_ = (flex_w_ + 1) % flex_l_.size();
  }
  if (flex_ != kFlexOff) {
    const double spb = 60.0 / static_cast<double>(bpm_) * kSr;  // samples per beat
    const auto sz = static_cast<double>(flex_l_.size());
    auto at = [&](double pos) { double p = std::fmod(pos, sz); if (p < 0) p += sz; return static_cast<size_t>(p); };
    for (int s = 0; s < n; ++s) {
      float a = out_l[s], b = out_r[s];
      switch (flex_) {
        case kFlexRepeat4: case kFlexRepeat8: case kFlexRepeat16: case kFlexRepeat32: {
          const double len = spb / static_cast<double>(1 << (flex_ - kFlexRepeat4));
          const size_t i = at(flex_at_ - len + std::fmod(flex_read_, len));
          a = flex_l_[i]; b = flex_r_[i];
          flex_read_ += 1;
          break;
        }
        case kFlexReverse: { const size_t i = at(flex_at_ - flex_read_); a = flex_l_[i]; b = flex_r_[i]; flex_read_ += 1; break; }
        case kFlexHalf: { const size_t i = at(flex_at_ - spb + std::fmod(flex_read_, 2 * spb) * 0.5); a = flex_l_[i]; b = flex_r_[i]; flex_read_ += 1; break; }
        case kFlexStop: {  // tape stop: slows to a halt over a beat
          flex_speed_ = std::max(0.0, flex_speed_ - 1.0 / spb);
          const size_t i = at(flex_at_ - spb + flex_read_); a = flex_l_[i] * static_cast<float>(flex_speed_); b = flex_r_[i] * static_cast<float>(flex_speed_);
          flex_read_ += flex_speed_;
          break;
        }
        case kFlexGate: { const bool open = std::fmod(beat_ * 4 + flex_read_ / spb * 4, 1.0) < 0.5; if (!open) a = b = 0; flex_read_ += 1; break; }
        default: break;
      }
      out_l[s] = a; out_r[s] = b;
    }
  }
  // What's recorded or resampled from here has no click in it
  std::copy_n(out_l, n, main_prev_l_.data()); std::copy_n(out_r, n, main_prev_r_.data());
  if (main_rec_) {
    size_t room = rec_l_.capacity() - rec_l_.size();
    size_t k = std::min(room, static_cast<size_t>(n));
    rec_l_.insert(rec_l_.end(), out_l, out_l + k);
    rec_r_.insert(rec_r_.end(), out_r, out_r + k);
    if (k < static_cast<size_t>(n)) { main_rec_ = false; main_full_ = true; }  // full: stop rather than reallocate on the audio thread
  }
  // METRONOME: a click on each beat, higher on the bar, while playing or counting in
  if (metronome && playing_) {
    const double spb = 60.0 / static_cast<double>(bpm_) * kSr;
    for (int s = 0; s < n; ++s) {
      const double b0 = click_from + static_cast<double>(s) / spb, b1 = click_from + static_cast<double>(s + 1) / spb;
      if (std::floor(b1) > std::floor(b0) || (s == 0 && b0 == 0.0)) {
        const auto beat = static_cast<int64_t>(std::floor(b1));
        click_left_ = static_cast<int>(kSr * 0.03f);
        click_hz_ = ((beat % 4) + 4) % 4 == 0 ? 1500.0f : 1000.0f;
        click_ph_ = 0;
      }
      if (click_left_ > 0) {
        const float env = static_cast<float>(click_left_) / (kSr * 0.03f);
        const float v = std::sin(click_ph_) * env * env * metro_level * 0.6f;
        click_ph_ += dsp::kTwoPi * click_hz_ / kSr;
        out_l[s] += v; out_r[s] += v;
        --click_left_;
      }
    }
  }
  if (playing_ && !counting) beat_ += beats;
  for (auto& tr : tracks_) for (auto& d : tr.lane) d->meter = tr.meter;
  if (back_in_) { back_in_ = false; for (int k = 0; k < std::min(n, 48); ++k) { const float x = static_cast<float>(k) / 48.0f; out_l[k] *= x; out_r[k] *= x; } }
  if (n > 0) { end_l_ = out_l[n - 1]; end_r_ = out_r[n - 1]; }
  float used = std::chrono::duration<float>(std::chrono::steady_clock::now() - t_start).count();
  float period = static_cast<float>(n) / kSr;
  load_.store(load_.load() * 0.95f + 0.05f * used / period);
  const float share = used / period;
  tally.sum += static_cast<double>(share); ++tally.periods; tally.worst = std::max(tally.worst, share); tally.over += share > 1.0f;
}

void Engine::flex(int mode) {
  mode = std::clamp(mode, 0, kFlexCount - 1);
  if (mode == flex_) return;
  flex_ = mode;
  flex_at_ = static_cast<double>(flex_w_);  // where it took hold, in the main output's history
  flex_read_ = 0;
  flex_speed_ = 1;
}

bool Engine::take_recall(std::vector<float>& l, std::vector<float>& r) const {
  const size_t len = recall_full_ ? recall_l_.size() : recall_w_;
  const size_t start = recall_full_ ? recall_w_ : 0;
  size_t first = len;
  for (size_t i = 0; i < len; ++i) {  // trim the silence before the first sound
    const size_t k = (start + i) % recall_l_.size();
    if (std::fabs(recall_l_[k]) > 0.001f || std::fabs(recall_r_[k]) > 0.001f) { first = i; break; }
  }
  if (first >= len) return false;
  l.clear(); r.clear();
  l.reserve(len - first); r.reserve(len - first);
  for (size_t i = first; i < len; ++i) { const size_t k = (start + i) % recall_l_.size(); l.push_back(recall_l_[k]); r.push_back(recall_r_[k]); }
  return true;
}

/* ---------------------------------------------------------------- scenes */

void Engine::keep_scene() {
  const bool settings = !morphed_ && !temp_.stored && !temp_fading_;
  for (size_t t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[t];
    auto& sc = scenes_[static_cast<size_t>(tr.home >= 0 ? tr.home : playing_scene_)];
    if (!sc.stored) continue;
    if (sc.steps[t]) *sc.steps[t] = tr.pattern;
    sc.gen[t] = tr.gen;
    drop(sc.tape[t].audio);
    sc.tape[t].audio = tr.tape.audio; sc.tape[t].beats = tr.tape.beats; sc.tape[t].layers = tr.tape.layers;
    sc.tape[t].level = tr.tape.level; sc.tape[t].on = tr.tape.on;
    if (!settings) continue;
    if (sc.devices[t].capacity() >= tr.lane.size()) {
      while (sc.devices[t].size() > tr.lane.size()) { drop(sc.devices[t].back().sample); drop(sc.devices[t].back().bundle); sc.devices[t].pop_back(); }
      sc.devices[t].resize(tr.lane.size());
      for (size_t d = 0; d < tr.lane.size(); ++d) {
        auto& to = sc.devices[t][d];
        to.id.assign(tr.lane[d]->id());
        to.bypass = tr.bypass[d];
        tr.lane[d]->read(to.s);
        drop(to.sample);
        to.sample = tr.lane[d]->held();
        to.disk = tr.lane[d]->disk();
        drop(to.bundle);
        to.bundle = tr.lane[d]->bundle();
      }
    }
    sc.mods[t] = tr.mods;
    sc.lean[t] = tr.lean;
    sc.arp[t] = tr.arp;
    sc.mix[t] = tr.mix;
  }
}

void Engine::drop(dsp::SamplePtr& s) {
  if (s) for (auto& slot : trash_) if (!slot) { slot = std::move(s); break; }
  s.reset();
}
void Engine::drop(dsp::BundlePtr& b) {  // the same bin: held by a pointer that keeps the whole set alive
  static const dsp::Sample kNothing;
  if (b) { dsp::SamplePtr s(std::move(b), &kNothing); drop(s); }
  b.reset();
}
std::array<dsp::SamplePtr, 32> Engine::sweep() {
  std::array<dsp::SamplePtr, 32> out;
  out.swap(trash_);
  return out;
}

void Engine::store_scene(int i) {
  if (i != playing_scene_) { for (int t = 0; t < kTracks; ++t) end_take(t); keep_scene(); }
  morphed_ = false;
  auto& sc = scenes_[static_cast<size_t>(i)];
  for (size_t t = 0; t < kTracks; ++t) {
    sc.steps[t] = std::make_shared<Pattern>(tracks_[t].pattern);
    sc.gen[t] = tracks_[t].gen;
    sc.tape[t] = Tape{};
    sc.tape[t].audio = tracks_[t].tape.audio; sc.tape[t].beats = tracks_[t].tape.beats; sc.tape[t].layers = tracks_[t].tape.layers;
    sc.tape[t].level = tracks_[t].tape.level; sc.tape[t].on = tracks_[t].tape.on;
    sc.devices[t].reserve(static_cast<size_t>(params::kLaneMax) + 1);
  }
  sc.stored = true;
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    sc.devices[static_cast<size_t>(t)].clear();
    for (size_t k = 0; k < tr.lane.size(); ++k) {
      auto& d = *tr.lane[k];
      SceneDevice sd;
      sd.id = d.id(); sd.bypass = tr.bypass[k];
      d.read(sd.s);
      sd.sample = d.held(); sd.disk = d.disk(); sd.bundle = d.bundle();
      sc.devices[static_cast<size_t>(t)].push_back(std::move(sd));
    }
    sc.mods[static_cast<size_t>(t)] = tr.mods;
    sc.lean[static_cast<size_t>(t)] = tr.lean;
    sc.arp[static_cast<size_t>(t)] = tr.arp;
    sc.mix[static_cast<size_t>(t)] = tr.mix;
    tr.home = -1;
  }
  playing_scene_ = i;
}

/* ---------------------------------------------------------------- a scene's sounds */

// The engine and effects a scene wants on a track. Everything it needs is already made (stock),
// so on the audio thread this moves pointers and copies settings. A device both scenes use stays
// where it is and keeps sounding: only its settings change.
void Engine::set_lane(Track& tr, const std::vector<SceneDevice>& want) {
  if (want.empty()) return;
  bool same = want.size() == tr.lane.size();
  for (size_t i = 0; same && i < want.size(); ++i) same = want[i].id == tr.lane[i]->id();
  if (!same) {
    const size_t before = tr.spare.size();
    std::array<dsp::Device*, 16> leaving{};  // in chain order, the ones that were switched on
    size_t n_leaving = 0;
    for (size_t i = tr.second() ? 2 : 1; i < tr.lane.size(); ++i) if (!tr.bypass[i] && n_leaving < leaving.size()) leaving[n_leaving++] = tr.lane[i].get();
    for (auto& d : tr.lane) tr.spare.push_back({std::move(d), true});
    tr.lane.clear(); tr.bypass.clear();
    for (const auto& w : want) {
      std::unique_ptr<dsp::Device> d;
      for (size_t i = tr.spare.size(); i-- > 0 && !d;)
        if (tr.spare[i].d && tr.spare[i].d->id() == w.id) d = std::move(tr.spare[i].d);
      if (d) end_tail(tr, d.get());
      if (!d) { d = dsp::make_device(w.id); ++made_late; }
      tr.lane.push_back(std::move(d));
      tr.bypass.push_back(w.bypass);
    }
    for (size_t i = before; i < tr.spare.size(); ++i) if (tr.spare[i].d) tr.spare[i].d->kill();
    for (size_t k = 0; k < n_leaving; ++k)
      for (const auto& s : tr.spare) if (s.d.get() == leaving[k]) ring_out(tr, leaving[k]);
    for (size_t i = 0; i < tr.spare.size();) { if (tr.spare[i].d) { ++i; continue; } if (i + 1 < tr.spare.size()) tr.spare[i] = std::move(tr.spare.back()); tr.spare.pop_back(); }
    for (auto& j : tr.joining) j.on = false;
    tr.join_gain = 0; tr.first_gain = 1;
    tr.joined = true;
  }
  for (size_t i = 0; i < want.size(); ++i) {
    auto& d = *tr.lane[i];
    d.write(want[i].s);
    tr.bypass[i] = want[i].bypass;
    if (d.slots() && d.bundle() != want[i].bundle) { d.kill(); d.set_bundle(want[i].bundle); tr.joined = true; }
    if (!d.uses_sample() || d.unsettled()) continue;
    if (want[i].disk) { if (d.disk() != want[i].disk) { d.set_disk(want[i].disk); tr.joined = true; } }
    else if (d.disk() || d.held() != want[i].sample) { d.kill(); d.set_sample(want[i].sample); tr.joined = true; }
  }
}

// Effects that go on sounding after the music stops. The rest would only add their own noise.
static bool rings(std::string_view id) {
  for (const char* x : {"echo", "resonator", "delay", "tapedly", "room", "plate", "reverb", "ambient", "comb"}) if (id == x) return true;
  if (const auto* m = modules::Library::get().find(id)) return !m->synth && (m->delays > 0 || m->halls > 0);
  return false;
}
void Engine::ring_out(Track& tr, dsp::Device* d) {
  if (!rings(d->id())) return;
  int cost = project_cost() + d->spec().cost;
  for (const auto& t : tracks_) for (const auto& x : t.tails) if (x.d) cost += x.d->spec().cost;
  if (cost > params::kBudget + 10) return;  // no room to spare: it stops with its scene
  for (auto& x : tr.tails) if (!x.d) { x = {d, 0}; tr.tail_quiet = 0; return; }
}
void Engine::end_tail(Track& tr, const dsp::Device* d) {
  size_t k = 0;
  for (auto& x : tr.tails) if (x.d && x.d != d) { const auto keep = x; x = {}; tr.tails[k++] = keep; } else x = {};
}
// Nothing goes in; what's in there comes out, through the ones after it, until it's gone. Eight seconds at most.
void Engine::run_tails(Track& tr, float* l, float* r, int n, const dsp::Ctx& c) {
  constexpr int kMost = static_cast<int>(kSr) * 8, kFade = static_cast<int>(kSr) * 2;
  std::array<float, kBlock> a{}, b{};
  float peak = 0;
  for (auto& x : tr.tails) {
    if (!x.d) break;
    x.d->mod.fill(0);
    x.d->process(a.data(), b.data(), n, c);
    const float g = std::clamp(static_cast<float>(kMost - x.age) / static_cast<float>(kFade), 0.0f, 1.0f);
    for (int s = 0; s < n; ++s) { a[static_cast<size_t>(s)] *= g; b[static_cast<size_t>(s)] *= g; }
    x.age += n;
  }
  for (int s = 0; s < n; ++s) {
    const float x = a[static_cast<size_t>(s)], y = b[static_cast<size_t>(s)];
    if (dsp::finite(x) && dsp::finite(y)) { l[s] += x; r[s] += y; peak = std::max(peak, std::max(std::fabs(x), std::fabs(y))); }
  }
  tr.tail_quiet = peak < 1e-4f ? tr.tail_quiet + n : 0;
  bool done = tr.tail_quiet > static_cast<int>(kSr);  // a second of nothing: longer than any gap between echoes that matters
  for (const auto& x : tr.tails) if (x.d && x.age >= kMost) done = true;
  if (done) tr.tails.fill({});
}

void Engine::stock() {
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = track(t);
    // counted, because a track can have the same engine twice
    auto in_lane = [&](std::string_view id) { int n = 0; for (const auto& d : tr.lane) n += d->id() == id; return n; };
    std::vector<std::string_view> need;
    for (const auto& sc : scenes_) {
      if (!sc.stored) continue;
      const auto& ds = sc.devices[static_cast<size_t>(t)];
      for (const auto& d : ds) {
        const auto wants = std::count_if(ds.begin(), ds.end(), [&](const SceneDevice& x) { return x.id == d.id; });
        while (std::count(need.begin(), need.end(), std::string_view(d.id)) + in_lane(d.id) < wants) need.push_back(d.id);
      }
    }
    std::vector<Spare> keep;
    std::vector<Spare> ringing;  // still sounding: kept until it's finished, whether or not a scene wants it
    for (auto& s : tr.spare) for (const auto& x : tr.tails) if (s.d && s.d.get() == x.d) { ringing.push_back(std::move(s)); break; }
    std::erase_if(tr.spare, [](const Spare& s) { return !s.d; });
    for (auto& s : ringing) { auto it = std::find(need.begin(), need.end(), s.d->id()); if (it != need.end()) need.erase(it); }
    for (auto& s : tr.spare) {
      auto it = std::find(need.begin(), need.end(), s.d->id());
      if (it == need.end()) continue;
      need.erase(it);
      keep.push_back(std::move(s));
    }
    for (const auto id : need) if (auto d = dsp::make_device(id)) keep.push_back({std::move(d), false});
    tr.spare.clear();
    for (auto& s : ringing) keep.push_back(std::move(s));
    for (auto& s : keep) tr.spare.push_back(std::move(s));  // into the space it has: the audio thread must never grow it
  }
}

int Engine::everywhere(int t, std::vector<SceneSound>* before, int* over) {
  auto& tr = track(t);
  const auto k = static_cast<size_t>(t);
  int n = 0;
  if (over) *over = 0;
  settle_all();
  for (int i = 0; i < kScenes; ++i) {
    auto& sc = scenes_[static_cast<size_t>(i)];
    if (!sc.stored || i == playing_scene_) continue;
    int cost = lane_cost(t);
    for (size_t o = 0; o < kTracks; ++o)
      if (o != k) for (const auto& d : sc.devices[o]) if (const auto* sp = params::find(d.id); sp && !d.bypass) cost += sp->cost;
    if (cost > params::kBudget) { if (over) ++*over; continue; }
    if (before) before->push_back({i, t, sc.devices[k], sc.mods[k], sc.lean[k], sc.arp[k], sc.steps[k] ? std::make_shared<Pattern>(*sc.steps[k]) : nullptr});
    // locks hold on to a place in the chain: follow each device to its new one
    if (sc.steps[k])
      for (auto& ls : sc.steps[k]->locks)
        for (auto& l : ls) {
          if (l.pos < 0 || l.pos == kGenPos) continue;
          int to = -1;
          if (l.pos < static_cast<int>(sc.devices[k].size()))
            for (size_t d = 0; d < tr.lane.size(); ++d) if (tr.lane[d]->id() == sc.devices[k][static_cast<size_t>(l.pos)].id && (l.pos == 0) == (d == 0)) to = static_cast<int>(d);
          if (to < 0) l = Lock{}; else l.pos = to;
        }
    sc.devices[k].clear();
    for (size_t d = 0; d < tr.lane.size(); ++d) {
      SceneDevice sd;
      sd.id = tr.lane[d]->id(); sd.bypass = tr.bypass[d];
      tr.lane[d]->read(sd.s);
      sd.sample = tr.lane[d]->held(); sd.disk = tr.lane[d]->disk(); sd.bundle = tr.lane[d]->bundle();
      sc.devices[k].push_back(std::move(sd));
    }
    sc.mods[k] = tr.mods;
    sc.lean[k] = tr.lean;
    sc.arp[k] = tr.arp;
    ++n;
  }
  stock();
  return n;
}

void Engine::put_back(const std::vector<SceneSound>& was) {
  for (const auto& w : was) {
    auto& sc = scenes_[static_cast<size_t>(w.scene)];
    const auto k = static_cast<size_t>(w.track);
    if (!sc.stored || w.scene == playing_scene_) continue;  // I'm in it now: it has moved on
    sc.devices[k].assign(w.devices.begin(), w.devices.end());
    sc.mods[k] = w.mods; sc.lean[k] = w.lean; sc.arp[k] = w.arp;
    if (w.steps && sc.steps[k]) *sc.steps[k] = *w.steps;
  }
  stock();
}

SceneSound Engine::sound_of(int t) {
  auto& tr = track(t);
  SceneSound s;
  s.scene = playing_scene_; s.track = t;
  for (size_t d = 0; d < tr.lane.size(); ++d) {
    SceneDevice sd;
    sd.id = tr.lane[d]->id(); sd.bypass = tr.bypass[d];
    tr.lane[d]->read(sd.s);
    sd.sample = tr.lane[d]->held(); sd.disk = tr.lane[d]->disk(); sd.bundle = tr.lane[d]->bundle();
    s.devices.push_back(std::move(sd));
  }
  s.mods = tr.mods; s.lean = tr.lean;
  return s;
}
void Engine::restore(const SceneSound& s) {
  auto& tr = track(s.track);
  release_locks(s.track);
  set_lane(tr, s.devices);
  tr.mods = s.mods; tr.lean = s.lean;
  tr.lean_put.fill(0); tr.lean_added.fill(false);
  stock();
}

bool Engine::set_lean(int t, int to, float amount) {
  auto& tr = track(t);
  if (to < 0 || to >= kLeanTargets) return false;
  amount = std::clamp(amount, -1.0f, 1.0f);
  if (std::fabs(amount) < 0.03f) amount = 0;
  auto& put = tr.lean_put[static_cast<size_t>(to)];
  if (to == kLeanSend) {
    auto& send = tr.mix.send[static_cast<size_t>((t + 1) % kTracks)];
    if (amount != 0 && send <= 0.02f) send = put = 0.7f;
    if (amount == 0 && put > 0) { if (std::fabs(send - put) < 0.01f) send = 0; put = 0; }
  }
  const char* id = to == kLeanEcho || to == kLeanReverb ? "echo" : to == kLeanDrive ? "drive" : to == kLeanGrains ? "grains" : "";
  const char* label = to == kLeanEcho ? "DELAY" : to == kLeanReverb ? "REVERB" : "WET";
  if (*id && amount != 0) {  // an effect that isn't in the chain joins the end of it, off, and is switched on below
    bool there = false;
    for (const auto& d : tr.lane) there |= d->id() == id;
    if (!there) {
      if (!add(t, id)) return false;
      tr.bypass.back() = true;
      tr.lean_added[static_cast<size_t>(to)] = true;
    }
  }
  for (size_t p = 1; p < tr.lane.size() && *id; ++p) {
    auto& d = *tr.lane[p];
    if (d.id() != id) continue;
    const bool echo = to == kLeanEcho || to == kLeanReverb;
    const int k = params::param_index(d.spec(), label), other = echo ? params::param_index(d.spec(), to == kLeanEcho ? "REVERB" : "DELAY") : -1;
    if (amount != 0) {
      if (tr.bypass[p]) {
        if (!can_afford(d.spec().cost)) return false;
        tr.bypass[p] = false;
        if (echo) { d.set(k, 0); d.set(other, 0); }  // only the one I asked for
        put = std::max(put, d.get(k));               // there already, but it was off: goes off again
      }
      if (d.get(k) < 0.05f) { put = to == kLeanDrive ? 1.0f : 0.6f; d.set(k, put); }
    } else if (put > 0) {  // it was only there for this
      if (echo && std::fabs(d.get(k) - put) < 0.01f) d.set(k, 0);
      if (!echo || (d.get(k) < 0.01f && d.get(other) < 0.01f)) tr.bypass[p] = true;
      put = 0;
      auto& added = tr.lean_added;
      const bool came = added[static_cast<size_t>(to)] || (echo && (added[kLeanEcho] || added[kLeanReverb]));
      if (tr.bypass[p] && came) { added[static_cast<size_t>(to)] = false; if (echo) added[kLeanEcho] = added[kLeanReverb] = false; remove(t, static_cast<int>(p)); break; }
    }
  }
  tr.lean[static_cast<size_t>(to)] = amount;
  return true;
}

dsp::SampleSource* Engine::to_settle() {
  for (auto& tr : tracks_) {
    for (auto& d : tr.lane) if (auto* s = dynamic_cast<dsp::SampleSource*>(d.get()); s && s->can_settle()) return s;
    for (auto& d : tr.spare) if (auto* s = dynamic_cast<dsp::SampleSource*>(d.d.get()); s && s->can_settle()) return s;
  }
  return nullptr;
}
void Engine::settle_all() { while (auto* s = to_settle()) s->settle(s->sample()); }

static bool ringing(const Track& tr, const dsp::Device* d) {
  for (const auto& x : tr.tails) if (x.d == d) return true;
  return false;
}
bool Engine::stale_spare(int* t, std::string* id) const {
  for (int k = 0; k < kTracks; ++k)
    for (const auto& s : track(k).spare) if (s.stale && !s.d->unsettled() && !ringing(track(k), s.d.get())) { *t = k; *id = s.d->id(); return true; }
  return false;
}
std::unique_ptr<dsp::Device> Engine::freshen(int t, std::unique_ptr<dsp::Device> d) {
  for (auto& s : track(t).spare) if (s.stale && s.d->id() == d->id() && !ringing(track(t), s.d.get())) { std::swap(s.d, d); s.stale = false; break; }
  return d;  // the old one, or the new one if it's been called for since: freed without the lock
}

void Engine::apply_scene(const Scene& a, const Scene* b, float t) {
  for (int tr_i = 0; tr_i < kTracks; ++tr_i) {
    auto& tr = tracks_[static_cast<size_t>(tr_i)];
    if (tr.home != -1) continue;
    for (auto& d : tr.lane) {
      const dsp::Settings* va = nullptr;
      const dsp::Settings* vb = nullptr;
      auto find = [&](const std::vector<SceneDevice>& ds) -> const dsp::Settings* {
        const bool first = d.get() == tr.source(), engine = d->spec().kind == params::DeviceKind::Source;
        for (size_t i = 0; i < ds.size(); ++i) if (ds[i].id == d->id() && (!engine || (i == 0) == first)) return &ds[i].s;
        return nullptr;
      };
      va = find(a.devices[static_cast<size_t>(tr_i)]);
      if (b) vb = find(b->devices[static_cast<size_t>(tr_i)]);
      if (va) d->write(*va, vb, t);
    }
    Mix m = a.mix[static_cast<size_t>(tr_i)];
    if (b) {
      const Mix& mb = b->mix[static_cast<size_t>(tr_i)];
      m.level_db = dsp::lerp(m.level_db, mb.level_db, t);
      m.filter = dsp::lerp(m.filter, mb.filter, t);
      m.pan = dsp::lerp(m.pan, mb.pan, t);
    }
    tr.mix.level_db = m.level_db; tr.mix.filter = m.filter; tr.mix.pan = m.pan; tr.mix.send = m.send;
  }
}

void Engine::recall_scene(int i) { change_scene(i, beat_); }

void Engine::song_scene(int i, double at) {
  if (i == playing_scene_) keep_scene();
  change_scene(i, at);
}

// Only what change_scene would put back: knobs and the mix. Steps and engines stay as they are.
bool Engine::scene_changed() {
  const auto& sc = scenes_[static_cast<size_t>(playing_scene_)];
  if (!sc.stored || morphed_ || temp_.stored || temp_fading_) return false;
  auto off = [](float a, float b) { return std::fabs(a - b) > 1e-4f; };
  dsp::Settings now;
  for (size_t t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[t];
    if (tr.home != -1) continue;
    const Mix &a = tr.mix, &b = sc.mix[t];
    if (off(a.level_db, b.level_db) || off(a.filter, b.filter) || off(a.pan, b.pan) || a.mute != b.mute) return true;
    for (size_t k = 0; k < a.send.size(); ++k) if (off(a.send[k], b.send[k])) return true;
    for (auto& d : tr.lane) {
      const bool first = d.get() == tr.source(), engine = d->spec().kind == params::DeviceKind::Source;
      const auto& ds = sc.devices[t];
      for (size_t i = 0; i < ds.size(); ++i) {
        if (ds[i].id != d->id() || (engine && (i == 0) != first)) continue;
        now = dsp::Settings{};
        d->read(now);
        const auto& was = ds[i].s;
        for (int k = 0; k < d->count(); ++k) if (!d->per_drum(k) && off(now.v[static_cast<size_t>(k)], was.v[static_cast<size_t>(k)])) return true;
        auto differ = [&](const auto& x, const auto& y) { for (size_t k = 0; k < x.size(); ++k) if (off(x[k], y[k])) return true; return false; };
        if (differ(now.touch, was.touch) || differ(now.into, was.into) || differ(now.drums, was.drums) || differ(now.join, was.join)) return true;
        break;
      }
    }
  }
  return false;
}

// at: the beat it happens on. Going to another scene starts it from the top of that bar.
void Engine::change_scene(int i, double at) {
  capture_forget();  // what I played belongs to the scene I played it on
  const auto& sc = scenes_[static_cast<size_t>(i)];
  if (!sc.stored) return;
  const bool move = i != playing_scene_;
  const double was_top = top_;
  if (move) {
    for (int t = 0; t < kTracks; ++t) end_take(t);
    keep_scene();
    top_ = playing_ ? std::floor((at + 1e-9) / 4.0) * 4.0 : 0.0;
    for (auto& tr : tracks_) {
      const bool busy = tr.source() && (tr.source()->recording() || tr.source()->unsettled());
      if (!busy) tr.home = -1;
      else if (tr.home < 0) tr.home = playing_scene_;
      else if (tr.home == i) tr.home = -2;  // back where it belongs, with nothing to change
    }
  }
  morphed_ = false;
  if (move)
    for (int t = 0; t < kTracks; ++t) if (track(t).home == -1) { release_locks(t); set_lane(track(t), sc.devices[static_cast<size_t>(t)]); }
  apply_scene(sc, nullptr, 0);
  for (size_t t = 0; t < kTracks; ++t) if (tracks_[t].home == -1) tracks_[t].mix.mute = sc.mix[t].mute;
  if (move)
    for (int t = 0; t < kTracks; ++t) {
      auto& tr = track(t);
      const auto k = static_cast<size_t>(t);
      tr.from = top_;
      tr.skip.fill(-1);
      rec_k_[k] = -1;
      if (tr.home != -1) { if (tr.home == -2) tr.home = -1; continue; }
      for (auto& q : tr.leaning) q.on = false;
      for (size_t m = 0; m < kMods; ++m) {  // what it does, not where it had got to
        auto& now = tr.mods[m];
        const auto run = now;
        now = sc.mods[k][m];
        now.seq_pos = run.seq_pos; now.phase = run.phase; now.out = run.out; now.held = run.held; now.env = run.env; now.gate = run.gate;
      }
      tr.lean = sc.lean[k];
      tr.lean_put.fill(0); tr.lean_added.fill(false);
      const bool arp_was = tr.arp.on;
      static_cast<ArpSettings&>(tr.arp) = sc.arp[k];
      if (arp_was && !tr.arp.on) tr.arp.clear();
      tr.heard.forget();
      for (const auto& p : tr.pending_off) { src_off(tr, p.note); emit(t, p.note, 0, false, false); }
      tr.pending_off.clear(); tr.pending_on.clear();
      release_locks(t);
      if (sc.steps[k]) tr.pattern = *sc.steps[k];
      tr.gen = sc.gen[k];
      if (tr.tape.audio != sc.tape[k].audio) {
        drop(tr.tape.audio); drop(tr.tape.was);
        tr.tape.audio = sc.tape[k].audio;
        tr.tape.fade = 0; tr.tape_gain = 0;  // comes up over a few milliseconds
        tr.lift.engine.clear();
      }
      else if (tr.tape.beats > 0 && std::fabs(std::remainder(top_ - was_top, tr.tape.beats)) > 1e-6) tr.tape_gain = 0;  // from its beginning, not from wherever it was
      tr.tape.beats = sc.tape[k].beats; tr.tape.layers = sc.tape[k].layers; tr.tape.level = sc.tape[k].level; tr.tape.on = sc.tape[k].on;
    }
  playing_scene_ = i;
}

/* ---------------------------------------------------------------- SONG */

void Engine::song_start() {
  song_pos_ = std::clamp(song_begin, 0, std::max(0, static_cast<int>(song.size()) - 1));
  if (!song_loop) song_begin = 0;  // the next PLAY is from the top again
  song_jump_ = -1;
  song_left_ = song.empty() ? 0 : song[static_cast<size_t>(song_pos_)].bars;
  cued_scene_ = -1;
  if (!song.empty()) song_scene(song[static_cast<size_t>(song_pos_)].scene, beat_);
}
void Engine::song_bar(double at) {  // a bar has gone by
  if (--song_left_ > 0 && song_jump_ < 0) return;
  if (song_jump_ >= 0 && song_jump_ < static_cast<int>(song.size())) song_pos_ = song_jump_;
  else if (!song_loop) ++song_pos_;
  song_jump_ = -1;
  if (song_pos_ >= static_cast<int>(song.size())) { song_pos_ = 0; stop(); return; }  // the end
  song_left_ = song[static_cast<size_t>(song_pos_)].bars;
  song_scene(song[static_cast<size_t>(song_pos_)].scene, at);
  top_ = std::floor((at + 1e-9) / 4.0) * 4.0;
  for (auto& tr : tracks_) if (tr.from < top_) { tr.from = top_; tr.lock_k = -1; tr.heard.forget(); }  // the same scene twice still starts again
}
void Engine::song_jump(int part) {
  if (part < 0 || part >= static_cast<int>(song.size())) return;
  if (!playing_) { song_on = true; song_begin = part; return; }
  if (!song_on) { song_on = true; song_left_ = 1; song_pos_ = part; }
  cued_scene_ = -1;
  song_jump_ = part;
}
void Engine::song_edit(int at, bool gone) {
  if (song_pos_ > at || (gone && song_pos_ == at && song_pos_ >= static_cast<int>(song.size()))) song_pos_ = std::max(0, song_pos_ + (gone ? -1 : 1));
  if (song_jump_ >= static_cast<int>(song.size())) song_jump_ = -1;
  if (song.empty()) { song_on = song_loop = false; song_left_ = 0; }
}
float Engine::song_seconds(bool left) const {
  double beats = 0;
  for (size_t i = 0; i < song.size(); ++i) if (!left || static_cast<int>(i) > song_pos_) beats += song[i].bars * 4.0;
  if (left) beats += std::max(0.0, song_left_ * 4.0 - (beat_ - std::floor(beat_ / 4) * 4));
  return static_cast<float>(beats * 60.0 / static_cast<double>(bpm_));
}
void Engine::song_at(double beat) {  // told where to be by an outside clock: the part that's playing there
  int bar = static_cast<int>(beat / 4), start = 0;
  for (size_t i = 0; i < song.size(); ++i) {
    if (bar < song[i].bars || i + 1 == song.size()) {
      song_pos_ = static_cast<int>(i);
      song_left_ = std::max(1, song[i].bars - bar);
      song_scene(song[i].scene, start * 4.0);
      top_ = start * 4.0;
      for (auto& tr : tracks_) tr.from = top_;
      return;
    }
    bar -= song[i].bars; start += song[i].bars;
  }
}

void Engine::cue_scene(int i) {
  if (!scenes_[static_cast<size_t>(i)].stored) return;
  song_on = false;  // I asked for this one, so it goes round; the song waits until I go back to it
  if (!playing_) { recall_scene(i); return; }
  cued_scene_ = i;
}

void Engine::morph(float t) {
  if (arrived_) { arrived_ = t > 0.02f; return; }
  int target = cued_scene_;
  if (target < 0) {  // no cue: morph toward the next stored scene
    for (int k = 1; k <= kScenes; ++k) {
      int c = (playing_scene_ + k) % kScenes;
      if (scenes_[static_cast<size_t>(c)].stored) { target = c; break; }
    }
  }
  if (target < 0 || target == playing_scene_ || !scenes_[static_cast<size_t>(playing_scene_)].stored) return;
  if (!morphed_) keep_scene();  // from here as it is now
  morphed_ = true;
  apply_scene(scenes_[static_cast<size_t>(playing_scene_)], &scenes_[static_cast<size_t>(target)], dsp::clampf(t, 0, 1));
  if (t >= 0.999f) { cued_scene_ = -1; recall_scene(target); arrived_ = true; }  // arrived: its engines, steps and tape too
  else if (t <= 0.001f) morphed_ = false;                        // back where it started
}

Scene Engine::capture() {  // the current state, without touching the stored scenes
  int keep = playing_scene_;
  Scene saved = scenes_[0];
  const bool m = morphed_;
  std::array<int, kTracks> home{};
  for (size_t t = 0; t < kTracks; ++t) home[t] = tracks_[t].home;
  playing_scene_ = 0;  // so storing keeps nothing over another scene
  store_scene(0);
  Scene now = scenes_[0];
  scenes_[0] = saved;
  playing_scene_ = keep; morphed_ = m;
  for (size_t t = 0; t < kTracks; ++t) tracks_[t].home = home[t];
  return now;
}

void Engine::store_temp() {
  temp_fading_ = false;  // starting TEMP again mid-fade keeps where the fade had got to
  temp_ = capture();
}

void Engine::recall_temp() {
  if (!temp_.stored) return;
  const float beats = kTempFades[std::clamp(temp_fade, 0, kTempFadeCount - 1)];
  if (beats <= 0) { apply_scene(temp_, nullptr, 0); temp_ = Scene{}; return; }
  temp_from_ = capture();  // glide from here back to the snapshot (render() advances it)
  temp_t_ = 0;
  temp_fading_ = true;
}

void Engine::start_main_record(size_t max_frames) {
  rec_l_.clear(); rec_r_.clear();
  rec_l_.reserve(max_frames); rec_r_.reserve(max_frames);
  main_full_ = false;
  main_rec_ = true;
}

void Engine::stop_main_record(std::vector<float>& l, std::vector<float>& r) {
  main_rec_ = main_full_ = false;
  l.swap(rec_l_); r.swap(rec_r_);
  rec_l_ = {}; rec_r_ = {};
}

}  // namespace magpie::engine
