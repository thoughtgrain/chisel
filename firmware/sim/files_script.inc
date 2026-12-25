// synths and effects from text files: PHASE BEND, DUCK ECHO, and LAYERS with three samples in it
auto hold = [&](std::vector<int> pads, double secs, int vel = 95, double after = 0.05) { for (int p : pads) h.pad_on(p, vel); h.wait(secs); for (int p : pads) h.pad_off(p); h.wait(after); };
auto load = [&](const char* name) { h.with(Button::Shift, Button::B3); h.calm(); h.choose(name, false); h.wait(0.3); h.press(Button::EncoderPush); h.calm(); };
h.with(Button::Erase, Button::Seq); h.calm();
// PHASE BEND
track(2); h.press(Button::Sample); h.pad(1); h.calm(); h.choose("PHASE BEND", false); h.wait(0.3); h.shot("phase-list"); h.press(Button::EncoderPush); h.calm();
hold({1}, 0.3); h.pad_on(1); h.wait(0.5); h.pad_off(1); h.wait(0.5);
h.dial(0, 1, "100"); h.calm();
h.take("1-phase-waves", [&] { for (const char* w : {"SAW", "SQUARE", "PULSE", "RESO"}) { h.dial(0, 0, w); hold({1}, 2.2, 110, 0.5); } });
h.dial(0, 1, "75"); h.calm();
for (const auto& [w, name] : {std::pair{"SAW", "phase-saw"}, {"SQUARE", "phase-square"}, {"PULSE", "phase-pulse"}, {"RESO", "phase-reso"}}) { h.dial(0, 0, w); h.calm(); h.shot(name); }
h.dial(0, 0, "SAW"); h.pad_on(1); h.wait(0.45); h.shot("phase-settling"); h.pad_off(1); h.wait(0.6);
h.with(Button::Shift, Button::B3); h.calm(); h.choose("CZ BASS", false); h.wait(0.3); h.shot("phase-presets"); h.press(Button::EncoderPush); h.calm();
h.take("2-phase-presets", [&] {
  for (int k = 0; k < 2; ++k) { hold({1}, 0.5); hold({1}, 0.16); hold({8}, 0.3); hold({6}, 0.45, 90, 0.1); } h.wait(0.3);
  load("CZ PIANO"); hold({1, 8, 13}, 0.7); hold({4, 9, 13}, 0.7); hold({6, 11, 15}, 1.2, 100, 0.4);
  load("SOFT BRASS"); hold({6, 10, 13}, 0.8, 110); hold({4, 8, 13}, 1.4, 115, 0.4);
  load("WARM STRINGS"); hold({1, 8, 12, 16}, 3.4, 90, 1.4);
  load("HARP"); for (int p : {1, 5, 8, 12, 13, 12, 8, 5}) hold({p}, 0.12, 90, 0.08); h.wait(1.2);
});
// DUCK ECHO, on the piano
load("CZ PIANO"); h.press(Button::KnobFx); h.calm();
for (int k = 0; k < 12 && h.app.model().vis != screen::Model::Vis::List; ++k) { h.clicks(1); if (h.app.overlay().find("ADD") != std::string::npos) h.press(Button::EncoderPush); }
h.calm(); h.choose("DUCK ECHO", false); h.wait(0.3); h.shot("duck-list"); h.press(Button::EncoderPush); h.calm(); h.shot("duck-sound");
auto phrase = [&] { for (int k = 0; k < 2; ++k) { for (int p : {13, 12, 8, 5, 8}) hold({p}, 0.2, 100, 0.05); h.wait(2.6); } };
h.dial(0, 2, "0"); h.dial(1, 2, "60"); h.calm(); h.take("3-duck-off", phrase);
h.dial(0, 2, "90"); h.calm(); h.take("4-duck-on", phrase); hold({8}, 0.2); h.wait(0.5); for (int p : {13, 12, 8}) hold({p}, 0.2, 100, 0.05); h.wait(1.0); h.shot("duck-picture");
// LAYERS: three samples
track(3); h.press(Button::Sample); h.pad(1); h.calm(); h.choose("LAYERS"); h.calm();
h.press(Button::SampleSelect); h.calm(); h.choose("THUMB.wav", false); h.wait(0.3); h.shot("layers-pick"); h.press(Button::EncoderPush); h.wait(0.3); h.shot("layers-next"); h.calm();
h.press(Button::SampleSelect); h.calm(); h.choose("BOWED.wav"); h.calm(); h.press(Button::SampleSelect); h.calm(); h.choose("ROOM TONE.wav"); h.calm(); h.shot("layers-sound");
h.take("5-layers", [&] { for (int p : {1, 5, 8, 12}) hold({p}, 0.9, 100, 0.1); for (int p : {1, 8, 13}) h.pad_on(p, 95); h.wait(0.8); for (int k = 0; k < 20; ++k) { for (int p : {1, 8, 13}) h.feed({0xA9, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(k * 6)}); h.wait(0.06); } h.wait(1.0); for (int p : {1, 8, 13}) h.pad_off(p); h.wait(1.2); });
// the two the tutorials make
track(4); h.press(Button::Sample); h.pad(1); h.calm(); h.choose("FIRST SYNTH"); h.calm(); h.pad_on(5); h.wait(0.4); h.shot("first-syn"); h.pad_off(5); h.wait(0.3);
h.press(Button::KnobFx); h.calm(); for (int k = 0; k < 12 && h.app.model().vis != screen::Model::Vis::List; ++k) { h.clicks(1); if (h.app.overlay().find("ADD") != std::string::npos) h.press(Button::EncoderPush); }
h.calm(); h.choose("FIRST FX"); h.calm(); h.pad_on(5); h.wait(0.6); h.shot("first-efx"); h.pad_off(5); h.wait(0.3);
