// Host simulator: drives the real App and Engine with a scripted session,
// renders a PNG of the screen at each step, logs the MIDI CHISEL sends to the
// panel, and writes the audio it made to session.wav. No hardware needed.
//
//   build/host/chisel-sim OUT_DIR
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "dsp/sources.hpp"
#include "engine/engine.hpp"
#include "engine/files.hpp"
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/surface.hpp"
#include "ui/app.hpp"
#include "ui/screen.hpp"

using chisel::surface::Button;

namespace {
std::vector<uint8_t> btn(Button b, bool down) {
  uint8_t n = chisel::surface::info(b).note;
  return down ? std::vector<uint8_t>{0x90, n, 0x7F} : std::vector<uint8_t>{0x80, n, 0x00};
}
std::vector<uint8_t> press(Button b) { auto v = btn(b, true); auto u = btn(b, false); v.insert(v.end(), u.begin(), u.end()); return v; }
std::vector<uint8_t> pad(int p, int vel = 100, bool release = true) {
  uint8_t n = chisel::surface::kPadNotes[static_cast<size_t>(p - 1)];
  std::vector<uint8_t> v{0x99, n, static_cast<uint8_t>(vel)};
  if (release) v.insert(v.end(), {0x89, n, 0});
  return v;
}
std::vector<uint8_t> cc(int c, int v) { return {0xB0, static_cast<uint8_t>(c), static_cast<uint8_t>(v)}; }
std::vector<uint8_t> cat(std::vector<std::vector<uint8_t>> parts) {
  std::vector<uint8_t> v;
  for (auto& p : parts) v.insert(v.end(), p.begin(), p.end());
  return v;
}
struct Step {
  std::string name; std::vector<uint8_t> bytes; double seconds = 0.4;
  std::function<void(chisel::engine::Engine&)> pre = nullptr;  // set up state first (engine locked)
};
}  // namespace

// Device tour: every source, core effect and insert on track 1, with notes
// playing through it, one screen each. Other tracks are silenced and their
// cores bypassed so the budget never blocks an insert.
int run_tour(const std::filesystem::path& out) {
  namespace P = chisel::params;
  std::filesystem::create_directories(out / "sd/CHISEL/samples");
  setenv("CHISEL_ROOT", (out / "sd").c_str(), 1);
  chisel::dsp::enable_flush_to_zero();
  chisel::engine::Engine engine;
  chisel::surface::LoopbackPort port;
  chisel::App app(engine, port); app.guard(false);
  int64_t t_ms = 0, samples = 0;
  chisel::midi::Parser parser([&](const chisel::midi::Message& m) {
    if (auto e = chisel::surface::decode(m)) app.handle(*e, t_ms);
  });
  app.start();
  {
    auto g = engine.lock();
    for (int t = 0; t < chisel::engine::kTracks; ++t) {
      auto& tr = engine.track(t);
      tr.pattern = chisel::engine::Pattern{};
      if (t > 0) for (size_t i = 1; i < tr.bypass.size(); ++i) tr.bypass[i] = true;
    }
  }
  std::vector<float> wav_l, wav_r;
  float l[chisel::dsp::kBlock], r[chisel::dsp::kBlock];
  chisel::display::Canvas canvas;
  // A short phrase: drum voices for STRIKE, a minor arpeggio for the rest.
  const int drums[8] = {36, 38, 42, 36, 39, 42, 37, 46};
  const int tune[8] = {48, 55, 60, 63, 67, 63, 60, 55};
  auto play = [&](double seconds, bool is_drums) {
    const int periods = static_cast<int>(seconds * chisel::dsp::kSr / chisel::dsp::kBlock);
    const int per_note = static_cast<int>(0.18 * chisel::dsp::kSr / chisel::dsp::kBlock);
    int last = -1;
    for (int k = 0; k < periods; ++k) {
      if (k % per_note == 0) {
        int i = (k / per_note) % 8;
        auto g = engine.lock();
        if (last >= 0) engine.note_off(0, last);
        last = is_drums ? drums[i] : tune[i];
        engine.note_on(0, last, 0.6f + 0.05f * static_cast<float>(i % 4));
      }
      engine.render(l, r, nullptr, nullptr, chisel::dsp::kBlock);
      wav_l.insert(wav_l.end(), l, l + chisel::dsp::kBlock);
      wav_r.insert(wav_r.end(), r, r + chisel::dsp::kBlock);
      samples += chisel::dsp::kBlock;
      t_ms = static_cast<int64_t>(samples * 1000 / 44100);
      if (k % 17 == 0) app.tick(t_ms);
    }
    auto g = engine.lock();
    if (last >= 0) engine.note_off(0, last);
  };
  auto focus = [&](int pos) {  // track 1, Track view, then the lane slot (pads 9-12 = slots 0-3, 5-7 = 4-6)
    auto pad_for = [](int p) { return p <= 3 ? 9 + p : 1 + p; };
    parser.feed(cat({press(Button::Sample), pad(13), pad(pad_for(pos == 1 ? 2 : 1)), pad(pad_for(pos))}));
  };
  auto shot = [&](int n, const std::string& id) {
    app.tick(t_ms);
    chisel::screen::render(canvas, app.model());
    char name[96];
    std::snprintf(name, sizeof name, "%02d-%s.png", n, id.c_str());
    canvas.save_png((out / name).string());
    std::printf("%-24s pos=%d  %s\n", name, app.pos(), app.overlay().c_str());
  };
  // A few knobs turned so the pictures show the device working rather than at rest
  // (a flat EQ is correct, but it doesn't show what the EQ draws).
  struct Tweak { const char* id; const char* label; float value; };
  static const Tweak kTweaks[] = {
      {"sampler", "START", 0.15f}, {"sampler", "LENGTH", 55}, {"sampler", "LOOP", 1},
      {"filter", "RESO", 60}, {"eq", "LOW", 6}, {"eq", "MID", -5}, {"eq", "HIGH", 3}, {"eq", "LOW CUT", 60},
      {"paraeq", "GAIN 1", 6}, {"paraeq", "GAIN 2", -8}, {"paraeq", "Q 2", 2.0f},
      {"shifter", "RATE", 6}, {"shifter", "DEPTH", 60}, {"crush", "BITS", 4}, {"crush", "RATE", 4000},
  };
  auto tweak = [&](chisel::dsp::Device* dev) {
    for (const auto& t : kTweaks) {
      if (dev->id() != t.id) continue;
      int i = P::param_index(dev->spec(), t.label);
      if (i >= 0) dev->set(i, P::to_norm(dev->spec().params[i], t.value));
    }
  };
  int n = 0;
  parser.feed(press(Button::Play));
  // Sources, with every core effect bypassed so the source is heard and seen alone.
  for (int i = 0; i < P::kDeviceCount; ++i) {
    const auto& d = P::kDevices[i];
    if (d.kind != P::DeviceKind::Source) continue;
    {
      auto g = engine.lock();
      auto& tr = engine.track(0);
      if (!engine.replace(0, 0, d.id)) { std::printf("could not load %s\n", d.id); continue; }
      for (size_t k = 1; k < tr.bypass.size(); ++k) tr.bypass[k] = true;
      tweak(tr.lane[0].get());
    }
    focus(0);
    play(2.4, std::string(d.id) == "strike");
    shot(++n, d.id);
  }
  // Effects run on LATTICE, so there is always something sustained to shape.
  {
    auto g = engine.lock();
    engine.replace(0, 0, "lattice");
  }
  for (int i = 0; i < P::kDeviceCount; ++i) {
    const auto& d = P::kDevices[i];
    if (d.kind != P::DeviceKind::Core) continue;
    int pos = -1;
    {
      auto g = engine.lock();
      auto& tr = engine.track(0);
      for (size_t k = 1; k < tr.lane.size(); ++k) {
        bool me = tr.lane[k]->id() == d.id;
        tr.bypass[k] = !me;
        if (me) pos = static_cast<int>(k);
      }
    }
    if (pos < 0) { std::printf("no %s in the lane\n", d.id); continue; }
    focus(pos);
    play(2.4, false);
    shot(++n, d.id);
  }
  for (int i = 0; i < P::kDeviceCount; ++i) {
    const auto& d = P::kDevices[i];
    if (d.kind != P::DeviceKind::Insert) continue;
    int pos = -1;
    {
      auto g = engine.lock();
      auto& tr = engine.track(0);
      while (engine.insert_count(0) > 0) {
        for (size_t k = tr.lane.size() - 1; k >= 1; --k) if (engine.remove(0, static_cast<int>(k))) break;
      }
      for (size_t k = 1; k < tr.bypass.size(); ++k) tr.bypass[k] = true;
      if (!engine.add(0, d.id)) { std::printf("could not add %s (budget %d)\n", d.id, engine.project_cost()); continue; }
      pos = static_cast<int>(tr.lane.size()) - 1;
      tweak(tr.lane.back().get());
    }
    focus(pos);
    play(2.4, false);
    shot(++n, d.id);
  }
  std::string err;
  chisel::files::save_wav((out / "tour.wav").string(), wav_l, wav_r, &err);
  std::printf("tour: %d screens, %.1f s of audio\n", n, static_cast<double>(wav_l.size()) / 44100.0);
  return 0;
}

