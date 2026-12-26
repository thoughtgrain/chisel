// The MAGPIE screen: a plain description of what's on it (Model) and a
// renderer that lays it out in the five zones from docs/06-screen.md:
//   status 20 px · B labels 20 px · visual 90 px · parameters 90 px · actions 20 px
#pragma once
#include <array>
#include <string>
#include <vector>

#include "dsp/device.hpp"
#include "hal/display.hpp"

namespace magpie::screen {

struct Cell {
  std::string label;   // at most 8 characters
  std::string value;   // at most 6 characters
  float bar = -1.0f;   // 0..1, or < 0 for no bar
  int mods = 0;        // which modulators move it: bits for △ □ ⬡ ○ and LEAN
  float knob = -1.0f;  // where the physical knob sits while it hasn't caught the value yet
};

struct Model {
  int track = -1;            // 0-3 draws △ □ ⬡ ○ and the number; -1 draws nothing
  std::string view;          // e.g. TRACK
  std::string device;        // e.g. GRAINS
  std::string page;          // e.g. 1/2
  std::string right;         // e.g. DSP 71%
  int meter = 0;             // 0-4 bars
  bool rec = false;          // something is recording: a red REC in the status bar
  std::array<std::string, 3> b;  // what B1-B3 do now; "" or "—" for nothing
  int b_on = -1;             // which B label is inverted (the only on-state B buttons have)
  // The visual zone (90 px). One of these, chosen by vis:
  enum class Vis { Text, Device, Lane, Scenes, Meters, Macros, Mod, Steps, Grid, Arp, List, Help, Tape, Press, Values, Song, Name } vis = Vis::Text;
  std::string visual_big;    // Text: one big line and a few small ones
  std::vector<std::string> visual_lines;
  dsp::Visual dv;            // Device: the device's picture
  std::vector<std::string> items, notes;  // Lane (8 boxes), List rows, Help (title, text)
  std::vector<int> flags;    // per item: 1 = focused/current, 2 = off/disabled, 4 = empty
  std::array<float, 16> vals{};   // Meters, Macros, Steps (0-1)
  std::array<int, 16> states{};
  // Grid: rows of 16 step cells (STEP view: all four pages, or STRIKE's eight voices),
  // same state codes as Steps. Labels are optional, one per row.
  std::vector<int> grid;
  int grid_rows = 0, grid_row_sel = -1, grid_col_sel = -1;
  std::vector<std::string> grid_labels;
  std::vector<std::array<int8_t, 5>> grid_notes;  // a synth's steps: how high each note is, 0-100, -1 none. A held step has the one it holds
  // The whole pattern in a strip over the sixteen, once it's longer than them. 0 nothing, 1 another drum, 2 it plays, +4 playing now
  std::vector<int> strip;
  int strip_page = 0;
  int steps_left = 0;                              // where the sixteen begin: the same place on every tab
  std::string grid_lo, grid_hi;                    // the lowest and highest, when there's one row
  // STEPS: one setting across the sixteen steps, under the grid. -1: as the sound has it (lane_base); -2: past the end
  std::vector<float> lane;
  float lane_base = 0;
  std::string lane_label;
  // EFFECTS: the chain, above the picture
  std::vector<std::string> chain;
  std::vector<bool> chain_on;
  int chain_sel = -1;
  // Arp: the rhythm (grid, one row of up to 32) over a trail of the notes it played:
  // (column 0-31, oldest to now; pitch 0-1). Labels: the lowest and highest note.
  std::vector<std::pair<int, float>> trail;
  std::string trail_lo, trail_hi;   // Scenes/Steps: 0 empty, 1 stored/on, 2 playing/playhead, 3 cued/accent
  int index = 0;             // List highlight, Steps playhead, Mod type
  std::string tag;           // Scenes bank letter, Mod shape name
  std::vector<std::string> help_on;  // Help: ids of controls with a job here
  std::string help_hit;              // Help: the control last pressed
  std::string overlay;       // a one-line message over the visual
  bool overlay_low = false;
  float progress = -1;       // 0 to 1: a bar over the visual, with progress_text on it
  std::string progress_text;
  std::array<std::array<Cell, 4>, 2> rows;
  bool large = false;        // LARGE: three settings at twice the size instead of the picture, and bigger lists
  int active_row = 0;        // inverted; K1-K3 + ENCODER edit it
  std::array<std::string, 4> acts;  // △ □ ⬡ ○ action pads
  std::string acts_wide;     // if set, one message across the action zone instead
};

// Zone tops, in pixels.
inline constexpr int kStatusY = 0, kBLabelsY = 20, kVisualY = 40, kParamsY = 130, kActsY = 220;

void render(display::Canvas& c, const Model& m);
void draw_shape(display::Canvas& c, int shape, int x, int y, int size, uint32_t rgb);  // 0-3 = △ □ ⬡ ○

}  // namespace magpie::screen
