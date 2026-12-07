// The CHISEL screen: a plain description of what's on it (Model) and a
// renderer that lays it out in the five zones from docs/06-screen.md:
//   status 20 px · B labels 20 px · visual 90 px · parameters 90 px · actions 20 px
#pragma once
#include <array>
#include <string>
#include <vector>

#include "hal/display.hpp"

namespace chisel::screen {

struct Cell {
  std::string label;   // at most 8 characters
  std::string value;   // at most 6 characters
  float bar = -1.0f;   // 0..1, or < 0 for no bar
};

struct Model {
  int track = -1;            // 0-3 draws △ □ ⬡ ○ and the number; -1 draws nothing
  std::string view;          // e.g. TRACK
  std::string device;        // e.g. GRAINS
  std::string page;          // e.g. 1/2
  std::string right;         // e.g. DSP 71%
  int meter = 0;             // 0-4 bars
  std::array<std::string, 3> b;  // what B1-B3 do now; "" or "—" for nothing
  int b_on = -1;             // which B label is inverted (the only on-state B buttons have)
  std::string visual_big;    // M0 uses the visual zone for one big line and a few small ones
  std::vector<std::string> visual_lines;
  std::array<std::array<Cell, 4>, 2> rows;
  int active_row = 0;        // inverted; K1-K3 + ENCODER edit it
  std::array<std::string, 4> acts;  // △ □ ⬡ ○ action pads
  std::string acts_wide;     // if set, one message across the action zone instead
};

// Zone tops, in pixels.
inline constexpr int kStatusY = 0, kBLabelsY = 20, kVisualY = 40, kParamsY = 130, kActsY = 220;

void render(display::Canvas& c, const Model& m);
void draw_shape(display::Canvas& c, int shape, int x, int y, int size, uint32_t rgb);  // 0-3 = △ □ ⬡ ○

}  // namespace chisel::screen
