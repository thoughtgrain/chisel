// the third song: a twelve-bar jazz blues in C, with a walking bass and an organ from a text file
// A step is an eighth note here: 140 to the minute at half speed, so twelve bars are 96 steps.
auto to_track = track;
auto on_track = [&](int t) { if (h.app.model().view == "SCENES") h.press(Button::Sample); to_track(t); };  // in SCENES, PAD BANK is the next sixteen scenes
auto steps_view = [&] { for (int k = 0; k < 3 && h.app.model().view.find("STEP") == std::string::npos; ++k) h.press(Button::Seq); h.calm(); };
auto scenes = [&] { for (int k = 0; k < 3 && h.app.model().view != "SCENES"; ++k) h.press(Button::Seq); h.calm(); };
auto mix_view = [&] { h.press(Button::Mute); for (int k = 0; k < 4 && h.app.model().view != "MIX"; ++k) h.press(Button::B1); h.calm(); };
auto mute = [&](std::vector<int> ts) { mix_view(); for (int t : ts) { on_track(t); h.press(Button::B3); h.calm(); } };
auto level = [&](int t, const char* db) { on_track(t); h.dial(0, 0, db); };
auto step = [](int bar, int eighth) { return (bar - 1) * 8 + eighth; };
auto first_page = [&] { for (int k = 0; k < 7; ++k) h.press(Button::Minus); };
auto feel = [&](int t) { on_track(t); scenes(); h.dial(0, 1, "1/2X"); h.dial(0, 2, "64"); };  // eighths, swung
auto recording = [&](std::vector<Hit> hits, bool grown = false) { steps_view(); if (!grown) for (int k = 0; k < 10; ++k) h.press(Button::Plus); first_page(); h.press(Button::SeqRecord); h.calm(); write(hits, 96); h.press(Button::SeqRecord); h.calm(); first_page(); h.calm(); };
auto octave = [&](int by) { h.press(Button::Levels16); h.calm(); h.dial(0, 0, "C"); h.dial(0, 1, "CHROM"); h.calm(); for (int k = 0; k < std::abs(by); ++k) h.press(by < 0 ? Button::B1 : Button::B2); h.calm(); };
auto spell = [&](const std::string& name, const char* shot = nullptr) {  // letter by letter: turn, push
  const std::string all = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ";
  for (size_t i = 0; i < name.size(); ++i) { const int at = static_cast<int>(all.find(name[i])); if (at > 20) h.clicks(at - static_cast<int>(all.size())); else h.clicks(at + 1); if (shot && i + 2 == name.size()) h.shot(shot); if (i + 1 < name.size()) h.press(Button::EncoderPush); }
  h.press(Button::B3); h.wait(0.3);
};
// Playing along, with nothing recording. Each note at its own time, swung like the band.
struct Note { int bar; double eighth; std::vector<int> pads; double len; int vel; int lean; };
auto live = [&](std::vector<Note> notes, const char* shot = nullptr) {
  struct Do { double at; int kind; int pad; int v; };
  std::vector<Do> todo;
  auto when = [](int bar, double eighth) { const double k = (bar - 1) * 8 + eighth - 1; const auto whole = static_cast<long>(std::floor(k)); return (static_cast<double>(whole) + (whole % 2 ? 0.28 : 0)) * 0.5 + (k - static_cast<double>(whole)) * 0.5; };
  int late = 0;
  for (const auto& n : notes) {
    const double at = when(n.bar, n.eighth) + 0.012 * (late++ % 3), off = when(n.bar, n.eighth + n.len) - 0.06;
    for (int p : n.pads) { todo.push_back({at, 1, p, n.vel}); todo.push_back({off, 0, p, 0}); }
    if (n.lean) for (double b = at + 0.2; b < off; b += 0.08) { const double f = (b - at) / (off - at); for (int p : n.pads) todo.push_back({b, 2, p, static_cast<int>(n.lean * std::min(1.0, f * 1.4))}); }
  }
  std::stable_sort(todo.begin(), todo.end(), [](const Do& a, const Do& b) { return a.at < b.at; });
  h.down(Button::Play); h.up(Button::Play);
  for (const auto& d : todo) {
    while (h.e.beat() < d.at) h.wait(0.002);
    if (d.kind == 1) { h.pad_on(d.pad, d.v); ++h.presses; }
    if (d.kind == 0) h.pad_off(d.pad);
    if (d.kind == 2) h.feed({0xA9, surface::kPadNotes[static_cast<size_t>(d.pad - 1)], static_cast<uint8_t>(std::clamp(d.v, 1, 127))});
  }
  h.wait(0.2);
  if (shot) h.shot(shot);
};
const std::vector<int> C13 = {5, 10, 11, 15}, F9 = {4, 8, 10, 13}, Fdim = {4, 7, 10, 13}, A7 = {2, 5, 8, 11}, Dm9 = {3, 6, 10, 13}, G13 = {6, 10, 12, 15}, G7b9 = {6, 9, 12, 15};

