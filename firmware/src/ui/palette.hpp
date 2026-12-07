// CHISEL's screen palette (docs/06-screen.md). Soft white on black, three inks.
#pragma once
#include <cstdint>

namespace chisel::palette {
inline constexpr uint32_t kBg = 0x0A0A0A;
inline constexpr uint32_t kInk = 0xE9E6DC;    // values, active labels, lines: 15.9:1
inline constexpr uint32_t kDim = 0x9D9B95;    // labels, inactive pages: 7.1:1
inline constexpr uint32_t kFaint = 0x3A3936;  // rules and empty bars only, never text

// Red means recording, and nothing else: on the screen (7.1:1 on kBg, so it
// clears the same AAA bar as text) and on the pads. No track colour is red.
inline constexpr uint32_t kRec = 0xFF6B5E;
inline constexpr uint32_t kRecPad = 0xFF0000;

// Pad colours: Okabe-Ito, one per track (△ □ ⬡ ○). ○ is reddish purple, not vermillion, so red stays for recording.
inline constexpr uint32_t kTrack[4] = {0x56B4E9, 0xF0E442, 0x009E73, 0xCC79A7};
}  // namespace chisel::palette
