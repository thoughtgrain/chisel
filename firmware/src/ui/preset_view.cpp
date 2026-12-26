// Presets: SHIFT + B3 on SOUND (or on an engine's slot in EFFECTS).
//
//   turn     hear each one, on the pads or in the pattern that's playing
//   push     keep it (SHIFT + − goes back)        B1  back to the sound I had
//   the first line saves what's there as a new one, into MAGPIE/presets
//
// TUNING and ROOT stay as they are unless a preset says otherwise: they belong to the song.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"

namespace magpie {

namespace {
std::string caps(std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }

// "900", "PLUCK" or "1/16" as a knob position. Below 0: it isn't one of them.
float position(const params::ParamSpec& p, const std::string& v) {
  if (p.names) {
    for (int i = 0; i < p.count; ++i) if (caps(p.names[i]) == v) return p.count > 1 ? static_cast<float>(i) / static_cast<float>(p.count - 1) : 0.0f;
    return -1;
  }
  char* end = nullptr;
  const float x = std::strtof(v.c_str(), &end);
  return end == v.c_str() ? -1.0f : params::to_norm(p, x);
}
std::string written(const params::ParamSpec& p, float n) {
  if (p.names) return p.names[params::to_index(p, n)];
  char b[24];
  std::snprintf(b, sizeof b, "%.4g", static_cast<double>(params::to_real(p, n)));
  return b;
}
const dsp::Settings& as_new(std::string_view id) {
  static std::map<std::string, dsp::Settings, std::less<>> kept;
  auto it = kept.find(id);
  if (it == kept.end()) { it = kept.emplace(std::string(id), dsp::Settings{}).first; if (auto d = dsp::make_device(id)) d->read(it->second); }
  return it->second;
}
constexpr const char* kTouch[] = {"INTO", "HOLD", "TIME", "HIT", "PRESS", "TAIL"};
constexpr const char* kJoin[] = {"BY", "AFTER", "LEVEL", "FIRST"};
constexpr const char* kLean[] = {"FILTER", "ECHO", "REVERB", "DRIVE", "GRAINS", "SEND"};
constexpr const char* kSeconds[] = {"OFF", "PAD", "GLITCH", "GLASS", "DRONE", "SAMPLE"};
template <size_t N> int which(const char* const (&names)[N], const std::string& s) { for (size_t i = 0; i < N; ++i) if (s == names[i]) return static_cast<int>(i); return -1; }
}  // namespace

void App::scan_modules() {
  auto g = e_.lock();
  auto& lib = modules::Library::get();
  lib.scan(files::modules_dir());
  lib.scan_presets(files::presets_dir());
  scan_mains();
}

std::string App::try_module(const std::string& file, const std::string& text) {
  auto g = e_.lock();
  const auto en = modules::Library::get().add(file, text);
  if (!en.module && !en.preset) return std::to_string(en.problem.line) + " · " + en.problem.text;
  set_view_quietly();
  auto& tr = e_.track(t_);
  if (en.preset) { pos_ = 0; apply_preset(*en.preset, 0); return ""; }
  if (en.module->drum) {
    if (!dynamic_cast<dsp::Strike*>(tr.source()) && !e_.replace(t_, 0, "strike")) return "0 · NOT ENOUGH DSP LEFT";
    pos_ = 0;
    return put_drum(en.file) ? "" : "0 · THAT DIDN'T FIT";
  }
  const std::string id = en.module->spec.id;
  if (en.module->synth) { pos_ = 0; if (!e_.replace(t_, 0, id)) return "0 · NOT ENOUGH DSP LEFT"; }
  else {
    int at = -1;
    for (size_t i = 1; i < tr.lane.size(); ++i) if (tr.lane[i]->id() == id) at = static_cast<int>(i);
    if (at < 0 && !e_.has_room(t_)) for (size_t i = 1; i < tr.lane.size(); ++i) if (tr.lane[i]->spec().kind != params::DeviceKind::Source) at = static_cast<int>(i);  // full: in place of the last one added
    if (at >= 0 ? !e_.replace(t_, at, id) : !e_.add(t_, id)) return e_.has_room(t_) ? "0 · NOT ENOUGH DSP LEFT" : "0 · THIS TRACK HAS FOUR EFFECTS ALREADY: REMOVE ONE";
    for (size_t i = 1; i < tr.lane.size(); ++i) if (tr.lane[i]->id() == id) pos_ = static_cast<int>(i);
    view_ = View::Effects;
  }
  if (en.module->synth) view_ = View::Sound;
  say("LOADED " + std::string(en.module->spec.name));
  return "";
}

void App::set_view_quietly() {  // engine lock held: whatever was open closes
  if (preset_was_) keep_preset();
  list_ = ListState{};
  panel_ = Panel::None;
  help_ = false; mod_edit_ = false; mod_steps_ = false; fx_add_ = false;
  slot_held_ = mod_held_ = held_step_ = -1;
  for (auto& k : knob_) k = Pickup{};
}

void App::apply_preset(const modules::Preset& p, int pos) {  // engine lock held
  auto& tr = e_.track(t_);
  if (pos >= static_cast<int>(tr.lane.size())) return;
  if (tr.lane[static_cast<size_t>(pos)]->id() != p.engine) {
    if (!e_.replace(t_, pos, p.engine)) { say("NOT ENOUGH DSP"); return; }
    auto* fresh = tr.lane[static_cast<size_t>(pos)].get();
    if (const int ri = params::param_index(fresh->spec(), "ROOT"); ri >= 0 && e_.key_root >= 0) fresh->set(ri, static_cast<float>(e_.key_root) / static_cast<float>(fresh->spec().params[ri].count - 1));  // the song's key
  }
  if (tr.bypass[static_cast<size_t>(pos)]) {  // an effect that's off: hearing it means turning it on
    e_.toggle_bypass(t_, pos);
    if (tr.bypass[static_cast<size_t>(pos)]) say("NOT ENOUGH DSP");
  }
  auto* d = tr.lane[static_cast<size_t>(pos)].get();
  if (p.engine == "strike" && d->bundle()) { d->kill(); d->set_bundle(nullptr); }  // a kit is all eight drums
  dsp::Settings now, s = as_new(p.engine);
  d->read(now);
  s.join = now.join;
  const auto& spec = d->spec();
  for (const char* k : {"TUNING", "ROOT"}) if (const int i = params::param_index(spec, k); i >= 0) s.v[static_cast<size_t>(i)] = now.v[static_cast<size_t>(i)];
  const bool drums = p.engine == "strike";
  const int eq_at = params::param_index(spec, "EQ LOW");
  for (const auto& x : p.settings) {
    if (x.part >= 0 && x.part <= 8) {
      const int i = params::param_index(spec, x.label);
      if (i < 0) continue;
      const auto k = static_cast<size_t>(i);
      if (x.part > 0 && x.label == "MODEL") {
        const auto& vm = params::kStrikeVoices[x.part - 1];
        for (int m = 0; m < vm.count; ++m) if (x.value == vm.models[m]) s.drums[static_cast<size_t>(x.part - 1) * 8 + k] = vm.count > 1 ? static_cast<float>(m) / static_cast<float>(vm.count - 1) : 0;
        if (x.value.ends_with(".DRM")) {  // a drum from a file
          std::string f = x.value;
          for (char& c : f) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
          if (const auto drum = modules::Library::get().drum(f)) { d->put_slot(x.part - 1, drum); s.drums[static_cast<size_t>(x.part - 1) * 8 + k] = 1; }
        }
        continue;
      }
      const float n = position(spec.params[i], x.value);
      if (n < 0) continue;
      const bool own = drums && i >= 1 && d->per_drum(i);
      if (x.part > 0 && own) s.drums[dsp::Strike::drum_at(x.part - 1, i, eq_at)] = n;
      else if (own) { for (int v = 0; v < 8; ++v) s.drums[dsp::Strike::drum_at(v, i, eq_at)] = n; }  // for the whole kit
      else s.v[k] = n;
    } else if (x.part == 9) {
      const int i = which(kTouch, x.label);
      if (i < 0) continue;
      float v = std::strtof(x.value.c_str(), nullptr) * 0.01f;
      if (i == dsp::kInto) { const int w = which(dsp::kIntoNames, x.value); v = w < 0 ? s.touch[0] : dsp::pick_at(w, dsp::kIntoCount); }
      s.touch[static_cast<size_t>(i)] = std::clamp(v, 0.0f, 1.0f);
    }
  }
  if (auto* st = dynamic_cast<dsp::Strike*>(d)) { const int sel = st->selected(); d->write(s); st->select(sel); } else d->write(s);
  if (pos != 0) return;
  if (!p.second.empty()) {
    const int kind = which(kSeconds, p.second);
    std::string id = p.second;
    for (char& c : id) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (kind >= 0) choose_second(kind);
    else if (engine::Engine::can_join(id) && (!tr.second() || tr.second()->id() != id)) e_.set_second(t_, id);
    if (auto* two = tr.second()) {
      for (const auto& x : p.settings) {
        if (x.part == 10) { const int i = params::param_index(two->spec(), x.label); if (i >= 0) if (const float n = position(two->spec().params[i], x.value); n >= 0) two->set(i, n); }
        if (x.part == 12) {
          const int i = which(kJoin, x.label);
          if (i < 0) continue;
          const int by = which(dsp::kJoinByNames, x.value);
          two->join[static_cast<size_t>(i)] = i == 0 && by >= 0 ? dsp::pick_at(by, dsp::kByCount) : std::clamp(std::strtof(x.value.c_str(), nullptr) * 0.01f, 0.0f, 1.0f);
        }
      }
    }
  }
  for (const auto& x : p.settings) if (x.part == 11) if (const int i = which(kLean, x.label); i >= 0) e_.set_lean(t_, i, std::strtof(x.value.c_str(), nullptr) * 0.01f);
}

void App::open_presets() {  // engine lock held
  auto* d = dev();
  if (d->id() == "empty") { say("PICK AN ENGINE FIRST"); return; }
  list_ = ListState{};
  list_.mode = ListState::Mode::Presets;
  list_.title = "PRESETS";
  auto line = [&](std::string name, std::string id, std::string note) { list_.items.push_back(std::move(name)); list_.ids.push_back(std::move(id)); list_.notes.push_back(std::move(note)); list_.flags.push_back(0); };
  const bool effect = d->spec().kind != params::DeviceKind::Source;
  line(effect ? "SAVE THIS EFFECT" : "SAVE THIS SOUND", "+", "");
  found_ = {nullptr};
  for (const auto* p : modules::Library::get().presets(d->id())) { line(p->name, p->name, p->yours ? "YOURS" : p->kind); found_.push_back(p); }
  preset_pos_ = pos_;
  preset_was_ = std::make_shared<engine::SceneSound>(e_.sound_of(t_));
  preset_sends_ = e_.track(t_).mix.send;
  if (list_.items.size() > 1) say("TURN TO HEAR THEM · PUSH KEEPS · B1 BACK", 1500);
}

void App::open_kind(const std::string& kind) {  // engine lock held
  list_ = ListState{};
  list_.mode = ListState::Mode::Presets;
  list_.title = kind;
  found_ = modules::Library::get().of_kind(kind);
  for (const auto* p : found_) {
    const auto* spec = params::find(p->engine);
    list_.items.push_back(p->name); list_.ids.push_back(p->name); list_.notes.push_back(spec ? spec->name : ""); list_.flags.push_back(0);
  }
  preset_pos_ = pos_ = 0;
  preset_was_ = std::make_shared<engine::SceneSound>(e_.sound_of(t_));
  preset_sends_ = e_.track(t_).mix.send;
  hear_preset();
  say("TURN TO HEAR THEM · PUSH KEEPS · B1 BACK", 1500);
}

void App::audition(int64_t ms) {  // engine lock held
  if (heard_note_ != -9999) { e_.note_off(heard_track_, heard_note_); heard_note_ = -9999; }
  auto* s = e_.track(t_).source();
  if (e_.playing() || any_note_held() || !s || !engine::Engine::sequenced(s)) return;
  heard_track_ = t_;
  heard_note_ = s->id() == "sampler" ? 60 : 0;
  heard_until_ = now_ + ms;
  heard_next_ = 0;
  if (s->slices()) {  // one piece says little about a break: SHUFFLE plays its loop, and the others four pieces
    const bool slow = s->id() == "crumbs" || s->id() == "mosaic";
    heard_every_ = s->id() == "shuffle" ? 0 : slow ? 600 : 260; heard_by_ = s->id() == "mosaic" ? 4 : 1;
    heard_until_ = now_ + (heard_every_ ? heard_every_ * 4 : 2400);
    heard_next_ = heard_every_ ? now_ + heard_every_ : 0;
    if (!heard_every_) heard_note_ = dsp::Shuffle::kTheLoop;
  }
  e_.note_on(t_, heard_note_, 0.75f);
}

void App::hear_preset() {  // engine lock held: the list moved
  if (list_.mode != ListState::Mode::Presets || !preset_was_) return;
  if (chain_locks_) { hear_chain(); return; }
  e_.restore(*preset_was_);
  e_.track(t_).mix.send = preset_sends_;
  if (list_.index <= 0 && !(found_.size() > 0 && found_[0])) return;  // the first line is the sound I came with
  if (static_cast<size_t>(list_.index) < found_.size() && found_[static_cast<size_t>(list_.index)]) apply_preset(*found_[static_cast<size_t>(list_.index)], preset_pos_);
  overlay_.clear();
  audition(400);
}

void App::keep_preset() {  // engine lock held
  if (!preset_was_) return;
  Edit u;
  u.t = preset_was_->track;
  u.sound = preset_was_;
  u.sends = preset_sends_;
  u.what = "PRESET";
  if (chain_locks_) {  // a chain: the steps' own values for the old effects went with them, so they come back too
    const auto& tr = e_.track(u.t);
    u.pattern = std::make_shared<engine::Pattern>(tr.pattern);
    u.pattern->locks = chain_locks_->locks;
    u.gen = std::make_shared<engine::Gen>(tr.gen);
    u.mix = std::make_shared<engine::Mix>(tr.mix);
    u.what = "CHAIN";
    chain_locks_.reset();
  }
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
  preset_was_.reset();
  for (auto& k : knob_) k = Pickup{};
}

/* ---------------------------------------------------------------- chains of my own */

// MAGPIE/presets/NAME.chain is a line for each effect, and what's set on it under that:
//
//   name LATE NIGHT
//   effect wow
//   set WOW 20
//   effect room off
void App::scan_chains() {
  own_chains_.clear();
  for (const auto& f : files::list_dir(files::presets_dir(), ".chain")) {
    if (f.back() == '/') continue;
    OwnChain c{caps(f.substr(0, f.rfind('.'))), f, {}, ""};
    std::istringstream in(files::load_text(files::presets_dir() + "/" + f));
    std::string line, key;
    const params::DeviceSpec* spec = nullptr;
    while (std::getline(in, line)) {
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
      std::istringstream l(line);
      if (!(l >> key) || key[0] == '#') continue;
      std::string rest;
      std::getline(l >> std::ws, rest);
      if (key == "name" && !rest.empty()) c.name = caps(rest).substr(0, 16);
      if (key == "effect") {
        std::istringstream r(rest);
        std::string id, off;
        r >> id >> off;
        for (char& ch : id) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        spec = params::find(id);
        const bool twice = std::any_of(c.fx.begin(), c.fx.end(), [&](const auto& d) { return d.id == id; });
        if (!spec || spec->kind == params::DeviceKind::Source) { spec = nullptr; if (c.missing.empty()) c.missing = caps(id).substr(0, 12); continue; }
        if (twice) { spec = nullptr; continue; }  // one of each on a track
        engine::SceneDevice d;
        d.id = spec->id;
        d.bypass = off == "off";
        d.s = as_new(d.id);
        c.fx.push_back(std::move(d));
      }
      if (key == "set" && spec) {
        const auto cut = rest.find_last_of(' ');
        if (cut == std::string::npos) continue;
        const int i = params::param_index(*spec, caps(rest.substr(0, cut)));
        if (i < 0) continue;
        if (const float n = position(spec->params[i], caps(rest.substr(cut + 1))); n >= 0) c.fx.back().s.v[static_cast<size_t>(i)] = std::clamp(n, 0.0f, 1.0f);
      }
    }
    if (!c.fx.empty() || !c.missing.empty()) own_chains_.push_back(std::move(c));
  }
}

void App::save_chain(const std::string& name) {  // engine lock held
  auto& tr = e_.track(t_);
  std::ostringstream o;
  o << "# Effects saved together on the unit.\nname " << name << "\n";
  for (size_t i = 1; i < tr.lane.size(); ++i) {
    auto& d = *tr.lane[i];
    const auto& spec = d.spec();
    if (spec.kind == params::DeviceKind::Source) continue;  // the second sound
    o << "effect " << d.id() << (tr.bypass[i] ? " off" : "") << "\n";
    for (int k = 0; k < spec.count; ++k) o << "set " << spec.params[k].label << " " << written(spec.params[k], d.get(k)) << "\n";
  }
  const bool ok = files::save_text(files::presets_dir() + "/" + name + ".chain", o.str());
  list_ = ListState{};
  land_on_effects();
  say(ok ? "SAVED " + name + " · IT'S IN CHAINS ON EVERY TRACK" : "CAN'T WRITE TO THE CARD", 2200);
}

void App::save_preset(const std::string& name) {  // engine lock held
  auto& tr = e_.track(t_);
  const auto pos = static_cast<size_t>(preset_pos_);
  if (pos >= tr.lane.size()) return;
  auto settings = [&](std::ostream& o, dsp::Device& d) {
    const auto& spec = d.spec();
    for (int i = 0; i < spec.count; ++i) if (!d.per_drum(i)) o << "set " << spec.params[i].label << " " << written(spec.params[i], d.get(i)) << "\n";
    int n = 0;
    if (const float* m = d.drums(&n))
      for (int v = 0; v < 8; ++v) {
        o << "drum " << v + 1 << "\n";
        for (int i = 1; i < spec.count; ++i) {
          if (!d.per_drum(i)) continue;
          const float x = m[dsp::Strike::drum_at(v, i, params::param_index(spec, "EQ LOW"))];
          const auto& vm = params::kStrikeVoices[v];
          const auto* st = dynamic_cast<const dsp::Strike*>(&d);
          if (i == 1 && st && st->scripted(v)) { o << "set MODEL " << shouted((*st->bundle())[static_cast<size_t>(v)]->path) << "\n"; continue; }
          o << "set " << spec.params[i].label << " " << (i == 1 ? std::string(vm.models[std::clamp(static_cast<int>(std::lround(x * static_cast<float>(vm.count - 1))), 0, vm.count - 1)]) : written(spec.params[i], x)) << "\n";
        }
      }
  };
  auto& d = *tr.lane[pos];
  const std::string file = name + ".preset";
  std::ostringstream o;
  o << "# A sound saved on the unit.\nfrom " << d.id() << "\nname " << name << "\n";
  settings(o, d);
  if (d.has_touch()) for (int i = 0; i < dsp::kTouchParams; ++i) { if (i == dsp::kInto && d.id() == "strike") continue; o << "touch " << kTouch[i] << " " << (i == dsp::kInto ? dsp::kIntoNames[dsp::pick(d.touch[0], dsp::kIntoCount)] : std::to_string(static_cast<int>(std::lround(d.touch[static_cast<size_t>(i)] * 100)))) << "\n"; }
  if (pos == 0) {
    if (auto* two = tr.second()) {
      o << "second " << two->id() << "\n";
      settings(o, *two);
      o << "join BY " << dsp::kJoinByNames[dsp::pick(two->join[0], dsp::kByCount)] << "\n";
      for (int i = 1; i < 4; ++i) o << "join " << kJoin[i] << " " << static_cast<int>(std::lround(two->join[static_cast<size_t>(i)] * 100)) << "\n";
    }
    for (int i = 0; i < engine::kLeanTargets; ++i) if (tr.lean[static_cast<size_t>(i)] != 0) o << "lean " << kLean[i] << " " << static_cast<int>(std::lround(tr.lean[static_cast<size_t>(i)] * 100)) << "\n";
  }
  const bool ok = files::save_text(files::presets_dir() + "/" + file, o.str());
  modules::Library::get().scan_presets(files::presets_dir());
  preset_was_.reset();
  list_ = ListState{};
  say(ok ? "SAVED " + name : "CAN'T WRITE TO THE CARD", 2200);
}

}  // namespace magpie
