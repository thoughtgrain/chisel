// The MPC Sample's control surface: pads, buttons, knobs, fader, encoder and
// their lights, as seen over the panel microcontroller's MIDI link.
//
// Numbering comes from community reverse engineering, verified on hardware
// (gospodindilly-ops/mpc-sample-lab, docs/control-surface-protocol.en.md, and
// the MPC Sample Secrets guide). Two things are still unverified and M0 probes
// them: which encoder value means clockwise, and whether CC 57-64 drive the
// PAD BANK A-H lights. The pad-colour SysEx pad index is also worth confirming.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hal/midi.hpp"

namespace chisel::surface {

enum class Button : uint8_t {
  Sample, Seq, PadFx, KnobFx, Shift, PadBank, Erase, NoteRepeat, B1, B2, B3,
  Chop, Mute, Loop, Levels16, SampleSelect, TapTempo, EncoderPush, Minus, Plus,
  SampleRecord, SeqRecord, Stop, Play,
  Count
};
inline constexpr int kButtonCount = static_cast<int>(Button::Count);

enum class Led : uint8_t { None, Single, Bicolour };
enum class Level : uint8_t { Off, Dim, Full };  // the three brightness tiers the spec uses

struct ButtonInfo {
  Button id;
  std::string_view name;  // as printed on the panel
  uint8_t note;           // note number on channel 1; the LED uses the same number as a CC
  Led led;
};
const std::array<ButtonInfo, kButtonCount>& buttons();
const ButtonInfo& info(Button b);
std::optional<Button> button_for_note(uint8_t note);

// Pads: the panel sends the classic MPC drum-note layout on channel 10.
// kPadNotes[i] is the note for pad i+1 (pad 1 is bottom-left).
inline constexpr std::array<uint8_t, 16> kPadNotes = {37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53};
std::optional<int> pad_for_note(uint8_t note);  // 1-16

enum class Control : uint8_t { K1, K2, K3, MainVolume, Fader, Encoder };
std::string_view name(Control c);

struct Event {
  enum class Type : uint8_t { PadDown, PadPressure, PadUp, ButtonDown, ButtonUp, Absolute, Encoder } type{};
  int pad = 0;            // 1-16 for pad events
  Button button{};        // for button events
  Control control{};      // for Absolute (K1-K3, MAIN VOLUME, FADER) and Encoder
  int value = 0;          // velocity, pressure, or 0-127 position
  int delta = 0;          // encoder steps, +1 = clockwise (see kEncoderClockwise)
};

// CC 100 sends 0x01 or 0x7F per detent. Which one is clockwise isn't verified
// yet; M0 shows the raw value so it can be checked and this flipped.
inline constexpr int kEncoderClockwise = +1;  // applied to 0x01

std::optional<Event> decode(const midi::Message& m);

// Output messages, as bytes to write to the port.
std::vector<uint8_t> button_light(Button b, Level level);           // empty if the button has no LED
std::vector<uint8_t> bank_light(int bank, Level level);             // bank 0-7 = A-H, CC 57-64 (hypothesis)
std::vector<uint8_t> pad_colour(int pad, uint8_t r, uint8_t g, uint8_t b);  // pad 1-16, 8-bit colour in

// A byte pipe to the panel. The real one is ALSA rawmidi; tests and the
// simulator use a loopback.
class Port {
 public:
  virtual ~Port() = default;
  virtual long read(uint8_t* buf, size_t len) = 0;  // >0 bytes, 0 nothing waiting, <0 error
  virtual bool write(std::span<const uint8_t> bytes) = 0;
  virtual int fd() const { return -1; }  // for poll(); -1 if not pollable
};

class LoopbackPort final : public Port {
 public:
  void push_input(std::span<const uint8_t> bytes) { in_.insert(in_.end(), bytes.begin(), bytes.end()); }
  long read(uint8_t* buf, size_t len) override;
  bool write(std::span<const uint8_t> bytes) override { out_.insert(out_.end(), bytes.begin(), bytes.end()); return true; }
  const std::vector<uint8_t>& written() const { return out_; }
  void clear_written() { out_.clear(); }

 private:
  std::vector<uint8_t> in_, out_;
};

// Finds the rawmidi device named "Control Surface" under /proc/asound and opens
// it. CHISEL_SURFACE=/dev/snd/midiCxDy overrides the search.
std::unique_ptr<Port> open_rawmidi(std::string* error);

}  // namespace chisel::surface
