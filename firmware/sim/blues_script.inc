// the third song: slow, in twelve, with an organ, a double bass and a shaker from text files
// A step is one of the twelve small beats in a bar: 100 to the minute at half speed, so eight bars are 96 steps.
auto to_track = track;
auto on_track = [&](int t) { if (h.app.model().view == "SCENES") h.press(Button::Sample); to_track(t); };  // in SCENES, PAD BANK is the next sixteen scenes
auto scenes = [&] { for (int k = 0; k < 3 && h.app.model().view != "SCENES"; ++k) h.press(Button::Seq); h.calm(); };
auto steps_view = [&] { for (int k = 0; k < 3 && h.app.model().view.find("STEP") == std::string::npos; ++k) h.press(Button::Seq); h.calm(); };
auto sound_view = [&] { if (h.app.model().view != "SOUND") h.press(Button::Sample); if (h.app.model().view != "SOUND") h.press(Button::Sample); h.calm(); };
auto mix_view = [&] { h.press(Button::Mute); for (int k = 0; k < 4 && h.app.model().view != "MIX"; ++k) h.press(Button::B1); h.calm(); };
auto level = [&](int t, const char* db) { on_track(t); h.dial(0, 0, db); };
auto spell = [&](const std::string& name, const char* shot = nullptr) {  // letter by letter: turn, push
  const std::string all = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ";
  for (size_t i = 0; i < name.size(); ++i) { const int at = static_cast<int>(all.find(name[i])); if (at > 20) h.clicks(at - static_cast<int>(all.size())); else h.clicks(at + 1); if (shot && i + 2 == name.size()) h.shot(shot); if (i + 1 < name.size()) h.press(Button::EncoderPush); }
  h.press(Button::B3); h.wait(0.3);
};
int octave_now = 0;
auto octave = [&](int to) {  // every pad a half step, and which octave they're in
  h.press(Button::Levels16); h.calm(); h.dial(0, 0, "C"); h.dial(0, 1, "CHROM"); h.calm();
  for (; octave_now < to; ++octave_now) h.press(Button::B2);
  for (; octave_now > to; --octave_now) h.press(Button::B1);
  h.calm(); h.press(Button::Levels16); sound_view();
};
// Playing along, with nothing recording. AT is which of the twelve; LEAN rises to a peak, or with a minus, swells and comes back
struct Note { int bar; double at; std::vector<int> pads; double len; int vel; int lean = 0; };
dsp::Rng hand(2026);
auto live = [&](const std::vector<Note>& notes, double late, double loose, const char* shot = nullptr) {
  struct Do { double at; int kind; int pad; int v; };
  std::vector<Do> todo;
  for (const auto& n : notes) {
    const double strict = ((n.bar - 1) * 12 + n.at - 1) * 0.5;
    const double at = std::max(0.02, strict + late + loose * static_cast<double>(hand.bi())), off = strict + n.len * 0.5 - 0.05;
    double roll = 0;
    for (int p : n.pads) { todo.push_back({at + roll, 1, p, std::clamp(n.vel + static_cast<int>(6 * hand.bi()), 1, 127)}); todo.push_back({std::max(at + roll + 0.05, off), 0, p, 0}); roll += 0.012; }
    if (n.lean) for (double b = at + 0.15; b < off; b += 0.07) { const double f = (b - at) / (off - at), shape = n.lean > 0 ? std::min(1.0, f * 1.3) : std::sin(3.14159 * f); for (int p : n.pads) todo.push_back({b, 2, p, static_cast<int>(std::abs(n.lean) * shape)}); }
  }
  std::stable_sort(todo.begin(), todo.end(), [](const Do& a, const Do& b) { return a.at < b.at; });
  h.down(Button::Play); h.up(Button::Play);
  for (const auto& d : todo) {
    while (h.e.beat() < d.at) h.wait(0.002);
    if (d.kind == 1) { h.pad_on(d.pad, d.v); ++h.presses; }
    if (d.kind == 0) h.pad_off(d.pad);
    if (d.kind == 2) h.feed({0xA9, surface::kPadNotes[static_cast<size_t>(d.pad - 1)], static_cast<uint8_t>(std::clamp(d.v, 1, 127))});
  }
  h.wait(0.1);
  if (shot) h.shot(shot);
};
auto steps_long = [&](int n) {  // 128 lengths on one knob: a hair back and forth until it's the one
  for (int k = 0; k < 12 && !h.dial(0, 0, std::to_string(n)); ++k) {}
  for (int k = 0; k < 12 && h.app.model().rows[0][0].value != std::to_string(n); ++k) { h.turn(0, k % 2 ? 11 + k * 5 : 116 - k * 7); h.dial(0, 0, std::to_string(n)); }
  if (h.app.model().rows[0][0].value != std::to_string(n)) std::printf("  !! LENGTH ISN'T %d\n", n);
};
// Clear the track, play it, keep it. The first one in a scene says how long the scene is.
auto play_in = [&](int t, const std::vector<Note>& notes, int bars, double late, double loose, const char* played = nullptr, const char* ask = nullptr, const char* kept = nullptr) {
  on_track(t); h.with(Button::Erase, Button::Seq); h.wait(0.3);
  scenes(); h.dial(0, 1, "1/2X"); sound_view();
  live(notes, late, loose, played);
  h.down(Button::Seq); h.wait(0.2); if (ask) h.shot(ask); h.press(Button::Loop); h.up(Button::Seq); h.wait(0.2); h.press(Button::Stop); h.wait(0.2);
  if (kept) h.shot(kept);
  scenes(); steps_long(bars * 12); sound_view();
};
auto add = [](std::vector<Note>& to, std::vector<Note> more) { to.insert(to.end(), more.begin(), more.end()); };