// Sequencer tour: STEP view's pages, knob rows and locks, STRIKE and a free-running
// STREAM, live recording, the SEQ modulator, TEMP FADE and list scrolling.
int run_seq(const std::filesystem::path& out) {
  namespace E = chisel::engine;
  std::filesystem::create_directories(out / "sd/CHISEL/samples");
  setenv("CHISEL_ROOT", (out / "sd").c_str(), 1);
  chisel::dsp::enable_flush_to_zero();
  E::Engine engine;
  chisel::surface::LoopbackPort port;
  chisel::App app(engine, port); app.guard(false);
  int64_t t_ms = 0, samples = 0;
  chisel::midi::Parser parser([&](const chisel::midi::Message& m) {
    if (auto e = chisel::surface::decode(m)) app.handle(*e, t_ms);
  });
  app.start();
  auto shift_seq = press(Button::Seq);
  auto hold = [](int p) { uint8_t n = chisel::surface::kPadNotes[static_cast<size_t>(p - 1)]; return std::vector<uint8_t>{0x99, n, 100}; };
  auto lift = [](int p) { uint8_t n = chisel::surface::kPadNotes[static_cast<size_t>(p - 1)]; return std::vector<uint8_t>{0x89, n, 0}; };
  const std::vector<Step> steps = {
      {"01-step-lattice", cat({press(Button::Sample), pad(14), shift_seq, press(Button::Play)}), 1.2, [](E::Engine& e) {
         auto& p = e.track(1).pattern;
         p.length = 32;
         p.rows[0][1].accent = true; p.rows[0][1].on = true;
         p.set_lock(4, 1, 0, -1, 0.8f);  // a lock on an on-step
         p.set_lock(5, 2, 0, -1, 0.3f);  // a trigless lock
         p.rows[0][9].on = true; p.rows[0][9].prob = 50; p.rows[0][9].cond = 5;
       }},
      {"02-step-row2", cat({pad(10), press(Button::Plus)}), 0.6},
      {"03-step-row3-chord", cat({press(Button::Plus), cc(17, 0), cc(17, 110)}), 0.6},
      {"04-step-pattern-row", cat({press(Button::Plus), cc(18, 64), cc(18, 90)}), 0.6},
      {"05-step-page2", press(Button::PadBank), 0.8},
      {"06-lock-hold", cat({press(Button::PadBank), hold(7), cc(100, 0x01), cc(16, 30), cc(16, 100)}), 0.8},
      {"07-lock-release", lift(7), 0.6},
      {"08-step-strike", cat({press(Button::Sample), pad(13), shift_seq, press(Button::B1), press(Button::B1), press(Button::B3)}), 0.8},
      {"09-step-stream", cat({press(Button::Sample), pad(15), shift_seq}), 0.4, [](E::Engine& e) { e.replace(2, 0, "stream"); }},
      {"10-rec-armed", cat({press(Button::Sample), pad(14), press(Button::B3), press(Button::SeqRecord), press(Button::Levels16), pad(1), pad(5), pad(8)}), 1.0},
      {"11-rec-written", cat({press(Button::SeqRecord), shift_seq}), 0.6},
      {"12-mod-seq", cat({press(Button::KnobFx), pad(13)}), 0.8},
      {"13-mod-seq-steps", cat({press(Button::B2), pad(1, 30), pad(2, 70), pad(3, 120), pad(4, 90), pad(5, 20), cc(17, 60)}), 1.0},
      {"14-temp-fade", cat({press(Button::Sample), hold(8), cc(100, 0x01), cc(100, 0x01), cc(100, 0x01)}), 0.3},
      {"15-project-scroll", cat({lift(8), btn(Button::Shift, true), pad(16), btn(Button::Shift, false), cc(20, 127)}), 0.3},
      {"16-resample", cat({press(Button::B1), press(Button::Sample), pad(15), btn(Button::Shift, true), pad(11), pad(11), btn(Button::Shift, false), press(Button::SampleRecord)}), 1.2},
      {"17-step-rows4", cat({press(Button::SampleRecord), press(Button::Sample), pad(13), shift_seq, btn(Button::Shift, true), press(Button::B1), btn(Button::Shift, false)}), 0.8},
      {"18-step-rows1", cat({press(Button::Sample), pad(14), shift_seq, press(Button::B1), press(Button::B1)}), 0.6},
      {"21-zoom-sampler", cat({press(Button::Sample), pad(15), pad(9), press(Button::EncoderPush), press(Button::EncoderPush)}), 0.6,
       [](E::Engine& e) { e.replace(2, 0, "sampler"); auto* d = e.track(2).source(); d->set(chisel::params::param_index(d->spec(), "START"), 0.3f); d->set(chisel::params::param_index(d->spec(), "LENGTH"), 0.2f); }},
      {"22-zoom-stream", cat({pad(10), pad(9), press(Button::EncoderPush), press(Button::EncoderPush), press(Button::EncoderPush)}), 1.0,
       [](E::Engine& e) { e.replace(2, 0, "stream"); }},
      // the arp: held pads on LATTICE, then the same ideas on STRIKE
      {"23-arp-up", cat({press(Button::Sample), pad(14), press(Button::Levels16), press(Button::NoteRepeat), press(Button::B3), pad(1, 110, false), pad(3, 100, false), pad(5, 95, false)}), 1.6,
       [](E::Engine& e) { auto& a = e.track(1).arp; a = E::Arp{}; a.mode = 0; a.octaves = 2; a.rate = 2; e.track(1).pattern = E::Pattern{}; }},
      {"24-arp-chords", press(Button::Plus), 1.6, [](E::Engine& e) { auto& a = e.track(1).arp; a.mode = 2; a.chord = 8; a.repeat = 2; a.gate = 30; a.rate = 4; }},
      {"25-arp-euclid", press(Button::Plus), 1.8, [](E::Engine& e) { auto& a = e.track(1).arp; a.chord = 0; a.repeat = 1; a.rate = 2; a.mode = 5; a.octaves = 3; a.hits = 5; a.steps = 13; a.rotate = 2; a.mutate = 30; }},
      {"26-arp-generative", press(Button::Plus), 2.2, [](E::Engine& e) { auto& a = e.track(1).arp; a.mode = 4; a.prob = 75; a.random = 40; a.jump = 30; a.loop = 3; a.humanize = 30; }},
      {"27-arp-drums", cat({lift(1), lift(3), lift(5), press(Button::Sample), pad(13), press(Button::Levels16), press(Button::NoteRepeat),
                           pad(1, 120, false), pad(3, 100, false), pad(6, 90, false), pad(7, 80, false)}), 2.0,
       [](E::Engine& e) { auto& a = e.track(0).arp; a = E::Arp{}; a.mode = 4; a.random = 30; a.jump = 25; a.hits = 7; a.steps = 16; a.loop = 4; e.track(0).pattern = E::Pattern{}; }},
      {"28-keys-arp-on", cat({press(Button::B3)}), 0.8},
      {"29-looper-free-rec", cat({press(Button::B3), press(Button::Sample), pad(15), pad(10), pad(9), press(Button::SampleRecord)}), 3.2,
       [](E::Engine& e) {
         e.replace(2, 0, "looper");
         auto* d = e.track(2).source();
         d->set_sample(nullptr);
         e.track(2).rec_from = 2;  // record track 2's arp
         auto pi = [&](const char* l) { return chisel::params::param_index(d->spec(), l); };
         d->set(pi("TAPE"), chisel::params::to_norm(d->spec().params[pi("TAPE")], 360));
         d->set(pi("LENGTH"), 1.0f);  // FREE
       }},
      {"30-looper-free-set", press(Button::SampleRecord), 1.0},
      // GEN: T-1-style rules per track, on STEP view's B2 page
      {"31-gen-rhythm", cat({press(Button::Sample), pad(14), shift_seq, press(Button::B2)}), 2.0, [](E::Engine& e) {
         for (int t = 0; t < 4; ++t) e.track(t).arp.on = false;
         auto& g = e.track(1).gen; g = E::Gen{};
         g.v[0] = E::kGenReplace; g.v[1] = 16; g.v[2] = 7; g.v[3] = 2; g.v[5] = 6; g.v[6] = 3; g.v[8] = 1; g.v[10] = 2; g.v[11] = 2;
         e.track(1).pattern = E::Pattern{};
       }},
      {"32-gen-melody", cat({press(Button::Plus), press(Button::Plus)}), 2.0, [](E::Engine& e) { auto& g = e.track(1).gen; g.v[9] = 80; g.v[21] = 20; }},
      {"33-gen-repeats", cat({press(Button::Plus)}), 2.0, [](E::Engine& e) { auto& g = e.track(1).gen; g.v[12] = 3; g.v[13] = 3; g.v[14] = 2; g.v[15] = -40; }},
      {"34-gen-chance", cat({press(Button::Plus), press(Button::Plus)}), 2.0, [](E::Engine& e) { auto& g = e.track(1).gen; g.v[20] = 80; g.v[22] = 40; g.v[23] = 3; }},
      {"35-gen-lock", cat({press(Button::Minus), press(Button::Minus), press(Button::Minus), press(Button::Minus), hold(4), cc(18, 20), cc(18, 100)}), 0.6},
      {"36-gen-join-grid", cat({lift(4), press(Button::B2)}), 1.2, [](E::Engine& e) {
         e.track(1).gen.v[0] = E::kGenJoin;
         auto& p = e.track(1).pattern;
         p.rows[0][0].on = true; p.rows[0][8].on = true;
       }},
      {"37-gen-drums", cat({press(Button::Sample), pad(13), shift_seq, press(Button::B2)}), 2.0, [](E::Engine& e) {
         auto& g = e.track(0).gen; g = E::Gen{};
         g.v[0] = E::kGenJoin; g.v[1] = 12; g.v[2] = 5; g.v[8] = 1; g.v[10] = 7; g.v[17] = 80; g.v[22] = 30;
       }},
      {"38-gen-print-hold", btn(Button::Shift, true), 0.3},
      {"39-gen-printed", cat({press(Button::B3), press(Button::B1), btn(Button::Shift, false)}), 1.8},
      {"40-catch", cat({press(Button::Sample), pad(10), cc(16, 127), cc(16, 115)}), 0.4, [](E::Engine& e) { e.track(0).lane[1]->set(0, 0.3f); }},
  };
  std::vector<float> wav_l, wav_r;
  float l[chisel::dsp::kBlock], r[chisel::dsp::kBlock];
  chisel::display::Canvas canvas;
  for (const auto& s : steps) {
    if (s.pre) { auto g = engine.lock(); s.pre(engine); }
    parser.feed(s.bytes);
    const int periods = static_cast<int>(s.seconds * chisel::dsp::kSr / chisel::dsp::kBlock);
    for (int k = 0; k < periods; ++k) {
      engine.render(l, r, nullptr, nullptr, chisel::dsp::kBlock);
      wav_l.insert(wav_l.end(), l, l + chisel::dsp::kBlock);
      wav_r.insert(wav_r.end(), r, r + chisel::dsp::kBlock);
      samples += chisel::dsp::kBlock;
      t_ms = static_cast<int64_t>(samples * 1000 / 44100);
      if (k % 17 == 0) app.tick(t_ms);
    }
    app.tick(t_ms);
    chisel::screen::render(canvas, app.model());
    canvas.save_png((out / (s.name + ".png")).string());
    std::printf("%-22s view=%d track=%d  %s\n", s.name.c_str(), static_cast<int>(app.view()), app.track(), app.overlay().c_str());
  }
  std::string err;
  chisel::files::save_wav((out / "seq.wav").string(), wav_l, wav_r, &err);
  return 0;
}


