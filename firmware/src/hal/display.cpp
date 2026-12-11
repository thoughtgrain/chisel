#include "hal/display.hpp"

#ifndef __wasi__  // the browser build draws the canvas itself; there's no panel to open
#include <fcntl.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdio>
#include <thread>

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
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
  return std::fclose(f) == 0 && ok;
}

#ifndef __wasi__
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

namespace {
int xioctl(int fd, unsigned long req, void* arg) {
  int r;
  do r = ::ioctl(fd, req, arg); while (r < 0 && (errno == EINTR || errno == EAGAIN));
  return r;
}

class DrmOutput final : public Output {
 public:
  DrmOutput(int fd, uint32_t fb, uint32_t handle, uint8_t* mem, size_t len, uint32_t pitch)
      : fd_(fd), fb_(fb), handle_(handle), mem_(mem), len_(len), pitch_(pitch) {}
  ~DrmOutput() override {
    ::munmap(mem_, len_);
    xioctl(fd_, DRM_IOCTL_MODE_RMFB, &fb_);
    drm_mode_destroy_dumb d{}; d.handle = handle_;
    xioctl(fd_, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
    ::ioctl(fd_, DRM_IOCTL_DROP_MASTER, 0);  // so the stock app can take the panel back
    ::close(fd_);
  }
  void present(const Canvas& c, Rect d) override {
    d = d.clipped();
    if (d.empty()) return;
    for (int y = d.y; y < d.y + d.h; ++y)
      std::memcpy(mem_ + static_cast<size_t>(y) * pitch_ + static_cast<size_t>(d.x) * 4,
                  c.data() + static_cast<size_t>(y) * kWidth + d.x, static_cast<size_t>(d.w) * 4);
    drm_clip_rect clip{static_cast<unsigned short>(d.x), static_cast<unsigned short>(d.y),
                       static_cast<unsigned short>(d.x + d.w), static_cast<unsigned short>(d.y + d.h)};
    drm_mode_fb_dirty_cmd dirty{};
    dirty.fb_id = fb_;
    dirty.num_clips = 1;
    dirty.clips_ptr = reinterpret_cast<uintptr_t>(&clip);
    xioctl(fd_, DRM_IOCTL_MODE_DIRTYFB, &dirty);  // an SPI panel only sends what it's told changed
  }

 private:
  int fd_;
  uint32_t fb_, handle_;
  uint8_t* mem_;
  size_t len_;
  uint32_t pitch_;
};
}  // namespace

std::unique_ptr<Output> open_drm(std::string* error) {
  const char* env = std::getenv("CHISEL_DRM");
  const std::string path = env ? env : "/dev/dri/card0";
  auto fail = [&](const std::string& why, int fd) -> std::unique_ptr<Output> {
    if (error) *error = path + ": " + why;
    if (fd >= 0) ::close(fd);
    return nullptr;
  };
  const int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0) return fail(std::string("can't open: ") + std::strerror(errno), -1);
  // the stock app may hold the panel for a moment after it's stopped
  bool master = false;
  for (int i = 0; i < 100 && !master; ++i) {
    if (::ioctl(fd, DRM_IOCTL_SET_MASTER, 0) == 0) { master = true; break; }
    if (errno != EBUSY && errno != EINVAL) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
  }
  if (!master) return fail(std::string("can't take the panel (is the stock app still running?): ") + std::strerror(errno), fd);

  std::array<uint32_t, 8> crtcs{}, conns{}, encs{};
  drm_mode_card_res res{};
  res.crtc_id_ptr = reinterpret_cast<uintptr_t>(crtcs.data());
  res.connector_id_ptr = reinterpret_cast<uintptr_t>(conns.data());
  res.encoder_id_ptr = reinterpret_cast<uintptr_t>(encs.data());
  res.count_crtcs = res.count_connectors = res.count_encoders = 8;
  if (xioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0 || res.count_crtcs == 0 || res.count_connectors == 0)
    return fail(std::string("no display resources: ") + std::strerror(errno), fd);

