// the third song: slow, in twelve, with an organ, a double bass and a shaker from text files
// A step is one of the twelve small beats in a bar: 100 to the minute at half speed, so four bars are 48 steps.
// The organ and the vibraphone are on 1X, which is twice as fine, so they can run and play between the beats.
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
auto play_in = [&](int t, const std::vector<Note>& notes, int bars, double late, double loose, bool fine = false, const char* played = nullptr, const char* ask = nullptr, const char* kept = nullptr) {
  on_track(t); h.with(Button::Erase, Button::Seq); h.wait(0.3);
  scenes(); h.dial(0, 1, fine ? "1X" : "1/2X"); if (t == 1) steps_long(bars * 12); sound_view();  // drums keep the length they have, so that comes first
  live(notes, late, loose, played);
  h.down(Button::Seq); h.wait(0.2); if (ask) h.shot(ask); h.press(Button::Loop); h.up(Button::Seq); h.wait(0.2); h.press(Button::Stop); h.wait(0.2);
  if (kept) h.shot(kept);
  scenes(); steps_long(bars * (fine ? 24 : 12)); sound_view();
};
auto add = [](std::vector<Note>& to, std::vector<Note> more) { to.insert(to.end(), more.begin(), more.end()); };

// 1. the drums, with a shaker and a brush from text files
h.with(Button::Erase, Button::Seq); h.calm();
h.down(Button::TapTempo); h.clicks(static_cast<int>(std::lround(100 - h.e.bpm()))); h.up(Button::TapTempo); h.calm();
h.with(Button::Shift, Button::TapTempo); h.calm(); h.choose("REC QUANTIZE", false); h.dial(0, 0, "OFF"); h.shot("quantize"); h.press(Button::Sample); sound_view();
h.press(Button::B3); h.wait(0.3); sound("KITS", "BRUSH TRIO", "kits");
h.pad(8); h.calm(); h.press(Button::B3); h.wait(0.3); h.choose("SHAKER", false); h.shot("shaker-list"); h.press(Button::EncoderPush); h.calm(); h.pad(8); h.shot("shaker");
h.pad(2); h.calm(); h.press(Button::B3); h.wait(0.3); h.choose("SWISH", false); h.press(Button::EncoderPush); h.calm(); h.pad(2); h.dial(1, 1, "-4"); h.shot("swish"); h.pad(8); h.calm();
h.take("1-shaker", [&] { for (int k = 0; k < 12; ++k) { h.pad_on(8, k % 6 == 0 ? 112 : k % 3 == 0 ? 90 : 60 + k % 5 * 6); h.wait(0.1); h.pad_off(8); h.wait(0.2 + 0.012 * hand.bi()); } h.wait(0.3); });
h.dial(1, 1, "-4"); h.pad(6); h.dial(1, 1, "-12"); h.pad(5); h.dial(1, 1, "-8"); h.pad(1); h.dial(1, 1, "-8"); to_page("EQ"); h.dial(1, 0, "45"); h.calm(); sound_view();
scenes(); h.dial(0, 1, "1/2X"); h.shot("half-speed"); sound_view();
// FULL is how much is going on, 0 to 1. Nothing here is the same two bars running
auto drums = [&](int bars, auto full, int stop_after, float middles = 0.3f) {
  // A shuffle: long, short, long, short, and it never stops. FULL is how loud and who's in, not how often they play.
  // The foot is nearly on time and the hands are late, the backbeat latest of all. That's the lazy part
  std::vector<Note> d;
  auto hit = [&](int bar, double at, double late, int drum, float vel) { if ((bar - 1) * 12 + at <= stop_after) d.push_back({bar, at + late, {drum}, 0.5, std::clamp(static_cast<int>(vel * (1 + 0.14f * hand.bi())), 8, 127)}); };
  for (int bar = 1; bar <= bars; ++bar) {
    const float f = full(bar), much = 0.72f + 0.45f * f;
    if (f <= 0) continue;
    for (int k = 1; k <= 12; ++k) {
      const bool beat = k % 3 == 1, skip = k % 3 == 0, back = k == 4 || k == 10;
      if (beat || skip) hit(bar, k, back ? 0.09 : 0.06, 8, (back ? 92.0f : beat ? 72.0f : 56.0f) * much);  // the shaker
      else if (hand.uni() < middles) hit(bar, k, 0.06, 8, 34 * much);
      if (back) hit(bar, k, 0.12, 2, 66 * much);                             // the brush, on two and four
      else if (beat) hit(bar, k, 0.08, 2, 26 * much);                        // and stirring in between
      else if (skip && hand.uni() < 0.55f) hit(bar, k, 0.08, 2, 22 * much);
      if (f > 0.28f && (beat || k == 6 || k == 12)) hit(bar, k, 0.05, 6, (back ? 60.0f : beat ? 50.0f : 38.0f) * much);  // the ride
    }
    if (f > 0.15f) { hit(bar, 1, 0.02, 1, 46 * much); hit(bar, 7, 0.02, 1, 36 * much); if (hand.uni() < 0.3f + 0.4f * f) hit(bar, hand.uni() < 0.5f ? 6 : 12, 0.04, 1, 28 * much); }
    if (f > 0.4f) hit(bar, 4, 0.05, 5, 50), hit(bar, 10, 0.05, 5, 54);       // the foot on the hats
  }
  return d;
};
play_in(1, drums(4, [](int bar) { return bar == 4 ? 0.6f : 0.5f; }, 48, 1), 4, 0.0, 0.022);
steps_view(); h.down(Button::Sample); h.pad(8); h.up(Button::Sample); h.calm(); h.shot("drums");
h.press(Button::B1); h.calm(); for (int s = 2, done = 0; s <= 16 && done < 5; ++s) if (s % 3 == 2) { h.pad_on(s, 80); h.wait(0.5); if (h.app.model().rows[1][0].value.find("%") != std::string::npos) { h.dial(1, 0, "50"); if (++done == 3) h.shot("chance"); } h.pad_off(s); h.wait(0.3); } sound_view();
h.record("2-drums", 6);
// 2. a double bass
on_track(2); h.press(Button::Sample); h.pad(1); sound("BASSES", "WOODEN BASS", "basses"); h.calm(); h.shot("upright"); octave(-2);
// It knows where each chord is and makes up how to get there. BUSY is 0 to 1
struct Chord { int root, fifth, other, into; };  // INTO is the half step or the fifth that leads to the next one
const Chord Cm{13, 8, 16, 11}, Ab{9, 16, 13, 9}, G{8, 15, 12, 12}, Db{14, 9, 6, 7}, Fm{6, 13, 9, 7}, Home{13, 8, 16, 8};
auto bass = [&](const std::vector<Chord>& bars, double busy) {
  std::vector<Note> b;
  for (int k = 0; k < static_cast<int>(bars.size()); ++k) {
    const auto& c = bars[static_cast<size_t>(k)]; const int bar = k + 1; const double way = hand.uni();
    b.push_back({bar, 1, {c.root}, way < 0.3 ? 8.0 : 4.5, 100 + static_cast<int>(6 * hand.bi()), 30});
    if (way >= 0.3) b.push_back({bar, way < 0.6 ? 7.0 : 6.0, {way < 0.75 ? c.fifth : c.other}, way < 0.6 ? 3.5 : 4.0, 86});
    if (hand.uni() < busy) b.push_back({bar, 11, {hand.uni() < 0.5f ? c.other : c.fifth}, 0.9, 72});
    if (hand.uni() < 0.35 + busy * 0.6) b.push_back({bar, 12, {c.into}, 0.9, 78});
    if (hand.uni() < busy * 0.5) b.push_back({bar, 4, {c.root}, 0.4, 56});
  }
  return b;
};
play_in(2, bass({Cm, Cm, Ab, G}, 0.7), 4, 0.02, 0.016); steps_view(); h.shot("bass-steps"); sound_view();
h.record("3-bass", 6);
// 3. the organ carries the tune
on_track(3); h.press(Button::Sample); h.pad(1); sound("KEYS", "HOUSE ORGAN", "keys"); h.calm(); octave(0);
h.take("4-house-organ", [&] { for (int k = 0; k < 2; ++k) { for (int p : {4, 8, 11, 15}) h.pad_on(p, 96); h.wait(k ? 1.6 : 0.35); for (int p : {4, 8, 11, 15}) h.pad_off(p); h.wait(0.3); } h.wait(0.6); });
h.press(Button::B3); h.wait(0.3); h.choose("TONEWHEEL", false); h.wait(0.3); h.shot("engine"); h.press(Button::EncoderPush); h.calm(); h.shot("organ");
preset("NIGHT SHIFT", "registrations"); h.press(Button::B2); h.calm(); h.dial(0, 0, "0"); h.shot("drawbars"); h.press(Button::B1); h.calm(); octave(0);
h.press(Button::KnobFx); h.calm(); to_effect("ROTARY"); preset("SLOW TURN"); h.calm(); h.shot("rotary"); to_effect("ROOM"); preset("STUDIO"); h.calm(); h.shot("room");
h.clicks(-8); h.press(Button::B3); h.calm(); h.shot("save-chain"); h.press(Button::EncoderPush); h.wait(0.3); spell("LATE NIGHT", "naming"); h.shot("chain-saved"); h.calm(); to_effect("ROTARY");
h.take("35-speaker", [&] { for (int p : {4, 8, 11, 15}) h.pad_on(p, 100); h.wait(2.2); h.turn(0, 127); h.wait(3.6); h.turn(0, 0); h.wait(3); for (int p : {4, 8, 11, 15}) h.pad_off(p); h.wait(0.8); }); h.dial(0, 0, "0"); h.calm(); sound_view();
// Nobody wrote this down: a small idea, bent every time it comes back. The .5s are between the beats, and the gaps are for the others
const std::vector<Note> talk1 = {{1, 1, {8, 13}, 0.8, 100}, {1, 2.5, {8, 13}, 0.8, 92}, {1, 4, {7, 13}, 0.45, 96}, {1, 4.5, {6, 11}, 0.9, 90}, {1, 5.5, {4, 8}, 2.4, 94, 30}, {1, 9.5, {13}, 0.45, 88}, {1, 10, {15}, 0.45, 94}, {1, 10.5, {16}, 2.4, 108, 80},
  {2, 5, {11}, 0.45, 84}, {2, 5.5, {12}, 0.45, 86}, {2, 6, {13}, 1.4, 98, 40}, {2, 7.5, {11}, 0.45, 88}, {2, 8, {8}, 0.45, 84}, {2, 8.5, {7}, 0.45, 86}, {2, 9, {6}, 0.45, 82}, {2, 9.5, {4}, 0.9, 80}, {2, 10.5, {1}, 2.2, 86, -40},
  {3, 2, {1}, 0.45, 76}, {3, 2.5, {4}, 0.45, 80}, {3, 3, {8}, 0.45, 86}, {3, 3.5, {9}, 0.45, 90}, {3, 4, {13}, 0.45, 94}, {3, 4.5, {15}, 0.45, 98}, {3, 5, {16}, 3.4, 110, 90}, {3, 9, {15}, 0.9, 94}, {3, 10, {11}, 0.45, 86}, {3, 10.5, {13}, 2, 92, -50},
  {4, 1.5, {9, 12}, 1.4, 92}, {4, 3.5, {8, 12, 14}, 2.9, 98, 60}, {4, 9, {8}, 0.45, 80}, {4, 9.5, {9}, 0.45, 84}, {4, 10, {12}, 0.45, 90}, {4, 10.5, {14}, 0.45, 94}, {4, 11, {15}, 0.45, 98}, {4, 11.5, {16}, 0.9, 102}, {4, 12.5, {12}, 0.4, 88}};
