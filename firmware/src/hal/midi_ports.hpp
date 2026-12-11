// The MIDI ports other than the panel: the 3.5 mm TRS MIDI IN/OUT on the back and the
// MIDI port of the USB-C gadget. Linux shows each as an ALSA rawmidi device; the
// panel is the one named "Control Surface", and every other one is a MIDI port here.
//
// Which name belongs to which jack isn't documented, so every port found is listed
// with its own name, and MIDI CONFIG's PORT setting picks EXTERNAL (the TRS jacks),
// USB, or BOTH by matching the name. CHISEL_MIDI (a comma-separated list of device
// paths) overrides the search.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace chisel::midi {

struct PortInfo {
  std::string path;   // /dev/snd/midiCnDm
  std::string name;   // what /proc/asound says it is
  bool usb = false;   // the USB gadget's port (its name mentions a gadget or USB)
};

std::vector<PortInfo> find_ports();

class Ports {
 public:
  // Opens every port found that matches the choice (0 external, 1 USB, 2 both).
  void open(int which);
  void close();
  const std::vector<PortInfo>& open_ports() const { return info_; }
  // Fills buf from whichever port has bytes; returns how many, and from which port.
  size_t read(uint8_t* buf, size_t len, int* port);
  void write(std::span<const uint8_t> bytes, int skip = -1);  // to every open port but skip
  std::vector<int> fds() const { return fds_; }
  ~Ports() { close(); }

 private:
  std::vector<int> fds_;
  std::vector<PortInfo> info_;
};

}  // namespace chisel::midi
