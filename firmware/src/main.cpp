// MAGPIE on the device.
//
// The threads that matter:
//   audio (SCHED_FIFO, off core 0): read the input, render the engine, write
//          the output, one 128-frame period (2.9 ms) at a time
//   UI    (this thread, core 0): wait on the panel's rawmidi port with a 50 ms
//          timeout, which is also the 20 fps frame clock. Another thread sends each picture
//          to the SPI screen, so pads never wait for it
//   MIDI  (core 0): the TRS jacks and USB MIDI, polled every millisecond. Incoming
//          messages go to the App's MIDI router with the engine lock held; the
//          engine's outgoing notes and clock are drained to the ports.
//
// Exit is always clean, because tools/run-on-device.sh and the SampleBoot entry
// restart the stock app after MAGPIE exits: SIGTERM, SIGINT, or holding
// SHIFT + STOP for a second.
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "hal/power.hpp"
#include "engine/files.hpp"
#include "ui/splash.hpp"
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

void audio_thread(magpie::engine::Engine* e, magpie::audio::Pcm* out, magpie::audio::Pcm* in, std::atomic<bool>* run) {
  sched_param sp{};
  sp.sched_priority = 70;
  pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);  // fails quietly without root; still works, just less tight
  cpu_set_t set;
  CPU_ZERO(&set);
  for (int c = 1; c < 4; ++c) CPU_SET(c, &set);  // leave core 0 to the UI and Linux
  pthread_setaffinity_np(pthread_self(), sizeof set, &set);
  magpie::dsp::enable_flush_to_zero();
  float il[magpie::dsp::kBlock], ir[magpie::dsp::kBlock], ol[magpie::dsp::kBlock], orr[magpie::dsp::kBlock];
  while (run->load()) {
    bool have_in = in && in->read(il, ir, magpie::dsp::kBlock);
    e->render(ol, orr, have_in ? il : nullptr, have_in ? ir : nullptr, magpie::dsp::kBlock);
    if (!out->write(ol, orr, magpie::dsp::kBlock)) { std::fprintf(stderr, "magpie: audio output failed\n"); break; }
  }
}
// External MIDI. Ports come and go: every two seconds, and at once when MIDI CONFIG's PORT
// changes, this looks again and opens or closes what changed. Each port has its own
// parser, so two keyboards playing at once can't cut into each other's messages.
void midi_thread(magpie::engine::Engine* e, magpie::App* app, std::atomic<bool>* run) {
  using namespace magpie::midi;
  Ports ports;
  auto& router = app->midi();
  auto ms = [] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
  auto sink = [&](const Message& m) {
    auto g = e->lock();
    router.receive(m, ms());
  };
  std::map<std::string, Parser> parsers;  // by device path
  std::vector<PortInfo> found;
  std::vector<pollfd> pfds;
  std::string name, opened_name;
  int opened = -1;
  double next_scan = 0;
  uint8_t buf[512];
  while (run->load()) {
    int want;
    bool thru;
    { auto g = e->lock(); want = router.port; name = router.port_name; thru = router.thru; router.tick(ms()); }
    const bool scan = ms() >= next_scan;
    if (scan) {
      next_scan = ms() + 2000;
      found = find_ports();
      std::vector<std::string> names;
      for (const auto& p : found) names.push_back(p.name);
      auto g = e->lock();
      router.port_names = std::move(names);
    }
    if (scan || want != opened || name != opened_name) {
      ports.refresh(found, want, name);
      opened = want; opened_name = name;
      std::erase_if(parsers, [&](const auto& kv) { for (size_t i = 0; i < ports.size(); ++i) if (ports.info(i).path == kv.first) return false; return true; });
    }
    pfds.clear();
    for (size_t i = 0; i < ports.size(); ++i) pfds.push_back({ports.fd(i), POLLIN, 0});
    if (::poll(pfds.data(), pfds.size(), 1) > 0)
      for (size_t i = pfds.size(); i-- > 0;) {  // backwards: dropping one leaves the rest in place
        size_t n = 0;
        if (pfds[i].revents & POLLIN)
          while ((n = ports.read(i, buf, sizeof buf)) > 0) {
            parsers.try_emplace(ports.info(i).path, sink).first->second.feed({buf, n});
            if (thru)  // out of every port, the jacks' own OUT included; never back up USB to the computer it came from
              for (size_t k = 0; k < ports.size(); ++k)
                if (k != i || !ports.info(k).usb) ports.write(k, {buf, n});
          }
        if (pfds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) ports.drop(i);  // unplugged
      }
    magpie::engine::Engine::MidiOut out;
    uint8_t q[384];
    size_t qn = 0;
    while (qn + sizeof out.b <= sizeof q && e->pop_midi(out)) { std::copy(out.b, out.b + out.n, q + qn); qn += out.n; }
    if (qn) ports.write({q, qn});
    std::vector<uint8_t> words;
    { auto g = e->lock(); words.swap(router.speak_out); }
    if (!words.empty()) ports.write(words);
  }
  ports.close();
}
}  // namespace