// 1. the drums, and a shaker that isn't there
h.with(Button::Erase, Button::Seq); h.calm();
h.down(Button::TapTempo); h.clicks(static_cast<int>(std::lround(100 - h.e.bpm()))); h.up(Button::TapTempo); h.calm();
h.with(Button::Shift, Button::TapTempo); h.calm(); h.choose("REC QUANTIZE", false); h.dial(0, 0, "OFF"); h.shot("quantize"); h.press(Button::Sample); sound_view();
h.press(Button::B3); h.wait(0.3); sound("KITS", "BRUSH TRIO", "kits");
h.pad(8); h.calm(); h.press(Button::B3); h.wait(0.3); h.choose("SHAKER", false); h.shot("shaker-list"); h.press(Button::EncoderPush); h.calm(); h.pad(8); h.shot("shaker");
h.take("1-shaker", [&] { for (int k = 0; k < 12; ++k) { h.pad_on(8, k % 6 == 0 ? 112 : k % 3 == 0 ? 90 : 60 + k % 5 * 6); h.wait(0.1); h.pad_off(8); h.wait(0.2 + 0.012 * hand.bi()); } h.wait(0.3); });
h.dial(1, 1, "-4"); h.pad(6); h.dial(1, 1, "-12"); h.pad(5); h.dial(1, 1, "-8"); h.pad(1); to_page("EQ"); h.dial(1, 0, "45"); h.calm(); sound_view();
scenes(); h.dial(0, 1, "1/2X"); h.shot("half-speed"); sound_view();
// FULL is how much is going on, 0 to 1. Nothing here is the same two bars running
auto drums = [&](int bars, auto full, int stop_after) {
  std::vector<Note> d;
  auto hit = [&](int bar, double at, int drum, int vel) { if ((bar - 1) * 12 + at <= stop_after) d.push_back({bar, at, {drum}, 0.5, std::clamp(vel, 8, 127)}); };
  for (int bar = 1; bar <= bars; ++bar) {
    const float f = full(bar);
    int dodge = 1 + static_cast<int>(hand.uni() * 11);
    for (int k = 1; k <= 12; ++k) {
      const bool strong = k == 1 || k == 7, middle = k == 4 || k == 10;
      if (f > 0.05f && (strong || hand.uni() < 0.62f + 0.3f * f) && k != dodge) hit(bar, k, 8, static_cast<int>((strong ? 74 : middle ? 88 : 44) * (0.6f + 0.5f * f) + 16 * hand.bi()));  // the shaker
      if (f > 0.35f && (strong || middle || (k % 3 == 0 && hand.uni() < 0.2f + 0.65f * f))) hit(bar, k, 6, static_cast<int>((strong ? 78 : middle ? 66 : 50) * (0.5f + 0.55f * f) + 12 * hand.bi()));  // the ride
      if (f > 0.25f && !strong && hand.uni() < 0.05f + 0.2f * f) hit(bar, k, 2, static_cast<int>(26 + 26 * hand.uni() * (0.6f + f)));  // a brush, wherever it likes
    }
    if (f > 0.2f) { hit(bar, 1, 1, static_cast<int>(62 + 30 * f)); if (hand.uni() < 0.4f + 0.4f * f) hit(bar, hand.uni() < 0.5f ? 6 : 12, 1, static_cast<int>(44 + 26 * f)); }
    if (f > 0.25f) hit(bar, 7, f > 0.7f ? 2 : 4, static_cast<int>(54 + 40 * f));
    if (f > 0.35f) hit(bar, 4, 5, 60), hit(bar, 10, 5, 66);
  }
  return d;
};
play_in(1, drums(8, [](int bar) { return bar == 4 ? 0.75f : bar > 7 ? 0.6f : 0.55f; }, 86), 8, 0.0, 0.022);
steps_view(); h.down(Button::Sample); h.pad(8); h.up(Button::Sample); h.calm(); h.shot("drums");
h.press(Button::B1); h.calm(); for (int s = 2, done = 0; s <= 16 && done < 5; ++s) if (s % 3 != 1) { h.pad_on(s, 80); h.wait(0.5); if (h.app.model().rows[1][0].value.find("%") != std::string::npos) { h.dial(1, 0, "50"); if (++done == 3) h.shot("chance"); } h.pad_off(s); h.wait(0.3); } sound_view();
h.record("2-drums", 6);
// 2. a double bass
on_track(2); h.press(Button::Sample); h.pad(1); sound("BASSES", "WOODEN BASS", "basses"); h.calm(); h.shot("upright"); octave(-2);
const std::vector<Note> walk = {{1, 1, {13}, 5, 104, 30}, {1, 7, {8}, 4, 88}, {1, 12, {11}, 1, 70}, {2, 1, {13}, 7, 98, 40}, {2, 10, {16}, 1, 84}, {2, 11, {15}, 1, 78}, {2, 12, {11}, 1, 74},
  {3, 1, {9}, 5, 104, 30}, {3, 7, {16}, 4, 86}, {3, 12, {9}, 1, 72}, {4, 1, {8}, 5, 102, 30}, {4, 7, {15}, 3, 88}, {4, 11, {12}, 1, 80}, {4, 12, {8}, 1, 74},
  {5, 1, {13}, 3, 106}, {5, 4, {13}, 1, 70}, {5, 7, {16}, 3, 92}, {5, 10, {15}, 2, 84}, {6, 1, {14}, 6, 106, 40}, {6, 7, {9}, 4, 88}, {6, 12, {14}, 1, 68}, {7, 1, {6}, 5, 104, 30}, {7, 7, {8}, 3, 96}, {7, 10, {12}, 2, 90}, {8, 1, {13}, 4, 104, 20}};
