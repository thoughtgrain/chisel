// Host simulator: drives the real App and Engine with a scripted session,
// renders a PNG of the screen at each step, logs the MIDI CHISEL sends to the
// panel, and writes the audio it made to session.wav. No hardware needed.
//
//   build/host/chisel-sim OUT_DIR
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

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
struct Step { std::string name; std::vector<uint8_t> bytes; double seconds = 0.4; };
}  // namespace

int main(int argc, char** argv) {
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
  chisel::App app(engine, port);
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
      {"12-scene-store", cat({press(Button::Seq), pad(2)})},
      {"13-scene-morph", cat({cc(20, 0), cc(20, 64)}), 1.0},
      {"14-perform", cat({press(Button::PadFx), pad(5, 120, false), {0xA9, chisel::surface::kPadNotes[4], 110}}), 1.5},
      {"15-mod", cat({std::vector<uint8_t>{0x89, chisel::surface::kPadNotes[4], 0}, press(Button::KnobFx)})},
      {"16-mix", press(Button::Mute), 1.0},
      {"17-mix-route", press(Button::B3)},
      {"18-step", cat({btn(Button::Shift, true), press(Button::Seq), btn(Button::Shift, false)}), 1.0},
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
