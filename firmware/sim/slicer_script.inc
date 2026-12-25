// the three that cut samples up: SLICER, SHUFFLE and MOSAIC, over the same break
{ std::string err; auto t = files::load_wav("projects/WHOLE-TRACK/tape1.wav", &err); files::save_wav((out / "sd/MAGPIE/samples/BREAK.wav").string(), t->l, t->r, &err); }
h.with(Button::Erase, Button::Seq); h.calm();
track(2); h.press(Button::Sample); h.pad(1); h.calm(); h.choose("SLICER"); h.calm(); h.wait(0.3); h.shot("new"); { auto g = h.e.lock(); h.e.track(0).mix.mute = true; }
h.pad_on(3); h.wait(0.05); h.shot("piece"); h.pad_off(3); h.calm();
h.press(Button::SampleSelect); h.calm(); h.choose("BREAK.wav"); h.calm(); h.wait(0.3); h.shot("break");
h.dial(0, 0, "16"); h.pad_on(6); h.wait(0.05); h.shot("equal"); h.pad_off(6); h.dial(0, 0, "HITS"); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("SLICES TO STEPS"); h.shot("written"); h.calm(); h.press(Button::Seq); h.calm(); h.shot("steps");
h.record("1-slicer", 4);
{ auto g = h.e.lock(); h.e.track(0).mix.mute = h.e.track(1).mix.mute = true; }
auto with_break = [&] { h.press(Button::SampleSelect); h.calm(); h.choose("BREAK.wav"); h.calm(); h.wait(0.3); };
track(3); h.press(Button::Sample); h.pad(1); h.calm(); h.choose("SHUFFLE"); h.calm(); with_break(); h.press(Button::Play); h.wait(2.2); h.shot("shuffle"); h.pad_on(4); h.wait(0.3); h.shot("held"); h.pad_off(4); h.press(Button::Stop); h.calm();
h.record("2-shuffle", 4);
{ auto g = h.e.lock(); h.e.track(2).mix.mute = true; }
track(4); h.press(Button::Sample); h.pad(1); h.calm(); h.choose("MOSAIC"); h.calm(); with_break(); h.shot("mosaic");
h.take("3-mosaic", [&] { for (int p : {1, 5, 9, 13, 16}) { h.pad_on(p); h.wait(1.2); if (p == 9) h.shot("texture"); h.pad_off(p); h.wait(0.3); } });
h.press(Button::B3); h.calm(); h.choose("CRUMBS"); h.calm(); preset("HALF SPEED");
h.take("4-a", [&] { for (int p : {1, 2, 3}) { h.pad_on(p); h.wait(0.9); h.pad_off(p); h.wait(0.15); } h.wait(0.6); }); preset("FROZEN");
h.take("4-b", [&] { h.pad_on(2); h.wait(1.0); h.shot("crumbs"); h.wait(1.0); h.pad_off(2); h.wait(1.4); }); preset("THE WHOLE STREET");
h.take("4-c", [&] { h.pad_on(3); h.wait(2.6); h.pad_off(3); h.wait(1.6); });
{ std::vector<float> l, r; std::string err; for (const char* n : {"4-a.wav", "4-b.wav", "4-c.wav"}) { auto w = files::load_wav((out / n).string(), &err); l.insert(l.end(), w->l.begin(), w->l.end()); r.insert(r.end(), w->r.begin(), w->r.end()); } files::save_wav((out / "4-crumbs.wav").string(), l, r, &err); }
// the song as files, without hearing it
{ std::string err; std::filesystem::create_directories(out / "sd/MAGPIE/projects"); std::filesystem::copy("projects/WHOLE-TRACK", out / "sd/MAGPIE/projects/WHOLE-TRACK", std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing); auto g = h.e.lock(); if (!files::load_project(h.e, "WHOLE-TRACK", &err)) std::printf("  !! %s\n", err.c_str()); }
h.press(Button::Sample); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("EXPORT THE SONG"); h.calm(); h.shot("export"); h.press(Button::EncoderPush);
for (int k = 0; k < 4000 && h.app.model().progress < 0.35f; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); h.wait(0.05); } h.shot("exporting");
for (int k = 0; k < 6000 && h.app.model().progress > 0; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); h.wait(0.05); } h.shot("exported");
