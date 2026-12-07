// Host simulator for M0: plays a scripted session through the real App,
// renders a PNG of the screen after each step, and logs the MIDI CHISEL sends
// back to the panel. No hardware needed.
//
//   build/host/chisel-sim OUT_DIR
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "core/app.hpp"
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/surface.hpp"
#include "ui/screen.hpp"

using chisel::surface::Button;

namespace {
struct Step {
  std::string name;
  std::vector<uint8_t> bytes;  // what the panel would send
  int64_t advance_ms = 0;
};

std::vector<uint8_t> btn(Button b, bool down) {
  uint8_t n = chisel::surface::info(b).note;
  return down ? std::vector<uint8_t>{0x90, n, 0x7F} : std::vector<uint8_t>{0x80, n, 0x00};
}
std::vector<uint8_t> cat(std::vector<std::vector<uint8_t>> parts) {
  std::vector<uint8_t> v;
  for (auto& p : parts) v.insert(v.end(), p.begin(), p.end());
  return v;
}
}  // namespace

int main(int argc, char** argv) {
  std::filesystem::path out = argc > 1 ? argv[1] : "sim-out";
  std::filesystem::create_directories(out);

  const uint8_t pad7 = chisel::surface::kPadNotes[6];
  std::vector<Step> steps = {
      {"01-start", {}},
      {"02-pad7-hit", {0x99, pad7, 96}},
      {"03-pad7-pressure", {0xA9, pad7, 70}},
      {"04-k2", {0xB0, 17, 90}},
      {"05-fader", {0xB0, 20, 40}},
      {"06-encoder-cw", {0xB0, 100, 0x01}},
      {"07-b2-held", btn(Button::B2, true)},
      {"08-pad-bank", cat({btn(Button::B2, false), btn(Button::PadBank, true), btn(Button::PadBank, false)})},
      {"09-shift-tap-help", cat({btn(Button::Shift, true), btn(Button::Shift, false)})},
      {"10-quit-hold", cat({btn(Button::Shift, true), btn(Button::Stop, true)})},
      {"11-quit", {}, 1000},
  };

  chisel::surface::LoopbackPort port;
  chisel::App app(port);
  int64_t t = 0;
  chisel::midi::Parser parser([&](const chisel::midi::Message& m) {
    if (auto e = chisel::surface::decode(m)) app.handle(*e, t);
  });
  app.start();

  FILE* log = std::fopen((out / "midi-out.txt").c_str(), "w");
  chisel::display::Canvas canvas;
  for (const auto& s : steps) {
    port.clear_written();
    t += s.advance_ms;
    parser.feed(s.bytes);
    app.tick(t);
    chisel::screen::render(canvas, app.model());
    canvas.save_png((out / (s.name + ".png")).string());
    if (log) {
      std::fprintf(log, "%s:", s.name.c_str());
      for (uint8_t b : port.written()) std::fprintf(log, " %02X", b);
      std::fprintf(log, "\n");
    }
    std::printf("%-20s quit=%d help=%d out=%zu bytes\n", s.name.c_str(), app.quit_requested(), app.help(), port.written().size());
  }
  if (log) std::fclose(log);
  return app.quit_requested() ? 0 : 1;
}
