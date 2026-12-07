// CHISEL's screen palette (docs/06-screen.md). Soft white on black, three inks.
#pragma once
#include <cstdint>

namespace chisel::palette {
inline constexpr uint32_t kBg = 0x0A0A0A;
inline constexpr uint32_t kInk = 0xE9E6DC;    // values, active labels, lines: 15.9:1
inline constexpr uint32_t kDim = 0x9D9B95;    // labels, inactive pages: 7.1:1
inline constexpr uint32_t kFaint = 0x3A3936;  // rules and empty bars only, never text

// Pad colours: Okabe-Ito, one per track (△ □ ⬡ ○).
inline constexpr uint32_t kTrack[4] = {0x56B4E9, 0xF0E442, 0x009E73, 0xD55E00};
}  // namespace chisel::palette