play_in(2, walk, 8, 0.02, 0.014); steps_view(); h.shot("bass-steps"); sound_view();
h.record("3-bass", 6);
// 3. the organ carries the tune
on_track(3); h.press(Button::Sample); h.pad(1); sound("KEYS", "HOUSE ORGAN", "keys"); h.calm(); octave(0);
h.take("4-house-organ", [&] { for (int k = 0; k < 2; ++k) { for (int p : {4, 8, 11, 15}) h.pad_on(p, 96); h.wait(k ? 1.6 : 0.35); for (int p : {4, 8, 11, 15}) h.pad_off(p); h.wait(0.3); } h.wait(0.6); });
h.press(Button::B3); h.wait(0.3); h.choose("TONEWHEEL", false); h.wait(0.3); h.shot("engine"); h.press(Button::EncoderPush); h.calm(); h.shot("organ");
preset("JAZZ TRIO", "registrations"); h.press(Button::B2); h.calm(); h.shot("drawbars"); h.press(Button::B1); h.calm(); octave(1);
h.press(Button::KnobFx); h.calm(); to_effect("ROTARY"); preset("SLOW TURN"); h.calm(); h.shot("rotary"); to_effect("ROOM"); preset("STUDIO"); h.calm(); h.shot("room");
h.clicks(-8); h.press(Button::B3); h.calm(); h.shot("save-chain"); h.press(Button::EncoderPush); h.wait(0.3); spell("LATE NIGHT", "naming"); h.shot("chain-saved"); h.calm(); to_effect("ROTARY");
h.take("35-speaker", [&] { for (int p : {4, 8, 11, 15}) h.pad_on(p, 100); h.wait(2.2); h.turn(0, 127); h.wait(3.6); h.turn(0, 0); h.wait(3); for (int p : {4, 8, 11, 15}) h.pad_off(p); h.wait(0.8); }); h.dial(0, 0, "0"); h.calm(); sound_view();
const std::vector<Note> tune = {{1, 5, {8}, 1, 84}, {1, 6, {11}, 1, 90}, {1, 7, {13}, 4, 106, 70}, {1, 11, {16}, 1, 100}, {1, 12, {15}, 1, 90}, {2, 1, {13}, 5, 100, -90}, {2, 7, {11}, 1, 84}, {2, 8, {8}, 4, 92, 50},
  {3, 4, {8}, 1, 86}, {3, 5, {11}, 1, 92}, {3, 6, {13}, 1, 96}, {3, 7, {15}, 5.5, 110, 100}, {4, 1, {16}, 3, 108, 60}, {4, 4, {15}, 2, 94}, {4, 6, {12}, 1, 88}, {4, 7, {9}, 5, 96, -80},
  {5, 1, {8}, 2, 92}, {5, 5, {8}, 1, 86}, {5, 6, {11}, 1, 92}, {5, 7, {13}, 2, 104}, {5, 9, {16}, 3.6, 112, 100}, {6, 1, {9, 13}, 5, 106, 80}, {6, 7, {9}, 2, 90}, {6, 9, {6}, 3, 90, 40},
  {7, 1, {8}, 3, 98, 40}, {7, 4, {9}, 2, 94}, {7, 6, {11}, 1, 92}, {7, 7, {12}, 3, 104, 70}, {7, 10, {15}, 2, 104}, {8, 1, {4, 8, 13}, 3, 108, 60}};
