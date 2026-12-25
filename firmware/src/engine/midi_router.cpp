#include "engine/midi_router.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "core/params.hpp"

namespace magpie::engine {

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
  if (s->slices()) return note >= 36 ? note - 36 : -1;  // pieces, counted from the note STRIKE's drums start at
  if (s->tuning() >= 0) return note - 60;
  return note;
}

// Stay with the outside song. A small gap closes by running up to 2% fast or slow, which
// skips no steps; a big one (the source jumped) moves the song.
void MidiRouter::follow(double beat) {
  const double gap = beat - e_.beat();
  if (std::fabs(gap) > 0.5) { e_.locate(beat); e_.set_trim(1); return; }
  e_.set_trim(1.0 + std::clamp(gap * 0.5, -0.02, 0.02));
}

// MTC says where the tape is. Many hosts start their songs at 01:00:00:00, so the hour is
// left out: the top of any hour is the top of the song.
void MidiRouter::mtc_at(double seconds, bool rolling) {
  const double beat = seconds * static_cast<double>(e_.bpm()) / 60.0;
  if (!rolling) { if (!e_.playing()) e_.locate(beat); return; }
  if (!mtc_rolling_) {  // the source just started: go with it. If I press STOP, it stays stopped until the source starts again
    mtc_rolling_ = following_ = true;
    e_.locate(beat);
    e_.resume();
    return;
  }
  if (following_ && e_.playing()) follow(beat);
  else following_ = false;
}

void MidiRouter::tick(double now_ms) {
  if (mtc_rolling_ && now_ms - last_qf_ > 150) {
    mtc_rolling_ = false;
    qf_next_ = 0;
    if (following_ && e_.playing()) e_.stop();
    following_ = false;
  }
}

namespace {
// Seconds since the hour. rate: 0 = 24, 1 = 25, 2 = 29.97 drop-frame, 3 = 30 fps.
double mtc_seconds(int rate, int mm, int ss, double ff) {
  if (rate == 2) return ((mm * 60 + ss) * 30 + ff - 2 * (mm - mm / 10)) / (30000.0 / 1001.0);
  return mm * 60 + ss + ff / (rate == 0 ? 24.0 : rate == 1 ? 25.0 : 30.0);
}
}  // namespace

void MidiRouter::receive(const midi::Message& m, double now_ms) {
  if (m.kind == midi::Kind::SysEx) {  // the companion page saying hello
    static constexpr uint8_t kHello[] = {0x7D, 0x43, 0x48, 0x02};
    if (m.sysex.size() == 4 && std::equal(m.sysex.begin(), m.sysex.end(), kHello)) { speak = speak_again = true; return; }
  }
  using K = midi::Kind;
  switch (m.kind) {
    case K::Clock: {
      if (e_.midi.clock_in != Engine::kSyncClock) return;
      if (following_) {
        if (!e_.playing()) following_ = false;  // stopped here: the source keeps ticking, we don't
        else follow(static_cast<double>(ticks_) / 24.0);
      }
      ++ticks_;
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
    case K::Start:
      if (e_.midi.clock_in != Engine::kSyncClock) return;
      if (e_.playing()) e_.stop();
      e_.play();
      ticks_ = 0; following_ = true;
      return;
    case K::Continue:
      if (e_.midi.clock_in != Engine::kSyncClock) return;
      e_.resume();
      ticks_ = std::llround(e_.beat() * 24); following_ = true;
      return;
    case K::Stop:
      if (e_.midi.clock_in == Engine::kSyncClock && e_.playing()) e_.stop();
      following_ = false;
      return;
    case K::SongPosition:
      if (e_.midi.clock_in != Engine::kSyncClock) return;
      ticks_ = (m.data1 | m.data2 << 7) * 6;  // sixteenths, six clocks each
      e_.locate(static_cast<double>(ticks_) / 24.0);
      return;
    case K::QuarterFrame: {
      if (e_.midi.clock_in != Engine::kSyncMtc) return;
      last_qf_ = now_ms;
      const int piece = m.data1 >> 4;
      if (piece != qf_next_) { qf_next_ = 0; if (piece != 0) return; }  // joined partway, or running backwards
      qf_[static_cast<size_t>(piece)] = m.data1 & 15;
      qf_next_ = (piece + 1) % 8;
      if (piece != 7) return;
      const int ff = qf_[0] | (qf_[1] & 1) << 4, ss = qf_[2] | (qf_[3] & 3) << 4, mm = qf_[4] | (qf_[5] & 3) << 4;
      mtc_at(mtc_seconds(qf_[7] >> 1 & 3, mm, ss, ff + 1.75), true);  // the time is when piece 0 was sent, seven quarters of a frame ago
      return;
    }
    case K::SysEx:  // an MTC full frame: the source moved while stopped
      if (e_.midi.clock_in == Engine::kSyncMtc && m.sysex.size() == 8 && m.sysex[0] == 0x7F && m.sysex[2] == 1 && m.sysex[3] == 1)
        mtc_at(mtc_seconds(m.sysex[4] >> 5 & 3, m.sysex[5] & 63, m.sysex[6] & 63, m.sysex[7] & 31), false);
      return;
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
    case K::PitchBend: {
      const int raw = (m.data1 | m.data2 << 7) - 8192;
      e_.pitch_bend(t, static_cast<float>(raw) / (raw < 0 ? 8192.0f : 8191.0f));
      return;
    }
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
  if (port == 3) o << "port " << port_name << '\n';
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
    port = std::clamp(a, 0, 3); all_to_focus = b; thru = c; program_change = d;
    e_.midi.notes_out = std::clamp(no, 0, 2); e_.midi.clock_in = std::clamp(ci, 0, 2); e_.midi.clock_out = std::clamp(co, 0, 2);
    for (auto& ch : e_.midi.channel) { int x; if (in >> x) ch = std::clamp(x, 0, 15); }
  } else if (key == "port") {
    std::getline(in >> std::ws, port_name);
  } else if (key == "learn") {
    Binding bd;
    if (in >> bd.channel >> bd.cc >> bd.track >> bd.pos >> bd.param && bd.channel >= 0 && bd.channel < 16 && bd.cc >= 0 && bd.cc < 128 && bd.track >= 0 && bd.track < kTracks)
      bindings_.push_back(bd);
  }
}

}  // namespace magpie::engine
