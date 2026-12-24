#include "hal/surface.hpp"

#ifndef __wasi__
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace chisel::surface {

namespace {
using B = Button;
constexpr std::array<ButtonInfo, kButtonCount> kButtons = {{
    {B::Sample, "SAMPLE", 6, Led::Bicolour},
    {B::Seq, "SEQ", 7, Led::Bicolour},
    {B::PadFx, "PAD FX", 1, Led::Bicolour},
    {B::KnobFx, "KNOB FX", 0, Led::Bicolour},
    {B::Shift, "SHIFT", 49, Led::Single},
    {B::PadBank, "PAD BANK", 35, Led::Single},
    {B::Erase, "ERASE", 9, Led::Bicolour},
    {B::NoteRepeat, "NOTE REPEAT", 11, Led::Single},
    {B::B1, "B1", 12, Led::None},
    {B::B2, "B2", 13, Led::None},
    {B::B3, "B3", 14, Led::None},
    {B::Chop, "CHOP", 75, Led::Bicolour},
    {B::Mute, "MUTE", 43, Led::Bicolour},
    {B::Loop, "LOOP", 74, Led::Bicolour},
    {B::Levels16, "16 LEVELS", 40, Led::Bicolour},
    {B::SampleSelect, "SAMPLE SELECT", 36, Led::Bicolour},
    {B::TapTempo, "TAP TEMPO", 53, Led::Bicolour},
    {B::EncoderPush, "ENCODER", 111, Led::None},
    {B::Minus, "-", 55, Led::Single},
    {B::Plus, "+", 54, Led::Single},
    {B::SampleRecord, "SAMPLE RECORD", 73, Led::Single},
    {B::SeqRecord, "SEQ RECORD", 80, Led::Single},
    {B::Stop, "STOP", 81, Led::Single},
    {B::Play, "PLAY", 82, Led::Single},
}};

constexpr uint8_t kPadChannel = 9;     // channel 10
constexpr uint8_t kButtonChannel = 0;  // channel 1

std::optional<Control> control_for_cc(uint8_t cc) {
  switch (cc) {
    case 16: return Control::K1;
    case 17: return Control::K2;
    case 18: return Control::K3;
    case 19: return Control::MainVolume;
    case 20: return Control::Fader;
    case 100: return Control::Encoder;
    default: return std::nullopt;
  }
}

uint8_t to7(uint8_t v) { return static_cast<uint8_t>(v >> 1); }
}  // namespace

const std::array<ButtonInfo, kButtonCount>& buttons() { return kButtons; }
const ButtonInfo& info(Button b) { return kButtons[static_cast<size_t>(b)]; }

std::optional<Button> button_for_note(uint8_t note) {
  for (const auto& b : kButtons)
    if (b.note == note) return b.id;
  return std::nullopt;
}

std::optional<int> pad_for_note(uint8_t note) {
  for (size_t i = 0; i < kPadNotes.size(); ++i)
    if (kPadNotes[i] == note) return static_cast<int>(i) + 1;
  return std::nullopt;
}

std::string_view name(Control c) {
  switch (c) {
    case Control::K1: return "K1";
    case Control::K2: return "K2";
    case Control::K3: return "K3";
    case Control::MainVolume: return "MAIN VOL";
    case Control::Fader: return "FADER";
    case Control::Encoder: return "ENCODER";
  }
  return "?";
}

std::optional<Event> decode(const midi::Message& m) {
  using K = midi::Kind;
  Event e;
  if (m.channel == kPadChannel && (m.kind == K::NoteOn || m.kind == K::NoteOff || m.kind == K::PolyPressure)) {
    auto pad = pad_for_note(m.data1);
    if (!pad) return std::nullopt;
    e.pad = *pad;
    if (m.kind == K::NoteOn) { e.type = Event::Type::PadDown; e.value = m.data2; }
    else if (m.kind == K::NoteOff) { e.type = Event::Type::PadUp; }
    else { e.type = Event::Type::PadPressure; e.value = m.data2; }
    return e;
  }
  if (m.channel != kButtonChannel) return std::nullopt;
  if (m.kind == K::NoteOn || m.kind == K::NoteOff) {
    if (m.kind == K::NoteOn && m.data2 != 127) return std::nullopt;  // the panel presses at 127 and nothing else: this is noise
    auto b = button_for_note(m.data1);
    if (!b) return std::nullopt;
    e.type = m.kind == K::NoteOn ? Event::Type::ButtonDown : Event::Type::ButtonUp;
    e.button = *b;
    return e;
  }
  if (m.kind == K::ControlChange) {
    auto c = control_for_cc(m.data1);
    if (!c) return std::nullopt;
    e.control = *c;
    if (*c == Control::Encoder) {
      e.type = Event::Type::Encoder;
      int raw = m.data2 > 64 ? static_cast<int>(m.data2) - 128 : m.data2;  // 0x01 = +1, 0x7F = -1
      e.delta = raw * kEncoderClockwise;
      e.value = m.data2;
    } else {
      e.type = Event::Type::Absolute;
      e.value = m.data2;
    }
    return e;
  }
  return std::nullopt;
}

std::vector<uint8_t> button_light(Button b, Level level) {
  const auto& bi = info(b);
  const auto l = static_cast<uint8_t>(level);
  switch (bi.led) {
    case Led::None: return {};
    case Led::Single: return midi::control_change(kButtonChannel, bi.note, l);  // 0 off, 1 dim, 2 full
    case Led::Bicolour: return midi::control_change(kButtonChannel, bi.note, static_cast<uint8_t>(3 * l + l));  // both dies
  }
  return {};
}

std::vector<uint8_t> bank_light(int bank, Level level) {
  if (bank < 0 || bank > 7) return {};
  return midi::control_change(kButtonChannel, static_cast<uint8_t>(57 + bank), static_cast<uint8_t>(level));
}

std::vector<uint8_t> pad_colour(int pad, uint8_t r, uint8_t g, uint8_t b) {
  if (pad < 1 || pad > 16) return {};
  // Akai SysEx, command 0x65, 4 data bytes: pad index, R, G, B (7-bit each).
  return {0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, static_cast<uint8_t>(pad - 1), to7(r), to7(g), to7(b), 0xF7};
}

long LoopbackPort::read(uint8_t* buf, size_t len) {
  size_t n = std::min(len, in_.size());
  std::copy_n(in_.begin(), n, buf);
  in_.erase(in_.begin(), in_.begin() + static_cast<long>(n));
  return static_cast<long>(n);
}

#ifndef __wasi__
namespace {
class RawMidiPort final : public Port {
 public:
  explicit RawMidiPort(int fd) : fd_(fd) {}
  ~RawMidiPort() override { if (fd_ >= 0) ::close(fd_); }
  long read(uint8_t* buf, size_t len) override {
    long n = ::read(fd_, buf, len);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
    return n;
  }
  bool write(std::span<const uint8_t> bytes) override {
    size_t done = 0;
    int spins = 0;
    while (done < bytes.size()) {
      long n = ::write(fd_, bytes.data() + done, bytes.size() - done);
      if (n > 0) { done += static_cast<size_t>(n); continue; }
      if (n < 0 && errno != EAGAIN && errno != EINTR) return false;
      if (++spins > 1000) return false;  // the panel stopped draining; give up rather than hang the UI
      ::usleep(100);
    }
    return true;
  }
  int fd() const override { return fd_; }

 private:
  int fd_;
};

std::string find_control_surface() {
  // Each /proc/asound/cardN/midiM file starts with the rawmidi device's name.
  DIR* proc = ::opendir("/proc/asound");
  if (!proc) return {};
  std::string found;
  while (dirent* card = ::readdir(proc)) {
    if (std::strncmp(card->d_name, "card", 4) != 0) continue;
    std::string cdir = std::string("/proc/asound/") + card->d_name;
    DIR* cd = ::opendir(cdir.c_str());
    if (!cd) continue;
    while (dirent* f = ::readdir(cd)) {
      if (std::strncmp(f->d_name, "midi", 4) != 0) continue;
      std::ifstream in(cdir + "/" + f->d_name);
      std::string first;
      std::getline(in, first);
      if (first.find("Control Surface") != std::string::npos) {
        found = "/dev/snd/midiC" + std::string(card->d_name + 4) + "D" + std::string(f->d_name + 4);
        break;
      }
    }
    ::closedir(cd);
    if (!found.empty()) break;
  }
  ::closedir(proc);
  return found;
}
}  // namespace

std::unique_ptr<Port> open_rawmidi(std::string* error) {
  const char* env = std::getenv("CHISEL_SURFACE");
  std::string path = env ? env : find_control_surface();
  if (path.empty()) {
    if (error) *error = "no rawmidi device named \"Control Surface\" (is this an MPC Sample? set CHISEL_SURFACE to override)";
    return nullptr;
  }
  int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) {
    if (error) *error = "can't open " + path + ": " + std::strerror(errno) + " (is the stock app still running?)";
    return nullptr;
  }
  return std::make_unique<RawMidiPort>(fd);
}
#else
std::unique_ptr<Port> open_rawmidi(std::string* error) { if (error) *error = "no panel in the browser"; return nullptr; }
#endif

}  // namespace chisel::surface
