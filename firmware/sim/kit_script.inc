// samples in STRIKE, a tape cut into a kit, a sound turned into a file, stems, and what POWER and a lost battery look like
{ std::string err; auto t = files::load_wav("projects/WHOLE-TRACK/tape1.wav", &err); files::save_wav((out / "sd/MAGPIE/samples/BREAK.wav").string(), t->l, t->r, &err);
  const auto cut = engine::cut_loop(*t); files::save_wav((out / "sd/MAGPIE/samples/OLD SNARE.wav").string(), cut.drums[1]->l, cut.drums[1]->r, &err); }
auto menu = [&](const char* what) { h.with(Button::Shift, Button::EncoderPush); h.choose(what); };
h.with(Button::Erase, Button::Seq); h.calm();
// one drum
h.press(Button::Sample); h.pad(2); h.calm(); h.press(Button::SampleSelect); h.calm(); h.choose("OLD SNARE.wav", false); h.pad(2); h.calm(); h.shot("pick"); h.press(Button::EncoderPush); h.calm();
while (h.app.model().rows[0][0].label != "VOICE") h.press(Button::B2);
h.pad_on(2); h.wait(0.12); h.shot("drum"); h.pad_off(2); h.calm();
// a loop from the card, onto the tape, and cut
track(2); h.press(Button::SampleSelect); h.calm(); while (h.app.model().b[1] != "TO: TAPE") h.press(Button::B2); h.choose("BREAK.wav"); h.calm();
{ auto g = h.e.lock(); h.e.track(0).mix.mute = true; for (auto&& b : h.e.track(1).bypass) b = true; h.e.track(1).bypass[0] = false; }
h.press(Button::Loop); h.calm();
h.down(Button::Shift); h.wait(0.2); h.shot("tape"); h.up(Button::Shift);
h.record("1-loop", 2);
h.with(Button::Shift, Button::B3); h.shot("cut"); h.calm();
h.press(Button::Seq); h.calm(); h.shot("steps");
h.record("2-kit", 2);
h.press(Button::Sample); h.pad(1); while (h.app.model().rows[0][0].label != "VOICE") h.press(Button::B2);
h.pad(1); h.dial(0, 2, "-5"); h.pad(2); h.dial(0, 2, "3"); h.calm();
h.take("3-played", [&] { { auto g = h.e.lock(); h.e.track(1).tape = {}; } h.press(Button::Play); h.wait(3); h.pad_on(2, 90); for (int k = 0; k < 24; ++k) { h.feed({0xA9, surface::kPadNotes[1], static_cast<uint8_t>(30 + k * 4)}); h.wait(0.05); } h.pad_off(2); h.wait(2); h.press(Button::Stop); h.wait(1); });
{ std::string err; auto a = files::load_wav((out / "1-loop.wav").string(), &err), b = files::load_wav((out / "3-played.wav").string(), &err);  // one after the other, to compare
  auto l = a->l, r = a->r; l.insert(l.end(), b->l.begin(), b->l.end()); r.insert(r.end(), b->r.begin(), b->r.end()); files::save_wav((out / "3-played.wav").string(), l, r, &err); }
// a synth and its effects, into a file
track(3); h.press(Button::Sample); h.pad(1); h.calm(); h.choose("LATTICE"); h.calm();
menu("SOUND TO FILE"); for (int k = 0; k < 4000 && h.app.overlay().find("NOTE 4") == std::string::npos; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); h.wait(0.02); } h.shot("recording");
for (int k = 0; k < 9000 && h.app.overlay().find("SAVED AS") == std::string::npos; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); h.wait(0.02); } h.shot("recorded"); h.calm(); h.calm();
track(4); h.press(Button::Sample); h.pad(1); h.calm(); h.choose("LATTICE-1", false); h.shot("listed"); h.press(Button::EncoderPush); h.calm(); h.pad_on(1); h.wait(0.4); h.shot("file"); h.pad_off(1); h.calm();
// stems, POWER, and a lost battery
menu("STEMS"); h.wait(0.2); h.shot("stems"); h.calm(); h.with(Button::Shift, Button::SeqRecord); h.wait(0.2); h.shot("armed"); h.with(Button::Shift, Button::SeqRecord); h.calm();
h.app.power_pressed(); h.wait(0.1); h.shot("power"); h.press(Button::B1); h.calm();
{ std::string err; files::save_project(h.e, "AUTOSAVE", &err);
  surface::LoopbackPort port; engine::Engine e2; App app2(e2, port); app2.autosave(true); app2.start(); app2.tick(10);
  display::Canvas c; screen::render(c, app2.model()); c.save_png((out / "kit-20-recover.png").string()); std::printf("  [kit-20-recover.png]\n"); }
