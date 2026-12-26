// the second song: a break cut up over a techno kick, E Phrygian at 138
auto engine_is = [&](const char* name, const char* shot = nullptr) { if (h.app.model().view != "SOUND") h.press(Button::Sample); h.calm(); if (h.app.model().vis != screen::Model::Vis::List) h.press(Button::B3); h.wait(0.3); h.choose(name, false); h.wait(0.2); if (shot) h.shot(shot); h.press(Button::EncoderPush); h.wait(0.3); };
auto steps_view = [&] { for (int k = 0; k < 3 && h.app.model().view.find("STEP") == std::string::npos; ++k) h.press(Button::Seq); h.calm(); };
auto scenes = [&] { for (int k = 0; k < 3 && h.app.model().view != "SCENES"; ++k) h.press(Button::Seq); h.calm(); };
auto mix_view = [&] { h.press(Button::Mute); for (int k = 0; k < 4 && h.app.model().view != "MIX"; ++k) h.press(Button::B1); h.calm(); };
auto mute = [&](std::vector<int> ts) { mix_view(); for (int t : ts) { track(t); h.press(Button::B3); h.calm(); } };
auto level = [&](int t, const char* db) { track(t); h.dial(0, 0, db); };
auto recording = [&](int steps, std::vector<Hit> hits, bool grown = false) { steps_view(); const int up = grown ? 0 : steps == 64 ? 6 : steps == 32 ? 2 : 0, back = steps / 16 - 1; for (int k = 0; k < up; ++k) h.press(Button::Plus); for (int k = 0; k < back; ++k) h.press(Button::Minus); h.press(Button::SeqRecord); h.calm(); write(hits, steps); h.press(Button::SeqRecord); h.calm(); };
// 1. clean, and fast
h.with(Button::Erase, Button::Seq); h.calm();
h.down(Button::TapTempo); h.clicks(static_cast<int>(std::lround(138 - h.e.bpm()))); h.up(Button::TapTempo); h.calm(); h.shot("clean");
// 2. a break of my own
h.press(Button::B3); h.wait(0.3); sound("KITS", "ROCK KIT", "kits");
recording(32, {{1, {1, 5}, 1, 118, 0, nullptr}, {3, {1, 5}, 1, 92, 0, nullptr}, {5, {2, 5}, 1, 120, 0, nullptr}, {7, {5}, 1, 80, 0, nullptr}, {8, {2}, 1, 40, 0, nullptr}, {9, {5}, 1, 90, 0, nullptr}, {10, {2}, 1, 46, 0, nullptr}, {11, {1, 5}, 1, 112, 0, nullptr}, {13, {2, 5}, 1, 118, 0, nullptr}, {15, {6}, 1, 84, 0, nullptr}, {16, {2}, 1, 38, 0, nullptr},
  {17, {1, 5}, 1, 116, 0, nullptr}, {19, {1, 5}, 1, 90, 0, nullptr}, {21, {2, 5}, 1, 120, 0, nullptr}, {23, {5}, 1, 80, 0, nullptr}, {24, {2}, 1, 44, 0, nullptr}, {25, {5}, 1, 88, 0, nullptr}, {26, {2}, 1, 50, 0, nullptr}, {27, {1, 5}, 1, 114, 0, nullptr}, {28, {1}, 1, 86, 0, nullptr}, {29, {6}, 1, 86, 0, nullptr}, {31, {2}, 1, 116, 0, nullptr}, {32, {3}, 1, 96, 0, nullptr}});