// 1. brushes
h.with(Button::Erase, Button::Seq); h.calm();
h.down(Button::TapTempo); h.clicks(static_cast<int>(std::lround(140 - h.e.bpm()))); h.up(Button::TapTempo); h.calm();
h.press(Button::Sample); h.press(Button::B3); h.wait(0.3); sound("KITS", "BRUSH TRIO", "kits");
feel(1); h.shot("half-speed");
{
  std::vector<Hit> d;
  for (int bar = 1; bar <= 12; ++bar) {
    const bool turn = bar == 12, four = bar % 4 == 0;
    const std::vector<std::array<int, 3>> says = {{1, 6, 88}, {3, 6, 70}, {4, 6, 58}, {5, 6, 86}, {7, 6, 70}, {8, 6, 60}, {1, 1, bar % 4 == 1 ? 84 : 54}, {5, 1, 50}, {3, 5, 74}, {7, 5, 78},
      {bar % 2 ? 4 : 6, 2, 48}, {bar % 3 == 0 ? 8 : 2, 2, 40}};
    for (const auto& x : says) if (!(turn && x[0] > 4 && x[1] != 5)) d.push_back({step(bar, x[0]), {x[1]}, 1, x[2], 0, nullptr});
    if (four && !turn) { d.push_back({step(bar, 7), {4}, 1, 84, 0, nullptr}); d.push_back({step(bar, 8), {2}, 1, 76, 0, nullptr}); }
    if (turn) for (auto [e, p, v] : {std::array{5, 2, 78}, {6, 2, 60}, {7, 3, 88}, {8, 3, 96}}) d.push_back({step(bar, e), {p}, 1, v, 0, nullptr});
  }
  std::stable_sort(d.begin(), d.end(), [](const Hit& a, const Hit& b) { return a.step < b.step; });
  recording(d);
}
h.down(Button::Sample); h.pad(6); h.up(Button::Sample); h.calm(); h.shot("brushes");
h.press(Button::Sample); h.calm(); h.pad(1); to_page("EQ"); h.dial(1, 0, "50"); h.dial(0, 1, "-3"); h.dial(1, 1, "350"); h.calm(); h.press(Button::Sample);
h.record("1-brushes", 8);
// 2. a bass that walks
on_track(2); h.press(Button::Sample); h.pad(1); sound("BASSES", "WOODEN BASS", "basses");
octave(-1); h.press(Button::Levels16); if (h.app.model().view != "SOUND") h.press(Button::Sample); h.calm();
feel(2); on_track(2); h.press(Button::Levels16); h.calm();
{
  const int walk[12][4] = {{1, 5, 8, 10}, {6, 10, 13, 12}, {13, 11, 8, 5}, {1, 3, 4, 5}, {6, 10, 13, 16}, {7, 10, 13, 16}, {13, 8, 5, 8}, {10, 8, 5, 2}, {3, 6, 10, 9}, {8, 12, 15, 12}, {1, 5, 10, 14}, {15, 13, 12, 8}};
  std::vector<Hit> b;
  for (int bar = 1; bar <= 12; ++bar) for (int q = 0; q < 4; ++q) {
    const bool skip = (q == 3 && (bar == 2 || bar == 8 || bar == 11)) || (q == 1 && (bar == 5 || bar == 10));
    b.push_back({step(bar, q * 2 + 1), {walk[bar - 1][q]}, skip ? 1 : 2, q == 0 ? 108 : q == 2 ? 98 : 104, 0, nullptr});
    if (skip) b.push_back({step(bar, q * 2 + 2), {walk[bar - 1][q]}, 1, 66, 0, nullptr});
  }
  recording(b);
}
h.shot("walking"); h.press(Button::Sample); h.calm(); to_page("EQ"); h.dial(0, 0, "2"); h.dial(1, 0, "40"); high_cut(3500); h.calm(); h.press(Button::Sample);
h.record("2-walking", 8);
// 3. the organ. First what's there, then the one from a file
on_track(3); h.press(Button::Sample); h.pad(1); sound("KEYS", "HOUSE ORGAN", "keys"); h.calm();
h.take("3-house-organ", [&] { for (int k = 0; k < 2; ++k) { for (int p : C13) h.pad_on(p, 96); h.wait(k ? 1.2 : 0.35); for (int p : C13) h.pad_off(p); h.wait(0.3); } h.wait(0.6); });
h.press(Button::B3); h.wait(0.3); h.choose("TONEWHEEL", false); h.wait(0.3); h.shot("engine"); h.press(Button::EncoderPush); h.calm(); h.shot("organ");
h.take("4-organ-now", [&] { for (int p : C13) h.pad_on(p, 96); h.wait(1.4); for (int p : C13) h.pad_off(p); h.wait(0.5); });
preset("FUNKY", "registrations"); h.press(Button::B2); h.calm(); h.shot("drawbars"); h.press(Button::B1); h.calm();
octave(1); feel(3); on_track(3); h.press(Button::Levels16); h.calm();
{
  std::vector<Hit> o;
  auto hit = [&](int bar, int e, const std::vector<int>& c, int len, int vel) { o.push_back({step(bar, e), c, len, vel, 0, nullptr}); };
  hit(1, 1, C13, 2, 84); hit(1, 4, C13, 1, 92); hit(2, 1, F9, 1, 80); hit(2, 4, F9, 2, 90); hit(3, 4, C13, 1, 88); hit(3, 7, C13, 1, 94); hit(4, 2, C13, 1, 84); hit(4, 5, C13, 2, 88);
  hit(5, 1, F9, 2, 88); hit(5, 4, F9, 1, 94); hit(6, 1, Fdim, 2, 84); hit(6, 4, Fdim, 1, 88); hit(6, 7, Fdim, 1, 92); hit(7, 4, C13, 1, 88); hit(7, 8, C13, 1, 94); hit(8, 2, A7, 1, 84); hit(8, 4, A7, 2, 92);
  hit(9, 1, Dm9, 2, 86); hit(9, 4, Dm9, 1, 92); hit(10, 1, G13, 1, 86); hit(10, 4, G13, 1, 92); hit(10, 7, G13, 1, 94); hit(11, 1, C13, 1, 90); hit(11, 4, A7, 2, 88); hit(12, 1, Dm9, 2, 86); hit(12, 4, G7b9, 1, 92); hit(12, 7, G7b9, 2, 98);
  recording(o);
}
h.shot("comping"); 
h.press(Button::KnobFx); h.calm(); to_effect("ROTARY"); h.shot("rotary"); h.calm();
h.take("35-speaker", [&] { for (int p : C13) h.pad_on(p, 100); h.wait(2.2); h.turn(0, 127); h.wait(3.6); h.turn(0, 0); h.wait(3); for (int p : C13) h.pad_off(p); h.wait(0.6); }); h.dial(0, 0, "0"); h.calm();
h.press(Button::Sample); h.calm(); to_page("EQ"); h.dial(1, 0, "180"); h.calm(); h.press(Button::Sample);
h.record("5-comping", 8);
// 4. a vibraphone, and a chain of its own
on_track(4); h.press(Button::Sample); h.pad(1); sound("KEYS", "ELECTRIC PIANO"); h.press(Button::B3); h.wait(0.3); h.choose("LATTICE"); h.calm(); preset("VIBRAPHONE", "vibes");
octave(1); feel(4); on_track(4); h.press(Button::Levels16); h.calm();
auto head = [&](bool ending) {
  std::vector<Hit> v;
  auto n = [&](int bar, int e, int p, int len, int vel) { v.push_back({step(bar, e), {p}, len, vel, 0, nullptr}); };
  for (int bar : {1, 3}) { n(bar, 2, 8, 1, 80); n(bar, 3, 10, 1, 88); n(bar, 4, 13, 2, 104); n(bar, 6, 16, 1, 98); n(bar, 7, 13, 1, 88); n(bar, 8, 10, 1, 84); }
  n(2, 1, 10, 2, 92); n(2, 4, 8, 1, 84); n(2, 5, 6, 3, 90);
  n(4, 1, 8, 3, 94); n(4, 5, 7, 1, 82); n(4, 6, 6, 1, 84); n(4, 7, 4, 1, 80); n(4, 8, 1, 1, 92);
  n(5, 2, 8, 1, 80); n(5, 3, 10, 1, 88); n(5, 4, 13, 2, 104); n(5, 6, 16, 1, 98); n(5, 7, 13, 1, 88); n(5, 8, 10, 1, 84);
  n(6, 1, 13, 1, 98); n(6, 2, 10, 1, 86); n(6, 3, 7, 2, 90); n(6, 5, 4, 3, 86);
  n(7, 1, 5, 1, 92); n(7, 2, 8, 1, 86); n(7, 3, 10, 1, 90); n(7, 4, 8, 3, 96);
  n(8, 2, 8, 1, 84); n(8, 3, 11, 1, 88); n(8, 4, 14, 2, 104); n(8, 6, 11, 1, 90); n(8, 7, 8, 1, 84); n(8, 8, 5, 1, 80);
  n(9, 1, 6, 1, 90); n(9, 2, 10, 1, 86); n(9, 3, 13, 1, 94); n(9, 4, 15, 3, 106); n(9, 8, 13, 1, 86);
  n(10, 1, 12, 2, 98); n(10, 4, 9, 1, 88); n(10, 5, 8, 1, 86); n(10, 6, 6, 1, 82); n(10, 7, 3, 1, 78); n(10, 8, 4, 1, 82);
  n(11, 1, 5, 1, 94); n(11, 2, 1, 1, 80); n(11, 4, 8, 2, 92);
  if (ending) { v.push_back({step(12, 1), {5, 11, 15}, 8, 96, 0, nullptr}); }
  return v;
};
recording(head(false)); h.shot("head");
h.press(Button::KnobFx); h.calm(); to_effect("DRIVE"); preset("WARMTH"); to_effect("WOW"); preset("NEW TAPE"); to_effect("ROOM"); preset("STUDIO"); h.calm(); h.shot("three");
h.clicks(-8); h.press(Button::B3); h.calm(); h.shot("save-chain"); h.press(Button::EncoderPush); h.wait(0.3); spell("LATE NIGHT", "naming"); h.shot("chain-saved"); h.calm();
h.press(Button::Sample); h.calm(); to_page("EQ"); h.dial(1, 0, "220"); h.calm(); h.press(Button::Sample);
// the same chain under the organ, with the speaker as the fourth
on_track(3); h.press(Button::KnobFx); h.calm(); h.clicks(-8); h.press(Button::B3); h.calm(); h.choose("LATE NIGHT", false); h.wait(0.3); h.shot("chain-again"); h.press(Button::EncoderPush); h.calm(); to_effect("ROTARY"); preset("SLOW TURN"); h.calm(); h.shot("four");
// 5. balance
mix_view(); level(1, "-8"); level(2, "-2"); level(3, "-11"); level(4, "-8"); on_track(3); h.dial(0, 1, "-25"); on_track(4); h.dial(0, 1, "20"); h.press(Button::Play); h.wait(4); h.shot("mix"); h.press(Button::Stop);
h.press(Button::B2); h.press(Button::B3); h.calm(); h.choose("WARM", false); h.wait(0.2); h.press(Button::EncoderPush); h.calm(); h.dial(0, 0, "6"); h.dial(0, 1, "8"); h.dial(0, 2, "10"); h.calm();
h.record("6-head", 12);
// 6. scenes: the intro, then a chorus where the band stops
scenes(); h.pad(2); h.calm(); mute({3, 4}); h.shot("intro");
scenes(); h.pad(1); h.calm(); h.pad(3); h.calm();
for (int t : {1, 2, 3}) {  // the first four bars: only the first beat of each
  on_track(t); steps_view(); first_page();
  auto on = [&](int s) { auto g = h.e.lock(); for (int r = 0; r < (t == 1 ? 8 : 1); ++r) if (h.e.track(t - 1).pattern.rows[static_cast<size_t>(r)][static_cast<size_t>(s)].on) return true; return false; };
  for (int s = 0; s < 32; ++s) {
    if (s == 16) h.press(Button::Plus);
    if (s % 8 == 0 || !on(s)) continue;
    if (t == 1) { for (int d = 1; d <= 8; ++d) { bool there; { auto g = h.e.lock(); there = h.e.track(0).pattern.rows[static_cast<size_t>(d - 1)][static_cast<size_t>(s)].on; } if (there) { h.down(Button::Sample); h.pad(d); h.up(Button::Sample); h.wait(0.2); h.pad(s % 16 + 1); } } }
    else h.pad(s % 16 + 1);
  }
  h.calm(); if (t == 2) h.shot("stop-time");
}
on_track(4); h.with(Button::Erase, Button::Seq); h.calm(); h.press(Button::Sample); h.press(Button::Levels16); h.calm(); if (h.app.model().view != "SOUND") h.press(Button::Sample); h.calm();
live({{1, 3, {8}, 1, 88, 0}, {1, 4, {11}, 1, 92, 0}, {1, 5, {13}, 1, 100, 0}, {1, 6, {16}, 1, 108, 0}, {1, 7, {13}, 1, 90, 0}, {1, 8, {11}, 1, 86, 0},
  {2, 1, {8}, 2, 98, 0}, {2, 3, {7}, 1, 84, 0}, {2, 4, {6}, 1, 88, 0}, {2, 5, {4}, 1, 84, 0}, {2, 6, {1}, 3, 100, 0},
  {3, 2, {4}, 1, 84, 0}, {3, 3, {5}, 1, 92, 0}, {3, 4, {8}, 1, 90, 0}, {3, 5, {10}, 1, 96, 0}, {3, 6, {13}, 1, 100, 0}, {3, 7, {16}, 1, 110, 0}, {3, 8, {15}, 1, 92, 0},
  {4, 1, {13}, 1, 98, 0}, {4, 2, {10}, 1, 88, 0}, {4, 3, {8}, 1, 86, 0}, {4, 4, {4}, 1, 82, 0}, {4, 5, {5}, 1, 92, 0}, {4, 6, {1}, 2, 98, 0},
  {5, 1, {10, 13}, 2, 100, 0}, {5, 4, {10, 13}, 1, 96, 0}, {5, 6, {8, 11}, 1, 88, 0}, {5, 7, {10, 13}, 1, 98, 0},
  {6, 1, {13, 16}, 2, 106, 0}, {6, 4, {10, 13}, 1, 92, 0}, {6, 5, {7, 10}, 3, 94, 0},
  {7, 3, {8}, 1, 86, 0}, {7, 4, {10}, 1, 90, 0}, {7, 5, {11}, 1, 94, 0}, {7, 6, {12}, 1, 98, 0}, {7, 7, {13}, 2, 106, 0},
  {8, 1, {14}, 1, 108, 0}, {8, 2, {11}, 1, 92, 0}, {8, 3, {8}, 1, 88, 0}, {8, 4, {5}, 1, 86, 0}, {8, 5, {2}, 3, 98, 0},
  {9, 1, {3}, 1, 86, 0}, {9, 2, {6}, 1, 90, 0}, {9, 3, {10}, 1, 94, 0}, {9, 4, {13}, 1, 100, 0}, {9, 5, {15}, 2, 110, 0}, {9, 7, {13}, 1, 92, 0}, {9, 8, {10}, 1, 86, 0},
  {10, 1, {12}, 1, 98, 0}, {10, 2, {9}, 1, 90, 0}, {10, 3, {6}, 1, 86, 0}, {10, 4, {3}, 1, 82, 0}, {10, 5, {6}, 1, 88, 0}, {10, 6, {8}, 2, 94, 0},
  {11, 1, {5, 8}, 1, 98, 0}, {11, 3, {4}, 1, 82, 0}, {11, 4, {5}, 1, 90, 0}, {11, 5, {8}, 1, 94, 0}, {11, 6, {13}, 3, 104, 0}}, "played");
