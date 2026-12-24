#include "hal/midi.hpp"

namespace magpie::midi {

int data_length(uint8_t status) {
  if (status == 0xF1) return 1;
  if (status == 0xF2) return 2;
  switch (status & 0xF0) {
    case 0x80: case 0x90: case 0xA0: case 0xB0: case 0xE0: return 2;
    case 0xC0: case 0xD0: return 1;
    default: return 0;
  }
}

void Parser::feed(std::span<const uint8_t> bytes) {
  for (uint8_t b : bytes) {
    if (b >= 0xF8) {  // real-time bytes can arrive anywhere, even inside a message; they don't touch running status
      Message m;
      switch (b) {
        case 0xF8: m.kind = Kind::Clock; break;
        case 0xFA: m.kind = Kind::Start; break;
        case 0xFB: m.kind = Kind::Continue; break;
        case 0xFC: m.kind = Kind::Stop; break;
        default: continue;  // active sensing, reset: ignored
      }
      sink_(m);
      continue;
    }
    if (b == 0xF0) {
      in_sysex_ = true;
      sysex_.clear();
      status_ = 0;
      continue;
    }
    if (b == 0xF7) {
      if (in_sysex_) {
        Message m;
        m.kind = Kind::SysEx;
        m.sysex = sysex_;
        sink_(m);
      }
      in_sysex_ = false;
      continue;
    }
    if (b & 0x80) {  // any other status byte ends a SysEx and starts a message
      in_sysex_ = false;
      if (b >= 0xF3) { status_ = 0; continue; }  // the rest of system common: not used here
      status_ = b;
      have_ = 0;
      continue;
    }
    if (in_sysex_) {
      if (sysex_.size() < kMaxSysex) sysex_.push_back(b);
      else in_sysex_ = false;
      continue;
    }
    if (!status_) continue;  // stray data byte
    data_[have_++] = b;
    if (have_ == data_length(status_)) {
      dispatch();
      have_ = 0;  // keep status_: running status, which system common messages never have
      if (status_ >= 0xF0 || !running_) status_ = 0;
    }
  }
}

void Parser::dispatch() {
  Message m;
  m.channel = status_ & 0x0F;
  m.data1 = data_[0];
  m.data2 = data_length(status_) == 2 ? data_[1] : 0;
  if (status_ >= 0xF0) {
    m.channel = 0;
    m.kind = status_ == 0xF1 ? Kind::QuarterFrame : Kind::SongPosition;
    sink_(m);
    return;
  }
  switch (status_ & 0xF0) {
    case 0x80: m.kind = Kind::NoteOff; break;
    case 0x90: m.kind = m.data2 ? Kind::NoteOn : Kind::NoteOff; break;  // velocity 0 = note off
    case 0xA0: m.kind = Kind::PolyPressure; break;
    case 0xB0: m.kind = Kind::ControlChange; break;
    case 0xC0: m.kind = Kind::ProgramChange; break;
    case 0xD0: m.kind = Kind::ChannelPressure; break;
    case 0xE0: m.kind = Kind::PitchBend; break;
    default: return;
  }
  sink_(m);
}

std::vector<uint8_t> control_change(uint8_t channel, uint8_t cc, uint8_t value) {
  return {static_cast<uint8_t>(0xB0 | (channel & 0x0F)), static_cast<uint8_t>(cc & 0x7F), static_cast<uint8_t>(value & 0x7F)};
}

std::vector<uint8_t> note_off(uint8_t channel, uint8_t note) {
  return {static_cast<uint8_t>(0x80 | (channel & 0x0F)), static_cast<uint8_t>(note & 0x7F), 0};
}

std::vector<uint8_t> note_on(uint8_t channel, uint8_t note, uint8_t velocity) {
  return {static_cast<uint8_t>(0x90 | (channel & 0x0F)), static_cast<uint8_t>(note & 0x7F), static_cast<uint8_t>(velocity & 0x7F)};
}

}  // namespace magpie::midi
