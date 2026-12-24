// 1. a clean start
h.with(Button::Erase, Button::Seq); h.shot("clean");
h.calm();
h.down(Button::TapTempo); h.clicks(static_cast<int>(std::lround(96 - h.e.bpm()))); h.up(Button::TapTempo); h.calm();
// 2. drums
h.press(Button::B3); h.wait(0.3); h.shot("sounds"); h.choose("KITS"); h.calm(); h.choose("HIP HOP KIT", false); h.wait(0.2); h.shot("kits"); h.press(Button::EncoderPush); h.calm();
h.pad(1); h.shot("strike");
h.press(Button::Seq); h.calm();
for (int p : {1, 8, 11}) h.pad(p);
h.shot("kick");
auto drum = [&](int d) { h.down(Button::Sample); h.wait(0.08); h.pad(d); h.up(Button::Sample); h.wait(0.3); h.now("SAMPLE held, a drum"); };
drum(2); for (int p : {5, 13}) h.pad(p);
drum(5); for (int p : {1, 3, 5, 7, 9, 11, 13, 15}) h.pad(p);
h.calm(); h.shot("hats");
h.press(Button::B3); h.press(Button::B3); h.shot("values-first");
for (int p : {3, 7, 11, 15}) { h.pad(p); h.dial(0, 1, "38"); }
h.calm(); h.shot("hat-velocity");
h.press(Button::B3);
drum(1);
h.pad_on(11); h.wait(0.4); h.dial(0, 2, "-5"); h.shot("one-kick"); h.pad_off(11); h.wait(0.3);
// its EQ, a drum at a time
auto to_page = [&](const char* view) { for (int k = 0; k < 8 && h.app.model().view != view; ++k) h.press(Button::B2); if (h.app.model().view != view) std::printf("  !! NO %s PAGE\n", view); };
h.press(Button::Sample); h.pad(1); to_page("EQ"); h.dial(0, 0, "3"); h.dial(0, 1, "-5"); h.dial(1, 1, "350"); h.calm(); h.pad(1); h.wait(0.05); h.shot("kick-eq");
h.pad(5); h.dial(1, 0, "400"); h.calm(); h.pad_on(5); h.wait(0.03); h.shot("hat-eq"); h.pad_off(5); h.wait(0.2);
h.record("1-drums", 4);
// onto the tape, and hand drums over the top
h.press(Button::Play); h.wait(4.2); h.press(Button::Loop); h.press(Button::Loop); h.calm(); h.shot("pressed"); h.press(Button::Stop);
h.press(Button::Sample); h.press(Button::B3); h.choose("KITS"); h.calm(); h.choose("HAND DRUMS"); h.calm(); h.pad(3); h.press(Button::Seq);
for (int p : {4, 7, 12, 15}) h.pad(p);
drum(8); for (int p : {3, 10, 14}) h.pad(p);
h.calm(); h.shot("layer");
h.press(Button::Play); h.wait(4.2); h.press(Button::Loop); h.press(Button::Loop); h.calm(); h.shot("tape"); h.press(Button::Stop);
h.record("2-tape", 4); h.press(Button::Sample);
// 3. bass
h.press(Button::PadBank); h.press(Button::Sample); h.now("track 2"); h.shot("track-2");
h.pad(1); h.choose("BASSES"); h.calm(); h.choose("SYNTH BASS", false); h.wait(0.2); h.shot("basses"); h.press(Button::EncoderPush); h.calm();
h.press(Button::Levels16); h.dial(0, 0, "F"); h.dial(0, 1, "LYDIAN"); h.calm(); h.shot("lydian");
h.with(Button::Shift, Button::B3); h.shot("all-tracks"); h.calm();
h.press(Button::Seq); h.press(Button::SeqRecord); h.calm(); h.shot("bass-write");
int lasts = 1;
auto note = [&](int p, int len) { h.pad_on(p); h.wait(0.2); if (len != lasts) { h.clicks(len - lasts); lasts = len; } h.wait(0.1); h.pad_off(p); h.wait(0.25); };
note(1, 3); note(1, 2); h.clicks(2); note(5, 1); note(4, 2); note(1, 2); h.clicks(2); note(7, 2);
h.calm(); h.shot("bass-written");
h.press(Button::SeqRecord); h.calm();
h.press(Button::Sample); h.calm(); h.shot("bass-sound");
h.with(Button::Shift, Button::B2); h.calm(); h.turn(1, 64); h.turn(1, 84); h.calm(); h.shot("map");
h.press(Button::B3); h.dial(0, 1, "1/2"); h.calm(); h.shot("set-up");
h.press(Button::Sample); h.calm(); h.shot("bass-marked");
h.press(Button::KnobFx); h.calm(); h.clicks(2); h.wait(0.3); h.shot("chain"); h.with(Button::Shift, Button::B3); h.calm(); h.choose("BASS GRIT", false); h.wait(0.3); h.shot("drive-presets"); h.press(Button::EncoderPush); h.calm(); h.shot("drive-on");
h.record("3-bass", 4);
// 4. lead
h.press(Button::Sample); h.press(Button::PadBank); h.pad(1); h.choose("LEADS"); h.calm(); h.choose("SQUARE LEAD"); h.calm(); h.pad(8); h.shot("lead"); h.dial(1, 1, "1");
h.press(Button::Levels16); h.now("in key?"); h.calm(); h.shot("lead-key"); h.press(Button::B2); h.press(Button::Levels16);
lasts = 1;
h.press(Button::Seq); h.press(Button::Plus); h.press(Button::Plus); h.press(Button::Minus); h.press(Button::SeqRecord);
h.clicks(2); note(8, 1); note(7, 1); h.clicks(2); note(5, 2); h.clicks(3); note(4, 1); note(5, 1); h.clicks(1); h.now("bar 2"); h.clicks(2); note(9, 2); note(8, 1); h.clicks(3); note(7, 3);
h.calm(); h.shot("lead-steps");
h.press(Button::SeqRecord); h.press(Button::Minus); h.calm();
h.dial(0, 1, "40"); h.press(Button::B3); h.press(Button::B3); h.shot("lead-values");
for (auto [p, v] : {std::pair{3, "20"}, {4, "60"}, {7, "85"}, {12, "5"}}) { h.pad(p); h.dial(0, 1, v); }
h.calm(); h.shot("lead-drawn"); h.press(Button::B3);
h.press(Button::KnobFx); h.clicks(3); h.with(Button::Shift, Button::B3); h.calm(); h.choose("DOTTED PING"); h.calm(); h.shot("lead-echo");
h.press(Button::Seq); h.calm(); h.pad_on(12); h.wait(0.4); h.dial(1, 1, "80"); h.shot("echo-one-step"); h.pad_off(12); h.wait(0.3);
h.record("4-lead", 4);
// 5. pads
h.press(Button::Sample); h.press(Button::PadBank); h.pad(1); h.choose("PADS"); h.calm(); h.choose("STRING SECTION"); h.calm();
h.press(Button::Seq); for (int k = 0; k < 2; ++k) h.press(Button::Plus); h.press(Button::Minus); h.press(Button::SeqRecord);
lasts = 1;
auto chord = [&](std::vector<int> ps, int len) { for (int p : ps) h.pad_on(p); h.wait(0.3); if (len != lasts) { h.clicks(len - lasts); lasts = len; }
  for (int k = 0; k <= 12; ++k) { h.feed({0xA9, surface::kPadNotes[static_cast<size_t>(ps[0] - 1)], static_cast<uint8_t>(k * 7)}); h.wait(0.05); } if (ps[0] == 1) h.shot("chord-held"); for (int p : ps) h.pad_off(p); h.wait(0.3); };
