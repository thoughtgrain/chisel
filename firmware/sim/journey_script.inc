// the song: F sharp minor at 78, four bars to a phrase
auto to_page = [&](const char* view) { for (int k = 0; k < 8 && h.app.model().view != view; ++k) h.press(Button::B2); if (h.app.model().view != view) std::printf("  !! NO %s PAGE\n", view); };
auto to_effect = [&](const char* id) { for (int k = 0; k < 12 && h.app.model().device.find(id) == std::string::npos; ++k) h.clicks(k < 6 ? 1 : -1); if (h.app.model().device.find(id) == std::string::npos) std::printf("  !! NO %s\n", id); };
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
// 1. a clean start
h.with(Button::Erase, Button::Seq); h.shot("clean"); h.calm();
h.down(Button::TapTempo); h.clicks(static_cast<int>(std::lround(78 - h.e.bpm()))); h.up(Button::TapTempo); h.calm();
// 2. drums, with hands
h.press(Button::B3); h.wait(0.3); sound("KITS", "ACOUSTIC KIT", "kits");
h.press(Button::B1); h.pad(2); h.calm(); h.shot("snare-touch-tap"); h.pad_on(2); h.wait(0.5); for (int k = 0; k < 12; ++k) { h.feed({0xA9, surface::kPadNotes[1], static_cast<uint8_t>(k * 10)}); h.wait(0.05); } h.shot("snare-touch"); h.pad_off(2); h.calm();
h.press(Button::Seq); h.press(Button::Plus); h.press(Button::Plus); h.press(Button::Minus); h.press(Button::SeqRecord); h.calm();
write({{1, {1}, 1, 112, 0, nullptr}, {5, {5}, 1, 92, 0, nullptr}, {9, {2}, 1, 105, 0, nullptr}, {12, {1}, 3, 84, 0, "kick-held"}, {15, {5}, 1, 66, 0, nullptr},
       {17, {1}, 1, 108, 0, nullptr}, {21, {5}, 1, 88, 0, nullptr}, {22, {3}, 3, 78, 1, "tom-leaned"}, {25, {2}, 1, 102, 0, nullptr}, {29, {2}, 4, 60, 1, "roll"}}, 32);
h.press(Button::SeqRecord); h.calm(); h.shot("drums");
h.record("1-drums", 4);
// its EQ, a drum at a time, and quieter hats
h.press(Button::Sample); h.pad(1); to_page("EQ"); h.dial(0, 0, "2"); h.dial(0, 1, "-4"); h.dial(1, 1, "400"); h.calm(); h.pad(1); h.wait(0.05); h.shot("kick-eq");
h.pad(5); h.dial(1, 0, "500"); h.dial(0, 2, "4"); h.calm(); h.pad(5); h.wait(0.05); h.shot("hat-eq");
// 3. the bass
track(2); h.press(Button::Sample); h.pad(1); sound("BASSES", "SYNTH BASS", "basses");
h.press(Button::Levels16); h.dial(0, 0, "F#"); h.dial(0, 1, "MINOR"); h.calm(); h.shot("minor"); h.with(Button::Shift, Button::B3); h.calm();
h.press(Button::B1); h.calm(); h.shot("bass-octave");
h.press(Button::Seq); for (int k = 0; k < 6; ++k) h.press(Button::Plus); for (int k = 0; k < 3; ++k) h.press(Button::Minus); h.press(Button::SeqRecord); h.calm();
write({{1, {1}, 5, 110, 0, nullptr}, {10, {5}, 2, 90, 0, nullptr}, {15, {8}, 2, 100, 0, "bass-write"},
       {17, {6}, 5, 108, 0, nullptr}, {26, {5}, 1, 86, 0, nullptr}, {27, {3}, 2, 98, 0, nullptr},
       {33, {4}, 5, 108, 0, nullptr}, {42, {8}, 2, 98, 0, nullptr}, {47, {7}, 2, 92, 0, nullptr},
       {49, {7}, 5, 110, 0, nullptr}, {58, {5}, 1, 90, 0, nullptr}, {59, {2}, 2, 92, 0, nullptr}}, 64);
