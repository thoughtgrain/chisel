#include "hal/audio.hpp"

#include <fcntl.h>
#include <sound/asound.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace magpie::audio {

namespace {
snd_mask* mask(snd_pcm_hw_params* p, int n) { return &p->masks[n - SNDRV_PCM_HW_PARAM_FIRST_MASK]; }
snd_interval* interval(snd_pcm_hw_params* p, int n) { return &p->intervals[n - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL]; }

void params_any(snd_pcm_hw_params* p) {  // "anything goes", then narrow each parameter
  std::memset(p, 0, sizeof *p);
  for (int n = SNDRV_PCM_HW_PARAM_FIRST_MASK; n <= SNDRV_PCM_HW_PARAM_LAST_MASK; ++n) {
    auto* m = mask(p, n);
    std::fill(std::begin(m->bits), std::end(m->bits), ~0u);
  }
  for (int n = SNDRV_PCM_HW_PARAM_FIRST_INTERVAL; n <= SNDRV_PCM_HW_PARAM_LAST_INTERVAL; ++n) {
    auto* i = interval(p, n);
    i->min = 0;
    i->max = ~0u;
  }
  p->rmask = ~0u;
  p->cmask = 0;
  p->info = ~0u;
}

void set_mask(snd_pcm_hw_params* p, int n, unsigned bit) {
  auto* m = mask(p, n);
  std::fill(std::begin(m->bits), std::end(m->bits), 0u);
  m->bits[bit >> 5] |= 1u << (bit & 31);
}

void set_int(snd_pcm_hw_params* p, int n, unsigned v) {
  auto* i = interval(p, n);
  i->min = i->max = v;
  i->integer = 1;
}
}  // namespace

Pcm::~Pcm() {
  if (fd_ >= 0) {
    ::ioctl(fd_, SNDRV_PCM_IOCTL_DROP);
    ::close(fd_);
  }
}

std::unique_ptr<Pcm> Pcm::open(int card, int device, bool capture, int period, int periods, std::string* error) {
  const std::string path = "/dev/snd/pcmC" + std::to_string(card) + "D" + std::to_string(device) + (capture ? "c" : "p");
  int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0) { if (error) *error = "can't open " + path + ": " + std::strerror(errno); return nullptr; }
  snd_pcm_hw_params hw{};
  params_any(&hw);
  set_mask(&hw, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
  set_mask(&hw, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S32_LE);
  set_mask(&hw, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
  set_int(&hw, SNDRV_PCM_HW_PARAM_CHANNELS, 2);
  set_int(&hw, SNDRV_PCM_HW_PARAM_RATE, 44100);
  set_int(&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, static_cast<unsigned>(period));
  set_int(&hw, SNDRV_PCM_HW_PARAM_PERIODS, static_cast<unsigned>(periods));
  if (::ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hw) < 0) {
    if (error) *error = path + " refused 44.1 kHz / S32_LE / stereo / period " + std::to_string(period) + ": " + std::strerror(errno);
    ::close(fd);
    return nullptr;
  }
  snd_pcm_sw_params sw{};
  const auto buffer = static_cast<snd_pcm_uframes_t>(period * periods);
  sw.tstamp_mode = SNDRV_PCM_TSTAMP_NONE;
  sw.period_step = 1;
  sw.avail_min = static_cast<snd_pcm_uframes_t>(period);
  // Three periods ready before the first is heard. Input and output run in step, so whatever is ready then stays
  // ready: with one, anything that held the audio up for 2.9 ms was heard as a click. This costs 5.8 ms.
  sw.start_threshold = capture ? 1 : static_cast<snd_pcm_uframes_t>(period * std::min(3, periods));
  sw.stop_threshold = buffer;
  sw.boundary = buffer;
  while (sw.boundary * 2 <= static_cast<snd_pcm_uframes_t>(LONG_MAX) - buffer) sw.boundary *= 2;
  if (::ioctl(fd, SNDRV_PCM_IOCTL_SW_PARAMS, &sw) < 0 || ::ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) < 0) {
    if (error) *error = path + ": can't set software parameters";
    ::close(fd);
    return nullptr;
  }
  if (capture) ::ioctl(fd, SNDRV_PCM_IOCTL_START);
  std::unique_ptr<Pcm> p(new Pcm());
  p->fd_ = fd; p->capture_ = capture; p->period_ = period;
  return p;
}

bool Pcm::recover() {
  ++xruns_;
  if (::ioctl(fd_, SNDRV_PCM_IOCTL_PREPARE) < 0) return false;
  if (capture_) ::ioctl(fd_, SNDRV_PCM_IOCTL_START);
  return true;
}

bool Pcm::write(const float* l, const float* r, int frames) {
  frames = std::min(frames, 1024);
  for (int i = 0; i < frames; ++i) {
    buf_[2 * i] = static_cast<int32_t>(std::lrint(std::clamp(l[i], -1.0f, 1.0f) * 2147483520.0f));
    buf_[2 * i + 1] = static_cast<int32_t>(std::lrint(std::clamp(r[i], -1.0f, 1.0f) * 2147483520.0f));
  }
  snd_xferi x{};
  x.buf = buf_;
  x.frames = static_cast<snd_pcm_uframes_t>(frames);
  for (int tries = 0; tries < 3; ++tries) {
    if (::ioctl(fd_, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x) == 0) return true;
    if (errno == EPIPE || errno == ESTRPIPE) { if (!recover()) return false; continue; }  // underrun: prepare and go again
    if (errno == EINTR) continue;
    return false;
  }
  return false;
}

bool Pcm::read(float* l, float* r, int frames) {
  frames = std::min(frames, 1024);
  snd_xferi x{};
  x.buf = buf_;
  x.frames = static_cast<snd_pcm_uframes_t>(frames);
  for (int tries = 0; tries < 3; ++tries) {
    if (::ioctl(fd_, SNDRV_PCM_IOCTL_READI_FRAMES, &x) == 0) {
      for (int i = 0; i < frames; ++i) {
        l[i] = static_cast<float>(buf_[2 * i]) / 2147483648.0f;
        r[i] = static_cast<float>(buf_[2 * i + 1]) / 2147483648.0f;
      }
      return true;
    }
    if (errno == EPIPE || errno == ESTRPIPE) { if (!recover()) return false; continue; }
    if (errno == EINTR) continue;
    return false;
  }
  return false;
}

int find_card(std::string* error) {
  if (const char* c = std::getenv("MAGPIE_PCM_CARD")) return std::atoi(c);
  char link[256] = {};
  ssize_t n = ::readlink("/dev/snd/by-path/platform-sound", link, sizeof link - 1);
  if (n > 0) {  // "../controlC0"
    std::string s(link, static_cast<size_t>(n));
    auto p = s.find("controlC");
    if (p != std::string::npos) return std::atoi(s.c_str() + p + 8);
  }
  std::ifstream cards("/proc/asound/cards");
  for (std::string line; std::getline(cards, line);) {
    if (line.find("I2S") != std::string::npos) return std::atoi(line.c_str());
  }
  if (error) *error = "no I2S sound card (looked at /dev/snd/by-path/platform-sound and /proc/asound/cards)";
  return -1;
}

}  // namespace magpie::audio
