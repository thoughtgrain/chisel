// A song from an empty project, played on the panel the way hands do it: real press lengths, knobs
// that turn a click at a time, and every guard against stray presses on. It's how I check that the
// path from a sound to a finished track works, and it makes the pictures and sounds for
// docs/16-a-whole-track.md (`make journey`). With "files" it does the same for the pages about
// synths and effects from text files (17 to 19).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "engine/bounce.hpp"
#include "engine/files.hpp"
#include "hal/display.hpp"
#include "ui/app.hpp"

using namespace magpie;
using surface::Button;
using Bytes = std::vector<uint8_t>;

struct Hands {
  std::filesystem::path out;
  engine::Engine e;
  surface::LoopbackPort port;
  App app{e, port};
  int64_t ms = 0, samples = 0;
  int shots = 0, presses = 0;
  const char* prefix = "track";
  std::array<int, 3> knob{64, 64, 64};
  std::vector<float> wl, wr;
  std::array<std::vector<float>, 4> stem;  // with STEMS set, each track on its own, to see who's where
  std::array<double, 4> level{};  // each track's own, while recording
  bool rolling = false;
  std::string last_said;
  midi::Parser parser{[this](const midi::Message& m) { if (auto ev = surface::decode(m)) app.handle(*ev, ms); }};

