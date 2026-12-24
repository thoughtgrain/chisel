// Monospace text from the baked fonts in firmware/gen.
#pragma once
#include <string_view>

#include "hal/display.hpp"

namespace magpie::text {
enum class Font { Label, Value };  // 11 px regular, 18 px bold
int cell_width(Font f);
int cell_height(Font f);
int ascent(Font f);
int width(Font f, std::string_view utf8);  // in pixels
// Draws with the top of the cell at y; returns the x after the last glyph.
// Characters the font doesn't have draw as '?'.
int draw(display::Canvas& c, int x, int y, std::string_view utf8, uint32_t rgb, Font f);
int draw_big(display::Canvas& c, int x, int y, std::string_view utf8, uint32_t rgb, Font f);  // twice the size
}  // namespace magpie::text
