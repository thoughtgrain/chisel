#include "hal/midi_ports.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifndef __wasi__
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace chisel::midi {

#ifndef __wasi__
namespace {
std::string first_line(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "r");
  if (!f) return {};
  char buf[256] = {};
  if (!std::fgets(buf, sizeof buf, f)) buf[0] = 0;
  std::fclose(f);
  std::string s = buf;
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}
bool looks_usb(const std::string& name) {
  std::string n = name;
  for (auto& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return n.find("gadget") != std::string::npos || n.find("usb") != std::string::npos || n.find("f_midi") != std::string::npos;
}
}  // namespace

std::vector<PortInfo> find_ports() {
  std::vector<PortInfo> out;
  if (const char* env = std::getenv("CHISEL_MIDI")) {
    std::string list = env;
    for (size_t at = 0; at <= list.size();) {
      size_t comma = list.find(',', at);
      std::string p = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
      if (!p.empty()) out.push_back({p, p, false});
      if (comma == std::string::npos) break;
      at = comma + 1;
    }
    return out;
  }
  DIR* proc = ::opendir("/proc/asound");
  if (!proc) return out;
  while (dirent* card = ::readdir(proc)) {
    if (std::strncmp(card->d_name, "card", 4) != 0) continue;
    const std::string cdir = std::string("/proc/asound/") + card->d_name;
    DIR* cd = ::opendir(cdir.c_str());
    if (!cd) continue;
    while (dirent* f = ::readdir(cd)) {
      if (std::strncmp(f->d_name, "midi", 4) != 0) continue;
      const std::string name = first_line(cdir + "/" + f->d_name);
      if (name.find("Control Surface") != std::string::npos) continue;  // the panel is not a MIDI port
      out.push_back({"/dev/snd/midiC" + std::string(card->d_name + 4) + "D" + std::string(f->d_name + 4), name, looks_usb(name)});
    }
    ::closedir(cd);
  }
  ::closedir(proc);
  return out;
}

void Ports::open(int which) {
  close();
  for (const auto& p : find_ports()) {
    if ((which == 0 && p.usb) || (which == 1 && !p.usb)) continue;
    const int fd = ::open(p.path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) { std::fprintf(stderr, "chisel: MIDI port %s (%s): can't open\n", p.path.c_str(), p.name.c_str()); continue; }
    std::fprintf(stderr, "chisel: MIDI port %s (%s)%s\n", p.path.c_str(), p.name.c_str(), p.usb ? " [USB]" : "");
    fds_.push_back(fd);
    info_.push_back(p);
  }
}

void Ports::close() {
  for (int fd : fds_) ::close(fd);
  fds_.clear();
  info_.clear();
}

size_t Ports::read(uint8_t* buf, size_t len, int* port) {
  for (size_t i = 0; i < fds_.size(); ++i) {
    const long n = ::read(fds_[i], buf, len);
    if (n > 0) { if (port) *port = static_cast<int>(i); return static_cast<size_t>(n); }
  }
  return 0;
}

void Ports::write(std::span<const uint8_t> bytes, int skip) {
  for (size_t i = 0; i < fds_.size(); ++i) {
    if (static_cast<int>(i) == skip) continue;
    const int fd = fds_[i];
    size_t at = 0;
    while (at < bytes.size()) {
      const long n = ::write(fd, bytes.data() + at, bytes.size() - at);
      if (n <= 0) break;  // a full or vanished port drops the rest, never blocks
      at += static_cast<size_t>(n);
    }
  }
}
#else
std::vector<PortInfo> find_ports() { return {}; }
void Ports::open(int) {}
void Ports::close() {}
size_t Ports::read(uint8_t*, size_t, int*) { return 0; }
void Ports::write(std::span<const uint8_t>, int) {}
#endif

}  // namespace chisel::midi
