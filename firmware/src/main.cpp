// CHISEL on the device.
//
// Three threads:
//   audio (SCHED_FIFO, off core 0): read the input, render the engine, write
//          the output, one 128-frame period (2.9 ms) at a time
//   UI    (this thread, core 0): wait on the panel's rawmidi port with a 50 ms
//          timeout, which is also the 20 fps frame clock for the SPI screen
//   MIDI  (core 0): the TRS jacks and USB MIDI, polled every millisecond. Incoming
//          messages go to the App's MIDI router with the engine lock held; the
//          engine's outgoing notes and clock are drained to the ports.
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
#include "hal/midi_ports.hpp"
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
// External MIDI. MIDI CONFIG's PORT can change at any time: the ports reopen when it does.
void midi_thread(chisel::engine::Engine* e, chisel::App* app, std::atomic<bool>* run) {
  chisel::midi::Ports ports;
  int open_as = -1, from = -1;
  auto& router = app->midi();
  chisel::midi::Parser parser([&](const chisel::midi::Message& m) {
    auto g = e->lock();
    router.receive(m, static_cast<double>(now_ms()));
  });
  uint8_t buf[512];
  int64_t next_scan = 0;
  while (run->load()) {
    int want;
    bool thru;
    { auto g = e->lock(); want = router.port; thru = router.thru; }
    const int64_t t = now_ms();
    if (want != open_as || (ports.fds().empty() && t >= next_scan)) {  // a cable plugged in later is found within 2 s
      ports.open(want);
      open_as = want;
      next_scan = t + 2000;
    }
    std::vector<pollfd> pfds;
    for (int fd : ports.fds()) pfds.push_back({fd, POLLIN, 0});
    if (pfds.empty()) ::poll(nullptr, 0, 1);
    else if (::poll(pfds.data(), pfds.size(), 1) > 0) {
      size_t n;
      while ((n = ports.read(buf, sizeof buf, &from)) > 0) {
        parser.feed({buf, n});
        if (thru) ports.write({buf, n}, from);
      }
    }
    chisel::engine::Engine::MidiOut out;
    uint8_t q[384];
    size_t qn = 0;
    while (qn + 3 <= sizeof q && e->pop_midi(out)) { std::copy(out.b, out.b + out.n, q + qn); qn += out.n; }
    if (qn) ports.write({q, qn});
  }
  ports.close();
}
}  // namespace

int main() {
  std::signal(SIGTERM, on_signal);
  std::signal(SIGINT, on_signal);

  std::string err;
  auto port = chisel::surface::open_rawmidi(&err);
  if (!port) { std::fprintf(stderr, "chisel: %s\n", err.c_str()); return 1; }
  auto screen_out = chisel::display::open_panel(&err);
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
  std::thread midi_io(midi_thread, &engine, &app, &run);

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
  if (midi_io.joinable()) midi_io.join();
  app.shutdown();
  front.fill({0, 0, chisel::display::kWidth, chisel::display::kHeight}, 0);
  screen_out->present(front, {0, 0, chisel::display::kWidth, chisel::display::kHeight});
  std::fprintf(stderr, "chisel: bye\n");
  return 0;
}