h.down(Button::Seq); h.wait(0.3); h.shot("capture-ask"); h.press(Button::Loop); h.up(Button::Seq); h.wait(0.3); h.press(Button::Stop); h.wait(0.2); h.shot("captured"); h.calm();
h.record("7-stop-time", 12);
// 7. the organ's chorus, on two organs
scenes(); h.pad(1); h.calm(); h.pad(4); h.calm();
on_track(4); h.with(Button::Erase, Button::Seq); h.calm(); h.press(Button::Sample); h.calm(); h.press(Button::B3); h.wait(0.3); h.choose("TONEWHEEL"); h.calm(); preset("SHOUT"); h.dial(1, 0, "80"); h.calm();
h.press(Button::KnobFx); h.calm(); to_effect("ROTARY"); h.dial(0, 0, "0"); h.dial(1, 2, "1.5"); h.calm(); h.press(Button::Sample); h.press(Button::Levels16); h.calm(); if (h.app.model().view != "SOUND") h.press(Button::Sample);
mix_view(); level(3, "-16"); level(4, "-9"); h.press(Button::Sample); h.calm();
live({{1, 2, {4}, 1, 92, 0}, {1, 3, {5}, 1, 98, 0}, {1, 4, {8}, 1, 98, 0}, {1, 5, {13}, 2, 110, 0}, {1, 7, {16}, 1, 108, 0}, {1, 8, {13}, 1, 98, 0},
  {2, 1, {10}, 1, 100, 0}, {2, 2, {13}, 1, 98, 0}, {2, 3, {10}, 1, 96, 0}, {2, 4, {8}, 1, 92, 0}, {2, 5, {6}, 1, 96, 0}, {2, 6, {4}, 1, 90, 0}, {2, 7, {1}, 2, 100, 0},
  {3, 2, {4}, 1, 92, 0}, {3, 3, {5}, 1, 98, 0}, {3, 4, {8}, 1, 98, 0}, {3, 5, {13}, 2, 112, 0}, {3, 7, {16}, 1, 110, 0}, {3, 8, {13}, 1, 98, 0},
  {4, 1, {11}, 2, 104, 0}, {4, 3, {10}, 1, 96, 0}, {4, 4, {8}, 1, 94, 0}, {4, 5, {7}, 1, 94, 0}, {4, 6, {6}, 1, 92, 0}, {4, 7, {4}, 1, 90, 0}, {4, 8, {1}, 1, 98, 0},
  {5, 1, {13}, 15.5, 110, 110}, {5, 3, {8}, 1, 90, 0}, {5, 5, {10}, 1, 92, 0}, {5, 7, {8}, 1, 90, 0}, {6, 1, {10}, 1, 94, 0}, {6, 3, {7}, 1, 92, 0}, {6, 5, {10}, 1, 96, 0}, {6, 7, {7}, 1, 92, 0},
  {7, 1, {4}, 1, 92, 0}, {7, 2, {5}, 1, 98, 0}, {7, 3, {8}, 1, 98, 0}, {7, 4, {11}, 1, 104, 0}, {7, 5, {10}, 1, 98, 0}, {7, 6, {8}, 1, 94, 0}, {7, 7, {5}, 2, 98, 0},
  {8, 1, {2}, 1, 94, 0}, {8, 2, {5}, 1, 96, 0}, {8, 3, {8}, 1, 98, 0}, {8, 4, {11}, 1, 102, 0}, {8, 5, {14}, 2, 112, 0}, {8, 7, {11}, 1, 98, 0}, {8, 8, {8}, 1, 94, 0},
  {9, 1, {6, 10, 13}, 7.5, 108, 120}, {10, 1, {6, 12, 15}, 7.5, 112, 127},
  {11, 1, {5, 11, 13}, 1, 112, 0}, {11, 4, {5, 8, 13}, 1, 108, 0}, {11, 6, {8, 11, 14}, 2, 112, 60}, {12, 1, {6, 10, 13}, 1, 108, 0}, {12, 3, {6, 9, 12}, 1, 108, 0}, {12, 5, {5, 11, 13}, 3, 112, 80}});
