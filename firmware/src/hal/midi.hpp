// MIDI byte stream parsing and message building.
//
// The MPC Sample's panel microcontroller speaks plain MIDI over a UART that
// Linux exposes as an ALSA rawmidi port. It always sends full 3-byte channel
// messages (no running status), but this parser handles running status and
// SysEx anyway, so the same code works on the external MIDI ports later.
#pragma once
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace chisel::midi {

enum class Kind : uint8_t { NoteOff, NoteOn, PolyPressure, ControlChange, ProgramChange, ChannelPressure, PitchBend, SysEx,
                             Clock, Start, Continue, Stop,  // real-time bytes, which can arrive anywhere
                             QuarterFrame, SongPosition };  // system common: MTC (data1), and sixteenths (data1 low, data2 high)

struct Message {
  Kind kind{};
  uint8_t channel = 0;  // 0-15
  uint8_t data1 = 0;
  uint8_t data2 = 0;
  std::vector<uint8_t> sysex;  // only for Kind::SysEx: the bytes between F0 and F7
};

// Feed bytes in any chunking; complete messages come out through the callback.
class Parser {
 public:
  using Sink = std::function<void(const Message&)>;
  // running: allow running status. Off for the panel, which never uses it: there, bytes without
  // their own status mean one got lost, and guessing could turn a pad into a button.
  explicit Parser(Sink sink, bool running = true) : sink_(std::move(sink)), running_(running) {}
  void feed(std::span<const uint8_t> bytes);

 private:
  void dispatch();
  Sink sink_;
  bool running_;
  uint8_t status_ = 0;  // running status, 0 = none
  uint8_t data_[2]{};
  int have_ = 0;
  bool in_sysex_ = false;
  std::vector<uint8_t> sysex_;
  static constexpr size_t kMaxSysex = 4096;  // drop runaway SysEx rather than grow forever
};

// Data bytes needed after a status byte (0 for SysEx/system).
int data_length(uint8_t status);

// Builders return the exact bytes to send.
std::vector<uint8_t> control_change(uint8_t channel, uint8_t cc, uint8_t value);
std::vector<uint8_t> note_on(uint8_t channel, uint8_t note, uint8_t velocity);
std::vector<uint8_t> note_off(uint8_t channel, uint8_t note);

}  // namespace chisel::midi
