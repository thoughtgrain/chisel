#include "hal/power.hpp"

#if defined(__linux__)
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <array>
#include <cstdlib>
#include <string>
#endif

namespace magpie::power {

#if defined(__linux__)
Button::Button() {
  for (int i = 0; i < 32; ++i) {
    const int fd = ::open(("/dev/input/event" + std::to_string(i)).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;
    std::array<unsigned char, KEY_MAX / 8 + 1> keys{};
    if (::ioctl(fd, EVIOCGBIT(EV_KEY, keys.size()), keys.data()) < 0 || !(keys[KEY_POWER / 8] >> (KEY_POWER % 8) & 1)) { ::close(fd); continue; }
    ::ioctl(fd, EVIOCGRAB, 1);  // or the system could switch off by itself before anything's saved
    fds_.push_back(fd);
  }
}
Button::~Button() { for (int fd : fds_) { ::ioctl(fd, EVIOCGRAB, 0); ::close(fd); } }

bool Button::pressed() {
  bool yes = false;
  for (int fd : fds_) {
    std::array<input_event, 8> ev;
    for (long n; (n = ::read(fd, ev.data(), sizeof ev)) > 0;)
      for (size_t k = 0; k < static_cast<size_t>(n) / sizeof(input_event); ++k) yes |= ev[k].type == EV_KEY && ev[k].code == KEY_POWER && ev[k].value == 1;
  }
  return yes;
}

bool switch_off() {
  ::sync();
  return std::system("systemctl --no-block poweroff") == 0 || std::system("poweroff") == 0;
}
#else
Button::Button() = default;
Button::~Button() = default;
bool Button::pressed() { return false; }
bool switch_off() { return false; }
#endif

}  // namespace magpie::power
