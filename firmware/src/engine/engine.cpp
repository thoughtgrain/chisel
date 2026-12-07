#include "engine/engine.hpp"

#include <chrono>
#include <cmath>
#include <cstring>

#include "dsp/sources.hpp"

namespace chisel::engine {

using dsp::kBlock;
using dsp::kSr;

namespace {
bool is_core(std::string_view id) { return id == "grains" || id == "resonator" || id == "drive" || id == "echo"; }
bool is_insert(std::string_view id) { const auto* s = params::find(id); return s && s->kind == params::DeviceKind::Insert; }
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

Engine::Engine() {
  main_env_.set(10, 200);
  init_default_project();
}

void Engine::init_default_project() {
  auto init = make_init_sample();
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    tr.lane.clear(); tr.bypass.clear();
    for (const char* id : params::kDefaultLanes[t]) {
      if (!*id) continue;
      tr.lane.push_back(dsp::make_device(id));
      bool off = false;
      for (const char* b : params::kDefaultBypass[t]) if (*b && std::string_view(b) == id) off = true;
      tr.bypass.push_back(off);
    }
    if (tr.source() && tr.source()->uses_sample()) tr.source()->set_sample(init);
    for (auto& m : tr.mods) { m.depth = 0.5f; m.rate = 7; }
  }
  // A starting groove, so PLAY does something straight away.
  auto& kick = tracks_[0].pattern.rows;
  for (int s : {0, 4, 8, 12}) kick[0][static_cast<size_t>(s)].on = true;
  for (int s : {4, 12}) kick[1][static_cast<size_t>(s)].on = true;
  for (int s = 2; s < 16; s += 4) kick[4][static_cast<size_t>(s)].on = true;
  kick[5][14].on = true;
  kick[0][10].on = true; kick[0][10].vel = 0.5f;
  const int arp[16] = {0, 4, 8, 11, 0, 6, 8, 14, 0, 4, 9, 11, 0, 6, 11, 15};
  for (int s = 0; s < 16; s += 2) { auto& st = tracks_[1].pattern.rows[0][static_cast<size_t>(s)]; st.on = true; st.note = arp[s]; }
  for (int s : {0, 8}) { auto& st = tracks_[2].pattern.rows[0][static_cast<size_t>(s)]; st.on = true; st.note = 60; }
  for (int s : {0, 6, 12}) { auto& st = tracks_[3].pattern.rows[0][static_cast<size_t>(s)]; st.on = true; st.note = s == 0 ? 0 : s == 6 ? 3 : 5; }
  // Macros: the eight PERFORM pads, pressure-driven
  // 1-8: the PERFORM macros. 9-12: the P-mod pads on the top row.
  const char* macro_dev[12] = {"grains", "grains", "resonator", "drive", "echo", "echo", "grains", "resonator", "grains", "echo", "drive", "echo"};
  const char* macro_par[12] = {"WET", "PITCH", "WET", "DRIVE", "DELAY", "FEEDBACK", "SPRAY", "RESO", "SPRAY", "FEEDBACK", "CRUSH", "REVERB"};
  const float macro_amt[12] = {0.6f, 0.25f, 0.6f, 0.6f, 0.6f, 0.5f, 0.7f, 0.5f, 1.0f, 0.6f, 0.8f, 0.8f};
  for (int i = 0; i < kMacros; ++i) {
    const auto* spec = params::find(macro_dev[i]);
    macros_[static_cast<size_t>(i)].targets[0] = {macro_dev[i], params::param_index(*spec, macro_par[i]), macro_amt[i], -1};
  }
  store_scene(0);
}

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

int Engine::insert_count(int t) const {
  int n = 0;
  for (const auto& d : track(t).lane) if (is_insert(d->id())) ++n;
  return n;
}

bool Engine::has_room(int t) const {
  return static_cast<int>(track(t).lane.size()) < params::kLaneMax && insert_count(t) < params::kInsertMax;
}

bool Engine::add(int t, std::string_view id) {
  const auto* spec = params::find(id);
  if (!spec || spec->kind != params::DeviceKind::Insert || !has_room(t) || !can_afford(spec->cost)) return false;
  for (const auto& d : track(t).lane) if (d->id() == id) return false;  // one of each per lane
  track(t).lane.push_back(dsp::make_device(id));
  track(t).bypass.push_back(false);
  return true;
}

bool Engine::replace(int t, int pos, std::string_view id) {
  auto& tr = track(t);
  if (pos < 0 || pos >= static_cast<int>(tr.lane.size())) return false;
  const auto* spec = params::find(id);
  if (!spec) return false;
  auto& cur = tr.lane[static_cast<size_t>(pos)];
  bool source_slot = pos == 0;
  if (source_slot != (spec->kind == params::DeviceKind::Source)) return false;
  if (!source_slot && !(is_insert(cur->id()) && spec->kind == params::DeviceKind::Insert)) return false;
  int freed = tr.bypass[static_cast<size_t>(pos)] ? 0 : cur->spec().cost;
  if (project_cost() - freed + spec->cost > params::kBudget) return false;
  auto old_sample = cur->sample();
  cur->all_off();
  cur = dsp::make_device(id);
  if (cur->uses_sample()) cur->set_sample(old_sample ? old_sample : make_init_sample());
  tr.bypass[static_cast<size_t>(pos)] = false;
  for (auto& m : tr.mods) for (auto& tg : m.targets) if (tg.pos == pos) tg = ModTarget{};
  return true;
}

bool Engine::remove(int t, int pos) {
  auto& tr = track(t);
  if (pos <= 0 || pos >= static_cast<int>(tr.lane.size()) || !is_insert(tr.lane[static_cast<size_t>(pos)]->id())) return false;
  tr.lane.erase(tr.lane.begin() + pos);
  tr.bypass.erase(tr.bypass.begin() + pos);
  for (auto& m : tr.mods)
    for (auto& tg : m.targets) {
      if (tg.pos == pos) tg = ModTarget{};
      else if (tg.pos > pos) --tg.pos;
    }
  return true;
}

bool Engine::move(int t, int pos, int dir) {
  auto& tr = track(t);
  int to = pos + dir;
  if (pos <= 0 || to <= 0 || to >= static_cast<int>(tr.lane.size())) return false;
  std::swap(tr.lane[static_cast<size_t>(pos)], tr.lane[static_cast<size_t>(to)]);
  bool b = tr.bypass[static_cast<size_t>(pos)];
  tr.bypass[static_cast<size_t>(pos)] = tr.bypass[static_cast<size_t>(to)];
  tr.bypass[static_cast<size_t>(to)] = b;
  for (auto& m : tr.mods)  // a device keeps its modulation when it moves
    for (auto& tg : m.targets) {
      if (tg.pos == pos) tg.pos = to;
      else if (tg.pos == to) tg.pos = pos;
    }
  return true;
}

void Engine::toggle_bypass(int t, int pos) {
  auto& tr = track(t);
  if (pos <= 0 || pos >= static_cast<int>(tr.lane.size())) return;
  size_t p = static_cast<size_t>(pos);
  if (tr.bypass[p] && !can_afford(tr.lane[p]->spec().cost)) return;
  tr.bypass[p] = !tr.bypass[p];
  (void)is_core;
}

/* ---------------------------------------------------------------- notes and transport */

void Engine::note_on(int t, int note, float vel) {
  if (auto* s = track(t).source()) s->note_on(note, vel);
  for (auto& m : track(t).mods) if (m.type == Modulator::Adsr) m.gate = true;
}
void Engine::note_off(int t, int note) {
  if (auto* s = track(t).source()) s->note_off(note);
  for (auto& m : track(t).mods) if (m.type == Modulator::Adsr) m.gate = false;
}
void Engine::pressure(int t, int note, float p) { if (auto* s = track(t).source()) s->pressure(note, p); }

void Engine::play() { if (!playing_) { playing_ = true; beat_ = 0; } }
void Engine::stop() {
  if (!playing_) { for (auto& tr : tracks_) if (tr.source()) tr.source()->all_off(); }  // twice stops all audio
  playing_ = false;
  for (auto& tr : tracks_) { tr.pending_off.clear(); tr.pending_on.clear(); }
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

int Engine::step_index() const { return playing_ ? static_cast<int>(std::floor(beat_ * 4.0)) % kSteps : -1; }

void Engine::run_sequencer(double from, double to) {
  float swing = 0.5f;
  int ratchet = 1;
  if (auto* st = dynamic_cast<dsp::Strike*>(tracks_[0].source())) { swing = st->swing() / 100.0f; ratchet = st->ratchet(); }
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    auto* src = tr.source();
    if (!src) continue;
    // note-offs due in this period
    for (size_t i = 0; i < tr.pending_off.size();) {
      if (tr.pending_off[i].second < to) { src->note_off(tr.pending_off[i].first); tr.pending_off[i] = tr.pending_off.back(); tr.pending_off.pop_back(); }
      else ++i;
    }
    for (size_t i = 0; i < tr.pending_on.size();) {
      if (tr.pending_on[i].second < to) { src->note_on(tr.pending_on[i].first, 0.5f); tr.pending_on[i] = tr.pending_on.back(); tr.pending_on.pop_back(); }
      else ++i;
    }
    if (!tr.mix.playing || tr.mix.mute) continue;
    const int len = std::clamp(tr.pattern.length, 1, kSteps);
    auto* strike = dynamic_cast<dsp::Strike*>(src);
    for (auto k = static_cast<int64_t>(std::floor(from * 4.0)); static_cast<double>(k) * 0.25 < to + 0.25; ++k) {
      double t0 = static_cast<double>(k) * 0.25;
      if (k % 2 == 1) t0 += static_cast<double>(swing - 0.5f) * 0.5;  // swing delays odd 1/16s
      if (t0 < from || t0 >= to) continue;
      int step = static_cast<int>(((k % len) + len) % len);
      int rows = strike ? 8 : 1;
      for (int row = 0; row < rows; ++row) {
        const auto& s = tr.pattern.rows[static_cast<size_t>(row)][static_cast<size_t>(step)];
        bool fill = strike && strike->fill() && row >= 4 && step % 2 == 1;  // FILL: extra hats
        if (!s.on && !fill) continue;
        if (strike) {
          strike->note_on(row + (s.accent ? 8 : 0), s.on ? s.vel : 0.4f);
          for (int r = 1; r < ratchet && row >= 4; ++r)  // RATCHET repeats the hats inside the step
            tr.pending_on.push_back({row, t0 + 0.25 * r / ratchet});
        } else {
          src->note_on(s.note, s.vel + (s.accent ? 0.2f : 0.0f));
          tr.pending_off.push_back({s.note, t0 + 0.22});
          for (auto& m : tr.mods) if (m.type == Modulator::Adsr) m.gate = true;
        }
      }
    }
  }
}

/* ---------------------------------------------------------------- modulation */

void Engine::apply_modulation(int n) {
  const double spb = 60.0 / static_cast<double>(bpm_) * static_cast<double>(kSr);
  for (auto& tr : tracks_) for (auto& d : tr.lane) d->mod.fill(0.0f);
  for (auto& tr : tracks_) {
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
        case Modulator::Random:
          if (wrapped) m.held = rng_.bi();
          m.out += (m.held - m.out) * 0.2f;
          v = m.out;
          break;
        case Modulator::Follow:
          m.env = std::max(follow, m.env * 0.9f);
          v = std::min(1.0f, m.env * 2.0f) * 2 - 1;
          break;
        case Modulator::Adsr:
          m.env = m.gate ? std::min(1.0f, m.env + 0.2f) : m.env * 0.9f;
          v = m.env * 2 - 1;
          break;
      }
      if (!m.bipolar) v = v * 0.5f + 0.5f;
      m.out = v;
      for (const auto& tg : m.targets) {
        if (tg.pos < 0 || tg.pos >= static_cast<int>(tr.lane.size()) || tg.param < 0) continue;
        tr.lane[static_cast<size_t>(tg.pos)]->mod[static_cast<size_t>(tg.param)] += v * tg.amount * m.depth;
      }
    }
  }
  for (const auto& mc : macros_) {
    if (mc.value <= 0.0001f) continue;
    for (const auto& tg : mc.targets) {
      if (tg.param < 0 || tg.device.empty()) continue;
      for (int t = 0; t < kTracks; ++t) {
        if (tg.track >= 0 && tg.track != t) continue;
        for (auto& d : tracks_[static_cast<size_t>(t)].lane)
          if (d->id() == tg.device) d->mod[static_cast<size_t>(tg.param)] += mc.value * tg.amount;
      }
    }
  }
}