play_in(3, talk1, 4, 0.05, 0.035, true, "played", "capture-ask", "captured"); steps_view(); h.shot("tune"); sound_view();
h.record("5-tune", 6);
// 4. a vibraphone that only answers, and a chain of its own
on_track(4); h.press(Button::Sample); h.pad(1); sound("KEYS", "ELECTRIC PIANO"); h.press(Button::B3); h.wait(0.3); h.choose("LATTICE"); h.calm(); preset("VIBRAPHONE", "vibes"); octave(1);
const std::vector<Note> answers = {{2, 1.5, {16}, 0.5, 66}, {2, 2, {15}, 0.5, 60}, {2, 2.5, {11}, 2, 64}, {3, 6, {3, 8}, 2, 52}, {3, 12, {9}, 0.5, 60}, {4, 1, {12}, 2, 62}, {4, 6.5, {12}, 0.5, 62}, {4, 7, {15}, 0.5, 66}, {4, 7.5, {14}, 2, 70}};
play_in(4, answers, 4, 0.03, 0.04, true); steps_view(); h.shot("answers"); sound_view();
h.press(Button::KnobFx); h.calm(); h.clicks(-8); h.press(Button::B3); h.calm(); h.choose("LATE NIGHT", false); h.wait(0.3); h.shot("chain-again"); h.press(Button::EncoderPush); h.calm();
to_effect("TAPE DLY"); preset("CLEAN HEAD"); h.press(Button::B1); h.calm(); to_effect("WOW"); preset("NEW TAPE"); h.calm(); h.shot("four"); sound_view(); to_page("EQ"); h.dial(1, 0, "250"); h.calm(); sound_view();
// 5. balance: the organ in front
mix_view(); level(1, "2"); level(2, "-7"); level(3, "4"); level(4, "-4"); h.dial(0, 1, "30"); on_track(3); h.dial(0, 1, "-10"); h.press(Button::Play); h.wait(4); h.shot("mix"); h.press(Button::Stop);
h.press(Button::B2); h.press(Button::B3); h.calm(); h.choose("WARM", false); h.wait(0.2); h.press(Button::EncoderPush); h.calm(); h.dial(0, 0, "5"); h.dial(0, 1, "5"); h.dial(0, 2, "0"); h.calm(); sound_view();
h.record("6-all", 12);
int here = 1;
auto go = [&](int from, int to) { scenes(); if (from != here) { h.pad(from); h.calm(); } h.pad(to); h.calm(); here = to; };  // a scene that isn't there yet starts as a copy
auto silent = [&](int t) { on_track(t); h.with(Button::Erase, Button::Seq); h.calm(); };
auto bars_organ = [&](const char* name) { on_track(3); h.press(Button::Sample); h.calm(); preset(name); h.dial(1, 2, "0"); h.calm(); };
// 6. the second half of it: an octave up at last, and into the F minor
go(1, 2);
play_in(1, drums(4, [](int bar) { return bar == 4 ? 0.45f : 0.55f; }, 48), 4, 0.0, 0.024);
play_in(2, bass({Cm, Db, Fm, Home}, 0.6), 4, 0.02, 0.016);
on_track(3); octave(1);
play_in(3, {{1, 1.5, {8}, 3.4, 100, 80}, {1, 6, {4}, 0.45, 80}, {1, 6.5, {6}, 0.45, 84}, {1, 7, {7}, 0.45, 88}, {1, 7.5, {8}, 0.45, 90}, {1, 8, {11}, 0.45, 94}, {1, 8.5, {13}, 2.6, 106, 80}, {1, 12, {11}, 0.9, 86},
  {2, 1, {14}, 0.9, 100}, {2, 2, {13}, 0.45, 94}, {2, 2.5, {9}, 0.45, 88}, {2, 3, {6}, 0.45, 84}, {2, 3.5, {9}, 0.45, 88}, {2, 4, {13}, 1.8, 98, 40}, {2, 9, {6}, 0.45, 82}, {2, 9.5, {4}, 0.45, 80}, {2, 10, {2, 6, 9}, 2.4, 92, 50},
  {3, 1.5, {9}, 0.45, 86}, {3, 2, {13}, 0.45, 92}, {3, 2.5, {16}, 0.9, 102}, {3, 3.5, {15}, 0.45, 96}, {3, 4, {13}, 0.45, 92}, {3, 4.5, {11}, 0.45, 88}, {3, 5, {9}, 1.4, 90}, {3, 7, {12}, 0.9, 98}, {3, 8.5, {15}, 0.45, 96}, {3, 9, {14}, 0.45, 94}, {3, 9.5, {12}, 0.45, 90}, {3, 10, {9}, 0.45, 88}, {3, 10.5, {8}, 0.45, 86}, {3, 11, {6}, 0.45, 84}, {3, 11.5, {3}, 0.9, 82},
  {4, 1, {4, 8, 13}, 2.8, 106, 60}}, 4, 0.05, 0.035, true);
