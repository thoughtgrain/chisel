// what both scripts do over and over
auto to_page = [&](const char* view) { for (int k = 0; k < 8 && h.app.model().view != view; ++k) h.press(Button::B2); if (h.app.model().view != view) std::printf("  !! NO %s PAGE\n", view); };
// The effect, added to the chain if it isn't in it yet.
auto add_effect = [&] { for (int k = 0; k < 8 && h.app.model().device != "+ ADD"; ++k) h.clicks(1); h.press(Button::B3); h.calm(); };
auto to_effect = [&](const char* id) {
  if (h.app.model().device != "+ ADD") h.clicks(-8);
  for (int k = 0; k < 8 && h.app.model().device != "+ ADD" && h.app.model().device.find(id) == std::string::npos; ++k) h.clicks(1);
  if (h.app.model().device == "+ ADD") { add_effect(); h.choose(id); h.calm(); }
  if (h.app.model().device.find(id) == std::string::npos) std::printf("  !! NO %s\n", id);
};
auto preset = [&](const char* name, const char* shot = nullptr) { h.with(Button::Shift, Button::B3); h.calm(); h.choose(name, false); h.wait(0.3); if (shot) h.shot(shot); h.press(Button::EncoderPush); h.calm(); };
auto sound = [&](const char* kind, const char* name, const char* shot = nullptr) { h.choose(kind); h.calm(); h.choose(name, false); h.wait(0.3); if (shot) h.shot(shot); h.press(Button::EncoderPush); h.calm(); };
auto track = [&](int t) { h.down(Button::PadBank); h.wait(0.1); h.pad(t); h.up(Button::PadBank); h.wait(0.3); };
// SEQ RECORD, stopped: play what goes in a step, holding it as long as it should last and leaning as I go.
// lean: 0 a plain hit, 1 leaning in, -1 letting go
struct Hit { int step; std::vector<int> pads; int len; int vel; int lean; const char* shot; };
int lasts = 1, at = 1;
auto write = [&](std::vector<Hit> hits, int steps) {
  lasts = 1; at = 1;
  for (const auto& n : hits) {
    if (n.step != at) h.clicks(n.step - at);
    for (int p : n.pads) h.pad_on(p, n.vel);
    ++h.presses;
    h.wait(0.2);
    if (n.len != lasts) { h.clicks(n.len - lasts); lasts = n.len; }
    if (n.lean) for (int k = 0; k <= 16; ++k) { const int v = n.lean > 0 ? k * 127 / 16 : 127 - k * 7; for (int p : n.pads) h.feed({0xA9, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(v)}); h.wait(0.04); }
    if (n.shot) h.shot(n.shot);
    for (int p : n.pads) h.pad_off(p);
    h.wait(0.3);
    at = (n.step - 1 + n.len) % steps + 1;
  }
};
auto high_cut = [&](double hz) { ++h.presses; h.down(Button::Shift); auto now = [&] { const auto v = h.app.model().rows[1][2].value; return v == "OFF" ? 99999.0 : std::strtod(v.c_str(), nullptr) * (v.back() == 'k' ? 1000 : 1); }; h.turn(2, 127); for (int k = 126; k > 30 && now() > hz; --k) h.turn(2, k); h.up(Button::Shift); std::printf("  HIGH CUT -> %s\n", h.app.model().rows[1][2].value.c_str()); h.wait(1); };