play_in(3, tune, 8, 0.045, 0.018, "played", "capture-ask", "captured"); steps_view(); h.shot("tune"); sound_view();
h.record("5-tune", 6);
// 4. a vibraphone that only answers, and a chain of its own
on_track(4); h.press(Button::Sample); h.pad(1); sound("KEYS", "ELECTRIC PIANO"); h.press(Button::B3); h.wait(0.3); h.choose("LATTICE"); h.calm(); preset("VIBRAPHONE", "vibes"); octave(2);
const std::vector<Note> answers = {{1, 1, {4, 11}, 4, 56}, {2, 10, {16}, 1, 62}, {2, 11, {11}, 1, 56}, {2, 12, {8}, 2, 64}, {3, 1, {3, 8}, 5, 60}, {4, 1, {6, 12}, 3, 54}, {4, 10, {9}, 1, 58}, {4, 11, {12}, 1, 64}, {4, 12, {15}, 2, 72},
  {5, 2, {3, 11}, 3, 60}, {6, 1, {6, 13}, 4, 60}, {6, 11, {13}, 1, 64}, {6, 12, {9}, 2, 58}, {7, 1, {4, 9}, 4, 58}, {7, 8, {6, 12}, 3, 60}, {8, 1, {3, 8}, 2, 66}};