play_in(4, {{1, 5, {11}, 0.5, 60}, {1, 5.5, {15}, 1, 66}, {2, 6, {13}, 0.5, 64}, {2, 6.5, {16}, 0.5, 60}, {2, 7, {9}, 2, 62}, {3, 6.5, {9}, 1, 54}, {4, 2, {3, 8}, 2, 66}}, 4, 0.03, 0.04, true);
// 7. the first time round: low, and hardly any drums
go(1, 3); silent(4); on_track(3); octave(0);
play_in(1, drums(4, [](int bar) { return 0.3f + 0.02f * static_cast<float>(bar); }, 48), 4, 0.0, 0.03);
play_in(2, bass({Cm, Cm, Ab, G}, 0.15), 4, 0.03, 0.02);
play_in(3, {{1, 1, {13}, 2.4, 92, 50}, {1, 4.5, {11}, 0.45, 80}, {1, 5, {8}, 1.8, 86}, {1, 8, {7}, 0.45, 80}, {1, 8.5, {6}, 0.45, 78}, {1, 9, {4}, 1.4, 80}, {1, 11, {1}, 1.7, 82, -30},
  {2, 4, {4}, 0.45, 74}, {2, 4.5, {6}, 0.45, 78}, {2, 5, {7}, 0.45, 82}, {2, 5.5, {8}, 2.4, 90, 40}, {2, 9.5, {11}, 0.45, 84}, {2, 10, {8}, 0.45, 80}, {2, 10.5, {13}, 2.4, 94, 50},
  {3, 1.5, {15}, 1.8, 98, 30}, {3, 4, {13}, 0.45, 88}, {3, 4.5, {11}, 0.45, 84}, {3, 5, {8}, 0.45, 80}, {3, 5.5, {9}, 3, 88, -40}, {3, 10, {16}, 0.45, 96}, {3, 10.5, {15}, 0.45, 92}, {3, 11, {13}, 0.45, 88}, {3, 11.5, {11}, 0.45, 84}, {3, 12, {9}, 0.45, 82}, {3, 12.5, {8}, 0.45, 80},
  {4, 1.5, {12}, 1.4, 90}, {4, 3.5, {15}, 1.8, 98, 40}, {4, 6, {12}, 0.45, 86}, {4, 6.5, {9}, 0.45, 82}, {4, 7, {8}, 3, 84, -50}}, 4, 0.06, 0.04, true);
