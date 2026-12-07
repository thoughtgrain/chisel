// CHISEL on the device.
//
// Two threads:
//   audio (SCHED_FIFO, off core 0): read the input, render the engine, write
//          the output, one 128-frame period (2.9 ms) at a time
//   UI    (this thread, core 0): wait on the panel's rawmidi port with a 50 ms
//          timeout, which is also the 20 fps frame clock for the SPI screen
//
// Exit is always clean, because tools/run-on-device.sh and the SampleBoot entry
// restart the stock app after CHISEL exits: SIGTERM, SIGINT, or holding
// SHIFT + STOP for a second.
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <string>
#include <thread>

#include "dsp/common.hpp"
#include "engine/engine.hpp"
#include "hal/audio.hpp"
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/surface.hpp"
#include "ui/app.hpp"
#include "ui/screen.hpp"

namespace {
volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

int64_t now_ms() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

void audio_thread(chisel::engine::Engine* e, chisel::audio::Pcm* out, chisel::audio::Pcm* in, std::atomic<bool>* run) {
  sched_param sp{};
  sp.sched_priority = 70;
  pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);  // fails quietly without root; still works, just less tight
  cpu_set_t set;
  CPU_ZERO(&set);
  for (int c = 1; c < 4; ++c) CPU_SET(c, &set);  // leave core 0 to the UI and Linux
  pthread_setaffinity_np(pthread_self(), sizeof set, &set);
  chisel::dsp::enable_flush_to_zero();
  float il[chisel::dsp::kBlock], ir[chisel::dsp::kBlock], ol[chisel::dsp::kBlock], orr[chisel::dsp::kBlock];
  while (run->load()) {
    bool have_in = in && in->read(il, ir, chisel::dsp::kBlock);
    e->render(ol, orr, have_in ? il : nullptr, have_in ? ir : nullptr, chisel::dsp::kBlock);
    if (!out->write(ol, orr, chisel::dsp::kBlock)) { std::fprintf(stderr, "chisel: audio output failed\n"); break; }
  }
}
}  // namespace

int main() {
  std::signal(SIGTERM, on_signal);
  std::signal(SIGINT, on_signal);

  std::string err;
  auto port = chisel::surface::open_rawmidi(&err);
  if (!port) { std::fprintf(stderr, "chisel: %s\n", err.c_str()); return 1; }
  auto screen_out = chisel::display::open_fbdev(&err);
  if (!screen_out) { std::fprintf(stderr, "chisel: %s\n", err.c_str()); return 1; }

  chisel::engine::Engine engine;
  chisel::App app(engine, *port);

  std::unique_ptr<chisel::audio::Pcm> pcm_out, pcm_in;
  int card = chisel::audio::find_card(&err);
  if (card >= 0) {
    pcm_out = chisel::audio::Pcm::open(card, 0, false, chisel::dsp::kBlock, 4, &err);
    if (!pcm_out) std::fprintf(stderr, "chisel: %s\n", err.c_str());
    std::string in_err;
    pcm_in = chisel::audio::Pcm::open(card, 0, true, chisel::dsp::kBlock, 4, &in_err);
    if (!pcm_in) std::fprintf(stderr, "chisel: no audio input (%s); recording is off\n", in_err.c_str());
  } else std::fprintf(stderr, "chisel: %s\n", err.c_str());

  std::atomic<bool> run{true};
  std::thread audio;
  if (pcm_out) audio = std::thread(audio_thread, &engine, pcm_out.get(), pcm_in.get(), &run);

  chisel::midi::Parser parser([&](const chisel::midi::Message& m) {
    if (auto ev = chisel::surface::decode(m)) app.handle(*ev, now_ms());
  });

  chisel::display::Canvas front, back;
  screen_out->present(front, {0, 0, chisel::display::kWidth, chisel::display::kHeight});
  app.start();
  if (!pcm_out) {  // keep going without sound so the panel can still be explored, and say so
    std::fprintf(stderr, "chisel: running without audio\n");
  }
  std::fprintf(stderr, "chisel: running. Hold SHIFT + STOP for 1 s to exit.\n");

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
      if (!dirty.empty()) { screen_out->present(back, dirty); front = back; }
      next_frame = t + 50;
    }
  }

  run.store(false);
  if (audio.joinable()) audio.join();
  app.shutdown();
  front.fill({0, 0, chisel::display::kWidth, chisel::display::kHeight}, 0);
  screen_out->present(front, {0, 0, chisel::display::kWidth, chisel::display::kHeight});
  std::fprintf(stderr, "chisel: bye\n");
  return 0;
}