h.down(Button::Seq); h.wait(0.1); h.press(Button::Loop); h.up(Button::Seq); h.press(Button::Stop); h.calm(); h.shot("solo");
// the speaker, by hand: recorded while it plays
h.with(Button::Seq, Button::KnobFx); h.calm(); for (int k = 0; k < 6 && h.app.model().device.find("ROTARY") == std::string::npos; ++k) h.press(Button::B2); h.now("speaker"); h.turn(0, 2); h.turn(0, 0);
h.press(Button::SeqRecord); h.down(Button::Play); h.up(Button::Play);
while (h.e.beat() < 31.2) h.wait(0.01);
h.turn(0, 127); while (h.e.beat() < 44.2) h.wait(0.01); h.shot("spinning"); h.turn(0, 0); while (h.e.beat() < 47.6) h.wait(0.01);
h.press(Button::Stop); if (h.e.seq_rec) h.press(Button::SeqRecord); h.calm(); h.shot("speed-steps");
h.record("8-organ", 12);
// 8. the head again, and an ending
scenes(); h.pad(1); h.calm(); h.pad(5); h.calm();
for (int t : {1, 2, 3, 4}) { on_track(t); steps_view(); first_page(); for (int k = 0; k < 5; ++k) h.press(Button::Plus);
  h.down(Button::Erase); auto g0 = [&](int s) { auto g = h.e.lock(); for (int r = 0; r < 8; ++r) if (h.e.track(t - 1).pattern.rows[static_cast<size_t>(r)][static_cast<size_t>(s)].on) return true; return false; };
  for (int s = 88; s < 96; ++s) if (g0(s)) h.pad(s % 16 + 1); h.up(Button::Erase); h.calm(); }