go(3, 4);
play_in(1, drums(4, [](int) { return 0.38f; }, 48), 4, 0.0, 0.03);
play_in(2, bass({Cm, Db, Fm, Home}, 0.3), 4, 0.03, 0.02);
play_in(3, {{1, 1, {4, 8}, 0.7, 86}, {1, 2.5, {4, 8}, 0.7, 80}, {1, 5, {8}, 0.45, 82}, {1, 5.5, {11}, 0.45, 86}, {1, 6, {13}, 0.45, 92}, {1, 6.5, {16}, 2.8, 104, 80}, {1, 10, {15}, 0.45, 92}, {1, 10.5, {13}, 0.45, 88}, {1, 11, {11}, 0.45, 84}, {1, 11.5, {8}, 0.45, 80}, {1, 12, {7}, 0.45, 80}, {1, 12.5, {6}, 0.45, 78},
  {2, 1.5, {9}, 1.8, 90, 40}, {2, 4, {13}, 0.45, 90}, {2, 4.5, {9}, 0.45, 84}, {2, 5, {6}, 0.45, 80}, {2, 5.5, {2}, 2, 80, -30}, {2, 9.5, {4}, 0.45, 78}, {2, 10, {6}, 0.45, 82}, {2, 10.5, {9}, 2.2, 90, 40},
  {3, 1.5, {8}, 0.9, 88}, {3, 3, {9}, 0.45, 86}, {3, 3.5, {13}, 0.45, 92}, {3, 4, {16}, 0.9, 100}, {3, 5, {15}, 0.45, 94}, {3, 5.5, {13}, 0.45, 90}, {3, 6, {9}, 0.9, 86}, {3, 7.5, {12}, 1, 92}, {3, 9, {14}, 0.45, 92}, {3, 9.5, {12}, 0.45, 88}, {3, 10, {9}, 0.45, 84}, {3, 10.5, {8}, 1.6, 84},
  {4, 1, {4}, 1.4, 84}, {4, 3, {1, 4, 8}, 3.4, 90, -50}, {4, 10.5, {8}, 0.45, 80}, {4, 11, {11}, 0.45, 84}, {4, 11.5, {12}, 0.45, 88}, {4, 12, {13}, 0.9, 92}}, 4, 0.06, 0.04, true);