h.shot("break-steps");
h.record("1-break", 4);
h.press(Button::Play); h.wait(7.6); h.press(Button::Loop); h.press(Button::Loop); h.press(Button::Loop); h.calm(); h.shot("break-pressed"); h.press(Button::Stop);
// 3. into SHUFFLE
h.press(Button::Sample); engine_is("SHUFFLE", "engines"); h.shot("tape-in-shuffle"); h.calm();
preset("THE LOOP, IN TIME"); h.dial(0, 0, "35"); h.dial(0, 1, "18"); h.dial(0, 2, "8"); h.press(Button::B2); h.dial(0, 2, "1+3"); h.press(Button::B1); h.dial(1, 2, "5"); h.calm();
h.press(Button::KnobFx); h.calm(); to_effect("DRIVE"); preset("GLUE"); h.press(Button::Sample); to_page("EQ"); h.dial(1, 0, "110"); h.dial(0, 2, "-4"); high_cut(9000); h.calm(); h.press(Button::Sample);
h.press(Button::Play); h.wait(3.6); h.shot("shuffle"); h.press(Button::Stop); h.calm();
h.record("2-shuffle", 4);
// 4. the kick
track(2); h.press(Button::Sample); h.pad(1); sound("KITS", "909 CLUB");
recording(64, {{1, {1}, 1, 122, 0, nullptr}, {3, {6}, 1, 88, 0, nullptr}, {5, {1, 7}, 1, 120, 0, nullptr}, {7, {6}, 1, 92, 0, nullptr}, {9, {1}, 1, 122, 0, nullptr}, {11, {6}, 1, 88, 0, nullptr}, {13, {1, 7}, 1, 120, 0, nullptr}, {15, {6}, 1, 94, 0, nullptr}, {17, {1}, 1, 122, 0, nullptr}, {19, {6}, 1, 88, 0, nullptr}, {21, {1, 7}, 1, 120, 0, nullptr}, {23, {6}, 1, 92, 0, nullptr}, {25, {1}, 1, 122, 0, nullptr}, {27, {6}, 1, 88, 0, nullptr}, {29, {1, 7}, 1, 120, 0, nullptr}, {31, {6}, 1, 94, 0, nullptr}, {33, {1}, 1, 122, 0, nullptr}, {35, {6}, 1, 88, 0, nullptr}, {37, {1, 7}, 1, 120, 0, nullptr}, {39, {6}, 1, 92, 0, nullptr}, {41, {1}, 1, 122, 0, nullptr}, {43, {6}, 1, 88, 0, nullptr}, {45, {1, 7}, 1, 120, 0, nullptr}, {47, {6}, 1, 94, 0, nullptr}, {49, {1}, 1, 122, 0, nullptr}, {51, {6}, 1, 88, 0, nullptr}, {53, {1, 7}, 1, 120, 0, nullptr}, {55, {6}, 1, 92, 0, nullptr}, {57, {1}, 1, 122, 0, nullptr}, {59, {6}, 1, 88, 0, nullptr}});
h.shot("four"); h.press(Button::Sample); h.calm(); h.pad(1); h.dial(1, 0, "130"); h.dial(0, 2, "4"); h.calm(); h.shot("kick-short"); to_page("EQ"); h.dial(0, 1, "-4"); h.dial(1, 1, "300"); h.dial(1, 0, "42"); h.calm(); h.shot("kick-eq"); h.press(Button::Sample); h.pad(6); h.dial(1, 0, "160"); h.dial(1, 1, "-9"); h.pad(7); h.dial(1, 1, "-5"); h.calm(); h.pad(1);
h.record("3-kick", 4);
// 5. the bass
track(3); h.press(Button::Sample); h.pad(1); sound("BASSES", "REESE", "basses");
h.press(Button::Levels16); h.dial(0, 0, "E"); h.dial(0, 1, "PHRYG"); h.calm(); h.with(Button::Shift, Button::B3); h.calm(); h.press(Button::B1); h.calm(); h.shot("phrygian");
recording(32, {{1, {8}, 1, 116, 0, nullptr}, {3, {8}, 1, 104, 0, nullptr}, {4, {15}, 1, 92, 0, nullptr}, {7, {8}, 1, 108, 0, nullptr}, {10, {9}, 1, 108, 0, nullptr}, {11, {8}, 2, 106, 0, nullptr},
  {17, {8}, 1, 116, 0, nullptr}, {19, {8}, 1, 104, 0, nullptr}, {20, {15}, 1, 94, 0, nullptr}, {26, {9}, 1, 110, 0, nullptr}, {27, {8}, 2, 108, 0, nullptr}, {30, {7}, 2, 112, 1, "bass-lean"}});
h.shot("bass-steps");
h.press(Button::Sample); h.calm(); h.dial(1, 1, "6"); to_page("EQ"); h.dial(1, 0, "45"); h.dial(0, 1, "3"); h.dial(1, 1, "900"); h.calm();
h.press(Button::KnobFx); h.calm(); to_effect("DRIVE"); preset("BASS GRIT", "bass-grit");
for (int k = 0; k < 12 && h.app.model().vis != screen::Model::Vis::List; ++k) { h.clicks(1); if (h.app.overlay().find("ADD") != std::string::npos) h.press(Button::EncoderPush); } h.calm(); h.choose("GATE"); h.calm(); preset("PUMP", "pump"); h.shot("pump-on");
h.record("4-bass", 4);
// 6. stabs
track(4); h.press(Button::Sample); h.pad(1); sound("LEADS", "BIG SAW", "leads");
recording(64, {{1, {8, 10, 12}, 2, 112, 0, nullptr}, {4, {8, 10, 12}, 2, 104, 0, nullptr}, {7, {8, 10, 12}, 1, 100, 0, nullptr}, {11, {9, 11, 13}, 3, 112, 0, "stab-held"},
  {33, {8, 10, 12}, 2, 112, 0, nullptr}, {36, {8, 10, 12}, 2, 104, 0, nullptr}, {39, {8, 10, 12}, 1, 100, 0, nullptr}, {43, {10, 12, 14}, 3, 114, 0, nullptr}, {59, {11, 13, 15}, 2, 112, 0, nullptr}, {62, {9, 11, 13}, 3, 118, 1, nullptr}});
