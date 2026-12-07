// CHISEL on the device: read the panel, run the app, draw the screen.
//
// One thread for M0. The loop waits on the panel's rawmidi port with a 50 ms
// timeout, which is also the frame clock (20 fps, the most the SPI panel does
// for a full frame). Each frame renders the whole model into a back canvas and
// sends only the rectangle that changed.
//
// Exit is always clean, because the stock app is restarted after CHISEL exits
// (see tools/run-on-device.sh): SIGTERM, SIGINT, or holding SHIFT + STOP.
#include <poll.h>
#include <time.h>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <string>

#include "core/app.hpp"
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/surface.hpp"
#include "ui/screen.hpp"

namespace {
volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

int64_t now_ms() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}
}  // namespace

int main() {
  std::signal(SIGTERM, on_signal);
  std::signal(SIGINT, on_signal);

  std::string err;
  auto port = chisel::surface::open_rawmidi(&err);
  if (!port) { std::fprintf(stderr, "chisel: %s\n", err.c_str()); return 1; }
  auto out = chisel::display::open_fbdev(&err);
  if (!out) { std::fprintf(stderr, "chisel: %s\n", err.c_str()); return 1; }

  chisel::App app(*port);
  chisel::midi::Parser parser([&](const chisel::midi::Message& m) {
    if (auto e = chisel::surface::decode(m)) app.handle(*e, now_ms());
  });

  chisel::display::Canvas front, back;
  out->present(front, {0, 0, chisel::display::kWidth, chisel::display::kHeight});  // start from black
  app.start();
  std::fprintf(stderr, "chisel: M0 running. Hold SHIFT + STOP for 1 s to exit.\n");

  int64_t next_frame = now_ms();
  uint8_t buf[256];
  while (!g_stop && !app.quit_requested()) {
    int wait = static_cast<int>(std::max<int64_t>(0, next_frame - now_ms()));
    pollfd pfd{port->fd(), POLLIN, 0};
    int r = ::poll(&pfd, 1, wait);
    if (r > 0 && (pfd.revents & POLLIN)) {
      long n;
      while ((n = port->read(buf, sizeof buf)) > 0) parser.feed({buf, static_cast<size_t>(n)});
      if (n < 0) { std::fprintf(stderr, "chisel: lost the control surface\n"); break; }
    }
    int64_t t = now_ms();
    app.tick(t);
    if (t >= next_frame) {
      chisel::screen::render(back, app.model());
      auto dirty = chisel::display::diff(back, front);
      if (!dirty.empty()) {
        out->present(back, dirty);
        front = back;
      }
      next_frame = t + 50;
    }
  }

  app.shutdown();
  front.fill({0, 0, chisel::display::kWidth, chisel::display::kHeight}, 0);
  out->present(front, {0, 0, chisel::display::kWidth, chisel::display::kHeight});
  std::fprintf(stderr, "chisel: bye\n");
  return 0;
}
