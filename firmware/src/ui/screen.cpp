#include "ui/screen.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "ui/palette.hpp"
#include "ui/text.hpp"

namespace chisel::screen {

using display::Canvas;
using display::Rect;
using text::Font;
namespace P = palette;

namespace {
void line(Canvas& c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
  for (;;) {
    c.blend(x0, y0, rgb, 255);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

// Text clipped to max_chars so a long label can never spill into the next column.
std::string fit(const std::string& s, size_t max_chars) {
  size_t n = 0, i = 0;
  while (i < s.size() && n < max_chars) {
    auto b = static_cast<unsigned char>(s[i]);
    i += b < 0x80 ? 1 : b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : 2;
    ++n;
  }
  return s.substr(0, i);
}

void status(Canvas& c, const Model& m) {
  int x = 6;
  if (m.track >= 0 && m.track < 4) {
    draw_shape(c, m.track, x, 5, 10, P::kInk);
    x = text::draw(c, x + 13, 2, std::to_string(m.track + 1), P::kInk, Font::Label) + 6;
  }
  std::string s = m.view;
  if (!m.device.empty()) s += " · " + m.device;
  if (!m.page.empty()) s += " " + m.page;
  text::draw(c, x, 2, fit(s, 26), P::kInk, Font::Label);
  // meter: 4 small bars at the right edge
  int mx = display::kWidth - 6 - 4 * 5;
  for (int i = 0; i < 4; ++i) c.fill({mx + i * 5, 6, 3, 9}, i < m.meter ? P::kInk : P::kFaint);
  if (!m.right.empty()) {
    std::string r = fit(m.right, 10);
    text::draw(c, mx - 6 - text::width(Font::Label, r), 2, r, P::kInk, Font::Label);
  }
}

void b_labels(Canvas& c, const Model& m) {
  const int w = display::kWidth / 3;
  for (int i = 0; i < 3; ++i) {
    std::string s = fit(m.b[i].empty() ? "—" : m.b[i], 12);
    int x = i * w;
    bool on = i == m.b_on;
    if (on) c.fill({x + 4, kBLabelsY + 1, w - 8, 18}, P::kInk);
    int tx = x + (w - text::width(Font::Label, s)) / 2;
    bool nothing = s == "—";
    text::draw(c, tx, kBLabelsY + 2, s, on ? P::kBg : (nothing ? P::kDim : P::kInk), Font::Label);
  }
  c.fill({0, kVisualY - 1, display::kWidth, 1}, P::kFaint);
}

void visual(Canvas& c, const Model& m) {
  int y = kVisualY + 8;
  if (!m.visual_big.empty()) {
    text::draw(c, 10, y, fit(m.visual_big, 27), P::kInk, Font::Value);
    y += text::cell_height(Font::Value) + 4;
  }
  for (const auto& l : m.visual_lines) {
    if (y + text::cell_height(Font::Label) > kParamsY - 2) break;
    text::draw(c, 10, y, fit(l, 43), P::kDim, Font::Label);
    y += text::cell_height(Font::Label) + 1;
  }
}

void params(Canvas& c, const Model& m) {
  const int cw = display::kWidth / 4, rh = 45;
  for (int r = 0; r < 2; ++r) {
    int y = kParamsY + r * rh;
    bool active = r == m.active_row;
    for (int col = 0; col < 4; ++col) {
      const Cell& cell = m.rows[r][col];
      int x = col * cw + 4;
      if (cell.label.empty()) continue;
      std::string lbl = fit(cell.label, 8) + (col == 3 && active ? "◎" : "");
      if (active) c.fill({x - 2, y + 1, cw - 4, 15}, P::kInk);
      text::draw(c, x, y, lbl, active ? P::kBg : P::kDim, Font::Label);
      text::draw(c, x, y + 16, fit(cell.value, 6), P::kInk, Font::Value);
      if (cell.bar >= 0) {
        int bw = cw - 10;
        c.fill({x, y + 41, bw, 3}, P::kFaint);
        c.fill({x, y + 41, static_cast<int>(std::lround(std::clamp(cell.bar, 0.0f, 1.0f) * static_cast<float>(bw))), 3}, P::kInk);
      }
    }
  }
}

void acts(Canvas& c, const Model& m) {
  c.fill({0, kActsY, display::kWidth, 1}, P::kFaint);
  if (!m.acts_wide.empty()) {
    text::draw(c, 6, kActsY + 3, fit(m.acts_wide, 44), P::kDim, Font::Label);
    return;
  }
  const int w = display::kWidth / 4;
  for (int i = 0; i < 4; ++i) {
    bool none = m.acts[i].empty() || m.acts[i] == "—";
    draw_shape(c, i, i * w + 6, kActsY + 6, 9, none ? P::kFaint : P::kDim);
    text::draw(c, i * w + 19, kActsY + 3, fit(none ? "—" : m.acts[i], 8), P::kDim, Font::Label);
  }
}
}  // namespace

void draw_shape(Canvas& c, int shape, int x, int y, int s, uint32_t rgb) {
  switch (shape) {
    case 0:  // △
      line(c, x, y + s, x + s / 2, y, rgb); line(c, x + s / 2, y, x + s, y + s, rgb); line(c, x, y + s, x + s, y + s, rgb);
      break;
    case 1:  // □
      line(c, x, y, x + s, y, rgb); line(c, x + s, y, x + s, y + s, rgb);
      line(c, x + s, y + s, x, y + s, rgb); line(c, x, y + s, x, y, rgb);
      break;
    case 2: {  // ⬡
      int q = s / 4;
      int px[6] = {x + q, x + s - q, x + s, x + s - q, x + q, x};
      int py[6] = {y, y, y + s / 2, y + s, y + s, y + s / 2};
      for (int i = 0; i < 6; ++i) line(c, px[i], py[i], px[(i + 1) % 6], py[(i + 1) % 6], rgb);
      break;
    }
    default: {  // ○
      double r = s / 2.0, cx = x + r, cy = y + r;
      for (int i = 0; i < 48; ++i) {
        double a0 = i * 2 * M_PI / 48, a1 = (i + 1) * 2 * M_PI / 48;
        line(c, static_cast<int>(std::lround(cx + r * std::cos(a0))), static_cast<int>(std::lround(cy + r * std::sin(a0))),
             static_cast<int>(std::lround(cx + r * std::cos(a1))), static_cast<int>(std::lround(cy + r * std::sin(a1))), rgb);
      }
    }
  }
}

void render(Canvas& c, const Model& m) {
  c.fill({0, 0, display::kWidth, display::kHeight}, P::kBg);
  status(c, m);
  b_labels(c, m);
  visual(c, m);
  params(c, m);
  acts(c, m);
}

}  // namespace chisel::screen