  explicit Hands(std::filesystem::path o) : out(std::move(o)) { app.start(); }
  void feed(const Bytes& b) { parser.feed(b); }
  void wait(double secs) {
    float l[dsp::kBlock], r[dsp::kBlock];
    const int64_t until = samples + static_cast<int64_t>(secs * 44100);
    int k = 0;
    while (samples < until) {
      e.render(l, r, nullptr, nullptr, dsp::kBlock);
      if (rolling) for (int t = 0; t < 4; ++t) { auto& lv = level[static_cast<size_t>(t)]; if (std::getenv("STEMS")) { auto& st = stem[static_cast<size_t>(t)]; const auto &a = e.track(t).out_l, &b = e.track(t).out_r; for (size_t i = 0; i < a.size(); ++i) st.push_back((a[i] + b[i]) / 2); } for (size_t i = 0; i < e.track(t).out_l.size(); ++i) lv += static_cast<double>(e.track(t).out_l[i] * e.track(t).out_l[i]); }
      if (rolling) { wl.insert(wl.end(), l, l + dsp::kBlock); wr.insert(wr.end(), r, r + dsp::kBlock); }
      samples += dsp::kBlock; ms = samples * 1000 / 44100;
      if (k++ % 6 == 0) { app.tick(ms); hear(); }
    }
  }
  void hear() { const auto o = app.overlay(); if (o != last_said && !o.empty()) std::printf("      \"%s\"\n", o.c_str()); last_said = o; }
  void now(const char* what) { const auto m = app.model(); std::printf("%-34s %s · %s %s\n", what, m.view.c_str(), m.device.c_str(), m.page.c_str()); }
  void down(Button b) { feed({0x90, surface::info(b).note, 127}); wait(0.05); }
  void up(Button b) { feed({0x80, surface::info(b).note, 0}); wait(0.05); }
  void press(Button b) { ++presses; down(b); wait(0.04); up(b); wait(0.25); now(std::string(surface::info(b).name).c_str()); }
  void with(Button hold, Button b) { ++presses; down(hold); wait(0.08); down(b); wait(0.04); up(b); wait(0.06); up(hold); wait(0.25); now((std::string(surface::info(hold).name) + " + " + std::string(surface::info(b).name)).c_str()); }
  void pad_on(int p, int vel = 100) { feed({0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(vel)}); }
  void pad_off(int p) { feed({0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}); }
  void pad(int p, int vel = 100, double held = 0.07) { ++presses; pad_on(p, vel); wait(held); pad_off(p); wait(0.12); }
  void clicks(int n) { for (int k = 0; k < std::abs(n); ++k) { feed({0xB0, 100, static_cast<uint8_t>(n > 0 ? 1 : 127)}); wait(0.07); } }
  void turn(int col, int to) {
    auto& at = knob[static_cast<size_t>(col)];
    while (at != to) { at += to > at ? 1 : -1; feed({0xB0, static_cast<uint8_t>(16 + col), static_cast<uint8_t>(at)}); wait(0.012); }
  }
  // Turn until the screen says what I want: a word, or a number reached or passed.
  bool dial(int row, int col, const std::string& want) {
    ++presses;
    if (row) { down(Button::Shift); }
    auto value = [&] { return app.model().rows[static_cast<size_t>(row)][static_cast<size_t>(col)].value; };
    auto label = app.model().rows[static_cast<size_t>(row)][static_cast<size_t>(col)].label;
    char* end = nullptr;
    const double goal = std::strtod(want.c_str(), &end);
    const bool number = end && *end == 0 && end != want.c_str();
    bool got = value() == want;
    auto& at = knob[static_cast<size_t>(col)];
    if (!got && number) {
      const bool rise = std::strtod(value().c_str(), nullptr) < goal;
      for (int pass = 0; pass < 3 && !got; ++pass) {
        const int limit = rise ? 127 : 0;
        if (at == limit) { turn(col, rise ? 40 : 90); }  // out of travel: back, and on
        while (at != limit && !got) { turn(col, at + (rise ? 1 : -1)); const double v = std::strtod(value().c_str(), nullptr); got = rise ? v >= goal : v <= goal; }
      }
    } else if (!got) {
      for (const int to : {127, 0, 127}) { while (at != to && !got) { turn(col, at + (to > at ? 1 : -1)); got = value() == want; } if (got) break; }
    }
    if (row) up(Button::Shift);
    std::printf("  %s%s K%d %s -> %s%s\n", app.model().view.c_str(), row ? " SHIFT" : "", col + 1, label.c_str(), app.model().rows[static_cast<size_t>(row)][static_cast<size_t>(col)].value.c_str(), got ? "" : ("   !! WANTED " + want).c_str());
    wait(1.1);
    return got;
  }
  // Turn the ENCODER to a line of a list, and push.
  void choose(const std::string& item, bool push = true) {
    auto m = app.model();
    const auto it = std::find(m.items.begin(), m.items.end(), item);
    if (it == m.items.end()) { std::printf("  !! NO %s IN %s\n", item.c_str(), m.device.c_str()); return; }
    clicks(static_cast<int>(it - m.items.begin()) - m.index);
    if (push) { wait(0.2); press(Button::EncoderPush); }
  }
  void shot(const std::string& name) {
    wait(0.02);
    display::Canvas c;
    screen::render(c, app.model());
    char file[96];
    std::snprintf(file, sizeof file, "%s-%02d-%s.png", prefix, ++shots, name.c_str());
    c.save_png((out / file).string());
    std::printf("  [%s]\n", file);
  }
  void calm() { wait(2.7); }
  void record(const std::string& name, double bars) {
    take(name, [&] { press(Button::Play); wait(bars * 240.0 / static_cast<double>(e.bpm()) - 0.4); press(Button::Stop); wait(1.6); });
  }
  template <class F> void take(const std::string& name, F play) {
    wl.clear(); wr.clear(); level.fill(0); for (auto& st : stem) st.clear(); rolling = true;
    play();
    rolling = false;
    const size_t fade = 44100;
    for (size_t i = 0; i < fade && i < wl.size(); ++i) { const float g = static_cast<float>(i) / static_cast<float>(fade); wl[wl.size() - 1 - i] *= g; wr[wr.size() - 1 - i] *= g; }
    float pk = 0; double sum = 0;
    for (size_t i = 0; i < wl.size(); ++i) { pk = std::max(pk, std::max(std::fabs(wl[i]), std::fabs(wr[i]))); sum += static_cast<double>(wl[i] * wl[i]); }
    std::string err;
    files::save_wav((out / (name + ".wav")).string(), wl, wr, &err);
    if (std::getenv("STEMS")) for (int t = 0; t < 4; ++t) files::save_wav((out / (name + "-t" + std::to_string(t + 1) + ".wav")).string(), stem[static_cast<size_t>(t)], stem[static_cast<size_t>(t)], &err);
    std::printf("  <%s.wav  %.1f s, peak %.2f, rms %.1f dB, DSP %d%%>\n", name.c_str(), static_cast<double>(wl.size()) / 44100, static_cast<double>(pk), 10 * std::log10(sum / static_cast<double>(wl.size()) + 1e-12), e.project_cost());
    std::printf("  tracks:"); for (double v : level) std::printf(" %.1f", 10 * std::log10(v / static_cast<double>(wl.size()) + 1e-12)); std::printf(" dB\n");
  }
};

