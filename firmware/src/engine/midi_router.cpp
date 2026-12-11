#include "engine/midi_router.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "core/params.hpp"

namespace chisel::engine {

int MidiRouter::track_for(int channel) const {
  if (all_to_focus) return focus;
  for (int t = 0; t < kTracks; ++t) if (e_.midi.channel[static_cast<size_t>(t)] == channel) return t;
  return -1;
}

// A MIDI note as the track's own note, or -1 when it means nothing there. *slice: the
// note picks one of the slices (a playhead jump) rather than playing a pitch.
int MidiRouter::map_note(int t, int note, bool* slice) const {
  const auto* s = e_.track(t).source();
  *slice = false;
  if (!s || s->id() == "empty") return -1;
  const bool free = s->id() == "stream" || s->id() == "looper";
  const bool chopped = chop && t == focus && (s->id() == "sampler" || s->id() == "stretch");
  if (free || chopped) {
    const int n = free ? 16 : chop_n;
    if (note < 36 || note >= 36 + n) return -1;
    *slice = true;
    return note - 36;
  }
  if (s->id() == "strike") return note >= 36 && note <= 51 ? note - 36 : -1;
  if (s->tuning() >= 0) return note - 60;
  return note;
}

void MidiRouter::receive(const midi::Message& m, double now_ms) {
  using K = midi::Kind;
  switch (m.kind) {
    case K::Clock: {
      if (!e_.midi.clock_in) return;
      if (last_clock_ >= 0) {
        const double d = now_ms - last_clock_;
        if (d > 0.5 && d < 200) {  // ignore a gap: the source stopped or jumped
          intervals_[static_cast<size_t>(next_interval_)] = d;
          next_interval_ = (next_interval_ + 1) % 24;
          n_intervals_ = std::min(24, n_intervals_ + 1);
          if (n_intervals_ >= 6) {
            double sum = 0;
            for (int i = 0; i < n_intervals_; ++i) sum += intervals_[static_cast<size_t>(i)];
            const double bpm = 60000.0 / (sum / n_intervals_ * 24.0);
            e_.set_bpm(static_cast<float>(std::round(bpm * 10.0) / 10.0));
          }
        }
      }
      last_clock_ = now_ms;
      return;
    }
    case K::Start: if (e_.midi.clock_in) { e_.stop(); e_.play(); } return;
    case K::Continue: if (e_.midi.clock_in) e_.resume(); return;
    case K::Stop: if (e_.midi.clock_in) e_.stop(); return;
    case K::ProgramChange: if (program_change) e_.cue_scene(std::clamp<int>(m.data1, 0, kScenes - 1)); return;
    default: break;
  }
  const int t = track_for(m.channel);
  if (t < 0) return;
  auto& tr = e_.track(t);
  auto* s = tr.source();
  switch (m.kind) {
    case K::NoteOn: case K::NoteOff: {
      bool slice = false;
      const int n = map_note(t, m.data1, &slice);
      if (n < 0 && !(s && s->tuning() >= 0)) return;
      auto& h = held_[static_cast<size_t>(t)][m.data1 & 127];
      if (m.kind == K::NoteOff) {
        if (!h) return;
        h = 0;
        if (slice) { if (s->id() == "sampler") e_.note_off(t, 60, true); return; }
        e_.note_off(t, n, true);
        return;
      }
      h = 1;
      const float vel = std::max(0.05f, static_cast<float>(m.data2) / 127.0f);
      if (slice) {
        const int count = (s->id() == "stream" || s->id() == "looper") ? 16 : chop_n;
        const int si = params::param_index(s->spec(), "START");
        if (si >= 0) s->set(si, static_cast<float>(n) / static_cast<float>(count));
        if (s->id() == "stretch") s->action(3, true, vel);
        if (s->id() == "sampler") e_.note_on(t, 60, vel, true);
        return;
      }
      e_.note_on(t, n, vel, true);
      e_.record_note(t, n, vel);
      return;
    }
    case K::PolyPressure: {
      bool slice = false;
      const int n = map_note(t, m.data1, &slice);
      if (!slice && (n >= 0 || (s && s->tuning() >= 0))) e_.pressure(t, n, static_cast<float>(m.data2) / 127.0f);
      return;
    }
    case K::ChannelPressure:
      for (int k = 0; k < 128; ++k)
        if (held_[static_cast<size_t>(t)][static_cast<size_t>(k)]) {
          bool slice = false;
          const int n = map_note(t, k, &slice);
          if (!slice) e_.pressure(t, n, static_cast<float>(m.data1) / 127.0f);
        }
      return;
    case K::ControlChange: {
      const float v = static_cast<float>(m.data2) / 127.0f;
      if (learning_ && learn_has_target() && m.data1 != 1) {  // tie this controller to the setting last turned
        bindings_.erase(std::remove_if(bindings_.begin(), bindings_.end(), [&](const Binding& b) { return b.channel == m.channel && b.cc == m.data1; }), bindings_.end());
        bindings_.push_back({m.channel, m.data1, target_.track, target_.pos, target_.param});
        learning_ = false;
        const auto& ln = e_.track(target_.track).lane;
        if (target_.pos < static_cast<int>(ln.size()))
          last_learned = "CC " + std::to_string(m.data1) + " → " + ln[static_cast<size_t>(target_.pos)]->label(target_.param);
        return;
      }
      if (m.data1 == 1) { e_.macros()[static_cast<size_t>(std::clamp(macro, 0, kMacros - 1))].value = v; return; }  // the mod wheel
      for (const auto& b : bindings_) {
        if (b.channel != m.channel || b.cc != m.data1) continue;
        auto& ln = e_.track(b.track).lane;
        if (b.pos < static_cast<int>(ln.size()) && b.param < ln[static_cast<size_t>(b.pos)]->count()) ln[static_cast<size_t>(b.pos)]->set(b.param, v);
      }
      return;
    }
    default: return;
  }
}

std::string MidiRouter::to_text() const {
  std::ostringstream o;
  o << "midi " << port << ' ' << all_to_focus << ' ' << thru << ' ' << program_change << ' ' << e_.midi.notes_out << ' ' << e_.midi.clock_in << ' ' << e_.midi.clock_out;
  for (int ch : e_.midi.channel) o << ' ' << ch;
  o << '\n';
  for (const auto& b : bindings_) o << "learn " << b.channel << ' ' << b.cc << ' ' << b.track << ' ' << b.pos << ' ' << b.param << '\n';
  return o.str();
}

void MidiRouter::from_text(const std::string& line) {
  std::istringstream in(line);
  std::string key;
  in >> key;
  if (key == "midi") {
    int a = 0, b = 0, c = 0, d = 0, no = 0, ci = 0, co = 0;
    if (!(in >> a >> b >> c >> d >> no >> ci >> co)) return;
    port = std::clamp(a, 0, 2); all_to_focus = b; thru = c; program_change = d;
    e_.midi.notes_out = std::clamp(no, 0, 2); e_.midi.clock_in = ci; e_.midi.clock_out = co;
    for (auto& ch : e_.midi.channel) { int x; if (in >> x) ch = std::clamp(x, 0, 15); }
  } else if (key == "learn") {
    Binding bd;
    if (in >> bd.channel >> bd.cc >> bd.track >> bd.pos >> bd.param && bd.channel >= 0 && bd.channel < 16 && bd.cc >= 0 && bd.cc < 128 && bd.track >= 0 && bd.track < kTracks)
      bindings_.push_back(bd);
  }
}

}  // namespace chisel::engine