/* ---------------------------------------------------------------- render */

void Engine::render(float* out_l, float* out_r, const float* in_l, const float* in_r, int n) {
  auto t_start = std::chrono::steady_clock::now();
  std::unique_lock<std::mutex> g(m_, std::try_to_lock);
  if (!g.owns_lock()) {  // the UI is mid-edit: one silent period rather than a half-built lane
    std::memset(out_l, 0, sizeof(float) * static_cast<size_t>(n));
    std::memset(out_r, 0, sizeof(float) * static_cast<size_t>(n));
    return;
  }
  n = std::min(n, kBlock);
  const double beats = static_cast<double>(n) / (60.0 / static_cast<double>(bpm_) * static_cast<double>(kSr));
  if (playing_) run_sequencer(beat_, beat_ + beats);
  if (playing_ && cued_scene_ >= 0) {  // launch quantize: a bar, a beat, or at once
    double q = launch_quantize == 0 ? 4.0 : 1.0;
    if (launch_quantize == 2 || std::floor((beat_ + beats) / q) > std::floor(beat_ / q) || beat_ == 0) {
      recall_scene(cued_scene_);
      cued_scene_ = -1;
    }
  }
  apply_modulation(n);

  dsp::Ctx c;
  c.frames = n; c.bpm = bpm_; c.playing = playing_; c.beat = beat_;
  c.in_l = in_l ? in_l : zeros_.data();
  c.in_r = in_r ? in_r : zeros_.data();
  for (int t = 0; t < kTracks; ++t) c.side[t] = tracks_[static_cast<size_t>(t)].mono.data();

  std::array<float, kBlock> ml{}, mr{};
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    float* l = tr.out_l.data();
    float* r = tr.out_r.data();
    std::fill_n(l, n, 0.0f); std::fill_n(r, n, 0.0f);
    if (!tr.lane.empty()) tr.lane[0]->process(l, r, n, c);
    for (int s = 0; s < n; ++s) { l[s] += tr.route_l[static_cast<size_t>(s)]; r[s] += tr.route_r[static_cast<size_t>(s)]; }
    if (tr.mix.monitor && in_l) for (int s = 0; s < n; ++s) { l[s] += in_l[s]; r[s] += in_r[s]; }
    for (size_t i = 1; i < tr.lane.size(); ++i)
      if (!tr.bypass[i]) tr.lane[i]->process(l, r, n, c);
    // mixer: DJ filter, pan, level, mute
    float f = tr.mix.filter;
    if (std::fabs(f) > 0.02f) {
      float hz = f < 0 ? 18000.0f * std::exp2(f * 9.0f) : 20.0f * std::exp2(f * 9.0f);
      tr.dj_l.set(hz, 0.9f); tr.dj_r.set(hz, 0.9f);
      for (int s = 0; s < n; ++s) {
        tr.dj_l.tick(l[s]); tr.dj_r.tick(r[s]);
        l[s] = f < 0 ? tr.dj_l.lp : tr.dj_l.hp; r[s] = f < 0 ? tr.dj_r.lp : tr.dj_r.hp;
      }
    }
    const float gain = tr.mix.mute ? 0.0f : params::db_to_gain(tr.mix.level_db);
    const float pl = std::sqrt(0.5f * (1 - tr.mix.pan)) * 1.414f, pr = std::sqrt(0.5f * (1 + tr.mix.pan)) * 1.414f;
    float peak = 0;
    for (int s = 0; s < n; ++s) {
      l[s] *= gain * std::min(1.0f, pl); r[s] *= gain * std::min(1.0f, pr);
      if (!dsp::finite(l[s]) || !dsp::finite(r[s])) { l[s] = r[s] = 0; }
      tr.mono[static_cast<size_t>(s)] = (l[s] + r[s]) * 0.5f;
      peak = std::max(peak, std::fabs(tr.mono[static_cast<size_t>(s)]));
      ml[static_cast<size_t>(s)] += l[s]; mr[static_cast<size_t>(s)] += r[s];
    }
    tr.meter = std::max(peak, tr.meter * 0.9f);
  }
  // ROUTE: sends arrive in the other lanes next period
  for (auto& tr : tracks_) { tr.route_l.fill(0); tr.route_r.fill(0); }
  for (int a = 0; a < kTracks; ++a)
    for (int b = 0; b < kTracks; ++b) {
      float amt = tracks_[static_cast<size_t>(a)].mix.send[static_cast<size_t>(b)];
      if (a == b || amt <= 0) continue;
      for (int s = 0; s < n; ++s) {
        tracks_[static_cast<size_t>(b)].route_l[static_cast<size_t>(s)] += tracks_[static_cast<size_t>(a)].out_l[static_cast<size_t>(s)] * amt;
        tracks_[static_cast<size_t>(b)].route_r[static_cast<size_t>(s)] += tracks_[static_cast<size_t>(a)].out_r[static_cast<size_t>(s)] * amt;
      }
    }
  // main: bus compressor (Mix page 2), level, MAIN VOLUME, a soft limiter
  const float mg = params::db_to_gain(main_db) * main_volume * main_volume;
  float peak = 0;
  for (int s = 0; s < n; ++s) {
    float e = main_env_.tick((ml[static_cast<size_t>(s)] + mr[static_cast<size_t>(s)]) * 0.5f);
    float g2 = e > 0.3f ? 1.0f / (1.0f + main_comp * 4.0f * (e - 0.3f)) : 1.0f;
    out_l[s] = dsp::softclip(ml[static_cast<size_t>(s)] * g2 * mg);
    out_r[s] = dsp::softclip(mr[static_cast<size_t>(s)] * g2 * mg);
    peak = std::max(peak, std::fabs(out_l[s]));
  }
  main_meter_ = std::max(peak, main_meter_ * 0.9f);
  if (main_rec_) {
    size_t room = rec_l_.capacity() - rec_l_.size();
    size_t k = std::min(room, static_cast<size_t>(n));
    rec_l_.insert(rec_l_.end(), out_l, out_l + k);
    rec_r_.insert(rec_r_.end(), out_r, out_r + k);
    if (k < static_cast<size_t>(n)) main_rec_ = false;  // full: stop rather than reallocate on the audio thread
  }
  if (playing_) beat_ += beats;
  for (auto& tr : tracks_) for (auto& d : tr.lane) d->meter = tr.meter;
  float used = std::chrono::duration<float>(std::chrono::steady_clock::now() - t_start).count();
  float period = static_cast<float>(n) / kSr;
  load_.store(load_.load() * 0.95f + 0.05f * used / period);
}