// the beginning: the organ on its own, low down, feeling for it. Somebody picks up a shaker
go(3, 5); silent(4);
play_in(1, drums(4, [](int bar) { return bar == 1 ? 0.08f : bar == 2 ? 0.14f : 0.22f; }, 48), 4, 0.0, 0.04);
play_in(2, {{4, 1, {8}, 5, 76, 40}}, 4, 0.05, 0.02);
play_in(3, {{1, 1, {1, 8}, 5.6, 70, -35}, {1, 8.5, {8}, 0.45, 72}, {1, 9, {11}, 0.45, 78}, {1, 9.5, {13}, 2.8, 88, 50},
  {2, 1.5, {7}, 0.45, 76}, {2, 2, {8}, 2.4, 82, 20}, {2, 5.5, {6}, 0.45, 74}, {2, 6, {4}, 0.45, 72}, {2, 6.5, {6}, 0.45, 72}, {2, 7, {3}, 0.45, 70}, {2, 7.5, {1}, 4, 74, -40},
  {3, 1, {4, 9}, 3, 78, 20}, {3, 5.5, {8}, 0.45, 76}, {3, 6, {11}, 0.45, 80}, {3, 6.5, {13}, 0.45, 84}, {3, 7, {15}, 1.9, 94, 50}, {3, 9.5, {13}, 0.45, 86}, {3, 10, {11}, 0.45, 82}, {3, 10.5, {9}, 0.45, 80}, {3, 11, {8}, 1.6, 80},
  {4, 1.5, {3, 8, 12}, 4, 84, -50}, {4, 11, {8}, 0.45, 80}, {4, 11.5, {11}, 0.45, 86}, {4, 12, {12}, 0.9, 92}}, 4, 0.06, 0.06, true);
mix_view(); level(3, "-1"); sound_view(); h.shot("intro"); h.record("7-beginning", 6);
// 8. the climb. It gets louder for seven bars, and then it stops
go(1, 6); silent(4); bars_organ("SHOUT"); octave(0);
{
  auto d = drums(4, [](int bar) { return 0.5f + 0.08f * static_cast<float>(bar); }, 48);
  play_in(1, d, 4, 0.0, 0.03);
}
play_in(2, bass({Cm, Cm, Ab, G}, 1), 4, 0.01, 0.014);
play_in(3, {{1, 1, {8}, 0.45, 90}, {1, 1.5, {11}, 0.45, 92}, {1, 2, {13}, 0.45, 96}, {1, 2.5, {16}, 1.4, 104, 40}, {1, 4.5, {13}, 0.45, 92}, {1, 5, {11}, 0.45, 90}, {1, 5.5, {13}, 0.45, 92}, {1, 6, {8}, 0.9, 88}, {1, 8, {7}, 0.45, 86}, {1, 8.5, {8}, 0.45, 88}, {1, 9, {11}, 0.45, 92}, {1, 9.5, {8}, 0.45, 88}, {1, 10, {7}, 0.45, 86}, {1, 10.5, {6}, 0.45, 84}, {1, 11, {4}, 0.45, 84}, {1, 11.5, {1}, 0.9, 82},
  {2, 1.5, {13}, 0.45, 94}, {2, 2, {13}, 0.45, 90}, {2, 2.5, {13}, 0.9, 98}, {2, 4, {16}, 0.45, 100}, {2, 4.5, {13}, 0.45, 94}, {2, 5, {11}, 0.45, 90}, {2, 5.5, {8}, 1.8, 92, 40}, {2, 9, {8, 13}, 0.7, 96}, {2, 10.5, {8, 13}, 0.7, 98}, {2, 12, {8, 15}, 0.9, 102},
  {3, 1, {9, 16}, 2.4, 108, 70}, {3, 4, {15}, 0.45, 96}, {3, 4.5, {16}, 0.45, 98}, {3, 5, {15}, 0.45, 96}, {3, 5.5, {13}, 0.45, 92}, {3, 6, {11}, 0.45, 90}, {3, 6.5, {9}, 0.45, 88}, {3, 7, {8}, 0.45, 86}, {3, 7.5, {9}, 0.45, 88}, {3, 8, {13}, 0.45, 94}, {3, 8.5, {15}, 0.45, 98}, {3, 9, {16}, 0.45, 102}, {3, 9.5, {13}, 0.45, 94}, {3, 10, {15}, 0.45, 98}, {3, 10.5, {11}, 0.45, 92}, {3, 11, {13}, 1.6, 96, 40},
  {4, 1, {9, 12}, 1.4, 100, 40}, {4, 3, {9, 12}, 0.7, 98}, {4, 4.5, {9, 15}, 0.7, 104}, {4, 6, {9, 16}, 1.4, 108, 60}, {4, 8, {15}, 0.45, 98}, {4, 8.5, {12}, 0.45, 94}, {4, 9, {9}, 0.45, 90}, {4, 9.5, {12}, 0.45, 94}, {4, 10, {15}, 0.45, 98}, {4, 10.5, {12}, 0.45, 96}, {4, 11, {15}, 0.45, 100}, {4, 11.5, {16}, 1.2, 108, 60}}, 4, 0.03, 0.025, true);