chord({1, 3, 5, 7}, 8); chord({2, 4, 6, 8}, 8); chord({3, 5, 7, 9}, 8); chord({2, 5, 6, 9}, 8);
h.calm(); h.shot("pads-steps"); h.press(Button::SeqRecord); h.calm();
h.press(Button::B3); h.press(Button::B1); h.calm(); h.shot("pads-pressure"); h.press(Button::B3); h.press(Button::B3);
h.press(Button::Sample); h.calm(); to_page("EQ"); h.dial(1, 0, "250"); h.calm(); h.pad_on(1); h.pad_on(3); h.pad_on(5); h.wait(1.0); h.shot("pads-eq"); h.pad_off(1); h.pad_off(3); h.pad_off(5); h.wait(0.2);
h.press(Button::KnobFx); h.clicks(3); h.with(Button::Shift, Button::B3); h.calm(); h.choose("HALL"); h.calm(); h.shot("pads-reverb");
h.record("5-pads", 4);
// 6. mix, scenes, save
h.press(Button::Mute); h.calm(); h.dial(0, 0, "-5");
auto track = [&](int t) { h.down(Button::PadBank); h.wait(0.1); h.pad(t); h.up(Button::PadBank); h.wait(0.3); };
track(3); h.dial(0, 0, "+5"); h.dial(0, 1, "25"); track(2); h.dial(0, 0, "1"); track(1); h.dial(0, 0, "-5"); track(2);
h.press(Button::Play); h.wait(3); h.shot("mix"); h.press(Button::Stop);
// the whole mix
h.press(Button::B3); h.press(Button::B2); h.calm(); h.choose("PUNCH", false); h.wait(0.2); h.shot("main-presets"); h.press(Button::EncoderPush); h.calm();
h.press(Button::B1); h.dial(1, 1, "2.5"); h.calm(); h.press(Button::Play); h.wait(3.3); h.shot("main-eq"); h.press(Button::B1); h.dial(0, 0, "20"); h.wait(2.6); h.shot("main-ott"); h.press(Button::Stop); h.press(Button::B3);
h.record("6-mixed", 4);
// 7. scene 2: a breakdown, with GEN's drums and a cloud of the pads
h.press(Button::Seq); h.press(Button::Seq); h.calm(); h.shot("scenes"); h.pad(2); h.calm(); h.shot("scene-2");
h.press(Button::SampleRecord); track(1); h.with(Button::Erase, Button::B2); h.shot("tape-wiped"); h.calm();
h.press(Button::Sample); h.press(Button::B3); h.choose("KITS"); h.calm(); h.choose("DUSTY BREAK"); h.calm();
h.press(Button::Seq); h.with(Button::Shift, Button::B3); h.shot("gen-off");
h.turn(2, h.knob[2] < 90 ? h.knob[2] + 12 : h.knob[2] - 12); h.calm(); h.dial(1, 0, "BREAK"); h.calm(); h.shot("gen-beat"); h.record("7-gen", 4);
h.with(Button::Shift, Button::B3); h.calm(); h.shot("gen-printed");
track(4); h.press(Button::KnobFx); h.calm();
for (int k = 0; k < 8 && h.app.model().device.find("GRAINS") == std::string::npos; ++k) h.clicks(h.app.pos() > 1 ? -1 : 1);
h.with(Button::Shift, Button::B3); h.calm(); h.choose("SHIMMER DUST", false); h.wait(0.3); h.shot("grain-presets"); h.press(Button::EncoderPush); h.calm(); h.shot("grains");
h.record("8-grains", 4);
// 8. scene 3: the first one again, with an arp pressed over the lead
h.press(Button::Seq); h.press(Button::Seq); h.calm(); h.pad(1); h.calm(); h.pad(3); h.calm();
h.press(Button::Sample); track(3); h.press(Button::NoteRepeat); h.calm(); h.dial(0, 2, "2"); h.dial(1, 0, "ON");
h.press(Button::Play); h.wait(0.6); for (int p : {1, 3, 5}) h.pad_on(p, 70); h.wait(0.5); for (int p : {1, 3, 5}) h.pad_off(p); h.wait(2.0); h.shot("arp"); h.wait(9);
h.press(Button::Loop); h.press(Button::Loop); h.calm(); h.shot("arp-pressed"); h.press(Button::NoteRepeat); if (h.app.model().view == "ARP") h.press(Button::NoteRepeat); h.calm(); h.press(Button::Stop);
h.press(Button::KnobFx); h.calm();
for (int k = 0; k < 8 && h.app.model().device.find("GRAINS") == std::string::npos; ++k) h.clicks(h.app.pos() > 1 ? -1 : 1);
h.with(Button::Shift, Button::B3); h.calm(); h.choose("REVERSE PIECES"); h.calm(); h.shot("lead-grains");
h.record("9-lift", 4);
// 9. the song
h.press(Button::Seq); h.press(Button::Seq); h.press(Button::B1); h.dial(0, 0, "4"); h.pad(1); h.pad(2); h.pad(3); h.dial(0, 0, "2"); h.pad(2); h.calm(); h.shot("song"); h.press(Button::B1); h.calm();
h.record("10-whole-song", 14.4);
h.with(Button::Shift, Button::EncoderPush); h.choose("PROJECT"); h.calm(); h.press(Button::EncoderPush); h.shot("saved");