play_in(4, answers, 8, 0.03, 0.03); steps_view(); h.shot("answers"); sound_view();
h.press(Button::KnobFx); h.calm(); h.clicks(-8); h.press(Button::B3); h.calm(); h.choose("LATE NIGHT", false); h.wait(0.3); h.shot("chain-again"); h.press(Button::EncoderPush); h.calm();
to_effect("TAPE DLY"); preset("CLEAN HEAD"); h.press(Button::B1); h.calm(); to_effect("WOW"); preset("NEW TAPE"); h.calm(); h.shot("four"); sound_view(); to_page("EQ"); h.dial(1, 0, "250"); h.calm(); sound_view();
// 5. balance: the organ in front
mix_view(); level(1, "-4"); level(2, "-5"); level(3, "0"); level(4, "-4"); h.dial(0, 1, "30"); on_track(3); h.dial(0, 1, "-10"); h.press(Button::Play); h.wait(4); h.shot("mix"); h.press(Button::Stop);
h.press(Button::B2); h.press(Button::B3); h.calm(); h.choose("WARM", false); h.wait(0.2); h.press(Button::EncoderPush); h.calm(); h.dial(0, 0, "5"); h.dial(0, 1, "5"); h.dial(0, 2, "0"); h.calm(); sound_view();
h.record("6-all", 12);
// 6. the first time round: the same tune with less under it
auto speaker = [&](const char* speed) { on_track(3); h.press(Button::KnobFx); h.calm(); to_effect("ROTARY"); h.dial(0, 0, speed); h.calm(); sound_view(); };
scenes(); h.pad(2); h.calm();
play_in(1, drums(8, [](int bar) { return bar < 3 ? 0.15f : bar < 5 ? 0.3f : 0.36f; }, 85), 8, 0.0, 0.03);
on_track(4); h.with(Button::Erase, Button::Seq); h.calm();
// the beginning: nobody but the organ, and somebody picks up a shaker
scenes(); h.pad(3); h.calm();
play_in(1, drums(4, [](int bar) { return bar == 1 ? 0.0f : bar == 2 ? 0.06f : 0.12f; }, 42), 4, 0.0, 0.04);
play_in(2, {{3, 1, {13}, 9, 78, 60}, {4, 1, {13}, 5, 84, 40}, {4, 7, {8}, 2, 78}}, 4, 0.03, 0.02);
play_in(3, {{1, 1, {8}, 11, 70, -35}, {2, 1, {8, 13}, 5, 72, 10}, {2, 7, {11, 15}, 5, 92, -45}, {3, 1, {4, 8, 15}, 10, 86, -70}, {4, 1, {4, 8, 13}, 5, 84, -20}}, 4, 0.05, 0.02);
on_track(4); h.with(Button::Erase, Button::Seq); h.calm(); h.shot("intro");
h.record("7-beginning", 6);
// 7. the climb. It gets louder for seven bars, and then it stops
scenes(); h.pad(1); h.calm(); h.pad(4); h.calm();
{
  auto d = drums(8, [](int bar) { return 0.4f + 0.09f * static_cast<float>(bar); }, 72);
  for (int k = 7; k <= 12; ++k) d.push_back({6, static_cast<double>(k), {3}, 0.5, 40 + k * 5});
  for (int k = 1; k <= 12; ++k) { d.push_back({7, static_cast<double>(k), {k % 3 == 1 ? 2 : 3}, 0.5, 58 + k * 5}); if (k % 3 == 1) d.push_back({7, static_cast<double>(k), {1}, 0.5, 80 + k * 3}); d.push_back({7, static_cast<double>(k), {8}, 0.5, 70 + k * 3}); }
  for (int p : {1, 2, 6}) d.push_back({8, 1, {p}, 0.5, 122});
  play_in(1, d, 8, 0.0, 0.018);
}
{
  auto b = walk; b.erase(std::remove_if(b.begin(), b.end(), [](const Note& n) { return n.bar >= 7; }), b.end());
  for (int k = 1; k <= 6; ++k) b.push_back({7, static_cast<double>(k), {6}, 0.8, 84 + k * 4});
  for (int k = 7; k <= 12; ++k) b.push_back({7, static_cast<double>(k), {8}, 0.8, 90 + k * 3});
  b.push_back({8, 1, {13}, 0.8, 122});
  play_in(2, b, 8, 0.01, 0.012);
}
on_track(3); h.press(Button::Sample); h.calm(); preset("SHOUT"); h.dial(1, 2, "0"); h.calm();
{
  std::vector<Note> s = {{1, 1, {8}, 1, 90}, {1, 2, {11}, 1, 94}, {1, 3, {13}, 1, 98}, {1, 4, {8}, 1, 88}, {1, 5, {11}, 1, 94}, {1, 6, {13}, 1, 98}, {1, 7, {16}, 3, 110, 60}, {1, 10, {15}, 1, 98}, {1, 11, {13}, 1, 94}, {1, 12, {11}, 1, 90},
    {2, 1, {13}, 2, 104}, {2, 3, {11}, 1, 90}, {2, 4, {8}, 3, 96, 50}, {2, 8, {7}, 1, 86}, {2, 9, {8}, 4, 98, -80},
    {3, 1, {8, 13}, 1, 98}, {3, 3, {8, 13}, 1, 90}, {3, 4, {9, 15}, 2, 104}, {3, 7, {11, 16}, 3, 110, 70}, {3, 10, {9, 15}, 1, 98}, {3, 11, {8, 13}, 1, 94}, {3, 12, {6, 11}, 1, 90},
    {4, 1, {9, 12}, 3, 102, 60}, {4, 4, {12}, 1, 94}, {4, 5, {15}, 1, 98}, {4, 6, {16}, 1, 104}, {4, 7, {15}, 1, 98}, {4, 8, {12}, 1, 94}, {4, 9, {9}, 1, 90}, {4, 10, {8}, 1, 90}, {4, 11, {6}, 1, 88}, {4, 12, {3}, 1, 88}};
  add(s, {{5, 1, {13}, 11.6, 110, 127}});
  for (int k = 1; k <= 12; ++k) s.push_back({5, static_cast<double>(k), {k % 2 ? 8 : 4}, 0.8, 84 + k * 2});
  add(s, {{6, 1, {6, 9, 13, 16}, 11, 112, 127}});
  for (int k : {1, 2, 3}) s.push_back({7, static_cast<double>(k), {6, 9, 13}, 0.8, 100 + k * 3});
  add(s, {{7, 4, {6, 9, 15}, 2.6, 114, 90}});
  for (int k : {7, 8, 9}) s.push_back({7, static_cast<double>(k), {6, 9, 12, 15}, 0.8, 106 + k});
  for (int k : {10, 11, 12}) s.push_back({7, static_cast<double>(k), {6, 9, 12, 16}, 0.8, 112 + k});
  add(s, {{8, 1, {4, 8, 13, 16}, 0.9, 127}});
  play_in(3, s, 8, 0.02, 0.012);
}
steps_view(); h.shot("solo"); sound_view();
on_track(4); h.with(Button::Erase, Button::Seq); h.calm();
// the speaker, by hand: recorded while it plays
on_track(3); h.with(Button::Seq, Button::KnobFx); h.calm(); for (int k = 0; k < 6 && h.app.model().device.find("ROTARY") == std::string::npos; ++k) h.press(Button::B2); h.now("speaker"); h.turn(0, 2); h.turn(0, 0);
h.press(Button::SeqRecord); h.down(Button::Play); h.up(Button::Play);
while (h.e.beat() < 23.5) h.wait(0.01);
h.turn(0, 127); while (h.e.beat() < 34) h.wait(0.01); h.shot("spinning"); while (h.e.beat() < 47.5) h.wait(0.01);
h.press(Button::Stop); if (h.e.seq_rec) h.press(Button::SeqRecord); h.calm(); sound_view();
mix_view(); level(3, "-2"); sound_view();
h.record("8-climb", 12);
// 8. after the silence: hardly anything
scenes(); h.pad(1); h.calm(); h.pad(5); h.calm();
play_in(1, drums(4, [](int bar) { return bar == 1 ? 0.0f : 0.1f; }, 42), 4, 0.0, 0.04);
play_in(2, {{1, 1, {13}, 10, 80, 50}, {3, 1, {9}, 10, 82, 50}, {4, 1, {8}, 6, 80, 40}}, 4, 0.03, 0.02);
play_in(3, {{3, 1, {1, 6, 9}, 11, 66, -100}, {4, 1, {6, 9, 12}, 6, 70, -80}}, 4, 0.05, 0.02);
play_in(4, {{1, 1, {4, 11}, 5, 74}, {1, 7, {13}, 2, 78}, {1, 9, {11}, 3, 70}, {2, 1, {8}, 5, 80}, {2, 8, {4}, 1, 62}, {2, 9, {6}, 3, 72}, {3, 1, {3, 9}, 5, 74}, {3, 7, {13}, 3, 80}, {3, 10, {15}, 2, 84}, {4, 1, {6, 12}, 5, 76}}, 4, 0.05, 0.035);
mix_view(); level(4, "-1"); sound_view(); h.shot("quiet");
h.record("9-quiet", 6);
// 9. the end: they leave one at a time
scenes(); h.pad(1); h.calm(); h.pad(6); h.calm();
play_in(1, drums(4, [](int bar) { return bar == 1 ? 0.12f : bar == 2 ? 0.07f : 0.0f; }, 20), 4, 0.0, 0.04);
play_in(2, {{1, 1, {13}, 10, 84, 40}, {2, 1, {9}, 8, 78, 30}, {4, 1, {13}, 10, 76, 40}}, 4, 0.04, 0.02);
play_in(3, {{1, 1, {8}, 2, 84}, {1, 3, {11}, 2, 88}, {1, 5, {13}, 6, 96, -100}, {2, 7, {11}, 2, 82}, {2, 9, {8}, 4, 80, -60}, {3, 1, {4, 8, 13}, 9, 84, -50}, {4, 1, {4, 8, 11, 15}, 11, 84, -45}}, 4, 0.06, 0.03);
play_in(4, {{4, 7, {16}, 4, 54}}, 4, 0.05, 0.02);
h.shot("ending"); h.record("10-ending", 6);
// 10. the song
scenes(); h.press(Button::B1); h.dial(0, 0, "6"); h.pad(3); h.dial(0, 0, "12"); h.pad(2); h.pad(1); h.pad(4); h.dial(0, 0, "6"); h.pad(5); h.dial(0, 0, "12"); h.pad(1); h.dial(0, 0, "6"); h.pad(6); h.calm(); h.shot("song"); h.press(Button::B1); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("PROJECT"); h.calm(); h.press(Button::EncoderPush); h.calm(); spell("BLUE MAGPIE"); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("EXPORT THE SONG"); h.calm(); h.choose("JUST THE MIX", false); h.press(Button::EncoderPush);
for (int k = 0; k < 30000 && h.app.overlay().find("SAVED") == std::string::npos; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); h.wait(0.05); }
for (const auto& f : std::filesystem::directory_iterator(out / "sd/MAGPIE/samples")) if (f.path().extension() == ".wav") std::filesystem::copy_file(f.path(), out / "11-whole-song.wav", std::filesystem::copy_options::overwrite_existing);