steps_view(); h.shot("solo"); sound_view();
go(6, 7); on_track(3); octave(1);
{
  auto d = drums(4, [](int bar) { return 0.8f + 0.08f * static_cast<float>(bar); }, 24);
  for (int k = 7; k <= 12; ++k) d.push_back({2, static_cast<double>(k), {3}, 0.5, 40 + k * 5});
  for (int k = 1; k <= 12; ++k) { d.push_back({3, static_cast<double>(k), {k % 3 == 1 ? 2 : 3}, 0.5, 58 + k * 5}); if (k % 3 == 1) d.push_back({3, static_cast<double>(k), {1}, 0.5, 80 + k * 3}); d.push_back({3, static_cast<double>(k), {8}, 0.5, 70 + k * 3}); }
  for (int p : {1, 2, 6}) d.push_back({4, 1, {p}, 0.5, 122});
  play_in(1, d, 4, 0.0, 0.018);
  auto b = bass({Cm, Db}, 1);
  for (int k = 1; k <= 6; ++k) b.push_back({3, static_cast<double>(k), {6}, 0.8, 84 + k * 4});
  for (int k = 7; k <= 12; ++k) b.push_back({3, static_cast<double>(k), {8}, 0.8, 90 + k * 3});
  b.push_back({4, 1, {13}, 0.8, 122});
  play_in(2, b, 4, 0.01, 0.012);
  std::vector<Note> o = {{1, 1, {13}, 11.4, 110, 110}};
  for (int k = 0; k < 22; ++k) if (k % 7 != 6) o.push_back({1, 1 + k * 0.5, {std::vector<int>{4, 8, 11, 8, 7, 8}[static_cast<size_t>(k % 6)]}, 0.45, 82 + k});
  add(o, {{2, 1, {6, 9, 13}, 5, 108, 90}, {2, 6.5, {13}, 0.45, 96}, {2, 7, {14}, 0.45, 98}, {2, 7.5, {13}, 0.45, 96}, {2, 8, {9}, 0.45, 92}, {2, 8.5, {13}, 0.45, 98}, {2, 9, {14}, 0.45, 100}, {2, 9.5, {16}, 0.45, 104}, {2, 10, {6, 9, 13, 16}, 2.8, 112, 100}});
  for (int k : {1, 2, 3}) o.push_back({3, static_cast<double>(k), {6, 9, 13}, 0.8, 100 + k * 3});
  add(o, {{3, 4, {6, 9, 15}, 2.6, 114, 90}});
  for (int k : {7, 8, 9}) o.push_back({3, static_cast<double>(k), {6, 9, 12, 15}, 0.8, 106 + k});
  for (int k : {10, 11, 12}) o.push_back({3, static_cast<double>(k), {6, 9, 12, 16}, 0.8, 112 + k});
  add(o, {{4, 1, {4, 8, 13, 16}, 0.9, 127}});
  play_in(3, o, 4, 0.02, 0.014, true);
}
// the speaker, by hand: recorded while it plays
on_track(3); h.with(Button::Seq, Button::KnobFx); h.calm(); for (int k = 0; k < 6 && h.app.model().device.find("ROTARY") == std::string::npos; ++k) h.press(Button::B2); h.now("speaker"); h.turn(0, 2); h.turn(0, 0);
h.press(Button::SeqRecord); h.down(Button::Play); h.up(Button::Play);
while (h.e.beat() < 1.5) h.wait(0.01);
h.turn(0, 127); while (h.e.beat() < 14) h.wait(0.01); h.shot("spinning"); while (h.e.beat() < 19.5) h.wait(0.01);
h.turn(0, 0); while (h.e.beat() < 23.5) h.wait(0.01);
h.press(Button::Stop); if (h.e.seq_rec) h.press(Button::SeqRecord); h.calm(); sound_view();
mix_view(); level(1, "-5"); level(2, "-11"); level(3, "1"); sound_view();
h.record("8-climb", 6);
// 9. after the silence: hardly anything
go(1, 8); on_track(4); octave(1);
play_in(1, drums(4, [](int bar) { return bar == 1 ? 0.12f : 0.24f; }, 48), 4, 0.0, 0.04);
play_in(2, {{1, 1, {13}, 10, 80, 50}, {3, 1, {9}, 10, 82, 50}, {4, 1, {8}, 6, 80, 40}}, 4, 0.03, 0.02);
on_track(3); octave(0);
play_in(3, {{3, 6, {1, 4, 9}, 6, 70, -30}, {4, 5, {3, 6, 12}, 5, 72, -30}, {4, 11, {8}, 0.45, 78}, {4, 11.5, {11}, 0.45, 82}, {4, 12, {12}, 0.9, 86}}, 4, 0.05, 0.03, true);
on_track(4); octave(1);
play_in(4, {{1, 1, {4, 11}, 4, 74}, {1, 5.5, {13}, 0.5, 70}, {1, 6, {15}, 0.5, 74}, {1, 6.5, {11}, 3, 72}, {2, 1, {8}, 2.5, 80}, {2, 3.5, {7}, 0.5, 66}, {2, 4, {8}, 3, 72}, {2, 9, {4}, 0.5, 62}, {2, 9.5, {6}, 0.5, 66}, {2, 10, {8}, 2, 72}, {3, 1, {3, 9}, 4, 74}, {3, 11, {13}, 0.5, 74}, {3, 11.5, {15}, 1.5, 80}, {4, 2, {6, 12}, 3, 76}}, 4, 0.05, 0.045, true);
mix_view(); level(4, "-1"); sound_view(); h.shot("quiet");
h.record("9-quiet", 6);
// 10. the last time round: what's left of the idea
go(3, 9); on_track(3); octave(0);
play_in(1, drums(4, [](int) { return 0.42f; }, 48), 4, 0.0, 0.028);
play_in(2, bass({Cm, Cm, Ab, G}, 0.5), 4, 0.03, 0.018);
play_in(3, {{1, 1, {8, 13}, 1.4, 96, 30}, {1, 4, {7, 13}, 0.45, 90}, {1, 4.5, {6, 11}, 0.9, 88}, {1, 6, {4, 8}, 2.4, 88}, {1, 11, {4}, 0.45, 78}, {1, 11.5, {6}, 0.45, 82}, {1, 12, {7}, 0.45, 84}, {1, 12.5, {8}, 1.4, 90},
  {2, 3, {11}, 0.45, 88}, {2, 3.5, {13}, 0.45, 92}, {2, 4, {16}, 1.8, 104, 60}, {2, 6.5, {13}, 0.45, 90}, {2, 7, {11}, 0.9, 86}, {2, 8.5, {8}, 3, 86, -40},
  {3, 2.5, {9}, 0.45, 82}, {3, 3, {13}, 0.45, 88}, {3, 3.5, {15}, 2.8, 98, 60}, {3, 7.5, {11}, 0.45, 86}, {3, 8, {9}, 0.45, 82}, {3, 8.5, {8}, 0.45, 80}, {3, 9, {4}, 2, 80},
  {4, 1.5, {3, 9, 12}, 1.4, 90}, {4, 5, {3, 8, 12}, 2.4, 90, 30}, {4, 10, {15}, 0.45, 94}, {4, 10.5, {12}, 0.45, 88}, {4, 11, {9}, 0.45, 84}, {4, 11.5, {8}, 1.2, 82}}, 4, 0.07, 0.045, true);