h.press(Button::SeqRecord); h.calm(); h.shot("bass-written");
h.press(Button::Sample); h.calm(); h.with(Button::Shift, Button::B2); h.calm(); h.turn(1, 64); h.turn(1, 80); h.calm(); h.press(Button::B3); h.dial(0, 1, "2/1"); h.calm(); h.shot("bass-mod"); h.press(Button::Sample);
to_page("EQ"); h.dial(0, 1, "4"); h.dial(1, 1, "800"); h.calm(); h.pad_on(1); h.wait(0.5); h.shot("bass-eq"); h.pad_off(1); h.wait(0.3);
h.press(Button::KnobFx); h.calm(); to_effect("DRIVE"); preset("BASS GRIT", "drive-presets");
h.record("2-bass", 4);
// 4. keys: five beats against four
track(3); h.press(Button::Sample); h.pad(1); sound("KEYS", "ELECTRIC PIANO", "keys");
h.press(Button::Levels16); h.calm(); h.shot("keys-key"); h.press(Button::Levels16); if (h.app.model().view != "SOUND") h.press(Button::Sample);
h.press(Button::Seq); h.press(Button::Plus); h.press(Button::Plus); h.press(Button::Minus); h.press(Button::SeqRecord); h.calm();
write({{1, {12}, 3, 74, 0, nullptr}, {4, {10}, 3, 62, 0, nullptr}, {7, {9}, 4, 68, 0, nullptr}, {14, {7}, 4, 56, 0, nullptr}}, 32);
h.press(Button::SeqRecord); h.calm(); h.shot("keys-steps");
h.press(Button::B3); h.press(Button::B2); h.dial(1, 0, "20"); h.calm(); h.shot("keys-twenty"); h.press(Button::B3); h.press(Button::Minus); h.calm();
h.dial(0, 0, "TIMBRE"); for (auto [p, v] : {std::pair{1, "1.4"}, {4, "0.6"}, {7, "1.9"}, {14, "0.5"}}) { h.pad(p); h.dial(0, 1, v); } h.calm(); h.shot("keys-drawn"); h.press(Button::B3);
h.press(Button::Sample); h.calm(); to_page("EQ"); h.dial(1, 0, "250"); h.calm(); h.pad_on(9); h.wait(0.4); h.shot("keys-eq"); h.pad_off(9); h.wait(0.3);
h.press(Button::KnobFx); h.calm(); to_effect("ECHO"); preset("DOTTED PING", "echo-presets");
h.press(Button::Seq); h.calm(); if (h.app.model().view != "STEP") h.press(Button::Seq); h.pad_on(14); h.wait(0.4); h.dial(1, 1, "75"); h.shot("echo-one-step"); h.pad_off(14); h.wait(0.3);
h.record("3-keys", 4);
// 5. strings, leaned on
track(4); h.press(Button::Sample); h.pad(1); sound("PADS", "SOFT STRINGS", "strings");
h.press(Button::Seq); for (int k = 0; k < 6; ++k) h.press(Button::Plus); for (int k = 0; k < 3; ++k) h.press(Button::Minus); h.press(Button::SeqRecord); h.calm();
write({{1, {10, 12, 16}, 12, 70, 1, "chord-held"}, {17, {10, 12, 15}, 12, 66, 1, nullptr}, {33, {11, 13, 15}, 12, 70, 1, nullptr}, {49, {9, 12, 14}, 10, 66, 1, nullptr}}, 64);
h.press(Button::SeqRecord); h.calm(); h.clicks(-10); h.press(Button::B3); h.press(Button::B1); h.calm(); h.shot("strings-pressure"); h.press(Button::B3); h.press(Button::B3);
h.press(Button::Sample); h.calm(); to_page("EQ"); h.dial(1, 0, "350"); h.dial(1, 1, "800"); h.dial(0, 1, "-5"); h.calm(); for (int p : {10, 12, 16}) h.pad_on(p); h.wait(1.0); h.shot("strings-eq"); for (int p : {10, 12, 16}) h.pad_off(p); h.wait(0.2);
h.press(Button::KnobFx); h.calm(); to_effect("ECHO"); preset("HALL");
h.record("4-strings", 4);
// 6. the mix: bass in front
h.press(Button::Mute); h.calm(); h.now("mix"); track(1); h.dial(0, 0, "-3"); track(2); h.dial(0, 0, "2"); track(3); h.dial(0, 0, "3"); h.dial(0, 1, "-30"); track(4); h.dial(0, 0, "-4"); h.dial(0, 1, "20"); track(2);
h.press(Button::Play); h.wait(3); h.shot("mix"); h.press(Button::Stop);
h.press(Button::B2); h.press(Button::B3); h.calm(); h.choose("WARM", false); h.wait(0.2); h.shot("main-presets"); h.press(Button::EncoderPush); h.calm();
h.dial(0, 0, "1"); h.dial(0, 1, "10"); h.dial(0, 2, "12"); h.press(Button::B2); h.press(Button::Play); h.wait(3.3); h.shot("main-eq"); h.press(Button::B2); h.dial(0, 0, "8"); h.wait(2.6); h.shot("main-ott"); h.press(Button::Stop);
h.record("5-mixed", 4);
// 7. scenes: copy the full one and take things away
auto scenes = [&] { for (int k = 0; k < 3 && h.app.model().view != "SCENES"; ++k) h.press(Button::Seq); h.calm(); };
auto mute = [&](std::vector<int> ts) { h.press(Button::Mute); for (int k = 0; k < 4 && h.app.model().view != "MIX"; ++k) h.press(Button::B1); h.calm(); for (int t : ts) { track(t); h.press(Button::B3); h.calm(); } };
scenes(); h.pad(2); h.calm(); mute({4}); h.shot("verse"); track(2); h.dial(0, 0, "0"); track(1); h.dial(0, 0, "-5");
scenes(); h.pad(3); h.calm(); mute({1, 2}); h.shot("intro");
scenes(); h.pad(1); h.calm(); h.pad(4); h.calm(); h.shot("scene-4"); mute({1, 4});
track(2); h.press(Button::Seq); h.calm(); if (h.app.model().view == "SCENES") h.press(Button::Seq);
for (int k = 0; k < 3; ++k) h.press(Button::Minus);
for (auto ps : {std::vector<int>{10, 15}, {10, 11}, {10, 15}, {10, 11}}) { for (int p : ps) h.pad(p); h.press(Button::Plus); } h.calm(); h.shot("bass-less");
track(3); h.press(Button::KnobFx); h.calm(); to_effect("GRAINS"); preset("SHIMMER DUST", "grain-presets"); h.shot("grains");
h.record("6-break", 4);
// 8. scene 5: press the drums to tape, GEN over them, an arp on the keys
scenes(); h.pad(1); h.calm(); h.pad(5); h.calm(); h.press(Button::Sample);
track(1); h.press(Button::Play); h.wait(13); h.press(Button::Loop); h.press(Button::Loop); h.calm(); h.shot("pressed"); h.press(Button::Stop);
h.press(Button::Sample); h.press(Button::B3); h.wait(0.3); sound("KITS", "HAND DRUMS"); for (int k = 0; k < 8 && h.app.model().rows[1][1].label != "LEVEL"; ++k) h.press(Button::B1); h.pad(1); h.dial(1, 1, "-14"); h.calm(); h.shot("hand-kick-down"); h.press(Button::B2); h.press(Button::B2); h.dial(1, 0, "-5"); h.calm(); h.press(Button::B1); h.press(Button::B1);
h.press(Button::Seq); h.with(Button::Shift, Button::B3); h.shot("gen-off");
h.turn(2, h.knob[2] < 90 ? h.knob[2] + 12 : h.knob[2] - 12); h.calm(); h.dial(1, 0, "LATIN"); h.dial(0, 2, "2"); h.calm(); h.shot("gen-beat");
h.record("7-gen", 4);
h.with(Button::Shift, Button::B3); h.calm(); h.shot("gen-printed");
track(3); h.press(Button::Sample); h.press(Button::NoteRepeat); h.calm(); h.dial(0, 2, "2"); h.press(Button::B1); h.press(Button::B1); h.dial(1, 0, "ON");
h.press(Button::Play); h.wait(0.6); for (int p : {9, 12, 14}) h.pad_on(p, 60); h.wait(0.5); for (int p : {9, 12, 14}) h.pad_off(p); h.wait(2.0); h.shot("arp"); h.wait(22);
h.press(Button::Loop); h.press(Button::Loop); h.calm(); h.shot("arp-pressed"); h.press(Button::NoteRepeat); if (h.app.model().view == "ARP") h.press(Button::NoteRepeat); h.calm(); h.press(Button::Stop);
h.press(Button::KnobFx); h.calm(); to_effect("GRAINS"); preset("REVERSE PIECES"); h.shot("keys-grains"); h.press(Button::Mute); for (int k = 0; k < 4 && h.app.model().view != "MIX"; ++k) h.press(Button::B1); h.dial(0, 0, "6"); h.calm();
h.record("8-peak", 4);
// 9. the song
scenes(); h.press(Button::B1); auto bars = [&](const char* n) { for (int k = 0; k < 4 && h.app.model().rows[0][0].value != n; ++k) h.dial(0, 0, n); };
bars("4"); h.pad(3); bars("8"); h.pad(2); h.pad(1); bars("4"); h.pad(4); bars("8"); h.pad(5); bars("4"); h.pad(3); h.calm(); h.shot("song"); h.press(Button::B1); h.calm();
h.record("9-whole-song", 36.6);
h.with(Button::Shift, Button::EncoderPush); h.choose("PROJECT"); h.calm(); h.press(Button::EncoderPush); h.shot("saved");
