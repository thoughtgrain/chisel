// M0 · Hello panel. The first CHISEL app: every control shows up on screen,
// every light can be driven, and it always gets out cleanly.
//
//   - Pads light in their column's track colour, brighter with velocity and
//     pressure, back to the low tier on release.
//   - Buttons with LEDs sit at dim and go full while held. B1-B3 have no LEDs,
//     so their held state is the inverted label on screen.
//   - SHIFT tapped alone toggles HELP (just a flag in M0); SHIFT held with
//     another control is a shift combo, as the spec says.
//   - PAD BANK steps A-H and lights CC 57-64, to test whether those are the
//     bank lights.
//   - The encoder shows its raw byte, to settle which value is clockwise.
//   - Holding SHIFT + STOP for one second asks to quit.
#pragma once
#include <array>
#include <cstdint>
#include <string>

#include "hal/surface.hpp"
#include "ui/screen.hpp"

namespace chisel {

class App {
 public:
  explicit App(surface::Port& out) : out_(out) {}

  void start();                                           // initial lights
  void handle(const surface::Event& e, int64_t now_ms);
  void tick(int64_t now_ms);                              // timers (the quit hold)
  void shutdown();                                        // every light off
  bool quit_requested() const { return quit_; }
  bool help() const { return help_; }
  screen::Model model() const;

  static constexpr int64_t kQuitHoldMs = 1000;

 private:
  void light(surface::Button b, surface::Level l);
  void pad_light(int pad, int brightness);  // 0-127
  void note(std::string big, std::string small = {});

  surface::Port& out_;
  std::array<bool, surface::kButtonCount> held_{};
  std::array<surface::Level, surface::kButtonCount> led_{};
  std::array<int, 6> controls_{};  // K1, K2, K3, MAIN VOLUME, FADER, encoder total
  int bank_ = 0;
  bool help_ = false;
  bool shift_combo_ = false;  // another control was used while SHIFT was down
  int64_t quit_hold_since_ = -1;
  bool quit_ = false;
  std::string big_ = "HELLO PANEL";
  std::string small_ = "Press, turn or slide anything.";
  int last_pad_ = 0;
};

}  // namespace chisel
