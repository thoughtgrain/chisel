// The MIDI ports other than the panel: the 3.5 mm TRS MIDI IN/OUT on the back and the
// MIDI port of the USB-C gadget. Linux shows each as an ALSA rawmidi device; the
// panel is the one named "Control Surface", and every other one is a MIDI port here.
//
// Which name belongs to which jack isn't documented. TRS JACKS and USB go by a guess from
// the name, and MIDI CONFIG's PORT also lists every port by its own name, so a wrong
// guess can be put right on the unit. MAGPIE_MIDI (a comma-separated list of device
// paths) overrides the search.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace magpie::midi {

struct PortInfo {
  std::string path;   // /dev/snd/midiCnDm
  std::string name;   // what /proc/asound says it is
  bool usb = false;   // the USB gadget's port (its name mentions a gadget or USB)
};

std::vector<PortInfo> find_ports();

class Ports {
 public:
  // Opens what matches the choice (0 the jacks, 1 USB, 2 both, 3 the port called name) and
  // closes what doesn't or has gone. Ports already open stay open, so call it any time.
  void refresh(const std::vector<PortInfo>& found, int which, const std::string& name);
  void close();
  size_t size() const { return ports_.size(); }
  const PortInfo& info(size_t i) const { return ports_[i].info; }
  int fd(size_t i) const { return ports_[i].fd; }
  size_t read(size_t i, uint8_t* buf, size_t len);
  void write(std::span<const uint8_t> bytes);              // to every open port
  void write(size_t i, std::span<const uint8_t> bytes);
  void drop(size_t i);                                     // it was unplugged; refresh() finds it when it's back
  ~Ports() { close(); }

 private:
  struct Open { PortInfo info; int fd; };
  std::vector<Open> ports_;
  std::vector<std::string> failed_;  // couldn't be opened: said once in the log
};

}  // namespace magpie::midi