// Getting started: a first session from the default project, one screen per step,
// for docs/00-getting-started.md. Every step is real panel input into the real App.
int run_guide(const std::filesystem::path& out) {
  namespace E = chisel::engine;
  std::filesystem::create_directories(out / "sd/CHISEL/samples");
  setenv("CHISEL_ROOT", (out / "sd").c_str(), 1);
  chisel::dsp::enable_flush_to_zero();
  {  // a two-bar break on the card, so BROWSE has something to load
    const int n = static_cast<int>(chisel::dsp::kSr * 4);
    std::vector<float> l(static_cast<size_t>(n)), r(static_cast<size_t>(n));
    uint32_t seed = 1;
    const int step = n / 16;
    const int kick[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0}, snare[16] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1};
    for (int i = 0; i < n; ++i) {
      const int st = i / step, k = i % step;
      const float t = static_cast<float>(k) / chisel::dsp::kSr;
      seed = seed * 1664525u + 1013904223u;
      const float noise = static_cast<float>(seed >> 9) / 4194304.0f - 1.0f;
      float v = 0.08f * noise * std::exp(-t * 60.0f);  // hats on every step
      if (kick[st]) v += 0.8f * std::sin(6.2832f * (50.0f + 90.0f * std::exp(-t * 30.0f)) * t) * std::exp(-t * 8.0f);
      if (snare[st]) v += 0.5f * noise * std::exp(-t * 18.0f);
      l[static_cast<size_t>(i)] = r[static_cast<size_t>(i)] = std::clamp(v, -1.0f, 1.0f);
    }
    std::string err;
    chisel::files::save_wav((out / "sd/CHISEL/samples/break.wav").string(), l, r, &err);
  }
  E::Engine engine;
  chisel::surface::LoopbackPort port;
  chisel::App app(engine, port); app.guard(false);
  int64_t t_ms = 0, samples = 0;
  chisel::midi::Parser parser([&](const chisel::midi::Message& m) {
    if (auto e = chisel::surface::decode(m)) app.handle(*e, t_ms);
  });
  app.start();
  float l[chisel::dsp::kBlock], r[chisel::dsp::kBlock];
  chisel::display::Canvas canvas;
  auto feed = [&](const std::vector<uint8_t>& b) { parser.feed(b); };
  auto run = [&](double seconds) {
    const int periods = static_cast<int>(seconds * chisel::dsp::kSr / chisel::dsp::kBlock);
    for (int k = 0; k < periods; ++k) {
      engine.render(l, r, nullptr, nullptr, chisel::dsp::kBlock);
      samples += chisel::dsp::kBlock;
      t_ms = static_cast<int64_t>(samples * 1000 / 44100);
      if (k % 17 == 0) app.tick(t_ms);
    }
  };
  int n = 0;
  auto shot = [&](const std::string& id) {
    app.tick(t_ms);
    chisel::screen::render(canvas, app.model());
    char name[96];
    if (id[0] == '+') std::snprintf(name, sizeof name, "flow-%s.png", id.c_str() + 1);  // beside the walkthrough, not numbered in it
    else std::snprintf(name, sizeof name, "start-%02d-%s.png", ++n, id.c_str());
    canvas.save_png((out / name).string());
    std::printf("%-28s view=%d track=%d  %s\n", name, static_cast<int>(app.view()), app.track(), app.overlay().c_str());
  };
  const auto cw = cc(100, 0x01), ccw = cc(100, 0x7F);
  auto pick = [&](const std::string& item) {  // turn the ENCODER to a list item
    auto m = app.model();
    auto it = std::find(m.items.begin(), m.items.end(), item);
    if (it == m.items.end()) { std::printf("guide: no %s in the list\n", item.c_str()); return; }
    int d = static_cast<int>(it - m.items.begin()) - m.index;
    for (; d > 0; --d) feed(cw);
    for (; d < 0; ++d) feed(ccw);
  };
  auto shifted = [&](std::vector<uint8_t> v) { return cat({btn(Button::Shift, true), v, btn(Button::Shift, false)}); };

  auto calm = [&] { run(1.7); };  // let a message fade, when the step isn't about the message
  shot("home");                                                       // SOUND, track 1, STRIKE
  feed(cc(18, 30)); for (int v = 34; v <= 74; v += 4) feed(cc(18, static_cast<uint8_t>(v)));
  calm(); shot("turn");                                               // TUNE moves from where it is; the marker is the knob
  for (int v = 70; v >= 0; v -= 5) feed(cc(18, static_cast<uint8_t>(v)));
  for (int v = 4; v <= 84; v += 4) feed(cc(18, static_cast<uint8_t>(v)));
  calm(); shot("met");                                                // they met, and it follows
  feed(btn(Button::Shift, true)); shot("shift-row"); feed(btn(Button::Shift, false));
  feed(press(Button::Play)); calm(); shot("play");                    // the beat
  feed(press(Button::PadBank)); calm(); shot("empty-track");          // track 2 is empty
  feed(press(Button::EncoderPush)); shot("engine-list");
  pick("LATTICE"); shot("pick-lattice");
  feed(press(Button::EncoderPush));
  feed(pad(1, 110)); run(0.3); feed(pad(5, 90)); run(0.3); feed(pad(3, 100)); calm();
  shot("lattice");
  feed(shifted(press(Button::B3))); for (int k = 0; k < 4; ++k) feed(cw); feed(pad(5, 100)); calm(); shot("presets");  // each one plays as it's passed
  feed(press(Button::B1)); calm();
  feed(press(Button::B1)); calm(); feed(std::vector<uint8_t>{0x99, chisel::surface::kPadNotes[0], 100}); run(1.3); shot("touch");  // held: it grows into a pad
  feed(std::vector<uint8_t>{0x89, chisel::surface::kPadNotes[0], 0}); run(0.6);
  feed(press(Button::B1)); for (int v : {0, 127, 52}) feed(cc(16, static_cast<uint8_t>(v)));  // 2ND: a glitchy pad joins a held note
  calm(); feed(std::vector<uint8_t>{0x99, chisel::surface::kPadNotes[0], 100}); run(0.9); shot("second");
  feed(std::vector<uint8_t>{0x89, chisel::surface::kPadNotes[0], 0}); run(0.6);
  for (int v : {52, 0}) feed(cc(16, static_cast<uint8_t>(v)));
  auto lean = [&](int v) { feed({0xA9, chisel::surface::kPadNotes[4], static_cast<uint8_t>(v)}); };
  feed(press(Button::B1)); for (int v = 0; v <= 112; v += 8) feed(cc(16, static_cast<uint8_t>(v)));  // LEAN: leaning opens the filter
  calm(); feed(std::vector<uint8_t>{0x99, chisel::surface::kPadNotes[4], 100}); for (int v = 0; v <= 90; v += 10) { lean(v); run(0.05); } run(0.4); shot("lean");
  feed(std::vector<uint8_t>{0x89, chisel::surface::kPadNotes[4], 0}); run(0.4); feed(shifted(press(Button::Minus))); calm();
  feed(press(Button::B1)); for (int v = 112; v >= 0; v -= 8) feed(cc(16, static_cast<uint8_t>(v)));
  for (int v : {40, 80, 109}) feed(cc(16, static_cast<uint8_t>(v)));  // ENVELOPE: a bell
  feed(pad(5, 100)); calm(); feed(pad(5, 100)); run(0.05); shot("envelope");
  for (int v : {80, 40, 0}) feed(cc(16, static_cast<uint8_t>(v)));
  for (int k = 0; k < 4; ++k) feed(press(Button::B2));
  run(1.0);
  feed(press(Button::KnobFx)); calm(); shot("effects");               // the chain, all off
  for (int i = 0; i < 3; ++i) feed(cw);
  feed(press(Button::B3)); run(0.3); shot("echo-on");
  feed(cw); calm(); shot("add");                                       // + ADD
  feed(press(Button::EncoderPush)); pick("CHORUS"); shot("add-list");
  feed(press(Button::EncoderPush)); run(2.5); shot("chorus");
  feed(btn(Button::B2, true)); feed(cc(16, 40)); feed(cc(16, 100)); run(0.1);
  shot("map"); feed(btn(Button::B2, false));                          // hold B2 + turn K1: map △
  feed(press(Button::B2)); calm(); shot("mods");                       // the modulator, moving
  feed(press(Button::B2));
  feed(press(Button::PadBank)); feed(press(Button::Sample)); calm(); feed(press(Button::EncoderPush));
  pick("SAMPLER"); feed(press(Button::EncoderPush)); calm(); shot("sampler");
  feed(press(Button::SampleSelect)); pick("break.wav"); run(2.5); shot("browse");
  feed(press(Button::EncoderPush)); feed(pad(1, 110)); run(0.4); shot("break");
  calm(); feed(btn(Button::PadBank, true)); feed(ccw); feed(btn(Button::PadBank, false)); run(0.1); shot("pad-bank");  // track 2, from anywhere
  feed(press(Button::Seq));
  for (int s : {0, 4, 4, 3}) { for (int i = 0; i < s; ++i) feed(cw); feed(press(Button::EncoderPush)); }
  run(1.5); shot("steps");                                            // four steps, no pads
  feed(btn(Button::EncoderPush, true)); feed(cc(17, 30)); feed(cc(17, 110)); run(0.05);
  shot("lock"); feed(btn(Button::EncoderPush, false));                // a lock on that step
  feed(shifted(press(Button::Seq))); calm(); shot("step-edit"); feed(press(Button::Seq));  // one step in detail
  {  // the same screen, further in
    auto on = [&](int p) { feed(std::vector<uint8_t>{0x99, chisel::surface::kPadNotes[static_cast<size_t>(p - 1)], 100}); };
    auto off = [&](int p) { feed(std::vector<uint8_t>{0x89, chisel::surface::kPadNotes[static_cast<size_t>(p - 1)], 0}); };
    feed(cat({btn(Button::Erase, true), press(Button::Seq), btn(Button::Erase, false)}));
    feed(press(Button::Stop)); for (int k = 0; k < 20; ++k) feed(ccw);
    feed(press(Button::SeqRecord)); calm();
    on(1); on(3); on(5); for (int k = 0; k < 3; ++k) feed(cw); run(0.4); shot("+write"); off(1); off(3); off(5); run(0.3);
    for (int root : {2, 3, 1}) { on(root); on(root + 2); on(root + 4); run(0.3); off(root); off(root + 2); off(root + 4); run(0.3); }
    calm(); shot("+written"); feed(press(Button::SeqRecord)); calm();
    for (int p : {1, 5, 9, 13}) { on(p); feed(cc(17, 64)); feed(cc(17, static_cast<uint8_t>(40 + p * 5))); run(0.1); off(p); }
    calm(); shot("+sound");
    on(5); run(0.3); shot("+hold"); off(5); calm();
    feed(press(Button::B3)); calm(); shot("+note");
    feed(press(Button::B3)); calm(); for (int k = 0; k < 4; ++k) feed(cw); feed(cc(17, 90)); feed(cc(17, 120)); calm(); shot("+values");
    feed(press(Button::B3)); feed(press(Button::Sample)); calm();
    feed(shifted(press(Button::B2))); feed(cc(17, 60)); feed(cc(17, 90)); calm(); shot("+map"); feed(press(Button::B2)); calm(); shot("+marks");
    feed(btn(Button::Erase, true)); run(0.1); shot("+erase"); feed(btn(Button::Erase, false)); feed(press(Button::Play));
  }
  feed(press(Button::Sample)); run(6); feed(press(Button::Loop)); feed(press(Button::Loop)); run(0.2); shot("press");  // onto the tape
  run(3); shot("tape");
  feed(press(Button::Seq)); feed(press(Button::Seq)); calm(); feed(cw); feed(press(Button::EncoderPush)); run(0.2); shot("scene");
  feed(press(Button::B1)); feed(pad(1)); feed(pad(2)); calm(); shot("song"); feed(press(Button::B1)); run(0.2);
  feed(press(Button::Mute)); calm(); shot("mix");
  feed(shifted(press(Button::EncoderPush))); shot("menu");
  feed(press(Button::EncoderPush)); feed(cc(17, 64)); shot("help");   // HELP: what K2 does here
  feed(shifted(press(Button::EncoderPush))); calm();
  feed(shifted(pad(16))); shot("project");
  feed(press(Button::EncoderPush)); run(0.1); shot("saved");
  return 0;
}

