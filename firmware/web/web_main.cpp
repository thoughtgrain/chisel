// MAGPIE in the browser: the real engine, UI and screen code, driven by a page that
// draws the MPC Sample's panel. The page sends panel events and asks for screen
// frames, light states and audio; nothing here is browser-specific beyond that.
//
//   magpie_init()                          the default project, as on the unit
//   magpie_event(type, a, value, now_ms)   a pad, button, knob, fader or encoder event
//   magpie_tick(now_ms)                    timers and lights; call every frame
//   magpie_frame()                         320 x 240 XRGB pixels of the screen
//   magpie_lights()                        24 button levels, 8 bank levels, 16 pads x RGB
//   magpie_audio(frames)                   interleaved stereo float, frames <= 4096
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "ui/splash.hpp"
#include "engine/engine.hpp"
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/surface.hpp"
#include "ui/app.hpp"
#include "ui/screen.hpp"

namespace {
using namespace magpie;

// What the app writes to the panel, decoded into light states for the page.
struct Lights {
  uint8_t button[surface::kButtonCount] = {};  // 0 off, 1 dim, 2 full
  uint8_t bank[8] = {};
  uint8_t pad[16][3] = {};
};
Lights lights;

class WebPort final : public surface::Port {
 public:
  long read(uint8_t*, size_t) override { return 0; }
  bool write(std::span<const uint8_t> b) override {
    if (b.size() >= 12 && b[0] == 0xF0 && b[4] == 0x65) {  // pad colour SysEx: index, R, G, B (7-bit)
      const int p = b[7];
      if (p < 16) for (int c = 0; c < 3; ++c) lights.pad[p][c] = static_cast<uint8_t>(b[8 + static_cast<size_t>(c)] * 2);
      return true;
    }
    if (b.size() >= 3 && (b[0] & 0xF0) == 0xB0) {
      if (b[1] >= 57 && b[1] <= 64) { lights.bank[b[1] - 57] = b[2]; return true; }
      if (auto btn = surface::button_for_note(b[1])) {
        const auto led = surface::info(*btn).led;
        lights.button[static_cast<size_t>(*btn)] = static_cast<uint8_t>(led == surface::Led::Bicolour ? b[2] / 4 : b[2]);
      }
    }
    return true;
  }
};

std::unique_ptr<engine::Engine> eng;
std::unique_ptr<WebPort> port;
std::unique_ptr<App> app;
display::Canvas canvas;
std::array<float, 4096> buf_l{}, buf_r{};
std::array<float, 8192> out{};
// The start screen, as on the unit: until it's been up a moment, or something's pressed.
bool start_screen = true;
double started = -1;
}  // namespace

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

EXPORT(magpie_init) void magpie_init() {
  eng = std::make_unique<engine::Engine>();
  port = std::make_unique<WebPort>();
  app = std::make_unique<App>(*eng, *port);
  app->guard(false);  // a mouse doesn't shake the panel, and a screen reader's press takes no time at all
  app->start();
}

// type: 0 pad down, 1 pad up, 2 pad pressure, 3 button down, 4 button up,
//       5 knob/fader (a: 0-2 K1-K3, 3 main volume, 4 fader; value 0-127), 6 encoder (value = steps)
EXPORT(magpie_event) void magpie_event(int type, int a, int value, double now) {
  if (!app) return;
  start_screen = false;
  surface::Event ev;
  using T = surface::Event::Type;
  switch (type) {
    case 0: ev.type = T::PadDown; ev.pad = a; ev.value = value; break;
    case 1: ev.type = T::PadUp; ev.pad = a; break;
    case 2: ev.type = T::PadPressure; ev.pad = a; ev.value = value; break;
    case 3: ev.type = T::ButtonDown; ev.button = static_cast<surface::Button>(a); break;
    case 4: ev.type = T::ButtonUp; ev.button = static_cast<surface::Button>(a); break;
    case 5: ev.type = T::Absolute; ev.control = static_cast<surface::Control>(a); ev.value = value; break;
    case 6: ev.type = T::Encoder; ev.control = surface::Control::Encoder; ev.delta = value; break;
    default: return;
  }
  app->handle(ev, static_cast<int64_t>(now));
}

EXPORT(magpie_tick) void magpie_tick(double now) {
  if (!app) return;
  if (started < 0) started = now;
  if (now - started > 1800) start_screen = false;
  app->tick(static_cast<int64_t>(now));
}
EXPORT(magpie_quit) int magpie_quit() { return app && app->quit_requested() ? 1 : 0; }

EXPORT(magpie_frame) const uint32_t* magpie_frame() {
  if (app && start_screen) screen::splash(canvas, "");
  else if (app) screen::render(canvas, app->model());
  return canvas.data();
}

EXPORT(magpie_lights) const uint8_t* magpie_lights() { return reinterpret_cast<const uint8_t*>(&lights); }

EXPORT(magpie_audio) const float* magpie_audio(int frames) {
  frames = std::min(frames, 4096);
  for (int at = 0; at < frames; at += dsp::kBlock) {
    const int n = std::min(dsp::kBlock, frames - at);
    eng->render(buf_l.data() + at, buf_r.data() + at, nullptr, nullptr, n);
  }
  for (int i = 0; i < frames; ++i) { out[static_cast<size_t>(2 * i)] = buf_l[static_cast<size_t>(i)]; out[static_cast<size_t>(2 * i + 1)] = buf_r[static_cast<size_t>(i)]; }
  return out.data();
}

// A synth or effect as text. The page writes "name.syn\n" and the file into this, then asks for it.
namespace { std::array<char, 40000> typed{}; std::string answer; }
EXPORT(magpie_typed) char* magpie_typed() { return typed.data(); }
EXPORT(magpie_module) const char* magpie_module(int length) {
  const std::string all(typed.data(), static_cast<size_t>(std::clamp(length, 0, static_cast<int>(typed.size()))));
  const auto nl = std::min(all.find('\n'), all.size());
  answer = app ? app->try_module(all.substr(0, nl), all.substr(std::min(nl + 1, all.size()))) : "";
  return answer.c_str();
}

// Reading the screen aloud. The count goes up each time there's something new to say.
EXPORT(magpie_speak) void magpie_speak(int on) { if (app) app->set_speak(on != 0); }
EXPORT(magpie_spoken_count) int magpie_spoken_count() { return app ? app->spoken_count() : 0; }
EXPORT(magpie_spoken) const char* magpie_spoken() { return app ? app->spoken().c_str() : ""; }