int main() {
  std::signal(SIGTERM, on_signal);
  std::signal(SIGINT, on_signal);

  std::string err;
  auto port = magpie::surface::open_rawmidi(&err);
  if (!port) { std::fprintf(stderr, "magpie: %s\n", err.c_str()); return 1; }
  auto screen_out = magpie::display::open_panel(&err);
  if (!screen_out) { std::fprintf(stderr, "magpie: %s\n", err.c_str()); return 1; }

  magpie::display::Canvas front, back;
  auto show = [&](const std::string& line) { magpie::screen::splash(front, line); screen_out->present(front, {0, 0, magpie::display::kWidth, magpie::display::kHeight}); };
  show("");
  const int64_t shown = now_ms();
  const auto moved = magpie::files::bring_from_chisel([&](int done, int all) { show("BRINGING YOUR CHISEL FILES · " + std::to_string(done + 1) + " OF " + std::to_string(all)); });
  if (moved.ran) std::fprintf(stderr, "magpie: from the CHISEL folder: %d copied, %d not\n", moved.copied, moved.failed);

  magpie::engine::Engine engine;
  magpie::App app(engine, *port);
  app.trace(true);
  app.autosave(true);

  std::unique_ptr<magpie::audio::Pcm> pcm_out, pcm_in;
  int card = magpie::audio::find_card(&err);
  if (card >= 0) {
    pcm_out = magpie::audio::Pcm::open(card, 0, false, magpie::dsp::kBlock, 4, &err);
    if (!pcm_out) std::fprintf(stderr, "magpie: %s\n", err.c_str());
    std::string in_err;
    pcm_in = magpie::audio::Pcm::open(card, 0, true, magpie::dsp::kBlock, 4, &in_err);
    if (!pcm_in) std::fprintf(stderr, "magpie: no audio input (%s); recording is off\n", in_err.c_str());
  } else std::fprintf(stderr, "magpie: %s\n", err.c_str());

  std::atomic<bool> run{true};
  std::thread audio;
  if (pcm_out) audio = std::thread(audio_thread, &engine, pcm_out.get(), pcm_in.get(), &run);
  std::thread midi_io(midi_thread, &engine, &app, &run);

  int64_t stamp = 0;  // when the message being handled came in
  magpie::midi::Parser parser([&](const magpie::midi::Message& m) {
    // what the panel said just before the screen moved, for last-run.log: if it ever jumps by itself, this says why
    static std::array<std::string, 6> last;
    static size_t at = 0;
    static int unknown = 0;
    char line[32];
    std::snprintf(line, sizeof line, "%d/%d:%d:%d", static_cast<int>(m.kind), m.channel + 1, m.data1, m.data2);
    last[at++ % last.size()] = line;
    const int moves = app.moves();
    if (auto ev = magpie::surface::decode(m)) app.handle(*ev, stamp);
    else if (m.kind != magpie::midi::Kind::SysEx && ++unknown <= 40) std::fprintf(stderr, "magpie: the panel sent something new: %s\n", line);
    if (app.moves() != moves) {
      std::string all;
      for (size_t i = 0; i < last.size(); ++i) all += " " + last[(at + i) % last.size()];
      std::fprintf(stderr, "magpie:   after%s\n", all.c_str());
    }
  }, false);

  magpie::power::Button power;
  std::fprintf(stderr, "magpie: the POWER button %s\n", power.found() ? "is ours" : "wasn't found: MENU, SWITCH OFF still works");

  app.start();
  if (moved.failed > 0) app.note("SOME CHISEL FILES DIDN'T COPY · THE CARD MAY BE FULL");
  else if (moved.copied > 0) app.note(std::to_string(moved.copied) + " FILES BROUGHT FROM CHISEL");
  while (now_ms() - shown < 900) std::this_thread::sleep_for(std::chrono::milliseconds(20));  // long enough to see the bird
  if (!pcm_out) {  // keep going without sound so the panel can still be explored, and say so
    std::fprintf(stderr, "magpie: running without audio\n");
  }
  std::fprintf(stderr, "magpie: running. Hold SHIFT + STOP for 1 s to exit.\n");

  int64_t next_frame = now_ms(), next_glitch_look = 0;
  std::array<int, 3> glitches{};
  int glitch_lines = 0;
  // If the screen and buttons ever stop answering for a minute, leave: the launcher starts
  // Akai's OS again, so the unit is never stuck here.
  std::atomic<int64_t> alive{now_ms()};
  std::thread([&alive] {
    for (;;) {
      std::this_thread::sleep_for(std::chrono::seconds(5));
      if (now_ms() - alive.load() > 60000) { std::fprintf(stderr, "magpie: stopped answering; leaving\n"); std::_Exit(3); }
    }
  }).detach();
  // The panel is read by a thread of its own, which notes when each thing came. A frame can take tens
  // of milliseconds: reading after it would make a quick press look as if it had lasted no time at all.
  struct Chunk { int64_t at = 0; size_t n = 0; std::array<uint8_t, 96> bytes{}; };
  std::vector<Chunk> inbox, taken;
  inbox.reserve(256); taken.reserve(256);
  std::mutex inbox_m;
  std::condition_variable inbox_cv;
  std::atomic<bool> panel_lost{false}, panel_run{true};
  std::thread panel([&] {
    while (panel_run) {
      pollfd pfd{port->fd(), POLLIN, 0};
      if (::poll(&pfd, 1, 100) <= 0) continue;
      Chunk c;
      const long n = port->read(c.bytes.data(), c.bytes.size());
      if (n < 0) { panel_lost = true; inbox_cv.notify_one(); return; }
      if (n == 0) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); continue; }
      c.at = now_ms(); c.n = static_cast<size_t>(n);
      { std::lock_guard lk(inbox_m); inbox.push_back(c); }
      inbox_cv.notify_one();
    }
  });
  // Sending a picture to the panel takes tens of milliseconds, and a pad hit meanwhile used to wait for it. It has a
  // thread of its own now: front and to_send are its while sending is set, and this thread's otherwise.
  std::atomic<bool> sending{false}, send_run{true};
  magpie::display::Rect to_send{};
  std::mutex send_m;
  std::condition_variable send_cv;
  std::thread sender([&] {
    std::unique_lock lk(send_m);
    while (true) {
      send_cv.wait(lk, [&] { return sending.load(std::memory_order_acquire) || !send_run; });
      if (!sending.load(std::memory_order_acquire)) return;
      lk.unlock();
      screen_out->present(front, to_send);
      sending.store(false, std::memory_order_release);
      lk.lock();
    }
  });
  while (!g_stop && !app.quit_requested()) {
    alive.store(now_ms());
    int wait = static_cast<int>(std::max<int64_t>(0, next_frame - now_ms()));
    {
      std::unique_lock lk(inbox_m);
      inbox_cv.wait_for(lk, std::chrono::milliseconds(wait), [&] { return !inbox.empty() || panel_lost; });
      std::swap(inbox, taken);
    }
    for (const auto& c : taken) { stamp = c.at; parser.feed({c.bytes.data(), c.n}); }
    taken.clear();
    if (panel_lost) { std::fprintf(stderr, "magpie: lost the control surface\n"); break; }
    int64_t t = now_ms();
    app.tick(t);
    if (power.pressed()) app.power_pressed();
    if (t >= next_glitch_look) {  // for last-run.log: what was heard as a click, and which kind
      next_glitch_look = t + 2000;
      const std::array<int, 3> seen{engine.late(), pcm_out ? pcm_out->xruns() : 0, pcm_in ? pcm_in->xruns() : 0};
      if (seen != glitches && glitch_lines++ < 200) std::fprintf(stderr, "magpie: %lld s · the sound was held up: %d by the screen, %d by the output, %d by the input · DSP %d%%\n", static_cast<long long>((t - shown) / 1000), seen[0], seen[1], seen[2], static_cast<int>(engine.load() * 100));
      glitches = seen;
    }
    if (t >= next_frame) {
      if (!sending.load(std::memory_order_acquire)) {
        magpie::screen::render(back, app.model());
        const auto dirty = magpie::display::diff(back, front);
        if (!dirty.empty()) {
          front = back; to_send = dirty;
          sending.store(true, std::memory_order_release);
          { std::lock_guard lk(send_m); }
          send_cv.notify_one();
        }
      }
      next_frame = t + 50;
    }
  }

  { std::lock_guard lk(send_m); send_run = false; }
  send_cv.notify_one();
  sender.join();
  panel_run = false;
  panel.join();
  run.store(false);
  if (audio.joinable()) audio.join();
  if (midi_io.joinable()) midi_io.join();
  alive.store(now_ms());  // saving the session has a minute too
  if (app.switch_off()) { magpie::screen::splash(front, "SAVING, THEN SWITCHING OFF"); screen_out->present(front, {0, 0, magpie::display::kWidth, magpie::display::kHeight}); }
  app.shutdown();
  front.fill({0, 0, magpie::display::kWidth, magpie::display::kHeight}, 0);
  screen_out->present(front, {0, 0, magpie::display::kWidth, magpie::display::kHeight});
  if (app.switch_off()) {
    std::fprintf(stderr, "magpie: switching off\n");
    if (magpie::power::switch_off()) return 42;  // the launcher sees this and doesn't start Akai's app for the last second
    std::fprintf(stderr, "magpie: the system wouldn't switch off\n");
  }
  std::fprintf(stderr, "magpie: bye\n");
  return 0;
}