h.shot("stab-steps"); h.press(Button::Sample); h.calm(); h.dial(1, 1, "1"); to_page("EQ"); h.dial(1, 0, "300"); high_cut(6500); h.calm(); h.press(Button::KnobFx); h.calm(); to_effect("ECHO"); preset("SLAP");
h.record("5-stabs", 4);
// 7. the mix
mix_view(); level(1, "0"); level(2, "-3"); level(3, "2"); level(4, "3"); h.press(Button::Play); h.wait(3); h.shot("mix"); h.press(Button::Stop);
h.press(Button::B2); h.press(Button::B3); h.calm(); h.choose("PUNCH", false); h.wait(0.2); h.shot("main-presets"); h.press(Button::EncoderPush); h.calm(); h.dial(0, 0, "2"); h.dial(0, 1, "12"); h.dial(0, 2, "5"); h.press(Button::B2); h.press(Button::B2); h.turn(0, 0); h.dial(0, 0, "5"); h.press(Button::Play); h.wait(3); h.shot("ott"); h.press(Button::Stop);
h.record("6-drop", 4);
// 8. scenes
scenes(); h.pad(2); h.calm(); mute({4}); h.shot("groove");
scenes(); h.pad(3); h.calm(); mute({2, 3}); track(1); h.press(Button::Sample); h.calm(); preset("JUST A LITTLE"); h.shot("intro"); to_page("EQ"); h.dial(1, 0, "90"); h.dial(0, 2, "-4"); high_cut(9000); h.calm(); h.press(Button::Sample); scenes(); h.pad(7); h.calm(); mute({2}); h.shot("two-drummers");  // the same, with the kick
scenes(); h.pad(1); h.calm(); h.pad(8); h.calm(); mute({1, 4}); h.shot("stripped");  // only kick and bass
// the breakdown: the same break, frozen
scenes(); h.pad(1); h.calm(); h.pad(4); h.calm(); mute({2});
track(1); h.press(Button::Sample); h.calm(); engine_is("CRUMBS"); preset("FROZEN", "frozen-presets"); h.dial(0, 0, "4"); h.dial(0, 1, "200"); h.dial(1, 1, "2"); h.calm();
recording(64, {{1, {3}, 10, 110, 1, "frozen-held"}, {17, {5}, 10, 110, 1, nullptr}, {33, {3}, 10, 110, 1, nullptr}, {49, {9}, 10, 112, 1, nullptr}});
h.press(Button::KnobFx); h.calm(); to_effect("DRIVE"); to_effect("ECHO"); preset("HALL"); h.press(Button::Sample); h.calm(); h.pad_on(3); h.wait(1.4); h.shot("frozen"); h.pad_off(3); h.calm();
track(3); h.with(Button::Erase, Button::Seq); h.calm(); recording(32, {{1, {8}, 15, 112, 1, nullptr}, {17, {9}, 10, 112, 1, nullptr}}, true); h.shot("bass-bare");
track(4); h.press(Button::Sample); h.calm(); engine_is("MOSAIC"); preset("ONE EVERY BEAT"); h.with(Button::Erase, Button::Seq); h.calm();
recording(64, {{33, {8}, 14, 90, 0, nullptr}, {49, {15}, 14, 100, 1, nullptr}}, true);
h.press(Button::Sample); h.calm(); h.pad_on(12); h.wait(0.8); h.shot("mosaic"); h.pad_off(12); h.calm(); to_page("EQ"); h.dial(1, 0, "300"); high_cut(7000); h.calm(); h.press(Button::Sample);
mix_view(); level(1, "-8"); level(3, "-3"); h.calm(); h.record("7-breakdown", 4);
// the build
scenes(); h.pad(1); h.calm(); h.pad(5); h.calm(); mute({3});
track(1); h.press(Button::Sample); h.calm(); preset("DRILL"); h.shot("drill"); to_page("EQ"); h.dial(1, 0, "150"); h.dial(0, 2, "-4"); high_cut(9000); h.calm(); h.press(Button::Sample); 
track(2); h.with(Button::Erase, Button::Seq); h.calm(); recording(64, {{1, {1}, 1, 122, 0, nullptr}, {5, {1}, 1, 122, 0, nullptr}, {9, {1}, 1, 122, 0, nullptr}, {13, {1}, 1, 122, 0, nullptr}, {17, {1}, 1, 122, 0, nullptr}, {21, {1}, 1, 122, 0, nullptr}, {25, {1}, 1, 122, 0, nullptr}, {29, {1}, 1, 122, 0, nullptr}, {33, {1}, 1, 114, 0, nullptr}, {35, {1}, 1, 114, 0, nullptr}, {37, {1}, 1, 114, 0, nullptr}, {39, {1}, 1, 114, 0, nullptr}, {41, {1}, 1, 114, 0, nullptr}, {43, {1}, 1, 114, 0, nullptr}, {45, {1}, 1, 114, 0, nullptr}, {47, {1}, 1, 114, 0, nullptr}, {49, {1}, 1, 100, 0, nullptr}, {50, {1}, 1, 101, 0, nullptr}, {51, {1}, 1, 102, 0, nullptr}, {52, {1}, 1, 103, 0, nullptr}, {53, {1}, 1, 104, 0, nullptr}, {54, {1}, 1, 105, 0, nullptr}, {55, {1}, 1, 106, 0, nullptr}, {56, {1}, 1, 107, 0, nullptr}, {57, {1}, 1, 108, 0, nullptr}, {58, {1}, 1, 109, 0, nullptr}, {59, {1}, 1, 110, 0, nullptr}, {60, {1}, 1, 111, 0, nullptr}, {49, {2}, 12, 50, 1, "roll-held"}}, true); h.shot("kick-roll");
// and then nothing: the last beat of the build, with the break skipped
track(1); steps_view(); for (int k = 0; k < 6; ++k) h.press(Button::Plus); for (int p : {13, 14, 15, 16}) { h.pad_on(p); h.wait(0.4); h.dial(1, 0, "100"); if (p == 16) h.shot("the-gap"); h.pad_off(p); h.wait(0.3); } h.calm();
track(4); h.press(Button::Sample); h.calm(); h.press(Button::B3); h.wait(0.3); sound("LEADS", "SIREN"); h.dial(1, 2, "0"); to_page("EQ"); high_cut(3500); h.press(Button::Sample); h.with(Button::Erase, Button::Seq); h.calm();
recording(64, {{1, {8}, 57, 96, 1, nullptr}}, true); h.shot("siren");
h.record("8-build", 4);
// the last drop: the break as steps, and an acid line over the tape
scenes(); h.pad(1); h.calm(); h.pad(6); h.calm(); h.press(Button::Sample); track(1); h.calm(); engine_is("SLICER"); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("SLICES TO STEPS"); h.wait(0.3); h.shot("slices-to-steps"); h.calm(); h.dial(0, 2, "3"); h.dial(1, 2, "RING"); to_page("EQ"); h.dial(1, 0, "110"); high_cut(9000); h.calm(); h.press(Button::Sample);
steps_view(); h.shot("cut-steps");
scenes(); h.pad(9); h.calm(); h.press(Button::Sample); track(3); h.press(Button::Play); h.wait(7.8); h.press(Button::Loop); h.press(Button::Loop); h.press(Button::Loop); h.calm(); h.shot("bass-tape"); h.press(Button::Stop);
h.press(Button::Sample); h.press(Button::B3); h.wait(0.3); sound("BASSES", "RESO BASS"); to_page("EQ"); h.dial(1, 0, "180"); h.calm(); steps_view(); h.with(Button::Shift, Button::B3); h.calm(); h.dial(0, 2, "11"); h.press(Button::Play); h.wait(4.5); h.shot("gen-acid"); h.press(Button::Stop); h.calm();
h.record("9-last-drop", 4);
// 9. the song, and the file
scenes(); h.press(Button::B1); auto bars = [&](const char* n) { for (int k = 0; k < 4 && h.app.model().rows[0][0].value != n; ++k) h.dial(0, 0, n); };
bars("4"); h.pad(3); h.pad(7); bars("8"); h.pad(2); h.pad(1); bars("4"); h.pad(8); bars("8"); h.pad(1); h.pad(4); bars("4"); h.pad(5); bars("8"); h.pad(6); h.pad(9); bars("4"); h.pad(8); h.pad(3); h.calm(); h.shot("song"); h.press(Button::B1); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("PROJECT"); h.calm(); h.press(Button::EncoderPush); h.calm(); h.press(Button::B3); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("EXPORT THE SONG"); h.calm(); h.shot("export"); h.press(Button::EncoderPush);
for (int k = 0; k < 9000 && h.app.model().progress < 0.4f; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(3)); h.wait(0.05); } h.shot("exporting");
for (int k = 0; k < 30000 && h.app.overlay().find("SAVED") == std::string::npos; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); h.wait(0.05); } h.shot("exported");
std::filesystem::copy_file(out / "sd/MAGPIE/samples/SONG-1.wav", out / "10-whole-song.wav", std::filesystem::copy_options::overwrite_existing);
