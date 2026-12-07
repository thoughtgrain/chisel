// Host tests for M0. No framework: each CHECK prints the failing line, and the
// process exits non-zero if anything failed.
#include <cstdio>
#include <string>
#include <vector>

#include "core/app.hpp"
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/surface.hpp"
#include "ui/palette.hpp"
#include "ui/screen.hpp"
#include "ui/text.hpp"

namespace {
int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                         \
  do {                                                                      \
    if (cond) ++g_pass;                                                     \
    else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)

using namespace chisel;
using surface::Button;
using surface::Event;

std::vector<midi::Message> parse(std::vector<uint8_t> bytes) {
  std::vector<midi::Message> out;
  midi::Parser p([&](const midi::Message& m) { out.push_back(m); });
  p.feed(bytes);
  return out;
}

std::vector<Event> events(std::vector<uint8_t> bytes) {
  std::vector<Event> out;
  for (auto& m : parse(bytes))
    if (auto e = surface::decode(m)) out.push_back(*e);
  return out;
}

void test_parser() {
  auto m = parse({0x99, 36, 100, 0xA9, 36, 40, 0x89, 36, 0});
  CHECK(m.size() == 3);
  CHECK(m[0].kind == midi::Kind::NoteOn && m[0].channel == 9 && m[0].data2 == 100);
  CHECK(m[1].kind == midi::Kind::PolyPressure && m[1].data2 == 40);
  CHECK(m[2].kind == midi::Kind::NoteOff);
  // running status, velocity-0 note on, split across feeds
  std::vector<midi::Message> out;
  midi::Parser p([&](const midi::Message& x) { out.push_back(x); });
  std::vector<uint8_t> a = {0xB0, 16}, b = {64, 17, 65, 0x90, 6, 0};
  p.feed(a); p.feed(b);
  CHECK(out.size() == 3);
  CHECK(out[1].kind == midi::Kind::ControlChange && out[1].data1 == 17 && out[1].data2 == 65);
  CHECK(out[2].kind == midi::Kind::NoteOff);
  // SysEx, and a stray real-time byte inside it
  auto s = parse({0xF0, 0x47, 0xF8, 0x7F, 0x5C, 0xF7});
  CHECK(s.size() == 1 && s[0].kind == midi::Kind::SysEx && s[0].sysex == std::vector<uint8_t>({0x47, 0x7F, 0x5C}));
}

void test_panel_map() {
  for (int pad = 1; pad <= 16; ++pad) CHECK(surface::pad_for_note(surface::kPadNotes[pad - 1]) == pad);
  CHECK(!surface::pad_for_note(60));
  // every button note is unique
  for (const auto& a : surface::buttons())
    for (const auto& b : surface::buttons())
      if (a.id != b.id) CHECK(a.note != b.note);
  auto e = events({0x99, surface::kPadNotes[0], 90});  // pad 1
  CHECK(e.size() == 1 && e[0].type == Event::Type::PadDown && e[0].pad == 1 && e[0].value == 90);
  e = events({0x90, 49, 0x7F, 0x80, 49, 0});  // SHIFT down, up
  CHECK(e.size() == 2 && e[0].type == Event::Type::ButtonDown && e[0].button == Button::Shift && e[1].type == Event::Type::ButtonUp);
  // pad notes and button notes overlap, but channels keep them apart: note 36 is pad 2 on ch 10, SAMPLE SELECT on ch 1
  e = events({0x99, 36, 50, 0x90, 36, 0x7F});
  CHECK(e.size() == 2 && e[0].pad == 2 && e[1].button == Button::SampleSelect);
  e = events({0xB0, 16, 10, 0xB0, 19, 20, 0xB0, 20, 30, 0xB0, 100, 0x01, 0xB0, 100, 0x7F});
  CHECK(e.size() == 5);
  CHECK(e[0].control == surface::Control::K1 && e[0].value == 10);
  CHECK(e[1].control == surface::Control::MainVolume);
  CHECK(e[2].control == surface::Control::Fader && e[2].value == 30);
  CHECK(e[3].type == Event::Type::Encoder && e[3].delta == 1);
  CHECK(e[4].delta == -1);
}

void test_lights() {
  CHECK(surface::button_light(Button::B1, surface::Level::Full).empty());  // B1-B3 have no LEDs
  CHECK(surface::button_light(Button::Shift, surface::Level::Dim) == std::vector<uint8_t>({0xB0, 49, 1}));
  CHECK(surface::button_light(Button::Sample, surface::Level::Full) == std::vector<uint8_t>({0xB0, 6, 8}));
  CHECK(surface::bank_light(2, surface::Level::Full) == std::vector<uint8_t>({0xB0, 59, 2}));
  CHECK(surface::bank_light(8, surface::Level::Full).empty());
  CHECK(surface::pad_colour(1, 255, 128, 0) == std::vector<uint8_t>({0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, 0, 127, 64, 0, 0xF7}));
  CHECK(surface::pad_colour(17, 1, 1, 1).empty());
}

struct Rig {
  surface::LoopbackPort port;
  App app{port};
  int64_t t = 0;
  void send(std::vector<uint8_t> bytes, int64_t advance = 0) {
    t += advance;
    for (auto& e : events(std::move(bytes))) app.handle(e, t);
    app.tick(t);
  }
};
std::vector<uint8_t> down(Button b) { return {0x90, surface::info(b).note, 0x7F}; }
std::vector<uint8_t> up(Button b) { return {0x80, surface::info(b).note, 0}; }
std::vector<uint8_t> join(std::vector<std::vector<uint8_t>> parts) {
  std::vector<uint8_t> v;
  for (auto& p : parts) v.insert(v.end(), p.begin(), p.end());
  return v;
}

void test_app() {
  {  // start lights every LED button dim and every pad at the low tier, and nothing for B1-B3
    Rig r;
    r.app.start();
    const auto& w = r.port.written();
    CHECK(!w.empty());
    int pads = 0;
    for (size_t i = 0; i + 4 < w.size(); ++i)
      if (w[i] == 0xF0 && w[i + 4] == 0x65) ++pads;
    CHECK(pads == 16);
  }
  {  // SHIFT tapped alone toggles HELP; SHIFT + a pad doesn't
    Rig r;
    r.app.start();
    r.send(join({down(Button::Shift), up(Button::Shift)}));
    CHECK(r.app.help());
    r.send(join({down(Button::Shift), {0x99, surface::kPadNotes[0], 80}, up(Button::Shift)}));
    CHECK(r.app.help());  // unchanged: that was a combo
    r.send(join({down(Button::Shift), up(Button::Shift)}));
    CHECK(!r.app.help());
  }
  {  // SHIFT + STOP must be held a full second
    Rig r;
    r.app.start();
    r.send(join({down(Button::Shift), down(Button::Stop)}));
    r.send({}, 900);
    CHECK(!r.app.quit_requested());
    r.send({}, 150);
    CHECK(r.app.quit_requested());
  }
  {  // releasing early cancels, and doesn't count as a SHIFT tap
    Rig r;
    r.app.start();
    r.send(join({down(Button::Shift), down(Button::Stop)}));
    r.send(join({up(Button::Stop), up(Button::Shift)}), 500);
    r.send({}, 2000);
    CHECK(!r.app.quit_requested());
    CHECK(!r.app.help());
  }
  {  // held B2 shows as the inverted label: B buttons have no LEDs
    Rig r;
    r.app.start();
    r.send(down(Button::B2));
    CHECK(r.app.model().b_on == 1);
    r.send(up(Button::B2));
    CHECK(r.app.model().b_on == -1);
  }
  {  // LEDs are only sent when they change
    Rig r;
    r.app.start();
    r.port.clear_written();
    r.send(down(Button::Play));
    auto n1 = r.port.written().size();
    r.send(down(Button::Play));
    CHECK(r.port.written().size() == n1);
  }
  {  // shutdown turns everything off
    Rig r;
    r.app.start();
    r.port.clear_written();
    r.app.shutdown();
    CHECK(!r.port.written().empty());
  }
}

void test_render() {
  display::Canvas c;
  screen::Model m;
  m.track = 0;
  m.view = "TRACK";
  m.device = "GRAINS";
  m.b = {"PAGE 2", "MOVE", "DEVICES"};
  m.b_on = 1;
  m.rows[0] = {screen::Cell{"PITCH", "+0", 0.5f}, screen::Cell{"RATE", "1/16", 0.6f}, screen::Cell{"SIZE", "42", 0.42f}, screen::Cell{"CONTOUR", "50", 0.5f}};
  m.active_row = 0;
  screen::render(c, m);
  CHECK(c.at(319, 239) == palette::kBg);
  // B2's inverted label background
  CHECK(c.at(display::kWidth / 2, screen::kBLabelsY + 3) == palette::kInk || c.at(display::kWidth / 2 - 40, screen::kBLabelsY + 3) == palette::kInk);
  // active row label strip is ink
  CHECK(c.at(3, screen::kParamsY + 14) == palette::kInk);
  // nothing outside the three inks and blends of them: every pixel is grey-ish, never coloured
  int coloured = 0;
  for (int y = 0; y < display::kHeight; ++y)
    for (int x = 0; x < display::kWidth; ++x) {
      uint32_t p = c.at(x, y);
      int r = (p >> 16) & 0xFF, g = (p >> 8) & 0xFF, b = p & 0xFF;
      if (std::abs(r - b) > 20 || std::abs(r - g) > 20) ++coloured;
    }
  CHECK(coloured == 0);
  // diff finds exactly the changed area
  display::Canvas c2 = c;
  c2.fill({10, 20, 5, 6}, 0xFFFFFF);
  auto d = display::diff(c2, c);
  CHECK(d.x == 10 && d.y == 20 && d.w == 5 && d.h == 6);
  CHECK(display::diff(c, c).empty());
  // labels and values fit their columns
  CHECK(text::width(text::Font::Label, "CONTOUR◎") <= display::kWidth / 4 - 4);
  CHECK(text::width(text::Font::Value, "STRTCH") <= display::kWidth / 4 - 4);
}
}  // namespace

int main() {
  test_parser();
  test_panel_map();
  test_lights();
  test_app();
  test_render();
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