// TOUCH and TAPE, to hear and to see: WAVs and screens from real panel input, pressure
// included. Prints where in each file every example starts.
std::vector<uint8_t> join_shift(Button b) { return cat({btn(Button::Shift, true), press(b), btn(Button::Shift, false)}); }

int run_touch(const std::filesystem::path& out) {
  namespace E = chisel::engine;
  namespace D = chisel::dsp;
  std::filesystem::create_directories(out / "sd/CHISEL/samples");
  setenv("CHISEL_ROOT", (out / "sd").c_str(), 1);
  D::enable_flush_to_zero();
  struct Session {
    E::Engine e;
    chisel::surface::LoopbackPort port;
    chisel::App app{e, port};
    bool unguarded = (app.guard(false), true);
    int64_t t_ms = 0, samples = 0;
    std::vector<float> wl, wr;
    chisel::midi::Parser parser{[this](const chisel::midi::Message& m) { if (auto ev = chisel::surface::decode(m)) app.handle(*ev, t_ms); }};
    Session() { app.start(); }
    void feed(const std::vector<uint8_t>& b) { parser.feed(b); }
    void run(double secs, const std::function<void(double)>& each = {}) {
      float l[D::kBlock], r[D::kBlock];
      const int n = static_cast<int>(secs * D::kSr / D::kBlock);
      for (int k = 0; k < n; ++k) {
        if (each && k % 4 == 0) each(static_cast<double>(k) / n);
        e.render(l, r, nullptr, nullptr, D::kBlock);
        wl.insert(wl.end(), l, l + D::kBlock); wr.insert(wr.end(), r, r + D::kBlock);
        samples += D::kBlock; t_ms = samples * 1000 / 44100;
        if (k % 17 == 0) app.tick(t_ms);
      }
    }
    void down(int p, int vel) { feed({0x99, chisel::surface::kPadNotes[p - 1], static_cast<uint8_t>(vel)}); }
    void press(int p, double x) { feed({0xA9, chisel::surface::kPadNotes[p - 1], static_cast<uint8_t>(std::clamp(x, 0.0, 1.0) * 127)}); }
    void up(int p) { feed({0x89, chisel::surface::kPadNotes[p - 1], 0}); }
    D::Device& src(int t) { return *e.track(t).source(); }
  };
  auto save = [&](Session& s, const char* name) { std::string err; chisel::files::save_wav((out / name).string(), s.wl, s.wr, &err); };
  auto mark = [&](Session& s, const char* what) { std::printf("  %5.1f s  %s\n", static_cast<double>(s.samples) / 44100, what); };
  int shots = 0;
  auto shot = [&](Session& s, const char* id) {
    s.app.tick(s.t_ms);
    chisel::display::Canvas c;
    chisel::screen::render(c, s.app.model());
    char n[64]; std::snprintf(n, sizeof n, "touch-%02d-%s.png", ++shots, id);
    c.save_png((out / n).string());
  };
  auto set_drum = [](Session& s, int voice, int model, int count, float decay_ms) {
    auto& d = static_cast<D::Strike&>(s.src(0));
    d.select(voice);
    d.set(1, count > 1 ? static_cast<float>(model) / static_cast<float>(count - 1) : 0);
    const int di = chisel::params::param_index(d.spec(), "DECAY");
    d.set(di, chisel::params::to_norm(d.spec().params[di], decay_ms));
  };
  {
    std::printf("1-drums.wav\n");
    Session s;
    { auto g = s.e.lock(); set_drum(s, 7, 1, 4, 900); set_drum(s, 0, 2, 4, 700); set_drum(s, 2, 2, 3, 500); set_drum(s, 5, 0, 3, 900); set_drum(s, 1, 0, 4, 220); }
    auto hit = [&](int p, int vel, double hold, double rest, const std::function<double(double)>& lean = {}) {
      s.down(p, vel);
      s.run(hold, [&](double x) { s.press(p, lean ? lean(x) : 0.3); });
      s.up(p); s.run(rest);
    };
    s.feed(press(Button::B1));  // TOUCH
    mark(s, "cowbell: tapped twice, it rings"); hit(8, 100, 0.03, 0.9); hit(8, 100, 0.03, 0.9);
    mark(s, "cowbell: held twice, a hand stops it");
    s.down(8, 100); s.run(0.3); shot(s, "cowbell"); s.run(0.4); s.up(8); s.run(0.2); hit(8, 100, 0.7, 0.4);
    mark(s, "808 kick: tapped, then held (beater stays on the head)"); hit(1, 110, 0.03, 1.2); hit(1, 110, 0.8, 0.5);
    mark(s, "snare: soft tap, hard tap"); hit(2, 30, 0.03, 0.6); hit(2, 127, 0.03, 0.8);
    mark(s, "snare: held and leaned on, a press roll that swells");
    s.down(2, 80); s.run(1.2, [&](double x) { s.press(2, 0.15 + 0.4 * x); }); shot(s, "snare-roll"); s.run(1.2, [&](double x) { s.press(2, 0.55 + 0.45 * x); }); s.up(2); s.run(0.6);
    { auto g = s.e.lock(); set_drum(s, 1, 3, 4, 300); }
    mark(s, "snare, BRUSH: held, the brush circles the head"); hit(2, 70, 2.6, 0.5, [](double x) { return 0.3 + 0.5 * x; });
    mark(s, "conga: tapped, then leaned on (shorter, and it bends up)"); hit(3, 100, 0.03, 0.8); hit(3, 100, 0.7, 0.4, [](double x) { return x * 1.4; });
    mark(s, "rim: held, the stick bounces"); hit(4, 100, 1.5, 0.4, [](double) { return 0.0; });
    mark(s, "open hat: tapped, then grabbed"); hit(6, 100, 0.03, 1.2); hit(6, 100, 0.5, 0.5);
    mark(s, "clap: held, more hands join in"); hit(7, 100, 1.6, 0.8, [](double x) { return 0.3 + 0.7 * x; });
    save(s, "1-drums.wav");
  }
  const auto phrase = [&](Session& s) {  // the same playing each time: three taps, then a held chord
    for (int p : {1, 7, 12}) { s.down(p, 100); s.run(0.09); s.up(p); s.run(0.36); }
    for (int p : {1, 7, 12}) s.down(p, 90);
    s.run(3.6);
    for (int p : {1, 7, 12}) s.up(p);
    s.run(1.6);
  };
  auto synth = [&](const char* id) { auto s = std::make_unique<Session>(); { auto g = s->e.lock(); s->e.replace(0, 0, id); } return s; };
  auto touch = [](Session& s, int k, float x) { auto g = s.e.lock(); s.src(0).touch_set(k, x); };
  {
    std::printf("2-before-and-after.wav  (LATTICE FM: three taps, then a chord held 3.6 s)\n");
    auto s = synth("lattice");
    { auto g = s->e.lock(); s->src(0).touch.fill(0); }
    mark(*s, "before: every setting of TOUCH at 0"); phrase(*s);
    { auto g = s->e.lock(); s->src(0).touch = D::make_device("lattice")->touch; }
    mark(*s, "after: the same playing, INTO PAD"); phrase(*s);
    save(*s, "2-before-and-after.wav");
  }
  {
    std::printf("3-lattice-into.wav  (one held note a time, each INTO something else)\n");
    auto s = synth("lattice");
    s->feed(press(Button::B1));
    touch(*s, D::kHold, 0.9f); touch(*s, D::kTime, 0.55f);
    for (int k = 0; k < D::kIntoCount; ++k) {
      touch(*s, D::kInto, D::pick_at(k, D::kIntoCount));
      mark(*s, D::kIntoNames[k]);
      s->down(1, 100); s->down(8, 90); s->run(1.4);
      if (k == D::kIntoPad || k == D::kIntoSwell || k == D::kIntoGrowl) shot(*s, D::kIntoNames[k]);
      s->run(1.6); s->up(1); s->up(8); s->run(0.9);
    }
    save(*s, "3-lattice-into.wav");
  }
  {
    std::printf("4-force-and-pressure.wav\n");
    auto s = synth("wavetable");
    mark(*s, "WAVETABLE: four taps, soft to hard");
    for (int v : {25, 60, 95, 127}) { s->down(5, v); s->run(0.12); s->up(5); s->run(0.45); }
    mark(*s, "WAVETABLE INTO BRIGHT: one note, leaned on twice (pressure alone, HOLD at 0)");
    touch(*s, D::kHold, 0);
    s->down(1, 80); s->run(4.0, [&](double x) { s->press(1, 0.5 - 0.5 * std::cos(x * 4 * 3.14159)); }); s->up(1); s->run(1.0);
    { auto g = s->e.lock(); s->e.replace(0, 0, "swarm"); }
    mark(*s, "SWARM: a tap is one voice, holding gathers the swarm");
    s->down(8, 100); s->run(0.09); s->up(8); s->run(0.9);
    s->down(8, 100); s->run(3.2); s->up(8); s->run(1.4);
    save(*s, "4-force-and-pressure.wav");
  }
  {
    std::printf("5-tape.wav  (one track, 92 BPM)\n");
    Session s;
    s.feed(press(Button::Play));
    mark(s, "STRIKE plays its steps"); s.run(5.217);
    s.feed(press(Button::Loop)); s.feed(press(Button::Loop)); mark(s, "LOOP twice: pressed. The tape plays, STRIKE is free"); shot(s, "pressed"); s.run(1.2);
    s.feed(press(Button::SampleRecord)); s.run(1.0); shot(s, "tape");
    { auto g = s.e.lock(); s.e.replace(0, 0, "lattice"); s.src(0).touch_set(D::kTime, 0.35f); }
    s.feed(press(Button::Sample)); s.run(0.41);
    { double bar; { auto g = s.e.lock(); bar = 4 - std::fmod(s.e.beat(), 4.0); } s.run(bar * 60 / 92); }
    mark(s, "LATTICE on the same track: played by hand over the tape");
    s.down(1, 100); s.down(8, 80); s.run(2.3); s.up(1); s.up(8); s.run(0.31);
    s.down(4, 100); s.down(12, 80); s.run(1.5); s.up(4); s.up(12); s.run(0.2); s.down(9, 90); s.run(0.6); s.up(9); s.run(0.28);
    s.feed(press(Button::Loop)); mark(s, "LOOP again: a second layer"); s.run(1.0);
    s.feed(press(Button::SampleRecord)); s.run(0.8); shot(s, "tape-two");
    s.run(8.6);
    s.feed(press(Button::B2)); mark(s, "LIFT: the second layer comes off"); s.run(5.2);
    save(s, "5-tape.wav");
  }
  auto knob = [](Session& s, int k, double x) { for (int v : {0, 127, static_cast<int>(x * 127)}) s.feed({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(v)}); };
  auto kalimba = [&](Session& s, int t) {  // LATTICE's PLUCK, short and round
    auto g = s.e.lock();
    s.e.replace(t, 0, "lattice");
    auto& d = s.src(t);
    for (auto [label, v] : {std::pair{"MODEL", 3.0f}, {"COLOR", 22.0f}, {"MORPH", 10.0f}, {"DECAY", 900.0f}, {"RELEASE", 700.0f}, {"APX", 0.0f}, {"TUNING", 0.0f}, {"DRIFT", 3.0f}}) {
      const int i = chisel::params::param_index(d.spec(), label);
      d.set(i, chisel::params::to_norm(d.spec().params[i], v));
    }
  };
  {
    std::printf("7-second-sound.wav\n");
    Session s;
    kalimba(s, 0);
    { auto g = s.e.lock(); s.e.track(0).pattern = E::Pattern{}; }
    s.feed(press(Button::B1)); s.feed(press(Button::B1));  // 2ND
    s.run(0.05); s.wl.clear(); s.wr.clear(); s.samples = 0;
    auto tune = [&](double hold) { for (int p : {8, 13, 10}) { s.down(p, 100); s.run(0.08); s.up(p); s.run(0.27); } s.down(5, 105); s.run(hold); };
    knob(s, 0, 2.5 / 6);
    mark(s, "kalimba, tapped: only the kalimba"); tune(0.08); s.up(5); s.run(0.9); tune(0.08); s.up(5); s.run(1.2);
    mark(s, "the same, last note held: a glitchy pad comes in, the kalimba rings on"); tune(1.4); shot(s, "second"); s.run(1.6); s.up(5); s.run(1.8);
    knob(s, 1, 0.5);
    mark(s, "BY LEAN: held but not leaned on, then pressed twice"); s.down(5, 105); s.run(1.2, [&](double) { s.press(5, 0); });
    s.run(4.0, [&](double x) { s.press(5, 0.5 - 0.5 * std::cos(x * 4 * 3.14159)); }); s.up(5); s.run(1.5);
    knob(s, 1, 0.9);
    for (auto [name, k] : {std::pair{"PAD", 1}, {"GLASS", 3}, {"DRONE", 4}}) { knob(s, 0, (k + 0.5) / 6); mark(s, name); tune(2.6); s.up(5); s.run(1.7); }
    { auto g = s.e.lock(); s.e.replace(0, 0, "strike"); set_drum(s, 2, 2, 3, 500); }
    knob(s, 0, 2.5 / 6);
    mark(s, "a conga: two taps, then held"); for (int i = 0; i < 2; ++i) { s.down(3, 100); s.run(0.03); s.up(3); s.run(0.5); } s.down(3, 110); s.run(2.6); s.up(3); s.run(1.8);
    save(s, "7-second-sound.wav");
  }
  {
    std::printf("9-lean.wav  (leaning on a held chord, moving other things)\n");
    Session s;
    { auto g = s.e.lock(); s.e.replace(0, 0, "wavetable"); s.e.track(0).pattern = E::Pattern{}; s.src(0).touch.fill(0); }
    for (int i = 0; i < 3; ++i) s.feed(press(Button::B1));
    s.run(0.05); s.wl.clear(); s.wr.clear(); s.samples = 0;
    auto turn = [&](int k, int v) { if (k >= 3) s.feed(btn(Button::Shift, true)); const auto c = static_cast<uint8_t>(16 + k % 3); s.feed({0xB0, c, 0}); s.feed({0xB0, c, 127}); s.feed({0xB0, c, static_cast<uint8_t>(v)}); if (k >= 3) s.feed(btn(Button::Shift, false)); };
    auto lean = [&](double secs, const char* pic = nullptr) {
      for (int p : {1, 5, 8}) s.down(p, 90);
      s.run(secs, [&](double x) { for (int p : {1, 5, 8}) s.press(p, 0); (void)x; });
      s.run(secs, [&](double x) { for (int p : {1, 5, 8}) s.press(p, std::sin(x * 1.5708)); });
      if (pic) shot(s, pic);
      s.run(secs * 0.6, [&](double) {});
      for (int p : {1, 5, 8}) s.up(p);
      s.run(1.4);
    };
    mark(s, "nothing mapped: leaning changes nothing"); lean(0.9);
    turn(0, 120); mark(s, "FILTER: shut at rest, leaning opens it"); lean(1.1, "lean");
    turn(0, 64);
    turn(1, 127);
    mark(s, "ECHO: four stabs, only the last one leaned on. It goes in and rings on");
    for (int i = 0; i < 4; ++i) { for (int p : {1, 5, 8}) s.down(p, 100); s.run(0.14, [&](double) { for (int p : {1, 5, 8}) s.press(p, i == 3 ? 1.0 : 0.0); }); for (int p : {1, 5, 8}) s.up(p); s.run(i == 3 ? 3.6 : 0.5); }
    turn(1, 64); turn(2, 127); mark(s, "REVERB, the same"); for (int i = 0; i < 4; ++i) { for (int p : {1, 5, 8}) s.down(p, 100); s.run(0.14, [&](double) { for (int p : {1, 5, 8}) s.press(p, i == 3 ? 1.0 : 0.0); }); for (int p : {1, 5, 8}) s.up(p); s.run(i == 3 ? 3.6 : 0.5); }
    turn(2, 64); turn(3, 127); mark(s, "DRIVE"); lean(0.9);
    turn(3, 64); turn(0, 115); turn(1, 110); turn(4, 120); mark(s, "FILTER, ECHO and GRAINS together"); lean(1.6, "lean-three");
    save(s, "9-lean.wav");
  }
  {
    std::printf("8-scenes-and-takes.wav  (92 BPM, made on the panel)\n");
    Session s;
    kalimba(s, 1);
    s.feed(press(Button::PadBank));
    s.feed(press(Button::B1)); s.feed(press(Button::B1)); knob(s, 0, 2.5 / 6);
    s.feed(press(Button::SeqRecord)); s.run(0.05);
    s.wl.clear(); s.wr.clear(); s.samples = 0;
    s.feed(press(Button::Play));
    const double b = 60.0 / 92;
    mark(s, "a take: two bars, tapped, then one note held and leaned on");
    for (int p : {8, 13, 10, 8}) { s.down(p, 95); s.run(0.1); s.up(p); s.run(b - 0.1); }
    s.down(5, 105); s.run(3.3 * b, [&](double x) { s.press(5, 0.2 + 0.8 * x); }); s.up(5); s.run(0.4 * b);
    s.feed(press(Button::SeqRecord)); shot(s, "take"); s.run(0.3 * b);
    mark(s, "the sequencer plays it back, lean and all"); s.run(8 * b);
    { auto g = s.e.lock(); s.e.store_scene(1);  // the chorus: another engine on the same track, more drums
      s.e.set_second(1, ""); s.e.replace(1, 0, "swarm");
      for (int k = 2; k < 16; k += 4) s.e.track(0).pattern.rows[1][static_cast<size_t>(k)].on = true; }
    mark(s, "scene 2: the same track is a SWARM here"); s.run(8 * b);
    { auto g = s.e.lock(); s.e.cue_scene(0); }
    s.run(4 * b);
    mark(s, "back to scene 1: the kalimba again (within a bar)"); s.run(8 * b);
    s.feed(press(Button::Seq)); s.feed(press(Button::B3)); s.feed(press(Button::B3));
    { auto g = s.e.lock(); } for (int i = 0; i < 16; ++i) s.feed({0xB0, 100, 0x01}); shot(s, "pressure");
    s.feed(press(Button::Stop)); s.run(1);
    save(s, "8-scenes-and-takes.wav");
  }
  return 0;
}