go(9, 10);
play_in(1, drums(4, [](int bar) { return bar < 3 ? 0.36f : 0.26f; }, 48), 4, 0.0, 0.03);
play_in(2, bass({Cm, Db, Fm, Home}, 0.2), 4, 0.04, 0.02);
play_in(3, {{1, 2.5, {13}, 0.45, 88}, {1, 3, {11}, 0.45, 84}, {1, 3.5, {8}, 2.4, 86, 30}, {1, 9, {7}, 0.45, 80}, {1, 9.5, {8}, 2.8, 84, -30},
  {2, 1.5, {6, 9}, 2.4, 86, 30}, {2, 7, {9}, 0.45, 80}, {2, 7.5, {6}, 0.45, 78}, {2, 8, {2}, 3, 78, -30},
  {3, 1.5, {4, 8}, 2, 82}, {3, 5, {9}, 0.45, 82}, {3, 5.5, {8}, 0.9, 80}, {3, 7.5, {3, 6, 12}, 4, 86, -40}, {4, 2, {1, 4, 8}, 6, 80, -50}}, 4, 0.08, 0.05, true);
// 11. the end: they leave one at a time
go(10, 11);
play_in(1, drums(4, [](int bar) { return bar == 1 ? 0.24f : bar == 2 ? 0.17f : bar == 3 ? 0.08f : 0.0f; }, 31), 4, 0.0, 0.04);
play_in(2, {{1, 1, {13}, 10, 84, 40}, {2, 1, {9}, 8, 78, 30}, {3, 8, {13}, 5, 72, 20}}, 4, 0.04, 0.02);
play_in(3, {{1, 1.5, {8}, 0.45, 82}, {1, 2, {11}, 0.45, 84}, {1, 2.5, {13}, 5, 92, -40}, {2, 5, {7}, 0.45, 78}, {2, 5.5, {8}, 1.8, 80}, {2, 8.5, {6}, 0.45, 76}, {2, 9, {4}, 0.45, 74}, {2, 9.5, {1}, 3, 76, -30}, {3, 2, {4, 9, 13}, 4.5, 80, -30}, {3, 8, {1, 4, 11, 15}, 16, 80, -30}}, 4, 0.06, 0.05, true);
silent(4);
// and the last chord goes away by itself: the organ's own LEVEL, turned down by hand while it records
on_track(3); sound_view();
int fades = -1;
for (int k = 0; k < 8 && fades < 0; ++k) { const auto m = h.app.model(); for (int q = 0; q < 6; ++q) if (m.rows[static_cast<size_t>(q / 3)][static_cast<size_t>(q % 3)].label == "LEVEL") fades = q; if (fades < 0) { h.press(Button::B2); h.calm(); } }
if (fades < 0) { std::printf("  !! NO LEVEL\n"); fades = 0; }
h.dial(fades / 3, fades % 3, "0.0");
h.press(Button::SeqRecord); h.down(Button::Play); h.up(Button::Play);
while (h.e.beat() < 16.8) h.wait(0.005);
if (fades > 2) h.down(Button::Shift);
for (const int from = h.knob[static_cast<size_t>(fades % 3)]; h.e.beat() < 23.6;) {  // slowly at first
  const double u = std::clamp((h.e.beat() - 16.8) / 6.4, 0.0, 1.0);
  h.turn(fades % 3, static_cast<int>(from * (1 - std::pow(u, 1.25)))); h.wait(0.01);
}
h.shot("fading"); if (fades > 2) h.up(Button::Shift);
while (h.e.beat() < 23.9) h.wait(0.005);
h.press(Button::Stop); if (h.e.seq_rec) h.press(Button::SeqRecord); h.calm(); h.dial(fades / 3, fades % 3, "0.0"); h.calm(); sound_view();  // the steps have the fade, and everything before it is as loud as it was
h.shot("ending"); h.record("10-ending", 6);
// 12. the song
scenes(); h.press(Button::B1); h.dial(0, 0, "6"); for (int k : {5, 3, 4, 1, 2, 6, 7, 8, 9, 10, 11}) h.pad(k); h.calm(); h.shot("song"); h.press(Button::B1); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("PROJECT"); h.calm(); h.press(Button::EncoderPush); h.calm(); spell("BLUE MAGPIE"); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("EXPORT THE SONG"); h.calm(); h.choose("JUST THE MIX", false); h.press(Button::EncoderPush);
for (int k = 0; k < 30000 && h.app.overlay().find("SAVED") == std::string::npos; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); h.wait(0.05); }
for (const auto& f : std::filesystem::directory_iterator(out / "sd/MAGPIE/samples")) if (f.path().extension() == ".wav") std::filesystem::copy_file(f.path(), out / "11-whole-song.wav", std::filesystem::copy_options::overwrite_existing);
// the organ, a step at a time, on a unit of its own
{
  static constexpr const char* kStart = "voices 8\nchoice AT 2ND, 3RD start 3RD\n";
  const std::string own = "wheels = (sine(note * 0.5) + sine(note * 1.5) + sine(note)) / 1.5\n";
  const std::vector<std::pair<const char*, std::string>> stages = {
    {"31-one-wheel", std::string("name ORGAN 1\n") + kStart + "out = sine(note) * 0.5 * envelope(6, 100, 100, 55)\n"},
    {"32-three-bars", std::string("name ORGAN 2\n") + kStart + own + "out = wheels * 0.4 * envelope(6, 100, 100, 55)\n"},
    {"33-pluck", std::string("name ORGAN 3\n") + kStart + own + "away = 0.001 ^ (age * 1000 / 220)\nout = (wheels * 0.4 + sine(note * 3) * away * 0.5) * envelope(6, 100, 100, 55)\n"},
    {"34-rough-chord", std::string("name ORGAN 4\n") + kStart + own + "out = soft(wheels * 0.7) * envelope(6, 100, 100, 55)\n"}};
  Hands lab(out);
  { auto g = lab.e.lock(); lab.e.replace(0, 0, "empty"); }
  lab.wait(1);
  auto line = [&] { for (int p : {8, 11, 13, 16, 15, 11, 13}) { lab.pad_on(p, 100); lab.wait(p == 16 ? 0.5 : 0.22); lab.pad_off(p); lab.wait(0.05); } lab.wait(0.6); };
  auto chord = [&] { for (int p : {5, 10, 11, 15}) lab.pad_on(p, 100); lab.wait(2.6); for (int p : {5, 10, 11, 15}) lab.pad_off(p); lab.wait(0.6); };
  bool first = true;
  for (const auto& [name, text] : stages) {
    const auto wrong = lab.app.try_module(std::string(name).substr(3) + ".syn", text); if (!wrong.empty()) std::printf("  !! %s: %s\n", name, wrong.c_str());
    lab.wait(0.5);
    if (first) { lab.press(Button::Levels16); lab.dial(0, 0, "C"); lab.dial(0, 1, "CHROM"); lab.press(Button::Sample); first = false; }
    if (std::string_view(name).ends_with("chord")) lab.take(name, chord); else lab.take(name, line);
  }
  { auto g = lab.e.lock(); lab.e.replace(0, 0, "tonewheel.syn"); }
  lab.wait(0.5); lab.take("36-smooth-chord", chord);
}
