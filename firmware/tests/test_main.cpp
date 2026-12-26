// Host tests. No framework: each CHECK prints the failing line, and the
// process exits non-zero if anything failed. Built with ASan and UBSan.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <string>
#include <vector>

#include "core/params.hpp"
#include "dsp/device.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "dsp/tuning.hpp"
#include "dsp/scales.hpp"
#include "engine/bounce.hpp"
#include "engine/engine.hpp"
#include "engine/export.hpp"
#include "engine/files.hpp"
#include "modules/module.hpp"
#include "engine/disk.hpp"
#include "engine/midi_router.hpp"
#include "hal/midi_ports.hpp"
#include <chrono>
#include <thread>
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/surface.hpp"
#include "ui/app.hpp"
#include "ui/palette.hpp"
#include "ui/screen.hpp"
#include "ui/text.hpp"

namespace {
int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                                            \
  do {                                                                                         \
    if (cond) ++g_pass;                                                                        \
    else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); }   \
  } while (0)

using namespace magpie;
using surface::Button;
using surface::Event;

std::vector<Event> events(std::vector<uint8_t> bytes) {
  std::vector<Event> out;
  midi::Parser p([&](const midi::Message& m) { if (auto e = surface::decode(m)) out.push_back(*e); });
  p.feed(bytes);
  return out;
}

void test_midi_and_panel() {
  std::vector<midi::Message> m;
  midi::Parser p([&](const midi::Message& x) { m.push_back(x); });
  std::vector<uint8_t> a = {0xB0, 16}, b = {64, 17, 65, 0x90, 6, 0, 0xF0, 0x47, 0xF8, 0x7F, 0xF7};
  p.feed(a); p.feed(b);
  CHECK(m.size() == 5);
  CHECK(m[1].kind == midi::Kind::ControlChange && m[1].data1 == 17);
  CHECK(m[2].kind == midi::Kind::NoteOff);  // velocity 0 note-on
  CHECK(m[3].kind == midi::Kind::Clock);    // a clock byte inside the SysEx comes out at once
  CHECK(m[4].kind == midi::Kind::SysEx && m[4].sysex.size() == 2);
  m.clear();
  std::vector<uint8_t> rt = {0xFA, 0x90, 60, 0xF8, 100, 0xFC, 0xFB};  // real-time bytes inside a note keep its status
  p.feed(rt);
  CHECK(m.size() == 5 && m[0].kind == midi::Kind::Start && m[1].kind == midi::Kind::Clock && m[2].kind == midi::Kind::NoteOn && m[2].data2 == 100 && m[3].kind == midi::Kind::Stop && m[4].kind == midi::Kind::Continue);
  for (int pad = 1; pad <= 16; ++pad) CHECK(surface::pad_for_note(surface::kPadNotes[pad - 1]) == pad);
  auto e = events({0x99, 36, 50, 0x90, 36, 0x7F, 0xB0, 100, 0x7F, 0xB0, 20, 99});
  CHECK(e.size() == 4 && e[0].pad == 2 && e[1].button == Button::SampleSelect && e[2].delta == -1 && e[3].control == surface::Control::Fader);
  CHECK(surface::button_light(Button::B2, surface::Level::Full).empty());
  CHECK(surface::pad_colour(1, 255, 128, 0) == std::vector<uint8_t>({0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, 0, 127, 64, 0, 0xF7}));
}

void test_params() {
  // every device boots into exactly the defaults the spec shows
  const auto* g = params::find("grains");
  CHECK(params::format(g->params[params::param_index(*g, "RATE")], params::default_norm(g->params[params::param_index(*g, "RATE")])) == "1/16");
  const auto* w = params::find("wavetable");
  int rel = params::param_index(*w, "RELEASE");
  CHECK(params::format(w->params[rel], params::default_norm(w->params[rel])) == "1.2k");
  for (int i = 0; i < params::kDeviceCount; ++i)
    for (int k = 0; k < params::kDevices[i].count; ++k) {
      const auto& ps = params::kDevices[i].params[k];
      float n = params::default_norm(ps);
      CHECK(n >= 0 && n <= 1);
      CHECK(params::format(ps, n).size() <= 7);               // fits a column (allowing a 7-char enum)
      CHECK(std::fabs(params::to_norm(ps, params::to_real(ps, n)) - n) < 0.02f || params::steps(ps) > 0);
    }
  CHECK(std::fabs(params::div_beats("1/16") - 0.25f) < 1e-6f && std::fabs(params::div_beats("3/16") - 0.75f) < 1e-6f);
}

void test_tuning() {
  CHECK(std::fabs(dsp::tuning(0).hz(12, 57) - 440.0f) < 0.1f);   // 12-TET: A3 + 12 = A4
  CHECK(dsp::degrees_per_period(3) == 19);
  CHECK(std::fabs(dsp::tuning(3).hz(19, 60) - 2 * dsp::midi_hz(60)) < 0.1f);  // 19-EDO period is an octave
  CHECK(dsp::tuning(0).hz(-1, 60) < dsp::midi_hz(60));
  auto dir = std::filesystem::temp_directory_path() / "magpie-test";
  std::filesystem::create_directories(dir);
  {
    FILE* f = std::fopen((dir / "t.scl").c_str(), "w");
    std::fputs("! test\nfive\n5\n240.0\n480.0\n3/2\n960.0\n2/1\n", f);
    std::fclose(f);
  }
  std::string err;
  CHECK(dsp::load_scl((dir / "t.scl").string(), &err));
  CHECK(dsp::degrees_per_period(11) == 5);
  CHECK(!dsp::load_scl((dir / "missing.scl").string(), &err));
}

void test_devices_stable() {
  // Every device, driven hard with random settings, stays finite and bounded.
  dsp::enable_flush_to_zero();
  auto smp = engine::make_init_sample();
  dsp::Rng rng(9);
  for (int i = 0; i < params::kDeviceCount; ++i) {
    auto d = dsp::make_device(params::kDevices[i].id);
    CHECK(d != nullptr);
    if (!d) continue;
    if (d->uses_sample()) d->set_sample(smp);
    for (int k = 0; k < d->count(); ++k) d->set(k, rng.uni());
    const bool src = params::kDevices[i].kind == params::DeviceKind::Source;
    float l[128], r[128], peak = 0;
    bool ok = true;
    dsp::Ctx c;
    c.playing = true;
    for (int b = 0; b < 400; ++b) {
      if (src && b % 30 == 0) d->note_on(b / 30 % 8, 0.9f);
      for (int s = 0; s < 128; ++s) { float x = src ? 0.0f : rng.bi() * 0.8f; l[s] = x; r[s] = x; }
      d->process(l, r, 128, c);
      c.beat += 128.0 / (44100.0 * 60 / 120);
      for (int s = 0; s < 128; ++s) { ok = ok && std::isfinite(l[s]) && std::isfinite(r[s]); peak = std::max(peak, std::fabs(l[s])); }
    }
    if (!ok || peak > 16) std::fprintf(stderr, "  device %s: finite=%d peak=%.2f\n", params::kDevices[i].id, ok, static_cast<double>(peak));
    CHECK(ok);
    CHECK(peak < 16);
    dsp::Visual v;
    d->visual(v);  // pictures never crash
  }
}

// Tests were written against four sounding tracks. A new project now has a sound on
// track 1 only; this gives tracks 2-4 the sounds they used to start with.
void four_sounds(engine::Engine& e) {
  auto g = e.lock();
  e.replace(1, 0, "lattice");
  e.replace(2, 0, "sampler");
  e.replace(3, 0, "swarm");
  e.track(2).source()->set_sample(engine::make_init_sample());
}

void test_engine_lanes() {
  engine::Engine e;
  auto g = e.lock();
  CHECK(e.track(2).lane.size() == 1 && e.fx_count(2) == 0);  // the default project: no effects anywhere
  CHECK(e.add(0, "grains") && e.add(0, "eq") && e.add(0, "comb") && e.add(0, "chorus"));  // the four old ones are added like any other
  CHECK(!e.has_room(0) && !e.add(0, "plate"));         // four is the most
  CHECK(e.add(1, "eq") && !e.add(1, "eq"));            // one of each per lane
  CHECK(e.add(1, "echo") && !e.replace(1, 1, "echo")); // swapping one for another keeps to that too
  CHECK(!e.move(0, 0, 1) && !e.move(0, 1, -1));        // the source stays first
  CHECK(e.move(0, 3, -1) && e.track(0).lane[2]->id() == "comb");
  CHECK(e.remove(0, 1) && e.track(0).lane.size() == 4 && e.has_room(0));  // and any of them can go
  CHECK(e.replace(0, 1, "plate") && e.track(0).lane[1]->id() == "plate");
  CHECK(e.replace(0, 0, "lattice") && e.track(0).source()->id() == "lattice");
  int before = e.project_cost();
  e.toggle_bypass(0, 2);
  CHECK(e.project_cost() != before);
  // budget: fill until something won't fit
  bool refused = false;
  for (int t = 0; t < 4 && !refused; ++t)
    for (const char* id : {"ambient", "reverb"}) if (e.has_room(t) && !e.add(t, id)) refused = true;
  CHECK(e.project_cost() <= params::kBudget);
}

void test_engine_audio() {
  engine::Engine e;
  four_sounds(e);
  { auto g = e.lock(); e.play(); }
  float l[128], r[128];
  double rms = 0;
  bool finite = true;
  for (int i = 0; i < 44100 * 4 / 128; ++i) {
    e.render(l, r, nullptr, nullptr, 128);
    for (int s = 0; s < 128; ++s) { rms += l[s] * l[s]; finite = finite && std::isfinite(l[s]); }
  }
  CHECK(finite);
  CHECK(rms > 1.0);                                     // the default project makes sound
  { auto g = e.lock(); CHECK(e.step_index() >= 0); e.stop(); }
  auto g = e.lock();
  e.store_scene(5);
  e.track(0).mix.level_db = -20;
  e.recall_scene(5);
  CHECK(std::fabs(e.track(0).mix.level_db) < 0.01f);  // scenes bring the mix back
  e.track(0).mix.level_db = -12;
  e.store_scene(6);
  e.recall_scene(5);
  e.cue_scene(6);
  e.morph(0.5f);
  CHECK(std::fabs(e.track(0).mix.level_db + 6) < 0.01f);  // half way between 0 and -12
  e.tap_tempo(1000); e.tap_tempo(1500); e.tap_tempo(2000);
  CHECK(std::fabs(e.bpm() - 120) < 0.5f);
}

void test_files() {
  auto dir = std::filesystem::temp_directory_path() / "magpie-test";
  std::filesystem::create_directories(dir);
  setenv("MAGPIE_ROOT", dir.c_str(), 1);
  std::vector<float> l(1000), r(1000);
  for (size_t i = 0; i < l.size(); ++i) { l[i] = std::sin(static_cast<float>(i) * 0.05f) * 0.5f; r[i] = -l[i]; }
  std::string err;
  CHECK(files::save_wav((dir / "a.wav").string(), l, r, &err));
  auto s = files::load_wav((dir / "a.wav").string(), &err);
  CHECK(s && s->frames() == 1000 && std::fabs(s->l[100] - l[100]) < 0.001f && std::fabs(s->r[100] + l[100]) < 0.001f);
  CHECK(!files::load_wav((dir / "nope.wav").string(), &err));
  engine::Engine a;
  four_sounds(a);
  {
    auto g = a.lock();
    a.add(0, "plate");
    a.set_bpm(101);
    a.track(1).pattern.rows[0][3].on = true;
    a.track(1).pattern.rows[0][3].note = 7;
    a.track(2).mods[0].targets[0] = {1, 2, 0.5f};
    g.unlock(); CHECK(files::save_project(a, "T1", &err)); g.lock();
  }
  engine::Engine b;
  four_sounds(b);
  auto g = b.lock();
  CHECK(files::load_project(b, "T1", &err));
  CHECK(std::fabs(b.bpm() - 101) < 0.01f);
  CHECK(b.track(0).lane.back()->id() == "plate");
  CHECK(b.track(1).pattern.rows[0][3].on && b.track(1).pattern.rows[0][3].note == 7);
  CHECK(b.track(2).mods[0].targets[0].pos == 1 && std::fabs(b.track(2).mods[0].targets[0].amount - 0.5f) < 1e-4f);
  CHECK(!files::load_project(b, "missing", &err));
}

// Tracks as they were before 0.6.2, and as NEW TRACKS: CLASSIC still makes them: four effects, all off.
struct Classic { bool was = engine::Engine::classic_tracks; Classic() { engine::Engine::classic_tracks = true; } ~Classic() { engine::Engine::classic_tracks = was; std::remove((files::sd_root() + "/MAGPIE/settings.txt").c_str()); } };
// GRAINS and RESONATOR only, so there's room for one more.
void two_left(engine::Engine& e, int t) { while (e.fx_count(t) > 2) e.remove(t, static_cast<int>(e.track(t).lane.size()) - 1); }
struct Rig {
  engine::Engine e;
  surface::LoopbackPort port;
  App app{e, port};
  int64_t t = 0;
  Rig() { four_sounds(e); app.guard(false); }
  void send(std::vector<uint8_t> bytes, int64_t advance = 0) {
    t += advance;
    for (auto& ev : events(std::move(bytes))) app.handle(ev, t);
    app.tick(t);
  }
};
std::vector<uint8_t> down(Button b) { return {0x90, surface::info(b).note, 0x7F}; }
std::vector<uint8_t> up(Button b) { return {0x80, surface::info(b).note, 0}; }
std::vector<uint8_t> tap(Button b) { auto v = down(b); auto u = up(b); v.insert(v.end(), u.begin(), u.end()); return v; }
std::vector<uint8_t> pad(int p) { return {0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100, 0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; }
std::vector<uint8_t> join(std::vector<std::vector<uint8_t>> parts) { std::vector<uint8_t> v; for (auto& p : parts) v.insert(v.end(), p.begin(), p.end()); return v; }
std::vector<uint8_t> slot_pad(int p) { return join({down(Button::KnobFx), pad(p), up(Button::KnobFx)}); }  // EFFECTS: KNOB FX held, a pad picks a slot
std::vector<uint8_t> scenes() { return join({tap(Button::Sample), tap(Button::Seq), tap(Button::Seq)}); }  // SEQ is STEPS; again, SCENES

void test_app() {
  const Classic four;
  {  // a button does what's printed on it; pressing the lit one again comes home to SOUND
    Rig r;
    r.app.start();
    CHECK(r.app.view() == View::Sound);
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Step && r.app.model().view == "ALL STEPS");
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Scene);
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Step); r.send(tap(Button::Sample));
    r.send(join({down(Button::Shift), tap(Button::Seq), up(Button::Shift)})); CHECK(r.app.view() == View::Step && r.app.model().view == "STEP 1");
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Step && r.app.model().view == "ALL STEPS");
    r.send(tap(Button::Mute)); CHECK(r.app.view() == View::Mix);
    r.send(tap(Button::KnobFx)); CHECK(r.app.view() == View::Effects);
    r.send(tap(Button::PadFx)); CHECK(r.app.view() == View::Perform);
    r.send(tap(Button::SampleRecord)); CHECK(r.app.view() == View::Record);
    r.send(tap(Button::Sample)); CHECK(r.app.view() == View::Sound);
  }
  {  // SOUND: the pads play the focused track; PAD BANK picks the track, on every screen
    Rig r;
    r.send(pad(1));
    { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "strike"); }
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 1);
    r.send(tap(Button::Mute));
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 2);
    r.send(join({down(Button::PadBank), pad(4), up(Button::PadBank)})); CHECK(r.app.track() == 3);
    r.send(scenes());                                          // in SCENES, PAD BANK is the scene bank
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 3);
  }
  {  // CHOP, 16 LEVELS and NOTE REPEAT light up and show their settings; SAMPLE shows the sound again
    Rig r;
    r.send(tap(Button::Levels16)); CHECK(r.app.view() == View::Sound && r.app.panel() == Panel::Levels);
    r.send(tap(Button::Sample)); CHECK(r.app.panel() == Panel::None);
    r.send(tap(Button::Levels16)); CHECK(r.app.panel() == Panel::Levels);  // on already: shows it
    r.send(tap(Button::Levels16)); CHECK(r.app.panel() == Panel::None);    // again: off
    r.send(tap(Button::Chop)); CHECK(r.app.panel() == Panel::None);        // STRIKE has no slices
    r.send(tap(Button::NoteRepeat)); CHECK(r.app.panel() == Panel::Arp);
    { auto g = r.e.lock(); CHECK(r.e.track(0).arp.on); }
    r.send(tap(Button::NoteRepeat));
    { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.on); }
    r.send(down(Button::NoteRepeat)); r.send(up(Button::NoteRepeat), 800);  // held: only while held
    { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.on); }
  }
  {  // SHIFT + K1-K3 reach the next three settings; B1/B2 turn the page
    Rig r;
    auto* d = [&] { auto g = r.e.lock(); return r.e.track(0).lane[0].get(); }();
    r.send({0xB0, 16, 0}); r.send({0xB0, 16, 127});          // K1 catches and follows
    float k1 = 0;
    { auto g = r.e.lock(); k1 = d->get(0); }
    r.send(down(Button::Shift)); r.send({0xB0, 17, 0}); r.send({0xB0, 17, 127}); r.send(up(Button::Shift));
    { auto g = r.e.lock(); CHECK(d->get(0) == k1); }
    CHECK(r.app.model().rows[1][1].label.size() > 0);
    const std::string before = r.app.model().rows[0][0].label;
    r.send(tap(Button::B2));
    CHECK(r.app.model().rows[0][0].label != before);
  }
  {  // SHIFT + ENCODER PUSH opens the MENU, HELP first; in HELP controls explain instead of acting; SHIFT + PUSH leaves
    Rig r;
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)})); CHECK(!r.app.help() && r.app.model().view == "MENU");
    r.send(tap(Button::EncoderPush)); CHECK(r.app.help());
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Sound);  // explained, not opened
    r.send(tap(Button::Shift)); CHECK(r.app.help());                // a SHIFT tap does nothing
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)})); CHECK(!r.app.help());
  }
  {  // EFFECTS: pad 1 is the engine, then the chain; the next pad adds; hold one and tap another to move; ERASE + pad removes
    Rig r;
    r.send(tap(Button::KnobFx));
    CHECK(r.app.pos() == 1);
    { auto g = r.e.lock(); two_left(r.e, 0); }
    r.send(slot_pad(4));                               // the pad after the chain: add an effect
    r.send(tap(Button::B3));                           // load the first one (DRIVE), straight after the selected GRAINS
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane.size() == 4 && r.e.track(0).lane[2]->id() == "drive"); }
    r.send(down(Button::KnobFx));
    r.send({0x99, surface::kPadNotes[2], 100}, 10);    // hold DRIVE's pad (3)
    r.send(pad(4));                                    // tap slot 4: DRIVE moves there
    r.send({0x89, surface::kPadNotes[2], 0}, 10);
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane[3]->id() == "drive"); }
    r.send(join({down(Button::Erase), pad(4), up(Button::Erase)}));
    r.send(up(Button::KnobFx)); CHECK(r.app.view() == View::Effects);  // it was held for pads, so letting go stays
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane.size() == 3); }
    bool was;
    { auto g = r.e.lock(); was = r.e.track(0).bypass[1]; }
    r.send(slot_pad(2)); r.send(tap(Button::B3));      // B3 bypasses GRAINS
    { auto g = r.e.lock(); CHECK(r.e.track(0).bypass[1] != was); }
  }
  {  // EFFECTS: hold a modulator pad and turn a knob to map it to the selected effect's setting
    Rig r;
    r.send(tap(Button::KnobFx));
    r.send({0xB0, 16, 60});
    r.send(down(Button::KnobFx));
    r.send({0x99, surface::kPadNotes[12], 100}, 10);   // hold MOD △
    r.send({0xB0, 16, 90}, 10);
    r.send({0x89, surface::kPadNotes[12], 0}, 10);
    { auto g = r.e.lock(); CHECK(r.e.track(0).mods[0].targets[0].pos == 1 && r.e.track(0).mods[0].targets[0].amount > 0.3f); }
  }
  {  // MIX: pads 1-4 mute, 5-8 solo; a solo silences the others
    Rig r;
    r.send(tap(Button::Mute));
    r.send(pad(2)); r.send(pad(7));
    { auto g = r.e.lock(); CHECK(r.e.track(1).mix.mute && r.e.track(2).mix.solo); }
  }
  {  // RECORD: K1 picks the source, a track pad records into it (becoming a LOOPER if it isn't one)
    Rig r;
    r.send(tap(Button::SampleRecord));
    r.send({0xB0, 16, 10}, 10); r.send({0xB0, 16, 53}, 10);  // K1 catches, then source: track 2
    r.send(pad(1));
    { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "strike"); }  // it asks before it swaps a sound out
    r.send(pad(1));
    { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "looper" && r.e.track(0).rec_from == 2 && r.e.track(0).source()->recording()); }
    r.send(pad(1));
    { auto g = r.e.lock(); CHECK(!r.e.track(0).source()->recording()); }
  }
  {  // the fader keeps one job everywhere, picked with SHIFT + pad 9
    Rig r;
    r.send(join({down(Button::Shift), pad(9), up(Button::Shift)}));  // SCENE MORPH
    r.send(tap(Button::Mute));
    r.send({0xB0, 20, 64});
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == 0.0f && r.e.main_db == 0.0f); }
  }
  {  // knobs: Catch. Nothing moves until the knob reaches the value, then it follows exactly
    Rig r;
    r.app.take_knobs(App::Takeover::Catch);
    r.send(join({tap(Button::KnobFx), slot_pad(2)}));       // GRAINS
    auto g0 = r.e.lock();
    auto* d = r.e.track(0).lane[1].get();
    d->set(0, 0.5f);
    g0.unlock();
    r.send({0xB0, 16, 127});                           // far above it: no change
    r.send({0xB0, 16, 110});
    { auto g = r.e.lock(); CHECK(std::fabs(d->get(0) - 0.5f) < 0.001f); }
    CHECK(r.app.model().rows[static_cast<size_t>(r.app.model().active_row)][0].knob > 0.8f);  // the marker shows where the knob is
    r.send({0xB0, 16, 60});                            // crossed 0.5: caught
    { auto g = r.e.lock(); CHECK(std::fabs(d->get(0) - 60.0f / 127.0f) < 0.001f); }
    CHECK(r.app.model().rows[static_cast<size_t>(r.app.model().active_row)][0].knob < 0);
    r.send({0xB0, 16, 30});
    { auto g = r.e.lock(); CHECK(std::fabs(d->get(0) - 30.0f / 127.0f) < 0.001f); }
  }
  {  // Catch is the same in every view: Mix levels, and the fader
    Rig r;
    r.app.take_knobs(App::Takeover::Catch);
    r.send(tap(Button::Mute));
    r.send({0xB0, 16, 0}); r.send({0xB0, 16, 30});     // track 1 sits at 0 dB, high on the knob: no change
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == 0.0f); }
    r.send({0xB0, 16, 127});                           // crossed: follows
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db > 5.9f); }
    r.send({0xB0, 20, 0});                             // the fader at the bottom; track 1 sits at 0 dB
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db > 5.9f); }
    r.send({0xB0, 20, 127});
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db > 5.9f); }
  }
  {  // SHIFT + STOP held one second quits; a short hold doesn't
    Rig r;
    r.send(join({down(Button::Shift), down(Button::Stop)}));
    r.send({}, 600); CHECK(!r.app.quit_requested());
    r.send({}, 500); CHECK(r.app.quit_requested());
  }
  {  // lights: holding SHIFT lights it, B buttons have none, pads use three tiers
    Rig r;
    r.app.start();
    r.port.clear_written();
    r.send(down(Button::Shift));
    bool shift_full = false;
    const auto& w = r.port.written();
    for (size_t i = 0; i + 2 < w.size(); ++i) if (w[i] == 0xB0 && w[i + 1] == 49 && w[i + 2] == 2) shift_full = true;
    CHECK(shift_full);
  }
  {  // every view renders without throwing and stays monochrome
    Rig r;
    display::Canvas c;
    for (auto b : {Button::Sample, Button::Seq, Button::PadFx, Button::KnobFx, Button::Mute, Button::Levels16, Button::SampleRecord, Button::NoteRepeat}) {
      r.send(tap(b));
      screen::render(c, r.app.model());
      int coloured = 0;
      for (int y = 0; y < display::kHeight; ++y)
        for (int x = 0; x < display::kWidth; ++x) {
          uint32_t p = c.at(x, y);
          int rr = (p >> 16) & 0xFF, gg = (p >> 8) & 0xFF, bb = p & 0xFF;
          if (std::abs(rr - bb) > 24 || std::abs(rr - gg) > 24) ++coloured;
        }
      CHECK(coloured == 0);
    }
  }
}

// Render until the engine's clock has moved on by `beats`.
void run_beats(engine::Engine& e, double beats) {
  float l[dsp::kBlock], r[dsp::kBlock];
  const double until = e.beat() + beats;
  for (int guard = 0; e.beat() < until && guard < 100000; ++guard) e.render(l, r, nullptr, nullptr, dsp::kBlock);
}

void test_sequencer() {
  const Classic four;
  using engine::cond_passes;
  CHECK(cond_passes(0, 5, false) && cond_passes(1, 0, true) && !cond_passes(1, 0, false) && cond_passes(2, 0, false));
  CHECK(cond_passes(3, 0, false) && !cond_passes(3, 1, false) && cond_passes(4, 1, false));
  CHECK(cond_passes(5, 0, false) && !cond_passes(5, 1, false) && cond_passes(6, 1, false));   // 1:2, 2:2
  CHECK(cond_passes(12, 2, false) && !cond_passes(12, 3, false) && cond_passes(13, 7, false)); // 3:4, 4:4

  {  // locks: one per (device, parameter, voice), eight per step, kept straight when the lane changes
    engine::Pattern p;
    CHECK(p.set_lock(3, 1, 2, -1, 0.5f) && p.has_locks(3) && !p.has_locks(4));
    CHECK(p.set_lock(3, 1, 2, -1, 0.7f) && std::fabs(p.find_lock(3, 1, 2, -1)->value - 0.7f) < 1e-6f);  // replaced, not added
    for (int k = 0; k < 7; ++k) CHECK(p.set_lock(3, 2, k, -1, 0.1f));
    CHECK(!p.set_lock(3, 3, 0, -1, 0.1f));  // full
    p.removed_pos(1);
    CHECK(p.find_lock(3, 1, 2, -1) && std::fabs(p.find_lock(3, 1, 2, -1)->value - 0.1f) < 1e-6f);  // pos 1's lock gone, pos 2's moved down
    p.swapped_pos(1, 4);
    CHECK(p.find_lock(3, 4, 0, -1) && !p.find_lock(3, 1, 0, -1));
    p.clear_step(3);
    CHECK(!p.has_locks(3));
  }
  {  // a lock holds while its step plays and lifts at the next step that plays; trigless locks play no note
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);  // LATTICE
    tr.pattern = engine::Pattern{};
    tr.pattern.rows[0][0].on = true;
    tr.pattern.rows[0][2].on = true;
    auto* d = tr.lane[1].get();  // GRAINS
    const int pi = 0;
    const float knob = d->get(pi);
    tr.pattern.set_lock(0, 1, pi, -1, 0.9f);
    tr.pattern.set_lock(1, 1, pi, -1, 0.1f);  // step 1 has no note: a trigless lock
    e.play();
    g.unlock();
    run_beats(e, 0.1);
    CHECK(std::fabs(d->value(pi) - params::to_real(d->spec().params[pi], 0.9f)) < 1e-3f);
    run_beats(e, 0.25);
    CHECK(std::fabs(d->value(pi) - params::to_real(d->spec().params[pi], 0.1f)) < 1e-3f);
    run_beats(e, 0.25);  // step 2 plays with no locks: the knob is back
    CHECK(std::fabs(d->value(pi) - params::to_real(d->spec().params[pi], knob)) < 1e-3f);
    g.lock();
    e.stop();
    CHECK(!d->locked(pi));
  }
  {  // STRIKE locks one voice's parameter, not every voice's
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto* st = dynamic_cast<dsp::Strike*>(e.track(0).source());
    CHECK(st != nullptr);
    int tune = params::param_index(st->spec(), "TUNE");
    CHECK(tune >= 0 && st->voice_param(tune));
    st->set_lock(tune, 1.0f, 2);
    st->select(2); float locked = st->value(tune);
    st->clear_locks();
    CHECK(std::isfinite(locked));
  }
  {  // speed and length: a 1/2X pattern steps every 1/8
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& p = e.track(1).pattern;
    p.length = 32; p.speed = 1;
    e.play();
    g.unlock();
    run_beats(e, 1.1);
    g.lock();
    CHECK(e.track_step(1) == 2);
    p.length = 3; p.speed = 3;
    CHECK(e.track_step(1) == static_cast<int>(std::floor(e.beat() * 4)) % 3);
  }
  {  // live recording: nearest step, chords from notes in the same step, gate from how long it's held
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    e.track(1).pattern = engine::Pattern{};
    e.seq_rec = true;
    e.play();
    g.unlock();
    run_beats(e, 1.02);  // just after step 4
    g.lock();
    e.record_note(1, 5, 0.9f);
    e.record_note(1, 9, 0.9f);
    const auto& st = e.track(1).pattern.rows[0][4];
    CHECK(st.on && st.note == 5 && st.chord[0] == 9 && st.shape == engine::kChordRec);
    g.unlock();
    run_beats(e, 0.5);  // held for two steps
    g.lock();
    e.record_release(1, 5);
    CHECK(engine::kGates[st.gate] == 2.0f);
    e.record_lock(1, 2, 1, -1, 0.3f);
    CHECK(e.track(1).pattern.has_locks(e.track_step(1)));
    e.seq_rec = false;
    e.record_note(1, 3, 0.9f);
    CHECK(!e.track(1).pattern.rows[0][static_cast<size_t>(e.track_step(1))].on || e.track_step(1) == 4);
  }
  {  // STREAM and LOOPER take no steps
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    CHECK(e.replace(2, 0, "stream"));
    e.track(2).pattern = engine::Pattern{};
    CHECK(!engine::Engine::sequenced(e.track(2).source()));
    e.seq_rec = true; e.play();
    e.record_note(2, 60, 1);
    bool any = false;
    for (const auto& s : e.track(2).pattern.rows[0]) any |= s.on;
    CHECK(!any);
  }
  {  // the SEQ modulator steps through its values in time
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    auto& m = tr.mods[0];
    m.type = engine::Modulator::Seq;
    m.rate = 3;  // 1/16
    m.depth = 1; m.bipolar = true;
    for (int i = 0; i < engine::kSeqSteps; ++i) m.steps[static_cast<size_t>(i)] = i % 2 ? 1.0f : 0.0f;
    m.targets[0] = {1, 0, 0.5f};
    e.play();
    g.unlock();
    run_beats(e, 0.1);
    const float first = tr.lane[1]->mod[0];
    run_beats(e, 0.25);
    const float second = tr.lane[1]->mod[0];
    CHECK(first < -0.4f && second > 0.4f);
  }
  {  // everything round-trips through a project
    std::string err;
    engine::Engine a;
    four_sounds(a);
    {
      auto g = a.lock();
      auto& st = a.track(1).pattern.rows[0][5];
      st.on = true; st.note = 3; st.gate = 9; st.prob = 40; st.cond = 7; st.micro = -5; st.ratchet = 3; st.shape = 3; st.chord = {7, 10, engine::kNoNote};
      a.track(1).pattern.length = 48; a.track(1).pattern.speed = 4; a.track(1).pattern.swing = 62;
      a.track(1).pattern.set_lock(5, 2, 3, -1, 0.25f);
      a.track(3).mods[1].type = engine::Modulator::Seq; a.track(3).mods[1].seq_len = 7; a.track(3).mods[1].glide = 0.5f; a.track(3).mods[1].steps[6] = 0.125f;
      g.unlock(); CHECK(files::save_project(a, "SEQ", &err)); g.lock();
    }
    engine::Engine b;
    four_sounds(b);
    auto g = b.lock();
    CHECK(files::load_project(b, "SEQ", &err));
    const auto& st = b.track(1).pattern.rows[0][5];
    CHECK(st.on && st.note == 3 && st.gate == 9 && st.prob == 40 && st.cond == 7 && st.micro == -5 && st.ratchet == 3 && st.shape == 3 && st.chord[1] == 10);
    CHECK(b.track(1).pattern.length == 48 && b.track(1).pattern.speed == 4 && std::fabs(b.track(1).pattern.swing - 62) < 1e-3f);
    CHECK(b.track(1).pattern.find_lock(5, 2, 3, -1) && std::fabs(b.track(1).pattern.find_lock(5, 2, 3, -1)->value - 0.25f) < 1e-4f);
    const auto& md = b.track(3).mods[1];
    CHECK(md.type == engine::Modulator::Seq && md.seq_len == 7 && std::fabs(md.glide - 0.5f) < 1e-4f && std::fabs(md.steps[6] - 0.125f) < 1e-4f);
  }
  {  // STEPS: a short tap toggles; hold + knob locks the focused device and doesn't toggle; B1 pages
    Rig r;
    r.app.start();
    r.send(join({tap(Button::Sample), down(Button::PadBank), pad(2), up(Button::PadBank)}));  // track 2
    r.send(join({tap(Button::Sample), tap(Button::Seq)}));
    CHECK(r.app.view() == View::Step);
    { auto g = r.e.lock(); r.e.track(1).pattern = engine::Pattern{}; r.e.track(1).pattern.length = 32; }
    r.send(pad(3), 10);
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][2].on); }
    r.send({0x99, surface::kPadNotes[4], 100}, 10);         // hold step 5
    r.send({0xB0, 16, 20}, 10); r.send({0xB0, 16, 90}, 10);  // turn K1
    r.send({0x89, surface::kPadNotes[4], 0}, 700);
    { auto g = r.e.lock(); CHECK(!r.e.track(1).pattern.rows[0][4].on && r.e.track(1).pattern.has_locks(4)); }
    r.send(down(Button::EncoderPush));                         // hold the push: LOCK on the selected step (5), no pad
    r.send({0xB0, 17, 10}, 10); r.send({0xB0, 17, 80}, 10);
    r.send(up(Button::EncoderPush));
    { auto g = r.e.lock(); int locks = 0; for (const auto& l : r.e.track(1).pattern.locks[4]) locks += l.pos >= 0; CHECK(locks == 2); }
    r.send(tap(Button::Plus));                                 // +: the next 16 steps
    r.send(pad(1), 10);
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][16].on); }
    r.send(join({tap(Button::Sample), down(Button::PadBank), pad(3), up(Button::PadBank)}));  // track 3 → STREAM, then STEP says it runs free
    { auto g = r.e.lock(); r.e.replace(2, 0, "stream"); }
    r.send(join({tap(Button::Sample), tap(Button::Seq)}));
    r.send(pad(1), 10);
    CHECK(r.app.overlay().find("RUNS FREE") != std::string::npos);
  }
}

void test_temp_and_lists() {
  const Classic four;
  {  // TEMP FADE: turning TEMP off glides back over the set time instead of jumping
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto* d = e.track(1).lane[1].get();
    d->set(0, 0.2f);
    e.temp_fade = 3;  // 1 bar
    e.store_temp();
    d->set(0, 1.0f);
    e.recall_temp();
    CHECK(e.temp_fading());
    g.unlock();
    float l[dsp::kBlock], r[dsp::kBlock];
    const int bar = static_cast<int>(4 * 60.0 / 92.0 * dsp::kSr / dsp::kBlock);
    for (int k = 0; k < bar / 2; ++k) e.render(l, r, nullptr, nullptr, dsp::kBlock);
    g.lock();
    CHECK(d->get(0) > 0.45f && d->get(0) < 0.75f);  // about halfway
    g.unlock();
    for (int k = 0; k < bar; ++k) e.render(l, r, nullptr, nullptr, dsp::kBlock);
    g.lock();
    CHECK(!e.temp_fading() && std::fabs(d->get(0) - 0.2f) < 1e-3f);
  }
  {  // TEMP is PERFORM's B2: hold + ENCODER sets the fade and doesn't toggle; a tap toggles
    Rig r;
    r.app.start();
    r.send(tap(Button::PadFx));
    r.send(down(Button::B2), 10);
    r.send({0xB0, 100, 0x01}, 10); r.send({0xB0, 100, 0x01}, 10);
    r.send(up(Button::B2), 10);
    { auto g = r.e.lock(); CHECK(r.e.temp_fade == 2); }
    CHECK(r.app.overlay().find("TEMP FADE") != std::string::npos);
    r.send(tap(Button::B2), 10);
    CHECK(r.app.overlay().find("TEMP ON") != std::string::npos);
  }
  {  // the fader scrolls the PROJECT list
    Rig r;
    r.app.start();
    r.send(join({down(Button::Shift), pad(16), up(Button::Shift)}));
    CHECK(r.app.view() == View::Project);
    r.send({0xB0, 20, 127}, 10);
    auto m = r.app.model();
    CHECK(m.index > 0 || m.items.size() <= 1);
  }
}

void test_add_after() {
  const Classic four;
  // + ADD places the effect straight after the selected device; mappings and locks after it move up
  engine::Engine e;
  four_sounds(e);
  auto g = e.lock();
  auto& tr = e.track(1);  // LATTICE, GRAINS, RESONATOR
  two_left(e, 1);
  tr.mods[0].targets[0] = {1, 0, 0.5f};
  tr.pattern.set_lock(3, 2, 1, -1, 0.4f);
  CHECK(e.add(1, "comb", 1));
  CHECK(tr.lane[1]->id() == "comb" && tr.lane[2]->id() == "grains");
  CHECK(tr.mods[0].targets[0].pos == 2 && tr.pattern.find_lock(3, 3, 1, -1));
  CHECK(e.add(1, "plate") && !e.add(1, "eq") && e.remove(1, 3) && e.remove(1, 3) && e.add(1, "eq") && tr.lane.back()->id() == "eq");  // no position: the end, as before
  g.unlock();
  Rig r;
  r.app.start();
  r.send(join({tap(Button::Sample), down(Button::PadBank), pad(2), up(Button::PadBank)}));
  { auto gg = r.e.lock(); two_left(r.e, 1); }
  r.send(tap(Button::KnobFx), 10);
  r.send(slot_pad(1), 10);   // LATTICE selected
  r.send(slot_pad(4), 10);   // the pad after the chain: add
  r.send(tap(Button::B3), 10);
  { auto gg = r.e.lock(); CHECK(r.e.track(1).lane.size() == 4 && engine::Engine::sequenced(r.e.track(1).lane[0].get()) && r.e.track(1).lane[2]->id() == "grains"); }
  CHECK(r.app.pos() == 1);
}

void test_resample() {
  // RESAMPLE: a LOOPER records another track (before its fader) or the main mix instead of the input
  engine::Engine e;
  four_sounds(e);
  auto g = e.lock();
  CHECK(engine::rec_from_name(0) == "INPUT" && engine::rec_from_name(2) == "TRACK 2" && engine::rec_from_name(5) == "MAIN");
  CHECK(e.replace(2, 0, "looper"));
  e.cycle_rec_from(2);
  CHECK(e.track(2).rec_from == 1);
  e.cycle_rec_from(2); e.cycle_rec_from(2);
  CHECK(e.track(2).rec_from == 4);  // skipped track 3, itself
  e.track(2).rec_from = 2;          // LATTICE on track 2
  e.track(1).mix.mute = true;       // muted still records: the tap is before the fader
  auto* lp = e.track(2).source();
  lp->action(3, true, 1);           // REC
  e.play();
  g.unlock();
  run_beats(e, 6);
  g.lock();
  auto smp = lp->sample();
  double sum = 0;
  if (smp) for (float v : smp->l) sum += static_cast<double>(v) * static_cast<double>(v);
  CHECK(smp && sum > 1e-3);
  std::string err;
  e.track(0).rec_from = engine::kFromMain;
  g.unlock(); CHECK(files::save_project(e, "RS", &err)); g.lock();
  engine::Engine b;
  four_sounds(b);
  auto gb = b.lock();
  CHECK(files::load_project(b, "RS", &err) && b.track(0).rec_from == engine::kFromMain && b.track(2).rec_from == 2 && b.track(1).rec_from == 0);
}

void test_arp() {
  {  // the pattern logic on its own
    engine::Arp a;
    a.on = true; a.mode = 0; a.rate = 2;  // UP, 1/16
    a.hold(7, 0.8f); a.hold(0, 0.8f); a.hold(4, 0.8f);
    std::vector<engine::ArpEvent> ev;
    a.run(0, 1.0, 12, false, ev);
    CHECK(ev.size() == 4 && ev[0].note == 0 && ev[1].note == 4 && ev[2].note == 7 && ev[3].note == 0);
    ev.clear(); a.run(1.0, 1.0, 12, false, ev); CHECK(ev.empty());   // nothing twice
    engine::Arp b; b.mode = 8; b.hold(0, 1); b.hold(4, 1);          // CHORD = note repeat
    ev.clear(); b.run(0, 0.5, 12, false, ev); CHECK(ev.size() == 4);
    engine::Arp c; c.mode = 0; c.octaves = 2; c.hold(0, 1); c.hold(3, 1);
    ev.clear(); c.run(0, 1.0, 19, false, ev);  // 19-EDO: the second octave is +19
    CHECK(ev.size() == 4 && ev[2].note == 19 && ev[3].note == 22);
    engine::Arp d; d.mode = 8; d.hits = 3; d.steps = 8; d.hold(0, 1);  // Euclid 3 of 8
    ev.clear(); d.run(0, 2.0, 12, false, ev); CHECK(ev.size() == 3);
    engine::Arp e; e.mode = 0; e.chord = 3; e.hold(0, 1);              // a MAJ chord on every note
    ev.clear(); e.run(0, 0.25, 12, false, ev); CHECK(ev.size() == 3 && ev[1].note == 4 && ev[2].note == 7);
    engine::Arp f; f.mode = 4; f.random = 100; f.loop = 2; f.hold(0, 1); f.hold(1, 1); f.hold(2, 1);  // LOOP repeats the random choices
    std::vector<engine::ArpEvent> one, two;
    f.run(0, 1.0, 12, true, one); f.run(1.0, 2.0, 12, true, two);
    bool same = one.size() == two.size();
    for (size_t i = 0; same && i < one.size(); ++i) same = one[i].note == two[i].note;
    CHECK(same);
    engine::Arp g; g.latch = true; g.hold(0, 1); g.release(0); CHECK(g.held() == 1);
    g.hold(5, 1); CHECK(g.held() == 1);  // a new chord after letting go replaces the latched one
    engine::Arp h; h.hold(0, 1); h.release(0); CHECK(h.held() == 0);
    h.hold(3, 1); h.hold(3, 1); h.release(3); CHECK(h.held() == 1);  // a key and a step on the same note: still held
    h.release(3); CHECK(h.held() == 0);
  }
  {  // through the engine: held keys play on the free clock while stopped; the sequencer feeds it while playing
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& a = e.track(1).arp;
    a.on = true; a.mode = 0;
    e.note_on(1, 0, 0.9f);
    CHECK(a.held() == 1);
    g.unlock();
    run_beats(e, 0.01);  // stopped: beat doesn't move, so run periods instead
    float l[dsp::kBlock], r[dsp::kBlock];
    for (int k = 0; k < 200; ++k) e.render(l, r, nullptr, nullptr, dsp::kBlock);
    g.lock();
    CHECK(a.last_step() > 0);
    e.note_off(1, 0);
    CHECK(a.held() == 0);
    std::string err;
    a.mode = 5; a.hits = 5; a.steps = 13; a.loop = 3; a.latch = true;
    g.unlock(); CHECK(files::save_project(e, "ARP", &err)); g.lock();
    engine::Engine b;
    four_sounds(b);
    auto gb = b.lock();
    CHECK(files::load_project(b, "ARP", &err));
    const auto& ba = b.track(1).arp;
    CHECK(ba.on && ba.latch && ba.mode == 5 && ba.hits == 5 && ba.steps == 13 && ba.loop == 3 && !b.track(0).arp.on);
  }
}

// GEN on every kind of engine: heard, not only counted.
void test_gen_engines() {
  std::vector<std::string> ids = {"strike", "lattice", "wavetable", "swarm", "sampler", "stretch"};
  { auto& lib = modules::Library::get(); lib.add("gen-try.syn", "name GENTRY\nwave = saw(note)\nout = wave * envelope(5, 400, 60, 200) * hit\n"); for (const auto& e : lib.entries()) if (e.module && e.module->synth) { ids.push_back(e.module->spec.id); break; } }
  CHECK(ids.size() == 7);  // and a synth from a file
  for (const auto& id : ids) {
    Rig r;
    { auto g = r.e.lock(); CHECK(r.e.replace(0, 0, id)); r.e.track(0).pattern = engine::Pattern{};
      if (r.e.track(0).source()->uses_sample()) { auto a = std::make_shared<dsp::Sample>(); for (int i = 0; i < 44100; ++i) a->l.push_back(0.5f * std::sin(static_cast<float>(i) * 0.05f)); a->r = a->l; r.e.track(0).source()->set_sample(a); } }
    r.app.start(); r.send(tap(Button::Seq)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)})); r.send(tap(Button::B3));  // NEW starts it as well
    CHECK(r.app.model().right == "ON");
    r.send(tap(Button::Play));
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); float loudest = 0; int said = 0;
    for (int k = 0; k < 1500; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); { auto g = r.e.lock(); for (float x : r.e.track(0).out_l) loudest = std::max(loudest, std::fabs(x)); } }
    { auto g = r.e.lock(); for (const auto& x : r.e.track(0).gen.played()) said += x.k >= 0; }
    if (loudest <= 0.01f || said < 5) std::printf("moved: GEN on %s: peak %.3f, %d notes\n", id.c_str(), static_cast<double>(loudest), said);
    CHECK(loudest > 0.01f && said >= 5);
    // every named setting does something, on each page
    const auto m = r.app.model(); CHECK(!m.rows[0][0].label.empty());
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)})); CHECK(r.app.model().view == "ALL STEPS");  // PRINT
    { auto g = r.e.lock(); CHECK(r.e.has_steps(r.e.track(0)) && !r.e.track(0).gen.on()); }
  }
  // drums: each kind is a beat, and a different one
  std::set<std::string> kinds;
  for (int st = 0; st < 5; ++st) {
    engine::Gen g; g.v[0] = engine::kGenReplace; g.v[8] = st; g.v[2] = 5;
    std::array<int, 8> n{}; std::string print;
    for (int k = 0; k < 64; ++k) { const auto s = g.at(k, 8, true); bool hh = false, ho = false; for (int j = 0; j < s.nnotes; ++j) { const int d = s.notes[static_cast<size_t>(j)] & 7; ++n[static_cast<size_t>(d)]; hh |= d == 4; ho |= d == 5; if (k < 16) print += static_cast<char>('a' + d); } CHECK(!(hh && ho)); if (k < 16) print += '.'; }
    CHECK(n[0] >= 4 && n[1] + n[6] + n[3] >= 4 && n[4] + n[5] >= 8);  // a kick, something back at it, and hats
    { const auto s = g.at(0, 8, true); bool kick = false; for (int j = 0; j < s.nnotes; ++j) kick |= (s.notes[static_cast<size_t>(j)] & 7) == 0; CHECK(kick); }
    kinds.insert(print);
    int was = 0;
    for (int busy : {0, 2, 5, 9, 13, 16}) { g.v[2] = busy; int c = 0; for (int k = 0; k < 64; ++k) c += g.at(k, 8, true).nnotes; CHECK(c >= was && (busy != 0 || c == 0)); was = c; }  // busier is never less
    g.v[2] = 7; int diff = 0; for (uint32_t sd = 2; sd < 12; ++sd) { auto one = g; one.seed = sd; bool d = false; for (int k = 0; k < 64; ++k) d |= one.at(k, 8, true).notes != g.at(k, 8, true).notes; diff += d; } CHECK(diff >= 7);  // NEW is another
  }
  CHECK(kinds.size() == 5);
  {  // JOIN on drums goes around mine: my snare on 1 doesn't take the kick's place
    engine::Pattern p; p.rows[1][0].on = true; engine::GenStep s; s.notes = {0, 1, 4}; s.nnotes = 3; s.hit = true;
    CHECK(engine::Engine::beside(p, 0, s) && s.nnotes == 2 && s.notes[0] == 0 && s.notes[1] == 4);
  }
}

// NOTE REPEAT and GEN, as someone meets them: press it, play, and hear it.
void test_first_time() {
  const Classic four;
  auto on = [](int p) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100}; };
  auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  auto go = [](Rig& r, double secs) { std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); float pk = 0; for (int k = 0; k < static_cast<int>(secs * 44100 / dsp::kBlock); ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) pk = std::max(pk, std::fabs(x)); if (k % 8 == 0) r.send({}, 23); } return pk; };
  for (const char* id : {"lattice", "wavetable", "swarm", "strike", "sampler"}) {
    {
      Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern = engine::Pattern{}; if (std::string(id) == "sampler") { auto a = std::make_shared<dsp::Sample>(); for (int i = 0; i < 44100; ++i) a->l.push_back(0.5f * std::sin(static_cast<float>(i) * 0.05f)); a->r = a->l; r.e.track(0).source()->set_sample(a); } } r.app.start();
      r.send(tap(Button::NoteRepeat));
      const bool drums = std::string(id) == "strike";
      CHECK(r.app.model().rows[0][0].value == (drums ? "CHORD" : "UP"));
      r.send(join({on(1), off(1)})); CHECK(go(r, 0.12) > 0.005f);           // a tap plays, straight away, stopped or not
      go(r, 6); CHECK(go(r, 0.5) < 0.02f);                                    // and once
      { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.busy()); }
      r.send(join({on(1), on(3), on(5)})); go(r, 1.2);
      { auto g = r.e.lock(); std::set<int> notes; std::set<int64_t> steps; int n = 0; for (const auto& p : r.e.track(0).arp.played()) if (p.k >= 0) { notes.insert(p.note); steps.insert(p.k); ++n; } CHECK(notes.size() == 3 && n >= 6); if (!drums) CHECK(static_cast<int>(steps.size()) + 3 >= n); }  // one at a time, all three
      r.send(join({off(1), off(3), off(5)}), 20); go(r, 1); { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.busy()); }
      r.send(tap(Button::Play)); r.send(join({on(2), off(2)})); CHECK(go(r, 0.5) > 0.005f); r.send(tap(Button::Stop));
      for (int v = 0; v <= 127; ++v) r.send({0xB0, 16, static_cast<uint8_t>(v)});  // MODE by hand stays as I set it
      const auto mode = r.app.model().rows[0][0].value; r.send(tap(Button::NoteRepeat)); r.send(tap(Button::NoteRepeat)); CHECK(r.app.model().rows[0][0].value == mode);
    }
    {
      Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern = engine::Pattern{}; } r.app.start();
      r.send(tap(Button::Seq)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
      CHECK(r.app.model().view == "GEN" && r.app.model().right == "OFF" && r.app.model().acts_wide.find("TURN ANY KNOB") != std::string::npos);
      { auto g = r.e.lock(); CHECK(!r.e.track(0).gen.on()); }                    // opening it changes nothing
      for (int v = 60; v < 80; ++v) r.send({0xB0, 18, static_cast<uint8_t>(v)});  // touching it does
      CHECK(r.app.model().right == "ON"); r.send(tap(Button::Play));
      go(r, 2); { auto g = r.e.lock(); int n = 0; for (const auto& p : r.e.track(0).gen.played()) n += p.k >= 0; CHECK(n >= 3); }
      r.send(tap(Button::B1)); CHECK(r.app.model().page.rfind(std::string(id) == "strike" ? "1/" : "2/", 0) == 0);  /* drums have one page of NOTES */ r.send(tap(Button::B1)); CHECK(r.app.model().page.rfind("1/", 0) == 0);
      for (int v = 80; v >= 0; --v) r.send({0xB0, 16, static_cast<uint8_t>(v)});
      CHECK(r.app.model().right == "OFF");                                       // MODE turns it off, and it stays off
      r.send(tap(Button::Seq)); CHECK(r.app.model().view == "ALL STEPS");
    }
  }
}

void test_zoom() {
  engine::Engine e;
  four_sounds(e);
  auto g = e.lock();
  CHECK(e.replace(2, 0, "sampler"));
  auto* d = e.track(2).source();
  d->set(params::param_index(d->spec(), "START"), 0.5f);
  dsp::Visual v;
  v.zoom = 4;
  d->visual(v);
  CHECK(std::fabs(v.view_lo - 0.375f) < 1e-3f && std::fabs(v.view_hi - 0.625f) < 1e-3f);  // a quarter, centred on START
  d->set(params::param_index(d->spec(), "START"), 0.0f);
  dsp::Visual w; w.zoom = 8; d->visual(w);
  CHECK(w.view_lo == 0.0f && std::fabs(w.view_hi - 0.125f) < 1e-3f);  // kept inside the sample
  dsp::Visual full; d->visual(full);
  CHECK(full.view_lo == 0.0f && full.view_hi == 1.0f);
}

// A sine WAV on the (simulated) card, seconds long, at a given rate.
std::string write_tone(const std::string& name, double seconds, int rate) {
  std::filesystem::create_directories(files::samples_dir());
  const std::string path = files::samples_dir() + "/" + name;
  const auto n = static_cast<size_t>(seconds * rate);
  std::vector<float> l(n), r(n);
  for (size_t i = 0; i < n; ++i) l[i] = r[i] = 0.5f * std::sin(6.2831853f * 220.0f * static_cast<float>(i) / static_cast<float>(rate));
  std::string err;
  files::save_wav(path, l, r, &err);
  if (rate != 44100) {  // patch the header's rate so it reads as a different-rate file
    std::FILE* f = std::fopen(path.c_str(), "r+b");
    uint8_t b[4] = {static_cast<uint8_t>(rate), static_cast<uint8_t>(rate >> 8), static_cast<uint8_t>(rate >> 16), 0};
    std::fseek(f, 24, SEEK_SET); std::fwrite(b, 1, 4, f);
    uint32_t bpsec = static_cast<uint32_t>(rate) * 4; uint8_t c[4] = {static_cast<uint8_t>(bpsec), static_cast<uint8_t>(bpsec >> 8), static_cast<uint8_t>(bpsec >> 16), static_cast<uint8_t>(bpsec >> 24)};
    std::fwrite(c, 1, 4, f);
    std::fclose(f);
  }
  return path;
}

void test_loading() {
  {  // copy on write: a loaded sample is played in place; the first write copies it, once
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    CHECK(e.replace(2, 0, "stream"));
    auto* d = e.track(2).source();
    auto smp = std::make_shared<dsp::Sample>();
    smp->l.assign(44100, 0.25f); smp->r.assign(44100, 0.25f);
    dsp::SamplePtr shared = smp;
    d->set_sample(shared);
    CHECK(d->memory_bytes() == 44100 * 8);   // one copy, not two
    CHECK(d->sample() == shared);            // the same sample, untouched
    d->action(3, true, 1);                   // RECORD: now it copies
    CHECK(d->recording() && d->memory_bytes() == 44100 * 16);
    dsp::Ctx c{};
    float in[dsp::kBlock], l[dsp::kBlock] = {}, r[dsp::kBlock] = {};
    for (float& x : in) x = 0.5f;
    c.frames = dsp::kBlock; c.in_l = in; c.in_r = in; c.bpm = 120;
    d->process(l, r, dsp::kBlock, c);
    CHECK(smp->l[10] == 0.25f);              // the shared sample never changed
  }
  {  // the memory budget: a load that won't fit says so, with how much is free
    auto got = files::prepare_sample(write_tone("one.wav", 2.0, 44100), false, 1000);
    CHECK(!got.sample && !got.disk && got.error.find("MB FREE") != std::string::npos);
    auto ok = files::prepare_sample(files::samples_dir() + "/one.wav", false, files::kMemoryBudget);
    CHECK(ok.sample && ok.sample->frames() == 88200);
  }
  {  // a long file on STREAM plays from the card: converted from 48 kHz, looped, never in memory
    const std::string path = write_tone("long.wav", files::kCardSeconds + 2.0, 48000);
    files::WavInfo info;
    CHECK(files::probe_wav(path, &info, nullptr) && info.rate == 48000 && info.seconds() > files::kCardSeconds);
    auto got = files::prepare_sample(path, true, files::kMemoryBudget);
    CHECK(got.disk && !got.sample && got.disk->frames() == info.frames_44k());
    auto on_other = files::prepare_sample(path, false, files::kMemoryBudget);
    CHECK(on_other.sample && !on_other.disk);  // other engines load it into memory, when it fits
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    CHECK(e.replace(2, 0, "stream"));
    auto* d = e.track(2).source();
    CHECK(d->set_disk(got.disk) && d->memory_bytes() == 0);
    for (int k = 0; k < 400 && !static_cast<files::DiskStream*>(got.disk.get())->ready(); ++k) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    dsp::Ctx c{};
    c.frames = dsp::kBlock; c.bpm = 120;
    float l[dsp::kBlock] = {}, r[dsp::kBlock] = {};
    double energy = 0;
    for (int k = 0; k < 40; ++k) {
      std::fill(l, l + dsp::kBlock, 0.0f); std::fill(r, r + dsp::kBlock, 0.0f);
      d->process(l, r, dsp::kBlock, c);
      for (float x : l) energy += static_cast<double>(x) * x;
    }
    CHECK(energy > 1.0);                     // the tone came through
    d->action(3, true, 1);
    CHECK(!d->recording());                  // no recording from the card
    CHECK(d->sample() && d->sample()->path == path && d->sample()->frames() == 0);  // projects keep just the path
    std::string err;
    g.unlock(); CHECK(files::save_project(e, "CARD", &err)); g.lock();
    engine::Engine b;
    four_sounds(b);
    auto gb = b.lock();
    CHECK(files::load_project(b, "CARD", &err) && b.track(2).source()->disk() && b.track(2).source()->disk()->path() == path);
  }
}

void test_looper_limit() {
  auto looper = [](engine::Engine& e) {
    e.replace(2, 0, "looper");
    auto* lp = dynamic_cast<dsp::Looper*>(e.track(2).source());
    lp->set_sample(nullptr);  // empty, so REC records a new loop
    return lp;
  };
  auto set = [](dsp::Device* d, const char* label, float real) { int i = params::param_index(d->spec(), label); d->set(i, params::to_norm(d->spec().params[i], real)); };
  auto set_name = [](dsp::Device* d, const char* label, const char* name) {
    int i = params::param_index(d->spec(), label);
    const auto& ps = d->spec().params[i];
    for (int k = 0; k < ps.count; ++k) if (std::string(ps.names[k]) == name) d->set(i, params::to_norm(ps, static_cast<float>(k)));
  };
  dsp::Ctx c{};
  float l[dsp::kBlock] = {}, r[dsp::kBlock] = {};
  c.frames = dsp::kBlock;
  {  // TAPE (default 30 s) caps a LENGTH that would run longer: 4 bars at 20 BPM is 48 s
    engine::Engine e;
    four_sounds(e); auto g = e.lock();
    auto* lp = looper(e);
    CHECK(std::fabs(lp->tape_seconds() - 30.0) < 0.5);
    lp->action(3, true, 1);
    c.bpm = 20; lp->process(l, r, dsp::kBlock, c);
    CHECK(lp->capped() && lp->memory_bytes() == static_cast<size_t>(30.0 * dsp::kSr) * 8);
    dsp::Visual v; lp->visual(v);
    CHECK(v.flags & 128);
  }
  {  // TAPE up to 6 minutes: 64 bars at 60 BPM is 256 s, and it fits
    engine::Engine e;
    four_sounds(e); auto g = e.lock();
    auto* lp = looper(e);
    set(lp, "TAPE", 360); set_name(lp, "LENGTH", "64/1");
    CHECK(std::fabs(lp->tape_seconds() - 360.0) < 1.0);
    CHECK(params::format(lp->spec().params[params::param_index(lp->spec(), "TAPE")], params::to_norm(lp->spec().params[params::param_index(lp->spec(), "TAPE")], 360)) == "6:00");
    CHECK(std::fabs(lp->planned_seconds(60) - 256.0) < 0.5);
    lp->action(3, true, 1);
    c.bpm = 60; lp->process(l, r, dsp::kBlock, c);
    CHECK(!lp->capped() && lp->memory_bytes() == static_cast<size_t>(256.0 * dsp::kSr) * 8);
  }
  {  // FREE: the second REC sets the loop's length, and the unused tape is given back
    engine::Engine e;
    four_sounds(e); auto g = e.lock();
    auto* lp = looper(e);
    set(lp, "TAPE", 120); set_name(lp, "LENGTH", "FREE");
    CHECK(lp->free_length());
    lp->action(3, true, 1);
    c.bpm = 120;
    const int periods = static_cast<int>(2.0 * dsp::kSr / dsp::kBlock);  // 2 seconds
    for (int k = 0; k < periods; ++k) lp->process(l, r, dsp::kBlock, c);
    CHECK(lp->recording() && std::fabs(lp->recorded_seconds() - 2.0) < 0.05);
    lp->action(3, true, 1);
    CHECK(!lp->recording() && lp->memory_bytes() == static_cast<size_t>(periods) * dsp::kBlock * 8);
  }
  {  // loading: a 40 s file into a LOOPER with TAPE 30 keeps its first 30 s; raise TAPE and it all fits
    const std::string path = write_tone("forty.wav", 40.0, 44100);
    auto got = files::prepare_sample(path, false, files::kMemoryBudget, 30.0);
    CHECK(got.sample && got.trimmed && got.sample->frames() == static_cast<size_t>(30 * 44100));
    auto whole = files::prepare_sample(path, false, files::kMemoryBudget, 360.0);
    CHECK(whole.sample && !whole.trimmed && whole.sample->frames() == static_cast<size_t>(40 * 44100));
  }
}

void test_stream_takes() {
  // STREAM records a take to the card: open-ended, finished into a proper WAV, then played back
  Rig rg;
  auto& e = rg.e;
  rg.app.start();
  {
    auto g = e.lock();
    e.replace(2, 0, "stream");
    e.track(2).source()->set_sample(nullptr);
  }
  rg.send(join({tap(Button::Sample), down(Button::PadBank), pad(3), up(Button::PadBank)}));  // track 3, Track view
  rg.send(join({tap(Button::SampleRecord), pad(3)}));  // RECORD, then track 3's pad
  CHECK(rg.app.overlay().find("RECORDING TO THE CARD") != std::string::npos);
  auto* st = dynamic_cast<dsp::Stream*>(e.track(2).source());
  { auto g = e.lock(); CHECK(st && st->card_recording() && st->memory_bytes() == 0); }
  float in[dsp::kBlock], l[dsp::kBlock], r[dsp::kBlock];
  for (int i = 0; i < dsp::kBlock; ++i) in[i] = 0.25f * std::sin(static_cast<float>(i) * 0.1f);
  const int periods = static_cast<int>(3.0 * dsp::kSr / dsp::kBlock);  // 3 seconds
  for (int k = 0; k < periods; ++k) e.render(l, r, in, in, dsp::kBlock);
  rg.send(pad(3));                                     // tap it again to stop
  const std::string said = rg.app.overlay();
  CHECK(said.find("TAKE 0:0") != std::string::npos && said.find("SAVED AS TAKE-T3-") != std::string::npos);
  { auto g = e.lock(); CHECK(!st->card_recording()); }
  const std::string path = files::sd_root() + "/MAGPIE/samples/" + said.substr(said.find("TAKE-T3-"));
  files::WavInfo info;
  CHECK(files::probe_wav(path, &info, nullptr) && info.bits == 24 && info.channels == 2 && std::fabs(info.seconds() - 3.0) < 0.05);
  auto back = files::load_wav(path, nullptr);
  CHECK(back && std::fabs(back->l[100] - 0.25f * std::sin(100 * 0.1f)) < 1e-4f);  // what went in came back
  { auto g = e.lock(); CHECK(st->sample() && st->memory_bytes() == back->frames() * 8); }  // under a minute: it plays from memory
  // a take over a minute comes back playing from the card, as long as you like
  { auto g = e.lock(); st->set_sample(nullptr); }
  rg.send(pad(3));                                     // still on RECORD: tap track 3 again
  for (int k = 0; k < static_cast<int>(61.0 * dsp::kSr / dsp::kBlock); ++k) { e.render(l, r, in, in, dsp::kBlock); if (k % 300 == 299) std::this_thread::sleep_for(std::chrono::milliseconds(60)); }  // no faster than a disk here can write
  rg.send(tap(Button::SampleRecord));                  // SAMPLE RECORD stops a take on the focused track too
  CHECK(rg.app.overlay().find("TAKE 1:0") != std::string::npos);
  { auto g = e.lock(); CHECK(st->disk() && st->memory_bytes() == 0 && st->disk()->frames() > 61 * 44100 - 200); }
}

void test_gen() {
  using engine::Gen;
  {  // the Euclidean rhythm: 3 over 8 lands on 0, 3, 6; ROTATE moves it
    Gen g; g.v[0] = engine::kGenReplace; g.v[1] = 8; g.v[2] = 3; g.v[3] = 0;
    std::string hits;
    for (int k = 0; k < 8; ++k) hits += g.pulse(k) ? 'x' : '.';
    CHECK(hits == "x..x..x.");
    g.v[3] = 1; hits.clear();
    for (int k = 0; k < 8; ++k) hits += g.pulse(k) ? 'x' : '.';
    CHECK(hits == ".x..x..x");
  }
  {  // deterministic per step, so it can be asked twice; LOOP repeats random choices
    Gen g; g.v[0] = engine::kGenReplace; g.v[1] = 8; g.v[2] = 8; g.v[21] = 100;  // RANDOM 100%
    auto a = g.at(5, 12, false), b = g.at(5, 12, false);
    CHECK(a.hit && a.nnotes == b.nnotes && a.notes[0] == b.notes[0]);
    g.v[23] = 1;  // LOOP every cycle
    bool same = true;
    for (int k = 0; k < 8; ++k) same &= g.at(k, 12, false).notes[0] == g.at(k + 8, 12, false).notes[0];
    CHECK(same);
    g.v[23] = 0;
    bool differ = false;
    for (int k = 0; k < 8; ++k) differ |= g.at(k, 12, false).notes[0] != g.at(k + 64, 12, false).notes[0];
    CHECK(differ);
    Gen h = g; h.seed = 2;  // NEW: the same rules, another sequence
    bool reseeded = false;
    for (int k = 0; k < 16; ++k) reseeded |= g.at(k + 64, 12, false).notes[0] != h.at(k + 64, 12, false).notes[0];
    CHECK(reseeded);
  }
  {  // a MAJ chord in 19-EDO, as a CHORD: 0, 6, 11 degrees
    Gen g; g.v[0] = engine::kGenReplace; g.v[1] = 4; g.v[2] = 4; g.v[5] = 3; g.v[8] = 0; g.v[9] = 0;
    auto s = g.at(0, 19, false);
    CHECK(s.hit && s.nnotes == 3 && s.notes[0] == 0 && s.notes[1] == 6 && s.notes[2] == 11);
    g.v[8] = 2;  // UP through the chord, one note per pulse
    CHECK(g.at(1, 19, false).nnotes == 1 && g.at(1, 19, false).notes[0] == 6 && g.at(2, 19, false).notes[0] == 11 && g.at(3, 19, false).notes[0] == 19);
  }
  {  // MODE as a boolean
    using engine::gen_mix;
    CHECK(gen_mix(engine::kGenOff, true, true).steps && !gen_mix(engine::kGenOff, false, true).gen);
    CHECK(gen_mix(engine::kGenJoin, true, true).steps && !gen_mix(engine::kGenJoin, true, true).gen && gen_mix(engine::kGenJoin, false, true).gen);
    CHECK(!gen_mix(engine::kGenReplace, true, true).steps && gen_mix(engine::kGenReplace, true, true).gen);
    CHECK(gen_mix(engine::kGenAnd, true, true).steps && !gen_mix(engine::kGenAnd, true, false).steps && !gen_mix(engine::kGenAnd, false, true).gen);
    CHECK(!gen_mix(engine::kGenXor, true, true).steps && !gen_mix(engine::kGenXor, true, true).gen && gen_mix(engine::kGenXor, false, true).gen && gen_mix(engine::kGenXor, true, false).steps);
    CHECK(!gen_mix(engine::kGenMask, true, true).steps && gen_mix(engine::kGenMask, true, false).steps && !gen_mix(engine::kGenMask, false, true).gen);
  }
  {  // locks: a GEN setting for one step; GEN locks never move with the lane
    Gen g; g.v[0] = engine::kGenReplace; g.v[1] = 8; g.v[2] = 0;
    CHECK(!g.pulse(0));
    g.set_lock(2, Gen::to01(2, 8));
    CHECK(g.pulse(0) && g.get(2) == 8);
    g.clear_locks();
    CHECK(!g.pulse(0));
    engine::Pattern p;
    p.set_lock(3, engine::kGenPos, 2, -1, 0.5f);
    p.removed_pos(1); p.inserted_pos(1);
    CHECK(p.find_lock(3, engine::kGenPos, 2, -1));
  }
  {  // through the engine: REPLACE plays GEN's notes; MASK never does
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 4; tr.gen.v[2] = 4;
    e.play();
    g.unlock();
    run_beats(e, 2.0);
    g.lock();
    int played = 0;
    for (const auto& p : tr.gen.played()) played += p.k >= 0;
    CHECK(played >= 6);
    e.stop();
    engine::Engine m;
    four_sounds(m);
    auto gm = m.lock();
    m.track(1).gen.v[0] = engine::kGenMask; m.track(1).gen.v[1] = 4; m.track(1).gen.v[2] = 4;
    m.play();
    gm.unlock();
    run_beats(m, 2.0);
    gm.lock();
    int none = 0;
    for (const auto& p : m.track(1).gen.played()) none += p.k >= 0;
    CHECK(none == 0);
    std::string err;
    tr.gen.seed = 7; tr.gen.v[10] = 4;
    g.unlock(); CHECK(files::save_project(e, "GEN", &err)); g.lock();
    engine::Engine b;
    four_sounds(b);
    auto gb = b.lock();
    CHECK(files::load_project(b, "GEN", &err) && b.track(1).gen.v[0] == engine::kGenReplace && b.track(1).gen.seed == 7 && b.track(1).gen.v[10] == 4 && !b.track(0).gen.on());
  }
  {  // STEP view: B2 opens GEN; K2 sets STEPS; holding a step and turning a knob locks it
    Rig r;
    r.app.start();
    r.send(join({tap(Button::Sample), down(Button::PadBank), pad(2), up(Button::PadBank)}));
    r.send(join({tap(Button::Sample), tap(Button::Seq)}));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    CHECK(r.app.model().view == "GEN");
    r.send({0xB0, 17, 0}, 10); r.send({0xB0, 17, 127}, 10);  // K2: STEPS to 32
    { auto g = r.e.lock(); CHECK(r.e.track(1).gen.v[1] == 32); }
    bool was_on;
    { auto g = r.e.lock(); was_on = r.e.track(1).pattern.rows[0][2].on; }
    r.send({0x99, surface::kPadNotes[2], 100}, 10);           // hold step 3
    r.send({0xB0, 18, 10}, 10); r.send({0xB0, 18, 90}, 10);  // K3: PULSES, as a lock
    r.send({0x89, surface::kPadNotes[2], 0}, 700);
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.find_lock(2, engine::kGenPos, 2, -1)); CHECK(r.e.track(1).pattern.rows[0][2].on == was_on); }
  }
}

void test_gen_print() {
  {  // REPLACE: the printed pass plays the same notes GEN would have, then GEN is off
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    tr.pattern = engine::Pattern{};
    tr.pattern.rows[0][1].on = true;  // a hand step REPLACE silences
    tr.pattern.set_lock(1, 0, 0, -1, 0.3f);
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 8; tr.gen.v[2] = 3; tr.gen.v[5] = 3; tr.gen.v[8] = 0;  // MAJ chords
    std::array<engine::GenStep, 16> want;
    for (int i = 0; i < 16; ++i) want[static_cast<size_t>(i)] = tr.gen.at(i, magpie::dsp::degrees_per_period(tr.source()->tuning()), false);
    const int n = e.print_gen(1);
    CHECK(n == 6 && tr.gen.v[0] == engine::kGenOff);
    bool same = true;
    for (int i = 0; i < 16; ++i) {
      const auto& s = tr.pattern.rows[0][static_cast<size_t>(i)];
      const auto& w = want[static_cast<size_t>(i)];
      same &= s.on == w.hit;
      if (w.hit) same &= s.note == w.notes[0] && s.chord[0] == w.notes[1] && s.chord[1] == w.notes[2] && s.shape == engine::kChordRec;
    }
    CHECK(same);
    CHECK(!tr.pattern.has_locks(1));  // the silenced step's lock went with it
  }
  {  // JOIN keeps hand steps where both play; MASK prints holes; GEN locks fold in
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    tr.pattern = engine::Pattern{};
    for (int i = 0; i < 16; ++i) { tr.pattern.rows[0][static_cast<size_t>(i)].on = true; tr.pattern.rows[0][static_cast<size_t>(i)].note = 3; }
    tr.gen.v[0] = engine::kGenMask; tr.gen.v[1] = 4; tr.gen.v[2] = 1;  // pulses on 0, 4, 8, 12
    tr.pattern.set_lock(5, engine::kGenPos, 2, -1, 1.0f);           // step 6: every step a pulse
    CHECK(e.print_gen(1) == 0);
    std::string hits;
    for (int i = 0; i < 16; ++i) hits += tr.pattern.rows[0][static_cast<size_t>(i)].on ? 'x' : '.';
    CHECK(hits == ".xxx..xx.xxx.xxx");
    if (hits != ".xxx..xx.xxx.xxx") std::printf("  mask print: %s\n", hits.c_str());
    CHECK(!tr.pattern.find_lock(5, engine::kGenPos, 2, -1));
    tr.pattern.rows[0][0].on = true; tr.pattern.rows[0][0].note = 3;
    tr.gen.v[0] = engine::kGenJoin;
    e.print_gen(1);
    CHECK(tr.pattern.rows[0][0].note == 3 && tr.pattern.rows[0][4].on && tr.pattern.rows[0][1].note == 3);
  }
  {  // repeats: inside the step a ratchet; longer ones land on later steps with OFFSET
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    tr.pattern = engine::Pattern{};
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 16; tr.gen.v[2] = 1; tr.gen.v[8] = 1; tr.gen.v[9] = 0;
    tr.gen.v[12] = 3; tr.gen.v[13] = 3;  // 3 repeats, 1/4 step apart
    e.print_gen(1);
    CHECK(tr.pattern.rows[0][0].ratchet == 4);
    tr.pattern = engine::Pattern{};
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[13] = 0; tr.gen.v[14] = 2;  // a step apart, +2 each
    e.print_gen(1);
    const auto& r = tr.pattern.rows[0];
    CHECK(r[0].on && r[1].on && r[2].on && r[3].on && !r[4].on && r[1].note == r[0].note + 2 && r[3].note == r[0].note + 6 && r[3].vel < r[0].vel);
  }
  {  // STRIKE: voices become rows, accented voices accented
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(0);
    tr.pattern = engine::Pattern{};
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 8; tr.gen.v[2] = 8; tr.gen.v[17] = 100;
    std::array<engine::GenStep, 8> want;
    for (int i = 0; i < 8; ++i) want[static_cast<size_t>(i)] = tr.gen.at(i, 8, true);
    e.print_gen(0);
    bool ok = true;
    for (int i = 0; i < 8; ++i) {
      const int n = want[static_cast<size_t>(i)].notes[0];
      ok &= tr.pattern.rows[static_cast<size_t>(n & 7)][static_cast<size_t>(i)].on && tr.pattern.rows[static_cast<size_t>(n & 7)][static_cast<size_t>(i)].accent == (n >= 8);
    }
    CHECK(ok);
  }
  {  // on the device: SHIFT + B3 on the GEN page prints, SHIFT + − undoes, SHIFT + + redoes
    Rig r;
    r.app.start();
    r.send(join({tap(Button::Sample), down(Button::PadBank), pad(2), up(Button::PadBank)}));
    { auto g = r.e.lock(); auto& tr = r.e.track(1); tr.pattern = engine::Pattern{}; tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 4; tr.gen.v[2] = 4; }
    r.send(join({tap(Button::Sample), tap(Button::Seq)}));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][0].on && r.e.track(1).pattern.rows[0][15].on && r.e.track(1).gen.v[0] == engine::kGenOff); }
    CHECK(r.app.model().view == "ALL STEPS");
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(!r.e.track(1).pattern.rows[0][0].on && r.e.track(1).gen.v[0] == engine::kGenReplace); }
    r.send(join({down(Button::Shift), tap(Button::Plus), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][0].on && r.e.track(1).gen.v[0] == engine::kGenOff); }
  }
}

// External MIDI: what comes in plays the right track and note, and what goes out says
// what was played.
void test_midi_router() {
  using engine::MidiRouter;
  engine::Engine e;
  four_sounds(e);
  MidiRouter r(e);
  std::vector<midi::Message> got;
  midi::Parser parse([&](const midi::Message& m) { got.push_back(m); });
  auto feed = [&](std::vector<uint8_t> bytes, double at = 0) { got.clear(); parse.feed(bytes); for (auto& m : got) r.receive(m, at); };
  auto drain = [&] { std::vector<uint8_t> out; engine::Engine::MidiOut m; while (e.pop_midi(m)) out.insert(out.end(), m.b, m.b + m.n); return out; };
  auto g = e.lock();
  e.midi.notes_out = 2;  // ALL: the engine says every note it plays, so the mapping shows
  feed({0x90, 38, 100});  // channel 1 → track 1 (STRIKE): 38 is voice 3
  CHECK((drain() == std::vector<uint8_t>{0x90, 38, 100}));
  feed({0x80, 38, 0});
  CHECK((drain() == std::vector<uint8_t>{0x80, 38, 0}));
  feed({0x91, 64, 127});  // channel 2 → track 2 (LATTICE): 60 is the root, so degree 4
  CHECK((drain() == std::vector<uint8_t>{0x91, 64, 127}));
  feed({0x81, 64, 0}); drain();
  feed({0x9F, 60, 100});  // channel 16: nobody listens
  CHECK(drain().empty());
  r.all_to_focus = true; r.focus = 1;  // ALL: any channel plays the focused track
  feed({0x9F, 62, 100});
  CHECK((drain() == std::vector<uint8_t>{0x91, 62, 100}));  // it goes out on the track's own channel
  feed({0x8F, 62, 0}); drain();
  r.all_to_focus = false;
  e.midi.notes_out = 1;  // PLAYED: notes from MIDI aren't echoed, notes from the pads are
  feed({0x90, 36, 100});
  CHECK(drain().empty());
  e.note_on(0, 1, 1.0f);
  CHECK((drain() == std::vector<uint8_t>{0x90, 37, 127}));
  e.note_off(0, 1);
  drain();
  // the mod wheel rides the selected macro; program change cues a scene
  r.macro = 3;
  feed({0xB0, 1, 127});
  CHECK(e.macros()[3].value > 0.99f);
  e.store_scene(4);
  feed({0xC0, 4});
  CHECK(e.cued_scene() == 4 || e.playing_scene() == 4);
  // MIDI LEARN: the setting last turned follows the next controller
  r.arm_learn();
  r.learn_target(1, 0, 2);
  feed({0xB1, 74, 0});
  CHECK(!r.learning() && r.bindings().size() == 1 && !r.last_learned.empty());
  feed({0xB1, 74, 127});
  CHECK(e.track(1).lane[0]->get(2) > 0.99f);
  feed({0xB1, 74, 0});
  CHECK(e.track(1).lane[0]->get(2) < 0.01f);
  // the settings survive a round trip through the card's text
  r.port = 1; r.thru = true; e.midi.channel[2] = 9; e.midi.clock_in = engine::Engine::kSyncClock;
  const std::string text = r.to_text();
  engine::Engine e2;
  MidiRouter r2(e2);
  std::string line;
  for (std::istringstream in(text); std::getline(in, line);) r2.from_text(line);
  CHECK(r2.port == 1 && r2.thru && e2.midi.channel[2] == 9 && e2.midi.clock_in == engine::Engine::kSyncClock && r2.bindings().size() == 1 && r2.bindings()[0].cc == 74);
  // CLOCK IN: tempo from the ticks, and the transport follows START, STOP and CONTINUE
  feed({0xFA});
  CHECK(e.playing());
  for (int i = 0; i < 30; ++i) feed({0xF8}, 1000.0 + i * (60000.0 / 97.0 / 24.0));
  CHECK(std::fabs(e.bpm() - 97.0f) < 0.2f);
  feed({0xFC});
  CHECK(!e.playing());
  feed({0xFB});
  CHECK(e.playing());
  e.stop();
  e.midi.clock_in = 0;
  feed({0xFA});
  CHECK(!e.playing());  // CLOCK IN off: an outside START is ignored
  // CLOCK OUT: START, 24 ticks a beat, STOP
  e.midi.clock_out = engine::Engine::kSyncClock;
  drain();
  e.play();
  g.unlock();
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock);
  for (int b = 0; b < static_cast<int>(dsp::kSr / dsp::kBlock * 0.5) + 2; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
  g.lock();
  e.stop();
  auto out = drain();
  int ticks = 0;
  for (auto b : out) ticks += b == 0xF8;
  CHECK(!out.empty() && out.front() == 0xFA && out.back() == 0xFC);
  const int want = static_cast<int>(e.bpm() / 60.0f * 0.5f * 24);  // half a second of beats
  CHECK(std::abs(ticks - want) <= 3);
}

// The stock firmware's jobs MAGPIE now matches: count-in, continue, the metronome,
// RECALL, Flex Beat, input config, rec quantize, time correct, takeover.
void test_parity() {
  const Classic four;
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  const std::string root = (std::filesystem::temp_directory_path() / "magpie-settings-test").string();
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root + "/MAGPIE");
  setenv("MAGPIE_ROOT", root.c_str(), 1);
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock), il(dsp::kBlock), ir(dsp::kBlock);
  {  // count-in: a bar of clicks before the sequencer moves; CONTINUE keeps the place
    engine::Engine e;
    { auto g = e.lock(); e.play(4); CHECK(e.count_in_left() > 0); }
    for (int b = 0; b < 100; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    { auto g = e.lock(); CHECK(e.beat() < 0.01); e.stop(); }
    { auto g = e.lock(); e.play(); }
    for (int b = 0; b < 200; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    double at;
    { auto g = e.lock(); at = e.beat(); e.stop(); e.resume(); CHECK(e.playing() && std::fabs(e.beat() - at) < 1e-9); e.stop(); }
  }
  {  // the metronome is heard while playing, and not otherwise
    engine::Engine e;
    { auto g = e.lock(); for (int t = 0; t < 4; ++t) e.track(t).mix.mute = true; e.metronome = true; e.play(); }
    float peak = 0;
    for (int b = 0; b < 40; ++b) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float v : l) peak = std::max(peak, std::fabs(v)); }
    CHECK(peak > 0.01f);
  }
  {  // RECALL: what came in lands on a track, leading silence trimmed; INPUT CONFIG picks the side
    engine::Engine e;
    { auto g = e.lock(); e.input_mode = 1; }  // LEFT only
    std::fill(il.begin(), il.end(), 0.0f); std::fill(ir.begin(), ir.end(), 0.0f);
    for (int b = 0; b < 20; ++b) e.render(l.data(), rr.data(), il.data(), ir.data(), dsp::kBlock);  // silence first
    for (int b = 0; b < 50; ++b) {
      for (int i = 0; i < dsp::kBlock; ++i) { il[static_cast<size_t>(i)] = 0.5f * std::sin(static_cast<float>(i) * 0.1f); ir[static_cast<size_t>(i)] = 0.9f; }
      e.render(l.data(), rr.data(), il.data(), ir.data(), dsp::kBlock);
    }
    std::vector<float> a, b;
    auto g = e.lock();
    CHECK(e.take_recall(a, b));
    CHECK(a.size() <= static_cast<size_t>(50 * dsp::kBlock) && a.size() > static_cast<size_t>(40 * dsp::kBlock));
    float rmax = 0;
    for (float v : b) rmax = std::max(rmax, std::fabs(v));
    CHECK(rmax < 0.6f);  // LEFT: the right channel's constant 0.9 isn't in it
  }
  {  // Flex Beat changes the main output while it's on, and lets go cleanly
    engine::Engine e;
    { auto g = e.lock(); e.play(); }
    for (int b = 0; b < 200; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    for (int m = engine::Engine::kFlexRepeat4; m < engine::Engine::kFlexCount; ++m) {
      { auto g = e.lock(); e.flex(m); CHECK(e.flex_mode() == m); }
      for (int b = 0; b < 30; ++b) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); { bool fin = true; for (float v : l) fin &= std::isfinite(v); CHECK(fin); } }
    }
    { auto g = e.lock(); e.flex(engine::Engine::kFlexOff); CHECK(e.flex_mode() == 0); }
  }
  {  // App: SHIFT + PLAY continues; SHIFT + PAD 14 corrects time; SHIFT + PAD 10 rec quantize
    Rig r;
    { auto g = r.e.lock(); r.e.track(0).pattern.rows[0][3].micro = 5; r.e.track(0).pattern.rows[0][3].on = true; }
    r.send(join({down(Button::Shift), pad(14), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][3].micro == 0); }
    r.send(join({down(Button::Shift), pad(10), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(!r.e.rec_quantize); }
    r.send(join({down(Button::Shift), tap(Button::Play), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(r.e.playing()); r.e.stop(); }
    // COUNT-IN with SEQ RECORD armed: PLAY counts a bar in
    r.send(join({down(Button::Shift), pad(4), up(Button::Shift), tap(Button::SeqRecord), tap(Button::Play)}));
    { auto g = r.e.lock(); CHECK(r.e.count_in_left() > 0); r.e.stop(); r.e.seq_rec = false; }
  }
  {  // MIDI CONFIG: SHIFT + pad 8; the ENCODER picks a line, push steps it, B2 back, K1 sets it
    Rig r;
    r.send(join({down(Button::Shift), pad(8), up(Button::Shift)}));
    auto m = r.app.model();
    CHECK(m.view == "MIDI CONFIG" && m.items[0] == "PORT" && m.rows[0][0].label == "PORT");
    { auto g = r.e.lock(); CHECK(r.app.midi().port == 2); }
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.app.midi().port == 0); }  // BOTH → TRS JACKS
    r.send(tap(Button::B2));
    { auto g = r.e.lock(); CHECK(r.app.midi().port == 2); }
    for (int i = 0; i < 6; ++i) r.send({0xB0, 100, 0x01});  // the ENCODER, clockwise
    m = r.app.model();
    CHECK(m.items[static_cast<size_t>(m.index)] == "NOTES OUT");
    r.send({0xB0, 16, 120});
    { auto g = r.e.lock(); CHECK(r.e.midi.notes_out == 2); }
    r.send(tap(Button::B1));
    CHECK(r.app.model().vis != magpie::screen::Model::Vis::List);
  }
  {  // every job reachable without a pad: the ENCODER, its push, B1-B3 and SHIFT
    Rig r;
    const std::vector<uint8_t> cw = {0xB0, 100, 0x01}, ccw = {0xB0, 100, 0x7F};
    auto shifted = [&](std::vector<uint8_t> v) { return join({down(Button::Shift), v, up(Button::Shift)}); };
    r.send(shifted(cw)); r.send(shifted(ccw)); CHECK(r.app.track() == 0);  // SHIFT + ENCODER goes nowhere: SHIFT is for the bottom row
    auto banked = [&](std::vector<uint8_t> v) { return join({down(Button::PadBank), v, up(Button::PadBank)}); };
    r.send(banked(cw)); CHECK(r.app.track() == 1);                 // PAD BANK held + ENCODER: the track, and letting go doesn't move on
    r.send(banked(ccw)); CHECK(r.app.track() == 0);
    { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); }
    r.send(tap(Button::PadBank));
    r.send(tap(Button::EncoderPush));                            // an empty track: push picks a sound
    CHECK(r.app.model().vis == magpie::screen::Model::Vis::List);
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.track(1).source()->id() != "empty"); }
    // EFFECTS: turn past the chain to + ADD, push picks one; push held and turned moves it; ERASE + push removes
    r.send(tap(Button::KnobFx));
    size_t n0;
    { auto g = r.e.lock(); two_left(r.e, 1); n0 = r.e.track(1).lane.size(); }
    for (int i = 0; i < 12; ++i) r.send(cw);
    CHECK(r.app.model().device == "+ ADD");
    r.send(tap(Button::EncoderPush));
    CHECK(r.app.model().vis == magpie::screen::Model::Vis::List);
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.track(1).lane.size() == n0 + 1); }
    const int added = r.app.pos();
    r.send(join({down(Button::EncoderPush), ccw, up(Button::EncoderPush)}));
    CHECK(r.app.pos() == added - 1 && r.app.model().vis != magpie::screen::Model::Vis::List);
    r.send(join({down(Button::Erase), tap(Button::EncoderPush), up(Button::Erase)}));
    { auto g = r.e.lock(); CHECK(r.e.track(1).lane.size() == n0); }
    // B2 MODS: tap shows the modulators; hold it and turn a knob to map the selected one
    r.send(tap(Button::B2));
    CHECK(r.app.model().device.rfind("MOD", 0) == 0);
    r.send(tap(Button::B2));
    r.send(join({down(Button::B2), {0xB0, 16, 40}, {0xB0, 16, 90}, up(Button::B2)}));
    { auto g = r.e.lock(); bool mapped = false; for (auto& tg : r.e.track(1).mods[0].targets) mapped |= tg.pos >= 0; CHECK(mapped); }
    // SCENES: the ENCODER walks the cells, push stores an empty one, then cues it; ERASE + push clears
    r.send(scenes());
    r.send(cw); r.send(cw);
    CHECK(r.app.scene_cursor() == 2);
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.scene_stored(2)); }
    r.send(join({down(Button::Erase), tap(Button::EncoderPush), up(Button::Erase)}));
    { auto g = r.e.lock(); CHECK(!r.e.scene_stored(2)); }
    // MIX: B3 mutes and SHIFT + B3 solos the track the ENCODER picked
    r.send(tap(Button::Mute));
    r.send(cw);
    r.send(tap(Button::B3));
    { auto g = r.e.lock(); CHECK(r.e.track(2).mix.mute); }
    r.send(shifted(tap(Button::B3)));
    { auto g = r.e.lock(); CHECK(r.e.track(2).mix.solo); }
    // MENU: every SHIFT job by name, e.g. FLEX BEAT
    r.send(shifted(tap(Button::EncoderPush)));
    CHECK(r.app.model().view == "MENU");
    for (int i = 0; i < 5; ++i) r.send(cw);
    r.send(tap(Button::EncoderPush));
    CHECK(r.app.view() == View::Perform && r.app.flex_page());
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.flex_mode() != 0); }
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.flex_mode() == 0); }
    r.send({0x99, surface::kPadNotes[5], 100});                 // pad 6 held: half speed while held
    { auto g = r.e.lock(); CHECK(r.e.flex_mode() == engine::Engine::kFlexHalf); }
    r.send({0x89, surface::kPadNotes[5], 0});
    { auto g = r.e.lock(); CHECK(r.e.flex_mode() == 0); }
    // SHIFT + SAMPLE: INPUT CONFIG; SHIFT + TAP TEMPO: METRONOME
    r.send(shifted(tap(Button::Sample)));
    CHECK(r.app.model().view == "INPUT CONFIG");
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.input_mode == 1); }
    r.send(tap(Button::B1));
    r.send(shifted(tap(Button::TapTempo)));
    CHECK(r.app.model().view == "METRONOME");
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.metronome); }
    r.send(tap(Button::B1));
  }
  {  // after + ADD loads an effect, the screen shows that effect; a new step's note is this track's
    Rig r;
    r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank), tap(Button::KnobFx)}));
    for (int i = 0; i < 12; ++i) r.send({0xB0, 100, 0x01});
    r.send(tap(Button::EncoderPush)); r.send(tap(Button::EncoderPush));
    CHECK(r.app.model().device != "+ ADD");
    r.send(join({down(Button::PadBank), pad(3), up(Button::PadBank), tap(Button::Sample)}));
    r.send(pad(1));                                                     // a SAMPLER note on track 3
    r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)}));  // then a step on track 2 (LATTICE)
    { auto g = r.e.lock(); r.e.track(1).pattern = engine::Pattern{}; }
    r.send(join({tap(Button::Sample), tap(Button::Seq), tap(Button::EncoderPush)}));
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][0].on && r.e.track(1).pattern.rows[0][0].note == 0); }
  }
  {  // 16 LEVELS TYPE: VELOCITY plays the last note at sixteen strengths
    Rig r;
    { auto g = r.e.lock(); r.e.midi.notes_out = 2; }
    r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)}));  // LATTICE
    r.send(pad(3));
    r.send(join({down(Button::Shift), tap(Button::Levels16), up(Button::Shift)}));
    CHECK(r.app.levels_type() == 1 && r.app.panel() == Panel::Levels);
    { auto g = r.e.lock(); engine::Engine::MidiOut m; while (r.e.pop_midi(m)) {} }
    r.send({0x99, surface::kPadNotes[3], 100, 0x89, surface::kPadNotes[3], 0});    // pad 4: a quarter of full
    std::vector<uint8_t> out;
    { auto g = r.e.lock(); engine::Engine::MidiOut m; while (r.e.pop_midi(m)) out.insert(out.end(), m.b, m.b + m.n); }
    CHECK(out.size() >= 3 && out[0] == 0x91 && out[2] == 32);
  }
  {  // takeover set to INSTANT: the knob jumps the value
    Rig r;
    r.send(join({down(Button::Shift), pad(8), up(Button::Shift)}));
    for (int i = 0; i < 13; ++i) r.send({0xB0, 100, 0x01});
    CHECK(r.app.model().items[static_cast<size_t>(r.app.model().index)] == "KNOB TAKEOVER");
    r.send(tap(Button::B3));  // SCALED → INSTANT
    r.send(tap(Button::B1));
    const float start = [&] { auto g = r.e.lock(); return r.e.track(0).lane[0]->get(r.e.track(0).lane[0]->spec().params[0].slot >= 0 ? 0 : 0); }();
    const int far = start > 0.5f ? 0 : 127;
    r.send({0xB0, 16, static_cast<uint8_t>(far)});
    { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).lane[0]->get(0) - static_cast<float>(far) / 127.0f) < 0.02f); }
    // saved to the card, and a fresh start reads it back
    std::string text;
    if (FILE* f = std::fopen((root + "/MAGPIE/settings.txt").c_str(), "r")) { char b[1024]; size_t n = std::fread(b, 1, sizeof b, f); text.assign(b, n); std::fclose(f); }
    CHECK(text.find("takeover2 2 0") != std::string::npos);
    Rig r2;
    r2.app.start();
    const float s2 = [&] { auto g = r2.e.lock(); return r2.e.track(0).lane[0]->get(0); }();
    r2.send({0xB0, 16, static_cast<uint8_t>(s2 > 0.5f ? 0 : 127)});
    { auto g = r2.e.lock(); CHECK(std::fabs(r2.e.track(0).lane[0]->get(0) - s2) > 0.3f); }
  }
  {  // SCALED: a far knob moves the value toward it, without a jump
    Rig r;
    r.send(join({down(Button::Shift), pad(8), up(Button::Shift)}));
    for (int i = 0; i < 13; ++i) r.send({0xB0, 100, 0x01});
    CHECK(r.app.model().notes.empty() || r.app.model().notes[static_cast<size_t>(r.app.model().index)] == "SCALED");  // the default
    r.send(tap(Button::B1));
    auto* d = r.e.track(0).lane[0].get();
    { auto g = r.e.lock(); d->set(0, 0.5f); }
    r.send({0xB0, 16, 0}); r.send({0xB0, 16, 20});  // knob at 0 → 0.16: the value moves up a part of that
    float v;
    { auto g = r.e.lock(); v = d->get(0); }
    CHECK(v > 0.5f && v < 0.65f);
  }
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
  std::filesystem::remove_all(root);
  {  // takeover: INSTANT jumps, SCALED moves toward the knob, CATCH waits
    Rig r;
    auto* d = r.e.track(0).lane[0].get();
    int idx;
    { auto g = r.e.lock(); idx = d->spec().params[0].slot >= 0 ? 0 : 1; (void)idx; }
    const float start = [&] { auto g = r.e.lock(); return r.e.track(0).lane[0]->get(0); }();
    const int far = start > 0.5f ? 0 : 127;
    r.send({0xB0, 16, static_cast<uint8_t>(far)});
    { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).lane[0]->get(0) - start) < 1e-6f); }  // no jump
    // SHIFT + K1-K3 turn the second row, and the first click counts, on a setting with four choices too
    Rig q; q.app.start();
    auto* st = static_cast<dsp::Strike*>(q.e.track(0).source());
    for (int k = 0; k < 3; ++k) q.send({0xB0, static_cast<uint8_t>(16 + k), 64});
    for (int k = 0; k < 3; ++k) {
      const auto was = q.app.model();
      q.send(down(Button::Shift));
      for (int v = 63; v >= 40; --v) q.send({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(v)});
      const auto m = q.app.model();
      CHECK(m.rows[1][static_cast<size_t>(k)].value != was.rows[1][static_cast<size_t>(k)].value && m.rows[0][static_cast<size_t>(k)].value == was.rows[0][static_cast<size_t>(k)].value);
      q.send(up(Button::Shift));
    }
    const std::string model = st->text(1);
    for (int v = 40; v <= 100; ++v) q.send({0xB0, 17, static_cast<uint8_t>(v)});
    CHECK(st->text(1) != model);
  }
}

// What the first MIDI build got wrong: notes left hanging on outside gear, the pitch
// wheel, MTC, position, and ports that come and go.
void test_midi_sync() {
  using engine::MidiRouter;
  using E = engine::Engine;
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock);
  auto drain = [](E& e) { std::vector<uint8_t> out; E::MidiOut m; while (e.pop_midi(m)) out.insert(out.end(), m.b, m.b + m.n); return out; };
  auto hanging = [](const std::vector<uint8_t>& b, std::set<int> on = {}) {
    for (size_t i = 0; i + 2 < b.size();) {
      if ((b[i] & 0xF0) == 0x90) { on.insert((b[i] & 15) << 8 | b[i + 1]); i += 3; }
      else if ((b[i] & 0xF0) == 0x80) { on.erase((b[i] & 15) << 8 | b[i + 1]); i += 3; }
      else ++i;
    }
    return on.size();
  };
  const double ms_block = 1000.0 * dsp::kBlock / dsp::kSr;
  {  // STOP in the middle of notes: every note that went out is let go
    E e;
    { auto g = e.lock(); e.midi.notes_out = 2; e.play(); }
    size_t worst = 0;
    for (int k = 0; k < 40; ++k) {
      for (int b = 0; b < 23 + k; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
      auto g = e.lock();
      e.stop();
      worst = std::max(worst, hanging(drain(e)));
      e.resume();
    }
    CHECK(worst == 0);
  }
  {  // changing the channel, the engine or NOTES OUT while a note is held still lets it go
    E e; auto g = e.lock();
    e.replace(1, 0, "lattice");
    e.midi.notes_out = 1;
    e.note_on(1, 0, 1); e.midi.channel[1] = 7; e.note_off(1, 0);
    e.note_on(1, 0, 1); e.midi.notes_out = 0; e.note_off(1, 0);
    e.midi.notes_out = 1; e.note_on(1, 3, 1); e.replace(1, 0, "sampler");
    CHECK(hanging(drain(e)) == 0);
  }
  {  // the pitch wheel: 2 semitones on SAMPLER, 2 degrees on a tuned engine, straight in the middle
    CHECK(std::fabs(dsp::bend_ratio(0, 0, 0) - 1) < 1e-6f);
    for (int t = 0; t < 3; ++t)
      CHECK(std::fabs(dsp::bend_ratio(t, 5, 1) - dsp::tuning(t).hz(7, 60) / dsp::tuning(t).hz(5, 60)) < 1e-4f);
    E e; auto g = e.lock();
    e.replace(1, 0, "lattice");
    MidiRouter r(e);
    midi::Parser p([&](const midi::Message& m) { r.receive(m, 0); });
    p.feed(std::vector<uint8_t>{0xE1, 0x7F, 0x7F}); CHECK(e.track(1).source()->bend == 1.0f);
    p.feed(std::vector<uint8_t>{0xE1, 0, 0}); CHECK(e.track(1).source()->bend == -1.0f);
    p.feed(std::vector<uint8_t>{0xE1, 0, 64}); CHECK(e.track(1).source()->bend == 0.0f);
    CHECK(e.track(0).source()->bend == 0.0f);
  }
  for (int sync : {E::kSyncClock, E::kSyncMtc}) {  // one MAGPIE leads, another follows, for 30 s
    E a, b;
    { auto g = a.lock(); a.midi.clock_out = sync; a.set_bpm(117.3f); }
    { auto g = b.lock(); b.midi.clock_in = sync; b.set_bpm(sync == E::kSyncMtc ? 117.3f : 92); }
    MidiRouter r(b);
    double now = 0;
    midi::Parser p([&](const midi::Message& m) { r.receive(m, now + (static_cast<int>(now * 7) % 3)); });  // up to 2 ms of jitter
    auto step = [&](int blocks) {
      for (int k = 0; k < blocks; ++k) {
        a.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
        now += ms_block;
        { auto g = b.lock(); auto by = drain(a); if (!by.empty()) p.feed(by); r.tick(now); }
        b.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
      }
    };
    { auto g = a.lock(); a.play(); }
    step(static_cast<int>(30000 / ms_block));
    { auto g = b.lock(); CHECK(b.playing()); CHECK(std::fabs(a.beat() - b.beat()) < 0.03); }
    { auto g = a.lock(); a.locate(16); }  // the leader jumps back
    step(1500);
    { auto g = b.lock(); CHECK(b.playing() && std::fabs(a.beat() - b.beat()) < 0.05); }
    { auto g = b.lock(); b.stop(); }      // STOP here wins while the leader keeps going
    step(300);
    { auto g = b.lock(); CHECK(!b.playing()); }
    { auto g = a.lock(); a.stop(); }
    step(200);
    { auto g = a.lock(); a.resume(); }
    step(400);
    { auto g = b.lock(); CHECK(b.playing()); }
    { auto g = a.lock(); a.stop(); }
    step(200);
    { auto g = b.lock(); CHECK(!b.playing()); }
  }
  {  // song position and an hour offset
    E e; auto g = e.lock();
    MidiRouter r(e);
    midi::Parser p([&](const midi::Message& m) { r.receive(m, 0); });
    e.midi.clock_in = E::kSyncClock;
    p.feed(std::vector<uint8_t>{0xF2, 16, 1}); CHECK(std::fabs(e.beat() - 36.0) < 1e-9);  // 144 sixteenths
    e.midi.clock_in = E::kSyncMtc; e.set_bpm(120);
    p.feed(std::vector<uint8_t>{0xF0, 0x7F, 0x7F, 1, 1, 0x61, 0, 10, 0, 0xF7}); CHECK(std::fabs(e.beat() - 20.0) < 1e-6);  // 01:00:10:00
  }
  {  // ports: found, plugged in later, unplugged, picked by name
    const std::string d = (std::filesystem::temp_directory_path() / "magpie-ports").string();
    std::filesystem::remove_all(d); std::filesystem::create_directories(d);
    const std::string x = d + "/jack", y = d + "/usb0";
    setenv("MAGPIE_MIDI", (x + "," + y).c_str(), 1);
    midi::Ports ports;
    CHECK(mkfifo(x.c_str(), 0600) == 0);
    ports.refresh(midi::find_ports(), 2, ""); CHECK(ports.size() == 1);
    const int fd = ports.fd(0);
    CHECK(mkfifo(y.c_str(), 0600) == 0);
    ports.refresh(midi::find_ports(), 2, ""); CHECK(ports.size() == 2 && ports.fd(0) == fd);  // the first stayed open
    ports.refresh(midi::find_ports(), 0, ""); CHECK(ports.size() == 1 && ports.info(0).path == x);
    ports.refresh(midi::find_ports(), 1, ""); CHECK(ports.size() == 1 && ports.info(0).path == y);
    ports.refresh(midi::find_ports(), 3, x); CHECK(ports.size() == 1 && ports.info(0).path == x);
    std::filesystem::remove(x);
    ports.refresh(midi::find_ports(), 3, x); CHECK(ports.size() == 0);
    unsetenv("MAGPIE_MIDI");
    std::filesystem::remove_all(d);
  }
}

// TOUCH: how hard, how long and how it's leaned on each change the sound, on every engine
// that has it; at 0 nothing does.
void test_touch() {
  struct Take { std::vector<float> l, r; };
  auto play = [](std::string_view id, int note, float vel, double hold_s, float press, double secs, const std::function<void(dsp::Device&)>& setup = {}) {
    auto d = dsp::make_device(id);
    if (setup) setup(*d);
    Take t;
    dsp::Ctx c;
    d->note_on(note, vel);
    bool down = true;
    for (int b = 0; b * dsp::kBlock < secs * dsp::kSr; ++b) {
      std::array<float, dsp::kBlock> l{}, r{};
      if (down) d->pressure(note, press);
      if (down && b * dsp::kBlock >= hold_s * dsp::kSr) { d->note_off(note); down = false; }
      d->process(l.data(), r.data(), dsp::kBlock, c);
      t.l.insert(t.l.end(), l.begin(), l.end()); t.r.insert(t.r.end(), r.begin(), r.end());
    }
    return t;
  };
  auto rms = [](const std::vector<float>& v, double a, double b) {
    double e = 0; size_t n = 0;
    for (size_t i = static_cast<size_t>(a * dsp::kSr); i < std::min(v.size(), static_cast<size_t>(b * dsp::kSr)); ++i, ++n) e += static_cast<double>(v[i]) * v[i];
    return n ? std::sqrt(e / static_cast<double>(n)) : 0.0;
  };
  auto rough = [&](const std::vector<float>& v, double a, double b) {  // how bright: change from sample to sample, over level
    std::vector<float> dv(v.size());
    for (size_t i = 1; i < v.size(); ++i) dv[i] = v[i] - v[i - 1];
    return rms(dv, a, b) / std::max(1e-9, rms(v, a, b));
  };
  auto sane = [](const Take& t) { float pk = 0; bool ok = true; for (size_t i = 0; i < t.l.size(); ++i) { ok &= std::isfinite(t.l[i]) && std::isfinite(t.r[i]); pk = std::max({pk, std::fabs(t.l[i]), std::fabs(t.r[i])}); } return ok && pk < 1.6f; };
  auto into = [](int k) { return [k](dsp::Device& d) { d.touch_set(dsp::kInto, dsp::pick_at(k, dsp::kIntoCount)); d.touch_set(dsp::kHold, 0.8f); d.touch_set(dsp::kTime, 0.35f); }; };
  for (const char* id : {"lattice", "wavetable", "swarm"}) {
    const auto tap = play(id, 0, 0.8f, 0.05, 0, 3, into(dsp::kIntoPad)), held = play(id, 0, 0.8f, 2.5, 0, 3, into(dsp::kIntoPad));
    CHECK(sane(tap) && sane(held));
    CHECK(rms(held.l, 1.8, 2.4) > 4 * rms(tap.l, 1.8, 2.4));   // held, it's still there and full
    std::vector<float> side(held.l.size());
    for (size_t i = 0; i < side.size(); ++i) side[i] = held.l[i] - held.r[i];
    CHECK(rms(side, 1.8, 2.4) > 0.1 * rms(held.l, 1.8, 2.4));  // and wide
    CHECK(rms(side, 0.0, 0.1) < 0.05 * rms(held.l, 0.0, 0.1)); // but not from the start
    // force: harder is brighter, beyond being louder
    CHECK(rough(play(id, 0, 1.0f, 0.4, 0, 0.5).l, 0.02, 0.2) > rough(play(id, 0, 0.25f, 0.4, 0, 0.5).l, 0.02, 0.2));
    // every destination does something of its own, and leaning gets there without waiting
    for (int k = 0; k < dsp::kIntoCount; ++k) {
      const auto a = play(id, 0, 0.8f, 2.5, 0, 2.6, into(k));
      const auto off = play(id, 0, 0.8f, 2.5, 0, 2.6, [&](dsp::Device& d) { into(k)(d); d.touch_set(dsp::kHold, 0); });
      CHECK(sane(a));
      double diff = 0;
      for (size_t i = 60000; i < 100000; ++i) diff += std::fabs(static_cast<double>(a.l[i] - off.l[i]));
      CHECK(diff / 40000 > 0.002);
      const auto p = play(id, 0, 0.8f, 0.5, 1, 0.6, [&](dsp::Device& d) { into(k)(d); d.touch_set(dsp::kTime, 1); d.touch_set(dsp::kPress, 1); });
      const auto np = play(id, 0, 0.8f, 0.5, 0, 0.6, [&](dsp::Device& d) { into(k)(d); d.touch_set(dsp::kTime, 1); d.touch_set(dsp::kPress, 1); });
      diff = 0;
      for (size_t i = 8000; i < 20000; ++i) diff += std::fabs(static_cast<double>(p.l[i] - np.l[i]));
      CHECK(diff / 12000 > 0.002);
    }
    CHECK(rough(play(id, 0, 0.8f, 2.5, 0, 2.6, into(dsp::kIntoBright)).l, 1.5, 2.4) > rough(play(id, 0, 0.8f, 2.5, 0, 2.6, into(dsp::kIntoDark)).l, 1.5, 2.4));
  }
  {  // drums: a held cowbell and kick are damped, a held snare rolls, a released one rings as before
    auto cow = [](dsp::Device& d) { auto& s = static_cast<dsp::Strike&>(d); s.select(7); d.set(1, 1.0f / 3.0f); d.set(params::param_index(d.spec(), "DECAY"), params::to_norm(d.spec().params[params::param_index(d.spec(), "DECAY")], 500)); };
    const auto rings = play("strike", 7, 0.8f, 0.03, 0, 1, cow), damped = play("strike", 7, 0.8f, 0.9, 0.3f, 1, cow);
    CHECK(rms(damped.l, 0.25, 0.5) < 0.15 * rms(rings.l, 0.25, 0.5));
    CHECK(rms(damped.l, 0, 0.05) > 0.8 * rms(rings.l, 0, 0.05));  // the hit itself is the same
    const auto hit = play("strike", 1, 0.8f, 0.03, 0, 1.5), roll = play("strike", 1, 0.8f, 1.4, 0.7f, 1.5);
    CHECK(rms(roll.l, 0.8, 1.3) > 5 * rms(hit.l, 0.8, 1.3));
    CHECK(sane(roll));
    for (int v = 0; v < 8; ++v)
      for (int k = 0; k < dsp::kDrumIntoCount; ++k) {
        const auto t = play("strike", v, 1.0f, 1.0, 1, 1.2, [&](dsp::Device& d) { static_cast<dsp::Strike&>(d).select(v); d.touch_set(dsp::kInto, dsp::pick_at(k, dsp::kDrumIntoCount)); });
        CHECK(sane(t));
      }
    CHECK(rough(play("strike", 2, 1, 0.03, 0, 0.4).l, 0, 0.1) > rough(play("strike", 2, 0.2f, 0.03, 0, 0.4).l, 0, 0.1));
    // INTO is each drum's own
    dsp::Strike s;
    s.select(0); s.touch_set(dsp::kInto, dsp::pick_at(dsp::kDrumRoll, dsp::kDrumIntoCount));
    CHECK(s.held_kind(0, 0) == dsp::Strike::Held::Roll && s.held_kind(7, 1) == dsp::Strike::Held::Damp);
  }
  {  // on the panel: B1 from SOUND's first page is TOUCH; its knobs, undo and saving
    Rig r;
    r.send(tap(Button::B1));
    auto m = r.app.model();
    CHECK(m.view == "TOUCH" && m.rows[0][0].label == "INTO" && m.rows[1][2].label == "AFTER");
    r.send({0xB0, 17, 0}); r.send({0xB0, 17, 127}); r.send({0xB0, 17, 20});
    { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).source()->touch[dsp::kHold] - 20.0f / 127) < 0.01f); }
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).source()->touch[dsp::kHold] - 0.75f) < 0.01f); }
    auto g = r.e.lock();
    r.e.track(0).source()->touch[dsp::kHold] = 0.31f;
    static_cast<dsp::Strike*>(r.e.track(0).source())->select(3);
    r.e.track(0).source()->touch_set(dsp::kInto, 0.9f);
    std::string err;
    g.unlock(); CHECK(files::save_project(r.e, "touch-test", &err)); g.lock();
    engine::Engine e2;
    CHECK(files::load_project(e2, "touch-test", &err));
    static_cast<dsp::Strike*>(e2.track(0).source())->select(3);
    CHECK(std::fabs(e2.track(0).source()->touch[dsp::kHold] - 0.31f) < 1e-4f && std::fabs(e2.track(0).source()->touch_get(dsp::kInto) - 0.9f) < 1e-4f);
  }
}

// TAPE: pressing takes what was heard, in time, and frees the engine; layers, LIFT,
// loading and saving.
void test_tape() {
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto run = [&](engine::Engine& e, double beats, std::vector<float>* out = nullptr) {
    double end;
    { auto g = e.lock(); end = e.beat() + beats; }
    for (;;) {
      { auto g = e.lock(); if (e.beat() >= end) break; }
      e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
      if (out) out->insert(out->end(), l.begin(), l.end());
    }
  };
  auto level = [](const std::vector<float>& v) { double s = 0; for (float x : v) s += static_cast<double>(x) * x; return std::sqrt(s / static_cast<double>(std::max<size_t>(1, v.size()))); };
  engine::Engine e;
  { auto g = e.lock(); CHECK(!e.press(0)); e.play(); }
  run(e, 9.3);  // pressed in the middle of a bar, as a hand would
  std::vector<float> before, after;
  {
    auto g = e.lock();
    engine::Pattern steps = e.track(0).pattern;
    CHECK(e.press(0));
    const auto& tp = e.track(0).tape;
    CHECK(tp.layers == 1 && std::fabs(std::fmod(tp.beats, 4.0)) < 1e-9);
    CHECK(std::abs(static_cast<double>(tp.audio->frames()) - tp.beats * 60.0 / e.bpm() * dsp::kSr) < 2);
    bool any = false;
    for (auto& row : e.track(0).pattern.rows) for (auto& s : row) any |= s.on;
    CHECK(!any);  // the steps are off the engine
    // in time to the sample: line the loop's first bar up against the same bar played straight
    engine::Engine ref;
    { auto g2 = ref.lock(); ref.play(); }
    run(ref, 4);
    std::vector<float> bar;
    double from;
    { auto g2 = ref.lock(); from = ref.beat(); }
    run(ref, 4.2, &bar);
    const int skip = static_cast<int>(std::lround((from - 4.0) * 60.0 / static_cast<double>(e.bpm()) * dsp::kSr));
    double best = -1; int lag = 999;
    for (int d = -300; d <= 300; ++d) {
      double c = 0;
      for (int i = 42000; i < 100000; i += 3) c +=  // the part of the loop played in this same bar: its start is from the next one
          static_cast<double>(tp.audio->l[static_cast<size_t>(i + d)]) * bar[static_cast<size_t>(std::max(0, i - skip))];
      if (c > best) { best = c; lag = d; }
    }
    if (std::abs(lag) > 2) std::printf("tape lag %d\n", lag);
    CHECK(std::abs(lag) <= 2);
    bool back = false;
    CHECK(e.lift(0, &back) && back && e.track(0).tape.empty());
    CHECK(e.track(0).pattern.rows[0][0].on == steps.rows[0][0].on);
    CHECK(!e.lift(0));
  }
  run(e, 8);
  run(e, 4, &before);
  { auto g = e.lock(); CHECK(e.press(0)); }
  run(e, 0.1);
  { auto g = e.lock(); e.locate(0); }
  run(e, 4, &after);
  CHECK(level(after) > 0.7 * level(before) && level(after) < 1.4 * level(before));  // it sounds as it did, once
  {  // another sound on the same track, a layer on top; the engine silent, the tape alone
    { auto g = e.lock(); CHECK(e.replace(0, 0, "lattice")); }
    for (int k = 0; k < 4; ++k) { { auto g = e.lock(); e.note_on(0, k * 3, 0.9f); } run(e, 0.6); { auto g = e.lock(); e.note_off(0, k * 3); } run(e, 0.4); }
    auto g = e.lock();
    const auto one = e.track(0).tape.audio;
    CHECK(e.press_beats(0) == 4 || e.press_beats(0) == 8);  // four beats played, wherever in the bar they began
    CHECK(e.press(0));
    CHECK(e.track(0).tape.layers == 2 && e.track(0).tape.audio->frames() >= one->frames());
    CHECK(level(e.track(0).tape.audio->l) > level(one->l));
    CHECK(e.press_bars == 0);
  }
  {  // AUTO by hand: two bars played over a one-bar loop, then a rest, are two bars, from the bar they began
    engine::Engine h;
    { auto g = h.lock(); h.play(); }
    run(h, 8.02);
    { auto g = h.lock(); CHECK(h.press(0) && h.track(0).tape.beats == 4); h.replace(0, 0, "lattice"); }
    run(h, 3.98);
    for (int k = 0; k < 8; ++k) { { auto g = h.lock(); h.note_on(0, k, 0.9f); } run(h, 0.5); { auto g = h.lock(); h.note_off(0, k); } run(h, 0.5); }
    run(h, 5);
    auto g = h.lock();
    double end = 0;
    CHECK(h.press_beats(0, &end) == 8 && std::fabs(end - 20) < 1e-6);
    CHECK(h.press(0) && h.track(0).tape.beats == 8);
  }
  {  // saved with the project, and back
    auto g = e.lock();
    std::string err;
    g.unlock(); CHECK(files::save_project(e, "tape-test", &err)); g.lock();
    engine::Engine e2;
    CHECK(files::load_project(e2, "tape-test", &err));
    const auto &a = e.track(0).tape, &b = e2.track(0).tape;
    CHECK(!b.empty() && b.beats == a.beats && b.layers == 2 && b.audio->frames() == a.audio->frames());
    CHECK(std::fabs(level(a.audio->l) - level(b.audio->l)) < 0.01);
    CHECK(e2.track(1).tape.empty());
  }
  {  // a tempo change keeps it in time: the loop still ends with its bars
    { auto g = e.lock(); e.set_bpm(140); e.locate(0); }
    run(e, 4);
    auto g = e.lock();
    CHECK(e.track(0).tape.at < 0.02 || e.track(0).tape.at > 0.98 || e.track(0).tape.beats > 4);
    CHECK(engine::bars_for(4) == 1 && engine::bars_for(3) == 8 && engine::bars_for(16) == 4 && engine::bars_for_file(4.0, 120) == 2 && engine::bars_for_file(5.2, 92) == 2);
  }
  {  // on the panel: PLAY, LOOP presses, LOOP on RECORD's B2 lifts, BROWSE to TAPE and DISC
    Rig rg;
    rg.send(tap(Button::Loop)); CHECK(rg.app.view() == View::Record);  // LOOP shows where it happens first
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.empty()); }
    rg.send(tap(Button::Play));
    run(rg.e, 6);
    rg.send(tap(Button::Loop));
    { auto g = rg.e.lock(); CHECK(!rg.e.track(0).tape.empty()); }
    CHECK(rg.app.view() == View::Sound && rg.app.model().acts_wide.find("TAPE x1") != std::string::npos);  // back at the pads, and it says there's a tape
    run(rg.e, 1);
    rg.send(pad(1)); { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.layers == 1); }  // a pad plays: it doesn't start a take
    run(rg.e, 4);
    rg.send(tap(Button::Loop)); CHECK(rg.app.view() == View::Record);  // LOOP shows it
    CHECK(rg.app.model().vis == magpie::screen::Model::Vis::Tape && rg.app.model().b[2] == "PRESS");
    rg.send(tap(Button::Loop)); CHECK(rg.app.view() == View::Sound); { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.layers == 2); }  // and again adds a layer
    rg.send(tap(Button::SampleRecord)); CHECK(rg.app.view() == View::Record);
    rg.send(tap(Button::B2)); CHECK(rg.app.view() == View::Record); { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.layers == 1); }
    rg.send(tap(Button::B3)); CHECK(rg.app.view() == View::Record);  // B3 stays, whether or not there was anything to press
    // LIFT goes on a layer at a time, down to nothing, and the first layer's steps come back with it
    for (int k = 0; k < 9; ++k) { int n; { auto g = rg.e.lock(); n = rg.e.track(0).tape.layers; } if (!n) break; rg.send(tap(Button::B2)); auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.layers == n - 1); }
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.empty() && rg.e.track(0).pattern.rows[0][0].on); }
    ::mkdir((files::sd_root() + "/MAGPIE").c_str(), 0755); ::mkdir(files::samples_dir().c_str(), 0755);
    std::vector<float> tone(static_cast<size_t>(dsp::kSr * 5.2f), 0.2f);
    std::string err;
    const std::string wav = files::samples_dir() + "/0-loop.wav";
    CHECK(files::save_wav(wav, tone, tone, &err));
    rg.send(tap(Button::SampleSelect));
    CHECK(rg.app.model().b[1] == "TO: BD");  // the drum last played; its pad picks another
    rg.send(pad(5)); CHECK(rg.app.model().b[1] == "TO: HH C");
    rg.send(tap(Button::B2)); CHECK(rg.app.model().b[1] == "TO: TAPE");
    rg.send(tap(Button::EncoderPush));
    { auto g = rg.e.lock(); CHECK(!rg.e.track(0).tape.empty() && rg.e.track(0).tape.beats == 8); }
    rg.send(join({down(Button::PadBank), pad(2), up(Button::PadBank), tap(Button::SampleSelect)}));
    while (rg.app.model().b[1] != "TO: DISC") rg.send(tap(Button::B2));
    rg.send(tap(Button::EncoderPush));
    { auto g = rg.e.lock(); CHECK(rg.e.track(1).source()->id() == "stream" && rg.e.track(1).source()->disk()); }
    std::filesystem::remove(wav);
  }
}

// Making a song: scenes that hold what they play, a song that plays and ends, everything
// saved, and mistakes that can be taken back.
// STRIKE's drums as samples, a tape cut onto them, a sound turned into a file, stems and autosave.
struct CardFor {  // a card of its own, gone afterwards
  std::string old; std::filesystem::path root;
  explicit CardFor(const char* name) : old(std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : ""), root(std::filesystem::temp_directory_path() / name) {
    std::filesystem::remove_all(root); std::filesystem::create_directories(root / "MAGPIE/samples"); std::filesystem::create_directories(root / "MAGPIE/projects"); std::filesystem::create_directories(root / "MAGPIE/modules");
    setenv("MAGPIE_ROOT", root.c_str(), 1);
  }
  ~CardFor() { std::filesystem::remove_all(root); if (old.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old.c_str(), 1); }
};
std::shared_ptr<dsp::Sample> ring(float hz, float secs, float side) {
  auto s = std::make_shared<dsp::Sample>();
  for (int i = 0; i < static_cast<int>(secs * dsp::kSr); ++i) { const float t = static_cast<float>(i) / dsp::kSr, x = 0.4f * std::sin(dsp::kTwoPi * hz * t) * std::exp(-t * 2); s->l.push_back(x * (1 + side)); s->r.push_back(x * (1 - side)); }
  return s;
}
void test_kit() {
  dsp::Strike k;
  auto play = [&](float secs, float hold, float lean = 0) {
    std::vector<float> l, r;
    k.kill();
    k.note_on(0, 1.0f);
    dsp::Ctx c;
    for (int n = 0; n < static_cast<int>(secs * dsp::kSr); n += dsp::kBlock) {
      if (static_cast<float>(n) / dsp::kSr >= hold) k.note_off(0); else k.pressure(0, lean);
      std::array<float, dsp::kBlock> a{}, b{};
      k.process(a.data(), b.data(), dsp::kBlock, c);
      l.insert(l.end(), a.begin(), a.end()); r.insert(r.end(), b.begin(), b.end());
    }
    return std::pair(l, r);
  };
  auto loud = [](const std::vector<float>& v, float from, float to) { double e = 0; int n = 0; for (auto i = static_cast<size_t>(from * dsp::kSr); i < std::min(v.size(), static_cast<size_t>(to * dsp::kSr)); ++i, ++n) e += static_cast<double>(v[i] * v[i]); return std::sqrt(e / std::max(1, n)); };
  CHECK(k.slots() == 8 && k.slot_name(1) == "SD");
  CHECK(k.text(1) == "ANALOG");
  const auto smp = ring(200, 1.0f, 0.3f);
  k.put_slot(0, smp); k.fit(0);
  CHECK(k.text(1) == "SAMPLE" && k.sampled(0) && !k.sampled(1));
  for (const char* p : {"DRIVE", "COMP"}) k.set(params::param_index(k.spec(), p), 0);
  const auto [l, r] = play(1.0f, 0.05f);
  double xy = 0, xx = 0, yy = 0;  // it's the recording, and both its sides
  for (size_t i = 0; i < 40000; ++i) { xy += static_cast<double>(l[i] * smp->l[i]); xx += static_cast<double>(l[i] * l[i]); yy += static_cast<double>(smp->l[i] * smp->l[i]); }
  CHECK(xy / std::sqrt(xx * yy) > 0.99);
  CHECK(loud(l, 0, 0.5f) > loud(r, 0, 0.5f) * 1.5);
  CHECK(loud(l, 0.5f, 0.8f) > 0.05);
  const auto held = play(1.0f, 1.0f, 1.0f).first;  // a hand on it, as on the synth's drum
  CHECK(loud(held, 0.6f, 0.9f) < loud(l, 0.6f, 0.9f) * 0.1);
  k.touch_set(dsp::kInto, dsp::pick_at(dsp::kDrumRoll, dsp::kDrumIntoCount));
  const auto rolled = play(1.5f, 1.4f, 0.8f).first;
  CHECK(loud(rolled, 1.1f, 1.4f) > loud(l, 0.7f, 0.9f));
  float jump = 0;
  for (size_t i = 1; i < rolled.size(); ++i) jump = std::max(jump, std::fabs(rolled[i] - rolled[i - 1]));
  CHECK(jump < 0.12f);  // a roll starts the sample again without a click
  k.touch_set(dsp::kInto, dsp::pick_at(dsp::kDrumFreeze, dsp::kDrumIntoCount));
  const auto frozen = play(3.0f, 2.9f).first;
  CHECK(loud(frozen, 2.5f, 2.8f) > 0.02);
  k.set(2, params::to_norm(k.spec().params[2], 12));
  CHECK(k.text(1) == "SAMPLE");
  k.set(1, 0);
  CHECK(k.text(1) == "ANALOG" && !k.sampled(0));

  CardFor card("magpie-kit");  // saved, opened, and in another scene
  engine::Engine e;
  std::string err;
  {
    auto g = e.lock();
    CHECK(e.replace(0, 0, "strike"));
    auto* st = static_cast<dsp::Strike*>(e.track(0).source());
    CHECK(!st->bundle());
    st->put_slot(3, ring(900, 0.2f, 0)); st->fit(3);
    e.store_scene(2);
  }
  CHECK(files::save_project(e, "KIT", &err));
  engine::Engine e2;
  CHECK(files::load_project(e2, "KIT", &err));
  auto* st = static_cast<dsp::Strike*>(e2.track(0).source());
  CHECK(st->sampled(3) && !st->sampled(0));
  CHECK(e2.scene(2).devices[0][0].bundle && (*e2.scene(2).devices[0][0].bundle)[3]);

  // a beat I know the steps of, rendered, cut, and written down again
  engine::Engine e3;
  std::vector<float> l3(dsp::kBlock), r3(dsp::kBlock);
  auto loop = std::make_shared<dsp::Sample>();
  std::set<std::pair<int, int>> want;
  {
    auto g = e3.lock();
    CHECK(e3.replace(0, 0, "strike"));
    auto* d = static_cast<dsp::Strike*>(e3.track(0).source());
    for (int v = 0; v < 8; ++v) { d->select(v); d->set(7, 0); }
    for (size_t x = 1; x < e3.track(0).bypass.size(); ++x) e3.track(0).bypass[x] = true;
    for (int x = 1; x < 4; ++x) e3.track(x).mix.send.fill(0);
    e3.set_bpm(120);
    auto& pt = e3.track(0).pattern;
    pt = engine::Pattern{};
    auto put = [&](int row, int step) { auto& s = pt.rows[static_cast<size_t>(row)][static_cast<size_t>(step)]; s = engine::Step{}; s.on = true; s.note = row; want.insert({row, step}); };
    for (int q : {0, 6, 8}) put(0, q);
    for (int q : {4, 12}) put(1, q);
    for (int q : {2, 5, 10, 13, 14}) put(4, q);
    e3.play();
  }
  while (loop->l.size() < 88200) { e3.render(l3.data(), r3.data(), nullptr, nullptr, dsp::kBlock); auto& tr = e3.track(0); loop->l.insert(loop->l.end(), tr.tap_l.begin(), tr.tap_l.end()); loop->r.insert(loop->r.end(), tr.tap_r.begin(), tr.tap_r.end()); }
  loop->l.resize(88200); loop->r.resize(88200);
  const auto cut = engine::cut_loop(*loop);
  if (std::getenv("KEEP")) files::save_wav(std::getenv("KEEP"), loop->l, loop->r, &err);
  engine::Pattern p;
  engine::write_hits(cut, 4, &p);
  std::set<int> steps, meant;
  for (int row = 0; row < 8; ++row) for (int q = 0; q < 16; ++q) if (p.rows[static_cast<size_t>(row)][static_cast<size_t>(q)].on) steps.insert(q);
  for (auto& w : want) meant.insert(w.second);
  std::printf("  (%d hits, %d pieces)\n", static_cast<int>(cut.hits.size()), cut.pieces);
  CHECK(p.length == 16 && steps == meant);
  CHECK(cut.pieces >= 3 && cut.pieces <= 6);
  auto same = [&](std::initializer_list<int> ks) { std::set<int> rows; for (int q : ks) for (int row = 0; row < 8; ++row) if (p.rows[static_cast<size_t>(row)][static_cast<size_t>(q)].on) rows.insert(row); return rows; };
  CHECK(same({4, 12}).size() == 1 && same({0, 8}).size() == 1);  // the snares are one drum, and the kicks
  CHECK(same({0}) == std::set<int>{0} && same({2}).count(0) == 0);  // the kick is on BD
  engine::Cut none = engine::cut_loop(*std::make_shared<dsp::Sample>());
  CHECK(none.pieces == 0);
}

void test_bounce() {
  CardFor card("magpie-bounce");
  engine::Engine e;
  engine::SceneSound s;
  {
    auto g = e.lock();
    CHECK(e.replace(1, 0, "lattice"));
    auto* d = e.track(1).source();
    d->set(params::param_index(d->spec(), "ROOT"), 0.6f);  // whatever key it's in, the recording is in C
    d->set(params::param_index(d->spec(), "DRIFT"), 0); d->set(params::param_index(d->spec(), "APX"), 0); d->set(params::param_index(d->spec(), "DETUNE"), 0);
    s = e.sound_of(1);
  }
  engine::Bounced b;
  std::atomic<int> done{0};
  CHECK(engine::bounce(s, 120, &b, &done));
  CHECK(done == engine::kBounceNotes && b.seconds > 0.3 && b.seconds < 6.5);
  std::string err;
  std::filesystem::create_directories(files::samples_dir() + "/SOUNDS");
  CHECK(files::save_wav(files::samples_dir() + "/SOUNDS/L-1.wav", b.audio.l, b.audio.r, &err));
  const std::string text = engine::bounced_file("L-1", "LATTICE", "SOUNDS/L-1.wav", b.seconds);
  modules::Problem p;
  const auto m = modules::compile("l-1.syn", text, &p);
  if (!m) std::printf("  line %d: %s\n", p.line, p.text.c_str());
  CHECK(m != nullptr);
  if (!m) return;
  std::printf("  (LATTICE recorded: %.1f s a note, %d%% DSP)\n", b.seconds, m->spec.cost);
  CHECK(m->samples_from[0] == "SOUNDS/L-1.wav");
  modules::Library::get().add("l-1.syn", text);
  auto pitch = [](const std::vector<float>& v) {  // by autocorrelation, 0.1 s in
    double best = 0; int at = 0;
    for (int lag = 40; lag < 900; ++lag) { double c = 0, z = 0; for (size_t i = 6000; i < 12000; ++i) { c += static_cast<double>(v[i] * v[i + static_cast<size_t>(lag)]); z += static_cast<double>(v[i + static_cast<size_t>(lag)] * v[i + static_cast<size_t>(lag)]); } c /= std::sqrt(z + 1e-9); if (c > best * 1.03) { best = c; at = lag; } }
    return dsp::kSr / static_cast<float>(at);
  };
  surface::LoopbackPort port;
  engine::Engine e2;
  App app(e2, port);
  { auto g = e2.lock(); CHECK(e2.replace(0, 0, "l-1.syn")); }
  app.tick(100); app.tick(200);  // it brings its own sample
  { auto g = e2.lock(); const auto bu = e2.track(0).source()->bundle(); CHECK(bu && (*bu)[0] && (*bu)[0]->path.ends_with("L-1.wav")); }
  for (int note : {0, 7, 14, -13}) {
    std::vector<float> a, r(dsp::kBlock), l(dsp::kBlock);
    { auto g = e2.lock(); e2.note_on(0, note, 0.8f); }
    for (int k = 0; k < 120; ++k) { e2.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); a.insert(a.end(), e2.track(0).tap_l.begin(), e2.track(0).tap_l.end()); }
    { auto g = e2.lock(); e2.note_off(0, note); e2.track(0).source()->kill(); }
    const float want = 130.8128f * dsp::semis(static_cast<float>(note)), got = pitch(a), off = 12 * std::log2(got / want);
    const float oct = off - 12 * std::round(off / 12);
    if (std::fabs(oct) > 0.35f) std::printf("  note %d: %.1f hz, not %.1f\n", note, static_cast<double>(got), static_cast<double>(want));
    CHECK(std::fabs(oct) < 0.35f);
  }
}

void test_autosave() {
  CardFor card("magpie-autosave");
  namespace fs = std::filesystem;
  const fs::path dir = card.root / "MAGPIE/projects";
  auto settle = [] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); };
  {
    surface::LoopbackPort port;
    engine::Engine e;
    App app(e, port);
    app.autosave(true);
    app.start();
    int64_t now = 0;
    for (; now < 130000; now += 500) app.tick(now);
    CHECK(!fs::exists(dir / "AUTOSAVE"));  // nothing was touched, so nothing's written
    { auto g = e.lock(); e.track(0).source(); auto s = ring(300, 2.0f, 0); e.load_tape(2, s, 1); e.set_bpm(97); }
    surface::Event ev; ev.type = surface::Event::Type::PadDown; ev.pad = 1; ev.value = 90;
    app.handle(ev, now); ev.type = surface::Event::Type::PadUp; app.handle(ev, now + 80);
    app.tick(now + 500);
    settle();
    CHECK(!fs::exists(dir / "AUTOSAVE/project.txt"));  // the hand was there a moment ago
    for (int k = 0; k < 70; ++k) app.tick(now + 2000 + k * 1000);
    settle();
    CHECK(fs::exists(dir / "AUTOSAVE/project.txt"));
    int tapes = 0; for (auto& f : fs::directory_iterator(dir / "AUTOSAVE")) tapes += f.path().extension() == ".wav" && f.path().filename().string().starts_with("tape-");
    CHECK(tapes == 1);
    now += 100000;
    const auto when = fs::last_write_time(dir / "AUTOSAVE/tape-1.wav");
    ev.type = surface::Event::Type::PadDown; app.handle(ev, now);
    { auto g = e.lock(); e.set_bpm(98); }
    for (int k = 0; k < 70; ++k) app.tick(now + 2000 + k * 1000);
    settle();
    CHECK(files::load_text((dir / "AUTOSAVE/project.txt").string()).find("bpm 98") != std::string::npos);
    CHECK(fs::last_write_time(dir / "AUTOSAVE/tape-1.wav") == when);  // the tape went to the card once
  }  // and the power goes
  {
    surface::LoopbackPort port;
    engine::Engine e;
    App app(e, port);
    app.autosave(true);
    app.start();
    app.tick(10);
    CHECK(app.model().view == "RECOVER");
    CHECK(fs::exists(dir / "RECOVERED/project.txt") && !fs::exists(dir / "AUTOSAVE"));
    surface::Event ev; ev.type = surface::Event::Type::ButtonDown; ev.button = surface::Button::B3;
    app.handle(ev, 3000); ev.type = surface::Event::Type::ButtonUp; app.handle(ev, 3080);
    app.tick(3200);
    CHECK(static_cast<int>(std::lround(e.bpm())) == 98);
    CHECK(!e.track(2).tape.empty());
    app.shutdown();  // left properly: nothing to recover next time
    CHECK(!fs::exists(dir / "AUTOSAVE") && fs::exists(dir / "LAST-SESSION/project.txt"));
  }
  {
    surface::LoopbackPort port;
    engine::Engine e;
    App app(e, port);
    app.autosave(true);
    app.start();
    app.tick(10);
    CHECK(app.model().view != "RECOVER");
  }
}

// EXPORT: the song to files without playing it, and its stems.
// The four that cut samples up: hits found, pads in order, SHUFFLE in time and repeatable, MOSAIC sorted.
void test_slicers() {
  constexpr int kB = dsp::kBlock;
  auto loop = dsp::make_init_loop();
  CHECK(loop->cuts.ready() && loop->frames() == 88200 && dsp::loop_bars(loop->frames(), 120) == 1 && dsp::loop_bars(loop->frames() * 4, 120) == 4);
  const int real[] = {0, 2, 4, 6, 7, 8, 10, 11, 12, 14, 15};
  auto run = [&](dsp::Device& d, dsp::Ctx& c, int blocks) {
    std::vector<float> out;
    for (int b = 0; b < blocks; ++b) {
      std::array<float, kB> l{}, r{};
      d.process(l.data(), r.data(), kB, c);
      for (float x : l) out.push_back(x);
      if (c.playing) c.beat += kB / static_cast<double>(c.samples_per_beat());
    }
    return out;
  };
  auto real_set = [](dsp::Device& d, const char* name, float v) { const int i = params::param_index(d.spec(), name); d.set(i, params::to_norm(d.spec().params[i], v)); };
  auto peak = [](const std::vector<float>& v, size_t a, size_t b) { float p = 0; for (size_t i = a; i < std::min(b, v.size()); ++i) p = std::max(p, std::fabs(v[i])); return p; };
  auto jump = [](const std::vector<float>& v) { float p = 0; for (size_t i = 1; i < v.size(); ++i) p = std::max(p, std::fabs(v[i] - v[i - 1])); return p; };

  dsp::Slicer s;
  s.set_sample(loop); s.look();
  std::printf("  (%d pieces in a loop with 11 hits:", s.slices());
  int near = 0;
  for (int k = 0; k < s.slices(); ++k) {
    const double step = s.piece(k).from / 5512.5;
    std::printf(" %.2f", step);
    for (int q : real) if (std::fabs(step - q) < 0.12) { ++near; break; }
  }
  std::printf(")\n");
  CHECK(s.slices() == 11 && near == 11);
  real_set(s, "SENSE", 0); s.look(); const int few = s.slices();
  real_set(s, "SENSE", 100); s.look();
  CHECK(few <= 11 && s.slices() >= 11);
  real_set(s, "SENSE", 70);
  dsp::Ctx c; c.bpm = 120;
  s.note_on(2, 1);  // the snare: the same as the loop there
  auto a = run(s, c, 80);
  const auto from = static_cast<size_t>(s.piece(2).from);
  float same = 0, tone = 0;
  for (size_t i = 600; i < 5000; ++i) { same += std::fabs(a[i] - loop->l[from + i]); tone += std::fabs(loop->l[from + i]); }
  CHECK(tone > 1 && same < tone * 0.02f);
  run(s, c, 600);
  auto quiet = run(s, c, 10);
  CHECK(peak(quiet, 0, quiet.size()) < 1e-4f);  // it stops at its end
  s.set(params::param_index(s.spec(), "PLAY"), 0.5f);  // HELD
  s.note_on(0, 1); run(s, c, 20); s.note_off(0); run(s, c, 60);
  quiet = run(s, c, 10);
  CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);
  s.set(params::param_index(s.spec(), "PLAY"), 0); s.set(params::param_index(s.spec(), "SLICES"), 0.4f); s.look();
  CHECK(s.slices() == 8 && std::fabs(s.piece(4).from - 44100) < 1);
  s.set(params::param_index(s.spec(), "FILL"), 0.5f);  // RING: still something after the piece, and it dies away
  s.note_on(2, 1);
  auto f = run(s, c, 700);
  CHECK(peak(f, 11400, 13000) > 0.0005f && peak(f, f.size() - 640, f.size()) < peak(f, 11400, 13000));
  s.set(params::param_index(s.spec(), "FILL"), 0); real_set(s, "REVERSE", 100); s.kill(); s.note_on(2, 1);
  auto rev = run(s, c, 200); CHECK(peak(rev, 0, 12000) > 0.1f && peak(rev, 0, 400) < peak(rev, 8000, 12000)); real_set(s, "REVERSE", 0);  // the hit comes at the end
  dsp::Slicer pad;  // nothing struck in it
  pad.set_sample([] { auto p = std::make_shared<dsp::Sample>(); for (int i = 0; i < 88200; ++i) p->l.push_back(0.3f * std::sin(static_cast<float>(i) * 0.03f)); p->r = p->l; p->cuts.put(dsp::find_cuts(*p)); return p; }());
  pad.look();
  CHECK(pad.slices() == 16);

  dsp::Shuffle sh;
  sh.set_sample(loop);
  c = dsp::Ctx{}; c.bpm = 120; c.playing = true;
  for (const char* n : {"SWAP", "REPEAT", "REVERSE", "SKIP"}) real_set(sh, n, 0);
  auto plain = run(sh, c, static_cast<int>(88200 / kB));
  float e1 = 0, e2 = 0;
  for (size_t i = 0; i < plain.size(); ++i) { e1 += std::fabs(plain[i] - loop->l[i]); e2 += std::fabs(loop->l[i]); }
  std::printf("  (SHUFFLE with everything at 0 against the loop: %.1f%% apart)\n", static_cast<double>(100 * e1 / e2));
  CHECK(e1 < e2 * 0.15f);
  for (const char* n : {"SWAP", "REPEAT", "REVERSE", "SKIP"}) real_set(sh, n, 50);
  int moved = 0, skipped = 0, again = 0, kept = 0;
  for (int k = 0; k < 64; ++k) {
    const auto m = sh.move_at(k), n = sh.move_at(k + 64);
    moved += m.piece != k % 16; skipped += m.skip; again += m.times > 1;
    CHECK(m.piece == n.piece && m.skip == n.skip && m.times == n.times && m.back == n.back);  // EVERY 4: round again after four
    if (k % 16 == 0) kept += m.piece == 0 && !m.skip && m.times == 1;
  }
  CHECK(moved > 8 && skipped > 8 && again > 5 && kept == 4);
  c.beat = 0; sh.kill(); auto x1 = run(sh, c, 1000);
  c.beat = 0; sh.kill(); auto x2 = run(sh, c, 1000);
  CHECK(x1 == x2);  // the same seed is the same shuffle
  sh.action(1, true, 1); c.beat = 0; sh.kill(); auto x3 = run(sh, c, 1000);
  CHECK(x1 != x3);
  const float worst = jump(x1), was = jump(loop->l);
  std::printf("  (steepest step in SHUFFLE %.3f, in the loop %.3f)\n", static_cast<double>(worst), static_cast<double>(was));
  CHECK(worst < was * 1.6f + 0.02f);
  c.beat = 0; c.bpm = 90; sh.kill(); real_set(sh, "SKIP", 0); auto slow = run(sh, c, static_cast<int>(2 * 88200 / kB));  // slower, still going to the end
  CHECK(peak(slow, slow.size() - 40000, slow.size()) > 0.05f);
  c.playing = false; run(sh, c, 400); quiet = run(sh, c, 10);
  CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);
  sh.note_on(4, 1); sh.pressure(4, 1); auto roll = run(sh, c, 300); sh.note_off(4);  // a pad held while it's stopped
  CHECK(peak(roll, 15000, roll.size()) > 0.05f);

  for (int seed = 1; seed < 40; ++seed) {  // whatever it does to a loop, it's never much louder than the loop
    dsp::Shuffle any;
    any.set_sample(loop);
    for (const char* q : {"SWAP", "REPEAT", "REVERSE", "DROP"}) real_set(any, q, 60);
    real_set(any, "SEED", static_cast<float>(seed)); any.set(params::param_index(any.spec(), "FILL"), static_cast<float>(seed % 3) / 2);
    c = dsp::Ctx{}; c.bpm = seed % 2 ? 120.0f : 93.0f; c.playing = true;
    const auto o = run(any, c, 3000);
    CHECK(peak(o, 0, o.size()) < 2 * peak(loop->l, 0, loop->l.size()));
  }
  c = dsp::Ctx{};
  dsp::Mosaic m;
  m.set_sample(loop);
  for (int by = 0; by < 4; ++by) {
    m.set(params::param_index(m.spec(), "SORT"), static_cast<float>(by) / 3); m.look();
    for (int k = 1; k < m.slices(); ++k) {
      const auto &p = m.piece(k - 1), &q = m.piece(k);
      CHECK(by == 0 ? p.bright <= q.bright : by == 1 ? p.loud <= q.loud : by == 2 ? p.to - p.from <= q.to - q.from : p.from < q.from);
    }
  }
  m.set(params::param_index(m.spec(), "SORT"), 0); real_set(m, "SPREAD", 0);
  auto bright = [&](int note) { m.kill(); m.note_on(note, 1); auto v = run(m, c, 400); m.note_off(note); float hi = 0, all = 1e-9f; for (size_t i = 1; i < v.size(); ++i) { hi += std::fabs(v[i] - v[i - 1]); all += std::fabs(v[i]); } return hi / all; };
  const float dark = bright(0), lit = bright(15);
  std::printf("  (MOSAIC pad 1 %.3f, pad 16 %.3f)\n", static_cast<double>(dark), static_cast<double>(lit));
  CHECK(lit > dark * 2);
  m.note_on(5, 1); run(m, c, 3000); auto on = run(m, c, 400); CHECK(peak(on, 0, on.size()) > 0.02f);  // it goes on while it's held
  m.note_off(5); run(m, c, 1500); quiet = run(m, c, 10); CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);

  dsp::Crumbs gr8;
  gr8.set_sample(loop); gr8.look();
  CHECK(gr8.slices() == 11);
  real_set(gr8, "SPRAY", 0); real_set(gr8, "SPEED", 100); real_set(gr8, "WIDTH", 0);
  c = dsp::Ctx{}; gr8.note_on(2, 1); gr8.note_off(99);
  auto gr = run(gr8, c, 90);
  { const auto at = static_cast<size_t>(gr8.piece(2).from); float d = 0, all = 0; for (size_t i = 3600; i < std::min<size_t>(gr.size(), static_cast<size_t>(gr8.piece(2).to - gr8.piece(2).from) - 4000); ++i) { d += std::fabs(gr[i] - dsp::softclip(loop->l[at + i])); all += std::fabs(loop->l[at + i]); }
    std::printf("  (CRUMBS at SPEED 100 against the sample: %.2f%% apart)\n", static_cast<double>(100 * d / all)); CHECK(all > 1 && d < all * 0.03f); }
  gr8.note_off(2); run(gr8, c, 600); quiet = run(gr8, c, 10); CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);
  real_set(gr8, "SPEED", 0); gr8.note_on(2, 1); run(gr8, c, 2000); auto ice = run(gr8, c, 200); CHECK(peak(ice, 0, ice.size()) > 0.01f);  // frozen, it never ends
  gr8.pressure(2, 1); auto swarm = run(gr8, c, 1000); CHECK(peak(swarm, 0, swarm.size()) < 1.01f && jump(swarm) < 0.8f);
  gr8.note_off(2); run(gr8, c, 600); quiet = run(gr8, c, 10); CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);
  gr8.set(params::param_index(gr8.spec(), "PLAY"), 0); real_set(gr8, "SPEED", -50); gr8.note_on(3, 1); gr8.note_off(3); CHECK(peak(run(gr8, c, 100), 0, 3000) > 0.001f); run(gr8, c, 3000); quiet = run(gr8, c, 10); CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);  // SLICE plays to its end by itself

  {  // SMOOTH: a steady note, slowed down, should stay steady. Without it the grains cancel each other
    dsp::Crumbs hum;
    hum.set_sample([] { auto q = std::make_shared<dsp::Sample>(); for (int i = 0; i < 88200; ++i) q->l.push_back(0.4f * std::sin(static_cast<float>(i) * 0.0313f) + 0.2f * std::sin(static_cast<float>(i) * 0.0626f)); q->r = q->l; q->cuts.put(dsp::find_cuts(*q)); return q; }());
    float wobble[2]{};
    for (int k = 0; k < 2; ++k) {
      hum.kill(); real_set(hum, "SMOOTH", k ? 60 : 0); real_set(hum, "SPEED", 37); real_set(hum, "SPRAY", 5); real_set(hum, "WIDTH", 0);
      hum.note_on(3, 1); run(hum, c, 100); const auto o = run(hum, c, 400);
      float lo = 1e9f, hi = 0;
      for (size_t i = 0; i + 882 < o.size(); i += 882) { float e = 0; for (size_t q = i; q < i + 882; ++q) e += o[q] * o[q]; lo = std::min(lo, e); hi = std::max(hi, e); }
      wobble[k] = 10 * std::log10(hi / (lo + 1e-9f));
    }
    std::printf("  (a steady note in CRUMBS wobbles %.1f dB, with SMOOTH %.1f)\n", static_cast<double>(wobble[0]), static_cast<double>(wobble[1]));
    CHECK(wobble[0] > 3 && wobble[1] < 1.6f);
  }

  for (const char* id : {"wavetable", "swarm", "lattice"}) {  // DRIFT wanders. It isn't a noise: a held note hardly changes from one period to the next
    auto w = dsp::make_device(id);
    const bool lat = std::string_view(id) == "lattice";
    for (const char* q : {"APX", "DETUNE", "NOISE", "PHASE M", "SWARM", "TUNING"}) if (params::param_index(w->spec(), q) >= 0) real_set(*w, q, std::string_view(q) == "SWARM" ? 1 : 0);
    if (lat) { real_set(*w, "MODEL", 0); real_set(*w, "MORPH", 0); real_set(*w, "DRIFT", 100); }
    else { const int i = params::param_index(w->spec(), "ANIMATE"); w->set(i, params::to_norm(w->spec().params[i], 3)); CHECK(w->text(i) == "DRIFT"); }
    w->note_on(0, 1); run(*w, c, 200); const auto o = run(*w, c, 60);
    float best = 1e9f, all = 0;
    for (size_t i = 0; i < 1500; ++i) all += o[i] * o[i];
    for (size_t lag = 100; lag < 2000; ++lag) { float d = 0; for (size_t i = 0; i < 1500; ++i) d += (o[i] - o[i + lag]) * (o[i] - o[i + lag]); best = std::min(best, d); }
    std::printf("  (%s with DRIFT: %.1f%% changes from one period to the next)\n", id, static_cast<double>(100 * best / all));
    CHECK(all > 0.1f && best < all * 0.03f);
  }
  {  // LATTICE's FM is a note wherever MORPH and COLOR are, and never noise: one period is much like the next
    for (float morph : {0.0f, 50.0f, 100.0f}) for (float color : {40.0f, 100.0f}) {
      auto fm = dsp::make_device("lattice");
      real_set(*fm, "MODEL", 0); real_set(*fm, "TIMBRE", 1); real_set(*fm, "COLOR", color); real_set(*fm, "MORPH", morph); real_set(*fm, "APX", 0); real_set(*fm, "DRIFT", 0); real_set(*fm, "TUNING", 0);
      fm->note_on(0, 1); run(*fm, c, 60); const auto o = run(*fm, c, 60);
      float best = 1e9f, all = 0;
      for (size_t i = 0; i < 2000; ++i) all += o[i] * o[i];
      for (size_t lag = 100; lag < 1500; ++lag) { float d = 0; for (size_t i = 0; i < 2000; ++i) d += (o[i] - o[i + lag]) * (o[i] - o[i + lag]); best = std::min(best, d); }
      if (best > all * 0.15f) std::printf("  (MORPH %.0f COLOR %.0f: %.2f of it changes from one period to the next)\n", static_cast<double>(morph), static_cast<double>(color), static_cast<double>(best / all));
      CHECK(all > 0.1f && best < all * 0.15f);
    }
  }

  // In the app: chosen, listened to in the background, played, written as steps, saved and loaded
  CardFor card("magpie-slicers");
  std::string err;
  files::save_wav(files::samples_dir() + "/LOOP.wav", loop->l, loop->r, &err);
  engine::Engine e;
  { auto g = e.lock(); CHECK(e.replace(0, 0, "slicer")); }
  CHECK(e.track(0).source()->sample() && e.track(0).source()->sample()->path == "(loop)");
  auto fresh = files::load_wav(files::samples_dir() + "/LOOP.wav", &err);
  { auto g = e.lock(); e.track(0).source()->set_sample(fresh); e.track(0).scale = 2; CHECK(e.track(0).source()->wants_cuts() != nullptr); }
  surface::LoopbackPort port;
  App app(e, port);
  app.start();
  for (uint32_t t = 100; t < 400; t += 20) app.tick(t);
  CHECK(fresh->cuts.ready());
  app.slices_to_steps_for_test();
  auto& row = e.track(0).pattern.rows;
  int on_steps = 0;
  for (int k = 0; k < 16; ++k) if (row[0][static_cast<size_t>(k)].on) { CHECK(row[0][static_cast<size_t>(k)].note == on_steps); ++on_steps; }
  CHECK(on_steps == 11 && e.track(0).pattern.length == 16);
  CHECK(files::save_project(e, "CUTS", &err));
  engine::Engine back;
  CHECK(files::load_project(back, "CUTS", &err));
  CHECK(back.track(0).source()->id() == "slicer" && back.track(0).source()->sample() && back.track(0).pattern.rows[0][4].note == row[0][4].note);
  { auto g = e.lock(); CHECK(e.replace(0, 0, "mosaic")); }
  CHECK(e.track(0).source()->sample() == fresh);  // the sample stays when the engine changes
  CHECK(e.midi_note(0, 3) == 39);
}

void test_export() {
  CardFor card("magpie-export");
  std::filesystem::copy("projects/DOWNTEMPO", card.root / "MAGPIE/projects/DOWNTEMPO", std::filesystem::copy_options::recursive);
  engine::Engine e;
  std::string err;
  CHECK(files::load_project(e, "DOWNTEMPO", &err));
  { auto g = e.lock(); e.main_volume = 0; e.main_tone.ott = 0.4f; e.main_tone.warmth = 0.5f; e.main_tone.width = 1.3f; e.main_tone.eq[0] = 3; e.song = {{e.song[0].scene, 2}, {e.song[1].scene, 2}, {e.song[4].scene, 2}}; }
  const std::string base = files::samples_dir() + "/OUT";
  const auto t0 = std::chrono::steady_clock::now();
  std::atomic<float> done{0};
  auto song = files::copy_song(e);
  CHECK(song.beats == 24 && !song.one_scene);
  const auto before = files::load_text(files::projects_dir() + "/DOWNTEMPO/project.txt");
  const int n = files::export_song(std::move(song), base, files::Stems::Mixed, &done, nullptr, &err);
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  CHECK(n >= 2 && done == 1.0f);
  CHECK(!e.playing());  // the engine that's on the pads never moved
  auto mix = files::load_wav(base + ".wav", &err);
  CHECK(mix != nullptr);
  if (!mix) return;
  const double secs = static_cast<double>(mix->frames()) / 44100, want = 24 * 60.0 / 78;
  std::printf("  (%.1f s of song in %.1f s, %d stems)\n", secs, took, n);
  CHECK(secs > want && secs < want + 11);
  float loud = 0, worst = 0;
  std::vector<float> suml(mix->frames()), sumr(mix->frames());
  for (int k = 1; k <= 4; ++k) if (auto s = std::filesystem::exists(base + "-TRACK" + std::to_string(k) + ".wav") ? files::load_wav(base + "-TRACK" + std::to_string(k) + ".wav", &err) : nullptr) { CHECK(s->frames() == mix->frames()); for (size_t i = 0; i < std::min(suml.size(), s->frames()); ++i) { suml[i] += s->l[i]; sumr[i] += s->r[i]; } }
  for (size_t i = 0; i < suml.size(); ++i) { loud = std::max(loud, std::fabs(mix->l[i])); worst = std::max({worst, std::fabs(suml[i] - mix->l[i]), std::fabs(sumr[i] - mix->r[i])}); }
  std::printf("  (finished stems against the mix: %.6f apart at most, peak %.2f)\n", static_cast<double>(worst), static_cast<double>(loud));
  CHECK(loud > 0.1f && worst < 0.001f);  // even with OTT, warmth and the compressor on

  std::atomic<bool> stop{true};  // stopped: nothing left behind
  CHECK(files::export_song(files::copy_song(e), files::samples_dir() + "/NO", files::Stems::Plain, &done, &stop, &err) == -1 && err == "STOPPED");
  CHECK(!std::filesystem::exists(files::samples_dir() + "/NO.wav") && !std::filesystem::exists(files::samples_dir() + "/NO-TRACK1.wav"));

  { auto g = e.lock(); e.song.clear(); e.song_on = false; }  // no song: the scene, once
  auto one = files::copy_song(e);
  CHECK(one.one_scene && one.beats >= 4 && one.beats <= 32);

  // From the MENU, with the bar; and it can be played on meanwhile
  surface::LoopbackPort port;
  App app(e, port);
  app.start(); app.tick(100);
  app.open_export_for_test();
  CHECK(app.model().view == "EXPORT");
  surface::Event ev; ev.type = surface::Event::Type::ButtonDown; ev.button = surface::Button::EncoderPush;
  app.handle(ev, 200); ev.type = surface::Event::Type::ButtonUp; app.handle(ev, 280);
  app.tick(6000);
  const auto m = app.model();
  CHECK(m.progress >= 0 && m.progress <= 1 && m.right.rfind("EXPORT ", 0) == 0);
  for (int k = 0; k < 3000 && app.overlay().find("SAVED SONG-1") == std::string::npos; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); app.tick(6100 + k); }
  CHECK(app.overlay().find("SAVED SONG-1.wav AND") == 0);
  CHECK(app.model().progress < 0);

  // A recording that runs out of room is saved, not lost
  { auto g = e.lock(); e.start_main_record(4410); e.play(); }
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  for (int k = 0; k < 60; ++k) e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
  CHECK(e.main_full() && !e.main_recording());
  app.tick(20000);
  CHECK(!e.main_full() && std::filesystem::exists(files::samples_dir() + "/SONG-2.wav"));
  CHECK(e.playing());
}

void test_power() {
  surface::LoopbackPort port;
  engine::Engine e;
  App app(e, port);
  app.start(); app.tick(1000);
  app.power_pressed();
  CHECK(app.model().view == "SWITCH OFF?" && !app.quit_requested());
  app.tick(1100); app.power_pressed(); CHECK(!app.quit_requested());  // the button bounced
  surface::Event ev; ev.type = surface::Event::Type::ButtonDown; ev.button = surface::Button::B1;
  app.handle(ev, 2000); ev.type = surface::Event::Type::ButtonUp; app.handle(ev, 2080);
  CHECK(app.model().view != "SWITCH OFF?" && !app.switch_off());
  app.tick(3000); app.power_pressed(); app.tick(4000); app.power_pressed();
  CHECK(app.quit_requested() && app.switch_off());
}

void test_stems() {
  CardFor card("magpie-stems");
  engine::Engine e;
  std::string err;
  std::array<std::shared_ptr<files::DiskRecorder>, engine::kTracks> rec;
  { auto g = e.lock(); e.load_tape(0, ring(200, 2.0f, 0), 1); e.load_tape(1, ring(500, 2.0f, 0), 1); }
  for (size_t t = 0; t < rec.size(); ++t) rec[t] = files::DiskRecorder::open(files::samples_dir() + "/T" + std::to_string(t) + ".wav", &err, true);
  { auto g = e.lock(); e.stems_mixed = false; for (size_t t = 0; t < rec.size(); ++t) e.stems[t] = rec[t]; e.start_main_record(44100 * 10); e.play(); }
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock), mixed;
  for (int k = 0; k < 700; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (int s = 0; s < dsp::kBlock; ++s) { float x = 0; for (int t = 0; t < engine::kTracks; ++t) x += e.track(t).out_l[static_cast<size_t>(s)]; mixed.push_back(x); } }
  { auto g = e.lock(); e.stems = {}; }
  std::vector<float> sum(mixed.size());
  for (auto& x : rec) { CHECK(x->finish(&err)); CHECK(x->dropped() == 0); const auto s = files::load_wav(x->path(), &err); CHECK(s && s->frames() == mixed.size()); if (s) for (size_t i = 0; i < std::min(sum.size(), s->frames()); ++i) sum[i] += s->l[i]; }
  float worst = 0;
  for (size_t i = 0; i < sum.size(); ++i) worst = std::max(worst, std::fabs(sum[i] - mixed[i]));
  CHECK(worst < 0.0001f);  // put together, they're the mix
  engine::Engine quiet;  // the click is for the player, not for the file
  { auto g = quiet.lock(); quiet.metronome = true; quiet.metro_level = 1; quiet.track(0).pattern = engine::Pattern{}; quiet.start_main_record(44100 * 4); quiet.play(); }
  float heard = 0;
  for (int k = 0; k < 400; ++k) { quiet.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) heard = std::max(heard, std::fabs(x)); }
  std::vector<float> fl, fr;
  { auto g = quiet.lock(); quiet.stop_main_record(fl, fr); }
  float kept = 0; for (float x : fl) kept = std::max(kept, std::fabs(x));
  CHECK(heard > 0.2f && kept < 0.001f);
}

// Pads 9-16 are the same drums accented. At full strength they used to be exactly pads 1-8.
void test_accents() {
  for (const float vel : {0.4f, 0.7f, 1.0f}) for (int d = 0; d < 8; ++d) {
    double loud[2] = {0, 0};
    for (int a = 0; a < 2; ++a) {
      engine::Engine e;
      { auto g = e.lock(); for (auto& row : e.track(0).pattern.rows) for (auto& s : row) s.on = false; CHECK(e.replace(0, 0, "strike")); }
      std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
      e.track(0).source()->note_on(d + 8 * a, vel); e.track(0).source()->note_off(d + 8 * a);
      for (int k = 0; k < 13230 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) loud[a] += static_cast<double>(x * x); }
    }
    const double db = 10 * std::log10(loud[1] / loud[0]);
    CHECK(db > 1.0 && db < 5.0);  // you can hear it, and it doesn't jump out
  }
}

// The song that comes on the card opens from any card, under any name, with its tapes and its parts.
void test_whole_track() {
  namespace fs = std::filesystem;
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  const fs::path root = fs::temp_directory_path() / "magpie-whole-track";
  for (const char* name : {"DOWNTEMPO", "RENAMED", "BREAK TECHNO", "JAZZ BLUES"}) {
    const bool rave = std::string_view(name) == "BREAK TECHNO", blues = std::string_view(name) == "JAZZ BLUES";
    fs::remove_all(root);
    fs::create_directories(root / "MAGPIE/projects");
    fs::copy(rave ? "projects/BREAK TECHNO" : blues ? "projects/JAZZ BLUES" : "projects/DOWNTEMPO", root / "MAGPIE/projects" / name, fs::copy_options::recursive);
    setenv("MAGPIE_ROOT", root.c_str(), 1);
    engine::Engine e;
    std::string err;
    CHECK(files::load_project(e, name, &err));
    CHECK(err.empty());
    CHECK(e.song_on && e.song.size() == (rave ? 12u : blues ? 11u : 6u));
    int stored = 0, tapes = 0;
    for (int k = 0; k < engine::kScenes; ++k) stored += e.scene(k).stored;
    CHECK(stored == (rave ? 9 : blues ? 11 : 5));
    if (blues) {  // eleven scenes of four bars of twelve, an organ and a bass from files, and a shaker on the last drum
      CHECK(e.song[0].bars == 6 && e.song[0].scene == 4 && e.scene(3).steps[2]->length == 96 && e.scene(3).steps[1]->length == 48 && e.scene(3).devices[2].front().id == "tonewheel.syn" && e.scene(3).devices[1].front().id == "upright.syn" && e.scene(0).devices[3].size() == 5);
      const auto* st = dynamic_cast<const dsp::Strike*>(e.track(0).source()); CHECK(st && st->scripted(7) && st->scripted(1) && !st->scripted(0));
    }
    if (rave) { int cut = 0; for (int k = 0; k < engine::kScenes; ++k) if (e.scene(k).stored) { const auto& d = e.scene(k).devices[0].front(); cut += dsp::cuts_samples(d.id) && d.sample && d.sample->frames() > 100000; } CHECK(cut == 9); }  // its break is in every scene
    for (int k = 0; k < engine::kScenes; ++k) for (const auto& tp : e.scene(k).tape) tapes += !tp.empty();
    for (int k = 0; k < engine::kTracks; ++k) tapes += !e.track(k).tape.empty();
    CHECK(tapes >= (blues ? 0 : rave ? 1 : 2));
    e.play();
    float l[dsp::kBlock], r[dsp::kBlock], loud = 0;
    for (int k = 0; k < 44100 * 20 / dsp::kBlock; ++k) { e.render(l, r, nullptr, nullptr, dsp::kBlock); for (float x : l) { loud = std::max(loud, std::fabs(x)); } }
    CHECK(loud > 0.05f && loud <= 1.0f);
  }
  fs::remove_all(root);
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

void test_song() {
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto run = [&](engine::Engine& e, double beats) {
    double end;
    { auto g = e.lock(); end = e.beat() + beats; }
    for (int guard = 0; guard < 200000; ++guard) {
      { auto g = e.lock(); if (e.beat() >= end || !e.playing()) break; }
      e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
    }
  };
  auto count = [](const engine::Pattern& p) { int n = 0; for (auto& row : p.rows) for (auto& s : row) n += s.on; return n; };
  {  // a scene keeps its steps, tape, mutes and sounds; another scene has its own
    engine::Engine e;
    int verse;
    { auto g = e.lock(); verse = count(e.track(0).pattern); CHECK(verse > 0); e.play(); }
    run(e, 8.1);
    auto g = e.lock();
    e.store_scene(1);                                   // the chorus begins as the verse
    CHECK(e.press(0) && count(e.track(0).pattern) == 0);
    e.track(1).mix.mute = true;
    e.track(0).source()->set(3, 0.9f);
    e.stop();
    e.cue_scene(0);
    CHECK(e.playing_scene() == 0 && count(e.track(0).pattern) == verse && e.track(0).tape.empty() && !e.track(1).mix.mute);
    CHECK(std::fabs(e.track(0).source()->get(3) - 0.9f) > 0.01f);
    e.track(0).pattern.rows[7][5].on = true;            // a change to the verse stays in the verse
    e.cue_scene(1);
    CHECK(count(e.track(0).pattern) == 0 && !e.track(0).tape.empty() && e.track(1).mix.mute && std::fabs(e.track(0).source()->get(3) - 0.9f) < 0.01f);
    e.cue_scene(0);
    CHECK(count(e.track(0).pattern) == verse + 1);
    // saved and loaded, all of it, with the tape stored once
    e.song = {{0, 2}, {1, 1}}; e.song_on = true;
    std::string err;
    g.unlock(); CHECK(files::save_project(e, "song-test", &err)); g.lock();
    engine::Engine b;
    CHECK(files::load_project(b, "song-test", &err));
    CHECK(b.scene_stored(0) && b.scene_stored(1) && !b.scene_stored(2) && b.playing_scene() == 0 && b.song.size() == 2 && b.song[0].bars == 2 && b.song_on);
    CHECK(count(b.track(0).pattern) == verse + 1);
    b.cue_scene(1);
    CHECK(count(b.track(0).pattern) == 0 && !b.track(0).tape.empty() && b.track(1).mix.mute && std::fabs(b.track(0).source()->get(3) - 0.9f) < 0.01f);
    CHECK(std::filesystem::exists(files::projects_dir() + "/song-test/tape1.wav") && !std::filesystem::exists(files::projects_dir() + "/song-test/tape2.wav"));
    g.unlock(); CHECK(files::save_project(b, "song-test", &err)); g.lock();  // over itself: the tape is written again, not lost
    engine::Engine c;
    CHECK(files::load_project(c, "song-test", &err));
    c.cue_scene(1);
    CHECK(!c.track(0).tape.empty() && c.track(0).tape.audio->frames() == b.track(0).tape.audio->frames());
    // morphing on the way somewhere isn't kept
    b.cue_scene(0);
    const float was = b.track(0).source()->get(3);
    b.morph(1.0f);
    b.cue_scene(1); b.cue_scene(0);
    CHECK(std::fabs(b.track(0).source()->get(3) - was) < 1e-4f);
  }
  {  // a long message wraps: its last word is on the screen, not lost off the edge
    magpie::screen::Model m;
    magpie::display::Canvas a, b;
    m.overlay = "NOTHING TO PRESS YET · PRESS PLAY AND PLAY SOMETHING"; magpie::screen::render(a, m);
    m.overlay = "NOTHING TO PRESS YET · PRESS PLAY AND PLAY SOMETHINK"; magpie::screen::render(b, m);
    CHECK(!magpie::display::diff(a, b).empty());
  }
  {  // the song: from the top, each part its bars, and it ends
    engine::Engine e;
    { auto g = e.lock(); e.store_scene(1); e.song = {{0, 2}, {1, 1}}; e.song_on = true; e.play(); CHECK(e.playing_scene() == 0); }
    run(e, 7.9); { auto g = e.lock(); CHECK(e.playing_scene() == 0); }
    run(e, 0.3); { auto g = e.lock(); CHECK(e.playing_scene() == 1 && e.playing()); }
    run(e, 8); { auto g = e.lock(); CHECK(!e.playing()); }
  }
  {  // on the panel: undo a take, clear, SONG, + ADD's B3, and the recording that waits for PLAY
    Rig rg;
    int n0;
    { auto g = rg.e.lock(); n0 = count(rg.e.track(0).pattern); }
    rg.send(join({tap(Button::SeqRecord), tap(Button::Play)}));
    for (int k = 0; k < 4; ++k) { run(rg.e, 0.31); rg.send(pad(8)); }
    { auto g = rg.e.lock(); CHECK(count(rg.e.track(0).pattern) > n0); }
    const auto undo = join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)});
    rg.send(undo);
    { auto g = rg.e.lock(); CHECK(count(rg.e.track(0).pattern) == n0); }
    rg.send(tap(Button::SeqRecord));
    rg.send(join({down(Button::Erase), tap(Button::Seq), up(Button::Erase)}));
    { auto g = rg.e.lock(); CHECK(count(rg.e.track(0).pattern) == 0); }
    CHECK(rg.app.view() == View::Sound);
    rg.send(undo);
    { auto g = rg.e.lock(); CHECK(count(rg.e.track(0).pattern) == n0); }
    run(rg.e, 5);
    rg.send(tap(Button::Loop)); rg.send(tap(Button::Loop));
    rg.send(undo);  // undo takes a press back too
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.empty() && count(rg.e.track(0).pattern) == n0); }
    rg.send(tap(Button::Stop));
    rg.send(tap(Button::KnobFx));
    for (int i = 0; i < 12; ++i) rg.send({0xB0, 100, 0x01});
    CHECK(rg.app.model().b[2] == "ADD");
    rg.send(tap(Button::B3));
    CHECK(rg.app.model().vis == magpie::screen::Model::Vis::List);
    rg.send(tap(Button::B1));
    rg.send(scenes());
    rg.send(pad(2));                                    // store scene 2
    rg.send(tap(Button::B1));
    rg.send({0xB0, 16, 0}); rg.send({0xB0, 16, 127}); rg.send({0xB0, 16, 0});  // K1: one bar each
    rg.send(pad(1)); rg.send(pad(2)); rg.send(pad(3));  // 3 is empty: not part of it
    rg.send(tap(Button::B1));
    { auto g = rg.e.lock(); CHECK(rg.e.song_on && rg.e.song.size() == 2 && rg.e.song[0].bars == 1); }
    rg.send(join({down(Button::Shift), tap(Button::SeqRecord), up(Button::Shift)}));
    { auto g = rg.e.lock(); CHECK(rg.e.main_armed && !rg.e.main_recording()); }
    rg.send(tap(Button::Play));
    { auto g = rg.e.lock(); CHECK(rg.e.main_recording() && rg.e.playing()); }
    run(rg.e, 9);
    { auto g = rg.e.lock(); CHECK(!rg.e.playing()); }
    const auto before = files::list_dir(files::samples_dir()).size();
    rg.app.tick(1000000); rg.app.tick(1003000);         // two seconds on, it's on the card
    { auto g = rg.e.lock(); CHECK(!rg.e.main_recording()); }
    CHECK(files::list_dir(files::samples_dir()).size() == before + 1);
  }
}

struct HeapEngine { std::unique_ptr<engine::Engine> p = std::make_unique<engine::Engine>(); engine::Engine& operator*() { return *p; } };  // many to a test: too big for one stack

// Each scene has engines and effects of its own; takes run as long as they're played; steps
// lean on their notes. And the faults found on the way there.
void test_scene_sounds() {
  const Classic four;
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto until = [&](engine::Engine& e, double beat, const std::function<void()>& each = {}) {
    for (int guard = 0; guard < 400000; ++guard) {
      { auto g = e.lock(); if (e.beat() >= beat || !e.playing()) break; }
      e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
      if (each) each();
    }
  };
  auto notes = [](engine::Engine& e) { int n = 0; engine::Engine::MidiOut m; while (e.pop_midi(m)) n += (m.b[0] & 0xF0) == 0x90; return n; };
  auto count = [](const engine::Pattern& p) { int n = 0; for (auto& row : p.rows) for (auto& x : row) n += x.on; return n; };
  auto id = [](engine::Engine& e, int t, size_t p) { return p < e.track(t).lane.size() ? std::string(e.track(t).lane[p]->id()) : std::string("-"); };
  std::string err;
  {  // an engine, an effect, a bypass, a modulator and the arp, each scene its own
    HeapEngine he; auto& e = *he;
    { auto g = e.lock();
      CHECK(e.replace(1, 0, "lattice"));
      two_left(e, 1); e.keep_scene();
      e.track(1).source()->set(3, 0.2f);
      e.store_scene(1);
      CHECK(e.replace(1, 0, "swarm") && e.add(1, "chorus"));
      e.toggle_bypass(1, 1);
      const bool by = e.track(1).bypass[1];
      e.track(1).mods[0].rate = 3; e.track(1).arp.on = true; e.track(1).arp.rate = 5;
      e.track(1).source()->touch_set(1, 0.33f);
      const size_t n1 = e.track(1).lane.size();
      e.cue_scene(0);
      CHECK(id(e, 1, 0) == "lattice" && e.track(1).lane.size() == n1 - 1 && e.track(1).bypass[1] != by);
      CHECK(std::fabs(e.track(1).source()->get(3) - 0.2f) < 1e-4f && e.track(1).mods[0].rate == 7 && !e.track(1).arp.on);
      e.cue_scene(1);
      CHECK(id(e, 1, 0) == "swarm" && id(e, 1, n1 - 1) == "chorus" && e.track(1).bypass[1] == by);
      CHECK(e.track(1).mods[0].rate == 3 && e.track(1).arp.on && e.track(1).arp.rate == 5 && std::fabs(e.track(1).source()->touch_get(1) - 0.33f) < 1e-4f);
      CHECK(e.made_late == 0);
      e.track(1).arp.on = false;
      g.unlock(); CHECK(files::save_project(e, "sounds", &err)); g.lock();
    }
    // and back from the card
    HeapEngine hb; auto& b = *hb;
    { auto g = b.lock();
      CHECK(files::load_project(b, "sounds", &err) && b.playing_scene() == 1 && id(b, 1, 0) == "swarm");
      b.cue_scene(0);
      CHECK(id(b, 1, 0) == "lattice" && std::fabs(b.track(1).source()->get(3) - 0.2f) < 1e-4f && b.made_late == 0);
      b.cue_scene(1);
      CHECK(id(b, 1, 0) == "swarm" && b.track(1).mods[0].rate == 3 && std::fabs(b.track(1).source()->touch_get(1) - 0.33f) < 1e-3f);
    }
    // changing while a note rings: the join is no bigger a jump than the sound itself makes, and nothing is made late
    { auto g = b.lock(); b.track(0).pattern = engine::Pattern{}; b.scene(0).steps[0]->rows = {}; b.launch_quantize = 2; b.main_comp = 0; b.play(); }
    float prev = 0, own = 0, join = 0;
    for (int k = 0; k < 4000; ++k) {
      const int ph = k % 100;
      if (ph == 0) { auto g = b.lock(); b.note_on(1, k / 100 % 5, 1); }
      if (ph == 60) { auto g = b.lock(); b.cue_scene(1 - b.playing_scene()); }
      b.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
      for (float x : l) { const float d = std::fabs(x - prev); prev = x; if (ph >= 60 && ph < 64) join = std::max(join, d); else if (ph > 30) own = std::max(own, d); }
    }
    CHECK(own > 0.001f && join <= own * 1.5f && b.made_late == 0);
    if (join > own * 1.5f) std::printf("join %.4f own %.4f\n", static_cast<double>(join), static_cast<double>(own));
  }
  {  // one sound everywhere, locks following their device, and back again
    HeapEngine he; auto& e = *he;
    auto g = e.lock();
    e.replace(1, 0, "lattice"); two_left(e, 1);
    e.store_scene(1); e.store_scene(2);
    e.cue_scene(0); two_left(e, 1);
    CHECK(e.add(1, "chorus"));
    e.scene(1).steps[1]->set_lock(3, 2, 1, -1, 0.7f);   // on the device in place 2
    const std::string held = e.scene(1).devices[1][2].id;
    e.replace(1, 0, "swarm");
    std::vector<engine::SceneSound> was;
    int over = -1;
    CHECK(e.everywhere(1, &was, &over) == 2 && over == 0 && was.size() == 2);
    e.cue_scene(1);
    CHECK(id(e, 1, 0) == "swarm" && id(e, 1, e.track(1).lane.size() - 1) == "chorus");
    { bool found = false; for (auto& x : e.track(1).pattern.locks[3]) if (x.pos >= 0) found = id(e, 1, static_cast<size_t>(x.pos)) == held; CHECK(found); }
    e.cue_scene(0);
    e.put_back(was);
    e.cue_scene(2);
    CHECK(id(e, 1, 0) == "lattice" && e.made_late == 0);
    // no DSP for it in a scene that's full
    e.cue_scene(1);
    for (int i = 0; i < params::kDeviceCount; ++i) if (params::kDevices[i].kind == params::DeviceKind::Insert) for (int t = 0; t < 4; ++t) if (t != 1) e.add(t, params::kDevices[i].id);
    e.cue_scene(0);
    for (int i = 0; i < params::kDeviceCount; ++i) if (params::kDevices[i].kind == params::DeviceKind::Insert) e.add(1, params::kDevices[i].id);
    e.everywhere(1, nullptr, &over);
    for (int i = 0; i < 3; ++i) { e.cue_scene(i); CHECK(e.project_cost() <= params::kBudget); }
  }
  {  // a loop recorded in one scene is that scene's; overdubs are saved, not the file they began as
    HeapEngine he; auto& e = *he;
    dsp::SamplePtr loop;
    { auto g = e.lock();
      e.replace(1, 0, "looper");
      auto s = std::make_shared<dsp::Sample>(); s->l.assign(44100, 0.1f); s->r = s->l; s->path = files::samples_dir() + "/untouched.wav";
      files::save_wav(s->path, s->l, s->r, &err);
      e.track(1).source()->set_sample(s);
      e.store_scene(1);
      e.track(1).source()->action(3, true, 0);          // overdub
      CHECK(e.track(1).source()->recording());
      e.cue_scene(0);                                   // changing scene mid-take leaves this track alone
      CHECK(e.track(1).source()->recording() && e.track(1).home == 1);
      e.cue_scene(1);
    }
    std::vector<float> in(dsp::kBlock, 0.25f);
    for (int k = 0; k < 300; ++k) e.render(l.data(), r.data(), in.data(), in.data(), dsp::kBlock);
    { auto g = e.lock();
      e.track(1).source()->action(3, true, 0);
      CHECK(e.track(1).source()->unsettled() && e.to_settle());
      e.settle_all();
      CHECK(!e.track(1).source()->unsettled() && e.track(1).source()->held());
      loop = e.track(1).source()->held();
      CHECK(loop->path.empty() && std::fabs(loop->l[1000] - 0.35f) < 0.02f);
      e.cue_scene(0);
      CHECK(std::fabs(e.track(1).source()->held()->l[1000] - 0.1f) < 1e-3f);
      e.cue_scene(1);
      CHECK(e.track(1).source()->held() == loop);
      g.unlock(); CHECK(files::save_project(e, "loops", &err)); g.lock();
      g.unlock(); CHECK(files::save_project(e, "loops", &err)); g.lock();
    }
    HeapEngine hb; auto& b = *hb;
    auto g = b.lock();
    CHECK(files::load_project(b, "loops", &err));
    CHECK(std::fabs(b.track(1).source()->held()->l[1000] - 0.35f) < 0.02f);
    b.cue_scene(0);
    CHECK(std::fabs(b.track(1).source()->held()->l[1000] - 0.1f) < 1e-3f);
  }
  {  // all eight drums are saved, not only the one on the screen; undo brings any of them back
    HeapEngine he, hb; auto& e = *he; auto& b = *hb;
    auto g = e.lock();
    auto* s = e.track(0).source();
    for (int d = 0; d < 8; ++d) { s->set(0, static_cast<float>(d) / 7); s->set(3, 0.1f + 0.1f * static_cast<float>(d)); }
    s->set(0, 0);
    g.unlock(); CHECK(files::save_project(e, "drums", &err)); g.lock();
    auto g2 = b.lock();
    CHECK(files::load_project(b, "drums", &err));
    for (int d = 0; d < 8; ++d) { b.track(0).source()->set(0, static_cast<float>(d) / 7); CHECK(std::fabs(b.track(0).source()->get(3) - (0.1f + 0.1f * static_cast<float>(d))) < 1e-3f); }
    // a project from before scenes had their own engines: every scene gets the track's
    b.store_scene(1);
    g2.unlock(); CHECK(files::save_project(b, "older", &err)); g2.lock();
    std::string text;
    { std::ifstream f(files::projects_dir() + "/older/project.txt"); std::string ln; bool in_scene = false;
      while (std::getline(f, ln)) {
        if (ln == "magpie 4") ln = "magpie 1";
        if (ln.rfind("scene ", 0) == 0) in_scene = true;
        if (in_scene && (ln.rfind("touch", 0) == 0 || ln.rfind("drums", 0) == 0 || ln.rfind("sample", 0) == 0 || ln.rfind("mod ", 0) == 0 || ln.rfind("arp ", 0) == 0)) continue;
        text += ln + "\n";
      } }
    { std::ofstream f(files::projects_dir() + "/older/project.txt"); f << text; }
    HeapEngine hc; auto& c = *hc;
    auto g3 = c.lock();
    CHECK(files::load_project(c, "older", &err));
    c.cue_scene(0);
    c.track(0).source()->set(0, 5.0f / 7);
    CHECK(std::fabs(c.track(0).source()->get(3) - 0.6f) < 1e-3f && c.made_late == 0);
  }
  {  // a scene's first beat is its own, and its patterns start from their first step
    HeapEngine he; auto& e = *he;
    { auto g = e.lock();
      e.midi.notes_out = 2;
      e.store_scene(1);
      e.track(0).pattern = engine::Pattern{};
      e.track(0).pattern.length = 64;
      e.track(0).pattern.rows[2][0].on = true;          // the top of a four-bar pattern
      e.cue_scene(0);
      e.track(0).pattern = engine::Pattern{};           // silence
      e.play(); }
    until(e, 5);
    CHECK(notes(e) == 0);
    { auto g = e.lock(); e.cue_scene(1); }
    int first = -1; double at = 0;
    until(e, 9, [&] { engine::Engine::MidiOut m; auto g = e.lock(); while (e.pop_midi(m)) if ((m.b[0] & 0xF0) == 0x90 && first < 0) { first = m.b[1]; at = e.beat(); } });
    CHECK(first == 38 && std::fabs(at - 8) < 0.02);     // bar 3, but step 1 of its own four
    { auto g = e.lock(); CHECK(e.track_step(0) == 4 && e.top() == 8); }
    // the other way: into silence, and the old scene's downbeat isn't heard
    { auto g = e.lock(); e.track(0).pattern = engine::Pattern{}; e.track(0).pattern.rows[0][0].on = true; e.cue_scene(0); }
    until(e, 11.9); notes(e);
    until(e, 14); CHECK(notes(e) == 0);
    // and a loop pressed after that lines up from there
    { auto g = e.lock(); for (int k = 0; k < 16; k += 4) e.track(0).pattern.rows[0][static_cast<size_t>(k)].on = true; }
    until(e, 22);
    { auto g = e.lock(); CHECK(e.press(0) && e.track(0).tape.beats == 4); const auto& a = *e.track(0).tape.audio; float pk = 0; for (size_t k = 0; k < 2000; ++k) pk = std::max(pk, std::fabs(a.l[k])); CHECK(pk > 0.05f); }
  }
  {  // the song: an eight-beat part and then the same scene again, each from the top; a clock can drop into the middle
    HeapEngine he; auto& e = *he;
    auto g = e.lock();
    e.store_scene(1);
    e.song = {{0, 2}, {1, 3}, {0, 1}}; e.song_on = true;
    e.locate(4 * 4.0);
    CHECK(e.playing_scene() == 1 && e.song_pos() == 1 && e.song_left() == 1 && e.top() == 8);
    e.locate(0);
    CHECK(e.playing_scene() == 0 && e.song_left() == 2);
  }
  {  // a note played early is heard once, and lands on its step
    HeapEngine he; auto& e = *he;
    { auto g = e.lock(); e.midi.notes_out = 2; e.track(0).pattern = engine::Pattern{}; e.seq_rec = true; e.play(); }
    until(e, 0.93); notes(e);
    { auto g = e.lock(); e.note_on(0, 0, 1); e.record_note(0, 0, 1); }
    until(e, 1.5);
    CHECK(notes(e) == 1);
    { auto g = e.lock(); CHECK(e.track(0).pattern.rows[0][4].on && e.track(0).pattern.length == 16); }  // drums go round
    until(e, 5.5);
    CHECK(notes(e) == 1);                               // next time round the sequencer plays it
  }
  {  // a take on a synth runs as long as it's played, lined up with what's already going
    HeapEngine he; auto& e = *he;
    { auto g = e.lock(); e.replace(1, 0, "lattice"); e.track(0).pattern.length = 32; e.seq_rec = true; CHECK(e.runs_on(1) && !e.runs_on(0)); e.play(); }
    auto play = [&](double from, double to, int n) { until(e, from); { auto g = e.lock(); e.note_on(1, n, 0.8f); e.record_note(1, n, 0.8f); } until(e, to); { auto g = e.lock(); e.note_off(1, n); e.record_release(1, n); } };
    play(12.0, 13, 1);                                  // bar 4: the drums' second bar
    { auto g = e.lock(); CHECK(e.track(1).open && e.track(1).from == 8 && e.track(1).pattern.length == 32); }
    play(17.5, 25.5, 2);
    { auto g = e.lock(); CHECK(e.track(1).pattern.length == 80 && count(e.track(1).pattern) == 2); e.end_take(1);
      const auto& p = e.track(1).pattern;
      CHECK(!e.track(1).open && p.length == 128 && p.rows[0][16].on && p.rows[0][38].on && engine::kGates[p.rows[0][38].gate] == 32); }
    // ends at four bars when that's what was played, and takes no more than there's room for
    HeapEngine hb; auto& b = *hb;
    { auto g = b.lock(); b.replace(1, 0, "lattice"); b.seq_rec = true; b.play(); b.note_on(1, 0, 1); b.record_note(1, 0, 1); b.record_release(1, 0); }
    until(b, 10); { auto g = b.lock(); b.record_note(1, 3, 1); b.record_release(1, 3); }
    { auto g = b.lock(); CHECK(b.track(1).pattern.length == 48); b.stop(); CHECK(b.track(1).pattern.length == 64 && !b.track(1).open); }
    { auto g = b.lock(); b.track(1).pattern = engine::Pattern{}; b.play(); b.record_note(1, 0, 1); }
    until(b, 40); { auto g = b.lock(); CHECK(!b.track(1).open && b.track(1).pattern.length == 128); b.rec_length = engine::Engine::kRecLoop; b.track(1).pattern = engine::Pattern{}; CHECK(!b.runs_on(1)); }
  }
  {  // pressure is recorded with the note, plays back, saves, and can be drawn without a pad
    HeapEngine he; auto& e = *he;
    { auto g = e.lock(); e.replace(1, 0, "lattice"); e.seq_rec = true; e.track(0).pattern = engine::Pattern{}; e.play(); e.note_on(1, 0, 0.8f); e.record_note(1, 0, 0.8f); }
    for (int k = 1; k <= 16; ++k) { until(e, k * 0.125); auto g = e.lock(); e.pressure(1, 0, static_cast<float>(k) / 16); }
    auto g = e.lock();
    e.note_off(1, 0); e.record_release(1, 0); e.end_take(1);
    const auto& st = e.track(1).pattern.rows[0][0];
    CHECK(st.lean == 100 && st.lean_shape == 0 && engine::kGates[st.gate] == 8);
    CHECK(st.pressure(0) < 0.05f && std::fabs(st.pressure(0.5f) - 0.5f) < 0.08f && st.pressure(1) > 0.9f);
    e.seq_rec = false;
    float press = -1;
    double b0 = e.beat();
    g.unlock();
    until(e, 4 + 1.5); { auto g2 = e.lock(); CHECK(e.track(1).source()->touch_live(&press) > 0 && std::fabs(press - 0.75f) < 0.12f); (void)b0; }
    { auto g2 = e.lock(); e.stop();
      g2.unlock(); CHECK(files::save_project(e, "press", &err)); g2.lock();
      HeapEngine hb; auto& b = *hb; auto g3 = b.lock();
      CHECK(files::load_project(b, "press", &err));
      const auto& x = b.track(1).pattern.rows[0][0];
      CHECK(x.lean == 100 && x.curve == e.track(1).pattern.rows[0][0].curve); }
    engine::Step d; d.lean = 50; d.lean_shape = 1;
    CHECK(std::fabs(d.pressure(1) - 0.5f) < 1e-4f && d.pressure(0) == 0);
    d.lean_shape = 3; CHECK(std::fabs(d.pressure(0.5f) - 0.5f) < 1e-3f);
    d.lean = 0; CHECK(d.pressure(0.5f) == 0);
  }
  {  // MORPH arrives with the whole scene, and doesn't run on to the one after
    HeapEngine he; auto& e = *he;
    auto g = e.lock();
    e.replace(1, 0, "lattice"); e.store_scene(1); e.store_scene(2); e.replace(1, 0, "swarm"); e.track(0).pattern = engine::Pattern{};
    e.cue_scene(1);
    const int had = count(e.track(0).pattern);
    e.morph(0.5f); CHECK(id(e, 1, 0) == "lattice");
    e.morph(1.0f); CHECK(e.playing_scene() == 2 && id(e, 1, 0) == "swarm" && count(e.track(0).pattern) == 0);
    e.morph(1.0f); CHECK(e.playing_scene() == 2);
    e.cue_scene(1); CHECK(count(e.track(0).pattern) == had && had > 0);
  }
  {  // on the panel: the take that runs on, undo, pressure's page, and one sound in every scene
    Rig rg;
    { auto g = rg.e.lock(); rg.e.replace(1, 0, "lattice"); }
    rg.send(tap(Button::PadBank));
    rg.send(tap(Button::SeqRecord));
    CHECK(rg.app.overlay().find("RUNS ON") != std::string::npos);
    rg.send(tap(Button::Play));
    until(rg.e, 0.5);
    rg.send(pad(3)); until(rg.e, 6); rg.send(pad(5)); until(rg.e, 6.5);
    rg.app.tick(5000);
    rg.send(tap(Button::SeqRecord));
    CHECK(rg.app.overlay().rfind("TAKE · 2 BARS", 0) == 0);
    { auto g = rg.e.lock(); CHECK(rg.e.track(1).pattern.length == 32); }
    rg.send(join({tap(Button::Sample), tap(Button::Seq)}));
    for (int k = 0; k < 3; ++k) rg.send(tap(Button::B1));  // NOTE, and its last page
    CHECK(rg.app.model().vis == magpie::screen::Model::Vis::Press && rg.app.model().rows[0][0].label == "PRESS");
    rg.send({0xB0, 16, 0}); rg.send({0xB0, 16, 60}); rg.send({0xB0, 16, 100});
    { auto g = rg.e.lock(); const auto& st = rg.e.track(1).pattern.rows[0][2]; bool any = false; for (auto& x : rg.e.track(1).pattern.rows[0]) any |= x.lean > 0; (void)st; CHECK(any || !rg.e.track(1).pattern.rows[0][0].on); }
    rg.send(tap(Button::B2));  // the sound
    CHECK(rg.app.model().vis == magpie::screen::Model::Vis::Grid);
    rg.send(scenes());
    rg.send(pad(2));
    { auto g = rg.e.lock(); CHECK(rg.e.scene_stored(1) && rg.e.playing_scene() == 1); rg.e.replace(1, 0, "swarm"); }
    rg.send(join({down(Button::Shift), tap(Button::B2), up(Button::Shift)}));
    CHECK(rg.app.overlay().find("1 MORE SCENE") != std::string::npos);
    { auto g = rg.e.lock(); CHECK(rg.e.scene(0).devices[1][0].id == "swarm"); }
    rg.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    { auto g = rg.e.lock(); CHECK(rg.e.scene(0).devices[1][0].id == "lattice"); }
  }
}

// A second sound that comes in when a note is held or leaned on, while the first stays.
void test_second_sound() {
  const Classic four;
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto secs = [&](engine::Engine& e, double t) { float pk = 0; for (int k = 0; k < t * 44100 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) pk = std::max(pk, std::fabs(x)); } return pk; };
  auto in = [](engine::Engine& e, int t) { int n = 0; for (auto& j : e.track(t).joining) n += j.on && j.in; return n; };
  std::string err;
  HeapEngine h; auto& e = *h;
  {
    auto g = e.lock();
    CHECK(!e.set_second(1, "swarm"));                    // nothing on the track yet
    e.replace(1, 0, "lattice"); two_left(e, 1); e.keep_scene();
    const size_t n = e.track(1).lane.size();
    e.track(1).mods[0].targets[0] = {2, 0, 0.5f};
    CHECK(!e.set_second(0, "swarm") && e.track(0).source()->id() == "strike" && !e.track(0).second());  // drums play alone
    CHECK(!e.set_second(1, "strike") && !e.set_second(1, "echo") && e.set_second(1, "swarm"));
    CHECK(e.track(1).lane.size() == n + 1 && e.track(1).second() && e.track(1).second()->id() == "swarm" && e.track(1).mods[0].targets[0].pos == 3);
    CHECK(!e.move(1, 1, 1) && !e.move(1, 2, -1));        // it stays beside the first
    CHECK(e.add(1, "chorus", 1) && e.track(1).lane[2]->id() == "chorus" && e.add(1, "flanger") && !e.has_room(1) && !e.add(1, "phaser") && e.remove(1, static_cast<int>(e.track(1).lane.size()) - 1));  // and takes no effect's place
    e.track(1).source()->set(params::param_index(e.track(1).source()->spec(), "TUNING"), 0.5f);
    e.track(1).second()->join = {dsp::pick_at(dsp::kByHold, 3), 0.3f, 0.8f, 1.0f, 0};
    e.track(0).pattern = engine::Pattern{};
    e.note_on(1, 4, 0.9f);
  }
  secs(e, 0.1);
  { auto g = e.lock(); CHECK(in(e, 1) == 0); e.note_off(1, 4); }
  secs(e, 1.0);
  { auto g = e.lock(); CHECK(in(e, 1) == 0 && e.track(1).join_gain == 0); e.note_on(1, 4, 0.9f); }  // a tap never brings it in
  secs(e, 1.0);
  { auto g = e.lock(); CHECK(in(e, 1) == 1 && e.track(1).join_gain > 0.8f && e.track(1).first_gain > 0.999f);
    CHECK(e.track(1).second()->tuning() == e.track(1).source()->tuning());
    e.track(1).second()->join[dsp::kJoinFirst] = 0.0f; }
  secs(e, 0.6);
  { auto g = e.lock(); CHECK(e.track(1).first_gain < 0.2f); e.note_off(1, 4); CHECK(in(e, 1) == 0); }
  secs(e, 0.6);
  { auto g = e.lock(); CHECK(e.track(1).first_gain > 0.95f);
    e.track(1).second()->join[dsp::kJoinFirst] = 1; e.track(1).second()->join[dsp::kJoinBy] = dsp::pick_at(dsp::kByLean, 3); e.note_on(1, 2, 0.9f); }
  secs(e, 1.0);
  { auto g = e.lock(); CHECK(in(e, 1) == 0); e.pressure(1, 2, 0.8f); }                             // only leaning does it now
  secs(e, 0.3);
  { auto g = e.lock(); CHECK(in(e, 1) == 1 && e.track(1).join_gain > 0.5f); e.note_off(1, 2);
    // steps do the same: a short one is a tap, a long one brings it in, and a drawn lean too
    e.track(1).second()->join[dsp::kJoinBy] = dsp::pick_at(dsp::kByEither, 3);
    auto& p = e.track(1).pattern;
    p = engine::Pattern{}; p.rows[0][0].on = true; p.rows[0][0].gate = 1; e.play(); }
  secs(e, 1.5);
  { auto g = e.lock(); bool any = false; for (auto& j : e.track(1).joining) any |= j.in && j.on; CHECK(!any);
    e.stop(); e.track(1).pattern.rows[0][0].gate = 10; e.play(); }
  secs(e, 0.9);
  { auto g = e.lock(); CHECK(in(e, 1) == 1); e.stop(); CHECK(in(e, 1) == 0);
    // saved, and each scene has its own, even twice the same engine
    e.store_scene(1);
    CHECK(e.set_second(1, "lattice") && e.track(1).second()->join[dsp::kJoinLevel] > 0.79f);
    e.track(1).source()->set(1, 0.1f); e.track(1).second()->set(1, 0.9f);
    e.cue_scene(0); CHECK(e.track(1).second()->id() == "swarm");
    e.cue_scene(1); CHECK(e.track(1).second()->id() == "lattice" && std::fabs(e.track(1).source()->get(1) - 0.1f) < 1e-4f && std::fabs(e.track(1).second()->get(1) - 0.9f) < 1e-4f);
    CHECK(e.made_late == 0); }
    CHECK(files::save_project(e, "second", &err));
  { HeapEngine hb; auto& b = *hb; auto g = b.lock();
    CHECK(files::load_project(b, "second", &err) && b.track(1).second() && b.track(1).second()->id() == "lattice");
    CHECK(std::fabs(b.track(1).second()->join[dsp::kJoinLevel] - 0.8f) < 1e-3f && std::fabs(b.track(1).second()->get(1) - 0.9f) < 1e-3f);
    b.cue_scene(0); CHECK(b.track(1).second() && b.track(1).second()->id() == "swarm" && b.made_late == 0);
    CHECK(b.set_second(1, "") && !b.track(1).second() && b.track(1).mods[0].targets[0].pos == 2 + 1);   // the chorus is still in front of it
    CHECK(b.set_second(1, "sampler") && b.replace(1, 0, "stream") && !b.track(1).second()); }
  // each kind makes a sound, and stays finite and under full scale
  Rig rg;
  { auto g = rg.e.lock(); rg.e.replace(1, 0, "lattice"); rg.e.track(0).pattern = engine::Pattern{}; }
  rg.send(tap(Button::PadBank));
  rg.send(tap(Button::B1)); rg.send(tap(Button::B1));
  CHECK(rg.app.model().view == "2ND" && rg.app.model().rows[0][0].value == "OFF");
  for (int kind = 1; kind < 6; ++kind) {
    rg.send({0xB0, 16, 0}); rg.send({0xB0, 16, 127}); rg.send({0xB0, 16, static_cast<uint8_t>(kind * 21 + 10)});
    const auto m = rg.app.model();
    CHECK(m.rows[0][0].value != "OFF" && m.rows[1][1].value == "STAYS");
    { auto g = rg.e.lock(); CHECK(rg.e.track(1).second() != nullptr); rg.e.note_on(1, 0, 0.8f); }
    secs(rg.e, 0.9);
    { auto g = rg.e.lock(); rg.e.pressure(1, 0, 0.9f); CHECK(in(rg.e, 1) == 1); rg.e.track(1).source()->kill(); }
    const float pk = secs(rg.e, 0.8);
    CHECK(pk > 0.01f && pk < 1.0f);
    { auto g = rg.e.lock(); rg.e.note_off(1, 0); }
  }
  rg.send(tap(Button::SampleSelect));
  CHECK(rg.app.model().b[1] == "TO: 2ND");
}

// LEAN: pressure moving the filter, the effects, a send and anything else.
// RANDOM one way is RANDOM both ways, moved up: it still goes everywhere
void test_random_mod() {
  engine::Engine e; float l[dsp::kBlock], r[dsp::kBlock];
  for (bool both : {true, false}) {
    auto& m = e.track(0).mods[0]; m = {}; m.type = engine::Modulator::Random; m.rate = 5; m.bipolar = both;
    float lo = 9, hi = -9;
    for (int k = 0; k < 40000; ++k) { e.render(l, r, nullptr, nullptr, dsp::kBlock); lo = std::min(lo, m.out); hi = std::max(hi, m.out); }
    CHECK(hi > 0.8f); CHECK(lo < (both ? -0.7f : 0.15f)); CHECK(lo >= (both ? -1.0f : 0.0f));
  }
}

// Three cores give the very same sound as one: every sample, with tracks listening to and recording each other
void test_cores() {
  engine::Engine one, three;
  three.set_cores(3); CHECK(three.cores() == 3 && one.cores() == 1);
  auto dress = [](engine::Engine& e) {
    auto g = e.lock();
    e.replace(1, 0, "wavetable"); e.replace(2, 0, "swarm"); e.replace(3, 0, "looper");
    CHECK(e.add(0, "drive")); CHECK(e.add(0, "comp")); CHECK(e.add(1, "comp")); CHECK(e.add(1, "echo")); CHECK(e.add(2, "comp")); CHECK(e.add(2, "grains")); CHECK(e.add(3, "reverb"));
    auto listen = [&](int t, int to) { for (auto& d : e.track(t).lane) if (d->id() == "comp") { const int sc = params::param_index(d->spec(), "SIDECH"), th = params::param_index(d->spec(), "THRESH"); d->set(sc, params::to_norm(d->spec().params[static_cast<size_t>(sc)], static_cast<float>(to))); d->set(th, 0.15f); } };
    listen(0, 3);  // a track that comes later: last period's
    listen(1, 1);  // one before: this period's, so it waits
    listen(2, 2);
    e.track(3).rec_from = 2;
    e.track(1).mix.send[2] = 0.4f; e.track(2).mix.send[0] = 0.3f;
    for (int t : {1, 2}) for (int s = 0; s < 16; s += 3) { auto& x = e.track(t).pattern.rows[0][static_cast<size_t>(s)]; x.on = true; x.note = s % 7; x.vel = 0.8f; x.span = 2; }
    e.play();
  };
  dress(one); dress(three);
  std::array<float, dsp::kBlock> a{}, b{}, c{}, d{};
  int differ = 0; float peak = 0;
  for (int k = 0; k < 3000; ++k) {
    if (k == 300) for (auto* e : {&one, &three}) { auto g = e->lock(); e->track(3).source()->action(3, true, 1); }  // LOOPER starts recording track 2
    if (k == 1500) for (auto* e : {&one, &three}) { auto g = e->lock(); e->track(3).source()->action(3, true, 1); e->track(3).rec_from = 4; e->track(0).rec_from = 3; }
    one.render(a.data(), b.data(), nullptr, nullptr, dsp::kBlock); three.render(c.data(), d.data(), nullptr, nullptr, dsp::kBlock);
    for (size_t s = 0; s < a.size(); ++s) { differ += a[s] != c[s] || b[s] != d[s]; peak = std::max(peak, std::fabs(a[s])); }
    if (k == 2000) { three.set_cores(1); three.set_cores(3); }  // changed in the middle of the song
  }
  if (differ) std::printf("%d samples differ\n", differ);
  CHECK(differ == 0); CHECK(peak > 0.05f); CHECK(three.tally.periods == 3000);
  // the menu: one or three, and COMPARE only while something plays
  Rig r;
  auto pick = [&](const std::string& name) {
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)}), 400);
    const auto m = r.app.model();
    const auto at = std::find(m.items.begin(), m.items.end(), name) - m.items.begin();
    for (auto k = static_cast<std::ptrdiff_t>(m.index); k < at; ++k) r.send({0xB0, 100, 1}, 30);
    r.send(tap(Button::EncoderPush), 400);
  };
  pick("SOUND CORES: 1 OR 3"); CHECK(r.e.cores() == 3); pick("SOUND CORES: 1 OR 3"); CHECK(r.e.cores() == 1);
  pick("COMPARE CORES"); CHECK(r.e.cores() == 1 && r.app.model().overlay.find("PRESS PLAY") != std::string::npos);
}

void test_lean() {
  const Classic four;
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  float bright = 0;
  auto secs = [&](engine::Engine& e, double t) {  // loudness, and how bright it was
    double sum = 0, diff = 0; float prev = 0; int n = 0;
    for (int k = 0; k < t * 44100 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) { sum += x * x; diff += (x - prev) * (x - prev); prev = x; ++n; } }
    bright = static_cast<float>(std::sqrt(diff / std::max(1e-12, sum)));
    return static_cast<float>(std::sqrt(sum / std::max(1, n)));
  };
  std::string err;
  auto fresh = [&](engine::Engine& e, const char* id) { e.replace(0, 0, id); e.track(0).pattern = engine::Pattern{}; e.main_comp = 0; e.track(0).source()->touch.fill(0); };
  {  // the filter: shut at rest, open under the finger, and shut again
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); fresh(e, "wavetable"); e.note_on(0, 12, 0.9f); }
    secs(e, 0.4); secs(e, 0.3); const float open = bright;
    { auto g = e.lock(); CHECK(e.set_lean(0, engine::kLeanFilter, 0.8f)); }
    secs(e, 0.4); secs(e, 0.3); const float shut = bright;
    { auto g = e.lock(); e.pressure(0, 12, 1); }
    secs(e, 0.4); secs(e, 0.3); const float leaned = bright;
    { auto g = e.lock(); e.pressure(0, 12, 0); }
    secs(e, 1.0); secs(e, 0.3);
    CHECK(shut < open * 0.6f && leaned > open * 0.9f && bright < open * 0.6f);
    { auto g = e.lock(); e.set_lean(0, engine::kLeanFilter, -0.8f); }
    secs(e, 0.4); secs(e, 0.3); CHECK(bright > open * 0.9f);
    { auto g = e.lock(); e.pressure(0, 12, 1); } secs(e, 0.4); secs(e, 0.3); CHECK(bright < open * 0.6f);
    { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.95f); e.note_off(0, 12); } secs(e, 2); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.01f); }
  }
  {  // the echo: nothing in until I lean, and it rings on after I let go
    HeapEngine h; auto& e = *h;
    size_t p = 0;
    { auto g = e.lock(); fresh(e, "lattice"); for (size_t i = 0; i < e.track(0).lane.size(); ++i) if (e.track(0).lane[i]->id() == "echo") p = i;
      e.track(0).source()->set(6, 0.1f);
      CHECK(e.track(0).bypass[p] && e.set_lean(0, engine::kLeanEcho, 1.0f) && !e.track(0).bypass[p]);
      CHECK(e.track(0).lane[p]->get(0) > 0.5f && e.track(0).lane[p]->get(2) < 0.01f); }
    auto stab = [&](float press) { { auto g = e.lock(); e.note_on(0, 0, 0.9f); e.pressure(0, 0, press); } secs(e, 0.25); { auto g = e.lock(); e.note_off(0, 0); } secs(e, 0.35); return secs(e, 0.8); };
    const float dry = stab(0), wet = stab(1);
    CHECK(wet > 0.003f && dry < wet * 0.05f);
    { auto g = e.lock(); CHECK(e.set_lean(0, engine::kLeanReverb, 0.5f)); CHECK(e.track(0).lane[p]->get(2) > 0.5f);
      e.set_lean(0, engine::kLeanEcho, 0); CHECK(!e.track(0).bypass[p] && e.track(0).lane[p]->get(0) < 0.01f);
      e.set_lean(0, engine::kLeanReverb, 0.01f); CHECK(e.track(0).bypass[p] && e.track(0).lean[engine::kLeanReverb] == 0); }  // back as it was found
  }
  {  // drive, grains and the send
    HeapEngine h; auto& e = *h;
    auto g = e.lock(); fresh(e, "lattice");
    CHECK(e.set_lean(0, engine::kLeanDrive, 1) && e.set_lean(0, engine::kLeanGrains, 1) && e.set_lean(0, engine::kLeanSend, 0.5f));
    CHECK(e.track(0).mix.send[1] > 0.6f);
    e.note_on(0, 0, 0.9f);
    g.unlock(); secs(e, 0.2); g.lock();
    CHECK(e.track(0).send_was[1] < 1e-4f);
    for (auto& d : e.track(0).lane) if (d->id() == "drive") CHECK(d->value(params::param_index(d->spec(), "WET")) < 0.5f);
    e.pressure(0, 0, 1);
    g.unlock(); secs(e, 0.4); g.lock();
    CHECK(std::fabs(e.track(0).send_was[1] - 0.35f) < 0.03f);
    for (auto& d : e.track(0).lane) if (d->id() == "drive") CHECK(d->value(params::param_index(d->spec(), "WET")) > 90);
    e.set_lean(0, engine::kLeanSend, 0); CHECK(e.track(0).mix.send[1] == 0);
  }
  {  // any setting, the mixer strip, by holding instead, from steps; saved, and each scene its own
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); fresh(e, "lattice");
      auto& m = e.track(0).mods[engine::kLeanMod];
      CHECK(m.type == engine::Modulator::Lean && !m.bipolar);
      m.targets[0] = {engine::kMixPos, engine::kMixLevel, -0.5f}; m.targets[1] = {1, 2, 0.4f};
      two_left(e, 0); e.add(0, "chorus", 1); e.set_second(0, "swarm"); CHECK(m.targets[0].pos == engine::kMixPos && m.targets[1].pos == 3);
      e.set_second(0, ""); e.remove(0, 1); CHECK(m.targets[0].pos == engine::kMixPos && m.targets[1].pos == 1);
      m.shape = engine::kLeanHold; m.rate = 2; m.curve = 2;
      e.set_lean(0, engine::kLeanFilter, 0.6f);
      auto& st = e.track(0).pattern.rows[0][0]; st.on = true; st.gate = 10; st.lean = 100; st.lean_shape = 1;
      e.note_on(0, 0, 1); e.pressure(0, 0, 1); }
    secs(e, 0.1); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.05f); }     // held only now, and pressing doesn't count
    secs(e, 0.6); { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.9f && std::fabs(e.track(0).mix_mod[engine::kMixLevel] + 0.5f) < 0.06f); e.note_off(0, 0); }
    secs(e, 1);
    { auto g = e.lock(); e.track(0).mods[engine::kLeanMod].shape = engine::kLeanPress; e.play(); }
    secs(e, 0.9); { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.1f); e.stop(); }
    secs(e, 1); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.01f);
      e.store_scene(1); e.set_lean(0, engine::kLeanFilter, 0); e.track(0).mods[engine::kLeanMod].targets[0] = {};
      e.cue_scene(0); CHECK(std::fabs(e.track(0).lean[engine::kLeanFilter] - 0.6f) < 1e-4f && e.track(0).mods[engine::kLeanMod].targets[0].pos == engine::kMixPos);
      e.cue_scene(1); CHECK(e.track(0).lean[engine::kLeanFilter] == 0); }
      CHECK(files::save_project(e, "lean", &err));
    HeapEngine hb; auto& b = *hb; auto g = b.lock();
    b.track(0).lean[2] = 0.4f;
    CHECK(files::load_project(b, "lean", &err) && b.track(0).lean[2] == 0);
    b.cue_scene(0);
    const auto& m = b.track(0).mods[engine::kLeanMod];
    CHECK(std::fabs(b.track(0).lean[engine::kLeanFilter] - 0.6f) < 1e-3f && m.type == engine::Modulator::Lean && m.curve == 2 && m.rate == 2 && m.targets[0].pos == engine::kMixPos && std::fabs(m.targets[0].amount + 0.5f) < 1e-3f);
  }
  {  // a finger the arp plays for, and one on a slice, lean too, and let go
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); fresh(e, "lattice"); e.track(0).arp.on = true; e.track(0).arp.octaves = 3; e.track(0).arp.mode = 0; e.note_on(0, 0, 1); e.pressure(0, 0, 0.8f); }
    secs(e, 0.6); { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.6f); e.note_off(0, 0); }
    secs(e, 1.2); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.02f); e.track(0).arp.on = false; e.replace(0, 0, "looper"); e.pressure(0, 3, 1); }
    secs(e, 0.3); { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.8f); e.finger_up(0, 3); }
    secs(e, 1); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.02f); }
  }
  // on the panel
  Rig rg;
  auto knob = [&](int k, int v) { rg.send({0xB0, static_cast<uint8_t>(16 + k), 64}); rg.send({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(v)}); };
  { auto g = rg.e.lock(); rg.e.replace(0, 0, "lattice"); rg.e.track(0).pattern = engine::Pattern{}; }
  for (int i = 0; i < 3; ++i) rg.send(tap(Button::B1));
  CHECK(rg.app.model().view == "LEAN" && rg.app.model().rows[0][1].label == "ECHO" && rg.app.model().rows[1][2].label.rfind("TO ", 0) == 0);
  knob(1, 120);
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).lean[engine::kLeanEcho] > 0.8f); }
  CHECK(rg.app.overlay() == "LEANING SENDS TO THE ECHO" && rg.app.model().items[0].rfind("ECHO +", 0) == 0);
  const auto undo = join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)});
  rg.send(undo);
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).lean[engine::kLeanEcho] == 0); for (size_t i = 0; i < rg.e.track(0).lane.size(); ++i) if (rg.e.track(0).lane[i]->id() == "echo") CHECK(rg.e.track(0).bypass[i]); }
  rg.send(tap(Button::KnobFx));
  rg.send(down(Button::B2));
  rg.send({0xB0, 100, 0x7F});                           // one back from △ is LEAN
  rg.send({0xB0, 16, 30}); rg.send({0xB0, 16, 70});
  rg.send(up(Button::B2));
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).mods[engine::kLeanMod].targets[0].pos >= 1); }
  rg.send(tap(Button::B2));
  CHECK(rg.app.model().device == "MOD LEAN · PRESSURE" && rg.app.model().rows[0][0].value == "PRESS");
  rg.send(tap(Button::B2)); rg.send(tap(Button::Mute));
  rg.send(down(Button::B2)); rg.send({0xB0, 18, 60}); rg.send({0xB0, 18, 100}); rg.send(up(Button::B2));
  { auto g = rg.e.lock(); bool mixed = false; for (auto& tg : rg.e.track(0).mods[engine::kLeanMod].targets) mixed |= tg.pos == engine::kMixPos && tg.param == engine::kMixFilter; CHECK(mixed && !rg.e.track(0).mix.solo); }
  CHECK(rg.app.model().page == "1/4");  // letting go after mapping doesn't turn the page
  rg.send(tap(Button::B2)); CHECK(rg.app.model().page == "2/4");
}

// Presets: every factory one loads whole, sounds, and isn't another one again.
void test_presets() {
  std::filesystem::remove_all(files::presets_dir());  // from the last time this ran
  auto& lib = magpie::modules::Library::get();
  lib.scan_presets(files::presets_dir());
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  for (const char* engine : {"strike", "lattice", "wavetable", "swarm", "sampler", "stretch", "stream", "looper", "phasebend.syn", "slicer", "shuffle", "mosaic", "crumbs"}) {
    const bool pieces = dsp::cuts_samples(engine);
    const auto all = lib.presets(engine);
    CHECK(all.size() >= 20);
    if (pieces || dsp::make_device(engine)->has_touch()) for (const auto* p : all) CHECK(!p->kind.empty());  // every instrument sound says what it's for
    std::vector<std::array<float, 6>> prints;
    std::vector<std::vector<float>> takes;
    for (size_t i = 0; i < all.size(); ++i) {
      Rig rg;
      { auto g = rg.e.lock(); rg.e.replace(0, 0, engine); rg.e.track(0).pattern = engine::Pattern{}; }
      rg.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
      CHECK(rg.app.model().b[2] == "SAVE");
      for (size_t k = 0; k <= i; ++k) rg.send({0xB0, 100, 0x01});
      CHECK(rg.app.model().b[2] == "KEEP");
      // every line of it says something this engine understands
      { auto g = rg.e.lock();
        auto* d = rg.e.track(0).source();
        for (const auto& x : all[i]->settings) if (x.part == 0) {
          const auto& ps = d->spec().params[params::param_index(d->spec(), x.label)];
          bool ok = !ps.names;
          for (int k = 0; k < ps.count; ++k) ok |= x.value == ps.names[k];
          if (!ok) std::printf("%s %s: %s %s\n", engine, all[i]->name.c_str(), x.label.c_str(), x.value.c_str());
          CHECK(ok);
        } else if (x.part >= 1 && x.part <= 8 && x.label == "MODEL") {
          bool ok = false;
          const auto& vm = params::kStrikeVoices[x.part - 1];
          for (int k = 0; k < vm.count; ++k) ok |= x.value == vm.models[k];
          if (!ok) std::printf("%s drum %d: %s\n", all[i]->name.c_str(), x.part, x.value.c_str());
          CHECK(ok);
        } }
      if (std::string_view(engine) == "looper") continue;
      // eight drums, or a low and a high note held a while
      std::array<float, 6> print{};
      std::vector<float> heard;
      float peak = 0;
      if (std::string_view(engine) == "stream") { auto g = rg.e.lock(); rg.e.play(); }
      for (int k = 0; k < (std::string_view(engine) == "stream" ? 1900 : 900); ++k) {
        if (k % 100 == 0) { auto g = rg.e.lock(); const bool dr = std::string_view(engine) == "strike"; const int base = std::string_view(engine) == "sampler" ? 60 : 0; if (std::string_view(engine) == "shuffle") { if (k == 0) rg.e.note_on(0, dsp::Shuffle::kTheLoop, 0.9f); } else if (pieces) { if (k < 800) { const int by = std::string_view(engine) == "mosaic" ? 2 : 1; rg.e.note_off(0, (k / 100 - 1) * by); rg.e.note_on(0, k / 100 * by, 0.9f); } else rg.e.note_off(0, 7 * (std::string_view(engine) == "mosaic" ? 2 : 1)); } else if (dr) { if (k < 800) rg.e.note_on(0, k / 100, 0.9f); } else if (k == 0) { rg.e.note_on(0, base, 0.9f); if (std::string_view(engine) == "stretch") rg.e.track(0).source()->action(3, true, 1); } else if (k == 300) rg.e.note_on(0, base + 7, 0.6f); else if (k == 600) { rg.e.note_off(0, base); rg.e.note_off(0, base + 7); } }
        rg.e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
        float prev = 0;
        for (size_t q = 0; q < l.size(); q += 16) heard.push_back(l[q]);
        for (float x : l) { peak = std::max(peak, std::fabs(x)); const auto part = static_cast<size_t>(k / 300 % 3); print[part] += x * x; print[part + 3] += (x - prev) * (x - prev); prev = x; }
      }
      const bool sound = peak > 0.01f && peak < 1.0f;
      if (!sound) std::printf("%s %s: peak %.3f\n", engine, all[i]->name.c_str(), static_cast<double>(peak));
      CHECK(sound);
      bool twin = false;
      const std::string_view kind = engine;
      if (kind == "stream" || kind == "stretch" || pieces) {  // the same file every time: only the very same audio counts as a twin
        const bool recording_only = all[i]->name == "LAYER ON TOP" || all[i]->name == "FADING MEMORY" || all[i]->name == "TWO BAR LOOP";  // SOS is about the next take, and the test file is two bars long
        for (const auto& h : takes) { double diff = 0, sum = 1e-9; for (size_t k = 0; k < h.size(); ++k) { diff += (h[k] - heard[k]) * (h[k] - heard[k]); sum += h[k] * h[k]; } twin |= diff < sum * 0.001 && !recording_only; }
        takes.push_back(heard);
      } else for (const auto& p : prints) { float d = 0; for (size_t k = 0; k < 6; ++k) d += std::fabs(std::log((print[k] + 1e-4f) / (p[k] + 1e-4f))); twin |= d < 0.08f; }
      if (twin) std::printf("%s %s sounds like another one\n", engine, all[i]->name.c_str());
      CHECK(!twin);
      prints.push_back(print);
    }
  }
  // back, keep, undo, and saving your own
  Rig rg;
  { auto g = rg.e.lock(); rg.e.replace(0, 0, "lattice"); rg.e.track(0).source()->set(8, 0.5f); rg.e.track(0).source()->set(1, 0.123f); }
  const auto presets = join({down(Button::Shift), tap(Button::B3), up(Button::Shift)});
  rg.send(presets); while (rg.app.model().items[static_cast<size_t>(rg.app.model().index)] != "KALIMBA + GLITCH") rg.send({0xB0, 100, 0x01});
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).second() && std::fabs(rg.e.track(0).source()->get(8) - 0.5f) < 1e-4f); }  // KALIMBA + GLITCH, in my own tuning
  rg.send(tap(Button::B1));
  { auto g = rg.e.lock(); CHECK(!rg.e.track(0).second() && std::fabs(rg.e.track(0).source()->get(1) - 0.123f) < 1e-4f); }
  rg.send(presets); while (rg.app.model().items[static_cast<size_t>(rg.app.model().index)] != "KALIMBA + GLITCH") rg.send({0xB0, 100, 0x01}); rg.send(tap(Button::EncoderPush));
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).second()); rg.e.set_lean(0, 1, 0.8f); rg.e.track(0).source()->set(5, 0.777f); }
  rg.send(presets); rg.send(tap(Button::EncoderPush)); rg.send(tap(Button::B3));  // it asks for a name, with one suggested
  CHECK(rg.app.overlay().rfind("SAVED LATTICE-", 0) == 0);
  rg.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
  { auto g = rg.e.lock(); CHECK(!rg.e.track(0).second() && std::fabs(rg.e.track(0).source()->get(1) - 0.123f) < 1e-4f); }
  rg.send(presets);
  CHECK(rg.app.model().notes[1] == "YOURS");
  rg.send({0xB0, 100, 0x01});
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).second() && std::fabs(rg.e.track(0).lean[1] - 0.8f) < 0.01f && std::fabs(rg.e.track(0).source()->get(5) - 0.777f) < 0.005f); }
}

// The screen in words: whole when it's new, then only what I change. And the settings that make it easier to use.
void test_words() {
  CHECK(in_words("TRACK 2 · LATTICE") == "track 2, lattice"); CHECK(in_words("PAGE −") == "page back"); CHECK(in_words("△1 → □2") == "triangle 1 to square 2"); CHECK(in_words("— ").find("none") != std::string::npos);
  for (const char* s : {"", "·", "\xE2\x96", "+ ADD A SOUND", "ÿ\x01\x7f"}) for (char c : in_words(s)) CHECK(c >= 32 && c < 127);  // it travels as 7-bit MIDI
  CHECK(in_words("BD") == "kick"); CHECK(in_words("DRUM HH C") == "drum closed hat"); CHECK(in_words("STEP 5: SD") == "step 5: snare"); CHECK(in_words("NO SD CARD") == "no S D card"); CHECK(in_words("SDX") == "sdx");
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  setenv("MAGPIE_ROOT", "/tmp/magpie-words", 1);
  std::filesystem::remove_all("/tmp/magpie-words"); std::filesystem::create_directories("/tmp/magpie-words/MAGPIE");
  Rig r; r.app.start();
  auto wait = [&](int ms) { std::string all; for (int i = 0; i < ms / 20; ++i) { const int n = r.app.spoken_count(); r.t += 20; r.app.tick(r.t); if (r.app.spoken_count() != n) all += "[" + r.app.spoken() + "]"; } return all; };
  auto has = [](const std::string& s, const char* w) { return s.find(w) != std::string::npos; };
  CHECK(wait(1000).empty());  // off until it's asked for
  midi::Message hello; hello.kind = midi::Kind::SysEx; hello.sysex = {0x7D, 0x43, 0x48, 0x02};
  { auto g = r.e.lock(); r.app.midi().receive(hello, 0); }
  auto s = wait(1000); CHECK(has(s, "Track 1.") && has(s, "strike") && has(s, "Knobs: drum") && has(s, "3 engine"));
  { auto g = r.e.lock(); auto& o = r.app.midi().speak_out; CHECK(o.size() > 20 && o.front() == 0xF0 && o.back() == 0xF7 && o[1] == 0x7D && o[4] == 0x01); size_t ends = 0; for (uint8_t b : o) ends += b >= 0x80; CHECK(ends == 2); o.clear(); }
  CHECK(wait(3000).empty());  // nothing changed, nothing said
  r.send(tap(Button::Play)); s = wait(1500); CHECK(has(s, "playing")); CHECK(wait(4000).empty());  // the music moving the picture isn't news
  r.send(tap(Button::Stop)); CHECK(has(wait(1500), "stopped"));
  r.send(tap(Button::B3)); s = wait(1500); CHECK(has(s, "engines") && has(s, " of "));
  r.send({0xB0, 100, 0x01}); s = wait(1000); CHECK(!has(s, "Buttons") && has(s, " of "));
  r.send(tap(Button::B1)); wait(1500);
  for (int v = 0; v < 128; v += 4) { r.send({0xB0, 17, static_cast<uint8_t>(v)}); r.t += 15; r.app.tick(r.t); }
  s = wait(1500); CHECK(has(s, "model")); CHECK(std::count(s.begin(), s.end(), '[') <= 2);  // where it stopped, not every step on the way
  {  // tapping a step says the step, and not the whole screen again
    r.send(tap(Button::Seq)); s = wait(1500); CHECK(has(s, "all steps") && has(s, "Knobs"));
    for (int p : {6, 8}) { r.send({0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100}); s = wait(60); r.send({0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}); s += wait(1500); CHECK(has(s, ("step " + std::to_string(p) + ", o").c_str()) && !has(s, "Knobs") && !has(s, "drum") && std::count(s.begin(), s.end(), '[') == 1); }
    r.send(tap(Button::Sample)); wait(1500);
  }
  r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)})); wait(500); r.send(tap(Button::EncoderPush)); wait(1500);
  r.send(tap(Button::Loop)); CHECK(has(wait(1000), "loop"));  // HELP says what each control does
  {  // every screen has something to say, in letters MIDI can carry
    for (Button b : {Button::Sample, Button::KnobFx, Button::PadFx, Button::Seq, Button::Mute, Button::SampleRecord, Button::SampleSelect}) {
      Rig q; q.app.start(); q.send(tap(b)); const auto d = Speaker::describe(q.app.model(), "");
      CHECK(d.size() > 20); for (char c : d) CHECK(c >= 32 && c < 127);
    }
  }
  {  // TEXT AND TOUCH: kept, and drawn
    std::ofstream("/tmp/magpie-words/MAGPIE/settings.txt") << "ease 1 0\nspeak 0\n";
    Rig q; q.app.start(); CHECK(q.app.model().large);
    display::Canvas big, small; auto m = q.app.model(); screen::render(big, m); m.large = false; screen::render(small, m);
    int differ = 0; for (int i = 0; i < display::kWidth * display::kHeight; ++i) differ += big.data()[i] != small.data()[i]; CHECK(differ > 5000);
    { auto g = q.e.lock(); q.e.replace(0, 0, "lattice"); }
    q.send(tap(Button::Seq)); q.send(tap(Button::Seq)); q.send(tap(Button::PadFx)); q.send({0x99, surface::kPadNotes[0], 20}); q.send({0xA9, surface::kPadNotes[0], 32});
    CHECK(q.e.macros()[0].value > 0.4f);  // LIGHT: a quarter of the force is nearly half the value
  }
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

// The settings that used to do nothing, and what each is for.
double energy(const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < std::min(b, x.size()); ++i) e += static_cast<double>(x[i]) * static_cast<double>(x[i]); return e; }
void test_settings_work() {
  dsp::Ctx c; c.playing = true;
  auto put = [](dsp::Device& d, const char* label, float real) { const int i = params::param_index(d.spec(), label); CHECK(i >= 0); if (i >= 0) d.set(i, params::to_norm(d.spec().params[i], real)); };
  auto play = [&](dsp::Device& d, int periods, const std::function<float(int)>& in = {}) {
    std::vector<float> out;
    for (int k = 0; k < periods; ++k) {
      float l[128] = {}, r[128] = {};
      if (in) for (int i = 0; i < 128; ++i) l[i] = r[i] = in(k * 128 + i);
      d.process(l, r, 128, c);
      out.insert(out.end(), l, l + 128);
    }
    return out;
  };
  auto jump = [](const std::vector<float>& x, size_t from) { float m = 0; for (size_t i = std::max<size_t>(from, 1); i < x.size(); ++i) m = std::max(m, std::fabs(x[i] - x[i - 1])); return m; };
  auto sample = [](int n, const std::function<float(int)>& f) { auto s = std::make_shared<dsp::Sample>(); for (int i = 0; i < n; ++i) s->l.push_back(f(i)); s->r = s->l; return s; };
  {  // XFADE: a loop that doesn't meet itself clicks, and stops clicking; its length doesn't change
    const auto ramp = sample(20000, [](int i) { return 0.8f * std::sin(static_cast<float>(i) * 0.0101f); });
    for (const char* id : {"looper", "sampler"}) {
      float with = 0, without = 0;
      std::vector<float> a, b;
      for (int on = 0; on < 2; ++on) {
        auto d = dsp::make_device(id);
        d->set_sample(ramp);
        put(*d, "XFADE", on ? 40.0f : 0.0f);
        if (std::string(id) == "sampler") { put(*d, "LOOP", 1); put(*d, "ATTACK", 0); put(*d, "SUSTAIN", 100); d->note_on(60, 1); }
        (on ? b : a) = play(*d, 600);
        (on ? with : without) = jump(on ? b : a, 2000);
      }
      CHECK(without > 0.2f); CHECK(with < 0.05f);
      float off = 0; for (size_t i = 41000; i < 50000; ++i) off = std::max(off, std::fabs(a[i] - b[i]));  // third time round, away from the seam: the same
      CHECK(off < 1e-3f);
    }
  }
  {  // TRANSNT: stretched to twice the length, a hit keeps its edge, sounds once and is on time
    const auto hits = sample(44100, [](int i) { const int k = i % 11025; const float t = static_cast<float>(k) / 44100; return k < 200 && i < 200 ? 0.0f : 0.8f * std::exp(-t * 60) * std::sin(t * 6000); });
    std::array<double, 2> edge{};
    std::array<int, 2> late{};
    for (int smooth = 0; smooth < 2; ++smooth) {
      auto d = dsp::make_device("stretch");
      d->set_sample(hits);
      put(*d, "TEMPO", 1); put(*d, "STRETCH", 2); put(*d, "SMEAR", 0); put(*d, "RANDOM", 0); put(*d, "TRANSNT", static_cast<float>(smooth));
      const auto x = play(*d, 600);
      // the hit at 11025 comes out at 22050: how much of the sound round there is in its first 8 ms
      edge[static_cast<size_t>(smooth)] = energy(x, 22050 - 60, 22050 + 350) / (energy(x, 22050 - 5000, 22050 + 5000) + 1e-9);
      size_t top = 17000; for (size_t i = 17000; i < 27000; ++i) if (std::fabs(x[i]) > std::fabs(x[top])) top = i;
      late[static_cast<size_t>(smooth)] = static_cast<int>(top) - 22050;
    }
    CHECK(edge[0] > 0.6); CHECK(edge[0] > edge[1] * 1.5); CHECK(std::abs(late[0]) < 300);
  }
  {  // FORMANT: the tone moves and the note doesn't
    const auto vowel = sample(44100, [](int i) { float y = 0; for (int h = 1; h < 40; ++h) { const float f = 150.0f * static_cast<float>(h); y += std::exp(-(f - 900) * (f - 900) / 160000) * std::sin(6.2831853f * f * static_cast<float>(i) / 44100); } return y * 0.2f; });
    std::array<double, 3> centre{}, pitch{};
    for (int k = 0; k < 3; ++k) {
      auto d = dsp::make_device("stretch");
      d->set_sample(vowel);
      put(*d, "TEMPO", 1); put(*d, "STRETCH", 1); put(*d, "SMEAR", 0); put(*d, "RANDOM", 0); put(*d, "FORMANT", k == 0 ? 0.0f : k == 1 ? 7.0f : -7.0f);
      auto x = play(*d, 300); x.erase(x.begin(), x.begin() + 8000);
      double num = 0, den = 0;
      for (int h = 1; h < 30; ++h) { double a = 0, b = 0; for (int i = 0; i < 17640; ++i) { const double w = 6.283185307 * 150.0 * h * i / 44100; a += static_cast<double>(x[static_cast<size_t>(i)]) * std::cos(w); b += static_cast<double>(x[static_cast<size_t>(i)]) * std::sin(w); } const double m = std::sqrt(a * a + b * b); num += m * h * 150; den += m; }
      centre[static_cast<size_t>(k)] = num / den;
      double best = 0; int at = 0;
      for (int lag = 150; lag < 900; ++lag) { double s = 0; for (int i = 0; i < 8000; ++i) s += static_cast<double>(x[static_cast<size_t>(i)]) * static_cast<double>(x[static_cast<size_t>(i + lag)]); if (s > best * 1.02) { best = s; at = lag; } }
      pitch[static_cast<size_t>(k)] = 44100.0 / at;
    }
    CHECK(centre[1] > centre[0] * 1.2); CHECK(centre[2] < centre[0] * 0.85);
    CHECK(std::fabs(pitch[1] - pitch[0]) < 3); CHECK(std::fabs(pitch[2] - pitch[0]) < 3);
    if (!(centre[1] > centre[0] * 1.2) || std::fabs(pitch[1] - pitch[0]) >= 3) std::printf("formant: %.0f %.0f %.0f Hz, pitch %.1f %.1f %.1f\n", centre[0], centre[1], centre[2], pitch[0], pitch[1], pitch[2]);
  }
  {  // KEYTRK: up an octave, the filter opens an octave
    std::array<double, 2> e{};
    for (int k = 0; k < 2; ++k) {
      auto d = dsp::make_device("lowpass");
      put(*d, "CUTOFF", 500); put(*d, "RESO", 0); put(*d, "KEYTRK", 100); c.key = k ? 84.0f : 60.0f;
      const auto x = play(*d, 200, [](int i) { return 0.3f * std::sin(static_cast<float>(i) * 0.285f); });  // 2 kHz
      e[static_cast<size_t>(k)] = energy(x, 10000, 25600);
    }
    c.key = 60;
    CHECK(e[1] > e[0] * 20);
  }
  {  // WOW's TONE: left dulls it, right thins it
    std::array<std::array<double, 2>, 3> e{};
    for (int k = 0; k < 3; ++k) for (int hi = 0; hi < 2; ++hi) {
      auto d = dsp::make_device("wow");
      for (const char* l : {"WOW", "FLUTTER", "NOISE", "AGE"}) put(*d, l, 0);
      put(*d, "TONE", k == 0 ? 0.0f : k == 1 ? -100.0f : 100.0f);
      const auto x = play(*d, 200, [hi](int i) { return 0.3f * std::sin(static_cast<float>(i) * (hi ? 1.2f : 0.012f)); });
      e[static_cast<size_t>(k)][static_cast<size_t>(hi)] = energy(x, 10000, 25600);
    }
    CHECK(e[1][1] < e[0][1] * 0.3); CHECK(e[1][0] > e[0][0] * 0.8); CHECK(e[2][0] < e[0][0] * 0.3); CHECK(e[2][1] > e[0][1] * 0.8);
  }
}

// My own tunings and wavetables, loaded from the card and kept with the project.
void test_user_files() {
  namespace fs = std::filesystem;
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  setenv("MAGPIE_ROOT", "/tmp/magpie-user", 1);
  fs::remove_all("/tmp/magpie-user"); fs::create_directories(files::tunings_dir()); fs::create_directories(files::wavetables_dir()); fs::create_directories(files::samples_dir());
  std::ofstream(files::tunings_dir() + "/five.scl") << "! five.scl\nFive equal\n 5\n!\n 240.\n 480.\n 720.\n 960.\n 2/1\n";
  std::ofstream(files::tunings_dir() + "/broken.scl") << "Broken\n3\n100.\nhello\n2/1\n";
  std::vector<float> w;  // two frames: a sine, then its third harmonic
  for (int f = 0; f < 2; ++f) for (int i = 0; i < 2048; ++i) w.push_back(0.8f * std::sin(6.2831853f * static_cast<float>(i * (f ? 3 : 1)) / 2048));
  std::string err;
  CHECK(files::save_wav(files::wavetables_dir() + "/two.wav", w, w, &err));
  std::vector<float> cents;
  for (const char* bad : {"", "x\n0\n", "x\n2\n1\n", "x\n1\n-1/2\n", "x\n1\n0\n", "x\n1\n.\n", "x\n1\n-100.\n", "x\n999\n1\n"}) { CHECK(!dsp::parse_scl(bad, &cents, &err)); CHECK(!err.empty()); }
  {
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "wavetable"); }
    auto open = [&](const char* item) {
      r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)}));
      for (int k = 0; k < 60 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != item; ++k) r.send({0xB0, 100, 0x01});
      CHECK(r.app.model().items[static_cast<size_t>(r.app.model().index)] == item);
      r.send(tap(Button::EncoderPush));
    };
    open("YOUR TUNINGS");
    CHECK(r.app.model().items.size() == 2);
    r.send(tap(Button::EncoderPush));  // broken.scl is first
    CHECK(r.app.overlay().find("NOTE 2 ISN'T A NUMBER") != std::string::npos);
    open("YOUR TUNINGS"); r.send({0xB0, 100, 0x01}); r.send(tap(Button::EncoderPush));
    auto* s = r.e.track(0).source();
    CHECK(s->text(params::param_index(s->spec(), "TUNING")) == "USER"); CHECK(dsp::tuning(11).size() == 5);
    CHECK(std::fabs(dsp::tuning(11).hz(5, 60) / dsp::tuning(11).hz(0, 60) - 2) < 1e-4f);
    open("YOUR WAVETABLES"); r.send(tap(Button::EncoderPush));
    CHECK(s->text(params::param_index(s->spec(), "TABLE A")) == "USER"); CHECK(files::user_table().name == "two.wav");
    auto third = [&](float pos) {  // how much of it is the third harmonic
      auto d = dsp::make_device("wavetable"); d->touch = {};
      auto put = [&](const char* l, float x) { const int i = params::param_index(d->spec(), l); d->set(i, params::to_norm(d->spec().params[i], x)); };
      put("TABLE A", 8); put("POS A", pos); put("BLEND", 0); put("ANIMATE", 10); put("APX", 0); put("DETUNE", 0); put("ATTACK", 0); put("SUSTAIN", 100); put("TUNING", 0);
      for (int i = 0; i < d->count(); ++i) if (d->label(i) == "ANIMATE") d->set(i, 0);
      d->note_on(12, 1);
      double a[2] = {}, b[2] = {};
      dsp::Ctx c;
      for (int k = 0; k < 300; ++k) { float l[128] = {}, rr[128] = {}; d->process(l, rr, 128, c); if (k > 50) for (int i = 0; i < 128; ++i) for (int h = 0; h < 2; ++h) { const double x = 6.283185307 * 261.6256 * (h ? 3 : 1) * (k * 128 + i) / 44100; a[h] += static_cast<double>(l[i]) * std::cos(x); b[h] += static_cast<double>(l[i]) * std::sin(x); } }
      const double one = std::hypot(a[0], b[0]), three = std::hypot(a[1], b[1]);
      return three / (one + three);
    };
    const double at0 = third(0), at1 = third(100);
    CHECK(at0 < at1 - 0.2);
    CHECK(files::save_project(r.e, "mine", &err));
  }
  std::vector<float> plain; for (int i = 1; i <= 12; ++i) plain.push_back(100.0f * static_cast<float>(i));
  dsp::set_user_tuning(plain); dsp::set_user_table({});
  fs::remove_all(files::tunings_dir()); fs::remove_all(files::wavetables_dir());  // another card: the project brought its own
  engine::Engine e; err.clear();
  CHECK(files::load_project(e, "mine", &err)); CHECK(err.empty()); CHECK(dsp::tuning(11).size() == 5); CHECK(files::user_table().name == "two.wav");
  dsp::set_user_tuning(plain); dsp::set_user_table({});
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

// Leaving a scene doesn't cut its echoes off, and saving doesn't stop the music.
void test_tails_and_saving() {
  const Classic four;
  std::array<float, 128> l{}, r{};
  auto level = [&](engine::Engine& e, int periods) { double s = 0; for (int k = 0; k < periods; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, 128); for (float x : l) s += static_cast<double>(x) * static_cast<double>(x); } return std::sqrt(s / (128.0 * periods)); };
  for (int ringing = 0; ringing < 2; ++ringing) {
    engine::Engine e;
    { auto g = e.lock();
      e.replace(0, 0, "lattice"); two_left(e, 0); CHECK(e.add(0, "reverb", 1));
      auto* rv = e.track(0).lane[1].get();
      if (!ringing) e.toggle_bypass(0, 1);
      (void)rv;
      e.store_scene(0); e.store_scene(1); e.remove(0, 1); e.stock(); e.keep_scene();
      e.cue_scene(0);
      for (int k : {0, 4, 7}) e.note_on(0, k, 1); }
    level(e, 200);
    { auto g = e.lock(); e.track(0).source()->kill(); e.cue_scene(1); CHECK(e.track(0).lane.size() > 0 && e.track(0).lane[1]->id() != "reverb"); }
    level(e, 10);
    const double after = level(e, 100);
    if (ringing) CHECK(after > 1e-4); else CHECK(after < 1e-4);
    { auto g = e.lock(); e.stock(); CHECK((e.track(0).tails[0].d != nullptr) == (ringing == 1)); }
    level(e, 100);  // stock() while it rings mustn't take it away
    if (ringing) { auto g = e.lock(); e.cue_scene(0); CHECK(e.track(0).tails[0].d == nullptr && e.track(0).lane[1]->id() == "reverb"); e.cue_scene(1); }
    level(e, 3500);
    { auto g = e.lock(); CHECK(e.track(0).tails[0].d == nullptr); e.stock(); CHECK(e.made_late == 0); }
  }
  {  // a big project saved while it plays: not one period goes missing
    engine::Engine e; std::string err;
    { auto g = e.lock(); for (int s = 0; s < 24; ++s) e.store_scene(s);
      auto big = std::make_shared<dsp::Sample>(); big->l.assign(44100 * 20, 0.2f); big->r = big->l;
      e.replace(1, 0, "sampler"); e.track(1).source()->set_sample(big); e.metronome = true; e.play(); }
    std::atomic<bool> run{true};
    std::atomic<int> periods{0}, silent{0};
    std::thread audio([&] {
      std::array<float, 128> a{}, b{};
      while (run) { const double was = e.beat(); e.render(a.data(), b.data(), nullptr, nullptr, 128); ++periods; if (e.beat() == was) ++silent; std::this_thread::sleep_for(std::chrono::microseconds(500)); }
    });
    while (periods < 20) std::this_thread::yield();
    CHECK(files::save_project(e, "while-playing", &err));
    const int during = periods, missed = silent;
    run = false; audio.join();
    CHECK(during > 40); CHECK(missed <= during / 50);
    if (missed > during / 50) std::printf("saving: %d of %d periods silent\n", missed, during);
  }
}

// The envelope every engine that plays notes has: a kind to pick, then its own times.
float rms_of(dsp::Device& d, int periods, const dsp::Ctx& c) {
  double sum = 0;
  std::vector<float> l(128), r(128);
  for (int k = 0; k < periods; ++k) {
    std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f);
    d.process(l.data(), r.data(), 128, c);
    for (float x : l) sum += static_cast<double>(x) * static_cast<double>(x);
  }
  return static_cast<float>(std::sqrt(sum / (128.0 * periods)));
}
void test_envelopes() {
  dsp::Ctx c;
  auto put = [](dsp::Device& d, const char* label, float real) { const int i = params::param_index(d.spec(), label); CHECK(i >= 0); if (i >= 0) d.set(i, params::to_norm(d.spec().params[i], real)); };
  modules::Library::get().add("envown.syn", "name OWN\nknob PULL 0 to 100 start 50\nout = sine(note) * envelope(5, 100, 60, 100) * (1 + pull * 0)\n");
  modules::Library::get().add("envnone.syn", "name NONE\nout = sine(note)\n");
  for (const std::string id : {"lattice", "wavetable", "swarm", "envnone.syn", "envown.syn", "sampler"}) {
    auto fresh = [&](int kind) {
      auto d = dsp::make_device(id);
      CHECK(d != nullptr);
      if (id == "sampler") {
        auto smp = std::make_shared<dsp::Sample>();
        for (int i = 0; i < 44100 * 8; ++i) { smp->l.push_back(0.5f * std::sin(static_cast<float>(i) * 0.05f)); smp->r.push_back(smp->l.back()); }
        d->set_sample(smp);
      }
      d->touch = {};
      if (id != "envown.syn") { put(*d, "ATTACK", 5); put(*d, "DECAY", 100); put(*d, "SUSTAIN", 60); put(*d, "RELEASE", 100); }
      if (id == "lattice") put(*d, "APX", 0);  // no repeats to measure
      put(*d, "ENVELOPE", static_cast<float>(kind));
      d->note_on(id == "sampler" ? 60 : 12, 1.0f);
      return d;
    };
    const int note = id == "sampler" ? 60 : 12;
    dsp::Device::Shape s;
    CHECK(fresh(3)->envelope(&s)); CHECK(s.kind == 3);  // LOOP
    {  // ADSR stays while it's held, and goes when it isn't
      auto d = fresh(dsp::Env::Adsr); rms_of(*d, 340, c);
      const float held = rms_of(*d, 100, c); d->note_off(note); rms_of(*d, 500, c);
      CHECK(held > 0.01f); CHECK(rms_of(*d, 50, c) < held * 0.02f);
    }
    {  // PLUCK dies away though it's held
      auto d = fresh(dsp::Env::Pluck); const float start = rms_of(*d, 20, c); rms_of(*d, 600, c);
      const float left = rms_of(*d, 50, c); CHECK(left < start * 0.02f); if (left >= start * 0.02f) std::printf("%s: %f of %f\n", id.c_str(), static_cast<double>(left), static_cast<double>(start));
    }
    {  // 1 SHOT: let go at once or held, it plays the same
      auto a = fresh(dsp::Env::OneShot), b = fresh(dsp::Env::OneShot);
      a->process(std::vector<float>(128).data(), std::vector<float>(128).data(), 128, c); b->process(std::vector<float>(128).data(), std::vector<float>(128).data(), 128, c);
      a->note_off(note);
      const float tap = rms_of(*a, 60, c), hold = rms_of(*b, 60, c);
      CHECK(tap > 0.01f); CHECK(std::fabs(tap - hold) < 0.15f * hold);
      rms_of(*b, 900, c); CHECK(rms_of(*b, 50, c) < hold * 0.02f);  // and ends by itself
      auto k = fresh(dsp::Env::OneShot); rms_of(*k, 5, c); k->all_off(); rms_of(*k, 500, c); CHECK(rms_of(*k, 20, c) < hold * 0.02f);  // STOP twice still stops it
    }
    {  // ASR stays at full; DRUM and BELL end by themselves, and letting go changes nothing
      auto d = fresh(dsp::Env::Asr); rms_of(*d, 340, c); dsp::Device::Shape n; d->envelope(&n); CHECK(n.now > 0.99f);
      d->note_off(note); rms_of(*d, 500, c); CHECK(rms_of(*d, 20, c) < 0.002f);
      for (int k : {dsp::Env::Drum, dsp::Env::Bell}) {
        auto a = fresh(k), b = fresh(k);
        const float start = rms_of(*a, 5, c); rms_of(*b, 5, c); a->note_off(note);
        const float x = rms_of(*a, 60, c), y = rms_of(*b, 60, c);
        CHECK(x > 0.005f); CHECK(std::fabs(x - y) < 0.15f * y);
        rms_of(*b, 900, c); CHECK(rms_of(*b, 50, c) < start * 0.02f);
      }
    }
    {  // SWELL starts quieter than ADSR does with the same ATTACK
      if (id != "envown.syn") {
        auto a = fresh(dsp::Env::Adsr), b = fresh(dsp::Env::Swell);
        put(*a, "ATTACK", 400); put(*b, "ATTACK", 400);
        a->all_off(); b->all_off(); rms_of(*a, 700, c); rms_of(*b, 700, c);
        a->note_on(note, 1); b->note_on(note, 1);
        CHECK(rms_of(*b, 50, c) < rms_of(*a, 50, c) * 0.75f);
      }
    }
    {  // LOOP keeps rising again while it's held, and stops when it isn't
      auto d = fresh(dsp::Env::Loop);
      float lo = 1e9f, hi = 0;
      rms_of(*d, 340, c);
      for (int k = 0; k < 60; ++k) { rms_of(*d, 3, c); dsp::Device::Shape n; d->envelope(&n); lo = std::min(lo, n.now); hi = std::max(hi, n.now); }
      CHECK(hi > 0.9f); CHECK(lo < 0.75f);
      d->note_off(note); rms_of(*d, 700, c); CHECK(rms_of(*d, 20, c) < 0.002f);
    }
    for (int kind = 0; kind < dsp::Env::kKinds; ++kind) {  // the picture is a picture of it
      auto d = fresh(kind); dsp::Visual v; d->envelope_visual(v);
      CHECK(v.kind == dsp::Visual::Kind::Envelope);
      float top = 0; for (float x : v.a) { CHECK(std::isfinite(x) && x >= 0 && x <= 1.001f); top = std::max(top, x); }
      CHECK(top > 0.5f); CHECK(v.a[63] < 0.12f);
    }
  }
  {  // extremes stay finite
    for (int kind = 0; kind < dsp::Env::kKinds; ++kind) for (float a : {0.0f, 5000.0f}) for (float x : {1.0f, 10000.0f}) for (float su : {0.0f, 1.0f}) for (float cv : {-1.0f, 0.0f, 1.0f}) {
      float out[64], off = 0;
      const float secs = dsp::env_curve(kind, a, x, su, x, cv, out, 64, &off);
      CHECK(std::isfinite(secs) && secs > 0);
      for (float o : out) CHECK(std::isfinite(o) && o >= 0 && o <= 1.001f);
    }
  }
  {  // the page: same six places on every engine, four back from the first, in the MENU too
    Rig r;
    for (const char* id : {"lattice", "wavetable", "swarm"}) {
      { auto g = r.e.lock(); r.e.replace(0, 0, id); }
      r.send(tap(Button::Sample)); r.send(tap(Button::Sample));
      for (int i = 0; i < 4; ++i) r.send(tap(Button::B1));
      auto m = r.app.model();
      CHECK(m.view == "ENVELOPE"); CHECK(m.rows[0][0].label == "ENVELOPE"); CHECK(m.rows[0][1].label == "ATTACK"); CHECK(m.rows[0][2].label == "DECAY");
      float hi = 0, lo = 0; for (float x : m.dv.wave) hi = std::max(hi, x); for (float x : m.dv.under) lo = std::min(lo, x);
      CHECK(std::max(hi, -lo) > 0.99f && hi > 0.2f && lo < -0.2f);  // the sound is behind it
      CHECK(m.rows[1][0].label == "SUSTAIN"); CHECK(m.rows[1][1].label == "RELEASE");
      { auto g = r.e.lock(); auto* s = r.e.track(0).source(); s->set(params::param_index(s->spec(), "ENVELOPE"), 4.0f / 7); }
      CHECK(r.app.model().rows[1][0].value == "—");  // PLUCK has no sustain
      r.send(tap(Button::B2)); CHECK(r.app.model().view == "LEAN");
      { auto g = r.e.lock(); auto* s = r.e.track(0).source(); s->set(params::param_index(s->spec(), "ENVELOPE"), 0.0f); }
    }
  }
}

// STRIKE under the hands: a drum I hit is the one the knobs edit, and the pattern never changes
// that. SEQ opens its steps, SHIFT + SEQ one of them, and no pad or knob moves me anywhere.
void test_flow() {
  const Classic four;
  auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), v, up(Button::Shift)}); };
  auto turn = [](int k, int from, int to) { std::vector<uint8_t> v; for (int i = 0; i <= 10; ++i) for (int b : {0xB0, 16 + k, from + (to - from) * i / 10}) v.push_back(static_cast<uint8_t>(b)); return v; };
  {
    Rig r; r.app.start();
    auto* st = static_cast<dsp::Strike*>(r.e.track(0).source());
    const int lvl = params::param_index(st->spec(), "LEVEL"), apx = params::param_index(st->spec(), "APX");
    r.send(pad(2)); CHECK(st->selected() == 1);
    { auto g = r.e.lock(); r.e.note_on(0, 5, 1); CHECK(st->selected() == 1); }  // the pattern, or MIDI: my drum stays
    std::array<float, 8> was{};
    for (int d = 0; d < 8; ++d) { st->select(d); was[static_cast<size_t>(d)] = st->get(lvl); }
    st->select(1);
    r.send(join({down(Button::Shift), turn(1, 127, 20), turn(2, 0, 100)}));
    CHECK(std::fabs(st->get(lvl) - 20.0f / 127) < 0.02f && std::fabs(st->get(apx) - 100.0f / 127) < 0.02f);
    r.send(pad(2)); CHECK(r.app.view() == View::Sound && st->selected() == 1);  // SHIFT still held: the pad plays, no printed job
    r.send(pad(16)); CHECK(r.app.view() == View::Sound);
    r.send(up(Button::Shift));
    for (int d = 0; d < 8; ++d) if (d != 1) { st->select(d); CHECK(st->get(lvl) == was[static_cast<size_t>(d)]); }
    // another drum: its own value moves from where it is, without a jump
    st->select(1); r.send(pad(4)); r.send(join({down(Button::Shift), turn(1, 20, 24), up(Button::Shift)})); CHECK(std::fabs(st->get(lvl) - was[3]) < 0.05f);
    // SEQ: the steps of the drum I hit last
    { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; }
    r.send(pad(3)); r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Step);
    r.send(pad(5));
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[2][4].on); }
    // SHIFT + SEQ: one step. Pads pick, and never toggle; the push does
    r.send(sh(tap(Button::Seq))); CHECK(r.app.model().view == "STEP 5" && r.app.model().device == "TOM" && r.app.model().b[1] == "TOM");
    r.send(pad(5)); r.send(pad(9));
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[2][4].on && !r.e.track(0).pattern.rows[2][8].on); }
    r.send(tap(Button::EncoderPush)); r.send(tap(Button::B1)); r.send(turn(1, 0, 60)); r.send(turn(1, 60, 127));
    { auto g = r.e.lock(); const auto& s = r.e.track(0).pattern.rows[2][8]; CHECK(s.on && s.vel > 0.98f && r.e.track(0).pattern.rows[2][4].vel < 0.98f); }
    r.send(tap(Button::B2)); CHECK(r.app.model().view == "STEP 9" && r.app.model().device == "TOM");  // and the sound again
    r.send(turn(2, 10, 90));
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.has_locks(8) && r.e.track(0).pattern.rows[2][8].on); }
  }
  {  // a note held while the screen changes still ends
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    r.send({0x99, surface::kPadNotes[0], 100}); r.send(tap(Button::Seq)); r.send({0x89, surface::kPadNotes[0], 0});
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); float peak = 0;
    { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; }
    for (int k = 0; k < 6 * 44100 / dsp::kBlock; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); peak = std::fabs(l[0]); }
    CHECK(peak < 1e-3f);
  }
  {  // a drum held through the beat goes on being held: the pattern can hit it, not lift it
    auto roll = [&](bool playing) {
      Rig r; r.app.start();
      { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; for (int s = 0; s < 16; s += 4) r.e.track(0).pattern.rows[1][static_cast<size_t>(s)].on = true; if (playing) r.e.play(); }
      r.send({0x99, surface::kPadNotes[1], 100}); r.send({0xA9, surface::kPadNotes[1], 120});
      std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); double late = 0;
      for (int k = 0; k < 4 * 44100 / dsp::kBlock; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); if (k > 2 * 44100 / dsp::kBlock) for (float x : l) late += static_cast<double>(x) * x; }
      r.send({0x89, surface::kPadNotes[1], 0});
      CHECK(!r.e.track(0).finger[1]);
      return late;
    };
    CHECK(roll(true) > 0.7 * roll(false) && roll(false) > 1);
  }
  {  // buttons beside a turning knob, and controls beside the pads: every way I found to be moved by accident
    auto at = [](Rig& r) { const auto m = r.app.model(); return m.view + " " + m.page + " " + std::to_string(r.app.track()) + (m.vis == magpie::screen::Model::Vis::List ? " list" : ""); };
    for (const auto& go : std::vector<std::vector<uint8_t>>{{}, tap(Button::B2), tap(Button::KnobFx), tap(Button::PadFx), tap(Button::Mute), tap(Button::SampleRecord), scenes()}) {
      Rig r; r.app.guard(true); r.app.start(); r.send(go, 500);
      r.t += 1000; r.app.tick(r.t);
      const std::string was = at(r);
      for (Button b : {Button::B1, Button::B2, Button::B3, Button::PadBank}) {  // held while a knob turns: letting go does nothing
        r.send(down(b), 500); r.send(turn(0, 10, 100), 5); r.send(up(b), 500); CHECK(at(r) == was);
      }
      r.send({0x99, surface::kPadNotes[9], 127}, 1000); r.send({0xA9, surface::kPadNotes[9], 127}, 50);  // a hard hit that brushes what's beside it
      for (auto& v : std::vector<std::vector<uint8_t>>{{0xB0, 100, 1}, {0xB0, 100, 127}, tap(Button::EncoderPush), tap(Button::Plus), tap(Button::Minus)}) { r.send(v, 20); CHECK(at(r) == was); }
      r.send({0x89, surface::kPadNotes[9], 0}, 10);
    }
    Rig r; r.app.start();
    r.send(tap(Button::EncoderPush)); CHECK(r.app.model().vis != magpie::screen::Model::Vis::List);  // a push never opens the list that swaps the sound
    r.send(tap(Button::B2)); r.send(tap(Button::Sample)); CHECK(r.app.model().page == "1/6");      // SAMPLE comes home, to the first page
    r.send(tap(Button::KnobFx)); r.send(down(Button::KnobFx)); r.send({0xB0, 100, 1}); r.send(up(Button::KnobFx)); CHECK(r.app.view() == View::Effects && r.app.pos() == 2);
    r.send(sh(pad(16))); r.send(sh(pad(16))); CHECK(r.app.view() == View::Sound && r.app.model().vis != magpie::screen::Model::Vis::List);
  }
  {  // a project from when STRIKE could have a second sound opens without it, in every scene too
    const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
    setenv("MAGPIE_ROOT", "/tmp/magpie-flow", 1);
    std::filesystem::remove_all("/tmp/magpie-flow"); std::filesystem::create_directories(files::projects_dir());
    std::string err;
    { HeapEngine h; auto& e = *h; { auto g = e.lock(); e.replace(0, 0, "lattice"); CHECK(e.set_second(0, "swarm")); e.track(0).mods[0].targets[0] = {3, 0, 0.5f}; e.store_scene(0); e.store_scene(2); }
      CHECK(files::save_project(e, "old", &err)); }
    const std::string at = files::projects_dir() + "/old/project.txt";
    std::stringstream b; { std::ifstream f(at); b << f.rdbuf(); }
    std::string text = b.str();
    for (size_t i = 0; (i = text.find("lattice", i)) != std::string::npos; i += 6) text.replace(i, 7, "strike");
    { std::ofstream f(at); f << text; }
    HeapEngine h; auto& e = *h; auto g = e.lock();
    CHECK(files::load_project(e, "old", &err) && e.track(0).source()->id() == "strike" && !e.track(0).second() && e.track(0).mods[0].targets[0].pos == 2);
    for (int i : {0, 2}) CHECK(e.scene(i).devices[0][0].id == "strike" && e.scene(i).devices[0][1].id == "grains" && e.scene(i).mods[0][0].targets[0].pos == 2);
    e.cue_scene(2); CHECK(!e.track(0).second());
    if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
  }
  {  // what the panel sends that nobody did: other firmwares for the MPC Sample met these too
    Rig r; r.app.guard(true); r.app.start();
    r.t = 5000;
    auto at = [&] { const auto m = r.app.model(); return m.view + m.page + std::to_string(r.app.track()) + std::to_string(static_cast<int>(m.vis)); };
    const std::string home = at();
    for (Button b : {Button::B1, Button::B2, Button::B3, Button::KnobFx, Button::PadFx, Button::Seq, Button::Mute, Button::SampleSelect, Button::SampleRecord, Button::Levels16, Button::Chop, Button::PadBank}) {
      r.send(down(b), 1000); r.send(up(b), 3); CHECK(at() == home);                                    // too short to be a finger
      r.send(up(b), 1000); CHECK(at() == home);                                                         // let go, never pressed
      r.send({0x90, surface::info(b).note, 64}, 1000); r.send(up(b), 60); CHECK(at() == home);          // not how the panel presses
      r.send(down(b), 1000); r.send(up(b), 5000); CHECK(at() == home);                                  // that release isn't this press's
      r.send(down(b), 1000); r.send(up(b), 40); if (b != Button::Chop) CHECK(at() != home);                                    // and a real one works
      r.send(down(Button::Sample), 1000); r.send(up(Button::Sample), 40);
      while (r.app.track() != 0) { r.send(down(Button::PadBank), 1000); r.send(up(Button::PadBank), 40); }
      CHECK(at() == home);
    }
    // SHIFT held, a knob turning, and a pad that shakes: no printed job runs, whichever pad and however hard
    for (int p = 1; p <= 16; ++p) for (int vel : {3, 30, 100, 127}) {
      r.send(down(Button::Shift), 1000);
      for (int k = 1; k <= 4; ++k) r.send({0xB0, 16, static_cast<uint8_t>((p % 2 ? 40 : 60) + k * 3)}, 30);
      r.send({0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(vel)}, 5); r.send({0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}, 40);
      r.send(up(Button::Shift), 20); CHECK(at() == home);
    }
    // presses made up by a knob or a pad, never let go: the pads I hit after them still just play
    for (Button b : {Button::KnobFx, Button::PadBank}) for (int by : {0, 1}) for (int wait : {150, 800, 2500, 6000}) {
      r.t += 2000;
      if (by) { r.send({0x99, surface::kPadNotes[2], 110}, 0); r.send(down(b), 10); r.send({0x89, surface::kPadNotes[2], 0}, 60); }
      else { for (int k = 0; k < 3; ++k) r.send({0xB0, 17, static_cast<uint8_t>((wait / 50 + k * 4) % 100 + 10)}, 30); r.send(down(b), 10); }
      for (int p : {3, 4, 9}) { r.send({0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 110}, wait); r.send({0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}, 60); CHECK(at() == home); }
      r.send(down(b), 1000); r.send(up(b), 50); CHECK(at() != home);  // the next real press isn't lost, and doesn't stick
      r.send(down(Button::Sample), 1000); r.send(up(Button::Sample), 40);
      while (r.app.track() != 0) { r.send(down(Button::PadBank), 1000); r.send(up(Button::PadBank), 40); }
      r.send({0x99, surface::kPadNotes[2], 110}, 500); r.send({0x89, surface::kPadNotes[2], 0}, 60); CHECK(at() == home);
    }
    // one far-off reading isn't a turn; a second that agrees is, and so is a fast sweep
    auto value = [&] { auto g = r.e.lock(); return r.e.track(0).source()->get(0); };
    for (int v = 40; v <= 60; ++v) r.send({0xB0, 16, static_cast<uint8_t>(v)}, 20);
    r.t += 3000; const float v0 = value();
    r.send({0xB0, 16, 0}, 10); CHECK(value() == v0); r.send({0xB0, 16, 60}, 10); CHECK(value() == v0);
    for (int v : {90, 120, 127}) r.send({0xB0, 16, static_cast<uint8_t>(v)}, 10);
    CHECK(value() > v0);
    // pads: a brush says nothing, a hit does
    auto sounding = [&](int vel) { auto g = r.e.lock(); r.e.track(0).source()->all_off(); g.unlock(); r.send({0x99, surface::kPadNotes[0], static_cast<uint8_t>(vel)}, 3000); std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); float pk = 0; for (int k = 0; k < 40; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) pk = std::max(pk, std::fabs(x)); } r.send({0x89, surface::kPadNotes[0], 0}, 50); return pk; };
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); for (int k = 0; k < 4000; ++k) r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    const float quiet = sounding(4), hit = sounding(60); CHECK(hit > 0.01f && quiet < hit * 0.1f);
  }
  {  // a turning knob keeps everything else out: no stray button or ENCODER click turns the page
    Rig r; r.app.guard(true); r.app.start();
    auto press = [&](Button x, int ms = 60) { r.send(down(x), 5); r.send(up(x), ms); };  // as long as a finger's
    press(Button::B2); const auto m0 = r.app.model(); CHECK(m0.page == "2/6" && m0.rows[0][0].label == "TONE");
    for (int v = 0; v < 100; v += 4) {
      r.send({0xB0, 16, static_cast<uint8_t>(v)}, 15);
      if (v > 8 && v % 8 == 0) for (auto& s : std::vector<std::vector<uint8_t>>{tap(Button::B1), tap(Button::B2), tap(Button::KnobFx), {0xB0, 100, 1}, {0xB0, 100, 127}, tap(Button::Seq)}) r.send(s, 1);
      const auto m = r.app.model(); CHECK(m.view == "SOUND" && m.page == "2/6");
    }
    CHECK(r.app.model().rows[0][0].value != m0.rows[0][0].value);
    r.t += 400; press(Button::B1); CHECK(r.app.model().page == "1/6");  // and a moment later they work again
    for (int k = 0; k < 100; ++k) r.send({0xB0, 16, static_cast<uint8_t>(96 + k % 2)}, 15);  // a resting pot that flickers isn't turning
    press(Button::B2); CHECK(r.app.model().page == "2/6");
    // a scene brings another copy of the engine: still the same page
    { auto g = r.e.lock(); r.e.store_scene(1); }
    r.t += 1000; r.app.tick(r.t);
    { auto g = r.e.lock(); r.e.cue_scene(0); r.e.cue_scene(1); }
    CHECK(r.app.model().page == "2/6");
  }
  {  // recording into a STREAM whose OFFSET is below zero stays inside its memory (make test checks that)
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); e.replace(0, 0, "stream"); auto* st = e.track(0).source(); auto a = std::make_shared<dsp::Sample>(); a->l.assign(8000, 0.1f); a->r = a->l; st->set_sample(a);
      st->set(params::param_index(st->spec(), "OFFSET"), 0.0f); st->action(3, true, 1); e.play(); }
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock), in(dsp::kBlock, 0.2f);
    for (int k = 0; k < 400; ++k) e.render(l.data(), rr.data(), in.data(), in.data(), dsp::kBlock);
    auto g = e.lock(); const auto took = e.track(0).source()->sample(); float peak = 0; for (float x : took->l) peak = std::max(peak, x); CHECK(peak > 0.15f);
  }
  {  // every animation of WAVETABLE and SWARM moves, stays in range, and stays smooth
    for (const char* id : {"wavetable", "swarm"}) {
      auto highs = [&](int mode) {
        auto d = dsp::make_device(id);
        const auto& sp = d->spec();
        const int mi = params::param_index(sp, "ANIMATE");
        d->set(mi, static_cast<float>(mode) / static_cast<float>(sp.params[mi].count - 1));
        for (const char* off : {"APX", "NOISE", "DETUNE"}) if (const int q = params::param_index(sp, off); q >= 0) d->set(q, 0);
        d->note_on(0, 0.9f);
        dsp::Ctx c; c.bpm = 120;
        std::array<float, dsp::kBlock> l{}, r{};
        dsp::OnePole hp; hp.set_hz(9000); double hi = 0, all = 0; bool ok = true;
        for (int k = 0; k < 8 * 44100 / dsp::kBlock; ++k) { l.fill(0); r.fill(0); d->process(l.data(), r.data(), dsp::kBlock, c); c.beat += dsp::kBlock * 2.0 / 44100; for (float x : l) { ok &= std::isfinite(x) && std::fabs(x) < 4; const float h = hp.hp(x); hi += static_cast<double>(h) * h; all += static_cast<double>(x) * x; } }
        CHECK(ok && all > 0);
        return hi / all;
      };
      const int n = params::find(id)->params[params::param_index(*params::find(id), "ANIMATE")].count;
      CHECK(n == 12);
      for (int m = 0; m < n; ++m) CHECK(highs(m) < 0.01);  // stepping about every sample would put a tenth of it above 9 kHz
    }
  }
  {  // the panel always sends whole messages: a lost byte is dropped, never guessed at
    int got = 0;
    midi::Parser p([&](const midi::Message&) { ++got; }, false);
    p.feed(std::vector<uint8_t>{0x90, 6, 127, 36, 90, 43, 90}); CHECK(got == 1);
  }
}

// By screen, because it's the slow part: "screens" is all of them, "screens:steps" one.
constexpr const char* kScreenEngines[] = {"strike", "lattice", "wavetable", "swarm", "sampler", "stretch", "looper", "stream"};
std::set<std::string> g_screens, g_screen_engines;
void test_screens() {
  auto turn = [](int k, int a, int b) { std::vector<uint8_t> v; for (int i = 0; i <= 12; ++i) { v.push_back(0xB0); v.push_back(static_cast<uint8_t>(16 + k)); v.push_back(static_cast<uint8_t>(a + (b - a) * i / 12)); } return v; };
  auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), v, up(Button::Shift)}); };
  // every pad pressed hard and every knob turned, on every engine and screen: I stay where I am
  using P = std::pair<const char*, std::vector<uint8_t>>;
  const auto seq = tap(Button::Seq), b3 = tap(Button::B3);
  const std::vector<P> all = {{"sound", {}}, {"effects", tap(Button::KnobFx)}, {"effects", join({tap(Button::KnobFx), tap(Button::B2)})}, {"perform", tap(Button::PadFx)}, {"perform", sh(tap(Button::PadFx))},
    {"steps", seq}, {"steps", sh(seq)}, {"steps", join({seq, b3})}, {"steps", join({seq, b3, tap(Button::B2)})}, {"steps", join({seq, b3, b3})}, {"steps", join({seq, sh(b3)})}, {"steps", join({tap(Button::KnobFx), seq})}, {"steps", join({seq, tap(Button::SeqRecord)})},
    {"scenes", scenes()}, {"mix", tap(Button::Mute)}, {"record", tap(Button::SampleRecord)}, {"sound", tap(Button::Levels16)}, {"sound", tap(Button::Chop)}, {"sound", tap(Button::NoteRepeat)}, {"sound", tap(Button::B1)}, {"sound", join({tap(Button::B1), tap(Button::B1)})}, {"sound", join({tap(Button::B1), tap(Button::B1), tap(Button::B1)})}};
  std::vector<std::vector<uint8_t>> places;
  for (const auto& [name, go] : all) if (g_screens.empty() || g_screens.count(name)) places.push_back(go);
  for (const char* id : kScreenEngines) {
    if (!g_screen_engines.empty() && !g_screen_engines.count(id)) continue;
    for (const auto& go : places) {
      Rig r;
      { auto g = r.e.lock(); r.e.replace(0, 0, id); auto* s = r.e.track(0).source();
        if (s->uses_sample()) { auto a = std::make_shared<dsp::Sample>(); a->l.assign(4410, 0.2f); a->r = a->l; s->set_sample(a); } }
      r.app.start(); r.send(go);
      const auto at = r.app.model();
      const int pos = r.app.pos();
      bool stayed = true;
      auto look = [&] { const auto m = r.app.model(); stayed = stayed && (m.view == at.view || (m.view.find("STEP") != std::string::npos && at.view.find("STEP") != std::string::npos)) && m.page == at.page && r.app.track() == 0 && r.app.pos() == pos; };
      for (int k = 0; k < 3; ++k) { r.send(turn(k, 0, 127)); r.send(turn(k, 127, 0)); look(); r.send(sh(turn(k, 0, 127))); look(); }
      for (uint8_t n : surface::kPadNotes) { r.send({0x99, n, 127}, 10); r.send({0xA9, n, 127}, 10); look(); r.send({0xA9, n, 40}, 900); look(); r.send({0x89, n, 0}, 10); look(); }
      if (!stayed && at.view != "RECORD") std::printf("moved: %s from %s\n", id, at.view.c_str());
      if (at.view != "RECORD") CHECK(stayed);  // there pads 1-4 pick the track, as they say
    }
    // what a knob or button says on the screen is what it does: a named one changes its own setting (or
    // says why not), and a blank one changes nothing
    for (const auto& go : places) {
      for (int k = 0; k < 6; ++k) {
        Rig r;
        { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern.rows[0][0].on = true; r.e.track(0).pattern.rows[0][0].note = 0; r.e.track(0).pattern.rows[0][0].gate = 9; }
        r.app.start(); r.send(go); r.t += 9000; r.app.tick(r.t);
        if (k >= 3) r.send(down(Button::Shift));
        const auto m0 = r.app.model();
        const auto& c = m0.rows[static_cast<size_t>(k / 3)][static_cast<size_t>(k % 3)];
        bool own = false, other = false, said = false;
        for (auto [a, b] : {std::pair{0, 127}, {127, 0}, {0, 64}}) for (int i = 0; i <= 5; ++i) {
          r.send({0xB0, static_cast<uint8_t>(16 + k % 3), static_cast<uint8_t>(a + (b - a) * i / 5)});
          const auto m = r.app.model();
          for (size_t q = 0; q < 6; ++q) { const bool ch = m.rows[q / 3][q % 3].value != m0.rows[q / 3][q % 3].value; (static_cast<int>(q) == k ? own : other) |= ch; }
          said |= !m.overlay.empty() && m.overlay.find("CATCH") == std::string::npos;
        }
        const bool blank = c.label.empty() || c.label == "—", ok = blank ? !own && !other : own || said || c.value == "—";
        if (!ok) std::printf("moved: %s, %s, knob %d [%s %s]\n", id, m0.view.c_str(), k + 1, c.label.c_str(), c.value.c_str());
        CHECK(ok);
      }
      Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); }
      r.app.start(); r.send(go);
      const auto was = r.app.model();
      r.send(sh({0xB0, 100, 0x01})); r.send(sh({0xB0, 100, 0x7F}));
      const auto m = r.app.model();
      CHECK(m.view == was.view && m.page == was.page && m.device == was.device && r.app.track() == 0);
    }
    // the same place on every engine: LEVEL is SHIFT + K2, and APX SHIFT + K3
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); }
    r.app.start(); const auto m = r.app.model();
    CHECK(m.rows[1][1].label == "LEVEL");
    if (params::param_index(*params::find(id), "APX") >= 0) CHECK(m.rows[1][2].label == "APX");
  }
}

// STEPS as one flow: shape a sound, sequence it, change one step, see what's there.
void test_steps() {
  const Classic four;
  auto on = [](int p) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100}; };
  auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  auto turn = [](int k, int a, int b) { std::vector<uint8_t> v; for (int i = 0; i <= 12; ++i) { v.push_back(0xB0); v.push_back(static_cast<uint8_t>(16 + k)); v.push_back(static_cast<uint8_t>(a + (b - a) * i / 12)); } return v; };
  auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), v, up(Button::Shift)}); };
  const std::vector<uint8_t> cw = {0xB0, 100, 1};
  auto start = [](Rig& r, const char* id) { { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern = engine::Pattern{}; } r.app.start(); };
  auto step = [](Rig& r, int row, int i) { auto g = r.e.lock(); return r.e.track(0).pattern.rows[static_cast<size_t>(row)][static_cast<size_t>(i - 1)]; };
  {  // the knobs do what they did on SOUND; holding a step changes nothing about which knob is which
    for (const char* id : {"strike", "lattice", "sampler"}) {
      Rig r; start(r, id);
      r.send(tap(Button::B2));  // SOUND's second page
      const auto sound = r.app.model();
      r.send(tap(Button::Seq));
      const auto grid = r.app.model();
      for (size_t k = 0; k < 6; ++k) CHECK(grid.rows[k / 3][k % 3].label == sound.rows[k / 3][k % 3].label && grid.rows[k / 3][k % 3].value == sound.rows[k / 3][k % 3].value);
      r.send(pad(5)); r.send(on(5), 10);
      const auto held = r.app.model();
      CHECK(held.view == "STEP 5" && held.device != "EMPTY");
      for (size_t k = 0; k < 6; ++k) CHECK(held.rows[k / 3][k % 3].label == sound.rows[k / 3][k % 3].label);
      r.send(turn(0, 20, 100), 300);
      const auto now = r.app.model();
      CHECK(now.rows[0][0].label == sound.rows[0][0].label + "*");
      r.send(off(5), 10);
      CHECK(step(r, id == std::string("strike") ? r.app.model().grid_row_sel : 0, 5).on);  // held to change it: still there
      const auto after = r.app.model();
      CHECK(after.rows[0][0].value == sound.rows[0][0].value);  // the sound itself is as it was
      if (id == std::string("strike")) CHECK(after.grid_rows == 8 && after.grid_labels.size() == 8 && after.b[1] == after.device); else CHECK(after.lane.size() == 16 && after.lane[4] >= 0 && after.lane[3] == -2.0f && after.lane_label == sound.rows[0][0].label);
      r.send(turn(0, 100, 20)); r.send(turn(0, 20, 110)); CHECK(r.app.model().rows[0][0].value != sound.rows[0][0].value);  // nothing held: the sound
    }
  }
  {  // from an effect, the effect: SEQ, hold, and the same knob is that step's
    Rig r; start(r, "lattice");
    r.send(tap(Button::KnobFx)); const std::string fx = r.app.model().rows[0][0].label; const int pos = r.app.pos();
    r.send(tap(Button::Seq)); CHECK(r.app.model().rows[0][0].label == fx);
    r.send(pad(1)); r.send(on(1), 10); r.send(turn(0, 10, 90), 300); r.send(off(1), 10);
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.locks[0][0].pos == pos); }
  }
  {  // hold where it starts, tap where it ends; the same end again takes it back; and it's saved
    Rig r; start(r, "lattice");
    r.send(join({on(1), on(3), on(5), off(1), off(3), off(5)})); r.send(tap(Button::Seq));
    r.send(on(2), 10); r.send(on(5), 400); r.send(off(5), 50); r.send(off(2), 50);
    auto s = step(r, 0, 2);
    CHECK(s.on && s.span == 4 && std::fabs(s.steps() - 4) < 0.01f);
    CHECK(s.note == 0 && s.chord[0] == 2 && s.chord[1] == 4);  // the chord I'd just played
    CHECK(!step(r, 0, 5).on);
    std::string err; setenv("MAGPIE_ROOT", "/tmp/magpie-steps", 1); std::filesystem::remove_all("/tmp/magpie-steps"); std::filesystem::create_directories(files::projects_dir());
    CHECK(files::save_project(r.e, "SPAN", &err)); { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; CHECK(files::load_project(r.e, "SPAN", &err)); }
    CHECK(step(r, 0, 2).span == 4); unsetenv("MAGPIE_ROOT");
    r.send(on(2), 1000); r.send(on(5), 400); r.send(off(5), 50); r.send(off(2), 50); CHECK(step(r, 0, 2).span == 0 && step(r, 0, 2).on);
    r.send(on(4), 1000); r.send(on(3), 400); r.send(join({off(3), off(4)}), 50); CHECK(!step(r, 0, 3).on && !step(r, 0, 4).on);  // the end isn't before the start
    // across the pages: hold, + for the next sixteen (made), tap
    r.send(tap(Button::Plus), 1000); CHECK(r.app.overlay().find("AGAIN") != std::string::npos); r.send(tap(Button::Plus), 300);
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.length == 32); }
    r.send(tap(Button::Minus)); r.send(on(15), 1000); r.send(tap(Button::Plus), 400); r.send(on(2), 100); r.send(join({off(2), off(15)}), 50);
    CHECK(step(r, 0, 15).span == 4);
    r.send(join({down(Button::Erase), tap(Button::Minus), up(Button::Erase)}), 1000); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.length == 16); }
    r.send(sh(tap(Button::Minus))); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.length == 32); }
  }
  {  // a quick run over the pads writes every one of them
    Rig r; start(r, "strike"); r.send(tap(Button::Seq));
    r.send(on(1), 10); r.send(on(2), 60); r.send(off(1), 20); r.send(on(3), 40); r.send(off(2), 20); r.send(off(3), 40);
    for (int k = 1; k <= 3; ++k) CHECK(step(r, 0, k).on || step(r, 1, k).on || step(r, 2, k).on);
  }
  {  // SEQ RECORD, stopped: a chord goes in and I'm at the next step
    Rig r; start(r, "lattice"); r.send(tap(Button::Seq)); r.send(tap(Button::SeqRecord));
    r.send(join({on(1), on(3), on(5)}), 10); for (int k = 0; k < 3; ++k) r.send(cw, 50); r.send(join({off(1), off(3)}), 50); CHECK(!step(r, 0, 1).on); r.send(off(5), 50);  // the last pad up writes it
    r.send(join({on(2), on(4), on(6)}), 300); r.send(join({off(2), off(4), off(6)}), 200);
    r.send(cw, 100); r.send(pad(8), 200);  // a rest, then one note
    const auto a = step(r, 0, 1), b = step(r, 0, 5), c = step(r, 0, 10);
    CHECK(a.on && a.span == 4 && a.note == 0 && a.chord[0] == 2 && a.chord[1] == 4 && a.chord[2] == engine::kNoNote);
    CHECK(b.on && b.span == 4 && b.note == 1 && b.chord[0] == 3 && b.chord[1] == 5);
    CHECK(c.on && c.note == 7 && c.chord[0] == engine::kNoNote);
    // leaned on while it's written: the curve is kept
    r.send(on(1), 300); for (int k = 0; k <= 10; ++k) r.send({0xA9, surface::kPadNotes[0], static_cast<uint8_t>(k * 12)}, 30); r.send(off(1), 30);
    const auto d = step(r, 0, 14);
    CHECK(d.on && d.lean == 100 && d.lean_shape == 0 && d.curve[31] > d.curve[8] && d.curve[31] > 90);
    r.send(tap(Button::SeqRecord)); r.send(pad(2)); CHECK(step(r, 0, 2).on);  // off: the pads are steps again
  }
  {  // drums hit together land together
    Rig r; start(r, "strike"); r.send(tap(Button::Seq)); r.send(tap(Button::SeqRecord));
    r.send(join({on(1), on(6)}), 10); r.send(join({off(1), off(6)}), 60); r.send(pad(2), 60);
    CHECK(step(r, 0, 1).on && step(r, 5, 1).on && step(r, 1, 2).on && !step(r, 0, 2).on);
  }
  {  // SAMPLE held: the pads are the sound, and what they play is what a step writes
    Rig r; start(r, "strike"); r.send(tap(Button::Seq));
    r.send(down(Button::Sample), 100); r.send(pad(3), 60); r.send(up(Button::Sample), 60);
    CHECK(r.app.view() == View::Step); r.send(pad(9), 60); CHECK(step(r, 2, 9).on);
    r.send(down(Button::Sample), 100); r.send(cw, 60); r.send(up(Button::Sample), 60); r.send(pad(10), 60); CHECK(step(r, 3, 10).on);
  }
  {  // the lights: dark is empty, full plays, low is still sounding; white and low, another drum
    Rig r; start(r, "strike");
    { auto g = r.e.lock(); auto& p = r.e.track(0).pattern; p.rows[0][0].on = true; p.rows[0][4].on = true; p.rows[0][4].span = 3; p.rows[1][9].on = true; }
    r.send(pad(1)); r.send(tap(Button::Seq));
    auto g = r.e.lock(); const auto L = r.app.pad_lights(); g.unlock();
    CHECK(L[0].tier == 3 && L[4].tier == 3 && L[5].tier == 1 && L[6].tier == 1 && L[5].rgb == L[4].rgb && L[7].tier == 0 && L[1].tier == 0 && L[9].tier == 1 && L[9].rgb != L[0].rgb);
  }
  {  // VALUES: any setting, across the steps
    Rig r; start(r, "lattice"); r.send(tap(Button::B2)); r.send(turn(1, 30, 60)); const std::string last = r.app.model().rows[0][1].label;
    r.send(tap(Button::Seq)); r.send(turn(1, 60, 70)); r.send(tap(Button::B3));
    auto m = r.app.model(); CHECK(m.view == "STEP 1" && m.device == "EMPTY" && m.b_on == 2 && m.rows[0][1].value == "—" && m.rows[0][0].value == last && m.lane.size() == 16);
    r.send(pad(7)); CHECK(!step(r, 0, 7).on);  // picks, never adds
    r.send(turn(1, 20, 110)); m = r.app.model(); CHECK(m.rows[0][1].label == "STEP 7" && m.lane[6] >= 0 && m.lane[5] == -2.0f);
    r.send(turn(2, 90, 20)); const auto n = r.app.model(); CHECK(n.lane_base != m.lane_base && n.lane[6] == m.lane[6]);
    r.send(join({down(Button::Erase), pad(7), up(Button::Erase)})); CHECK(r.app.model().lane[6] == -2.0f);
    r.send(turn(0, 60, 127)); r.send(turn(0, 127, 0));
    CHECK(r.app.model().rows[0][0].value == "VEL");
    r.send(tap(Button::EncoderPush)); CHECK(step(r, 0, 7).on); r.send(turn(1, 0, 127)); CHECK(step(r, 0, 7).vel > 0.97f);
    for (int k = 0; k < 90; ++k) { r.send(tap(Button::B3)); CHECK(r.app.model().b_on == 2); }
    r.send(tap(Button::B2)); CHECK(r.app.model().view == "ALL STEPS");
  }
  {  // stopped, a held step sounds, with its own setting
    Rig r; start(r, "strike"); r.send(pad(1)); r.send(tap(Button::Seq)); r.send(pad(1));
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); auto peak = [&](int n) { float p = 0; for (int k = 0; k < n; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) p = std::max(p, std::fabs(x)); } return p; };
    peak(4000); r.send(on(1), 1000); CHECK(peak(20) < 1e-3f); r.send({}, 300); CHECK(peak(40) > 0.02f); r.send(turn(0, 10, 90)); r.send(off(1), 100); CHECK(step(r, 0, 1).on);
  }
  {  // MAP on SOUND, and a mark on what's moved; EFFECTS shows the chain, and says when what I turn is off
    Rig r; start(r, "lattice"); r.send(sh(tap(Button::B2))); CHECK(r.app.model().view.rfind("MAP", 0) == 0);
    r.send(turn(0, 20, 90)); CHECK(r.app.model().rows[0][0].mods == 1);
    r.send(tap(Button::B2)); CHECK(r.app.model().view == "SOUND" && r.app.model().rows[0][0].mods == 1);
    r.send(tap(Button::KnobFx)); const auto m = r.app.model(); CHECK(m.chain.size() >= 4 && m.chain_sel == r.app.pos());
    while (r.app.model().b[2] != "TURN ON") { const int was = r.app.pos(); r.send(cw); if (r.app.pos() == was) break; }
    CHECK(r.app.model().b[2] == "TURN ON"); r.send(turn(0, 10, 90)); CHECK(r.app.overlay().find(" IS OFF") != std::string::npos);
  }
}

// How loud a frequency comes through a block-by-block process, in dB.
template <class F> float through(float hz, F&& run) {
  double in = 0, out = 0;
  for (int b = 0; b < 120; ++b) {
    std::array<float, dsp::kBlock> l{}, r{};
    for (int s = 0; s < dsp::kBlock; ++s) l[static_cast<size_t>(s)] = r[static_cast<size_t>(s)] = 0.1f * std::sin(dsp::kTwoPi * hz * static_cast<float>(b * dsp::kBlock + s) / dsp::kSr);
    const auto was = l;
    run(l.data(), r.data());
    if (b >= 60) for (int s = 0; s < dsp::kBlock; ++s) { in += static_cast<double>(was[static_cast<size_t>(s)] * was[static_cast<size_t>(s)]); out += static_cast<double>(l[static_cast<size_t>(s)] * l[static_cast<size_t>(s)]); }
  }
  return static_cast<float>(10 * std::log10(out / in));
}

// An EQ on every sound, one for each drum: a page, and settings like any other.
void test_sound_eq() {
  for (const auto& d : params::kDevices) {
    if (d.kind != params::DeviceKind::Source || std::string_view(d.id) == "empty") continue;
    auto dev = dsp::make_device(d.id);
    CHECK(dev->has_eq() && d.count <= params::kMaxParams);
  }
  auto dev = dsp::make_device("lattice");
  auto set = [&](const char* k, float x) { const int i = params::param_index(dev->spec(), k); dev->set(i, params::to_norm(dev->spec().params[i], x)); };
  auto at = [&](float hz) { return through(hz, [&](float* l, float* r) { dev->tone(l, r, dsp::kBlock); }); };
  {  // flat: not a bit is different
    std::array<float, dsp::kBlock> l{}, r{}; for (size_t s = 0; s < l.size(); ++s) l[s] = r[s] = 0.3f * std::sin(static_cast<float>(s) * 0.1f);
    const auto was = l; dev->tone(l.data(), r.data(), dsp::kBlock); CHECK(l == was);
  }
  set("EQ LOW", 9); CHECK(std::fabs(at(40) - 9) < 1.2f && std::fabs(at(3000)) < 0.5f);
  set("EQ LOW", 0); set("EQ MID", -8); set("MID HZ", 2000); CHECK(std::fabs(at(2000) + 8) < 0.7f && std::fabs(at(100)) < 0.6f);
  set("EQ MID", 0); set("EQ HIGH", 6); CHECK(std::fabs(at(14000) - 6) < 1.2f);
  set("EQ HIGH", 0); set("LOW CUT", 400); CHECK(at(60) < -25 && std::fabs(at(2000)) < 0.5f);
  set("LOW CUT", 20); set("HIGH CUT", 2000); CHECK(at(12000) < -25 && std::fabs(at(200)) < 0.5f);
  CHECK(dev->text(params::param_index(dev->spec(), "LOW CUT")) == "OFF");
  // STRIKE: cutting the lows out of the kick leaves the tom alone
  auto kit = [&](int drum, bool cut) {
    dsp::Strike st; const int i = params::param_index(st.spec(), "LOW CUT"); st.select(0); if (cut) st.set(i, 1);
    st.select(2); CHECK(st.get(i) == 0.0f);  // it's the kick's
    dsp::Ctx c; double e = 0; st.note_on(drum, 1); for (int b = 0; b < 80; ++b) { std::array<float, dsp::kBlock> l{}, r{}; st.process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) e += static_cast<double>(x * x); } return e;
  };
  CHECK(kit(0, true) < kit(0, false) * 0.2); CHECK(std::fabs(kit(2, true) / kit(2, false) - 1) < 1e-6);
  // on the panel: the page, a step's own, and through a save, with each drum's kept apart
  Rig r; r.app.start(); for (int k = 0; k < 8 && r.app.model().view != "EQ"; ++k) r.send(tap(Button::B2)); auto m = r.app.model();
  CHECK(m.view == "EQ" && m.device == "STRIKE BD" && m.rows[0][0].label == "EQ LOW" && m.rows[1][0].value == "OFF" && m.dv.kind == dsp::Visual::Kind::Eq);
  for (int v = 64; v <= 110; v += 2) r.send({0xB0, 16, static_cast<uint8_t>(v)});
  CHECK(r.app.model().rows[0][0].value[0] == '+'); const std::string bd = r.app.model().rows[0][0].value;
  r.send(pad(2)); m = r.app.model(); CHECK(m.device == "STRIKE SD" && m.rows[0][0].value == "+0");
  { auto g = r.e.lock(); auto* st = dynamic_cast<dsp::Strike*>(r.e.track(0).source()); st->select(0); }
  std::string err; CHECK(files::save_project(r.e, "eq-try", &err));
  engine::Engine b; CHECK(files::load_project(b, "eq-try", &err));
  auto* st = dynamic_cast<dsp::Strike*>(b.track(0).source()); const int low = params::param_index(st->spec(), "EQ LOW");
  st->select(0); CHECK(st->text(low) == bd); st->select(1); CHECK(st->text(low) == "+0");
  // one from before there was an EQ comes back flat, scenes too
  const std::string path = files::projects_dir() + "/eq-try/project.txt"; std::string t = files::load_text(path); CHECK(!t.empty());
  std::istringstream in(t); std::ostringstream old; std::string ln;
  while (std::getline(in, ln)) {
    if (ln == "magpie 4") ln = "magpie 3";
    std::istringstream w(ln); std::vector<std::string> v; for (std::string x; w >> x;) v.push_back(x);
    if (v.empty() || v[0] == "tone") { if (v.empty()) old << "\n"; continue; }
    if (v[0] == "sdev") v.erase(v.begin() + 2 + 24, v.begin() + 2 + 30);
    if (v[0] == "drums") v.resize(1 + 64);
    if (v[0] == "device" && v[1] == "strike") v.resize(3 + 16);
    for (size_t k = 0; k < v.size(); ++k) old << (k ? " " : "") << v[k];
    old << "\n";
  }
  CHECK(files::save_text(path, old.str())); engine::Engine c; CHECK(files::load_project(c, "eq-try", &err));
  auto* s2 = dynamic_cast<dsp::Strike*>(c.track(0).source()); for (int d = 0; d < 8; ++d) { s2->select(d); CHECK(s2->text(low) == "+0" && s2->text(low + 5) == "OFF"); }
  for (int k = 0; k < engine::kScenes; ++k) if (c.scene(k).stored) for (const auto& sd : c.scene(k).devices[0]) if (sd.id == "strike") for (size_t q = 64; q < sd.s.drums.size(); q += 6) CHECK(std::fabs(sd.s.drums[q] - 0.5f) < 0.01f);
}

// MAIN: EQ, bass, width and warmth on the whole mix, with presets to hear, change and save.
void test_main_tone() {
  dsp::MainEq q; dsp::MainTone t;
  auto at = [&](float hz) { return through(hz, [&](float* l, float* r) { q.aim(t); q.run(l, r, dsp::kBlock); }); };
  CHECK(at(500) == 0.0f);
  t.eq[2] = 6; CHECK(std::fabs(at(1000) - 6) < 0.6f && std::fabs(at(60)) < 0.7f); t.amount = 0.5f; CHECK(std::fabs(at(1000) - 3) < 0.6f);
  t = {}; t.bass = 1; CHECK(at(60) > 6 && std::fabs(at(2000)) < 0.5f);
  {  // WIDTH 0 is mono, and more than 100 leaves the middle alone
    t = {}; t.width = 0; float worst = 0;
    for (int b = 0; b < 100; ++b) { std::array<float, dsp::kBlock> l{}, r{}; for (size_t s = 0; s < l.size(); ++s) { l[s] = std::sin(static_cast<float>(b * 128) * 0.3f + static_cast<float>(s) * 0.3f); r[s] = 0; } q.aim(t); q.run(l.data(), r.data(), dsp::kBlock); if (b > 60) for (size_t s = 0; s < l.size(); ++s) worst = std::max(worst, std::fabs(l[s] - r[s])); }
    CHECK(worst < 0.02f); t.width = 2; CHECK(std::fabs(at(1000)) < 0.05f);
  }
  std::filesystem::remove_all(files::presets_dir());
  Rig r; r.app.start(); r.send(tap(Button::Mute)); auto m = r.app.model(); CHECK(m.device == "TRACK 1" && m.page == "1/4" && m.b[1] == "PAGE +" && m.b[2] == "MUTE"); r.send(tap(Button::B2)); m = r.app.model(); CHECK(m.device == "MAIN" && m.page == "2/4" && m.right == "FLAT" && m.b[2] == "PRESETS");
  r.send(tap(Button::B2)); CHECK(r.app.model().device == "EQ" && r.app.model().rows[0][0].label == "100 HZ");
  r.send(tap(Button::B3)); m = r.app.model(); CHECK(m.vis == screen::Model::Vis::List && m.b[2] == "KEEP" && m.items[static_cast<size_t>(m.index)] == "FLAT");
  r.send({0xB0, 100, 1}); CHECK(r.e.main_name == "WARM" && r.e.main_tone.warmth > 0);  // heard as it's passed
  r.send(tap(Button::B1)); CHECK(r.e.main_name == "FLAT" && r.e.main_tone == dsp::MainTone{});  // and put back
  r.send(tap(Button::B3)); r.send({0xB0, 100, 1}); r.send(tap(Button::EncoderPush)); m = r.app.model(); CHECK(m.right == "WARM" && m.device == "EQ");
  for (int v = 20; v <= 100; v += 2) r.send({0xB0, 16, static_cast<uint8_t>(v)});
  CHECK(r.app.model().right == "WARM*"); const auto mine = r.e.main_tone;
  r.send(tap(Button::B3)); for (int k = 0; k < 30; ++k) r.send({0xB0, 100, 127}); r.e.main_tone = mine; r.send(tap(Button::EncoderPush)); CHECK(r.app.model().view == "NAME THE NEW PRESET"); r.send(tap(Button::B3)); CHECK(r.e.main_name == "MAIN-1" && r.app.model().right == "MAIN-1");
  { auto g = r.e.lock(); r.e.main_tone = {}; } r.send(tap(Button::B3)); m = r.app.model(); CHECK(m.items[1] == "MAIN-1"); r.send({0xB0, 100, 1}); r.send({0xB0, 100, 127}); CHECK(std::fabs(r.e.main_tone.eq[0] - mine.eq[0]) < 0.06f); r.send(tap(Button::EncoderPush));
  std::string err; CHECK(files::save_project(r.e, "main-try", &err)); engine::Engine b; CHECK(files::load_project(b, "main-try", &err)); CHECK(b.main_name == "MAIN-1" && std::fabs(b.main_tone.eq[0] - mine.eq[0]) < 0.06f);
  r.send(tap(Button::B1)); r.send(tap(Button::B1)); CHECK(r.app.model().device == "TRACK 1");
}

// OTT: quiet comes up, loud comes down, and off is untouched. And the sound behind each EQ.
void test_ott() {
  auto level = [](float amp, float ott, float color = 0, float hz = 600) {
    dsp::Ott o; dsp::MainTone t; t.ott = ott; t.ott_color = color; double e = 0, d = 0;
    for (int b = 0; b < 500; ++b) { std::array<float, dsp::kBlock> l{}, r{}; for (int s = 0; s < dsp::kBlock; ++s) l[static_cast<size_t>(s)] = r[static_cast<size_t>(s)] = amp * std::sin(dsp::kTwoPi * hz * static_cast<float>(b * dsp::kBlock + s) / dsp::kSr);
      const auto was = l; o.aim(t); o.run(l.data(), r.data(), dsp::kBlock); if (ott == 0.0f) CHECK(l == was);
      if (b > 300) for (size_t s = 0; s < l.size(); ++s) { e += static_cast<double>(l[s] * l[s]); d += static_cast<double>(was[s] * was[s]); } }
    return 10 * std::log10(e / d);
  };
  CHECK(level(0.3f, 0) == 0.0);
  CHECK(level(0.005f, 1) > 5); CHECK(level(0.8f, 1) < -8); CHECK(level(0.00001f, 1) < 4);  // quiet up, loud down, and hiss left where it is
  CHECK(level(0.05f, 0.2f) > 1 && level(0.05f, 0.2f) < 7);  // a little is a little
  CHECK(level(0.03f, 1, 1, 9000) > level(0.03f, 1, -1, 9000) + 6); CHECK(level(0.03f, 1, 1, 50) < level(0.03f, 1, -1, 50) - 3);
  {  // turning it on and off is quick but not a click
    dsp::Ott o; dsp::MainTone t; float last = 0, jump = 0;
    for (int b = 0; b < 300; ++b) { std::array<float, dsp::kBlock> l{}, r{}; for (int s = 0; s < dsp::kBlock; ++s) l[static_cast<size_t>(s)] = r[static_cast<size_t>(s)] = 0.3f * std::sin(dsp::kTwoPi * 110 * static_cast<float>(b * dsp::kBlock + s) / dsp::kSr); t.ott = b / 50 % 2 ? 0.5f : 0.0f; o.aim(t); o.run(l.data(), r.data(), dsp::kBlock); for (float x : l) { jump = std::max(jump, std::fabs(x - last)); last = x; } }
    CHECK(jump < 0.05f);
  }
  // the panel, a save, and the picture
  Rig r; r.app.start(); r.send(tap(Button::Mute)); r.send(tap(Button::B1)); auto m = r.app.model();  // the last page is one press back
  CHECK(m.device == "OTT · LIMIT" && m.page == "4/4" && m.rows[0][0].label == "OTT" && m.rows[0][1].value == "100%" && m.rows[0][2].value == "0");
  CHECK(m.rows[1][0].label == "LIMIT" && m.rows[1][0].value == "0%");
  {  // LIMIT: at 0 a sound on its way out isn't touched until it's nearly full, and it never passes 1
    for (float x = -0.7f; x <= 0.7f; x += 0.01f) CHECK(dsp::ceiling(x) == x);
    float was = -2; for (float x = -6; x <= 6; x += 0.01f) { const float y = dsp::ceiling(x); CHECK(y >= was && std::fabs(y) <= 1); was = y; CHECK(std::fabs(dsp::ceiling(x, 0) - dsp::softclip(x)) < 1e-6f); }
    r.e.main_limit = 0.4f; std::string err; CHECK(files::save_project(r.e, "LIMITS", &err)); r.e.main_limit = 0; CHECK(files::load_project(r.e, "LIMITS", &err) && std::fabs(r.e.main_limit - 0.4f) < 0.001f); r.e.main_limit = 0;
    const std::string file = files::projects_dir() + "/LIMITS/project.txt"; std::string text = files::load_text(file); const auto at = text.find("\nmain "), end = text.find('\n', at + 1); CHECK(at != std::string::npos);
    CHECK(files::save_text(file, text.substr(0, at) + "\nmain 0 0.2" + text.substr(end))); CHECK(files::load_project(r.e, "LIMITS", &err) && r.e.main_limit == 1); r.e.main_limit = 0;  // saved before there was one: as it sounded then
  }
  for (int v = 0; v <= 60; v += 2) r.send({0xB0, 16, static_cast<uint8_t>(v)});
  CHECK(r.e.main_tone.ott > 0.4f && r.e.main_tone.ott < 0.55f);
  { auto g = r.e.lock(); r.e.main_tone.ott_time = 2; r.e.main_tone.ott_color = -0.5f; }
  std::string err; CHECK(files::save_project(r.e, "ott-try", &err)); engine::Engine b; CHECK(files::load_project(b, "ott-try", &err)); CHECK(std::fabs(b.main_tone.ott - r.e.main_tone.ott) < 0.01f && b.main_tone.ott_time == 2 && b.main_tone.ott_color == -0.5f);
  auto peak = [](const dsp::Visual& v) { return static_cast<int>(std::max_element(v.b.begin(), v.b.end()) - v.b.begin()); };
  dsp::Scope sc; for (int s = 0; s < 4096; ++s) sc.add(0.5f * std::sin(dsp::kTwoPi * 1000 * static_cast<float>(s) / dsp::kSr));
  const auto sp = sc.spectrum(); const auto top = std::max_element(sp.begin(), sp.end()) - sp.begin(); CHECK(std::abs(static_cast<int>(top) - 36) <= 1 && sp[static_cast<size_t>(top)] > 0.85f && sp[10] < 0.2f);  // 1 kHz is 57% of the way along
  Rig k; k.app.start(); for (int q = 0; q < 8 && k.app.model().view != "EQ"; ++q) k.send(tap(Button::B2));
  auto play = [&](int d) { std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); { auto g = k.e.lock(); dynamic_cast<dsp::Strike*>(k.e.track(0).source())->select(d); } k.e.note_on(0, d, 1); for (int q = 0; q < 14; ++q) k.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); return k.app.model().dv; };
  CHECK(k.app.model().dv.nb == 64); const auto hat = play(4); const int hat_at = peak(hat); const auto kick = play(0); CHECK(peak(kick) < 25); CHECK(hat_at > 35);
}

// It was called CHISEL: a card from then comes across whole, once, and its projects open.
void test_renamed() {
  namespace fs = std::filesystem;
  const fs::path sd = files::sd_root(), old = sd / "CHISEL", now = sd / "MAGPIE";
  fs::remove_all(old); fs::remove(now / "from-chisel.txt"); fs::remove_all(now / "projects/WAS-CHISEL"); fs::remove(now / "samples/was.wav");
  std::string err; { engine::Engine e; e.main_db = -3; CHECK(files::save_project(e, "WAS-CHISEL", &err)); }
  std::string t = files::load_text((now / "projects/WAS-CHISEL/project.txt").string()); CHECK(t.rfind("magpie 4", 0) == 0);
  // back to how CHISEL would have left it, playing a sample from its own folder
  std::vector<float> tone(4410); for (size_t k = 0; k < tone.size(); ++k) tone[k] = 0.3f * std::sin(static_cast<float>(k) * 0.05f);
  fs::create_directories(old / "samples"); fs::create_directories(old / "projects/WAS-CHISEL"); fs::create_directories(old / "presets");
  CHECK(files::save_wav((old / "samples/was.wav").string(), tone, tone, &err));
  t.replace(0, 6, "chisel"); const auto dev = t.find("\ndevice strike"); CHECK(dev != std::string::npos);
  CHECK(files::save_text((old / "projects/WAS-CHISEL/project.txt").string(), t)); fs::remove_all(now / "projects/WAS-CHISEL");
  CHECK(files::save_text((old / "presets/MINE.preset").string(), "old")); CHECK(files::save_text((now / "presets/MINE.preset").string(), "new"));
  int told = 0; const auto m = files::bring_from_chisel([&](int, int all) { ++told; CHECK(all == 2); });
  CHECK(m.ran && m.copied == 2 && m.failed == 0 && told == 2);
  CHECK(fs::exists(now / "samples/was.wav") && fs::exists(old / "samples/was.wav"));       // copied, not moved
  CHECK(files::load_text((now / "presets/MINE.preset").string()) == "new");                // nothing of MAGPIE's is replaced
  CHECK(!files::bring_from_chisel().ran);                                                  // once
  engine::Engine e; CHECK(files::load_project(e, "WAS-CHISEL", &err)); CHECK(std::fabs(e.main_db + 3) < 0.01f);
  // a sample it names in the old folder plays from the new one, so the old one can go
  std::string p; { engine::Engine s; s.replace(0, 0, "sampler"); auto got = files::load_wav((now / "samples/was.wav").string(), &err); CHECK(got != nullptr); s.track(0).source()->set_sample(got); CHECK(files::save_project(s, "WAS-SAMPLE", &err)); p = files::load_text((now / "projects/WAS-SAMPLE/project.txt").string()); }
  const std::string ref = (now / "samples/was.wav").string(), was = (old / "samples/was.wav").string(); CHECK(p.find(ref) != std::string::npos);
  for (size_t at; (at = p.find(ref)) != std::string::npos;) p.replace(at, ref.size(), was);
  CHECK(files::save_text((now / "projects/WAS-SAMPLE/project.txt").string(), p)); fs::remove_all(old);
  engine::Engine b; CHECK(files::load_project(b, "WAS-SAMPLE", &err)); CHECK(b.track(0).source()->held() && b.track(0).source()->held()->path == ref);
  fs::remove(now / "from-chisel.txt"); fs::remove(now / "presets/MINE.preset");
}

// EFFECTS: the ENCODER walks the chain while a pad's held, and no pad stays held after it's let go.
void test_encoder_with_pad() {
  const Classic four;
  auto pos = [](Rig& r) { return r.app.pos(); };
  Rig r; r.app.guard(true); r.app.start(); r.send({0xB0, 16, 60}, 3000);
  r.send(down(Button::KnobFx), 1500); r.send(up(Button::KnobFx), 120); CHECK(r.app.view() == View::Effects); const int at = pos(r);
  const uint8_t pad = surface::kPadNotes[0];
  r.send({0x99, pad, 90}, 50); r.send({0xB0, 100, 1}, 100); CHECK(pos(r) == at);     // with the hit: a brush
  r.send({0xA9, pad, 60}, 400); r.send({0xB0, 100, 1}, 100); CHECK(pos(r) == at);    // one click on its own: still a brush
  r.send({0xA9, pad, 62}, 50); r.send({0xB0, 100, 1}, 100); CHECK(pos(r) == at + 1);  // and another: I mean it
  r.send({0xB0, 100, 1}, 100); CHECK(pos(r) == at + 2);
  r.send({0x99, pad, 4}, 50); r.send({0x89, pad, 0}, 1000);                            // a flutter on a held pad, then let go
  r.send({0xB0, 100, 127}, 100); CHECK(pos(r) == at + 1);                             // the first click counts again
  r.send({0x99, pad, 90}, 1500); r.send({0xB0, 100, 127}, 1200); CHECK(pos(r) == at);   // its release never came: silent, so not a hand
}

// SEQ RECORD, stopped, on drums: how long I hold and how I lean are the step's, so it rolls when it plays.
void test_write_held_drum() {
  Rig r; r.app.start(); { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; }
  r.send(tap(Button::Seq)); r.send(tap(Button::SeqRecord));
  r.send({0x99, surface::kPadNotes[1], 80}); r.send({0xB0, 100, 1}); r.send({0xB0, 100, 1}); r.send({0xB0, 100, 1});
  for (int k = 0; k < 10; ++k) r.send({0xA9, surface::kPadNotes[1], static_cast<uint8_t>(k * 12)}, 30);
  r.send({0x89, surface::kPadNotes[1], 0});
  { auto g = r.e.lock(); int n = 0; for (int s = 0; s < 16; ++s) { const auto& st = r.e.track(0).pattern.rows[1][static_cast<size_t>(s)]; if (st.on) { ++n; CHECK(st.steps() == 4.0f && st.lean == 100); } } CHECK(n == 1); }
  r.send(tap(Button::SeqRecord));
  // the arp's SLOWER is slower
  { Rig a; a.app.start(); a.send(tap(Button::NoteRepeat)); auto rate = [&] { return a.app.model().rows[0][1].value; }; CHECK(rate() == "1/16"); a.send(tap(Button::B1)); a.send(tap(Button::B1)); CHECK(rate() == "1/8"); a.send(tap(Button::B2)); CHECK(rate() == "1/8T"); }
  // from TOUCH, STEPS has the drum's sound on the knobs, not the last page it happens to have
  r.send(tap(Button::Sample)); r.send(tap(Button::B1)); CHECK(r.app.model().view == "TOUCH"); r.send(tap(Button::Seq)); CHECK(r.app.model().rows[0][0].label == "DRUM");
}

// SAMPLE in a file: any number, each with a name; picked, played, kept by scenes and saved.
void test_file_samples() {
  auto& lib = magpie::modules::Library::get();
  auto wrong = [&](const char* t, const char* says) { const auto& e = lib.add("bad.syn", t); const bool ok = !e.module && e.problem.text.find(says) != std::string::npos; if (!ok) std::printf("  %s: %s\n", t, e.problem.text.c_str()); CHECK(ok); };
  wrong("out = play(body, note)", "SAMPLE BODY"); wrong("sample BODY\nout = play(bodi, note)", "DID YOU MEAN BODY"); wrong("sample BODY\nout = body", "IS A SAMPLE"); wrong("sample BODY\nout = play(body)", "IT GOES LIKE THIS");
  wrong("sample A\nsample A\nout = play(a, note)", "TWO SAMPLES"); wrong("sample A\nknob A 0 to 1\nout = play(a, note)", "PICK ANOTHER"); wrong("sample PLAY\nout = play(play, note)", "MEANS SOMETHING"); wrong("sample A\na = 1\nout = a", "IS A SAMPLE");
  {  // forty of them
    std::string t, sum = "out = 0"; for (int k = 0; k < 40; ++k) { t += "sample S" + std::to_string(k) + "\n"; sum += " + play(s" + std::to_string(k) + ", note)"; }
    const auto& e = lib.add("many.syn", t + sum); CHECK(e.module && e.module->samples.size() == 40 && dsp::make_device("many.syn")->slots() == 40);
  }
  CHECK(lib.add("natural.syn", "natural = 3\nout = sine(natural)").module);  // a name of my own still wins
  auto tone = [](float hz, float secs, const char* path) { auto s = std::make_shared<dsp::Sample>(); for (int i = 0; i < static_cast<int>(secs * 44100); ++i) { s->l.push_back(0.5f * std::sin(6.2831853f * hz * static_cast<float>(i) / 44100)); s->r.push_back(0); } s->path = path; return s; };
  CHECK(lib.add("pair.syn", "sample ONE\nsample TWO\nknob BLEND 0 to 100 start 0\nout = mix(play_left(one, note), play_left(two, note, 0, 1), blend)").module);
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto hears = [&](dsp::Device& d) { int cross = 0; float prev = 0, top = 0; d.kill(); d.note_on(0, 1); for (int k = 0; k < 172; ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; dsp::Ctx c; d.process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) { cross += prev <= 0 && x > 0; prev = x; top = std::max(top, std::fabs(x)); } } return top < 1e-4f ? 0.0f : static_cast<float>(cross) * 44100 / (172 * dsp::kBlock); };
  engine::Engine e; e.replace(0, 0, "pair.syn");
  auto* d = e.track(0).source(); CHECK(d->bundle() && d->bundle()->size() == 2 && hears(*d) > 0);  // something to hear before anything's picked
  d->put_slot(0, tone(440, 2, "/a.wav")); d->put_slot(1, tone(200, 0.1f, "/b.wav"));
  CHECK(std::fabs(hears(*d) - 440) < 6); d->set(0, 1); CHECK(std::fabs(hears(*d) - 200) < 6);  // pad 1 is the speed it was recorded at, and TWO goes round
  d->kill(); d->note_on(12, 1); { int cross = 0; float prev = 0; for (int k = 0; k < 172; ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) { cross += prev <= 0 && x > 0; prev = x; } } CHECK(std::abs(cross - 200) < 8); }  // an octave up, in half a second
  // each scene has its own, and the project keeps them all
  e.store_scene(0); e.store_scene(1); d = e.track(0).source(); d->put_slot(1, tone(300, 0.1f, "")); e.store_scene(1);
  e.launch_quantize = 2; e.cue_scene(0); for (int k = 0; k < 8; ++k) e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
  CHECK(std::fabs(hears(*e.track(0).source()) - 200) < 6);
  std::string err; { files::save_wav(files::samples_dir() + "/pairone.wav", tone(440, 1, "")->l, tone(440, 1, "")->l, &err); }
  e.track(0).source()->put_slot(0, files::load_wav(files::samples_dir() + "/pairone.wav", &err)); e.track(0).source()->put_slot(1, tone(250, 0.1f, "")); e.store_scene(0);
  CHECK(files::save_project(e, "PAIR", &err));
  engine::Engine b; CHECK(files::load_project(b, "PAIR", &err)); auto* n = b.track(0).source();
  CHECK(n->id() == "pair.syn" && n->slots() == 2 && (*n->bundle())[0]->path.ends_with("pairone.wav") && std::fabs(hears(*n) - 250) < 6);
  const auto& sc = b.scene(1).devices[0][0]; CHECK(sc.bundle && (*sc.bundle)[1] && std::abs(static_cast<int>((*sc.bundle)[1]->frames()) - 4410) < 3);
  // picking them on the panel: B2 goes through the names, and the next empty one is offered
  Rig rg; { auto g = rg.e.lock(); rg.e.replace(0, 0, "pair.syn"); } rg.app.start();
  rg.send(tap(Button::SampleSelect)); CHECK(rg.app.model().b[1] == "TO: ONE"); rg.send(tap(Button::B2)); CHECK(rg.app.model().b[1] == "TO: TWO"); rg.send(tap(Button::B2)); CHECK(rg.app.model().b[1] == "TO: TAPE"); rg.send(tap(Button::B2)); rg.send(tap(Button::B2)); CHECK(rg.app.model().b[1] == "TO: ONE");
  rg.send(tap(Button::B3)); CHECK(rg.app.overlay().find("→ ONE") != std::string::npos && rg.app.overlay().find("TWO NEXT") != std::string::npos); rg.send(tap(Button::SampleSelect)); CHECK(rg.app.model().b[1] == "TO: TWO");
  // an effect can have them too
  CHECK(lib.add("dust.efx", "sample DUST\nout = in + play(dust, natural, 0, 1)").module);
  { auto g = rg.e.lock(); two_left(rg.e, 0); const int at = static_cast<int>(rg.e.track(0).lane.size()); CHECK(rg.e.add(0, "dust.efx", at) && rg.e.track(0).lane[static_cast<size_t>(at)]->slots() == 1); }
  CHECK(lib.add("start.syn", "choice SHAPE soft, hard, wild start hard\nout = sine(note)").module && dsp::make_device("start.syn")->text(0) == "HARD"); wrong("choice SHAPE soft, hard start loud\nout = 1", "START ISN'T ONE");
  // the ones built in are there with no card, and a file of the same name takes their place
  CHECK(lib.find("phasebend.syn") && lib.find("duckecho.efx"));
}

// PICTURE lines: what a file draws of itself, and what they say when they can't.
void test_file_pictures() {
  auto& lib = magpie::modules::Library::get();
  using L = dsp::Visual::Layer;
  auto wrong = [&](const char* t, int line, const char* says) { const auto& e = lib.add("bad.syn", t); const bool ok = !e.module && e.problem.line == line && e.problem.text.find(says) != std::string::npos; if (!ok) std::printf("  %s: %d %s\n", t, e.problem.line, e.problem.text.c_str()); CHECK(ok); };
  wrong("out = saw(note)\npicture", 2, "SOMETHING TO DRAW"); wrong("picture blub\nout = saw(note)", 1, "I DON'T KNOW BLUB"); wrong("out = saw(note)\npicture dot x", 2, "NEEDS TWO"); wrong("out = saw(note)\npicture line sine(x)", 2, "USE SIN(X)");
  wrong("a = ramp(note)\nb = lowpass(a, 500)\nout = b\npicture line b across a", 4, "LINE 2 REMEMBERS"); wrong("out = 1\npicture line out across zed", 2, "I DON'T KNOW ZED"); wrong("out = 1\npicture sample zed", 2, "NO SAMPLE CALLED"); wrong("out = 1\npicture out height 5 to 2", 2, "BIGGER");
  wrong("out = 1\npicture out over 90 seconds", 2, "30 SECONDS"); wrong("out = 1\npicture out, 5", 2, "JUST ONE"); wrong("out = 1\npicture line x, x", 2, "TOO MANY");
  { std::string t = "out = 1\n"; for (int k = 0; k < 9; ++k) t += "picture out\n"; wrong(t.c_str(), 10, "8 PICTURE"); }
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto run = [&](dsp::Device& d, int blocks) { for (int k = 0; k < blocks; ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; dsp::Ctx c; d.process(l.data(), r.data(), dsp::kBlock, c); } };
  auto drawn = [](const dsp::Device& d) { dsp::Visual v; d.visual(v); return v.layers; };
  {  // none: as before. A picture doesn't change the sound, or what it costs to make
    CHECK(lib.add("plain.syn", "a = ramp(note)\nout = sin(a * 2 * pi)").module && lib.add("drawn.syn", "picture left dim line x\npicture line sin(a * 2 * pi) across a\nknob BEND 0 to 100 start 30\npicture bar bend / 100\npicture right dot x, hit\na = ramp(note)\nout = sin(a * 2 * pi)").module);
    auto p = dsp::make_device("plain.syn"), q = dsp::make_device("drawn.syn"); CHECK(drawn(*p).empty()); p->note_on(3, 1); q->note_on(3, 1);
    bool same = true; for (int k = 0; k < 40; ++k) { run(*p, 1); auto a = l; run(*q, 1); (void)drawn(*q); for (size_t i = 0; i < a.size(); ++i) same &= std::fabs(a[i] - l[i]) < 1e-6f; } CHECK(same);
    const auto v = drawn(*q); CHECK(v.size() == 4 && v[0].half == 1 && v[0].dim && v[1].kind == L::Kind::Line && v[2].kind == L::Kind::Bar && v[3].kind == L::Kind::Dot && v[3].half == 2);
    CHECK(std::fabs(v[0].a[0] - 0.5f) < 0.01f && std::fabs(v[0].a[127] - 1) < 0.01f && std::fabs(v[1].a[32] - 1) < 0.02f && std::fabs(v[1].a[95] - 0) < 0.02f && std::fabs(v[2].a[0] - 0.3f) < 0.01f && std::fabs(v[3].b[0] - 1) < 0.01f);
  }
  {  // with nothing playing it still follows the knobs; ACROSS goes over anything, and only what comes from it moves
    CHECK(lib.add("idle.syn", "knob FALL 100 to 2000 start 1000 ms\nms = age * 1000\nshape = limit(1 - ms / fall, 0, 1)\nout = saw(note) * shape\npicture line shape across ms 0 to 2000 height 0 to 1").module);
    auto d = dsp::make_device("idle.syn"); auto a = drawn(*d)[0].a; CHECK(std::fabs(a[0] - 1) < 0.01f && std::fabs(a[32] - 0.5f) < 0.02f && a[70] < 0.01f);
    d->set(0, 1); a = drawn(*d)[0].a; CHECK(std::fabs(a[64] - 0.5f) < 0.02f);
  }
  {  // a stack: nine, the far one first, and the lit one is where it is now
    CHECK(lib.add("stack.syn", "ms = age * 1000\na = ramp(note)\nfade = limit(1 - ms / 1000, 0, 1)\nout = sin(a * 2 * pi) * fade\npicture stack a * fade across a through ms 0 to 1000 height 0 to 1").module);
    auto d = dsp::make_device("stack.syn"); auto v = drawn(*d); CHECK(v.size() == 9 && v[0].back == 1 && v[8].back == 0 && !v[8].dim && v[0].dim && std::fabs(v[8].a[127] - 1) < 0.01f && std::fabs(v[4].a[127] - 0.5f) < 0.01f && v[0].a[127] < 0.01f);
    d->note_on(0, 1); run(*d, 172); v = drawn(*d); int lit = -1, n = 0; for (int k = 0; k < 9; ++k) if (!v[static_cast<size_t>(k)].dim) { lit = k; ++n; } CHECK(n == 1 && lit == 4);  // half a second in
    wrong("out = 1\npicture stack out across x", 2, "A STACK LOOKS LIKE"); wrong("a = ramp(note)\nout = a\npicture stack a across a through b", 3, "I DON'T KNOW B");
  }
  {  // a trace is what happened: names of your own that are also words here still work
    CHECK(lib.add("trace.efx", "over = smooth(abs(in), 5)\nout = in\npicture over over 1 second height 0 to 1").module);
    auto d = dsp::make_device("trace.efx"); dsp::Ctx c;
    for (int k = 0; k < 172; ++k) { std::fill(l.begin(), l.end(), 0.5f); r = l; d->process(l.data(), r.data(), dsp::kBlock, c); }
    for (int k = 0; k < 172; ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; d->process(l.data(), r.data(), dsp::kBlock, c); }
    const auto a = drawn(*d)[0].a; CHECK(a[20] > 0.45f && a[110] < 0.05f);
  }
  {  // a sample's outline
    CHECK(lib.add("look.syn", "sample ONE\nout = play(one, note)\npicture sample one").module); engine::Engine e; e.replace(0, 0, "look.syn");
    auto s = std::make_shared<dsp::Sample>(); for (int i = 0; i < 44100; ++i) { s->l.push_back(i < 22050 ? 0.8f * std::sin(static_cast<float>(i) * 0.1f) : 0); } s->r = s->l; e.track(0).source()->put_slot(0, s);
    const auto v = drawn(*e.track(0).source()); CHECK(v.size() == 1 && v[0].kind == L::Kind::Outline && v[0].a[30] > 0.85f && v[0].b[30] < 0.15f && std::fabs(v[0].a[100] - 0.5f) < 0.01f);
  }
  {  // rubbish never breaks it
    const char* pieces[] = {"left", "right", "dim", "line", "dot", "bar", "sample", "trace", "stack", "through", "x", "a", ",", "across", "over", "height", "0", "1", "to", "seconds", "sin(x)", "saw(a)", "-", "*", "(", ")", "out", "note", "ms"};
    dsp::Rng rng(9); int made = 0;
    for (int k = 0; k < 6000; ++k) { std::string t = "a = ramp(note)\nout = lowpass(a, 900)\npicture"; for (int n = 0; n < 1 + static_cast<int>(rng.next() % 7); ++n) t += std::string(" ") + pieces[rng.next() % std::size(pieces)]; magpie::modules::Problem p; auto m = magpie::modules::compile("fuzz.syn", t, &p); CHECK(m || !p.text.empty()); if (m && k % 7 == 0) { const auto& e = lib.add("fuzz.syn", t); if (e.module) { ++made; auto d = dsp::make_device("fuzz.syn"); (void)drawn(*d); d->note_on(0, 1); run(*d, 3); for (const auto& y : drawn(*d)) for (float z : y.a) CHECK(z >= 0 && z <= 1); } } }
    CHECK(made > 10);
  }
}

// Presets for every effect: heard on the way past, on when they were off, and none of them silent or a jump scare.
void test_fx_presets() {
  const Classic four;
  std::filesystem::remove_all(files::presets_dir()); auto& lib = magpie::modules::Library::get(); lib.scan_presets(files::presets_dir());
  std::vector<float> dl, dr;
  {  // a bar of drums with a chord in it
    engine::Engine e; e.replace(0, 0, "strike"); e.replace(1, 0, "swarm"); e.main_comp = 0; std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
    for (int b = 0; b < 1000; ++b) { if (b % 170 == 0) { e.note_on(0, 0, 1); for (int n : {0, 4, 7}) e.note_on(1, n, 0.7f); } if (b % 170 == 85) { e.note_on(0, 1, 1); for (int n : {0, 4, 7}) e.note_off(1, n); } e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); dl.insert(dl.end(), l.begin(), l.end()); dr.insert(dr.end(), r.begin(), r.end()); }
  }
  double dry = 0; for (float x : dl) dry += static_cast<double>(x * x);
  int effects = 0;
  std::vector<const params::DeviceSpec*> specs; for (const auto& d : params::kDevices) specs.push_back(&d);
  specs.push_back(params::find("duckecho.efx")); CHECK(specs.back());
  for (const auto* one : specs) {
    const auto& d = *one;
    if (d.kind == params::DeviceKind::Source) continue;
    ++effects; const auto all = lib.presets(d.id); CHECK(all.size() >= 5);
    for (const auto* p : all) {
      auto dev = dsp::make_device(d.id);
      for (const auto& x : p->settings) {
        const int i = params::param_index(d, x.label); const auto& ps = d.params[i]; bool ok = !ps.names; float n = 0;
        if (ps.names) { for (int k = 0; k < ps.count; ++k) if (x.value == ps.names[k]) { ok = true; n = static_cast<float>(k) / static_cast<float>(ps.count - 1); } }
        else { const float v = std::strtof(x.value.c_str(), nullptr); ok = v >= ps.lo - 1e-3f && v <= ps.hi + 1e-3f; n = params::to_norm(ps, v); }
        if (!ok) std::printf("%s %s: %s %s\n", d.id, p->name.c_str(), x.label.c_str(), x.value.c_str());
        CHECK(ok); dev->set(i, n);
      }
      dsp::Ctx c; c.playing = true; std::vector<float> side(dsp::kBlock); for (auto& s : c.side) s = side.data();
      double wet = 0, diff = 0; float top = 0; auto l = dl, r = dr;
      for (size_t at = 0; at + dsp::kBlock <= l.size(); at += dsp::kBlock) { c.beat = static_cast<double>(at) / static_cast<double>(c.samples_per_beat()); std::copy_n(dl.begin() + static_cast<long>(at), dsp::kBlock, side.begin()); dev->process(l.data() + at, r.data() + at, dsp::kBlock, c); }
      for (size_t s = 0; s < l.size(); ++s) { wet += static_cast<double>(l[s] * l[s]); diff += static_cast<double>((l[s] - dl[s]) * (l[s] - dl[s])); top = std::max(top, std::fabs(l[s])); }
      const double db = 10 * std::log10(wet / dry); bool ducks = false; for (const auto& x : p->settings) ducks |= x.label == "SIDECH";
      const bool ok = std::isfinite(wet) && db > (ducks ? -36 : -14) && db < 5 && top < 2.5f && diff > dry * 1e-5;
      if (!ok) std::printf("%s %s: %.1f dB, peak %.2f, %.6f different\n", d.id, p->name.c_str(), db, static_cast<double>(top), diff / dry);
      CHECK(ok);
    }
  }
  CHECK(effects == 28);
  Rig r; r.app.start(); r.send(tap(Button::KnobFx)); r.send({0xB0, 100, 1}, 100); auto m = r.app.model(); const int at = r.app.pos(); CHECK(at > 0 && m.b[2] == "TURN ON");
  const auto s3 = join({down(Button::Shift), tap(Button::B3), up(Button::Shift)});
  r.send(s3); m = r.app.model(); CHECK(m.vis == screen::Model::Vis::List && m.items[0] == "SAVE THIS EFFECT" && m.items.size() > 5);
  r.send({0xB0, 100, 1}); CHECK(!r.e.track(0).bypass[static_cast<size_t>(at)]); r.send(tap(Button::B1)); CHECK(r.e.track(0).bypass[static_cast<size_t>(at)]);  // heard, and off again
  r.send(s3); r.send({0xB0, 100, 1}); r.send(tap(Button::EncoderPush)); CHECK(!r.e.track(0).bypass[static_cast<size_t>(at)] && r.app.model().b[2] == "TURN OFF");
}

// Any BASS, on an empty track, without knowing which engine makes one.
void test_kinds() {
  for (const char* kind : {"KITS", "BASSS", "LEADS", "PADS", "KEYS", "PLUCKS", "MALLETS", "BREAKS", "TEXTURES"}) {
    Rig r; { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); r.e.track(1).pattern = engine::Pattern{}; } r.app.start(); r.send(tap(Button::PadBank)); r.send(pad(1));
    const auto m = r.app.model(); const std::string want = std::string(kind) == "BASSS" ? "BASSES" : kind;
    const auto it = std::find(m.items.begin(), m.items.end(), want); CHECK(it != m.items.end()); if (it == m.items.end()) continue;
    for (int n = 0; n < 200 && r.app.model().index != it - m.items.begin(); ++n) r.send({0xB0, 100, static_cast<uint8_t>(r.app.model().index < it - m.items.begin() ? 1 : 127)});
    r.send(tap(Button::EncoderPush)); const auto l = r.app.model(); CHECK(l.items.size() >= 8 && l.index == 0 && l.b[2] == "KEEP");
    auto id = [&] { auto g = r.e.lock(); return std::string(r.e.track(1).source()->id()); };
    CHECK(id() != "empty");  // heard already
    for (size_t k = 1; k < l.items.size(); ++k) { r.send({0xB0, 100, 1}, 60); const auto n = r.app.model(); const auto* sp = params::find(id()); CHECK(sp && n.notes[k] == sp->name); }
    r.send(tap(Button::B1)); CHECK(id() == "empty" && r.app.model().view == "SOUND");
    r.send(pad(1)); for (int n = 0; n < 200 && r.app.model().index != it - m.items.begin(); ++n) r.send({0xB0, 100, static_cast<uint8_t>(r.app.model().index < it - m.items.begin() ? 1 : 127)});
    r.send(tap(Button::EncoderPush)); r.send(tap(Button::EncoderPush)); CHECK(id() != "empty" && r.app.model().vis != screen::Model::Vis::List && r.app.overlay().find("SEQ: STEPS") != std::string::npos);
  }
}

// ERASE + the button of what should go, and SHIFT + - for all of it back.
void test_erase() {
  const Classic four;
  auto er = [](std::vector<uint8_t> v) { return join({down(Button::Erase), v, up(Button::Erase)}); };
  const auto undo = join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)});
  auto fill = [](Rig& r) {
    auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& tr = r.e.track(0); tr.pattern = engine::Pattern{};
    auto& a = tr.pattern.rows[0][0]; a.on = true; a.note = 0; a.chord[0] = 2; a.shape = engine::kChordRec;
    tr.pattern.rows[0][4].on = true; tr.pattern.rows[0][4].note = 2; tr.pattern.set_lock(4, 0, 1, -1, 0.7f); tr.pattern.set_lock(4, 1, 0, -1, 0.7f);
    tr.mix.level_db = -12; tr.source()->set(0, 0.9f); r.e.toggle_bypass(0, 1);
  };
  auto n = [](Rig& r) { auto g = r.e.lock(); int k = 0; for (const auto& row : r.e.track(0).pattern.rows) for (const auto& s : row) k += s.on; return k; };
  auto id = [](Rig& r) { auto g = r.e.lock(); return std::string(r.e.track(0).source()->id()); };
  for (auto b : {Button::PadBank, Button::Sample}) for (auto from : {Button::Sample, Button::Seq, Button::KnobFx, Button::Mute}) {
    Rig r; r.app.start(); fill(r); r.send(tap(from)); const auto view = r.app.view();
    r.send(er(tap(b)), 100);
    CHECK(id(r) == "empty" && n(r) == 0 && r.app.view() == view && r.app.track() == 0);
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == 0 && r.e.track(0).bypass[1] && !r.e.track(0).pattern.has_locks(4)); }
    r.send(undo);
    CHECK(id(r) == "lattice" && n(r) == 2);
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == -12 && !r.e.track(0).bypass[1] && r.e.track(0).pattern.has_locks(4) && r.e.track(0).source()->get(0) > 0.85f); }
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 1);  // on its own it still picks the track
  }
  { Rig r; r.app.start(); fill(r); r.send(er(tap(Button::Seq))); CHECK(n(r) == 0 && id(r) == "lattice"); r.send(undo); CHECK(n(r) == 2); }
  { Rig r; r.app.start(); fill(r); r.send(er(tap(Button::KnobFx))); { auto g = r.e.lock(); const auto& tr = r.e.track(0); CHECK(tr.bypass[1] && tr.pattern.find_lock(4, 0, 1, -1) && !tr.pattern.find_lock(4, 1, 0, -1)); } CHECK(n(r) == 2 && r.app.view() == View::Sound); r.send(undo); { auto g = r.e.lock(); CHECK(!r.e.track(0).bypass[1] && r.e.track(0).pattern.find_lock(4, 1, 0, -1)); } }
  { Rig r; r.app.start(); fill(r); r.send(er(tap(Button::Mute))); { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == 0); } r.send(undo); { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == -12); } }
  {  // a pad's own note comes out, and the rest of its chord stays
    Rig r; r.app.start(); fill(r); r.send(er(pad(3))); { auto g = r.e.lock(); const auto& a = r.e.track(0).pattern.rows[0][0]; CHECK(a.on && a.note == 0 && a.chord[0] == engine::kNoNote); } CHECK(n(r) == 1);
    r.send(undo); CHECK(n(r) == 2); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][0].chord[0] == 2); }
    r.send(down(Button::Erase)); CHECK(r.app.model().overlay.rfind("ERASE", 0) == 0 && r.app.model().overlay.find("PAD BANK") != std::string::npos); r.send(up(Button::Erase)); CHECK(r.app.model().overlay.rfind("ERASE", 0) != 0);
  }
}

// Scales: on the pads, in what a step writes, in GEN, and kept with the project.
void test_scales() {
  const Classic four;
  using namespace dsp;
  for (int i = 0; i < kScaleCount; ++i) {
    const auto& s = kScales[i];
    CHECK(std::string(s.cell).size() <= 6 && s.semis[0] == 0);
    for (int k = 1; k < s.n; ++k) CHECK(s.semis[static_cast<size_t>(k)] > s.semis[static_cast<size_t>(k - 1)] && s.semis[static_cast<size_t>(k)] < 12);
    for (int t : {-1, 0, 1, 2, 3, 4, 5, 6}) for (int k = -20; k < 20; ++k) {
      CHECK(scale_note(i, t, k + 1) > scale_note(i, t, k));                                   // always up, in every tuning
      CHECK(scale_index(i, t, scale_note(i, t, k)) == k);                                      // there and back
      if (t >= 0 && i > 0) { const float c = 1200.0f * std::log2(tuning(t).hz(scale_note(i, t, k), 60) / tuning(t).hz(0, 60)); CHECK(std::fabs(c - 100.0f * static_cast<float>(scale_note(i, -1, k))) < 34); }  // and it's that scale
    }
  }
  CHECK(scale_text(kLydian) == "1 2 3 #4 5 6 7" && scale_text(7) == "1 b2 b3 4 b5 b6 b7");
  CHECK(!takes_scales(8) && !takes_scales(9) && !takes_scales(7) && !takes_scales(10));
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  setenv("MAGPIE_ROOT", "/tmp/magpie-scales", 1); std::filesystem::remove_all("/tmp/magpie-scales"); std::filesystem::create_directories(files::projects_dir());
  {
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.replace(1, 0, "sampler"); for (int t = 0; t < 2; ++t) r.e.track(t).pattern = engine::Pattern{}; } r.app.start();
    auto played = [&](int p) { r.send(pad(p)); r.send(tap(Button::Seq)); r.send(pad(1)); auto g = r.e.lock(); auto& st = r.e.track(r.app.track()).pattern.rows[0][0]; const int n = st.note; st = engine::Step{}; g.unlock(); r.send(tap(Button::Sample)); return n; };
    CHECK(played(4) == 3);  // a synth plays every note until I choose
    r.send(tap(Button::Levels16)); CHECK(r.app.model().rows[0][1].label == "SCALE");
    for (int v = 0; v <= 127; ++v) { r.send({0xB0, 17, static_cast<uint8_t>(v)}); if (r.app.model().rows[0][1].value == "LYDIAN") break; }
    CHECK(r.app.model().rows[0][1].value == "LYDIAN");
    r.send(tap(Button::Levels16)); r.send(tap(Button::Levels16));
    CHECK(played(4) == 6 && played(8) == 12);  // the raised fourth, and the octave
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 1); CHECK(played(3) == 63);  // SAMPLER as it was: minor
    r.send(join({down(Button::PadBank), pad(1), up(Button::PadBank)})); while (r.app.panel() != Panel::Levels) r.send(tap(Button::Levels16));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)})); r.send(tap(Button::Levels16)); r.send(tap(Button::PadBank));
    if (r.app.panel() != Panel::None) r.send(tap(Button::Sample));
    CHECK(played(3) == 64 && played(4) == 66);
    std::string err; CHECK(files::save_project(r.e, "KEY", &err)); { auto g = r.e.lock(); r.e.track(0).scale = r.e.track(1).scale = -1; CHECK(files::load_project(r.e, "KEY", &err)); CHECK(r.e.track(0).scale == kLydian && r.e.track(1).scale == kLydian && r.e.track(2).scale == kLydian); }
    // GEN stays in it, whatever it's set to
    auto g = r.e.lock(); auto& tr = r.e.track(0); tr.gen.v[0] = engine::kGenReplace; tr.gen.v[2] = 16; tr.gen.v[6] = 4; tr.gen.v[11] = 3; tr.gen.v[21] = 60;
    int n = 0;
    for (int k = 0; k < 256; ++k) { auto x = tr.gen.at(k, 12, false); engine::Engine::in_key(tr, x); for (int j = 0; j < x.nnotes; ++j, ++n) CHECK(scale_snap(kLydian, 0, x.notes[static_cast<size_t>(j)]) == x.notes[static_cast<size_t>(j)]); }
    CHECK(n > 100);
  }
  {  // RESONATOR's list got longer: a project from before keeps the scale it had
    Rig r; std::string err; const int si = params::param_index(*params::find("resonator"), "SCALE");
    int at = -1; { auto g = r.e.lock(); for (size_t d = 0; d < r.e.track(0).lane.size(); ++d) if (r.e.track(0).lane[d]->id() == "resonator") at = static_cast<int>(d); r.e.track(0).lane[static_cast<size_t>(at)]->set(si, 6.0f / 7.0f); r.e.store_scene(0); }
    CHECK(files::save_project(r.e, "OLD", &err));
    const std::string path = files::projects_dir() + "/OLD/project.txt"; std::string text; { std::ifstream f(path); std::stringstream b; b << f.rdbuf(); text = b.str(); }
    const auto k = text.find("scales 2\n"); CHECK(k != std::string::npos); text.erase(k, 9); { std::ofstream f(path); f << text; }
    auto g = r.e.lock(); CHECK(files::load_project(r.e, "OLD", &err)); CHECK(r.e.track(0).lane[static_cast<size_t>(at)]->text(si) == "WHOLE");
  }
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

// APX: every key off by its own amount, always the same one; then glitches of the note itself, with
// no noise, never louder than it was, and no clicks or buzz.
void test_apx() {
  auto offs = [](float amount, uint32_t engine) { std::vector<float> c; for (int k = -12; k < 36; ++k) { dsp::Apx a; a.init(); a.amount = amount; a.on_note(k, engine, false); c.push_back(a.pitch_cents()); } return c; };
  const auto a = offs(50, 2);
  CHECK(a == offs(50, 2) && a != offs(50, 3));  // the same each time I play it, and each engine has its own
  float lo = 0, hi = 0; int close = 0;
  for (size_t k = 0; k < a.size(); ++k) { lo = std::min(lo, a[k]); hi = std::max(hi, a[k]); if (k) close += std::fabs(a[k] - a[k - 1]) < 1; }
  CHECK(lo < -45 && hi > 45 && lo >= -70 && hi <= 70 && close < 6);
  for (float c : offs(0, 2)) CHECK(c == 0);
  auto play = [](dsp::Apx& x, int key, bool hold, std::vector<float>* dry) {
    x.on_note(key, 2, hold);
    std::vector<float> y(44100);
    for (int i = 0; i < 44100; ++i) { const float s = 0.5f * std::sin(static_cast<float>(i) * 0.06f) * std::exp(-static_cast<float>(i) / 30000.0f); if (dry) dry->push_back(s); y[static_cast<size_t>(i)] = x.process(s); }
    return y;
  };
  dsp::Apx x; x.init();
  int glitched[3] = {};
  for (int at = 0; at < 3; ++at) {
    x.amount = at == 0 ? 50.0f : at == 1 ? 70.0f : 100.0f;
    dsp::Apx clean; clean.init(); clean.amount = 50;
    for (int k = 0; k < 24; ++k) {
      const auto y = play(x, k, false, nullptr), c = play(clean, k, false, nullptr);
      float peak = 0, step = 0;
      for (size_t i = 0; i < y.size(); ++i) { peak = std::max(peak, std::fabs(y[i])); if (i) step = std::max(step, std::fabs(y[i] - y[i - 1])); glitched[at] += std::fabs(y[i] - c[i]) > 0.01f; }
      CHECK(peak < 0.54f && step < 0.045f);  // as loud as the note, and no edge sharper than the note's own by much
      float early = 0;
      for (size_t i = 0; i < 900; ++i) early = std::max(early, std::fabs(y[i] - c[i]));
      CHECK(early < 5e-3f || k == 0);  // the start of a note is always clean
    }
  }
  CHECK(glitched[0] == 0 && glitched[1] > 24 * 1500 && glitched[2] > glitched[1] * 3 / 2);
  x.amount = 100;
  CHECK(play(x, 5, true, nullptr) == play(x, 5, true, nullptr));  // HOLD: the same glitches as well
  x.on_note(5, 2, false);
  float quiet = 0;
  for (int i = 0; i < 88200; ++i) x.process(0);  // whatever was still ringing
  for (int i = 0; i < 88200; ++i) quiet = std::max(quiet, std::fabs(x.process(0)));
  CHECK(quiet < 1e-6f);  // silence in, silence out: it adds nothing of its own
}

// Every button does something, or says why not, wherever I am; and there's always a way out.
void test_button_pass() {
  using V = std::function<void(Rig&)>;
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  setenv("MAGPIE_ROOT", "/tmp/magpie-buttons", 1);
  std::filesystem::remove_all("/tmp/magpie-buttons"); std::filesystem::create_directories(files::projects_dir()); std::filesystem::create_directories(files::samples_dir());
  auto sh = [](Button b) { return join({down(Button::Shift), tap(b), up(Button::Shift)}); };
  const std::vector<V> places = {[](Rig&) {}, [&](Rig& r) { r.send(tap(Button::KnobFx)); }, [&](Rig& r) { r.send(tap(Button::PadFx)); }, [&](Rig& r) { r.send(sh(Button::PadFx)); }, [&](Rig& r) { r.send(tap(Button::Seq)); }, [&](Rig& r) { r.send(sh(Button::Seq)); }, [&](Rig& r) { r.send(scenes()); },
    [&](Rig& r) { r.send(tap(Button::Mute)); }, [&](Rig& r) { r.send(tap(Button::SampleRecord)); }, [&](Rig& r) { r.send(tap(Button::SampleSelect)); }, [&](Rig& r) { r.send(tap(Button::B3)); }, [&](Rig& r) { r.send(sh(Button::B3)); }, [&](Rig& r) { r.send(sh(Button::EncoderPush)); }, [&](Rig& r) { r.send(sh(Button::TapTempo)); },
    [&](Rig& r) { r.send(sh(Button::EncoderPush)); r.send(tap(Button::EncoderPush)); }};  // the last is HELP
  for (size_t i = 0; i < places.size(); ++i) {
    Rig r; r.app.start(); places[i](r);
    r.send(down(Button::Shift)); r.send(down(Button::Stop), 10);
    for (int k = 0; k < 30 && !r.app.quit_requested(); ++k) { r.t += 50; r.app.tick(r.t); }
    CHECK(r.app.quit_requested());  // held, SHIFT + STOP leaves from anywhere, HELP and lists too
    Rig q; q.app.start(); places[i](q);
    q.send(sh(Button::Stop)); for (int k = 0; k < 30; ++k) { q.t += 50; q.app.tick(q.t); }
    CHECK(!q.app.quit_requested());  // a tap of it doesn't
    if (i + 1 == places.size()) continue;
    Rig s; s.app.start(); places[i](s); s.t += 5000; s.app.tick(s.t);
    s.send(tap(Button::Stop)); CHECK(s.app.overlay() == "ALL SOUND OFF");
    s.t += 5000; s.app.tick(s.t); s.send(tap(Button::TapTempo)); CHECK(!s.app.overlay().empty());
  }
  {  // SHIFT + B2 leaves mapping on, so one hand can do it; B2 ends it, and so does leaving the screen
    Rig r; r.app.start(); r.send(tap(Button::KnobFx)); r.send(sh(Button::B2));
    auto mapped = [&] { int n = 0; for (const auto& m : r.e.track(0).mods) for (const auto& tg : m.targets) n += tg.pos >= 0; return n; };
    CHECK(r.app.overlay().find("MAP STAYS ON") == 0);
    for (int v : {40, 60, 90}) r.send({0xB0, 16, static_cast<uint8_t>(v)});
    CHECK(mapped() == 1);
    r.send(tap(Button::B2)); CHECK(r.app.overlay() == "MAP OFF");
    for (int v : {90, 60, 30}) r.send({0xB0, 17, static_cast<uint8_t>(v)});
    CHECK(mapped() == 1);
    r.send(sh(Button::B2)); r.send(tap(Button::Sample)); r.send(tap(Button::KnobFx)); for (int v : {90, 60, 30}) r.send({0xB0, 18, static_cast<uint8_t>(v)});
    CHECK(mapped() == 1);
  }
  {  // BROWSE keeps its list when the track changes, and its own button closes it
    Rig r; r.app.start(); r.send(tap(Button::SampleSelect));
    r.send(tap(Button::PadBank)); CHECK(r.app.view() == View::Browser); CHECK(!r.app.model().items.empty());
    r.send(tap(Button::SampleSelect)); CHECK(r.app.view() == View::Sound); CHECK(r.app.model().vis != screen::Model::Vis::List);
  }
  {  // the button that opened a page of settings closes it
    Rig r; r.app.start(); r.send(sh(Button::TapTempo)); CHECK(r.app.model().view == "METRONOME"); r.send(sh(Button::TapTempo)); CHECK(r.app.model().view == "SOUND");
  }
  {  // 16 LEVELS moves a loop, and puts it back
    for (const char* id : {"looper", "stream"}) {
      Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, id); }
      auto* s = r.e.track(0).source();
      const int sp = params::param_index(s->spec(), "SPEED"), lv = params::param_index(s->spec(), "LEVEL");
      r.send(tap(Button::Levels16));
      r.send(pad(1)); CHECK(std::fabs(s->value(sp) - 0.5f) < 0.01f);
      r.send(pad(8)); CHECK(std::fabs(s->value(sp) - 1.0f) < 0.01f);
      r.send(pad(15)); CHECK(std::fabs(s->value(sp) - 2.0f) < 0.02f);
      r.send(sh(Button::Levels16)); r.send(pad(8)); CHECK(std::fabs(s->value(lv) + 6.02f) < 0.1f);
      r.send(tap(Button::Levels16));
      CHECK(std::fabs(s->value(sp) - 1.0f) < 0.01f); CHECK(std::fabs(s->value(lv)) < 0.01f);
    }
  }
  {  // leaving keeps what I was doing, and the time before that; looking around keeps nothing
    namespace fs = std::filesystem;
    const fs::path dir = files::projects_dir();
    fs::remove_all(dir / "LAST-SESSION"); fs::remove_all(dir / "LAST-SESSION-2");
    { Rig r; r.app.start(); r.send(tap(Button::Seq)); r.app.shutdown(); }
    CHECK(!fs::exists(dir / "LAST-SESSION"));
    { Rig r; r.app.start(); r.send(pad(1)); { auto g = r.e.lock(); r.e.set_bpm(99); } r.app.shutdown(); }
    CHECK(fs::exists(dir / "LAST-SESSION")); CHECK(!fs::exists(dir / "LAST-SESSION-2"));
    { Rig r; r.app.start(); r.send(pad(1)); { auto g = r.e.lock(); r.e.set_bpm(140); } r.app.shutdown(); }
    CHECK(fs::exists(dir / "LAST-SESSION-2"));
    engine::Engine e; std::string err;
    CHECK(files::load_project(e, "LAST-SESSION", &err)); CHECK(std::fabs(e.bpm() - 140) < 0.1f);
    CHECK(files::load_project(e, "LAST-SESSION-2", &err)); CHECK(std::fabs(e.bpm() - 99) < 0.1f);
    fs::remove_all(dir / "LAST-SESSION"); fs::remove_all(dir / "LAST-SESSION-2");
  }
  {  // the example files, as the browser plays them: each loads, and the synths sound
    int n = 0;
    for (const auto& f : std::filesystem::directory_iterator("modules")) {
      std::ifstream in(f.path()); std::stringstream text; text << in.rdbuf();
      Rig r; r.app.start();
      const std::string name = f.path().filename().string(), said = r.app.try_module(name, text.str());
      CHECK(said.empty()); if (!said.empty()) std::printf("%s: %s\n", name.c_str(), said.c_str());
      ++n;
      if (!name.ends_with(".syn") || text.str().find("\nfrom ") != std::string::npos || text.str().rfind("from ", 0) == 0) continue;
      auto* s = r.e.track(0).source();
      CHECK(s->id() == name);
      if (s->id() == name) { s->note_on(12, 1); CHECK(rms_of(*s, 100, dsp::Ctx{}) > 0.003f); }
    }
    CHECK(n >= 7);
    int shown = 0;  // and every whole file printed in the docs, so nobody copies one that doesn't work
    for (const char* doc : {"../docs/13-modules.md", "../docs/14-tutorial-synth.md", "../docs/15-tutorial-effect.md"}) {
      std::ifstream in(doc);
      std::string row, kind, text;
      while (std::getline(in, row)) {
        if (kind.empty() && (row == "```syn" || row == "```efx")) { kind = row.substr(3); text.clear(); continue; }
        if (kind.empty()) continue;
        if (row != "```") { text += row + "\n"; continue; }
        Rig r; r.app.start();
        const std::string said = r.app.try_module("doc." + kind, text);
        CHECK(said.empty()); if (!said.empty()) std::printf("%s: %s\n%s", doc, said.c_str(), text.c_str());
        kind.clear(); ++shown;
      }
    }
    CHECK(shown >= 14);
    Rig r; r.app.start();
    CHECK(r.app.try_module("bad.syn", "out = saw(nope)\n").rfind("1", 0) == 0);
  }
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

// Synths and effects from files: what they can say, what they sound like, and every mistake
// answered with the line it's on.
void test_modules() {
  using magpie::modules::Library;
  auto& lib = Library::get();
  std::string err;
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto wrong = [&](const char* file, const char* text, int line, const char* says) {
    const auto& e = lib.add(file, text);
    const bool ok = !e.module && !e.preset && e.problem.line == line && e.problem.text.find(says) != std::string::npos;
    if (!ok) std::printf("  %s: line %d: %s (wanted %d: %s)\n", file, e.problem.line, e.problem.text.c_str(), line, says);
    CHECK(ok);
  };
  wrong("bad.syn", "out = sawtooth(note)", 1, "DID YOU MEAN SAW?");
  wrong("bad.syn", "# hello\n\nout = sine(note", 3, "HAS NO )");
  wrong("bad.syn", "wave = sine(note)", 0, "OUT =");
  wrong("bad.syn", "out = sine(nite)", 1, "DID YOU MEAN NOTE?");
  wrong("bad.syn", "knob TONE 0 100\nout = sine(note)", 1, "KNOB TONE 0 TO 100");
  wrong("bad.syn", "knob TONE 100 to 0\nout = sine(note)", 1, "BIGGER");
  wrong("bad.syn", "knob TONE 0 to 100\nknob TONE 0 to 5\nout = sine(note)", 2, "TWO KNOBS");
  wrong("bad.syn", "out = 2note", 1, "PUT A *");
  wrong("bad.syn", "out = lowpass(sine(note))", 1, "LOWPASS(SOUND, HZ, RESONANCE)");
  wrong("bad.syn", "out = sine(note) sine(note)", 1, "DIDN'T EXPECT");
  wrong("bad.syn", "out = in", 1, "A SYNTH HAS NO INPUT");
  wrong("bad.syn", "note = 5\nout = 1", 1, "GIVEN TO YOU");
  wrong("bad.syn", "voises 4\nout = sine(note)", 1, "DID YOU MEAN VOICES?");
  wrong("bad.syn", "out = 1 +", 1, "STOPS TOO SOON");
  wrong("bad.efx", "out = in * note", 1, "AN EFFECT HAS NO NOTES");
  wrong("bad.efx", "out = in * envelope(1,2,3,4)", 1, "ENVELOPE IS FOR SYNTHS");
  wrong("bad.efx", "left = in", 0, "NO RIGHT");
  wrong("averylongname1.syn", "out = sine(note)", 0, "TOO LONG");
  wrong("bad.syn", "from PIANO\nset X 1", 1, "NO ENGINE");
  wrong("bad.syn", "from LATTICE\nset WOBBLE 1", 2, "HAS NO WOBBLE");
  {  // nothing a file can say breaks the audio: rubbish, and extremes
    const char* pieces[] = {"note", "hit", "sine(", "saw(", ")", "+", "*", "/", "1e9", "0", "x", "(", ",", "delay(x,", "lowpass(", "=", "out", "\n", "-", "^", "if(", "press", "noise()", "envelope(0,0,0,0)", "glitch(x,99)", " ", "#", "knob A 0 to 1\n", "99999999999"};
    dsp::Rng rng(5);
    for (int k = 0; k < 4000; ++k) {
      std::string t = "out = ";
      for (int n = 0; n < 1 + static_cast<int>(rng.next() % 14); ++n) t += pieces[rng.next() % std::size(pieces)];
      magpie::modules::Problem p;
      auto m = magpie::modules::compile("fuzz.syn", t, &p);
      CHECK(m || !p.text.empty());
    }
    for (const char* t : {"out = 1 / 0", "x = x * 3 + 1\nout = x", "out = 1e30 * 1e30 * sine(note)", "out = delay(noise(), -5, 500)", "out = lowpass(noise(), 0/0 - 1e30, 9999)", "out = sine(1e38) ^ 99", "out = pick(1e30, 1, 2, 3) * hold(noise(), -9)", "out = fold(1e20 * noise()) + crush(noise(), -99)", "out = smooth(1e30*1e30, 0) + envelope(-1,-1,-1,-1)"}) {
      const auto& e = lib.add("wild.syn", t);
      CHECK(e.module);
      auto d = dsp::make_device("wild.syn");
      bool fine = d != nullptr;
      if (d) d->note_on(0, 1);
      for (int k = 0; d && k < 400; ++k) { l.assign(l.size(), 0); r = l; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) fine &= std::isfinite(x) && std::fabs(x) <= 12; }
      if (!fine) std::printf("  %s\n", t);
      CHECK(fine);
    }
  }
  auto tone = [&](dsp::Device& d, int blocks) {  // zero crossings a second, and loudness
    int cross = 0; float prev = 0; double sum = 0;
    for (int k = 0; k < blocks; ++k) { l.assign(l.size(), 0); r = l; dsp::Ctx c; d.process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) { cross += prev <= 0 && x > 0; prev = x; sum += x * x; } }
    return std::pair{static_cast<double>(cross) * 44100 / (blocks * dsp::kBlock), std::sqrt(sum / (blocks * dsp::kBlock))};
  };
  {  // a synth: in tune, shaped, answering its knobs, and quiet when it's over
    const auto& e = lib.add("First.syn", "name MY FIRST\nabout a soft lead\nvoices 4\nknob TONE 200 to 8000 start 1000 hz\nchoice SHAPE saw, square\nwave = pick(shape, saw(note), square(note))\nshape_of_note = envelope(5, 200, 70, 100)\nout = lowpass(wave, tone * (1 + press)) * shape_of_note * hit\n");
    CHECK(e.module && e.file == "first.syn" && std::string(e.module->spec.name) == "MY FIRST");
    CHECK(params::find("first.syn") && engine::Engine::can_join("first.syn"));
    auto d = dsp::make_device("first.syn");
    CHECK(d && d->count() == 12 && d->label(5) == "ENVELOPE" && d->has_eq() && d->label(0) == "TONE" && d->text(1) == "SAW" && d->label(2) == "TUNING" && d->tuning() == 0);
    d->note_on(9, 1);                                    // A
    tone(*d, 20);
    const auto a = tone(*d, 300);
    CHECK(std::fabs(a.first - 220) < 2 && a.second > 0.02);
    d->set(0, 0); const auto dull = tone(*d, 200); CHECK(dull.second < a.second);
    d->note_off(9); tone(*d, 300); CHECK(tone(*d, 50).second < 1e-5);
    CHECK(d->id() == "first.syn");
  }
  {  // feedback a sample at a time: a one-pole filter written by hand is the same as one
    lib.add("byhand.efx", "knob MIX 0 to 100 start 100\nkeep = keep + (in - keep) * 0.1\nout = keep\n");
    auto d = dsp::make_device("byhand.efx");
    CHECK(d);
    dsp::Rng rng(3); float z = 0; bool same = true;
    for (int k = 0; k < 20; ++k) { for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = rng.bi() * 0.5f; auto in = l; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); for (size_t i = 0; i < l.size(); ++i) { z += (in[i] - z) * 0.1f; same &= std::fabs(l[i] - z) < 1e-4f; } }
    CHECK(same);
  }
  {  // an effect: MIX at 0 is the sound as it was; an echo comes back when it should; left and right
    lib.add("echo1.efx", "knob TIME 0.05 to 1 start 0.1 seconds\nout = in + delay(in, time, 0)");
    auto e2 = lib.add("echo1.efx", "knob LATER 0.05 to 1 start 0.1 seconds\nout = in + delay(in, later, 0)");
    CHECK(e2.module);
    auto d = dsp::make_device("echo1.efx");
    int at = -1, n = 0;
    for (int k = 0; k < 60; ++k) { l.assign(l.size(), 0); r = l; if (k == 0) l[0] = r[0] = 1; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) { if (n > 10 && std::fabs(x) > 0.5f && at < 0) at = n; ++n; } }
    CHECK(std::abs(at - 4410) <= 2);
    d->set(1, 0);
    l.assign(l.size(), 0.3f); r = l; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); CHECK(std::fabs(l[50] - 0.3f) < 1e-5f);
    CHECK(lib.add("swap.efx", "was = left\nleft = right\nright = was").module);
    auto s = dsp::make_device("swap.efx");
    l.assign(l.size(), 0.2f); r.assign(r.size(), -0.4f); s->process(l.data(), r.data(), dsp::kBlock, c); CHECK(std::fabs(l[5] + 0.4f) < 1e-5f && std::fabs(r[5] - 0.2f) < 1e-5f);
  }
  {  // on the panel, in scenes, with projects, and as a second sound
    std::filesystem::create_directories(files::modules_dir());
    { std::ofstream f(files::modules_dir() + "/Bubbles.SYN"); f << "knob POP 0 to 100 start 30\nout = sine(note * (1 + envelope(0, 20 + pop, 0, 50))) * envelope(0, 300, 0, 100)\n"; }
    { std::ofstream f(files::modules_dir() + "/shaky.efx"); f << "\xEF\xBB\xBFknob SPEED 0.1 to 20 start 5 hz\r\nout = in * (1 + sine(speed)) / 2\r\n"; }
    { std::ofstream f(files::modules_dir() + "/oops.syn"); f << "out = sine(note)\nout = out * hitt\n"; }
    { std::ofstream f(files::modules_dir() + "/kalim.syn"); f << "from LATTICE\nname MY KALIMBA\nset MODEL PLUCK\n"; }
    Rig rg;
    rg.app.start();
    auto to = [&](const char* item) { for (int k = 0; k < 60; ++k) { const auto m = rg.app.model(); if (m.index < static_cast<int>(m.items.size()) && m.items[static_cast<size_t>(m.index)] == item) return true; rg.send({0xB0, 100, 0x01}); } return false; };
    rg.send(tap(Button::B3));
    CHECK(to("OOPS.SYN"));
    rg.send(tap(Button::EncoderPush));
    CHECK(rg.app.overlay().find("LINE 2: I DON'T KNOW HITT") == 0 && rg.app.model().vis == magpie::screen::Model::Vis::List);
    rg.send(tap(Button::B1)); rg.send(tap(Button::B3));
    CHECK(to("MY KALIMBA")); rg.send(tap(Button::EncoderPush));
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).source()->id() == "lattice" && rg.e.track(0).source()->text(0) == "PLUCK"); }
    rg.send(tap(Button::B3)); CHECK(to("BUBBLES")); rg.send(tap(Button::EncoderPush));
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).source()->id() == "bubbles.syn" && engine::Engine::sequenced(rg.e.track(0).source())); }
    CHECK(rg.app.model().device == "BUBBLES" && rg.app.model().rows[0][0].label == "POP");
    rg.send(pad(5));
    { auto g = rg.e.lock();
      two_left(rg.e, 0); CHECK(rg.e.add(0, "shaky.efx") && !rg.e.add(0, "shaky.efx"));
      rg.e.store_scene(1); rg.e.replace(0, 0, "swarm"); CHECK(rg.e.set_second(0, "bubbles.syn"));
      rg.e.cue_scene(0); CHECK(rg.e.track(0).source()->id() == "bubbles.syn" && rg.e.made_late == 0);
      rg.e.track(0).source()->set(0, 0.9f); }
      CHECK(files::save_project(rg.e, "files", &err));
    CHECK(std::filesystem::exists(files::projects_dir() + "/files/modules/bubbles.syn"));
    std::filesystem::remove(files::modules_dir() + "/Bubbles.SYN");
    lib.scan(files::modules_dir());
    HeapEngine hb; auto& b = *hb; auto g = b.lock();
    err.clear();
    CHECK(files::load_project(b, "files", &err) && err.empty() && b.track(0).source()->id() == "bubbles.syn" && std::fabs(b.track(0).source()->get(0) - 0.9f) < 1e-3f);
    b.cue_scene(1); CHECK(b.track(0).second() && b.track(0).second()->id() == "bubbles.syn");
    // a project that uses one nobody has
    { std::ifstream f(files::projects_dir() + "/files/project.txt"); std::stringstream t; t << f.rdbuf(); std::string x = t.str(); for (size_t i; (i = x.find("bubbles.syn")) != std::string::npos;) x.replace(i, 11, "nowhere.syn"); std::filesystem::create_directories(files::projects_dir() + "/lost"); std::ofstream o(files::projects_dir() + "/lost/project.txt"); o << x; }
    HeapEngine hc; auto& c2 = *hc; auto g2 = c2.lock();
    CHECK(files::load_project(c2, "lost", &err) && err.find("nowhere.syn") != std::string::npos && c2.track(0).source()->id() == "empty");
    c2.cue_scene(1); CHECK(c2.track(0).source()->id() == "swarm" || c2.track(0).source()->id() == "empty");
    std::filesystem::remove_all(files::modules_dir());
    lib.scan(files::modules_dir());
  }
  {  // how fast they are beside a built-in one, so DSP costs mean the same thing
    lib.add("speed.syn", "voices 8\na = sine(note + sine(note * 2) * 200)\nout = lowpass(a + saw(note * 1.01), 1200 + 800 * sine(3), 30) * envelope(5, 500, 60, 300)");
    auto time = [&](const char* id) { auto d = dsp::make_device(id); for (int n = 0; n < 8; ++n) d->note_on(n, 1); dsp::Ctx c; const auto t0 = std::chrono::steady_clock::now(); for (int k = 0; k < 300; ++k) { l.assign(l.size(), 0); r = l; d->process(l.data(), r.data(), dsp::kBlock, c); } return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };
    const double a = time("lattice"), b = time("speed.syn");
    std::printf("modules: speed.syn takes %.2fx LATTICE's time, and says %d%% to its 5%%\n", b / a, params::find("speed.syn")->cost);
  }
}

void test_default_project() {
  engine::Engine e;
  auto g = e.lock();
  CHECK(e.track(0).source()->id() == "strike" && e.track(0).pattern.rows[0][0].on);  // a sound and a beat on track 1
  for (int t = 1; t < 4; ++t) CHECK(e.track(t).source()->id() == "empty" && !engine::Engine::sequenced(e.track(t).source()));
  CHECK(e.replace(1, 0, "lattice") && engine::Engine::sequenced(e.track(1).source()));  // adding a sound
  CHECK(e.replace(1, 0, "empty"));                                                     // and taking it away
  g.unlock();
  Rig r;  // SOUND on an empty track: any pad opens the engine list, and B3 loads one
  { auto gg = r.e.lock(); r.e.replace(1, 0, "empty"); }
  r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)}));
  CHECK(r.app.model().visual_big == "+ ADD A SOUND");
  r.send(pad(7));
  CHECK(r.app.model().vis == magpie::screen::Model::Vis::List);
  r.send(tap(Button::B3));
  { auto gg = r.e.lock(); CHECK(r.e.track(1).source()->id() != "empty"); }
}

}  // namespace

// Reported by people using it: clicks at a low load, pads that stick or don't play, naming, one part of a song,
// getting to a scene, PERFORM on effects that are off, and a list whose last line was hidden.
void test_reported() {
  const Classic four;
  using V = screen::Model::Vis;
  const auto turn = [](Rig& r, int by) { for (int k = 0; k < std::abs(by); ++k) r.send({0xB0, 100, static_cast<uint8_t>(by > 0 ? 1 : 127)}, 60); };
  const auto on = [](int p, int vel) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(vel)}; };
  const auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  const auto lean = [](int p, int v) { return std::vector<uint8_t>{0xA9, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(v)}; };
  const auto peak_of = [](engine::Engine& e, double s) { float pk = 0; std::array<float, dsp::kBlock> l{}, rr{}; for (int k = 0; k < static_cast<int>(s * 44100 / dsp::kBlock); ++k) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) pk = std::max(pk, std::fabs(x)); } return pk; };
  const auto run = [&](engine::Engine& e, double secs) { peak_of(e, secs); };
  std::filesystem::remove_all(files::projects_dir()); std::filesystem::remove_all(files::presets_dir());
  {  // the screen holds the lock: a short hold is waited for, and a long one fades out and in instead of cutting
    engine::Engine e; four_sounds(e);
    { auto g = e.lock(); e.replace(0, 0, "lattice"); e.note_on(0, 0, 1); }
    std::vector<float> out; std::array<float, dsp::kBlock> l{}, rr{};
    auto go = [&](int n) { for (int k = 0; k < n; ++k) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); out.insert(out.end(), l.begin(), l.end()); } };
    go(200);
    auto hold = [&](int us) { std::atomic<bool> has{false}; std::thread th([&] { auto g = e.lock(); has = true; std::this_thread::sleep_for(std::chrono::microseconds(us)); }); while (!has) std::this_thread::yield(); go(1); th.join(); };
    hold(1500); CHECK(e.late() == 0);
    hold(25000); CHECK(e.late() == 1);
    go(20);
    float jump = 0, usual = 0; for (size_t i = 1; i < out.size(); ++i) { const float d = std::fabs(out[i] - out[i - 1]); (i < 200u * dsp::kBlock ? usual : jump) = std::max(i < 200u * dsp::kBlock ? usual : jump, d); }
    CHECK(jump < usual * 1.5f + 0.02f);
  }
  {  // a held note keeps its voice while there are others, and every one of them ends
    for (const char* id : {"lattice", "wavetable", "swarm", "sampler"}) {
      engine::Engine e; auto g = e.lock(); e.replace(0, 0, id); auto* s = e.track(0).source(); if (const int k = params::param_index(s->spec(), "RELEASE"); k >= 0) s->set(k, 0); if (const int k = params::param_index(s->spec(), "VOICES"); k >= 0) s->set(k, 1);
      const int base = std::string_view(id) == "sampler" ? 60 : 0;
      e.note_on(0, base, 1); g.unlock();
      for (int k = 1; k < 24; ++k) { { auto g2 = e.lock(); e.note_on(0, base + 1 + k % 5, 0.8f); } peak_of(e, 0.02); { auto g2 = e.lock(); e.note_off(0, base + 1 + k % 5); } peak_of(e, 0.25); }
      g.lock(); s->pressure(base, 0.7f); g.unlock(); peak_of(e, 0.5); g.lock(); float press = -1; if (std::string_view(id) != "sampler") { (void)s->touch_live(&press); CHECK(press > 0.6f); }
      e.note_off(0, base); g.unlock(); peak_of(e, 6);
      CHECK(peak_of(e, 0.2) < 1e-3f);
    }
  }
  for (const bool arp_first : {false, true}) {  // the arp comes or goes under a held pad, as a scene can make it: nothing's left sounding
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto* s = r.e.track(0).source(); s->set(params::param_index(s->spec(), "RELEASE"), 0); r.e.track(0).arp.on = arp_first; }
    r.send(on(3, 100), 50); peak_of(r.e, 0.2);
    { auto g = r.e.lock(); r.e.track(0).arp.on = !arp_first; }
    r.send(off(3), 100);
    { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.busy()); }
    peak_of(r.e, 4); CHECK(peak_of(r.e, 0.3) < 1e-3f);
  }
  {  // a soft hit just after a turn: with a finger behind it, it plays. Shaken, it doesn't
    Rig r; r.app.guard(true); r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    r.send({0xB0, 16, 60}, 1000); r.send({0xB0, 16, 62}, 20);
    r.send(on(2, 20), 30); r.send(off(2), 20); CHECK(peak_of(r.e, 0.1) < 1e-4f);
    r.send(on(2, 20), 40); r.send(lean(2, 40), 15); CHECK(peak_of(r.e, 0.2) > 0.01f); r.send(off(2), 100);
    r.send({0xB0, 16, 64}, 20); r.send(on(5, 40), 450); peak_of(r.e, 3); r.send(off(5), 100);
    r.send(on(4, 90), 500); r.send(on(4, 90), 500);  // its release never came
    r.send(off(4), 200); { auto g = r.e.lock(); auto* s = r.e.track(0).source(); CHECK(s->touch_live(nullptr) < 0); }
  }
  {  // a track that's muted says so
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.track(0).mix.mute = true; } r.send(on(1, 100)); CHECK(r.app.overlay().find("TRACK 1 IS MUTED") == 0); r.send(off(1), 50);
  }
  {  // PERFORM: an effect that's off comes in while it's held, wherever the pad comes up, and then it's gone
    Rig r; r.app.start();
    { auto g = r.e.lock(); for (int t = 0; t < 4; ++t) for (size_t p = 1; p < r.e.track(t).lane.size(); ++p) r.e.track(t).bypass[p] = true; }
    peak_of(r.e, 0.05);
    r.send(tap(Button::PadFx)); r.send(tap(Button::Sample)); r.send(tap(Button::PadFx));
    auto m = r.app.model(); CHECK(m.flags.size() == 12 && m.flags[3] == 1);
    { auto g = r.e.lock(); CHECK(r.e.macro_works(3) == 1); }
    const auto play = [&](bool held) { engine::Engine& e = r.e; if (held) r.send(on(4, 120), 50); { auto g = e.lock(); e.note_on(0, 0, 1); } std::vector<float> out; std::array<float, dsp::kBlock> l{}, rr{}; for (int k = 0; k < 60; ++k) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); out.insert(out.end(), l.begin(), l.end()); } if (held) { r.send(tap(Button::Sample), 50); r.send(off(4), 50); r.send(tap(Button::PadFx), 50); } peak_of(e, 9); return out; };
    const auto a = play(false), b = play(true), c = play(false);
    float with = 0, after = 0; for (size_t i = 0; i < a.size(); ++i) { with += std::fabs(a[i] - b[i]); after += std::fabs(a[i] - c[i]); }
    CHECK(with > 20 && after < with * 0.2f);
    { auto g = r.e.lock(); CHECK(r.e.macros()[3].value == 0); for (const auto& x : r.e.track(0).lent) CHECK(!x.d); CHECK(r.e.track(0).bypass[3]); }
    { auto g = r.e.lock(); r.e.track(0).lane.erase(r.e.track(0).lane.begin() + 1); r.e.track(0).bypass.erase(r.e.track(0).bypass.begin() + 1); CHECK(r.e.macro_works(0) == 1); }  // gone from the chain: the set's own comes in instead
    r.send(tap(Button::PadFx)); r.send(tap(Button::PadFx)); m = r.app.model(); if (m.view == "PERFORM") CHECK(r.app.pad_lights()[0].tier == 1 && r.app.pad_lights()[3].tier == 1);
  }
  {  // PAD BANK from the steps to an empty track: its sound comes first. To one with a sound: its steps
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); }
    r.send(tap(Button::Seq)); r.send(tap(Button::PadBank)); CHECK(r.app.track() == 1 && r.app.view() == View::Sound);
    r.send(tap(Button::Seq)); r.send(tap(Button::PadBank)); CHECK(r.app.track() == 2 && r.app.view() == View::Step);
  }
  for (const Button from : {Button::Seq, Button::KnobFx, Button::PadFx, Button::Mute, Button::SampleRecord}) for (const bool with_pad : {false, true}) {  // from every screen, both ways of picking a track
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); }
    const auto bank = with_pad ? join({down(Button::PadBank), pad(2), up(Button::PadBank)}) : tap(Button::PadBank);
    r.send(tap(from)); const View was = r.app.view(); r.send(bank);
    CHECK(r.app.track() == 1 && r.app.view() == (from == Button::SampleRecord ? View::Record : View::Sound));
    r.send(tap(Button::Sample)); { auto g = r.e.lock(); r.e.replace(1, 0, "lattice"); } r.send(join({down(Button::PadBank), pad(1), up(Button::PadBank)}));
    r.send(tap(from)); r.send(bank); CHECK(r.app.track() == 1 && r.app.view() == was);  // one with a sound: I stay where I was
  }
  {  // an engine picked from the effects, or from the steps: its sound
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    r.send(tap(Button::KnobFx)); turn(r, -8); CHECK(r.app.pos() == 0); r.send(tap(Button::EncoderPush)); CHECK(r.app.model().vis == V::List);
    for (int k = 0; k < 60 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != "SWARM"; ++k) turn(r, 1);
    r.send(tap(Button::EncoderPush)); CHECK(r.app.view() == View::Sound); { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "swarm"); }
    { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); r.e.replace(1, 0, "empty"); } r.send(tap(Button::PadBank)); r.send(tap(Button::Seq)); r.send(tap(Button::B3)); CHECK(r.app.model().vis == V::List);
    for (int k = 0; k < 60 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != "LATTICE"; ++k) turn(r, 1);
    r.send(tap(Button::EncoderPush)); CHECK(r.app.view() == View::Sound && r.app.track() == 1);
  }
  {  // a sample picked from the steps: then it's the sound I'm on
    std::filesystem::create_directories(files::samples_dir()); std::string err; std::vector<float> w(8000); for (size_t i = 0; i < w.size(); ++i) w[i] = std::sin(static_cast<float>(i) * 0.05f); files::save_wav(files::samples_dir() + "/AAA.wav", w, w, &err);
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "sampler"); }
    for (const Button from : {Button::Seq, Button::KnobFx, Button::Mute, Button::PadFx}) { r.send(tap(Button::Sample)); r.send(tap(from)); r.send(tap(Button::SampleSelect)); CHECK(r.app.model().vis == V::List); r.send(tap(Button::EncoderPush)); CHECK(r.app.view() == View::Sound && r.app.model().vis != V::List); }
  }
  {  // SEQ held: a pad or the ENCODER goes to a scene from anywhere, and a tap is still STEPS
    Rig r; r.app.guard(true); r.app.start();
    { auto g = r.e.lock(); r.e.store_scene(1); r.e.store_scene(4); r.e.recall_scene(0); }
    r.send(down(Button::Mute), 500); r.send(up(Button::Mute), 80); r.send(down(Button::Seq), 1000); r.app.tick(r.t += 300);
    auto m = r.app.model(); CHECK(m.view == "GO TO A SCENE" && m.vis == V::Scenes && r.app.pad_lights()[1].tier == 1 && r.app.pad_lights()[2].tier == 0);
    r.send(on(5, 100), 50); { auto g = r.e.lock(); CHECK(r.e.playing_scene() == 4); } r.send(off(5), 80);
    turn(r, 1); { auto g = r.e.lock(); CHECK(r.e.playing_scene() == 0); } turn(r, -1); { auto g = r.e.lock(); CHECK(r.e.playing_scene() == 4); }
    r.send(on(3, 100), 300); { auto g = r.e.lock(); CHECK(!r.e.scene_stored(2) && r.e.playing_scene() == 4); } r.send(off(3), 80);  // empty: nothing's kept by accident
    r.send(up(Button::Seq), 100); CHECK(r.app.view() == View::Mix && r.app.model().view == "MIX");
    r.send(down(Button::Seq), 500); r.send(up(Button::Seq), 80); CHECK(r.app.view() == View::Step);
  }
  {  // SEQ + SAMPLE and SEQ + KNOB FX: the steps, with that under the knobs, from anywhere
    Rig r; r.app.guard(true); r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); for (size_t p = 1; p < r.e.track(0).lane.size(); ++p) r.e.track(0).bypass[p] = p != 1 && p != 4; }
    const auto with = [&](Button b) { r.send(down(Button::Seq), 1500); r.send(down(b), 120); r.app.tick(r.t += 400); const auto held = r.app.model(); CHECK(held.view == "ALL STEPS"); r.send(up(b), 80); r.send(up(Button::Seq), 80); };
    with(Button::KnobFx); auto m = r.app.model(); CHECK(m.view == "ALL STEPS" && m.device == "GRAINS" && m.b[1] == "GRAINS" && m.b_on == 1);
    with(Button::KnobFx); CHECK(r.app.model().device == "ECHO"); with(Button::KnobFx); CHECK(r.app.model().device == "GRAINS");
    with(Button::Sample); CHECK(r.app.model().device == "LATTICE" && r.app.view() == View::Step);
    r.send(down(Button::Mute), 1500); r.send(up(Button::Mute), 80); CHECK(r.app.view() == View::Mix); with(Button::Sample); CHECK(r.app.view() == View::Step);
    r.send(down(Button::Sample), 1500); r.send(up(Button::Sample), 80); CHECK(r.app.view() == View::Sound); r.send(down(Button::KnobFx), 500); r.send(up(Button::KnobFx), 80); CHECK(r.app.view() == View::Effects);  // on their own they do what they did
  }
  {  // the song: parts to see and change, one going round, from any of them, and how long is left
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.set_bpm(120); r.e.store_scene(0); r.e.store_scene(1); r.e.store_scene(2); }
    r.send(scenes()); r.send(tap(Button::B1)); auto m = r.app.model(); CHECK(m.view == "SONG" && m.vis == V::Song && m.b[2] == "ADD");
    r.send({0xB0, 16, 0}); r.send({0xB0, 16, 30});  // K1: two bars or so
    for (int p : {1, 2, 3}) r.send(pad(p));
    { auto g = r.e.lock(); CHECK(r.e.song.size() == 3); for (auto& x : r.e.song) x.bars = 2; CHECK(std::fabs(r.e.song_seconds(false) - 12) < 0.01f); }
    turn(r, -2); m = r.app.model(); CHECK(m.index == 1 && m.b[2] == "REMOVE");
    r.send(tap(Button::B2));  // LOOP PART, stopped: PLAY goes round part 2
    r.send(tap(Button::Play)); { auto g = r.e.lock(); CHECK(r.e.playing() && r.e.song_pos() == 1 && r.e.playing_scene() == 1); }
    run(r.e, 9); { auto g = r.e.lock(); CHECK(r.e.playing() && r.e.song_pos() == 1); }
    CHECK(r.app.model().visual_big.find("GOES ROUND") != std::string::npos);
    turn(r, 1); r.send(tap(Button::EncoderPush)); run(r.e, 2.2); { auto g = r.e.lock(); CHECK(r.e.song_pos() == 2); }  // another part, from the next bar
    r.send(tap(Button::B2)); { auto g = r.e.lock(); CHECK(!r.e.song_loop); }  // on it goes, to the end
    { auto g = r.e.lock(); const float left = r.e.song_seconds(true); CHECK(left > 0 && left <= 4.01f); }
    r.send(tap(Button::Sample)); CHECK(r.app.model().right.rfind("−0:0", 0) == 0);
    run(r.e, 5); { auto g = r.e.lock(); CHECK(!r.e.playing()); }
    r.send(tap(Button::Play)); { auto g = r.e.lock(); CHECK(r.e.song_pos() == 0 && r.e.song_on); }
    r.send(scenes()); r.send(pad(3)); { auto g = r.e.lock(); CHECK(!r.e.song_on); } CHECK(r.app.overlay().find("THE SONG WAITS") != std::string::npos);  // a scene I ask for wins
    run(r.e, 14); { auto g = r.e.lock(); CHECK(r.e.playing() && r.e.playing_scene() == 2 && r.e.song.size() == 3); }
    r.send(tap(Button::Stop)); r.send(tap(Button::B1)); { auto g = r.e.lock(); CHECK(r.e.song_on); }
    turn(r, -3); r.send(tap(Button::B3)); { auto g = r.e.lock(); CHECK(r.e.song.size() == 2 && r.e.song[0].scene == 1); }
    r.send(tap(Button::EncoderPush)); { auto g = r.e.lock(); CHECK(r.e.playing() && r.e.song_pos() == 0); } r.send(tap(Button::Stop));
    r.send(join({down(Button::Erase), tap(Button::B3), up(Button::Erase)})); { auto g = r.e.lock(); CHECK(r.e.song.empty() && !r.e.song_on); }
    r.send(tap(Button::B1)); CHECK(r.app.model().view == "SCENES"); turn(r, 3); m = r.app.model(); CHECK(m.acts_wide.find("PUSH OR PAD") == 0);
  }
  {  // STEPS: three tabs that say what the knobs change, and the pads follow what's playing until I'm busy
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.set_bpm(120); r.e.track(0).pattern = engine::Pattern{}; r.e.track(0).pattern.length = 32; r.e.track(0).bypass[4] = false; }
    r.send(tap(Button::Seq)); auto m = r.app.model(); CHECK(m.view == "ALL STEPS" && m.device == "LATTICE" && m.b[0] == "NOTE" && m.b[1] == "SOUND" && m.b[2] == "VALUES" && m.b_on == 1);
    r.send(tap(Button::B1)); m = r.app.model(); CHECK(m.view == "STEP 1" && m.b_on == 0 && m.page == "1/3" && m.rows[0][0].label == "NOTE"); r.send(tap(Button::B1)); CHECK(r.app.model().page == "2/3");
    r.send(tap(Button::B3)); CHECK(r.app.model().b_on == 2); r.send(tap(Button::B2)); CHECK(r.app.model().b_on == 1);
    std::string seen; for (int k = 0; k < 12; ++k) { r.send(tap(Button::B2)); seen += r.app.model().device + " "; } CHECK(seen.find("ECHO") != std::string::npos && seen.find("DRIVE") == std::string::npos && seen.rfind("LATTICE") > seen.find("ECHO"));
    const auto play = [&](double s) { for (int k = 0; k < static_cast<int>(s * 20); ++k) { peak_of(r.e, 0.05); r.app.tick(r.t += 50); } };
    r.send(tap(Button::Play)); play(2.3); m = r.app.model(); CHECK(m.right == "17-32");  // two seconds a page at 120
    play(2.0); CHECK(r.app.model().right == "1-16");
    r.send(tap(Button::Plus)); CHECK(r.app.model().right == "17-32 STAY"); play(2.0); CHECK(r.app.model().right == "17-32 STAY");  // I went there: it waits
    r.send(pad(3)); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][18].on); }
    play(3.9); m = r.app.model(); CHECK(m.right.find("STAY") != std::string::npos); play(4.3); CHECK(r.app.model().right.find("STAY") == std::string::npos);
    std::string was = r.app.model().right; for (int k = 0; k < 90 && r.app.model().right == was; ++k) play(0.05);  // the page has just turned
    const int before = was[1] == '7' ? 16 : 0; r.send(pad(9), 40); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][static_cast<size_t>(before + 8)].on); }  // aimed at the one before
    r.send(join({down(Button::Shift), tap(Button::TapTempo), up(Button::Shift)})); for (int k = 0; k < 12; ++k) { m = r.app.model(); if (m.items[static_cast<size_t>(m.index)] == "STEPS FOLLOW") break; turn(r, 1); }
    CHECK(m.items[static_cast<size_t>(m.index)] == "STEPS FOLLOW" && m.notes[static_cast<size_t>(m.index)] == "AFTER 4 S");
    r.send(tap(Button::B2)); r.send(tap(Button::B2)); CHECK(r.app.model().notes[static_cast<size_t>(m.index)] == "ALWAYS"); r.send(tap(Button::B1));  // ALWAYS: a touch doesn't hold it
    r.send(pad(1)); int pages = 0; was = r.app.model().right; for (int k = 0; k < 90; ++k) { play(0.05); const auto at = r.app.model().right; CHECK(at.find("STAY") == std::string::npos); pages += at != was; was = at; } CHECK(pages >= 2);
    r.send(join({down(Button::Shift), tap(Button::TapTempo), up(Button::Shift)})); turn(r, static_cast<int>(m.index)); r.send(tap(Button::B2)); CHECK(r.app.model().notes[static_cast<size_t>(m.index)] == "OFF"); r.send(tap(Button::B1));
    was = r.app.model().right; play(9); CHECK(r.app.model().right == was);
    { Rig again; again.app.start(); again.send(join({down(Button::Shift), tap(Button::TapTempo), up(Button::Shift)})); CHECK(again.app.model().notes[static_cast<size_t>(m.index)] == "OFF"); }  // and it's kept
    r.send(join({down(Button::Shift), tap(Button::TapTempo), up(Button::Shift)})); turn(r, static_cast<int>(m.index)); for (int k = 0; k < 3; ++k) r.send(tap(Button::B3)); r.send(tap(Button::B1));
  }
  {  // GEN has tabs too; SCENES shows where the ENCODER is and what's next; SEQ held is only the scenes
    for (const char* id : {"lattice", "strike"}) {
      Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, id); } const bool drums = std::string_view(id) == "strike";
      r.send(tap(Button::Seq)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
      std::string seen; const auto at = [&] { const auto m = r.app.model(); return m.page.substr(0, 1) + "NFX"[m.b_on]; };
      seen = at(); for (const Button b : {Button::B1, Button::B1, Button::B2, Button::B2, Button::B2, Button::B1}) { r.send(tap(b)); seen += " " + at(); }
      CHECK(seen == (drums ? "1N 1N 1N 2F 3F 2F 1N" : "1N 2N 1N 3F 4F 3F 1N"));
      std::string turned; for (int k = 0; k < 4; ++k) { turn(r, 1); turned += at() + " "; } CHECK(turned == (drums ? "2F 3F 3F 3F " : "2N 3F 4F 4F "));
    }
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.store_scene(1); r.e.recall_scene(0); }
    r.send(scenes()); auto lit = [&](int cell) { auto c = std::make_unique<display::Canvas>(); auto m = r.app.model(); m.overlay.clear(); screen::render(*c, m); const int cw = (display::kWidth - 20 - 9) / 4; const int x = 10 + (cell % 4) * (cw + 3) + 1, y = 44 + (3 - cell / 4) * 21 + 1; return (c->data()[y * display::kWidth + x + 20] & 0xFF) > 0xC0; };
    CHECK(!lit(5)); { int was = -1; for (int k = 0; k < 6; ++k) { was = r.app.model().index; if (was == 5) break; turn(r, 1); } CHECK(was == 5); } CHECK(lit(5) && !lit(6) && !lit(1));
    r.send(tap(Button::Play)); r.send(pad(2)); CHECK(r.app.model().states[1] == 3);
    r.send(down(Button::Seq), 1000); r.app.tick(r.t += 300); const auto m = r.app.model(); CHECK(m.view == "GO TO A SCENE" && m.rows[0][0].label.empty()); r.send(up(Button::Seq), 500);
  }
  {  // names, on the unit: a new one, one that's taken, and changing it later
    Rig r; r.app.start();
    r.send(tap(Button::Sample)); r.send(join({down(Button::Shift), pad(16), up(Button::Shift)})); CHECK(r.app.model().vis == V::List);
    r.send(tap(Button::EncoderPush)); auto m = r.app.model(); CHECK(m.vis == V::Name && m.items[0] == "PROJECT-1");
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)})); r.send(tap(Button::B1)); CHECK(r.app.view() == View::Sound && r.app.model().view == "SOUND");  // the MENU on the way: back to a real screen
    r.send(join({down(Button::Shift), pad(16), up(Button::Shift)})); r.send(tap(Button::EncoderPush));
    turn(r, 2); r.send(tap(Button::EncoderPush)); turn(r, 1); m = r.app.model(); CHECK(m.items[0] == "BA" && m.index == 1);  // the first turn starts over
    r.send(tap(Button::EncoderPush)); turn(r, -2); r.send(tap(Button::B2)); CHECK(r.app.model().items[0] == "BA");
    r.send(tap(Button::B3)); CHECK(r.app.overlay() == "SAVED BA" && std::filesystem::exists(files::projects_dir() + "/BA/project.txt") && r.app.view() == View::Sound);
    const auto project = join({down(Button::Shift), pad(16), up(Button::Shift)});
    r.send(project); turn(r, 1); r.send(tap(Button::EncoderPush)); turn(r, 2); r.send(tap(Button::EncoderPush)); turn(r, 1); r.send(tap(Button::B3)); CHECK(r.app.overlay().find("ALREADY") != std::string::npos && r.app.model().vis == V::Name);
    r.send(tap(Button::B1)); m = r.app.model(); CHECK(m.vis == V::List && m.items[0] == "SAVE BA" && m.b[1] == "RENAME");
    r.send(tap(Button::B2)); CHECK(r.app.model().items[0] == "BA"); r.send(tap(Button::Minus)); r.send(tap(Button::Minus)); turn(r, 1); r.send(tap(Button::B3));
    CHECK(std::filesystem::exists(files::projects_dir() + "/BB/project.txt") + std::filesystem::exists(files::projects_dir() + "/CA/project.txt") == 1 && !std::filesystem::exists(files::projects_dir() + "/BA"));
    r.send(tap(Button::B1)); r.send(tap(Button::Sample));
    const auto presets = join({down(Button::Shift), tap(Button::B3), up(Button::Shift)});
    r.send(presets); r.send(tap(Button::EncoderPush)); turn(r, 3); r.send(tap(Button::B3)); CHECK(std::filesystem::exists(files::presets_dir() + "/C.preset"));
    r.send(presets); turn(r, 1); m = r.app.model(); CHECK(m.items[1] == "C" && m.b[1] == "RENAME");
    r.send(tap(Button::B2)); turn(r, 1); if (r.app.model().items[0] == "CA") r.send(tap(Button::B3)); else { r.send(tap(Button::B3)); }
    m = r.app.model(); CHECK(m.vis == V::List && m.items[1] != "C" && m.notes[1] == "YOURS" && !std::filesystem::exists(files::presets_dir() + "/C.preset"));
    turn(r, 1); CHECK(r.app.model().b[1] == "—" || r.app.model().notes[2] == "YOURS");
  }
  {  // the last line of a list with the chain above it can be seen: the box is where the pictures end, not under the settings
    Rig r; r.app.start(); r.send(tap(Button::KnobFx)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    turn(r, 40); const auto m = r.app.model(); CHECK(m.vis == V::List && !m.chain.empty() && m.index == static_cast<int>(m.items.size()) - 1);
    auto c = std::make_unique<display::Canvas>(); auto shown = m; shown.overlay.clear(); screen::render(*c, shown);
    int lit = 0; for (int y = 63; y < 130; ++y) lit += (c->data()[y * display::kWidth + 7] & 0xFFFFFF) == (c->data()[50 * display::kWidth + 0] & 0) + 0u ? 0 : 1;
    int rows = 0; for (int y = 63; y < 130; ++y) rows += (c->data()[static_cast<size_t>(y * display::kWidth + 312)] & 0xFF) > 0xC0; CHECK(rows == 16); (void)lit;
  }
  std::filesystem::remove_all(files::projects_dir()); std::filesystem::remove_all(files::presets_dir()); std::filesystem::remove(files::samples_dir() + "/AAA.wav");
}

// Effects as they are since 0.6.2: none to begin with, three at most, and the PAD FX pads bring their own.
void test_effects_rework() {
  engine::Engine::classic_tracks = false;
  CardFor card("magpie-fx-test");
  const auto on_card = card.root;
  const auto turn = [](int by) { std::vector<uint8_t> v; for (int k = 0; k < std::abs(by); ++k) for (int x : {0xB0, 100, by > 0 ? 1 : 127}) v.push_back(static_cast<uint8_t>(x)); return v; };
  auto loud = [](engine::Engine& e, int blocks) { std::array<float, 128> l{}, r{}; double x = 0; for (int i = 0; i < blocks; ++i) { e.render(l.data(), r.data(), nullptr, nullptr, 128); for (float s : l) x += static_cast<double>(s * s); } return x; };
  {  // EFFECTS on a track with none: where one can be added, and CHAINS
    Rig r;
    r.app.start();
    r.send(tap(Button::KnobFx));
    CHECK(r.app.view() == View::Effects && r.app.model().device == "+ ADD" && r.app.model().b[0] == "CHAINS");
    r.send(tap(Button::B3));  // ADD
    CHECK(r.app.model().device == "EFFECTS" && r.app.model().items[0] == "CHAINS" && r.app.model().index == 1);
    r.send(tap(Button::EncoderPush));
    CHECK(r.e.fx_count(0) == 1 && r.app.model().device.find("GRAINS") != std::string::npos);
    { auto g = r.e.lock(); CHECK(r.e.add(0, "eq") && r.e.add(0, "comb") && r.e.add(0, "echo")); }
    for (int i = 0; i < 6; ++i) r.send(turn(1));
    CHECK(r.app.model().device.find("ECHO") != std::string::npos);  // four: no + ADD after them
    r.send(slot_pad(6));
    CHECK(r.app.model().overlay.find("FOUR EFFECTS") != std::string::npos);
    r.send(join({down(Button::KnobFx), down(Button::Erase), pad(2), up(Button::Erase), up(Button::KnobFx)}));
    CHECK(r.e.fx_count(0) == 3 && r.e.track(0).lane[1]->id() == "eq");
  }
  {  // CHAINS: heard as I turn, back with B1, kept with a push, undone after
    Rig r;
    r.app.start();
    { auto g = r.e.lock(); r.e.add(0, "comb"); r.e.track(0).lane[1]->set(0, 0.77f); r.e.track(0).pattern.set_lock(4, 1, 0, -1, 0.5f); }
    r.send(tap(Button::KnobFx));
    r.send(turn(-1)); CHECK(r.app.model().b[2] == "CHAINS");  // on the sound itself, B3 has nothing to switch off
    r.send(tap(Button::B3));
    CHECK(r.app.model().device == "CHAINS");
    r.send(turn(1));
    CHECK(r.e.fx_count(0) == 2 && r.e.track(0).lane[1]->id() == "drive" && r.e.track(0).lane[2]->id() == "echo" && !r.e.track(0).pattern.has_locks(4));
    r.send(turn(1));
    CHECK(r.e.fx_count(0) == 3);
    r.send(tap(Button::B1));
    CHECK(r.e.fx_count(0) == 1 && r.e.track(0).lane[1]->id() == "comb" && std::fabs(r.e.track(0).lane[1]->get(0) - 0.77f) < 1e-4f && r.e.track(0).pattern.has_locks(4));
    r.send(turn(-1)); r.send(tap(Button::B3)); r.send(turn(1)); r.send(tap(Button::EncoderPush));
    CHECK(r.app.view() == View::Effects && r.e.track(0).lane[1]->id() == "drive" && r.app.model().device.find("DRIVE") != std::string::npos);
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    CHECK(r.e.fx_count(0) == 1 && r.e.track(0).lane[1]->id() == "comb" && r.e.track(0).pattern.has_locks(4));
    for (int i = 0; i < engine::kChainCount; ++i) {
      int n = 0;
      for (const auto& fx : engine::kChains[i].fx) if (fx.id) { ++n; CHECK(params::find(fx.id) && params::find(fx.id)->kind != params::DeviceKind::Source); }
      CHECK(n >= 2 && n < params::kFxMax);  // and room for one of your own
    }
  }
  {  // a chain of my own: saved, named, heard on another track, renamed; and one that needs what isn't here
    const CardFor own("chains");
    Rig r;
    r.app.start();
    { auto g = r.e.lock(); r.e.replace(1, 0, "lattice"); CHECK(r.e.add(0, "wow") && r.e.add(0, "echo") && r.e.add(0, "room") && r.e.add(0, "eq")); r.e.track(0).lane[1]->set(0, 0.77f); r.e.track(0).lane[2]->set(2, 0.31f); r.e.toggle_bypass(0, 3); }
    auto choose = [&](const std::string& name) { for (int i = 0; i < 40 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != name; ++i) r.send(turn(1)); CHECK(r.app.model().items[static_cast<size_t>(r.app.model().index)] == name); };
    r.send(tap(Button::KnobFx)); r.send(turn(-1)); r.send(turn(-1)); r.send(tap(Button::B3));
    auto m = r.app.model();
    CHECK(m.device == "CHAINS" && m.items[0] == "SAVE THIS CHAIN" && m.b[2] == "SAVE" && m.b[1] == "—");
    r.send(tap(Button::EncoderPush));
    CHECK(r.app.model().view == "NAME THE NEW CHAIN" && r.app.model().items[0] == "CHAIN-1");
    r.send(tap(Button::B3));
    CHECK(r.app.overlay().find("SAVED CHAIN-1") != std::string::npos && r.app.view() == View::Effects && r.e.fx_count(0) == 4);
    r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)})); if (r.app.view() != View::Effects) r.send(tap(Button::KnobFx)); if (r.app.model().device != "+ ADD") r.send(turn(1)); r.send(tap(Button::B1));
    m = r.app.model();
    CHECK(m.device == "CHAINS" && m.items[0] == "NO EFFECTS" && m.items[1] == "CHAIN-1" && m.notes[1] == "YOURS");
    choose("CHAIN-1");
    auto same = [&] { auto g = r.e.lock(); auto &a = r.e.track(0), &b = r.e.track(1); if (a.lane.size() != b.lane.size()) return false; bool ok = true; for (size_t i = 1; i < a.lane.size(); ++i) { ok &= a.lane[i]->id() == b.lane[i]->id() && a.bypass[i] == b.bypass[i]; for (int k = 0; k < a.lane[i]->spec().count; ++k) ok &= std::fabs(a.lane[i]->get(k) - b.lane[i]->get(k)) < 0.012f; } return ok; };
    CHECK(same() && r.app.model().b[1] == "RENAME");
    r.send(tap(Button::B2));
    CHECK(r.app.model().view == "RENAME THE CHAIN" && r.e.fx_count(1) == 0);
    r.send(tap(Button::Minus)); r.send(turn(1)); r.send(tap(Button::B3));
    m = r.app.model();
    CHECK(m.device == "CHAINS" && m.items[static_cast<size_t>(m.index)] == "CHAIN-2" && same());
    r.send(tap(Button::EncoderPush)); CHECK(same() && r.app.view() == View::Effects);
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)})); CHECK(r.e.fx_count(1) == 0);
    std::ofstream(files::presets_dir() + "/LOST.chain") << "name LOST\neffect echo\neffect nothere.efx\n";
    std::ofstream(files::presets_dir() + "/ODD.chain") << "name ODD\r\nset DRIVE 5\neffect drive\nset NOPE 3\nset DRIVE 9999\neffect drive\n effect strike\n";
    if (r.app.model().device != "+ ADD") r.send(turn(1));
    r.send(tap(Button::B1)); choose("LOST");
    CHECK(r.e.fx_count(1) == 0 && r.app.model().notes[static_cast<size_t>(r.app.model().index)] == "NEEDS NOTHERE.EFX");
    r.send(tap(Button::B1)); CHECK(r.e.fx_count(1) == 0);
  }
  {  // PAD FX on a track with no effects: every pad of every set does something, and none of it shows in the chain
    for (int s = 0; s < engine::kPadSetCount; ++s)
      for (int p = 0; p < engine::kPadCount; ++p) {
        engine::Engine a, b;
        for (auto* e : {&a, &b}) { auto g = e->lock(); auto pads = engine::Engine::make_pads(s); e->swap_pads(pads); e->play(); }
        { auto g = b.lock(); CHECK(b.macro_works(p) == 1); b.macros()[static_cast<size_t>(p)].value = 1; }
        double diff = 0; bool fine = true;
        std::array<float, 128> l{}, r{}, l2{}, r2{};
        for (int i = 0; i < 500; ++i) {
          a.render(l.data(), r.data(), nullptr, nullptr, 128); b.render(l2.data(), r2.data(), nullptr, nullptr, 128);
          for (size_t k = 0; k < 128; ++k) { diff += std::fabs(l[k] - l2[k]); fine = fine && std::isfinite(l2[k]) && std::fabs(l2[k]) < 1.5f; }
        }
        if (diff < 1 || !fine) std::printf("pad %s %s: %f\n", engine::kPadSets[s].name, engine::kPadSets[s].pads[p].name, diff);
        CHECK(diff > 1 && fine);
        CHECK(b.fx_count(0) == 0);
        { auto g = b.lock(); b.macros()[static_cast<size_t>(p)].value = 0; b.stop(); }
        { auto g = a.lock(); a.stop(); }
        (void)loud(b, 344 * 9);
        CHECK(loud(b, 100) < 1e-3);  // and it dies away after
      }
  }
  {  // SETS: the list, heard as I turn; B1 puts back the one I had, with its amounts
    Rig r;
    r.app.start();
    r.send(tap(Button::PadFx));
    CHECK(r.app.model().b[2] == "SETS" && r.app.model().items[0] == "GRN" && r.app.model().right == "CLASSIC");
    { auto g = r.e.lock(); r.e.macros()[2].targets[0].amount = 0.11f; }
    r.send(tap(Button::B3));
    CHECK(r.app.model().device == "PAD FX SETS");
    r.send(turn(1));
    CHECK(r.e.pad_set() == 1 && r.e.macros()[0].targets[0].device == "tapedly" && r.e.macros()[0].value > 0.5f);  // pressed for me
    r.send({}, 800);
    CHECK(r.e.macros()[0].value == 0);
    r.send(tap(Button::B1));
    r.send({}, 10);
    CHECK(r.e.pad_set() == 0 && std::fabs(r.e.macros()[2].targets[0].amount - 0.11f) < 1e-5f);
    r.send(tap(Button::B3)); r.send(turn(2)); r.send({}, 800); r.send(tap(Button::EncoderPush));
    CHECK(r.e.pad_set() == 2 && r.app.view() == View::Perform && r.app.model().items[0] == "GTE");
    { auto g = r.e.lock(); r.e.macros()[5].targets[0].amount = 0.33f; }
    std::string err;
    CHECK(files::save_project(r.e, "PADS", &err));
    engine::Engine e2;
    CHECK(files::load_project(e2, "PADS", &err) && e2.pad_set() == 2 && std::fabs(e2.macros()[5].targets[0].amount - 0.33f) < 1e-4f && e2.macros()[1].targets[1].param >= 0);
    // a project from before there were sets, over one that has another
    std::string text; { std::ifstream f(on_card / "MAGPIE/projects/PADS/project.txt"); std::stringstream ss; ss << f.rdbuf(); text = ss.str(); }
    const auto at = text.find("pads "); CHECK(at != std::string::npos);
    text.erase(at, text.find('\n', at) - at + 1);
    { std::ofstream f(on_card / "MAGPIE/projects/PADS/project.txt"); f << text; }
    CHECK(files::load_project(e2, "PADS", &err) && e2.pad_set() == 0 && e2.macros()[0].targets[0].device == "grains");
  }
  {  // a project with six effects on a track loads with six, and can't have a seventh until three have gone
    engine::Engine e, back;
    { auto g = e.lock(); auto s = e.sound_of(0); for (const char* id : {"grains", "resonator", "drive", "echo", "eq", "comb"}) { engine::SceneDevice d; d.id = id; d.bypass = std::string(id) != "echo"; dsp::make_device(id)->read(d.s); s.devices.push_back(d); } e.restore(s); e.store_scene(0); }
    std::string err;
    CHECK(files::save_project(e, "SIX", &err) && files::load_project(back, "SIX", &err));
    auto g = back.lock();
    CHECK(back.fx_count(0) == 6 && !back.track(0).bypass[4] && back.track(0).bypass[1] && !back.has_room(0));
    for (int i = 0; i < 2; ++i) CHECK(!back.has_room(0) && back.remove(0, 1));
    CHECK(!back.has_room(0) && back.remove(0, 1) && back.has_room(0));
  }
  {  // NEW TRACKS: the setting changes what nothing has been done with, and what comes next
    Rig r;
    r.app.start();
    { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); engine::Engine::classic_tracks = true; r.e.dress_tracks(); }
    CHECK(r.e.fx_count(1) == 4 && r.e.track(1).bypass[1] && r.e.fx_count(2) == 0);
    { auto g = r.e.lock(); engine::Engine::classic_tracks = false; r.e.dress_tracks(); }
    CHECK(r.e.fx_count(1) == 0);
    engine::Engine::classic_tracks = true;
    { engine::Engine e; CHECK(e.fx_count(0) == 4 && e.track(0).bypass[1] && !e.has_room(0)); }
    engine::Engine::classic_tracks = false;
  }
  {  // LEAN on an echo that isn't there brings one, and takes it away again
    engine::Engine e;
    auto g = e.lock();
    CHECK(e.set_lean(0, engine::kLeanEcho, 0.5f) && e.fx_count(0) == 1 && !e.track(0).bypass[1]);
    CHECK(e.set_lean(0, engine::kLeanEcho, 0.0f) && e.fx_count(0) == 0);
    CHECK(e.add(0, "eq") && e.add(0, "comb") && e.add(0, "room") && e.add(0, "plate"));
    CHECK(!e.set_lean(0, engine::kLeanEcho, 0.5f) && e.track(0).lean[engine::kLeanEcho] == 0);
  }
}

// A form that isn't 4, 8 or 16 bars: a blues is twelve.
void test_twelve_bars() {
  Rig r;
  r.app.start();
  { auto g = r.e.lock(); r.e.replace(1, 0, "lattice"); for (int t : {0, 1}) { r.e.track(t).pattern = engine::Pattern{}; r.e.track(t).pattern.speed = 1; } CHECK(std::fabs(r.e.track(0).pattern.step_beats() - 0.5f) < 1e-6f);
    auto& p = r.e.track(0).pattern; p.length = 96; for (int s = 0; s < 96; s += 4) p.rows[0][static_cast<size_t>(s)].on = true; }
  r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)})); r.send(tap(Button::Sample));
  { auto g = r.e.lock(); r.e.play(); }
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock);
  auto to = [&](double beat) { while (r.e.beat() < beat) r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); };
  auto note = [&](double at) { to(at); r.send({0x99, surface::kPadNotes[3], 100}, 0); to(at + 0.3); r.send({0x89, surface::kPadNotes[3], 0}, 0); };
  for (int bar = 0; bar < 11; ++bar) note(bar * 4 + 1.0);
  { auto g = r.e.lock(); CHECK(r.e.capture(1) == 11); CHECK(r.e.track(1).pattern.length == 96); }  // as long as the drums, and not 128
  // and SONG can ask for twelve
  r.send(tap(Button::Stop)); r.send(tap(Button::Seq)); while (r.app.view() != View::Scene) r.send(tap(Button::Seq));
  { auto g = r.e.lock(); r.e.store_scene(0); }
  r.send(tap(Button::B1));
  std::set<std::string> seen;
  for (int v = 0; v < 255; ++v) { r.send({0xB0, 16, static_cast<uint8_t>(v < 128 ? v : 254 - v)}, 20); seen.insert(r.app.model().rows[0][0].value); }
  CHECK(seen == (std::set<std::string>{"1", "2", "3", "4", "6", "8", "12", "16", "24", "32"}));
}

// The organ and its speaker, both from files.
void test_organ() {
  auto play = [](const char* bars, float press, bool speaker, float speed) {
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); e.replace(0, 0, "tonewheel.syn"); auto* d = e.track(0).source(); CHECK(d->id() == "tonewheel.syn");
      for (int i = 0; i < 9; ++i) { const std::string label = "BAR" + std::to_string(i + 1); const int k = params::param_index(d->spec(), label); CHECK(k >= 0); d->set(k, static_cast<float>(bars[i] - '0') / 8); }
      for (const char* off : {"PLUCK", "CLICK", "SCAN", "GROWL"}) d->set(params::param_index(d->spec(), off), 0);
      if (speaker) { CHECK(e.add(0, "rotary.efx")); e.track(0).lane[1]->set(0, speed); }
      e.note_on(0, 0, 0.8f); e.pressure(0, 0, press); }
    std::vector<float> l(dsp::kBlock), r(dsp::kBlock), out; int wrong = 0;
    for (int k = 0; k < 3 * 44100 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (size_t i = 0; i < l.size(); ++i) { if (!std::isfinite(l[i]) || std::fabs(l[i]) > 1) ++wrong; out.push_back(l[i]); } }
    CHECK(!wrong);
    return out;
  };
  auto at = [](const std::vector<float>& x, double hz) { double a = 0, b = 0; const size_t from = 44100; for (size_t i = from; i < from + 44100; ++i) { a += x[i] * std::cos(6.283185307 * hz * static_cast<double>(i) / 44100); b += x[i] * std::sin(6.283185307 * hz * static_cast<double>(i) / 44100); } return std::hypot(a, b) / 22050; };
  const double c3 = 130.8128;
  const auto sub = play("800000000", 0, false, 0), top = play("000000008", 0, false, 0);
  CHECK(at(sub, c3 / 2) > 0.02 && at(sub, c3 * 8) < 0.002);  // each bar is its own wheel
  CHECK(at(top, c3 * 8) > 0.02 && at(top, c3 / 2) < 0.002);
  auto rms = [](const std::vector<float>& x) { double s = 0; for (size_t i = 44100; i < x.size(); ++i) s += static_cast<double>(x[i]) * x[i]; return std::sqrt(s / static_cast<double>(x.size() - 44100)); };
  CHECK(rms(play("888000000", 1, false, 0)) > 1.25 * rms(play("888000000", 0, false, 0)));  // leaning is the pedal
  auto wobble = [](const std::vector<float>& x) { std::vector<double> e; for (size_t i = 66150; i + 2018 < x.size(); i += 2018) { double s = 0; for (size_t k = 0; k < 2018; ++k) s += std::fabs(x[i + k]); e.push_back(s); } int turns = 0; double mean = 0; for (double v : e) mean += v / static_cast<double>(e.size()); for (size_t i = 1; i < e.size(); ++i) turns += (e[i] > mean) != (e[i - 1] > mean); return turns; };
  {  // a chord is only the chord: next to nothing that no key asked for
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); e.replace(0, 0, "tonewheel.syn"); auto* d = e.track(0).source(); for (const char* off : {"CLICK", "SCAN"}) d->set(params::param_index(d->spec(), off), 0); for (int n : {4, 9, 10, 14}) e.note_on(0, n, 0.8f); }
    std::vector<float> l(dsp::kBlock), r(dsp::kBlock), x;
    for (int k = 0; k < 3 * 44100 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); x.insert(x.end(), l.begin(), l.end()); }
    const double e4 = c3 * std::exp2(4 / 12.0), d5 = c3 * std::exp2(14 / 12.0);
    CHECK(at(x, e4) > 0.01 && at(x, d5) > 0.01);
    for (size_t i = 0; i < 44100; ++i) x[44100 + i] *= static_cast<float>(1 - std::cos(6.283185307 * static_cast<double>(i) / 44100));  // so the loud ones don't leak into the count
    for (double hz : {d5 - e4, 2 * d5 - e4, 2 * e4 + d5}) CHECK(at(x, hz) < 0.0002);
  }
  {  // two keys that need the same wheel share it, however long it's been turning
    modules::Library::get().add("wheels.syn", "name WHEELS\nout = wheel(if(hit > 0.5, note * 2, note)) * envelope(1, 1, 100, 10)\n");
    auto d = dsp::make_device("wheels.syn"); std::vector<float> l(dsp::kBlock), r(dsp::kBlock); dsp::Ctx c;
    for (int k = 0; k < 4000; ++k) d->process(l.data(), r.data(), dsp::kBlock, c);
    auto peak = [&](int blocks) { float p = 0; for (int k = 0; k < blocks; ++k) { std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f); d->process(l.data(), r.data(), dsp::kBlock, c); for (float v : l) p = std::max(p, std::fabs(v)); } return p; };
    d->note_on(12, 0.2f); peak(20); const float one = peak(60); d->note_on(0, 0.9f); peak(20); const float both = peak(60);
    CHECK(one > 0.05f && std::fabs(both - 2 * one) < 0.05f * one);
  }
  CHECK(wobble(play("008888888", 0, true, 1)) > wobble(play("008888888", 0, true, 0)) + 4);  // and the speaker goes faster at 100
}

// The pad of the scene I'm in puts its sound and mix back, so it asks first.
void test_same_scene() {
  Rig r; r.app.start();
  { auto g = r.e.lock(); r.e.replace(0, 0, "strike"); r.e.track(0).mix.level_db = -3; r.e.store_scene(0); r.e.store_scene(1); r.e.recall_scene(0); CHECK(!r.e.scene_changed()); }
  while (r.app.view() != View::Scene) r.send(tap(Button::Seq));
  auto db = [&] { return r.e.track(0).mix.level_db; };
  r.send(pad(1)); CHECK(r.app.overlay().find("AGAIN") == std::string::npos);  // nothing to lose: it just opens
  { auto g = r.e.lock(); dynamic_cast<dsp::Strike*>(r.e.track(0).source())->select(5); CHECK(!r.e.scene_changed()); r.e.track(0).mix.level_db = -9; CHECK(r.e.scene_changed()); }
  CHECK(r.app.model().acts_wide.find("AN EMPTY PAD") != std::string::npos);
  r.send(pad(1)); CHECK(db() == -9 && r.app.overlay().find("PRESS AGAIN") == 0);
  r.send(pad(1)); CHECK(db() == -3 && r.app.overlay().find("AGAIN") == std::string::npos);
  // a new scene keeps them, and going somewhere else forgets the question
  { auto g = r.e.lock(); r.e.track(0).mix.level_db = -9; }
  r.send(pad(1)); r.send(pad(3)); CHECK(db() == -9 && r.e.scene_stored(2) && std::fabs(r.e.scene(2).mix[0].level_db + 9) < 0.01f);
  { auto g = r.e.lock(); r.e.track(0).source()->set(3, 0.9f); r.e.recall_scene(0); r.e.track(0).mix.level_db = -12; }
  r.send(pad(1)); r.send(pad(2)); CHECK(r.e.playing_scene() == 1); r.send(pad(1)); CHECK(r.e.playing_scene() == 0 && std::fabs(db() + 12) < 0.01f);
  // the song isn't a person: a part that stays on this scene keeps what I've changed
  { auto g = r.e.lock(); r.e.track(0).mix.level_db = -15; r.e.song = {{0, 1}, {0, 1}}; r.e.song_on = true; }
  r.send(tap(Button::Play)); CHECK(std::fabs(db() + 15) < 0.01f); r.send(tap(Button::Stop));
}

// One drum of STRIKE's from a text file.
void test_file_drums() {
  modules::Problem p;
  auto wrong = [&](const char* text, const char* says) { p = {}; const auto m = modules::compile("x.drm", text, &p); if (m || p.text.find(says) == std::string::npos) std::printf("  %s\n", p.text.c_str()); CHECK(!m && p.text.find(says) != std::string::npos); };
  wrong("name X\nout = sine(note)\n", "NOTE");
  wrong("name X\nknob A 0 to 1 start 0\nout = sine(200)\n", "KNOB");
  wrong("name X\nout = reverb(noise(), 1)\n", "EFFECT");
  wrong("name X\nset DECAY\nout = noise()\n", "");
  CHECK(modules::compile("x.drm", "name X\nset DECAY 200\nout = sine(200 * tune) * 0.001 ^ (age / decay)\n", &p));
  {  // decay is in seconds, like age: a drum from the docs rings for as long as DECAY says, and so does the brush that's built in
    CHECK(modules::Library::get().add("tock.drm", "name TOCK\nset DECAY 90\nring = 0.001 ^ (age / decay)\nout = sine(900 * tune) * ring * 0.4\n").module);
    for (const char* file : {"tock.drm", "swish.drm"}) {
      engine::Engine e; { auto g = e.lock(); for (auto& row : e.track(0).pattern.rows) for (auto& st : row) st.on = false; CHECK(e.replace(0, 0, "strike")); auto* st = dynamic_cast<dsp::Strike*>(e.track(0).source()); st->put_slot(3, modules::Library::get().drum(file)); st->fit(3); st->note_on(3, 0.9f); st->note_off(3); }
      std::vector<float> l(dsp::kBlock), r(dsp::kBlock); float top = 0, late = 0; for (int k = 0; k < 200; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) { top = std::max(top, std::fabs(x)); if (k * dsp::kBlock > 44100 * 4 / 100 && k * dsp::kBlock < 44100 * 5 / 100) late = std::max(late, std::fabs(x)); } }
      CHECK(late > top * 0.01f && late > 0.002f);  // still there after 40 ms
    }
  }
  const auto shaker = modules::Library::get().drum("shaker.drm");
  CHECK(shaker && shaker->drum && !modules::Library::get().find("shaker.drm"));
  auto on = [](engine::Engine& e) { return dynamic_cast<dsp::Strike*>(e.track(0).source()); };
  auto loud = [](engine::Engine& e, int drum, std::vector<float>* keep = nullptr) {
    std::vector<float> l(dsp::kBlock), r(dsp::kBlock); float top = 0;
    { auto g = e.lock(); e.note_on(0, drum, 0.8f); }
    for (int k = 0; k < 200; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) { CHECK(std::isfinite(x)); top = std::max(top, std::fabs(x)); } if (keep) keep->insert(keep->end(), l.begin(), l.end()); }
    { auto g = e.lock(); e.note_off(0, drum); }
    return top;
  };
  Rig r; r.app.start();
  { auto g = r.e.lock(); r.e.replace(0, 0, "strike"); r.e.track(0).pattern = engine::Pattern{}; CHECK(!on(r.e)->scripted(7)); on(r.e)->select(7); }
  // picked from the engine list, for the drum last played
  r.send(pad(8)); r.send(tap(Button::B3));
  auto m = r.app.model(); const auto it = std::find(m.items.begin(), m.items.end(), "SHAKER"); CHECK(it != m.items.end());
  for (int k = 0, by = static_cast<int>(it - m.items.begin()) - m.index; k < std::abs(by); ++k) r.send({0xB0, 100, static_cast<uint8_t>(by > 0 ? 1 : 127)});
  r.send(tap(Button::EncoderPush)); m = r.app.model();
  CHECK(on(r.e)->scripted(7) && !on(r.e)->scripted(6) && m.rows[0][1].value == "SHAKER" && m.rows[1][0].value == "130");
  std::vector<float> a, b; CHECK(loud(r.e, 7, &a) > 0.02f); CHECK(loud(r.e, 7, &b) > 0.02f && a != b);  // it plays, and never twice the same
  std::string err; const std::string id = "DRUMS"; CHECK(files::save_project(r.e, id, &err) && err.empty());
  { engine::Engine e; CHECK(files::load_project(e, id, &err) && err.empty()); CHECK(on(e) && on(e)->scripted(7) && !on(e)->scripted(0)); CHECK(loud(e, 7) > 0.02f); }
}

// What's on a step, on every tab; and CAPTURE.
void test_steps_and_capture() {
  auto on = [](int p, int v = 100) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(v)}; };
  auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  const auto turn = [](int by) { std::vector<uint8_t> v; for (int k = 0; k < std::abs(by); ++k) for (int x : {0xB0, 100, by > 0 ? 1 : 127}) v.push_back(static_cast<uint8_t>(x)); return v; };
  {  // a synth: its notes, how long they are, and which steps hold one from before
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; p.rows[0][0].on = true; p.rows[0][4].on = true; p.rows[0][4].note = 3; p.rows[0][4].chord[0] = 5; p.rows[0][4].span = 3; }
    r.send(tap(Button::Seq)); r.send(tap(Button::B1));
    auto m = r.app.model(); CHECK(m.view == "STEP 1" && m.device == "C3" && m.grid_lo == "C3" && m.grid_notes.size() == 16 && m.grid_notes[0][0] == 0 && m.grid_notes[1][0] == -1);
    r.send(turn(4)); m = r.app.model(); CHECK(m.device == "D#3 F3" && m.right == "3 LONG" && m.grid_notes[4][1] == 100 && m.grid_notes[4][0] == m.grid_notes[6][0] && m.grid_notes[7][0] == -1);
    r.send(turn(1)); m = r.app.model(); CHECK(m.device == "D#3 F3 HELD" && m.acts_wide.find("HELD FROM STEP 5") == 0 && m.rows[0][1].value == "—");
    r.send(tap(Button::B3)); m = r.app.model(); CHECK(m.device == "D#3 F3 HELD" && (m.states[5] & 5) == 4 && (m.states[4] & 5) == 1 && (m.states[9] & 5) == 0);
    r.send(turn(4)); m = r.app.model(); CHECK(m.view == "STEP 10" && m.device == "EMPTY" && m.rows[0][1].value == "—" && m.acts_wide.find("NOTHING PLAYS HERE") == 0);
    r.send(tap(Button::EncoderPush)); m = r.app.model(); CHECK(m.device != "EMPTY" && m.rows[0][1].value != "—");
  }
  {  // longer than sixteen: every tab has the sixteen on the pads, in the same place, under a strip of the whole pattern
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; p.length = 40; p.rows[0][0].on = p.rows[0][20].on = true; p.rows[0][20].note = 7; }
    r.send(tap(Button::Seq)); r.send(tap(Button::Plus));
    for (const Button b : {Button::B1, Button::B2, Button::B3}) {
      r.send(tap(b)); const auto m = r.app.model();
      CHECK(m.strip.size() == 40 && m.strip_page == 1 && (m.strip[0] & 2) && (m.strip[20] & 2) && m.strip[1] == 0 && m.steps_left == 34 && m.right == "17-32");
      if (b == Button::B3) CHECK(m.lane.size() == 16 && m.lane[4] >= 0 && m.lane[0] < 0); else CHECK(m.grid_rows == 1 && m.grid.size() == 16 && (m.grid[4] & 15) == 2 && (m.grid[0] & 15) == 0);
    }
    r.send(join({down(Button::Shift), tap(Button::TapTempo), up(Button::Shift)})); { const auto m = r.app.model(); CHECK(m.view == "METRONOME" && m.strip.empty() && m.right.rfind("DSP", 0) == 0); } r.send(tap(Button::B1)); CHECK(!r.app.model().strip.empty());  // a list over them has no strip
    { auto g = r.e.lock(); r.e.track(0).pattern.length = 16; } const auto m = r.app.model(); CHECK(m.strip.empty() && m.steps_left == 34 && m.view == "STEP 16");
  }
  {  // drums: every one on the step, the one I'm on first
    Rig r; r.app.start();
    r.send(tap(Button::Seq)); r.send(tap(Button::B1)); r.send(turn(4));
    auto m = r.app.model(); CHECK(m.device == "BD SD" || m.device == "SD" || m.device.find("SD") != std::string::npos);
    CHECK(m.grid_labels.size() == 8 && m.grid_labels[1] == "SD" && m.b[1] == "BD" && m.rows[0][0].label == "DRUM" && m.rows[0][0].value == "BD");
  }
  // CAPTURE
  auto run = [](Rig& r, double beats) { std::array<float, 128> l{}, rr{}; const double each = 128 / 44100.0 * static_cast<double>(r.e.bpm()) / 60; for (double b = 0; b < beats; b += each) { r.e.render(l.data(), rr.data(), nullptr, nullptr, 128); r.t += 3; r.app.tick(r.t); } };
  auto keep = [&](Rig& r) { r.send(down(Button::Seq), 400); r.send(down(Button::Loop), 120); r.send(up(Button::Loop), 60); r.send(up(Button::Seq), 60); };
  auto steps = [](Rig& r, int t) { auto g = r.e.lock(); std::vector<int> v; for (int s = 0; s < r.e.track(t).pattern.length; ++s) if (r.e.track(t).pattern.rows[0][static_cast<size_t>(s)].on) v.push_back(s); return v; };
  auto fresh = [](Rig& r) { r.app.start(); auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.track(0).pattern = engine::Pattern{}; r.e.set_bpm(120); };
  {  // four notes over two bars, on a track with no steps: it gets two bars
    Rig r; fresh(r); r.send(tap(Button::Play)); run(r, 0.02);
    for (int k = 0; k < 4; ++k) { r.send(on(1 + k), 5); run(r, 1); r.send(off(1 + k), 5); run(r, 1); }
    { auto g = r.e.lock(); CHECK(r.e.capture_count() == 4 && r.e.track(0).pattern.rows[0][0].on == false); }
    CHECK(r.app.model().acts_wide.find("SEQ + LOOP: KEEP 4 NOTES") == 0);
    const double beat = r.e.beat();
    keep(r);
    CHECK(r.app.view() == View::Step && steps(r, 0) == std::vector<int>({0, 8, 16, 24}));
    { auto g = r.e.lock(); const auto& p = r.e.track(0).pattern; CHECK(p.length == 32 && std::fabs(p.rows[0][0].steps() - 4) < 0.6f && r.e.playing() && !r.e.seq_rec && r.e.beat() >= beat && r.e.capture_count() == 0); }
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    CHECK(steps(r, 0).empty());
    keep(r); CHECK(steps(r, 0).empty() && r.app.model().overlay.find("PLAY SOMETHING FIRST") == 0);  // kept once: it's gone from there
  }
  {  // a track with steps takes the last time round, and keeps its length; a chord stays one step
    Rig r; fresh(r); { auto g = r.e.lock(); r.e.track(0).pattern.rows[0][2].on = true; }
    r.send(tap(Button::Play)); run(r, 1.02); r.send(on(3), 5); run(r, 0.3); r.send(off(3), 5); run(r, 3.68);  // the first time round, step 4
    run(r, 1); r.send(on(1), 1); r.send(on(3), 1); r.send(on(5), 1); run(r, 0.5); for (int p : {1, 3, 5}) r.send(off(p), 1); run(r, 1.4);
    r.send(tap(Button::Stop)); keep(r);  // and after STOP is soon enough
    { auto g = r.e.lock(); const auto& p = r.e.track(0).pattern; CHECK(p.length == 16 && p.rows[0][2].on && !p.rows[0][4].on && p.rows[0][8].on && p.rows[0][8].chord[1] != engine::kNoNote && !r.e.playing()); }
  }
  {  // forgotten: another track, half a minute, ERASE + LOOP, PLAY again, a new sound. Never while recording
    Rig r; fresh(r); r.send(tap(Button::Play));
    auto hit = [&] { r.send(on(1), 5); run(r, 0.2); r.send(off(1), 5); auto g = r.e.lock(); return r.e.capture_count(); };
    CHECK(hit() == 1); r.send(tap(Button::PadBank), 50); r.send({}, 20); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); }
    r.send(join({down(Button::PadBank), pad(1), up(Button::PadBank)}), 50); r.send({}, 20); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); }
    r.send(tap(Button::Sample), 50);
    CHECK(hit() == 1); r.send({}, 29000); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 1); } r.send({}, 2000); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); }
    CHECK(hit() == 1); r.send(join({down(Button::Erase), tap(Button::Loop), up(Button::Erase)}), 50); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); } CHECK(r.app.model().overlay.find("FORGOT") == 0);
    CHECK(hit() == 1); r.send(tap(Button::Stop), 50); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 1); } r.send(tap(Button::Play), 50); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); }
    CHECK(hit() == 1); { auto g = r.e.lock(); r.e.replace(0, 0, "swarm"); CHECK(r.e.capture_count() == 0); }
    { auto g = r.e.lock(); r.e.seq_rec = true; } CHECK(hit() == 0);
  }
  {  // hundreds of notes: the newest stay
    Rig r; fresh(r); r.send(tap(Button::Play));
    for (int k = 0; k < 700; ++k) { r.send(on(1 + k % 8), 1); r.send(off(1 + k % 8), 1); if (k % 8 == 0) run(r, 0.05); }
    { auto g = r.e.lock(); CHECK(r.e.capture_count() > 200 && r.e.capture_count() <= 512); }
    keep(r); CHECK(!steps(r, 0).empty());
  }
}

int main(int argc, char** argv) {
  if (std::getenv("CLASSIC")) engine::Engine::classic_tracks = true;
  const std::map<std::string, void (*)()> some = {{"accents", test_accents}, {"twelve_bars", test_twelve_bars}, {"organ", test_organ}, {"file_drums", test_file_drums}, {"same_scene", test_same_scene}, {"steps_and_capture", test_steps_and_capture}, {"effects_rework", test_effects_rework}, {"reported", test_reported}, {"gen_engines", test_gen_engines}, {"first_time", test_first_time}, {"kinds", test_kinds}, {"sound_eq", test_sound_eq}, {"main_tone", test_main_tone}, {"ott", test_ott}, {"renamed", test_renamed}, {"write_held_drum", test_write_held_drum}, {"file_samples", test_file_samples}, {"file_pictures", test_file_pictures}, {"encoder_with_pad", test_encoder_with_pad}, {"fx_presets", test_fx_presets}, {"scales", test_scales}, {"erase", test_erase}, {"midi_and_panel", test_midi_and_panel}, {"params", test_params}, {"tuning", test_tuning}, {"devices_stable", test_devices_stable}, {"engine_lanes", test_engine_lanes}, {"engine_audio", test_engine_audio}, {"files", test_files}, {"app", test_app}, {"sequencer", test_sequencer}, {"temp_and_lists", test_temp_and_lists}, {"add_after", test_add_after}, {"resample", test_resample}, {"arp", test_arp}, {"zoom", test_zoom}, {"loading", test_loading}, {"looper_limit", test_looper_limit}, {"stream_takes", test_stream_takes}, {"gen", test_gen}, {"gen_print", test_gen_print}, {"midi_router", test_midi_router}, {"parity", test_parity}, {"midi_sync", test_midi_sync}, {"touch", test_touch}, {"tape", test_tape}, {"song", test_song}, {"whole_track", test_whole_track}, {"kit", test_kit}, {"bounce", test_bounce}, {"autosave", test_autosave}, {"stems", test_stems}, {"power", test_power}, {"export", test_export}, {"slicers", test_slicers}, {"scene_sounds", test_scene_sounds}, {"second_sound", test_second_sound}, {"lean", test_lean}, {"cores", test_cores}, {"random_mod", test_random_mod}, {"presets", test_presets}, {"words", test_words}, {"settings_work", test_settings_work}, {"user_files", test_user_files}, {"tails_and_saving", test_tails_and_saving}, {"envelopes", test_envelopes}, {"flow", test_flow}, {"steps", test_steps}, {"apx", test_apx}, {"button_pass", test_button_pass}, {"modules", test_modules}, {"default_project", test_default_project}};
  std::vector<std::string> want(argv + 1, argv + argc);
  if (want == std::vector<std::string>{"--list"}) {  // what tests/run.py hands out. The screens are in pieces, because they take as long as the rest together
    for (const auto& [name, go] : some) std::printf("%s\n", name.c_str());
    for (const char* place : {"sound", "effects", "perform", "steps", "scenes", "mix", "record"}) for (const char* id : kScreenEngines) std::printf("screens:%s/%s\n", place, id);
    return 0;
  }
  if (want.empty()) { for (const auto& [name, go] : some) want.push_back(name); want.push_back("screens"); }  // everything, one after another
  bool screens = false;  // or only these: magpie-tests steps screens:steps screens:steps/strike
  for (const std::string& a : want) {
    if (a.rfind("screens", 0) == 0) {
      screens = true;
      if (a.size() > 8) { const std::string place = a.substr(8); const size_t cut = place.find('/'); g_screens.insert(place.substr(0, cut)); if (cut != std::string::npos) g_screen_engines.insert(place.substr(cut + 1)); }
      continue;
    }
    const auto it = some.find(a);
    if (it == some.end()) { std::printf("no test called %s\n", a.c_str()); return 2; }
    std::printf("%s\n", a.c_str());
    it->second();
  }
  if (screens) { std::printf("screens"); for (const auto& x : g_screens) std::printf(" %s", x.c_str()); std::printf("\n"); test_screens(); }
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