/* ---------------------------------------------------------------- scenes */

void Engine::store_scene(int i) {
  auto& sc = scenes_[static_cast<size_t>(i)];
  sc.stored = true;
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    sc.devices[static_cast<size_t>(t)].clear();
    for (auto& d : tr.lane) {
      std::array<float, 16> v{};
      for (int k = 0; k < d->count(); ++k) v[static_cast<size_t>(k)] = d->get(k);
      sc.devices[static_cast<size_t>(t)].push_back({std::string(d->id()), v});
    }
    sc.mix[static_cast<size_t>(t)] = tr.mix;
  }
  playing_scene_ = i;
}

void Engine::apply_scene(const Scene& a, const Scene* b, float t) {
  for (int tr_i = 0; tr_i < kTracks; ++tr_i) {
    auto& tr = tracks_[static_cast<size_t>(tr_i)];
    for (auto& d : tr.lane) {
      const std::array<float, 16>* va = nullptr;
      const std::array<float, 16>* vb = nullptr;
      for (const auto& [id, v] : a.devices[static_cast<size_t>(tr_i)]) if (id == d->id()) va = &v;
      if (b) for (const auto& [id, v] : b->devices[static_cast<size_t>(tr_i)]) if (id == d->id()) vb = &v;
      if (!va) continue;
      for (int k = 0; k < d->count(); ++k) {
        auto p = d->spec().params[k];
        if (p.unit == params::Unit::Enum && k == 0 && d->id() == "strike") continue;  // VOICE selection is UI state
        float x = (*va)[static_cast<size_t>(k)];
        if (vb) x = dsp::lerp(x, (*vb)[static_cast<size_t>(k)], t);
        d->set(k, x);
      }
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

void Engine::recall_scene(int i) {
  const auto& sc = scenes_[static_cast<size_t>(i)];
  if (!sc.stored) return;
  apply_scene(sc, nullptr, 0);
  playing_scene_ = i;
}

void Engine::cue_scene(int i) {
  if (!scenes_[static_cast<size_t>(i)].stored) return;
  if (!playing_) { recall_scene(i); return; }
  cued_scene_ = i;
}

void Engine::morph(float t) {
  int target = cued_scene_;
  if (target < 0) {  // no cue: morph toward the next stored scene
    for (int k = 1; k <= kScenes; ++k) {
      int c = (playing_scene_ + k) % kScenes;
      if (scenes_[static_cast<size_t>(c)].stored) { target = c; break; }
    }
  }
  if (target < 0 || target == playing_scene_ || !scenes_[static_cast<size_t>(playing_scene_)].stored) return;
  apply_scene(scenes_[static_cast<size_t>(playing_scene_)], &scenes_[static_cast<size_t>(target)], dsp::clampf(t, 0, 1));
  if (t >= 0.999f) { playing_scene_ = target; cued_scene_ = -1; }
}

void Engine::store_temp() {
  int keep = playing_scene_;
  Scene saved = scenes_[0];
  store_scene(0);
  temp_ = scenes_[0];
  scenes_[0] = saved;
  playing_scene_ = keep;
}

void Engine::recall_temp() { if (temp_.stored) apply_scene(temp_, nullptr, 0); temp_ = Scene{}; }

void Engine::start_main_record(size_t max_frames) {
  rec_l_.clear(); rec_r_.clear();
  rec_l_.reserve(max_frames); rec_r_.reserve(max_frames);
  main_rec_ = true;
}

void Engine::stop_main_record(std::vector<float>& l, std::vector<float>& r) {
  main_rec_ = false;
  l.swap(rec_l_); r.swap(rec_r_);
  rec_l_ = {}; rec_r_ = {};
}

}  // namespace chisel::engine