// Making a song from a cold start with nothing but the panel, printing what each press
// did: for finding the places where the flow stops making sense.
int run_song(const std::filesystem::path& out) {
  namespace E = chisel::engine;
  std::filesystem::create_directories(out / "sd/CHISEL/samples");
  setenv("CHISEL_ROOT", (out / "sd").c_str(), 1);
  E::Engine e;
  chisel::surface::LoopbackPort port;
  chisel::App app{e, port}; app.guard(false);
  int64_t t_ms = 0, samples = 0;
  chisel::midi::Parser parser{[&](const chisel::midi::Message& m) { if (auto ev = chisel::surface::decode(m)) app.handle(*ev, t_ms); }};
  app.start();
  auto run = [&](double secs) {
    float l[chisel::dsp::kBlock], r[chisel::dsp::kBlock];
    for (int k = 0; k < secs * 44100 / chisel::dsp::kBlock; ++k) { e.render(l, r, nullptr, nullptr, chisel::dsp::kBlock); samples += chisel::dsp::kBlock; t_ms = samples * 1000 / 44100; if (k % 17 == 0) app.tick(t_ms); }
  };
  int presses = 0;
  auto steps = [&](int t) { int n = 0; auto g = e.lock(); for (auto& row : e.track(t).pattern.rows) for (auto& s : row) n += s.on; return n; };
  auto act = [&](const char* what, const std::vector<uint8_t>& b, int cost, double wait = 0.15) {
    parser.feed(b); presses += cost; run(wait);
    const auto m = app.model();
    std::string tr;
    for (int t = 0; t < 4; ++t) { int n = steps(t); auto g = e.lock(); tr += std::string(" ") + e.track(t).source()->spec().name + (n ? ":" + std::to_string(n) : "") + (e.track(t).tape.empty() ? "" : "+tape" + std::to_string(e.track(t).tape.layers)); }
    std::printf("%-34s| %-26s| %-52s|%s\n", what, (m.view + " " + m.device).substr(0, 26).c_str(), app.overlay().substr(0, 60).c_str(), tr.c_str());
  };
  auto sh = [&](std::vector<uint8_t> v) { return cat({btn(Button::Shift, true), v, btn(Button::Shift, false)}); };
  auto er = [&](std::vector<uint8_t> v) { return cat({btn(Button::Erase, true), v, btn(Button::Erase, false)}); };
  auto to_bar = [&] { double b; { auto g = e.lock(); b = 4 - std::fmod(e.beat(), 4.0); } run(b * 60 / 92 - 0.01); };
  const auto cw = cc(100, 0x01);
  act("(power on)", {}, 0);
  act("ERASE + SEQ (clear the steps?)", er(press(Button::Seq)), 2);
  act("SEQ RECORD", press(Button::SeqRecord), 1);
  act("PLAY", press(Button::Play), 1);
  for (int p : {1, 5, 2, 5}) act("  pad", pad(p, 100), 1, 0.65);
  act("SHIFT + - (undo the take)", sh(press(Button::Minus)), 2);
  for (int p : {1, 5, 2, 5}) act("  pad", pad(p, 100), 1, 0.65);
  act("SEQ RECORD (off)", press(Button::SeqRecord), 1, 2.7);
  act("LOOP (press to tape)", press(Button::Loop), 1);
  act("PAD BANK", press(Button::PadBank), 1);
  act("pad 1 (add a sound)", pad(1, 100), 1);
  for (int i = 0; i < 5; ++i) parser.feed(cw);
  act("ENCODER x5, push", press(Button::EncoderPush), 2);
  act("B1 (TOUCH)", press(Button::B1), 1);
  to_bar();
  for (int p : {1, 6, 10, 8}) { parser.feed(std::vector<uint8_t>{0x99, chisel::surface::kPadNotes[p - 1], 100}); run(1.1); parser.feed(std::vector<uint8_t>{0x89, chisel::surface::kPadNotes[p - 1], 0}); ++presses; run(0.2); }
  act("(played four long notes)", {}, 0, 0);
  act("LOOP (press)", press(Button::Loop), 1);
  act("B3 (another engine, same track)", press(Button::B3), 1);
  for (int i = 0; i < 2; ++i) parser.feed(cw);
  act("ENCODER, push", press(Button::EncoderPush), 2);
  act("KNOB FX", press(Button::KnobFx), 1);
  for (int i = 0; i < 3; ++i) parser.feed(cw);
  act("ENCODER to ECHO", {}, 1);
  act("B3 (ECHO on)", press(Button::B3), 1);
  act("SEQ, SEQ (scenes)", cat({press(Button::Seq), press(Button::Seq)}), 1);
  parser.feed(cw);
  act("ENCODER, push (store scene 2)", press(Button::EncoderPush), 2);
  act("MUTE", press(Button::Mute), 1);
  act("pad 1 (mute drums)", pad(1, 100), 1);
  act("SEQ, SEQ (scenes)", cat({press(Button::Seq), press(Button::Seq)}), 1);
  act("pad 3 (store: no drums)", pad(3, 100), 1);
  act("B1 (SONG)", press(Button::B1), 1);
  act("pad 3", pad(3, 100), 1); act("pad 2", pad(2, 100), 1); act("pad 3", pad(3, 100), 1);
  act("B1 (DONE)", press(Button::B1), 1);
  run(3);
  act("(3 s later, stopped or not?)", {}, 0);
  { auto g = e.lock(); std::printf("  playing scene %d, drums muted %d, chain?\n", e.playing_scene() + 1, e.track(0).mix.mute); }
  act("STOP", press(Button::Stop), 1);
  act("SHIFT + SEQ RECORD (record main)", sh(press(Button::SeqRecord)), 2);
  act("PLAY (the song)", press(Button::Play), 1, 3);
  run(28);
  act("(28 s later)", {}, 0);
  run(8);
  act("(the song has ended)", {}, 0);
  act("SHIFT + pad 16", sh(pad(16)), 2);
  act("push (save)", press(Button::EncoderPush), 1);
  std::printf("%d presses\n", presses);
  return 0;
}