auto last = [&](int t, std::vector<Hit> hits) { on_track(t); steps_view(); first_page(); h.press(Button::SeqRecord); h.calm(); write(hits, 96); h.press(Button::SeqRecord); h.calm(); };
last(1, {{89, {1}, 1, 104, 0, nullptr}, {89, {6}, 1, 110, 0, nullptr}, {95, {4}, 1, 60, 0, nullptr}});
last(2, {{89, {1}, 7, 110, 0, nullptr}}); last(3, {{89, C13, 7, 98, 1, nullptr}}); last(4, {{89, {5, 11, 15}, 7, 98, 0, nullptr}});
h.shot("ending");
// and hands on it: the DUB pads, over the head
scenes(); h.pad(1); h.calm(); h.press(Button::PadFx); h.calm(); h.press(Button::B3); h.calm(); h.choose("DUB", false); h.wait(0.4); h.shot("dub-set"); h.press(Button::EncoderPush); h.calm(); on_track(4);
h.take("9-dub", [&] {
  h.down(Button::Play); h.up(Button::Play);
  auto hold = [&](int p, double from, double to) { while (h.e.beat() < from) h.wait(0.005); h.pad_on(p, 100); for (int k = 0; k < 14; ++k) { h.feed({0xA9, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(30 + k * 6)}); h.wait(0.03); } while (h.e.beat() < to) h.wait(0.005); h.pad_off(p); };
  hold(1, 1.5, 3.5); hold(2, 5.5, 8); hold(1, 13, 16); h.shot("dub"); hold(3, 21, 24); hold(4, 25, 28);
  while (h.e.beat() < 32) h.wait(0.01);
  h.press(Button::Stop); h.wait(3);
});
h.press(Button::Sample); h.calm();
// 9. the song: every chorus is twelve bars
scenes(); h.press(Button::B1); h.dial(0, 0, "4"); h.pad(2); h.dial(0, 0, "12"); h.pad(1); h.pad(3); h.pad(4); h.pad(5); h.calm(); h.shot("song"); h.press(Button::B1); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("PROJECT"); h.calm(); h.press(Button::EncoderPush); h.calm(); spell("BLUE MAGPIE"); h.calm();
h.with(Button::Shift, Button::EncoderPush); h.choose("EXPORT THE SONG"); h.calm(); h.choose("JUST THE MIX", false); h.press(Button::EncoderPush);
for (int k = 0; k < 30000 && h.app.overlay().find("SAVED") == std::string::npos; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); h.wait(0.05); }
for (const auto& f : std::filesystem::directory_iterator(out / "sd/MAGPIE/samples")) if (f.path().extension() == ".wav") std::filesystem::copy_file(f.path(), out / "10-whole-song.wav", std::filesystem::copy_options::overwrite_existing);
// the organ, a stage at a time
{  // building it: each stage of the page, played the same way
  const std::string bars = "name ORGAN 2\nvoices 8\nwheels = (sine(note * 0.5) * 8 + sine(note * 1.5) * 8 + sine(note) * 8 + sine(note * 2) * 6) / 8\n";
  const std::string start = "away = 0.001 ^ (age * 1000 / 180)\nthud = sine(note * 2) * away * 0.55 * (0.5 + hit)\ntick = bandpass(noise(), 2600, 20) * 0.001 ^ (age / 0.012) * 0.55\n";
  const std::string valves = "push = 0.6 + press * 0.7\nhot = 1 + 0.45 * 3 * push\nvalve = soft((wheels + thud + tick) * push * hot * 0.5) / (0.5 + hot * 0.3)\n";
  const std::string open = " * envelope(2, 100, 100, 30)\n";
  const std::pair<const char*, std::string> stages[] = {{"31-one-wheel", "name ORGAN 1\nvoices 8\nout = sine(note) * 0.5" + open}, {"32-bars", bars + "out = wheels * 0.35" + open}, {"33-knock", bars + start + "out = (wheels + thud + tick) * 0.35" + open}, {"34-valves", bars + start + valves + "out = valve" + open}};
  Hands lab(out);  // on a unit of its own: none of it belongs to the song
  { auto g = lab.e.lock(); lab.e.replace(0, 0, "empty"); }
  lab.wait(1);
  auto riff = [&] {
    for (int p : C13) lab.pad_on(p, 96);
    lab.wait(0.16); for (int p : C13) lab.pad_off(p); lab.wait(0.5);
    for (int p : {8, 10, 11, 13}) { lab.pad_on(p, 100); lab.wait(0.17); lab.pad_off(p); lab.wait(0.05); }
    for (int p : C13) lab.pad_on(p, 100);
    for (int k = 0; k < 40; ++k) { for (int p : C13) lab.feed({0xA9, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(std::min(127, 1 + k * 5))}); lab.wait(0.04); }
    for (int p : C13) lab.pad_off(p); lab.wait(0.6);
  };
  for (const auto& [name, text] : stages) { const auto wrong = lab.app.try_module(std::string(name).substr(3) + ".syn", text); if (!wrong.empty()) std::printf("  !! %s: %s\n", name, wrong.c_str()); lab.wait(0.5); if (std::string_view(name).starts_with("31")) { lab.press(Button::Levels16); lab.dial(0, 1, "CHROM"); lab.press(Button::B2); lab.press(Button::Sample); } lab.take(name, riff); }
}
