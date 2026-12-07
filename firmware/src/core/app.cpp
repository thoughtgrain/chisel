#include "core/app.hpp"

#include <algorithm>
#include <cstdio>

#include "ui/palette.hpp"

namespace chisel {

using surface::Button;
using surface::Event;
using surface::Level;

namespace {
constexpr int kLowTier = 19;   // ~15% of 127: bypassed, muted or empty
std::string pct(int v) { return std::to_string((v * 100 + 63) / 127); }
std::string hex2(int v) { char b[8]; std::snprintf(b, sizeof b, "0x%02X", v & 0xFF); return b; }
constexpr char kBanks[] = "ABCDEFGH";
}  // namespace

void App::light(Button b, Level l) {
  auto i = static_cast<size_t>(b);
  if (led_[i] == l) return;  // only send changes
  led_[i] = l;
  auto bytes = surface::button_light(b, l);
  if (!bytes.empty()) out_.write(bytes);
}

void App::pad_light(int pad, int brightness) {
  uint32_t c = palette::kTrack[(pad - 1) % 4];
  auto scale = [brightness](uint32_t v) { return static_cast<uint8_t>((v * static_cast<uint32_t>(brightness)) / 127); };
  out_.write(surface::pad_colour(pad, scale((c >> 16) & 0xFF), scale((c >> 8) & 0xFF), scale(c & 0xFF)));
}

void App::note(std::string big, std::string small) { big_ = std::move(big); small_ = std::move(small); }

void App::start() {
  for (const auto& b : surface::buttons()) {
    led_[static_cast<size_t>(b.id)] = Level::Off;
    light(b.id, Level::Dim);
  }
  for (int p = 1; p <= 16; ++p) pad_light(p, kLowTier);
  for (int k = 0; k < 8; ++k) out_.write(surface::bank_light(k, k == bank_ ? Level::Full : Level::Off));
}

void App::shutdown() {
  for (const auto& b : surface::buttons()) light(b.id, Level::Off);
  for (int p = 1; p <= 16; ++p) pad_light(p, 0);
  for (int k = 0; k < 8; ++k) out_.write(surface::bank_light(k, Level::Off));
}

void App::handle(const Event& e, int64_t now_ms) {
  using T = Event::Type;
  const bool shift = held_[static_cast<size_t>(Button::Shift)];
  switch (e.type) {
    case T::PadDown:
      last_pad_ = e.pad;
      pad_light(e.pad, std::max(kLowTier, e.value));
      note("PAD " + std::to_string(e.pad), "Velocity " + std::to_string(e.value) + ". Track colour " + std::to_string((e.pad - 1) % 4 + 1) + ".");
      if (shift) shift_combo_ = true;
      break;
    case T::PadPressure:
      pad_light(e.pad, std::max(kLowTier, e.value));
      note("PAD " + std::to_string(e.pad), "Pressure " + std::to_string(e.value) + " (poly aftertouch).");
      break;
    case T::PadUp:
      pad_light(e.pad, kLowTier);
      break;
    case T::ButtonDown: {
      auto i = static_cast<size_t>(e.button);
      held_[i] = true;
      light(e.button, Level::Full);
      const auto& bi = surface::info(e.button);
      if (e.button == Button::Shift) { shift_combo_ = false; note("SHIFT", "Tap alone: HELP. Hold with a control: its shift job."); break; }
      if (shift) shift_combo_ = true;
      if (e.button == Button::PadBank) {
        out_.write(surface::bank_light(bank_, Level::Off));
        bank_ = (bank_ + (shift ? 7 : 1)) % 8;
        out_.write(surface::bank_light(bank_, Level::Full));
        note(std::string("BANK ") + kBanks[bank_], "Sent CC " + std::to_string(57 + bank_) + ". Did light " + kBanks[bank_] + " come on?");
        break;
      }
      note(std::string(bi.name), shift ? "With SHIFT held." : "Note " + std::to_string(bi.note) + " on channel 1.");
      break;
    }
    case T::ButtonUp: {
      auto i = static_cast<size_t>(e.button);
      held_[i] = false;
      if (e.button == Button::Shift) {
        if (!shift_combo_) {
          help_ = !help_;  // a tap of SHIFT on its own
          note(help_ ? "HELP ON" : "HELP OFF", "SHIFT tapped on its own.");
        }
        light(Button::Shift, help_ ? Level::Full : Level::Dim);  // SHIFT's light shows HELP
        break;
      }
      light(e.button, Level::Dim);
      break;
    }
    case T::Absolute: {
      auto idx = static_cast<size_t>(e.control);
      controls_[idx] = e.value;
      if (shift) shift_combo_ = true;
      note(std::string(surface::name(e.control)) + " " + pct(e.value) + "%", "Raw " + std::to_string(e.value) + " of 127.");
      break;
    }
    case T::Encoder:
      controls_[5] += e.delta;
      if (shift) shift_combo_ = true;
      note("ENCODER " + std::string(e.delta > 0 ? "+1" : "-1"), "Raw " + hex2(e.value) + ". Turn it clockwise: is that +1?");
      break;
  }
  tick(now_ms);
}

void App::tick(int64_t now_ms) {
  bool combo = held_[static_cast<size_t>(Button::Shift)] && held_[static_cast<size_t>(Button::Stop)];
  if (!combo) { quit_hold_since_ = -1; return; }
  shift_combo_ = true;  // releasing SHIFT after this isn't a tap
  if (quit_hold_since_ < 0) quit_hold_since_ = now_ms;
  if (now_ms - quit_hold_since_ >= kQuitHoldMs) quit_ = true;
}

screen::Model App::model() const {
  screen::Model m;
  m.track = 0;
  m.view = help_ ? "HELP" : "M0";
  m.device = "HELLO PANEL";
  m.right = "VOL " + pct(controls_[3]) + "%";
  m.meter = 0;
  m.b = {"B1", "B2", "B3"};
  for (int i = 0; i < 3; ++i)
    if (held_[static_cast<size_t>(Button::B1) + i]) m.b_on = i;
  m.visual_big = big_;
  m.visual_lines = {small_};
  if (quit_hold_since_ >= 0) m.visual_lines.push_back("Keep holding SHIFT + STOP to quit...");
  auto cell = [](std::string l, int v) { return screen::Cell{std::move(l), std::to_string(v), static_cast<float>(v) / 127.0f}; };
  m.rows[0] = {cell("K1", controls_[0]), cell("K2", controls_[1]), cell("K3", controls_[2]),
               screen::Cell{"ENCODER", std::to_string(controls_[5]), -1}};
  m.rows[1] = {cell("FADER", controls_[4]), cell("MAIN VOL", controls_[3]),
               screen::Cell{"BANK", std::string(1, kBanks[bank_]), static_cast<float>(bank_) / 7.0f},
               screen::Cell{"PAD", last_pad_ ? std::to_string(last_pad_) : "—", -1}};
  m.active_row = 0;
  m.acts_wide = "HOLD SHIFT + STOP 1 S TO EXIT";
  return m;
}

}  // namespace chisel
