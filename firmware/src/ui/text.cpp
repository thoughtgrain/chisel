#include "ui/text.hpp"

#include <algorithm>
#include <cstdint>

#include "../../gen/font_label.inc"
#include "../../gen/font_value.inc"

namespace magpie::text {

namespace {
struct FontData {
  int w, h, ascent, count;
  const char32_t* cps;
  const uint8_t* alpha;  // count * w * h
};

FontData data(Font f) {
  if (f == Font::Label)
    return {fonts::label::kCellW, fonts::label::kCellH, fonts::label::kAscent, fonts::label::kGlyphCount,
            fonts::label::kCodepoints, &fonts::label::kAlpha[0][0]};
  return {fonts::value::kCellW, fonts::value::kCellH, fonts::value::kAscent, fonts::value::kGlyphCount,
          fonts::value::kCodepoints, &fonts::value::kAlpha[0][0]};
}

// Decodes one UTF-8 code point and advances i. Invalid bytes become U+FFFD.
char32_t next(std::string_view s, size_t& i) {
  auto b = static_cast<unsigned char>(s[i++]);
  if (b < 0x80) return b;
  int extra = (b >= 0xF0) ? 3 : (b >= 0xE0) ? 2 : (b >= 0xC0) ? 1 : -1;
  if (extra < 0) return 0xFFFD;
  char32_t cp = b & (0x3F >> extra);
  for (int k = 0; k < extra; ++k) {
    if (i >= s.size()) return 0xFFFD;
    auto c = static_cast<unsigned char>(s[i]);
    if ((c & 0xC0) != 0x80) return 0xFFFD;
    cp = (cp << 6) | (c & 0x3F);
    ++i;
  }
  return cp;
}

int glyph_index(const FontData& d, char32_t cp) {
  if (cp >= 32 && cp <= 126) return static_cast<int>(cp - 32);
  for (int i = 95; i < d.count; ++i)
    if (d.cps[i] == cp) return i;
  return '?' - 32;
}
}  // namespace

int cell_width(Font f) { return data(f).w; }
int cell_height(Font f) { return data(f).h; }
int ascent(Font f) { return data(f).ascent; }

int width(Font f, std::string_view s) {
  int n = 0;
  for (size_t i = 0; i < s.size();) { next(s, i); ++n; }
  return n * data(f).w;
}

int draw(display::Canvas& c, int x, int y, std::string_view s, uint32_t rgb, Font f) {
  const FontData d = data(f);
  for (size_t i = 0; i < s.size();) {
    int g = glyph_index(d, next(s, i));
    const uint8_t* a = d.alpha + static_cast<size_t>(g) * d.w * d.h;
    for (int gy = 0; gy < d.h; ++gy)
      for (int gx = 0; gx < d.w; ++gx)
        if (uint8_t v = a[gy * d.w + gx]) c.blend(x + gx, y + gy, rgb, v);
    x += d.w;
  }
  return x;
}

int draw_big(display::Canvas& c, int x, int y, std::string_view s, uint32_t rgb, Font f) {
  const FontData d = data(f);
  for (size_t i = 0; i < s.size();) {
    const int g = glyph_index(d, next(s, i));
    const uint8_t* a = d.alpha + static_cast<size_t>(g) * d.w * d.h;
    auto at = [&](int gx, int gy) { return gx < 0 || gy < 0 || gx >= d.w || gy >= d.h ? 0 : static_cast<int>(a[gy * d.w + gx]); };
    for (int py = 0; py < d.h * 2; ++py)  // each dot is drawn as four, blended with its neighbours so the edges stay smooth
      for (int px = 0; px < d.w * 2; ++px) {
        const int gx = px / 2, gy = py / 2, nx = gx + (px & 1 ? 1 : -1), ny = gy + (py & 1 ? 1 : -1);
        const int v = (9 * at(gx, gy) + 3 * at(nx, gy) + 3 * at(gx, ny) + at(nx, ny)) / 16;
        if (v > 8) c.blend(x + px, y + py, rgb, static_cast<uint8_t>(std::min(255, std::max(0, (v - 64) * 2))));
      }
    x += d.w * 2;
  }
  return x;
}

}  // namespace magpie::text
