#include "ui/splash.hpp"

#include <cstdint>

#include "ui/palette.hpp"
#include "ui/text.hpp"

namespace magpie::screen {

namespace P = palette;

namespace {
#include "../../gen/magpie.inc"
}

void splash(display::Canvas& c, const std::string& line) {
  c.fill({0, 0, display::kWidth, display::kHeight}, P::kBg);
  const int x0 = (display::kWidth - kBird) / 2, y0 = 18;
  for (int y = 0; y < kBird; ++y)
    for (int x = 0; x < kBird; ++x)
      if (kBirdRows[y][x / 32] >> (31 - x % 32) & 1u) c.fill({x0 + x, y0 + y, 1, 1}, P::kInk);
  auto middle = [&](int y, const std::string& s, uint32_t ink, text::Font f) { text::draw(c, (display::kWidth - text::width(f, s)) / 2, y, s, ink, f); };
  middle(158, "MAGPIE", P::kInk, text::Font::Value);
  middle(184, "FINDERS, KEEPERS", P::kDim, text::Font::Label);
  if (!line.empty()) middle(212, line, P::kInk, text::Font::Label);
}

}  // namespace magpie::screen