  // the first connector with a 320 x 240 mode
  drm_mode_modeinfo mode{};
  uint32_t conn_id = 0, enc_id = 0;
  for (uint32_t c = 0; c < std::min<uint32_t>(res.count_connectors, 8) && !conn_id; ++c) {
    std::array<drm_mode_modeinfo, 16> modes{};
    drm_mode_get_connector con{};
    con.connector_id = conns[c];
    con.count_modes = 16;
    con.modes_ptr = reinterpret_cast<uintptr_t>(modes.data());
    if (xioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &con) < 0) continue;
    for (uint32_t m = 0; m < std::min<uint32_t>(con.count_modes, 16); ++m)
      if (modes[m].hdisplay == kWidth && modes[m].vdisplay == kHeight) { mode = modes[m]; conn_id = conns[c]; enc_id = con.encoder_id; break; }
  }
  if (!conn_id) return fail("no 320x240 mode on any connector", fd);
  uint32_t crtc_id = crtcs[0];
  if (enc_id) {
    drm_mode_get_encoder enc{};
    enc.encoder_id = enc_id;
    if (xioctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) == 0 && enc.crtc_id) crtc_id = enc.crtc_id;
  }

  drm_mode_create_dumb dumb{};
  dumb.width = kWidth; dumb.height = kHeight; dumb.bpp = 32;
  if (xioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &dumb) < 0) return fail(std::string("can't make a buffer: ") + std::strerror(errno), fd);
  auto drop_dumb = [&] { drm_mode_destroy_dumb d{}; d.handle = dumb.handle; xioctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d); };
  drm_mode_fb_cmd2 add{};
  add.width = kWidth; add.height = kHeight;
  add.pixel_format = 0x34325258;  // DRM_FORMAT_XRGB8888 ('XR24'), the canvas's own layout
  add.handles[0] = dumb.handle; add.pitches[0] = dumb.pitch;
  if (xioctl(fd, DRM_IOCTL_MODE_ADDFB2, &add) < 0) { drop_dumb(); return fail(std::string("can't add the buffer: ") + std::strerror(errno), fd); }
  drm_mode_map_dumb map{};
  map.handle = dumb.handle;
  void* mem = MAP_FAILED;
  if (xioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) == 0)
    mem = ::mmap(nullptr, dumb.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, static_cast<off_t>(map.offset));
  if (mem == MAP_FAILED) { xioctl(fd, DRM_IOCTL_MODE_RMFB, &add.fb_id); drop_dumb(); return fail("can't map the buffer", fd); }
  std::memset(mem, 0, dumb.size);

  drm_mode_crtc set{};
  set.crtc_id = crtc_id;
  set.fb_id = add.fb_id;
  set.set_connectors_ptr = reinterpret_cast<uintptr_t>(&conn_id);
  set.count_connectors = 1;
  set.mode = mode;
  set.mode_valid = 1;
  if (xioctl(fd, DRM_IOCTL_MODE_SETCRTC, &set) < 0) {
    ::munmap(mem, dumb.size); xioctl(fd, DRM_IOCTL_MODE_RMFB, &add.fb_id); drop_dumb();
    return fail(std::string("can't show the buffer: ") + std::strerror(errno), fd);
  }
  std::fprintf(stderr, "chisel: screen: DRM %s, connector %u, crtc %u, pitch %u\n", path.c_str(), conn_id, crtc_id, dumb.pitch);
  return std::make_unique<DrmOutput>(fd, add.fb_id, dumb.handle, static_cast<uint8_t*>(mem), static_cast<size_t>(dumb.size), dumb.pitch);
}

std::unique_ptr<Output> open_panel(std::string* error) {
  std::string drm_err, fb_err;
  if (auto o = open_drm(&drm_err)) return o;
  if (auto o = open_fbdev(&fb_err)) { std::fprintf(stderr, "chisel: screen: fbdev (DRM: %s)\n", drm_err.c_str()); return o; }
  if (error) *error = "no screen. " + drm_err + "; " + fb_err;
  return nullptr;
}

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

#else
std::unique_ptr<Output> open_panel(std::string* error) { if (error) *error = "no panel in the browser"; return nullptr; }
std::unique_ptr<Output> open_drm(std::string* error) { return open_panel(error); }
std::unique_ptr<Output> open_fbdev(std::string* error) { return open_panel(error); }
#endif

}  // namespace chisel::display
