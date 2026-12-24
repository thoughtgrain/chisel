#include "hal/midi_ports.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifndef __wasi__
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace magpie::midi {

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
  if (const char* env = std::getenv("MAGPIE_MIDI")) {
    std::string list = env;
    for (size_t at = 0; at <= list.size();) {
      size_t comma = list.find(',', at);
      std::string p = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
      if (!p.empty() && ::access(p.c_str(), F_OK) == 0) out.push_back({p, p, looks_usb(p)});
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
  std::sort(out.begin(), out.end(), [](const PortInfo& a, const PortInfo& b) { return a.path < b.path; });
  std::vector<PortInfo> named = out;  // two ports with one name: tell them apart by device
  for (auto& p : named)
    if (std::count_if(out.begin(), out.end(), [&](const PortInfo& q) { return q.name == p.name; }) > 1) p.name += " " + p.path.substr(p.path.find("midi") + 4);
  return named;
}

void Ports::refresh(const std::vector<PortInfo>& found, int which, const std::string& name) {
  auto wanted = [&](const PortInfo& p) { return which == 0 ? !p.usb : which == 1 ? p.usb : which == 3 ? p.name == name : true; };
  for (size_t i = ports_.size(); i-- > 0;) {
    const bool here = std::any_of(found.begin(), found.end(), [&](const PortInfo& p) { return p.path == ports_[i].info.path && p.name == ports_[i].info.name; });
    if (!here || !wanted(ports_[i].info)) drop(i);
  }
  std::erase_if(failed_, [&](const std::string& f) { return std::none_of(found.begin(), found.end(), [&](const PortInfo& p) { return p.path == f; }); });
  for (const auto& p : found) {
    if (!wanted(p) || std::any_of(ports_.begin(), ports_.end(), [&](const Open& o) { return o.info.path == p.path; })) continue;
    int fd = -1;
    for (int mode : {O_RDWR, O_RDONLY, O_WRONLY})  // a jack can be one-way
      if (fd < 0) fd = ::open(p.path.c_str(), mode | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
      if (std::find(failed_.begin(), failed_.end(), p.path) == failed_.end()) {
        std::fprintf(stderr, "magpie: MIDI port %s (%s): can't open: %s\n", p.path.c_str(), p.name.c_str(), std::strerror(errno));
        failed_.push_back(p.path);
      }
      continue;
    }
    std::erase(failed_, p.path);
    std::fprintf(stderr, "magpie: MIDI port %s (%s)%s\n", p.path.c_str(), p.name.c_str(), p.usb ? " [USB]" : "");
    ports_.push_back({p, fd});
  }
}

void Ports::drop(size_t i) {
  ::close(ports_[i].fd);
  ports_.erase(ports_.begin() + static_cast<long>(i));
}

void Ports::close() {
  while (!ports_.empty()) drop(ports_.size() - 1);
}

size_t Ports::read(size_t i, uint8_t* buf, size_t len) {
  const long n = ::read(ports_[i].fd, buf, len);
  return n > 0 ? static_cast<size_t>(n) : 0;
}

void Ports::write(std::span<const uint8_t> bytes) {
  for (size_t i = 0; i < ports_.size(); ++i) write(i, bytes);
}

void Ports::write(size_t i, std::span<const uint8_t> bytes) {
  size_t at = 0;
  while (at < bytes.size()) {
    const long n = ::write(ports_[i].fd, bytes.data() + at, bytes.size() - at);
    if (n <= 0) break;  // a full or vanished port drops the rest, never blocks
    at += static_cast<size_t>(n);
  }
}
#else
std::vector<PortInfo> find_ports() { return {}; }
void Ports::refresh(const std::vector<PortInfo>&, int, const std::string&) {}
void Ports::close() {}
size_t Ports::read(size_t, uint8_t*, size_t) { return 0; }
void Ports::write(std::span<const uint8_t>) {}
void Ports::write(size_t, std::span<const uint8_t>) {}
void Ports::drop(size_t) {}
#endif

}  // namespace magpie::midi