int main(int argc, char** argv) {
  const std::filesystem::path out = argc > 1 ? argv[1] : "build/journey";
  std::filesystem::create_directories(out / "sd/MAGPIE/samples");
  setenv("MAGPIE_ROOT", (out / "sd").c_str(), 1);
  setenv("MAGPIE_PRESETS", "presets", 0);
  dsp::enable_flush_to_zero();
  const bool from_files = argc > 2 && std::string_view(argv[2]) == "files";
  if (from_files) {  // the example modules, and three sounds to put in one
    std::filesystem::create_directories(out / "sd/MAGPIE/modules");
    for (const auto& f : std::filesystem::directory_iterator("modules")) std::filesystem::copy_file(f.path(), out / "sd/MAGPIE/modules" / f.path().filename());
    dsp::Rng rng(7);
    auto make = [&](const char* name, double secs, auto f) { std::vector<float> l, r; for (int i = 0; i < static_cast<int>(secs * 44100); ++i) { l.push_back(f(i / 44100.0)); r.push_back(l.back()); } std::string err; files::save_wav((out / "sd/MAGPIE/samples" / name).string(), l, r, &err); };
    const double c3 = 130.8128 * 6.283185307;
    make("THUMB.wav", 1.2, [&](double t) { return static_cast<float>(0.7 * std::exp(-t * 9) * (std::sin(c3 * t) + 0.5 * std::exp(-t * 20) * std::sin(c3 * 5.4 * t) + 0.35 * std::exp(-t * 40) * std::sin(c3 * 11.3 * t))); });
    make("BOWED.wav", 5, [&](double t) { double x = 0; for (int k = 1; k < 14; ++k) x += std::sin(k * (c3 * t + 0.012 * std::sin(33 * t)) + k * k) / k * (1 + 0.4 * std::sin(t * (1.1 + k * 0.37))); return static_cast<float>(0.22 * x * std::min(1.0, t * 4) * std::min(1.0, (5 - t) * 4)); });
    float a = 0, b = 0; make("ROOM TONE.wav", 4, [&](double t) { a += (rng.bi() - a) * 0.08f; b += (a - b) * 0.004f; return (a - b) * static_cast<float>(1.6 + 0.6 * std::sin(6.283185 * t / 4)); });
  }
  Hands h(out);
  h.wait(1);
  #include "journey_hands.inc"
  if (from_files) {
    h.prefix = "own";
    #include "files_script.inc"
  } else if (argc > 2 && std::string_view(argv[2]) == "kit") {
    h.prefix = "kit";
    #include "kit_script.inc"
  } else if (argc > 2 && std::string_view(argv[2]) == "slicers") {
    h.prefix = "cut";
    #include "slicer_script.inc"
  } else if (argc > 2 && std::string_view(argv[2]) == "techno") {
    h.prefix = "rave";
    #include "techno_script.inc"
  } else if (argc > 2 && std::string_view(argv[2]) == "blues") {
    h.prefix = "blue";
    #include "blues_script.inc"
  } else {
    #include "journey_script.inc"
  }
  std::printf("%d presses, %d pictures\n", h.presses, h.shots);
  return 0;
}
