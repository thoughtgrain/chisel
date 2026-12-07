#include "hal/display.hpp"

#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace chisel::display {

Rect Rect::united(const Rect& o) const {
  if (empty()) return o;
  if (o.empty()) return *this;
  int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
  int x1 = std::max(x + w, o.x + o.w), y1 = std::max(y + h, o.y + o.h);
  return {x0, y0, x1 - x0, y1 - y0};
}

Rect Rect::clipped() const {
  int x0 = std::max(0, x), y0 = std::max(0, y);
  int x1 = std::min(kWidth, x + w), y1 = std::min(kHeight, y + h);
  return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

void Canvas::fill(Rect r, uint32_t rgb) {
  r = r.clipped();
  for (int y = r.y; y < r.y + r.h; ++y) std::fill_n(&px_[static_cast<size_t>(y) * kWidth + r.x], r.w, rgb);
  mark(r);
}

void Canvas::blend(int x, int y, uint32_t rgb, uint8_t a) {
  if (x < 0 || y < 0 || x >= kWidth || y >= kHeight || a == 0) return;
  uint32_t& d = px_[static_cast<size_t>(y) * kWidth + x];
  if (a == 255) { d = rgb; } else {
    auto mix = [a](uint32_t s, uint32_t t, int sh) {
      uint32_t sc = (s >> sh) & 0xFF, tc = (t >> sh) & 0xFF;
      return ((sc * a + tc * (255 - a) + 127) / 255) << sh;
    };
    d = mix(rgb, d, 16) | mix(rgb, d, 8) | mix(rgb, d, 0);
  }
  mark({x, y, 1, 1});
}

Rect diff(const Canvas& a, const Canvas& b) {
  int x0 = kWidth, y0 = kHeight, x1 = -1, y1 = -1;
  for (int y = 0; y < kHeight; ++y) {
    const uint32_t* ra = a.data() + static_cast<size_t>(y) * kWidth;
    const uint32_t* rb = b.data() + static_cast<size_t>(y) * kWidth;
    for (int x = 0; x < kWidth; ++x) {
      if (ra[x] != rb[x]) {
        x0 = std::min(x0, x); x1 = std::max(x1, x);
        y0 = std::min(y0, y); y1 = std::max(y1, y);
      }
    }
  }
  if (x1 < 0) return {};
  return {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

namespace {
// Minimal PNG writer: stored (uncompressed) deflate blocks, so no zlib needed.
uint32_t crc32(const uint8_t* p, size_t n, uint32_t c = 0xFFFFFFFFu) {
  static std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t v = i;
      for (int k = 0; k < 8; ++k) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
      t[i] = v;
    }
    return t;
  }();
  for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return c;
}
void be32(std::vector<uint8_t>& v, uint32_t x) { for (int s = 24; s >= 0; s -= 8) v.push_back(static_cast<uint8_t>(x >> s)); }
void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
  be32(out, static_cast<uint32_t>(data.size()));
  std::vector<uint8_t> td(type, type + 4);
  td.insert(td.end(), data.begin(), data.end());
  out.insert(out.end(), td.begin(), td.end());
  be32(out, crc32(td.data(), td.size()) ^ 0xFFFFFFFFu);
}
}  // namespace

bool Canvas::save_png(const std::string& path) const {
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(kHeight) * (1 + kWidth * 3));
  for (int y = 0; y < kHeight; ++y) {
    raw.push_back(0);  // filter: none
    for (int x = 0; x < kWidth; ++x) {
      uint32_t p = at(x, y);
      raw.push_back(static_cast<uint8_t>(p >> 16));
      raw.push_back(static_cast<uint8_t>(p >> 8));
      raw.push_back(static_cast<uint8_t>(p));
    }
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
  for (size_t off = 0; off < raw.size(); off += 65535) {
    size_t n = std::min<size_t>(65535, raw.size() - off);
    z.push_back(off + n == raw.size() ? 1 : 0);
    z.push_back(static_cast<uint8_t>(n)); z.push_back(static_cast<uint8_t>(n >> 8));
    z.push_back(static_cast<uint8_t>(~n)); z.push_back(static_cast<uint8_t>(~n >> 8));
    z.insert(z.end(), raw.begin() + static_cast<long>(off), raw.begin() + static_cast<long>(off + n));
  }
  be32(z, (b << 16) | a);
  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  std::vector<uint8_t> ihdr;
  be32(ihdr, kWidth); be32(ihdr, kHeight);
  ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8-bit RGB
  chunk(png, "IHDR", ihdr);
  chunk(png, "IDAT", z);
  chunk(png, "IEND", {});
  std::ofstream f(path, std::ios::binary);
  f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
  return static_cast<bool>(f);
}

namespace {
class FbOutput final : public Output {
 public:
  FbOutput(int fd, uint8_t* mem, size_t len, int stride) : fd_(fd), mem_(mem), len_(len), stride_(stride) {}
  ~FbOutput() override { ::munmap(mem_, len_); ::close(fd_); }
  void present(const Canvas& c, Rect d) override {
    d = d.clipped();
    for (int y = d.y; y < d.y + d.h; ++y)
      std::memcpy(mem_ + static_cast<size_t>(y) * stride_ + static_cast<size_t>(d.x) * 4,
                  c.data() + static_cast<size_t>(y) * kWidth + d.x, static_cast<size_t>(d.w) * 4);
  }

 private:
  int fd_;
  uint8_t* mem_;
  size_t len_;
  int stride_;
};
}  // namespace

std::unique_ptr<Output> open_fbdev(std::string* error) {
  const char* env = std::getenv("CHISEL_FB");
  std::string path = env ? env : "/dev/fb0";
  int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0) { if (error) *error = "can't open " + path + ": " + std::strerror(errno); return nullptr; }
  fb_var_screeninfo var{};
  fb_fix_screeninfo fix{};
  if (::ioctl(fd, FBIOGET_VSCREENINFO, &var) < 0 || ::ioctl(fd, FBIOGET_FSCREENINFO, &fix) < 0) {
    if (error) *error = path + " isn't a framebuffer";
    ::close(fd);
    return nullptr;
  }
  if (var.xres != kWidth || var.yres != kHeight || var.bits_per_pixel != 32) {
    if (error) *error = path + " is " + std::to_string(var.xres) + "x" + std::to_string(var.yres) + " at " +
                        std::to_string(var.bits_per_pixel) + " bpp; CHISEL expects 320x240 at 32";
    ::close(fd);
    return nullptr;
  }
  void* mem = ::mmap(nullptr, fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (mem == MAP_FAILED) { if (error) *error = "can't map " + path; ::close(fd); return nullptr; }
  return std::make_unique<FbOutput>(fd, static_cast<uint8_t*>(mem), fix.smem_len, static_cast<int>(fix.line_length));
}

}  // namespace chisel::display
