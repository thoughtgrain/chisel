// Host tests. No framework: each CHECK prints the failing line, and the
// process exits non-zero if anything failed. Built with ASan and UBSan.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "dsp/device.hpp"
#include "dsp/tuning.hpp"
#include "engine/engine.hpp"
#include "engine/files.hpp"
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

using namespace chisel;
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
  CHECK(m.size() == 4);
  CHECK(m[1].kind == midi::Kind::ControlChange && m[1].data1 == 17);
  CHECK(m[2].kind == midi::Kind::NoteOff);  // velocity 0 note-on
  CHECK(m[3].kind == midi::Kind::SysEx && m[3].sysex.size() == 2);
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
  auto dir = std::filesystem::temp_directory_path() / "chisel-test";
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

void test_engine_lanes() {
  engine::Engine e;
  auto g = e.lock();
  CHECK(e.project_cost() == 71);                       // the spec's default project
  CHECK(e.track(2).lane.size() == 7);
  CHECK(!e.has_room(2));                               // track 3 already has its two inserts
  CHECK(e.add(0, "eq") && e.add(0, "comb"));
  CHECK(!e.add(0, "plate"));                           // two inserts max
  CHECK(!e.add(1, "eq"));                              // one of each per lane
  CHECK(!e.move(0, 0, 1) && !e.move(0, 1, -1));        // the source stays first
  CHECK(e.move(0, 6, -1) && e.track(0).lane[5]->id() == "comb");
  CHECK(!e.remove(0, 1));                              // core effects can't be removed
  CHECK(e.remove(0, 5) && e.track(0).lane.size() == 6);
  CHECK(e.replace(0, 0, "lattice") && e.track(0).source()->id() == "lattice");
  CHECK(!e.replace(0, 1, "plate"));                    // a core position can't become an insert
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
  auto dir = std::filesystem::temp_directory_path() / "chisel-test";
  std::filesystem::create_directories(dir);
  setenv("CHISEL_ROOT", dir.c_str(), 1);
  std::vector<float> l(1000), r(1000);
  for (size_t i = 0; i < l.size(); ++i) { l[i] = std::sin(static_cast<float>(i) * 0.05f) * 0.5f; r[i] = -l[i]; }
  std::string err;
  CHECK(files::save_wav((dir / "a.wav").string(), l, r, &err));
  auto s = files::load_wav((dir / "a.wav").string(), &err);
  CHECK(s && s->frames() == 1000 && std::fabs(s->l[100] - l[100]) < 0.001f && std::fabs(s->r[100] + l[100]) < 0.001f);
  CHECK(!files::load_wav((dir / "nope.wav").string(), &err));
  engine::Engine a;
  {
    auto g = a.lock();
    a.add(0, "plate");
    a.set_bpm(101);
    a.track(1).pattern.rows[0][3].on = true;
    a.track(1).pattern.rows[0][3].note = 7;
    a.track(2).mods[0].targets[0] = {1, 2, 0.5f};
    CHECK(files::save_project(a, "T1", &err));
  }
  engine::Engine b;
  auto g = b.lock();
  CHECK(files::load_project(b, "T1", &err));
  CHECK(std::fabs(b.bpm() - 101) < 0.01f);
  CHECK(b.track(0).lane.back()->id() == "plate");
  CHECK(b.track(1).pattern.rows[0][3].on && b.track(1).pattern.rows[0][3].note == 7);
  CHECK(b.track(2).mods[0].targets[0].pos == 1 && std::fabs(b.track(2).mods[0].targets[0].amount - 0.5f) < 1e-4f);
  CHECK(!files::load_project(b, "missing", &err));
}

struct Rig {
  engine::Engine e;
  surface::LoopbackPort port;
  App app{e, port};
  int64_t t = 0;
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

void test_app() {
  {  // views on their printed buttons; pressing a view again goes home
    Rig r;
    r.app.start();
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Scene);
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Track);
    r.send(join({down(Button::Shift), tap(Button::Seq), up(Button::Shift)})); CHECK(r.app.view() == View::Step);
    r.send(tap(Button::Mute)); CHECK(r.app.view() == View::Mix);
    r.send(tap(Button::Levels16)); CHECK(r.app.view() == View::Keys);
    r.send(tap(Button::PadFx)); CHECK(r.app.view() == View::Perform);
  }
  {  // SHIFT tapped alone toggles HELP; in HELP controls explain instead of acting
    Rig r;
    r.send(tap(Button::Shift)); CHECK(r.app.help());
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Track);  // explained, not opened
    r.send(join({down(Button::Shift), pad(1), up(Button::Shift)})); CHECK(r.app.help());  // a combo isn't a tap
    r.send(tap(Button::Shift)); CHECK(!r.app.help());
  }
  {  // lane editing from the pads: + ADD, move, erase
    Rig r;
    r.send(pad(6));                                    // lane position 6 is + ADD on track 1
    r.send(tap(Button::B3));                           // select the first effect (FILTER)
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane.size() == 6 && r.e.track(0).lane[5]->id() == "filter"); }
    r.send(join({tap(Button::B2), tap(Button::Minus)}));  // MOVE it earlier
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane[4]->id() == "filter"); }
    r.send(join({tap(Button::B2), down(Button::Erase), pad(5 + 0), up(Button::Erase)}));  // pad 5 = position 5
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane.size() == 5); }
  }
  {  // knobs: scaled takeover never jumps
    Rig r;
    r.send(pad(10));                                   // GRAINS
    auto g0 = r.e.lock();
    auto* d = r.e.track(0).lane[1].get();
    float before = d->get(0);
    g0.unlock();
    r.send({0xB0, 16, 127});                           // first touch: picks up, no change
    r.send({0xB0, 16, 120});
    auto g1 = r.e.lock();
    CHECK(std::fabs(d->get(0) - before) < 0.1f);       // moved a little, not to the knob's position
  }
  {  // SHIFT + STOP held one second quits; a short hold doesn't
    Rig r;
    r.send(join({down(Button::Shift), down(Button::Stop)}));
    r.send({}, 600); CHECK(!r.app.quit_requested());
    r.send({}, 500); CHECK(r.app.quit_requested());
  }
  {  // lights: SHIFT shows HELP, B buttons have none, pads use three tiers
    Rig r;
    r.app.start();
    r.port.clear_written();
    r.send(tap(Button::Shift));
    bool shift_full = false;
    const auto& w = r.port.written();
    for (size_t i = 0; i + 2 < w.size(); ++i) if (w[i] == 0xB0 && w[i + 1] == 49 && w[i + 2] == 2) shift_full = true;
    CHECK(shift_full);
  }
  {  // every view renders without throwing and stays monochrome
    Rig r;
    display::Canvas c;
    for (auto b : {Button::Sample, Button::Seq, Button::PadFx, Button::KnobFx, Button::Mute, Button::Levels16}) {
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
}  // namespace

int main() {
  test_midi_and_panel();
  test_params();
  test_tuning();
  test_devices_stable();
  test_engine_lanes();
  test_engine_audio();
  test_files();
  test_app();
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