int main(int argc, char** argv) {
  if (argc > 2 && std::string(argv[1]) == "--tour") return run_tour(argv[2]);
  if (argc > 2 && std::string(argv[1]) == "--seq") return run_seq(argv[2]);
  if (argc > 2 && std::string(argv[1]) == "--song") return run_song(argv[2]);
  if (argc > 2 && std::string(argv[1]) == "--touch") return run_touch(argv[2]);
  if (argc > 2 && std::string(argv[1]) == "--guide") return run_guide(argv[2]);
  if (argc > 2 && std::string(argv[1]) == "--title") {  // the SampleBoot menu image
    chisel::screen::Model m;
    m.view = "CHISEL";
    m.device = "SCULPTING SAMPLER";
    m.vis = chisel::screen::Model::Vis::Text;
    m.visual_big = "CHISEL";
    m.visual_lines = {"Inspired with love for the Torso S-4.", "Unofficial firmware for the MPC Sample.", "", "Hold SHIFT + STOP to return to stock."};
    m.b = {"", "", ""};
    m.acts_wide = "thoughtgrain.github.io/chisel";
    chisel::display::Canvas c;
    chisel::screen::render(c, m);
    return c.save_png(argv[2]) ? 0 : 1;
  }
  std::filesystem::path out = argc > 1 ? argv[1] : "sim-out";
  std::filesystem::create_directories(out / "sd/CHISEL/samples");
  setenv("CHISEL_ROOT", (out / "sd").c_str(), 1);
  chisel::dsp::enable_flush_to_zero();

  chisel::engine::Engine engine;
  chisel::surface::LoopbackPort port;
  chisel::App app(engine, port); app.guard(false);
  int64_t t_ms = 0, samples = 0;
  chisel::midi::Parser parser([&](const chisel::midi::Message& m) {
    if (auto e = chisel::surface::decode(m)) app.handle(*e, t_ms);
  });
  app.start();

  const std::vector<Step> steps = {
      {"01-track-strike", {}},
      {"02-play", press(Button::Play), 2.0},
      {"03-grains-page", pad(10)},
      {"04-grains-row2-k1", cat({press(Button::Plus), cc(16, 40), cc(16, 90)}), 1.0},
      {"05-lane-move", cat({press(Button::B2), press(Button::Plus)})},
      {"06-add-list", cat({press(Button::B2), pad(9 - 8 + 5 - 1 + 1)})},
      {"07-add-comb", cat({cc(100, 0x01), cc(100, 0x01), press(Button::B3)}), 1.0},
      {"08-track2-lattice", pad(14), 1.0},
      {"09-lattice-tuning", pad(2), 1.0},
      {"10-keys", cat({press(Button::Levels16), pad(1, 110), pad(5, 90), pad(8, 100)}), 1.0},
      {"11-track4-swarm", cat({press(Button::Sample), pad(16), pad(9)}), 1.5},
      {"12-scene-store", cat({press(Button::Seq), press(Button::Seq), pad(2)})},
      {"13-scene-morph", cat({cc(20, 0), cc(20, 64)}), 1.0},
      {"14-perform", cat({press(Button::PadFx), pad(5, 120, false), {0xA9, chisel::surface::kPadNotes[4], 110}}), 1.5},
      {"15-mod", cat({std::vector<uint8_t>{0x89, chisel::surface::kPadNotes[4], 0}, press(Button::KnobFx)})},
      {"16-mix", press(Button::Mute), 1.0},
      {"17-mix-route", press(Button::B3)},
      {"18-step", press(Button::Seq), 1.0},
      {"19-help", cat({press(Button::Shift), press(Button::Sample), pad(10)})},
      {"20-help-k2", cc(17, 70)},
      {"21-help-off", press(Button::Shift)},
      {"22-erase-insert", cat({press(Button::Sample), pad(13), btn(Button::Erase, true), pad(10), btn(Button::Erase, false)}), 1.0},
      {"23-project-save", cat({btn(Button::Shift, true), pad(16), btn(Button::Shift, false), press(Button::B3)}), 1.0},
      {"24-quit", cat({btn(Button::Shift, true), btn(Button::Stop, true)}), 1.2},
  };

  FILE* log = std::fopen((out / "midi-out.txt").c_str(), "w");
  std::vector<float> wav_l, wav_r;
  float l[chisel::dsp::kBlock], r[chisel::dsp::kBlock];
  chisel::display::Canvas canvas;
  for (const auto& s : steps) {
    port.clear_written();
    parser.feed(s.bytes);
    const int periods = static_cast<int>(s.seconds * chisel::dsp::kSr / chisel::dsp::kBlock);
    for (int k = 0; k < periods; ++k) {
      engine.render(l, r, nullptr, nullptr, chisel::dsp::kBlock);
      wav_l.insert(wav_l.end(), l, l + chisel::dsp::kBlock);
      wav_r.insert(wav_r.end(), r, r + chisel::dsp::kBlock);
      samples += chisel::dsp::kBlock;
      t_ms = static_cast<int64_t>(samples * 1000 / 44100);
      if (k % 17 == 0) app.tick(t_ms);
    }
    app.tick(t_ms);
    chisel::screen::render(canvas, app.model());
    canvas.save_png((out / (s.name + ".png")).string());
    if (log) {
      std::fprintf(log, "%s: %zu bytes\n", s.name.c_str(), port.written().size());
    }
    std::printf("%-22s view=%d track=%d pos=%d help=%d quit=%d  %s\n", s.name.c_str(), static_cast<int>(app.view()), app.track(), app.pos(),
                app.help(), app.quit_requested(), app.overlay().c_str());
  }
  if (log) std::fclose(log);
  std::string err;
  chisel::files::save_wav((out / "session.wav").string(), wav_l, wav_r, &err);
  std::printf("audio: %.1f s, DSP load on this machine %.1f%%, budget %d%%\n", static_cast<double>(wav_l.size()) / 44100.0,
              static_cast<double>(engine.load() * 100), engine.project_cost());
  return app.quit_requested() ? 0 : 1;
}
