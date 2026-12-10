// The 320 x 240 screen: a CPU-side canvas plus an output that copies changed
// rectangles to the panel. The panel is SPI and manages about 20 full frames a
// second, so CHISEL tracks what changed and only sends that.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace chisel::display {

inline constexpr int kWidth = 320;
inline constexpr int kHeight = 240;

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
  bool empty() const { return w <= 0 || h <= 0; }
  Rect united(const Rect& o) const;
  Rect clipped() const;  // to the screen
};

// XRGB8888 pixels, row-major. Every write marks the area dirty.
class Canvas {
 public:
  Canvas() : px_(kWidth * kHeight, 0) {}
  uint32_t* data() { return px_.data(); }
  const uint32_t* data() const { return px_.data(); }
  uint32_t at(int x, int y) const { return px_[static_cast<size_t>(y) * kWidth + x]; }
  void fill(Rect r, uint32_t rgb);
  void blend(int x, int y, uint32_t rgb, uint8_t alpha);  // alpha-blend one pixel over what's there
  void mark(Rect r) { dirty_ = dirty_.empty() ? r.clipped() : dirty_.united(r.clipped()); }
  Rect take_dirty() { Rect d = dirty_; dirty_ = {}; return d; }
  bool save_png(const std::string& path) const;  // for the simulator and tests

 private:
  std::vector<uint32_t> px_;
  Rect dirty_;
};

// The smallest rectangle covering every pixel that differs. The renderer
// redraws the whole model into a back canvas, and only this goes to the panel.
Rect diff(const Canvas& a, const Canvas& b);

class Output {
 public:
  virtual ~Output() = default;
  virtual void present(const Canvas& c, Rect dirty) = 0;
};

// The panel. On firmware 1.4 that's DRM (/dev/dri/card0, the st7796s SPI panel):
// a dumb buffer in XRGB8888 on the panel's CRTC, and DIRTYFB after each change,
// which is what makes an SPI panel send the pixels. Firmware 1.3 also had the
// fbdev emulation at /dev/fb0, used if DRM can't be opened.
// CHISEL_DRM and CHISEL_FB override the paths.
std::unique_ptr<Output> open_panel(std::string* error);
std::unique_ptr<Output> open_drm(std::string* error);
std::unique_ptr<Output> open_fbdev(std::string* error);

}  // namespace chisel::display
