#include "ui/screen.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "ui/palette.hpp"
#include "ui/pictures.hpp"
#include "ui/text.hpp"

namespace magpie::screen {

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
  if (m.rec) {  // red is only ever recording
    const int w = text::width(Font::Label, "REC");
    c.fill({mx - 6 - w - 10, 7, 6, 6}, P::kRec);
    text::draw(c, mx - 6 - w, 2, "REC", P::kRec, Font::Label);
  } else if (!m.right.empty()) {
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

constexpr int kVx = 10, kVw = display::kWidth - 20;
thread_local int kVy = kVisualY + 4, kVh = 82;  // the drawing area; shorter while the chain is above it, or a lane below

void rect_outline(Canvas& c, Rect r, uint32_t rgb) {
  c.fill({r.x, r.y, r.w, 1}, rgb); c.fill({r.x, r.y + r.h - 1, r.w, 1}, rgb);
  c.fill({r.x, r.y, 1, r.h}, rgb); c.fill({r.x + r.w - 1, r.y, 1, r.h}, rgb);
}

void polyline(Canvas& c, const float* v, int n, int x, int y, int w, int h, uint32_t rgb, float lo = -1, float hi = 1) {
  int px = -1, py = 0;
  for (int i = 0; i < n; ++i) {
    int xx = x + (n > 1 ? i * (w - 1) / (n - 1) : 0);
    int yy = y + h - 1 - static_cast<int>(std::lround((std::clamp(v[i], lo, hi) - lo) / (hi - lo) * static_cast<float>(h - 1)));
    if (px >= 0) line(c, px, py, xx, yy, rgb);
    px = xx; py = yy;
  }
}

void device_picture(Canvas& c, const dsp::Visual& v) {
  using K = dsp::Visual::Kind;
  const int x = kVx, y = kVy, w = kVw, h = kVh;
  switch (v.kind) {
    case K::Wave: case K::Grains: {
      int mid = y + h / 2;
      float spray_from = v.kind == K::Grains && v.nmark > 0 ? v.mark[0] : 2.0f;
      for (int i = 0; i < v.na; ++i) {
        int xx = x + i * w / std::max(1, v.na);
        int hh = std::max(1, static_cast<int>(v.a[static_cast<size_t>(i)] * static_cast<float>(h / 2 - 4)));
        bool lit = static_cast<float>(i) / static_cast<float>(v.na) >= spray_from || v.kind == K::Wave;
        c.fill({xx, mid - hh, std::max(1, w / v.na - 1), hh * 2}, lit ? P::kInk : P::kDim);
      }
      if (v.kind == K::Wave && v.nmark > 0) c.fill({x + static_cast<int>(v.mark[0] * static_cast<float>(w)), y, 2, h}, P::kInk);
      if (v.kind == K::Grains) {
        c.fill({x, y + h - 10, w, 1}, P::kFaint);
        for (int i = 0; i < v.nb; ++i) c.fill({x + static_cast<int>(v.b[static_cast<size_t>(i)] * static_cast<float>(w - 6)), y + h - 8, 6, 6}, P::kInk);
      }
      break;
    }
    case K::Voices: {
      if (v.nmark > 0) {  // the drum the knobs turn is a sample: its shape, over the eight drums
        const int mid = y + (h - 16) / 2, tall = (h - 24) / 2;
        for (int i = 0; i < w; ++i) {
          const auto k = std::min(v.wave.size() - 1, static_cast<size_t>(i) * v.wave.size() / static_cast<size_t>(w));
          const int hh = std::max(1, static_cast<int>(std::min(1.0f, v.wave[k]) * static_cast<float>(tall)));
          c.fill({x + i, mid - hh, 1, 2 * hh}, v.mark[0] >= 0 && static_cast<float>(i) <= v.mark[0] * static_cast<float>(w) ? P::kInk : P::kDim);
        }
        const int dw = 12;
        for (int i = 0; i < 8; ++i) { if (i == v.sel) c.fill({x + i * (dw + 4), y + h - 9, dw, 7}, P::kInk); else if (v.a[static_cast<size_t>(i)] > 0.5f) c.fill({x + i * (dw + 4), y + h - 9, dw, 7}, P::kDim); else rect_outline(c, {x + i * (dw + 4), y + h - 9, dw, 7}, P::kFaint); }
        text::draw(c, x + 8 * (dw + 4) + 6, y + h - 13, fit(v.effect, 22), P::kDim, Font::Label);
        break;
      }
      int cw = w / 8;
      for (int i = 0; i < 8; ++i) {
        int hh = static_cast<int>(v.a[static_cast<size_t>(i)] * static_cast<float>(h - 20));
        c.fill({x + i * cw + 6, y + h - 14 - hh, cw - 12, hh}, i == v.sel ? P::kInk : P::kDim);
        if (i == v.sel) rect_outline(c, {x + i * cw + 2, y + 2, cw - 4, h - 14}, P::kInk);
      }
      int steps = static_cast<int>(v.b[0] * 4.0f + 0.5f);  // APX amount as a 4-step bar
      for (int k = 0; k < 4; ++k) c.fill({x + w - 60 + k * 14, y + h - 8, 12, 6}, k < steps ? P::kInk : P::kFaint);
      break;
    }
    case K::Module: {  // a synth or effect from a file: its sound, live, and what it says about itself
      const bool words = !v.effect.empty();
      if (!v.layers.empty()) {  // the picture it asked for
        const int top = y + 2, hh = (words ? h - 18 : h) - 4;
        int bars = 0;
        for (const auto& l : v.layers) if (l.kind == dsp::Visual::Layer::Kind::Bar) bars = l.bars;
        const int room = w - bars * 14;  // the bars stand at the right
        for (const auto& l : v.layers) {
          const int gap = 8, lx = l.half == 2 ? x + room / 2 + gap / 2 : x, lw = l.half ? room / 2 - gap / 2 : room;
          const auto ink = l.dim ? P::kDim : P::kInk;
          auto at = [&](float a) { return top + hh - 1 - static_cast<int>(std::lround(a * static_cast<float>(hh - 1))); };
          switch (l.kind) {
            case dsp::Visual::Layer::Kind::Line:
              if (l.back >= 0) {  // a ridge: up and to the right the further back it is, and solid, so it hides the ones behind
                const int dx = lw / 6, rise = hh * 3 / 5, rw = lw - dx, rh = hh - rise;
                const int rx = lx + static_cast<int>(std::lround(l.back * static_cast<float>(dx))), ry = top + static_cast<int>(std::lround((1 - l.back) * static_cast<float>(rise)));
                for (int i = 0; i < rw; ++i) {
                  const float fi = static_cast<float>(i) / static_cast<float>(rw - 1) * static_cast<float>(l.a.size() - 1);
                  const auto k = static_cast<size_t>(fi); const size_t k1 = std::min(k + 1, l.a.size() - 1);
                  const int yy = ry + rh - 1 - static_cast<int>(std::lround((l.a[k] + (l.a[k1] - l.a[k]) * (fi - static_cast<float>(k))) * static_cast<float>(rh - 1)));
                  c.fill({rx + i, yy, 1, ry + rh - yy}, P::kBg);
                }
                polyline(c, l.a.data(), static_cast<int>(l.a.size()), rx, ry, rw, rh, ink, 0, 1);
                break;
              }
              polyline(c, l.a.data(), static_cast<int>(l.a.size()), lx, top, lw, hh, ink, 0, 1); break;
            case dsp::Visual::Layer::Kind::Outline:
              for (int i = 0; i < lw; ++i) { const auto k = static_cast<size_t>(i) * l.a.size() / static_cast<size_t>(lw); const int hi = at(l.a[k]), lo = at(l.b[k]); c.fill({lx + i, hi, 1, std::max(1, lo - hi)}, ink); }
              break;
            case dsp::Visual::Layer::Kind::Dot: c.fill({lx + static_cast<int>(l.a[0] * static_cast<float>(lw - 1)) - 3, at(l.b[0]) - 3, 7, 7}, ink); break;
            case dsp::Visual::Layer::Kind::Bar: {
              const int bx = x + w - (l.bars - l.bar) * 14 + 3;
              rect_outline(c, {bx, top, 11, hh}, P::kDim);
              const int fh = static_cast<int>(std::lround(l.a[0] * static_cast<float>(hh - 4)));
              c.fill({bx + 2, top + hh - 2 - fh, 7, fh}, ink);
              break;
            }
          }
        }
        if (words) text::draw(c, x, y + h - 14, fit(v.effect, 42), P::kDim, Font::Label);
        break;
      }
      polyline(c, v.a.data(), v.na, x, y, w, words ? h - 18 : h, P::kInk);
      c.fill({x, y + (words ? h - 18 : h) / 2, w, 1}, P::kFaint);
      if (words) text::draw(c, x, y + h - 14, fit(v.effect, 42), P::kDim, Font::Label);
      break;
    }
    case K::Touch: {  // the life of a note: let go at once (dim), and held (bright), with the finger on it
      const int base = y + h - 15, top = y + 3;
      auto at = [&](float a) { return base - static_cast<int>(std::lround(std::clamp(a, 0.0f, 1.0f) * static_cast<float>(base - top))); };
      const int gw = w - 22;
      for (int i = 0; i < gw; ++i) {  // held: filled under the line, so the two can't be mistaken for each other
        const float fi = static_cast<float>(i) / static_cast<float>(gw - 1) * static_cast<float>(v.na - 1);
        const auto k = static_cast<size_t>(fi);
        const size_t k1 = std::min(k + 1, static_cast<size_t>(v.na - 1));
        const int yy = at(v.a[k] + (v.a[k1] - v.a[k]) * (fi - static_cast<float>(k)));
        if (i % 3 == 0) c.fill({x + i, yy, 1, std::max(1, base - yy)}, P::kFaint);
        c.fill({x + i, yy, 1, 2}, P::kInk);
      }
      polyline(c, v.b.data(), v.nb, x, top, gw, base - top + 1, P::kDim, 0, 1);
      c.fill({x, base, gw, 1}, P::kDim);
      if (v.mark[0] >= 0) {  // where the note under the finger is now
        const int px = x + static_cast<int>(v.mark[0] * static_cast<float>(gw - 1));
        c.fill({px, top, 1, base - top}, P::kInk);
        const auto k = static_cast<size_t>(v.mark[0] * static_cast<float>(v.na - 1));
        c.fill({px - 3, at(v.a[k]) - 3, 7, 7}, P::kInk);
      }
      rect_outline(c, {x + w - 12, top, 12, base - top + 1}, P::kDim);  // how hard it's pressed
      const int ph = static_cast<int>(std::clamp(v.mark[1], 0.0f, 1.0f) * static_cast<float>(base - top - 3));
      c.fill({x + w - 10, base - 1 - ph, 8, ph}, P::kInk);
      text::draw(c, x, base + 2, fit(v.effect, 42), P::kDim, Font::Label);
      break;
    }
    case K::Envelope: {  // the sound, faint; what the envelope leaves of it; and the envelope round it
      const int base = y + h - 15, top = y + 1, gw = w - 22, mid = (base - 2 + top) / 2;
      const auto half = static_cast<float>(mid - top);
      auto env = [&](int i) {
        const float fi = static_cast<float>(i) / static_cast<float>(gw - 1) * static_cast<float>(v.na - 1);
        const auto k = static_cast<size_t>(fi);
        const size_t k1 = std::min(k + 1, static_cast<size_t>(v.na - 1));
        return std::clamp(v.a[k] + (v.a[k1] - v.a[k]) * (fi - static_cast<float>(k)), 0.0f, 1.0f);
      };
      auto px = [&](float a) { return static_cast<int>(std::lround(a * half)); };
      const int off = v.mark[0] >= 0 ? static_cast<int>(v.mark[0] * static_cast<float>(gw - 1)) : gw;
      int was = 0;
      for (int i = 0; i < gw; ++i) {
        const auto b = static_cast<size_t>(i) * v.wave.size() / static_cast<size_t>(gw);
        const float up = v.wave[b], dn = -v.under[b], e = env(i);
        if (up + dn > 0) {
          c.fill({x + i, mid - px(up), 1, px(up) + px(dn) + 1}, P::kFaint);
          c.fill({x + i, mid - px(up * e), 1, px(up * e) + px(dn * e) + 1}, P::kDim);
        }
        const int at = px(e);
        c.fill({x + i, mid - std::max(at, was), 1, std::abs(at - was) + 2}, P::kInk);  // the line you're turning
        c.fill({x + i, mid + std::min(at, was), 1, std::abs(at - was) + 1}, P::kDim);
        was = at;
      }
      if (off < gw) for (int yy = top; yy < base - 2; yy += 4) c.fill({x + off, yy, 1, 2}, P::kInk);  // let go
      rect_outline(c, {x + w - 12, top, 12, base - top - 1}, P::kDim);  // how loud the note is now
      const int ph = static_cast<int>(std::clamp(v.mark[2], 0.0f, 1.0f) * static_cast<float>(base - top - 5));
      c.fill({x + w - 10, base - 4 - ph, 8, ph}, P::kInk);
      char secs[16];
      std::snprintf(secs, sizeof secs, v.mark[1] < 1 ? "%.2f S" : "%.1f S", static_cast<double>(v.mark[1]));
      text::draw(c, x, base + 2, fit(v.effect, 34), P::kDim, Font::Label);
      text::draw(c, x + gw - text::width(Font::Label, secs), base + 2, secs, P::kDim, Font::Label);
      break;
    }
    case K::Tuning: {
      int base = y + h - 16;
      c.fill({x, base, w, 1}, P::kDim);
      for (int i = 0; i < v.na; ++i) {
        int xx = x + static_cast<int>(v.a[static_cast<size_t>(i)] * static_cast<float>(w - 1));
        bool active = false;
        for (int k = 0; k < v.nb; ++k) if (static_cast<int>(v.b[static_cast<size_t>(k)]) == i) active = true;
        c.fill({xx, active ? y + 6 : base - 14, active ? 3 : 1, active ? base - y - 6 : 14}, active ? P::kInk : P::kDim);
      }
      break;
    }
    case K::Table: {
      polyline(c, v.b.data(), v.nb, x, y + 4, w / 2 - 6, h - 20, P::kDim);
      polyline(c, v.a.data(), v.na, x, y + 4, w / 2 - 6, h - 20, P::kInk);
      std::array<float, 64> mix{};
      for (int i = 0; i < 64; ++i) mix[static_cast<size_t>(i)] = dsp::lerp(v.a[static_cast<size_t>(i)], v.b[static_cast<size_t>(i)], v.mark[2]);
      for (int i = 0; i < 63; i += 2) polyline(c, &mix[static_cast<size_t>(i)], 2, x + w / 2 + 6 + i * (w / 2 - 6) / 63, y + 4, (w / 2 - 6) / 31, h - 20, P::kInk);
      c.fill({x, y + h - 8, w, 1}, P::kFaint);
      c.fill({x + static_cast<int>(v.mark[0] * static_cast<float>(w - 6)), y + h - 12, 6, 9}, P::kInk);
      rect_outline(c, {x + static_cast<int>(v.mark[1] * static_cast<float>(w - 6)), y + h - 12, 6, 9}, P::kInk);
      break;
    }
    case K::Swarm: {
      int copies = std::clamp(v.sel, 1, 16);
      for (int k = 0; k < copies; ++k) {
        float off = copies > 1 ? (static_cast<float>(k) / static_cast<float>(copies - 1) - 0.5f) * v.mark[0] * 10.0f : 0.0f;
        polyline(c, v.a.data(), v.na, x + static_cast<int>(off), y + 4, w, h - 8, P::kFaint);
      }
      polyline(c, v.a.data(), v.na, x, y + 4, w, h - 8, P::kInk);
      for (int g = 0; g < static_cast<int>(v.mark[1] * 60.0f); ++g) c.fill({x + (g * 53) % w, y + 4 + (g * 29) % (h - 8), 2, 2}, P::kDim);
      break;
    }
    case K::Eq: {  // what it does to each frequency, 20 Hz to 20 kHz, up to 15 dB either way
      const int hh = h - 9, mid = y + hh / 2;
      for (int i = 0; i < w && v.nb > 1; ++i) {  // the sound, behind it
        const float p = static_cast<float>(i) / static_cast<float>(w - 1) * static_cast<float>(v.nb - 1);
        const auto k = static_cast<size_t>(std::min(p, static_cast<float>(v.nb - 2)));
        const int up = static_cast<int>(dsp::lerp(v.b[k], v.b[k + 1], p - static_cast<float>(k)) * static_cast<float>(hh));
        c.fill({x + i, y + hh - up, 1, up}, P::kFaint);
      }
      for (const auto& [hz, name] : {std::pair{100.0f, "100"}, {1000.0f, "1K"}, {10000.0f, "10K"}}) {
        const int at = x + static_cast<int>(std::log(hz / 20.0f) / std::log(1000.0f) * static_cast<float>(w - 1));
        for (int yy = y; yy < y + hh; yy += 4) c.fill({at, yy, 1, 1}, P::kDim);
        text::draw(c, at + 3, y + hh - 1, name, P::kDim, Font::Label);
      }
      for (int i = 0; i < w; i += 3) c.fill({x + i, mid, 1, 1}, P::kDim);
      int was = mid;
      for (int i = 0; i < w; ++i) {
        const float p = static_cast<float>(i) / static_cast<float>(w - 1) * static_cast<float>(v.na - 1);
        const auto k = static_cast<size_t>(std::min(p, static_cast<float>(v.na - 2)));
        const float db = std::clamp(dsp::lerp(v.a[k], v.a[k + 1], p - static_cast<float>(k)), -15.0f, 15.0f);
        const int yy = mid - static_cast<int>(std::lround(db / 15 * static_cast<float>(hh / 2)));
        if (i > 0) line(c, x + i - 1, was, x + i, yy, P::kInk);
        if (i > 0) line(c, x + i - 1, was + 1, x + i, yy + 1, P::kInk);
        was = yy;
      }
      break;
    }
    case K::Bands: {
      int bw = w / std::max(1, v.na);
      for (int i = 0; i < v.na; ++i) {
        int hh = static_cast<int>(v.a[static_cast<size_t>(i)] * static_cast<float>(h - 4));
        c.fill({x + i * bw + bw / 2 - 1, y + h - hh, 2, hh}, P::kInk);
      }
      break;
    }
    case K::Curve:
      line(c, x + w / 2, y, x + w / 2, y + h, P::kFaint); line(c, x, y + h / 2, x + w, y + h / 2, P::kFaint);
      polyline(c, v.a.data(), v.na, x + w / 2 - h / 2, y, h, h, P::kInk);
      break;
    case K::Taps: {
      for (int i = 0; i < v.na; ++i) {
        int hh = static_cast<int>(v.a[static_cast<size_t>(i)] * static_cast<float>(h - 6));
        c.fill({x + 10 + i * (w - 20) / v.na, y + h - hh, 3, hh}, P::kInk);
      }
      std::array<float, 32> env{};
      for (int i = 0; i < 32; ++i) env[static_cast<size_t>(i)] = std::exp(-static_cast<float>(i) / (1.0f + v.mark[0] * 20.0f)) * v.mark[1];
      polyline(c, env.data(), 32, x, y, w, h, P::kDim, 0, 1);
      break;
    }
    case K::Slices: {
      const int n = std::max(1, v.na);
      auto xof = [&](float t) { return x + static_cast<int>(t * static_cast<float>(w)); };
      if (v.flags == 0 || v.flags == 3) {  // SLICER, and CRUMBS: the sample, a line at every cut, and what's playing in white
        const float a = v.sel >= 0 ? v.a[static_cast<size_t>(v.sel)] : 2, b = v.sel >= 0 ? v.b[static_cast<size_t>(v.sel)] : 2;
        for (int i = 0; i < w; ++i) {
          const float t = static_cast<float>(i) / static_cast<float>(w);
          const int hh = std::max(1, static_cast<int>(v.wave[std::min(v.wave.size() - 1, static_cast<size_t>(t * static_cast<float>(v.wave.size())))] * static_cast<float>(h - 22) / 2));
          c.fill({x + i, y + 10 + (h - 12) / 2 - hh, 1, hh * 2}, t >= a && t < b ? P::kInk : P::kDim);
        }
        for (int k = 0; k < v.na; ++k) { const int at = std::min(x + w - 1, xof(v.a[static_cast<size_t>(k)])); c.fill({at, y + 8, 1, h - 8}, P::kBg); c.fill({at, y, 1, 6}, k == v.sel ? P::kInk : P::kDim); if (k == v.sel) c.fill({at, y, std::max(3, xof(b) - at - 1), 3}, P::kInk); }
        if (v.flags == 3) for (int k = 0; k + 1 < v.nmark; k += 2) {  // a grain: dark round it, so it shows over the piece too
          const int gx = std::clamp(xof(v.mark[static_cast<size_t>(k)]), x, x + w - 3), gy = y + h - 4 - static_cast<int>(v.mark[static_cast<size_t>(k + 1)] * static_cast<float>(h - 16));
          c.fill({gx - 1, gy - 1, 5, 5}, P::kBg); c.fill({gx, gy, 3, 3}, P::kInk);
        }
        else for (int k = 0; k < v.nmark; ++k) c.fill({xof(v.mark[static_cast<size_t>(k)]), y + 8, 2, h - 8}, P::kInk);
      } else if (v.flags == 1) {  // SHUFFLE: what comes when. The loop as it was would be a straight climb
        const int bh = 7;
        for (int k = 0; k < n; ++k) {
          const int x0 = x + k * w / n, x1 = x + (k + 1) * w / n - (n > 32 ? 1 : 2), bw = std::max(2, x1 - x0);
          const float a = v.a[static_cast<size_t>(k)];
          const uint32_t col = k == v.sel ? P::kInk : P::kDim;
          if (k == v.sel) c.fill({x0, y, bw, h}, P::kFaint);
          c.fill({x0, y + h - 1, bw, 1}, P::kFaint);
          if (a < 0) continue;  // a gap
          const int how = static_cast<int>(v.b[static_cast<size_t>(k)]), times = how & 15, by = y + h - 4 - bh - static_cast<int>(a * static_cast<float>(h - bh - 8));
          const Rect box{x0, by, bw, bh};
          if (how & 16) rect_outline(c, box, col);  // backwards: hollow
          else if (times > 1) for (int q = 0; q < times; ++q) { const int qx = x0 + q * bw / times; c.fill({qx, by, std::max(1, bw / times - 1), bh}, col); }
          else c.fill(box, col);
          if (how & 32) c.fill({x0, by + bh + 1, bw, 1}, col);  // an octave down
        }
      } else {  // MOSAIC: the pieces in order, lit where it's finding them
        for (int k = 0; k < n; ++k) {
          const int x0 = x + k * w / n, bw = std::max(1, (k + 1) * w / n - k * w / n - 1), hh = std::max(2, static_cast<int>(v.a[static_cast<size_t>(k)] * static_cast<float>(h - 6)));
          const float on = v.b[static_cast<size_t>(k)];
          c.fill({x0, y + h - hh, bw, hh}, P::kFaint);
          if (on > 0.02f) { const int lit = std::max(2, static_cast<int>(static_cast<float>(hh) * std::min(1.0f, on))); c.fill({x0, y + h - lit, bw, lit}, P::kInk); }
          else c.fill({x0, y + h - hh, bw, 2}, P::kDim);
        }
      }
      break;
    }
    case K::Stream: case K::Looper: case K::Sampler: case K::Stretch:
      pictures::sample(c, v, {x, y, w, h});
      break;
    case K::Effect: {
      if (pictures::insert(c, v, {x, y, w, h})) break;
      std::array<float, 64> pts{};
      const std::string& e = v.effect;
      for (int i = 0; i < 64; ++i) {
        float t = static_cast<float>(i) / 63;
        float yv = 0;
        if (e == "filter") yv = t < 0.55f ? 0.6f : 0.6f + 0.35f * std::exp(-(t - 0.6f) * (t - 0.6f) * 400) - (t - 0.55f) * 2.5f;
        else if (e == "comb") yv = 0.5f + 0.4f * std::cos(t * 50) * (1 - t * 0.5f);
        else if (e == "eq") yv = 0.5f + 0.3f * std::exp(-(t - 0.25f) * (t - 0.25f) * 80) - 0.2f * std::exp(-(t - 0.7f) * (t - 0.7f) * 60);
        else if (e == "mod") yv = 0.5f + 0.4f * std::sin(t * 15.7f);
        else if (e == "gate") yv = (static_cast<int>(t * 8) % 2) ? 0.1f : 0.9f;
        else if (e == "comp") yv = t < 0.55f ? t : 0.55f + (t - 0.55f) * 0.25f;
        else if (e == "crush") yv = std::floor((0.5f + 0.45f * std::sin(t * 12.6f)) * 6) / 6;
        else if (e == "curve") yv = 0.5f + 0.45f * std::tanh((t - 0.5f) * 6);
        else yv = std::exp(-t * 4) * (0.6f + 0.4f * ((i % 8) == 0));  // decay with taps
        pts[static_cast<size_t>(i)] = yv;
      }
      polyline(c, pts.data(), 64, x, y + 4, w, h - 8, P::kInk, 0, 1);
      break;
    }
    case K::None: break;
  }
}

void lane_boxes(Canvas& c, const Model& m) {
  // 2 rows x 4, laid out like pads 9-12 over 5-8
  const int bw = (kVw - 9) / 4, bh = (kVh - 3) / 2;
  for (int i = 0; i < 8 && i < static_cast<int>(m.items.size()); ++i) {
    int col = i % 4, row = i / 4;
    Rect r{kVx + col * (bw + 3), kVy + row * (bh + 3), bw, bh};
    int f = i < static_cast<int>(m.flags.size()) ? m.flags[static_cast<size_t>(i)] : 0;
    bool focus = f & 1, off = f & 2, empty = f & 4;
    if (focus) c.fill(r, P::kInk);
    else if (!empty) rect_outline(c, r, off ? P::kFaint : P::kDim);
    uint32_t tc = focus ? P::kBg : (off || empty ? P::kDim : P::kInk);
    text::draw(c, r.x + 4, r.y + 4, fit(m.items[static_cast<size_t>(i)], 10), tc, Font::Label);
    if (i < static_cast<int>(m.notes.size())) text::draw(c, r.x + 4, r.y + 20, fit(m.notes[static_cast<size_t>(i)], 10), focus ? P::kBg : P::kDim, Font::Label);
  }
}

void list(Canvas& c, const Model& m) {
  const int rh = 16, rows = std::clamp((kParamsY - kVy) / rh, 1, 5);  // four with the chain above it: a fifth would be under the settings
  int n = static_cast<int>(m.items.size());
  int start = std::clamp(m.index - 2, 0, std::max(0, n - rows));
  for (int k = 0; k < rows && start + k < n; ++k) {
    int i = start + k;
    int y = kVy + k * rh;
    int f = i < static_cast<int>(m.flags.size()) ? m.flags[static_cast<size_t>(i)] : 0;
    bool on = i == m.index, off = f & 2;
    if (on) c.fill({kVx - 4, y, kVw + 8, rh}, P::kInk);
    std::string label = fit(m.items[static_cast<size_t>(i)], 28) + ((f & 1) ? " <" : "");
    text::draw(c, kVx, y, label, on ? P::kBg : (off ? P::kDim : P::kInk), Font::Label);
    if (i < static_cast<int>(m.notes.size())) {
      std::string note = fit(m.notes[static_cast<size_t>(i)], 10);
      text::draw(c, kVx + kVw - text::width(Font::Label, note), y, note, on ? P::kBg : P::kDim, Font::Label);
    }
  }
}

void cells(Canvas& c, const Model& m, int count, int per_row) {
  // SCENE grid (16, top row = 13-16) and STEP cells (16 in a row)
  int rows = (count + per_row - 1) / per_row;
  int cw = (kVw - 3 * (per_row - 1)) / per_row, ch = std::min(20, (kVh - 3 * (rows - 1)) / rows);
  for (int i = 0; i < count; ++i) {
    int row = m.vis == Model::Vis::Scenes ? 3 - i / per_row : i / per_row;
    Rect r{kVx + (i % per_row) * (cw + 3), kVy + row * (ch + 3) + (m.vis == Model::Vis::Steps ? kVh / 2 - ch : 0), cw, ch};
    int st = m.states[static_cast<size_t>(i)];
    if (m.vis == Model::Vis::Steps) {
      // 0 off, 2 on, 3 accent, 4 on with locks, 5 locks only (trigless), 6 past the end; +16 = playhead
      const int b = st & 15;
      if (b == 6) { c.fill({r.x + r.w / 2 - 1, r.y + r.h / 2 - 1, 2, 2}, P::kFaint); }
      else if (b == 2 || b == 3 || b == 4) c.fill(r, P::kInk);
      else rect_outline(c, r, b == 5 ? P::kDim : P::kFaint);
      if (b == 3) rect_outline(c, {r.x - 1, r.y - 1, r.w + 2, r.h + 2}, P::kInk);
      if (b == 4) c.fill({r.x + r.w - 6, r.y + 2, 4, 4}, P::kBg);   // a notch: this step carries locks
      if (b == 5) c.fill({r.x + r.w / 2 - 2, r.y + r.h / 2 - 2, 4, 4}, P::kInk);
      if (st & 16) c.fill({r.x, r.y - 5, cw, 2}, P::kInk);
      if (i == m.index) c.fill({r.x, r.y + ch + 3, cw, 3}, P::kInk);
      continue;
    }
    if (st == 2) c.fill(r, P::kInk);  // playing
    else if (st == 1 || st == 3) c.fill(r, P::kDim);
    else rect_outline(c, r, P::kFaint);
    if (st == 3) text::draw(c, r.x + (r.w - text::width(Font::Label, "NEXT")) / 2, r.y + (r.h - text::cell_height(Font::Label)) / 2, "NEXT", P::kBg, Font::Label);
    if (i == m.index) {  // the ENCODER's: a frame of its own, with a gap, so it shows on a bright one too
      for (int e = 0; e < 2; ++e) rect_outline(c, {r.x + e, r.y + e, r.w - 2 * e, r.h - 2 * e}, P::kInk);
      for (int e = 2; e < 4; ++e) rect_outline(c, {r.x + e, r.y + e, r.w - 2 * e, r.h - 2 * e}, P::kBg);
    }
  }
  if (!m.tag.empty()) text::draw(c, kVx + kVw - text::width(Font::Value, m.tag), kVy + kVh - 26, m.tag, P::kDim, Font::Value);
}

// The song: its parts in a row, the one playing filled in, the one under the cursor boxed, and the whole of it as a line below.
void song(Canvas& c, const Model& m) {
  const int n = static_cast<int>(m.items.size()), show = 6, w = kVw / show;
  const int first = std::clamp(m.index - 2, 0, std::max(0, n - show));
  text::draw(c, kVx, kVy, fit(m.visual_big, 42), P::kInk, Font::Label);
  for (int k = 0; k < show && first + k < n; ++k) {
    const auto i = static_cast<size_t>(first + k);
    const Rect r{kVx + k * w + 1, kVy + 21, w - 4, 42};
    const bool playing = m.flags[i] & 1, next = m.flags[i] & 2, add = i + 1 == m.items.size();
    if (playing) c.fill(r, P::kInk); else rect_outline(c, r, add ? P::kFaint : P::kDim);
    if (static_cast<int>(i) == m.index) for (int e = 1; e <= 2; ++e) rect_outline(c, {r.x - e, r.y - e, r.w + 2 * e, r.h + 2 * e}, P::kInk);
    const uint32_t ink = playing ? P::kBg : P::kInk;
    if (add) { text::draw(c, r.x + (r.w - text::width(Font::Label, "+ ADD")) / 2, r.y + 13, "+ ADD", P::kInk, Font::Label); continue; }
    text::draw(c, r.x + (r.w - text::width(Font::Value, m.items[i])) / 2, r.y + 1, m.items[i], ink, Font::Value);
    const std::string bars = next ? "NEXT" : m.notes[i];
    text::draw(c, r.x + (r.w - text::width(Font::Label, bars)) / 2, r.y + 25, bars, ink, Font::Label);
  }
  int total = 0;
  for (size_t i = 0; i + 1 < m.flags.size(); ++i) total += m.flags[i] >> 2;
  if (!total) return;
  const int y = kVy + 72;
  int at = 0;
  for (size_t i = 0; i + 1 < m.flags.size(); ++i) {
    const int bars = m.flags[i] >> 2, x0 = kVx + at * kVw / total, x1 = kVx + (at + bars) * kVw / total;
    c.fill({x0, y, std::max(1, x1 - x0 - 2), 5}, static_cast<int>(i) == m.index ? P::kDim : P::kFaint);
    at += bars;
  }
  const int to = static_cast<int>(m.vals[0] * static_cast<float>(kVw));
  if (to > 0) { c.fill({kVx, y + 1, to, 3}, P::kInk); c.fill({kVx + to - 1, y - 3, 3, 11}, P::kInk); }
}

// Naming: what it's called so far, and the letters either side of this one.
void naming(Canvas& c, const Model& m) {
  const std::string& s = m.items.empty() ? m.visual_big : m.items[0];
  const int cw = text::cell_width(Font::Value), x0 = kVx + 4, y = kVy + 8;
  const bool fresh = !m.flags.empty() && m.flags[0];
  if (fresh) c.fill({x0 - 4, y - 2, static_cast<int>(s.size()) * cw + 8, text::cell_height(Font::Value) + 4}, P::kInk);  // chosen, all of it: the first letter replaces it
  for (size_t i = 0; i < s.size(); ++i) text::draw(c, x0 + static_cast<int>(i) * cw, y, std::string(1, s[i]), fresh ? P::kBg : P::kInk, Font::Value);
  if (!fresh) c.fill({x0 + m.index * cw, y + text::cell_height(Font::Value) + 1, cw - 1, 3}, P::kInk);
  const int lw = kVw / 13, ly = kVy + 52;
  for (size_t k = 0; k < m.visual_big.size() && k < 13; ++k) {
    const int x = kVx + static_cast<int>(k) * lw;
    const char ch = m.visual_big[k];
    if (k == 6) c.fill({x, ly - 2, lw, 22}, P::kInk);
    if (ch == ' ') { if (k == 6 || (m.index < static_cast<int>(s.size()))) c.fill({x + lw / 2 - 5, ly + 13, 10, 2}, k == 6 ? P::kBg : P::kDim); continue; }
    text::draw(c, x + (lw - text::cell_width(Font::Label)) / 2, ly, std::string(1, ch), k == 6 ? P::kBg : P::kDim, Font::Label);
  }
}

// The whole pattern, sixteen columns wide however long it is, with a box round the sixteen below it.
void strip(Canvas& c, const Model& m) {
  const int w = (kVw - m.steps_left) / 16 * 16, x0 = kVx + m.steps_left, y = kVisualY + 2, n = static_cast<int>(m.strip.size());
  text::draw(c, kVx, y + 7 - text::ascent(Font::Label), std::to_string(n), P::kDim, Font::Label);
  for (int k = 0; k < n; ++k) {
    const int a = x0 + k * w / n, b = x0 + (k + 1) * w / n, cw = std::max(1, b - a - (n > 64 ? 1 : 2)), st = m.strip[static_cast<size_t>(k)];
    const bool here = k / 16 == m.strip_page;
    if (st & 4) c.fill({a, y - 1, std::max(2, cw), 8}, P::kInk);
    else if (st & 2) c.fill({a, y, cw, 6}, here ? P::kInk : P::kDim);
    else if (st & 1) c.fill({a, y + 2, cw, 2}, P::kDim);
    else if (n <= 64 || k % 4 == 0) c.fill({a + cw / 2, y + 3, 1, 1}, P::kDim);
  }
  const int from = m.strip_page * 16, to = std::min(n, from + 16), a = x0 + from * w / n, b = x0 + to * w / n;
  rect_outline(c, {a - 2, y - 2, b - a + 2, 10}, P::kInk);
}

// Every fourth step's number, over the columns. Where the columns begin after them.
int step_numbers(Canvas& c, const Model& m, int cw, int y) {
  if (m.strip.empty() || kVh < 60) return 0;
  for (int i = 0; i < 16; i += 4) if (const int s = m.strip_page * 16 + i; s < static_cast<int>(m.strip.size())) text::draw(c, kVx + m.steps_left + i * cw, y + 8 - text::ascent(Font::Label), std::to_string(s + 1), P::kDim, Font::Label);
  return 11;
}

// STEP view's grid: every row of 16 at once. A mark above the selected column and
// beside the selected row cross at the selected step; the playing step is outlined.
// Off = faint outline, on = dim, accent = full ink, a notch = locks, a dot = locks only.
void step_grid(Canvas& c, const Model& m) {
  const int rows = std::max(1, m.grid_rows);
  int left = std::max(8, m.steps_left);
  for (const auto& l : m.grid_labels) left = std::max(left, text::width(Font::Label, l) + 6);
  for (const auto* l : {&m.grid_lo, &m.grid_hi}) left = std::max(left, text::width(Font::Label, *l) + 6);
  const bool tight = rows > 4 && !m.grid_labels.empty();  // STRIKE's eight, each with its name: a row is as tall as its capitals
  const int cw = (kVw - left) / 16;
  const int top = tight ? 1 : rows == 1 ? std::max(6, step_numbers(c, m, cw, kVy) + 3) : 6;
  const int pitch = (kVh - top) / rows, ch = std::max(3, pitch - (rows > 4 ? 2 : 4));
  if (tight && m.grid_row_sel >= 0 && m.grid_row_sel < static_cast<int>(m.grid_labels.size())) {
    const int y = kVy + top + m.grid_row_sel * pitch + ch;
    c.fill({kVx - 3, y - 9, left, 10}, P::kInk);
    text::draw(c, kVx, y - text::ascent(Font::Label), m.grid_labels[static_cast<size_t>(m.grid_row_sel)], P::kBg, Font::Label);
  }
  for (int r = 0; r < rows; ++r) {
    const int y = kVy + top + r * pitch;
    const bool sel = r == m.grid_row_sel;
    if (!m.grid_labels.empty() && r < static_cast<int>(m.grid_labels.size()) && pitch >= 14)
      text::draw(c, kVx, y + (ch - 16) / 2, m.grid_labels[static_cast<size_t>(r)], sel ? P::kInk : P::kDim, Font::Label);
    else if (tight && r < static_cast<int>(m.grid_labels.size())) {
      if (!sel) text::draw(c, kVx, y + ch - text::ascent(Font::Label), m.grid_labels[static_cast<size_t>(r)], P::kDim, Font::Label);
    }
    else if (!m.grid_lo.empty() && ch < 24) {}  // too short for two names
    else if (!m.grid_lo.empty()) { text::draw(c, kVx, y + ch - 14, m.grid_lo, P::kDim, Font::Label); if (!m.grid_hi.empty()) text::draw(c, kVx, y - 3, m.grid_hi, P::kDim, Font::Label); }
    else if (sel && rows > 1) c.fill({kVx, y, 4, ch}, P::kInk);
    for (int i = 0; i < 16; ++i) {
      const size_t k = static_cast<size_t>(r * 16 + i);
      if (k >= m.grid.size()) break;
      const int st = m.grid[k], b = st & 15;
      Rect cell{kVx + left + i * cw, y, cw - 2, ch};
      if (b == 6) { c.fill({cell.x + cell.w / 2 - 1, cell.y + cell.h / 2, 2, 1}, P::kFaint); continue; }
      if (k < m.grid_notes.size() && cell.h >= 10 && (b == 2 || b == 3 || b == 4 || b == 8)) {  // a synth's notes, as high as they are
        const int nh = cell.h >= 40 ? 7 : cell.h >= 20 ? 4 : 2;
        const bool begins = b != 8;
        if (begins) { c.fill(cell, P::kFaint); if (b == 3) rect_outline(c, cell, P::kInk); } else rect_outline(c, cell, P::kFaint);
        for (int h : m.grid_notes[k]) if (h >= 0) {
          const int ny = cell.y + cell.h - 1 - nh - h * (cell.h - nh - 2) / 100;
          if (begins) c.fill({cell.x + 1, ny, cell.w - 1, nh}, P::kInk); else c.fill({cell.x - 2, ny + (nh > 3 ? 1 : 0), cell.w + 1, nh > 3 ? nh - 2 : nh}, P::kDim);  // tied: the same note goes on, a little thinner
        }
        if (b == 4) c.fill({cell.x + cell.w - 4, cell.y + 1, 3, 2}, P::kInk);
        if (begins && st & 32) c.fill({cell.x + 1, cell.y + cell.h - 1, cell.w - 2, 1}, P::kDim);
        if (st & 16) rect_outline(c, {cell.x - 1, cell.y - 1, cell.w + 2, cell.h + 2}, P::kInk);
        continue;
      }
      if (b == 8) { c.fill({cell.x - 2, cell.y + cell.h / 2 - 2, cell.w + 2, 4}, P::kDim); if (st & 16) rect_outline(c, {cell.x - 1, cell.y - 1, cell.w + 2, cell.h + 2}, P::kInk); continue; }  // a note still sounding
      if (b == 7) { rect_outline(c, cell, P::kFaint); c.fill({cell.x + 2, cell.y + 2, std::max(1, cell.w - 4), std::max(1, cell.h - 4)}, P::kFaint); if (st & 16) rect_outline(c, {cell.x - 1, cell.y - 1, cell.w + 2, cell.h + 2}, P::kInk); continue; }  // GEN's pulse
      if (b == 2 || b == 4) c.fill(cell, P::kDim);
      else if (b == 3) c.fill(cell, P::kInk);
      else rect_outline(c, cell, P::kFaint);
      if (b == 4 && cell.h >= 5) c.fill({cell.x + cell.w - 4, cell.y + 1, 3, 2}, P::kBg);
      if (st & 32 && cell.h >= 5) c.fill({cell.x + 1, cell.y + cell.h - 3, cell.w - 2, 1}, P::kBg);  // a line along the floor: leaned on
      if (b == 5) c.fill({cell.x + cell.w / 2 - 1, cell.y + cell.h / 2 - 1, 3, std::min(3, cell.h - 2)}, P::kInk);
      if (st & 16) rect_outline(c, {cell.x - 1, cell.y - 1, cell.w + 2, cell.h + 2}, P::kInk);
    }
  }
  if (m.grid_col_sel >= 0) c.fill({kVx + left + m.grid_col_sel * cw, tight ? kVy - (m.strip.empty() ? 4 : 2) : kVy + top - 4, cw - 2, tight && !m.strip.empty() ? 2 : 3}, P::kInk);
}

// One setting across the steps, lined up under the grid's columns. A solid bar is a step's own
// value; the line it stands beside is what the other steps have.
void lane_bars(Canvas& c, const Model& m, int y, int h) {
  int left = std::max(8, m.steps_left);
  for (const auto* l : {&m.grid_lo, &m.grid_hi}) left = std::max(left, text::width(Font::Label, *l) + 6);
  for (const auto& l : m.grid_labels) left = std::max(left, text::width(Font::Label, l) + 6);
  const int cw = (kVw - left) / 16;
  c.fill({0, y - 16, display::kWidth, 1}, P::kFaint);
  text::draw(c, kVx, y - 15, fit(m.lane_label + " ON EACH STEP", 40), P::kDim, Font::Label);
  const int base = std::max(1, static_cast<int>(std::clamp(m.lane_base, 0.0f, 1.0f) * static_cast<float>(h)));
  for (size_t i = 0; i < m.lane.size() && i < 16; ++i) {
    const int x = kVx + left + static_cast<int>(i) * cw;
    if (m.lane[i] < -1.5f) { c.fill({x + (cw - 2) / 2 - 1, y + h - 1, 2, 1}, P::kFaint); continue; }
    if (m.lane[i] < 0) { c.fill({x, y + h - base, cw - 2, 2}, P::kDim); continue; }
    const int hh = std::max(2, static_cast<int>(std::clamp(m.lane[i], 0.0f, 1.0f) * static_cast<float>(h)));
    c.fill({x, y + h - hh, cw - 2, hh}, P::kInk);
  }
}

// VALUES: the same bars as tall as they go. Under each, a block where a step plays; the picked one is
// boxed, and the one playing has a line over it.
void value_bars(Canvas& c, const Model& m) {
  const int cw = (kVw - m.steps_left) / 16, up = step_numbers(c, m, cw, kVy), y = kVy + 4 + up, h = kVh - 18 - up;
  const int base = std::max(1, static_cast<int>(std::clamp(m.lane_base, 0.0f, 1.0f) * static_cast<float>(h)));
  for (size_t i = 0; i < m.lane.size() && i < 16; ++i) {
    const int x = kVx + m.steps_left + static_cast<int>(i) * cw, w = cw - 2, st = m.states[i];
    if (m.lane[i] < -1.5f) c.fill({x + w / 2 - 1, y + h - 1, 3, 1}, P::kFaint);
    else if (m.lane[i] < 0) c.fill({x, y + h - base, w, 2}, P::kDim);
    else { const int hh = std::max(2, static_cast<int>(std::clamp(m.lane[i], 0.0f, 1.0f) * static_cast<float>(h))); c.fill({x, y + h - hh, w, hh}, st & 8 ? P::kInk : P::kDim); }
    if (st & 1) c.fill({x, y + h + 4, w, 8}, P::kInk); else if (st & 4) c.fill({x - 2, y + h + 6, w + 2, 4}, P::kDim); else c.fill({x + w / 2 - 2, y + h + 8, 4, 1}, P::kDim);  // a full block: something plays. A dash: nothing does
    if (st & 8) rect_outline(c, {x - 2, y - 2, w + 4, h + 16}, P::kInk);
    if (st & 2) c.fill({x, y - 4, w, 2}, P::kInk);
  }
}

// The effects in order, five at a time around the one I'm on. A filled dot is on, a hollow one off.
void chain(Canvas& c, const Model& m) {
  const int n = static_cast<int>(m.chain.size()), show = std::min(5, n), w = (kVw + 8) / 5;
  const int first = std::clamp(m.chain_sel - 2, 0, n - show);
  for (int k = 0; k < show; ++k) {
    const auto i = static_cast<size_t>(first + k);
    const bool sel = static_cast<int>(i) == m.chain_sel, on = m.chain_on[i];
    const int x = kVx - 4 + k * w, y = kVisualY + 1;
    if (sel) c.fill({x, y, w - 2, 16}, P::kInk);
    const uint32_t ink = sel ? P::kBg : on ? P::kInk : P::kDim;
    if (m.chain[i] == "+ ADD") {}  // nothing there yet to be on or off
    else if (on) c.fill({x + 3, y + 5, 6, 6}, ink); else rect_outline(c, {x + 3, y + 5, 6, 6}, ink);
    text::draw(c, x + 12, y, fit(m.chain[i], (w - 14) / text::cell_width(Font::Label)), ink, Font::Label);
  }
  if (first > 0) c.fill({0, kVisualY + 7, 4, 2}, P::kInk);
  if (first + show < n) c.fill({display::kWidth - 4, kVisualY + 7, 4, 2}, P::kInk);
  c.fill({0, kVisualY + 18, display::kWidth, 1}, P::kFaint);
}

// A step's pressure over its note: ticks along the floor are steps, and the line is the finger.
void press_curve(Canvas& c, const Model& m) {
  text::draw(c, kVx, kVy - 2, m.visual_big, P::kInk, Font::Label);
  const int top = kVy + 20, h = kVh - 28, floor = top + h;
  const int n = static_cast<int>(m.dv.wave.size());
  int py = -1;
  for (int x = 0; x < kVw; ++x) {
    const float v = std::clamp(m.dv.wave[static_cast<size_t>(x * (n - 1) / std::max(1, kVw - 1))], 0.0f, 1.0f);
    const int y = floor - static_cast<int>(std::lround(v * static_cast<float>(h)));
    if (x % 4 == 0 && y < floor) c.fill({kVx + x, y, 1, floor - y}, P::kFaint);
    const int a = py < 0 ? y : std::min(py, y), b = py < 0 ? y : std::max(py, y);
    c.fill({kVx + x, a, 1, b - a + 2}, P::kInk);
    py = y;
  }
  const int steps = std::max(1, m.index);
  for (int s = 0; s <= steps; ++s) c.fill({kVx + std::min(kVw - 1, s * kVw / steps), floor + 3, 1, s % 4 == 0 ? 5 : 3}, s % 4 == 0 ? P::kInk : P::kDim);
}

// ARP: the rhythm along the top (hits bright, rests outlined, the playing step boxed),
// and under it the notes it played over the last 32 steps, newest at the right.
void arp_view(Canvas& c, const Model& m) {
  const int len = static_cast<int>(m.grid.size());
  const int left = 24, rh = 10;
  const int cw = len > 0 ? (kVw - left) / len : 1;
  text::draw(c, kVx, kVy - 3, "RHY", P::kDim, Font::Label);
  for (int i = 0; i < len; ++i) {
    const int st = m.grid[static_cast<size_t>(i)], b = st & 15;
    Rect r{kVx + left + i * cw, kVy + 1, std::max(2, cw - 2), rh};
    if (b == 6) continue;
    if (b == 3) c.fill(r, P::kInk); else rect_outline(c, r, P::kFaint);
    if (st & 16) rect_outline(c, {r.x - 1, r.y - 1, r.w + 2, r.h + 2}, P::kInk);
  }
  Rect roll{kVx + left, kVy + rh + 8, kVw - left, kVh - rh - 10};
  c.fill({roll.x, roll.y + roll.h, roll.w, 1}, P::kFaint);
  text::draw(c, kVx, roll.y - 4, m.trail_hi, P::kDim, Font::Label);
  text::draw(c, kVx, roll.y + roll.h - 14, m.trail_lo, P::kDim, Font::Label);
  if (m.trail.empty()) { text::draw(c, roll.x + 8, roll.y + roll.h / 2 - 8, "HOLD PADS TO PLAY THE ARP", P::kDim, Font::Label); return; }
  const int col = roll.w / 32;
  for (const auto& [x, pitch] : m.trail) {
    const int px = roll.x + x * col, py = roll.y + static_cast<int>((1.0f - pitch) * static_cast<float>(roll.h - 4));
    c.fill({px, py, std::max(4, col - 1), 6}, x >= 31 ? P::kInk : x >= 20 ? P::kDim : P::kFaint);
  }
}

void bars(Canvas& c, const Model& m, int count, bool labels) {
  int bw = kVw / count;
  for (int i = 0; i < count; ++i) {
    int hh = static_cast<int>(std::clamp(m.vals[static_cast<size_t>(i)], 0.0f, 1.0f) * static_cast<float>(kVh - 22));
    c.fill({kVx + i * bw + 6, kVy + kVh - 18 - (kVh - 22), bw - 12, kVh - 22}, P::kFaint);
    c.fill({kVx + i * bw + 6, kVy + kVh - 18 - hh, bw - 12, hh}, i == m.index ? P::kInk : P::kDim);
    const int works = m.vis == Model::Vis::Macros && i < static_cast<int>(m.flags.size()) ? m.flags[static_cast<size_t>(i)] : 1;
    if (m.vis == Model::Vis::Macros) {  // on already: a full line on top. Not in this chain: struck out
      if (works == 2) c.fill({kVx + i * bw + 6, kVy + 1, bw - 12, 2}, P::kInk);
      if (works == 0) { c.fill({kVx + i * bw + 5, kVy + 4, bw - 10, kVh - 22}, P::kBg); c.fill({kVx + i * bw + 8, kVy + kVh / 2 - 8, bw - 16, 2}, P::kFaint); }
    }
    if (labels && i < static_cast<int>(m.items.size())) text::draw(c, kVx + i * bw + (m.vis == Model::Vis::Macros ? 1 : 6), kVy + kVh - 16, fit(m.items[static_cast<size_t>(i)], static_cast<size_t>(bw / 7)), i == m.index ? P::kInk : works ? P::kDim : P::kFaint, Font::Label);
  }
}

// HELP: a line drawing of the panel, in the screen's 300 x 118 drawing space,
// scaled into the visual and parameter zones.
struct PanelPart { const char* id; int x, y, w, h; bool round; };
constexpr PanelPart kPanel[] = {
  {"B1", 112, 2, 22, 5, false}, {"B2", 139, 2, 22, 5, false}, {"B3", 166, 2, 22, 5, false}, {"DISPLAY", 108, 10, 84, 20, false},
  {"SAMPLE", 8, 12, 26, 9, false}, {"SEQ", 38, 12, 26, 9, false}, {"PAD FX", 8, 25, 26, 9, false}, {"KNOB FX", 38, 25, 26, 9, false},
  {"SHIFT", 8, 40, 26, 9, false}, {"PAD BANK", 38, 40, 26, 9, false}, {"FADER", 20, 54, 6, 42, false},
  {"ERASE", 8, 104, 26, 9, false}, {"NOTE REPEAT", 38, 104, 26, 9, false},
  {"K1", 116, 36, 12, 12, true}, {"K2", 144, 36, 12, 12, true}, {"K3", 172, 36, 12, 12, true},
  {"CHOP", 222, 12, 26, 9, false}, {"MUTE", 252, 12, 26, 9, false}, {"LOOP", 222, 25, 26, 9, false}, {"16 LEVELS", 252, 25, 26, 9, false},
  {"SAMPLE SELECT", 222, 38, 26, 9, false}, {"TAP TEMPO", 252, 38, 26, 9, false}, {"ENCODER", 241, 53, 18, 18, true},
  {"-", 222, 76, 26, 9, false}, {"+", 252, 76, 26, 9, false}, {"SAMPLE RECORD", 222, 89, 26, 9, false}, {"SEQ RECORD", 252, 89, 26, 9, false},
  {"STOP", 222, 102, 26, 9, false}, {"PLAY", 252, 102, 26, 9, false},
};

void help(Canvas& c, const Model& m) {
  const int ox = 10, oy = kVisualY + 2;  // the drawing is 300 x 118 at 1:1
  auto active = [&](const std::string& id) { return std::find(m.help_on.begin(), m.help_on.end(), id) != m.help_on.end(); };
  auto part = [&](const PanelPart& p) {
    Rect r{ox + p.x, oy + p.y, p.w, p.h};
    bool hit = m.help_hit == p.id, on = active(p.id);
    if (hit) { c.fill(r, P::kInk); return; }
    uint32_t col = on ? P::kDim : P::kFaint;
    if (p.round) { draw_shape(c, 3, r.x, r.y, r.w, col); return; }
    rect_outline(c, r, col);
  };
  for (const auto& p : kPanel) part(p);
  for (int row = 0; row < 4; ++row)
    for (int col = 0; col < 4; ++col) {
      int pad = (3 - row) * 4 + col + 1;  // pad 1 is bottom-left
      std::string id = "P" + std::to_string(pad);
      part({id.c_str(), 104 + col * 24, 52 + row * 16, 20, 13, false});
    }
  // name and job under the drawing
  int y = oy + 120;
  std::string title = m.items.empty() ? "PRESS ANY CONTROL" : m.items[0];
  text::draw(c, 6, y, fit(title, 44), P::kInk, Font::Label);
  if (m.items.size() > 1) {
    // wrap the job text over two lines
    const std::string& t = m.items[1];
    size_t cut = t.size() > 44 ? t.rfind(' ', 44) : std::string::npos;
    text::draw(c, 6, y + 16, fit(t.substr(0, cut), 44), P::kDim, Font::Label);
    if (cut != std::string::npos) text::draw(c, 6, y + 32, fit(t.substr(cut + 1), 44), P::kDim, Font::Label);
  }
}

void visual(Canvas& c, const Model& m) {
  struct Area { int y = kVy, h = kVh; ~Area() { kVy = y; kVh = h; } } whole;  // put back when this is drawn
  if (!m.chain.empty()) { chain(c, m); kVy = kVisualY + 23; kVh = 63; }
  if (!m.strip.empty()) { strip(c, m); const int by = m.grid_rows > 4 && !m.grid_labels.empty() ? 8 : 11; kVy += by; kVh -= by; }
  if (!m.lane.empty() && m.vis != Model::Vis::Values) { kVh = 38 - (kVy - whole.y); lane_bars(c, m, whole.y + 57, 26); }
  switch (m.vis) {
    case Model::Vis::Device: device_picture(c, m.dv); return;
    case Model::Vis::Tape: {  // the loop, its bars, and where it's playing
      const int x = kVx, y = kVy + 2, w = kVw, h = 58, mid = y + h / 2;
      for (int i = 0; i < 150; ++i) {
        const int hh = std::max(1, static_cast<int>(std::min(1.0f, m.dv.wave[static_cast<size_t>(i)]) * static_cast<float>(h / 2 - 1)));
        c.fill({x + i * w / 150, mid - hh, 1, hh * 2}, static_cast<float>(i) / 150 <= m.dv.mark[0] ? P::kInk : P::kDim);
      }
      for (int b = 0; b <= m.index && m.index <= 16; ++b) c.fill({x + b * (w - 1) / std::max(1, m.index), y + h, 1, 5}, P::kDim);
      c.fill({x + static_cast<int>(m.dv.mark[0] * static_cast<float>(w - 1)), y - 2, 2, h + 6}, P::kInk);
      text::draw(c, x, y + h + 6, fit(m.visual_big, 42), P::kDim, Font::Label);
      return;
    }
    case Model::Vis::Lane: lane_boxes(c, m); return;
    case Model::Vis::List: list(c, m); return;
    case Model::Vis::Scenes: cells(c, m, 16, 4); return;
    case Model::Vis::Song: song(c, m); return;
    case Model::Vis::Name: naming(c, m); return;
    case Model::Vis::Steps: cells(c, m, 16, 16); return;
    case Model::Vis::Grid: step_grid(c, m); return;
    case Model::Vis::Press: press_curve(c, m); return;
    case Model::Vis::Values: value_bars(c, m); return;
    case Model::Vis::Arp: arp_view(c, m); return;
    case Model::Vis::Meters: bars(c, m, 4, true); return;
    case Model::Vis::Macros: bars(c, m, 12, true); return;
    case Model::Vis::Mod: {
      if (m.index == 4) {  // SEQ: 16 values as bars; the playing one bright, the edited one boxed
        const int bw = (kVw / 2) / 16, bh = kVh - 8;
        for (int i = 0; i < 16; ++i) {
          const int st = m.states[static_cast<size_t>(i)];
          Rect r{kVx + i * bw, kVy + 4, bw - 2, bh};
          if (st == 6) { c.fill({r.x, r.y + r.h - 1, r.w, 1}, P::kFaint); continue; }
          int hh = std::max(1, static_cast<int>(std::clamp(m.vals[static_cast<size_t>(i)], 0.0f, 1.0f) * static_cast<float>(bh)));
          c.fill({r.x, r.y + r.h - hh, r.w, hh}, (st & 2) ? P::kInk : P::kDim);
          if (st & 8) rect_outline(c, {r.x - 1, r.y - 1, r.w + 2, r.h + 2}, P::kInk);
        }
        for (size_t k = 0; k < m.items.size() && k < 5; ++k) text::draw(c, kVx + kVw / 2 + 10, kVy + static_cast<int>(k) * 16, fit(m.items[k], 20), k == 0 ? P::kInk : P::kDim, Font::Label);
        return;
      }
      if (m.index == 5) {  // LEAN: from the finger to the setting, and where the finger is
        const int w = kVw / 2 - 14, h = kVh - 14, x0 = kVx, y0 = kVy + 6;
        const float at = std::clamp(m.vals[0], 0.0f, 1.0f);
        for (int i = 0; i < w; ++i) {
          const float p = static_cast<float>(i) / static_cast<float>(w - 1), v = m.dv.a[static_cast<size_t>(p * 63)];
          const int hh = static_cast<int>(v * static_cast<float>(h));
          if (p <= at && at > 0.005f && hh > 0) c.fill({x0 + i, y0 + h - hh, 1, hh}, P::kFaint);
        }
        polyline(c, m.dv.a.data(), 64, x0, y0, w, h, P::kInk, 0, 1);
        c.fill({x0, y0 + h, w, 1}, P::kDim);
        const int px = x0 + static_cast<int>(at * static_cast<float>(w - 1)), py = y0 + h - static_cast<int>(m.dv.a[static_cast<size_t>(at * 63)] * static_cast<float>(h));
        c.fill({px - 3, py - 3, 7, 7}, P::kInk);
        for (size_t k = 0; k < m.items.size() && k < 5; ++k) text::draw(c, kVx + kVw / 2 + 4, kVy + static_cast<int>(k) * 17, fit(m.items[k], 21), P::kInk, Font::Label);
        return;
      }
      std::array<float, 64> pts{};
      for (int i = 0; i < 64; ++i) {
        float p = static_cast<float>(i) / 63;
        pts[static_cast<size_t>(i)] = m.index == 0 ? std::sin(dsp::kTwoPi * p) : m.index == 1 ? (std::sin(static_cast<float>(i * 7919 % 97)) ) : m.index == 2 ? (p < 0.1f ? p * 10 : 1 - (p - 0.1f) * 0.5f) * 2 - 1 : (p < 0.2f ? p * 5 : p < 0.7f ? 0.6f : 0.6f - (p - 0.7f) * 2) * 2 - 1;
      }
      polyline(c, pts.data(), 64, kVx, kVy + 4, kVw / 2, kVh - 8, P::kInk);
      for (size_t k = 0; k < m.items.size() && k < 5; ++k) text::draw(c, kVx + kVw / 2 + 10, kVy + static_cast<int>(k) * 16, fit(m.items[k], 20), k == 0 ? P::kInk : P::kDim, Font::Label);
      return;
    }
    case Model::Vis::Help: return;  // drawn over the parameter zone too, in render()
    case Model::Vis::Text: break;
  }
  int y = kVy + 4;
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
      for (int k = 0, mx = x + cw - 16; k < 5; ++k) if (cell.mods >> k & 1) {  // what moves it
        if (k < 4) draw_shape(c, k, mx, y + 4, 9, active ? P::kBg : P::kInk);
        else c.fill({mx, y + 7, 9, 3}, active ? P::kBg : P::kInk);
        mx -= 11;
      }
      if (cell.bar >= 0) {
        int bw = cw - 10;
        c.fill({x, y + 41, bw, 3}, P::kFaint);
        c.fill({x, y + 41, static_cast<int>(std::lround(std::clamp(cell.bar, 0.0f, 1.0f) * static_cast<float>(bw))), 3}, P::kInk);
        if (cell.knob >= 0) {  // Catch: a hollow marker where the knob is; turn it to the bar's end to catch
          const int kx = x + static_cast<int>(std::lround(std::clamp(cell.knob, 0.0f, 1.0f) * static_cast<float>(bw - 1)));
          c.fill({kx - 2, y + 38, 5, 1}, P::kInk); c.fill({kx - 2, y + 44, 5, 1}, P::kInk);
          c.fill({kx - 2, y + 38, 1, 7}, P::kInk); c.fill({kx + 2, y + 38, 1, 7}, P::kInk);
          c.fill({kx - 1, y + 39, 3, 5}, P::kBg);
        }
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

namespace {
// LARGE: the three settings the knobs turn now, across the whole screen.
void large_params(Canvas& c, const Model& m) {
  const int rh = 60;
  for (int k = 0; k < 3; ++k) {
    const Cell& cell = m.rows[static_cast<size_t>(m.active_row)][static_cast<size_t>(k)];
    const int y = kVisualY + k * rh;
    if (k) c.fill({0, y, display::kWidth, 1}, P::kFaint);
    if (cell.label.empty()) continue;
    text::draw_big(c, 8, y + 12, fit(cell.label, 8), P::kInk, Font::Label);
    const std::string value = fit(cell.value, 6);
    text::draw_big(c, display::kWidth - 8 - 2 * text::width(Font::Value, value), y + 3, value, P::kInk, Font::Value);
    if (cell.bar < 0) continue;
    const int w = display::kWidth - 16;
    c.fill({8, y + 51, w, 5}, P::kFaint);
    c.fill({8, y + 51, static_cast<int>(std::clamp(cell.bar, 0.0f, 1.0f) * static_cast<float>(w)), 5}, P::kInk);
    if (cell.knob >= 0) {
      const int kx = 8 + static_cast<int>(std::clamp(cell.knob, 0.0f, 1.0f) * static_cast<float>(w - 1));
      c.fill({kx - 4, y + 46, 9, 13}, P::kInk); c.fill({kx - 2, y + 48, 5, 9}, P::kBg);
    }
  }
}
void large_list(Canvas& c, const Model& m) {
  const int rh = 36, n = static_cast<int>(m.items.size()), first = std::clamp(m.index - 2, 0, std::max(0, n - 5));
  for (int r = 0; r < 5 && first + r < n; ++r) {
    const auto i = static_cast<size_t>(first + r);
    const bool on = static_cast<int>(i) == m.index, no = i < m.flags.size() && (m.flags[i] & 2);
    const int y = kVisualY + r * rh;
    if (on) c.fill({4, y + 1, display::kWidth - 8, rh - 2}, P::kInk);
    const uint32_t ink = on ? P::kBg : no ? P::kDim : P::kInk;
    const std::string note = i < m.notes.size() ? m.notes[i] : "";
    const int nw = text::width(Font::Label, note), room = (display::kWidth - 24 - (nw ? nw + 8 : 0)) / text::cell_width(Font::Value);
    text::draw(c, 12, y + 6, fit(m.items[i], room), ink, Font::Value);
    text::draw(c, display::kWidth - 12 - nw, y + 10, note, ink, Font::Label);
  }
}
bool goes_large(const Model& m) {
  using V = Model::Vis;
  if (!m.large) return false;
  if (m.vis == V::List) return m.rows[0][0].label.empty() || m.view != m.device;
  return m.vis != V::Help && m.vis != V::Text && m.vis != V::Grid && m.vis != V::Values && m.vis != V::Scenes && m.vis != V::Steps && m.vis != V::Song && m.vis != V::Name;  // those are the picture
}
}  // namespace

void render(Canvas& c, const Model& m) {
  c.fill({0, 0, display::kWidth, display::kHeight}, P::kBg);
  status(c, m);
  b_labels(c, m);
  if (goes_large(m)) { if (m.vis == Model::Vis::List) large_list(c, m); else large_params(c, m); }
  else visual(c, m);
  if (goes_large(m)) {}
  else if (m.vis == Model::Vis::Help) help(c, m);
  else params(c, m);
  if (m.progress >= 0 && m.overlay.empty()) {
    const Rect b{30, kVisualY + 18, display::kWidth - 60, 48};
    const std::string pc = std::to_string(static_cast<int>(m.progress * 100)) + "%";
    c.fill(b, P::kInk);
    text::draw(c, b.x + 10, b.y + 5, m.progress_text, P::kBg, Font::Label);
    text::draw(c, b.x + b.w - 10 - text::width(Font::Label, pc), b.y + 5, pc, P::kBg, Font::Label);
    rect_outline(c, {b.x + 10, b.y + 26, b.w - 20, 12}, P::kBg);
    c.fill({b.x + 12, b.y + 28, static_cast<int>(static_cast<float>(b.w - 24) * std::min(1.0f, m.progress)), 8}, P::kBg);
  }
  if (!m.overlay.empty()) {  // a message strip over the visual zone, or over its bottom edge
    // up to four lines, broken at a space, so the end of a long one is never lost
    std::vector<std::string> lines;
    std::string rest = m.overlay;
    while (!rest.empty() && lines.size() < 4) {
      std::string l = fit(rest, 42);
      if (l.size() < rest.size() && rest[l.size()] != ' ')
        if (const auto sp = l.rfind(' '); sp != std::string::npos && sp > 0) l.resize(sp);
      rest.erase(0, l.size());
      rest.erase(0, std::min(rest.find_first_not_of(' '), rest.size()));
      if (rest.rfind("· ", 0) == 0) rest.erase(0, std::string("· ").size());  // a separator isn't needed where the line breaks
      lines.push_back(l);
    }
    int w = 0;
    for (const auto& l : lines) w = std::max(w, text::width(Font::Label, l) + 12);
    const int h = 4 + 16 * static_cast<int>(lines.size());
    int y = m.overlay_low ? kParamsY - 2 - h : kVisualY + 40 - h / 2;
    c.fill({(display::kWidth - w) / 2, y, w, h}, P::kInk);
    for (const auto& l : lines) { text::draw(c, (display::kWidth - text::width(Font::Label, l)) / 2, y + 2, l, P::kBg, Font::Label); y += 16; }
  }
  acts(c, m);
}

}  // namespace magpie::screen
