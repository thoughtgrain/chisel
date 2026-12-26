// The song, and getting to a scene from anywhere.
//
// SCENES, B1 opens the song: its parts in a row, each with its scene and how many bars it lasts. The ENCODER
// moves along them, a push plays from there, and B2 goes round one part. Hold SEQ on any screen and the pads
// and the ENCODER pick a scene instead.
#include <cmath>
#include <iterator>

#include "ui/app.hpp"

namespace magpie {
using surface::Button;

namespace {
std::string clock_text(float seconds) {
  const int s = static_cast<int>(std::ceil(seconds - 0.01f));
  return std::to_string(s / 60) + (s % 60 < 10 ? ":0" : ":") + std::to_string(s % 60);
}
std::string bars_text(int n) { return std::to_string(n) + (n == 1 ? " BAR" : " BARS"); }
constexpr int kLengths[] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32};  // 12, because a blues is twelve bars
constexpr int kLengthCount = static_cast<int>(std::size(kLengths));
float bars_at(int bars) { int i = 0; while (i + 1 < kLengthCount && kLengths[i + 1] <= bars) ++i; return (static_cast<float>(i) + 0.5f) / static_cast<float>(kLengthCount); }
}  // namespace

/* ---------------------------------------------------------------- picking a scene */

// Engine lock held. Says what happens next, because with something playing it isn't heard at once.
void App::go_to_scene(int s) {
  const bool song = e_.song_on && !e_.song.empty();
  if (s == e_.playing_scene() && !song) {  // the one I'm in: it would undo my tweaks, so ask first
    scene_cur_ = s; scene_bank_ = s / 16;
    if (e_.cued_scene() >= 0 && e_.cued_scene() != s) { e_.uncue(); say("STAYING ON SCENE " + std::to_string(s + 1), 1200); return; }
    if (e_.cued_scene() != s && e_.scene_changed() && !(back_scene_ == s && now_ - back_at_ < 5000)) {
      back_scene_ = s; back_at_ = now_;
      say("PRESS AGAIN TO UNDO YOUR SOUND AND MIX CHANGES · AN EMPTY PAD KEEPS THEM", 5000);
      return;
    }
  }
  back_scene_ = -1;
  e_.cue_scene(s);
  scene_cur_ = s; scene_bank_ = s / 16;
  static constexpr const char* kWhen[] = {" FROM THE NEXT BAR", " FROM THE NEXT BEAT", ""};
  say("SCENE " + std::to_string(s + 1) + (e_.playing() ? kWhen[std::clamp(e_.launch_quantize, 0, 2)] : "") + (song ? " · THE SONG WAITS: SONG BRINGS IT BACK" : ""), song ? 2400 : 1200);
}

bool App::picking_scene() const {
  const auto& t = taps_[static_cast<size_t>(Button::Seq)];
  return t.down && !seq_steps_ && !t.shift && !t.erase && !help_ && (quick_used_ || now_ - t.at >= 250) && held_for_pads(t.doubt, t.at, now_);
}

// SEQ is held: this pad or turn is for picking a scene. True: it was.
bool App::pick_scene(const surface::Event& ev, int64_t now) {
  using T = surface::Event::Type;
  auto& t = taps_[static_cast<size_t>(Button::Seq)];
  if (ev.type == T::PadUp || ev.type == T::PadPressure) {
    auto& mine = quick_pad_[static_cast<size_t>(ev.pad - 1)];
    const bool was = mine;
    if (ev.type == T::PadUp) mine = false;
    return was;
  }
  if (ev.type != T::PadDown && ev.type != T::Encoder) return false;
  if (!t.down || t.shift || t.erase || help_ || !held_for_pads(t.doubt, t.at, now)) return false;
  auto g = e_.lock();
  if (!quick_used_) scene_bank_ = std::max(0, e_.playing_scene()) / 16;
  quick_used_ = t.spoiled = true;
  seq_steps_ = false;
  t.at = now - 250;  // still in use, so still held
  if (ev.type == T::PadDown) {
    quick_pad_[static_cast<size_t>(ev.pad - 1)] = true;
    const int s = scene_bank_ * 16 + ev.pad - 1;
    if (e_.scene_stored(s)) go_to_scene(s);
    else say("SCENE " + std::to_string(s + 1) + " IS EMPTY", 1000);
    return true;
  }
  const int from = e_.cued_scene() >= 0 ? e_.cued_scene() : e_.playing_scene(), dir = ev.delta > 0 ? 1 : -1;
  for (int k = 1; k <= engine::kScenes; ++k) {
    const int s = ((from + dir * k) % engine::kScenes + engine::kScenes) % engine::kScenes;
    if (!e_.scene_stored(s)) continue;
    if (s == from) say("THERE'S ONLY ONE SCENE", 1000);
    else go_to_scene(s);
    break;
  }
  return true;
}

/* ---------------------------------------------------------------- the song */

void App::open_song() {  // engine lock held
  chain_ = true;
  for (auto& k : knob_) k = Pickup{};
  if (!e_.playing() && !e_.song.empty()) e_.song_on = true;
  song_sel_ = e_.song_on && e_.playing() ? e_.song_pos() : static_cast<int>(e_.song.size());
  if (e_.song.empty()) say("SONG · TAP SCENES IN THE ORDER THEY PLAY", 1800);
}

void App::close_song() {  // engine lock held
  chain_ = false;
  for (auto& k : knob_) k = Pickup{};
  if (!e_.playing()) e_.song_on = !e_.song.empty();
  say(e_.song.empty() ? "NO SONG · PLAY LOOPS THE SCENE" : "SONG · " + std::to_string(e_.song.size()) + " PARTS, " + clock_text(e_.song_seconds(false)) + (e_.song_on ? " · PLAY STARTS IT" : ""), 1800);
}

void App::song_add(int s) {  // engine lock held
  if (!e_.scene_stored(s)) { say("SCENE " + std::to_string(s + 1) + " IS EMPTY · KEEP SOMETHING IN IT FIRST", 1600); return; }
  if (static_cast<int>(e_.song.size()) >= engine::kSongMax) { say("SONG IS FULL"); return; }
  const int n = static_cast<int>(e_.song.size());
  const int at = song_sel_ >= n ? n : song_sel_ + 1;
  e_.song.insert(e_.song.begin() + at, {s, song_bars_});
  if (at < n) e_.song_edit(at, false);
  song_sel_ = at == n ? n + 1 : at;  // at the end it stays on +, so the next pad follows
  if (!e_.playing()) e_.song_on = true;
  say("PART " + std::to_string(at + 1) + " · SCENE " + std::to_string(s + 1) + ", " + bars_text(song_bars_), 1000);
}

void App::song_button(int i) {  // engine lock held
  const int n = static_cast<int>(e_.song.size());
  song_sel_ = std::clamp(song_sel_, 0, n);
  if (i == 0) { close_song(); return; }
  if (i == 1) {
    if (n == 0) { say("NOTHING TO LOOP YET", 900); return; }
    if (e_.song_loop) { e_.song_loop = false; e_.song_begin = 0; say(e_.playing() ? "THE SONG GOES ON AFTER THIS PART" : "LOOP OFF · PLAY STARTS AT THE TOP", 1400); return; }
    const int part = std::min(song_sel_, n - 1);
    e_.song_loop = true;
    if (!(e_.playing() && e_.song_on && e_.song_pos() == part)) e_.song_jump(part);
    song_sel_ = part;
    say("PART " + std::to_string(part + 1) + " GOES ROUND" + (e_.playing() ? "" : " · PLAY STARTS IT"), 1400);
    return;
  }
  if (erase_) { e_.song.clear(); e_.song_edit(0, true); song_sel_ = 0; say("THE SONG IS CLEARED · THE SCENES ARE STILL THERE", 1800); return; }
  if (song_sel_ >= n) { song_add(e_.playing_scene()); return; }
  e_.song.erase(e_.song.begin() + song_sel_);
  e_.song_edit(song_sel_, true);
  say("TOOK OUT PART " + std::to_string(song_sel_ + 1), 1000);
}

void App::song_push() {  // engine lock held
  const int n = static_cast<int>(e_.song.size());
  if (song_sel_ >= n) { song_add(e_.playing_scene()); return; }
  const bool playing = e_.playing();
  e_.song_jump(song_sel_);
  if (!playing) e_.play(count_in_ ? 4 : 0);
  say("PART " + std::to_string(song_sel_ + 1) + (playing ? " FROM THE NEXT BAR" : ""), 1000);
}

void App::song_knob(int k, float pos01) {  // engine lock held
  const int n = static_cast<int>(e_.song.size());
  const int bars = kLengths[std::clamp(static_cast<int>(pos01 * static_cast<float>(kLengthCount)), 0, kLengthCount - 1)];
  if (k == 0 && song_sel_ >= n) song_bars_ = bars;
  if (song_sel_ >= n) return;
  auto& part = e_.song[static_cast<size_t>(song_sel_)];
  if (k == 0) part.bars = bars;
  if (k == 1) {
    std::vector<int> stored;
    for (int s = 0; s < engine::kScenes; ++s) if (e_.scene_stored(s)) stored.push_back(s);
    if (!stored.empty()) part.scene = stored[static_cast<size_t>(std::clamp(static_cast<int>(pos01 * static_cast<float>(stored.size())), 0, static_cast<int>(stored.size()) - 1))];
  }
}

std::optional<App::KnobTarget> App::song_target(int k) {
  const int n = static_cast<int>(e_.song.size());
  if (song_sel_ >= n) return k == 0 ? std::optional<KnobTarget>(KnobTarget{&song_bars_, 0, bars_at(song_bars_)}) : std::nullopt;
  auto& part = e_.song[static_cast<size_t>(song_sel_)];
  if (k == 0) return KnobTarget{&song_sel_, song_sel_ * 2, bars_at(part.bars)};
  if (k == 1) {
    int at = 0, all = 0;
    for (int s = 0; s < engine::kScenes; ++s) if (e_.scene_stored(s)) { if (s < part.scene) ++at; ++all; }
    return KnobTarget{&song_sel_, song_sel_ * 2 + 1, all ? (static_cast<float>(at) + 0.5f) / static_cast<float>(all) : 0};
  }
  return std::nullopt;
}

void App::song_model(screen::Model& m) {
  const int n = static_cast<int>(e_.song.size());
  song_sel_ = std::clamp(song_sel_, 0, n);
  const bool on_part = song_sel_ < n, playing = e_.playing() && e_.song_on;
  m.view = "SONG";
  m.device.clear();
  m.page = on_part ? std::to_string(song_sel_ + 1) + "/" + std::to_string(n) : "";
  m.b = {"DONE", e_.song_loop ? "LOOP ON" : "LOOP PART", erase_ ? "CLEAR ALL" : on_part ? "REMOVE" : "ADD"};
  m.b_on = e_.song_loop ? 1 : -1;
  m.vis = screen::Model::Vis::Song;
  m.index = song_sel_;
  for (int i = 0; i < n; ++i) {
    const auto& p = e_.song[static_cast<size_t>(i)];
    m.items.push_back(std::to_string(p.scene + 1));
    m.notes.push_back(p.bars > 9 ? std::to_string(p.bars) + "BARS" : bars_text(p.bars));  // a box is seven letters wide, just
    m.flags.push_back(p.bars * 4 + (playing && i == e_.song_pos() ? 1 : 0) + (i == e_.song_jumping() ? 2 : 0));
  }
  m.items.push_back("+ ADD"); m.notes.push_back(""); m.flags.push_back(0);
  const float all = e_.song_seconds(false);
  m.vals[0] = playing && all > 0 ? 1.0f - e_.song_seconds(true) / all : 0.0f;
  if (n == 0) m.visual_big = "TAP SCENES IN ORDER";
  else if (playing) {
    const auto& p = e_.song[static_cast<size_t>(std::clamp(e_.song_pos(), 0, n - 1))];
    m.visual_big = e_.song_loop ? "PART " + std::to_string(e_.song_pos() + 1) + " GOES ROUND · BAR " + std::to_string(std::max(1, p.bars - e_.song_left() + 1)) + " OF " + std::to_string(p.bars)
                                : clock_text(e_.song_seconds(true)) + " LEFT OF " + clock_text(all) + " · BAR " + std::to_string(std::max(1, p.bars - e_.song_left() + 1)) + " OF " + std::to_string(p.bars);
  } else m.visual_big = clock_text(all) + " LONG" + (e_.playing() ? " · A SCENE IS PLAYING" : e_.song_loop ? " · PLAY LOOPS PART " + std::to_string(e_.song_begin + 1) : " · PLAY STARTS AT THE TOP");
  std::vector<screen::Cell> cells = {{"BARS", std::to_string(on_part ? e_.song[static_cast<size_t>(song_sel_)].bars : song_bars_), bars_at(on_part ? e_.song[static_cast<size_t>(song_sel_)].bars : song_bars_)}};
  if (on_part) { const auto t = song_target(1); cells.push_back({"SCENE", std::to_string(e_.song[static_cast<size_t>(song_sel_)].scene + 1), t ? t->cur : -1}); }
  fill_six(m, cells, 0);
  m.acts_wide = on_part ? (e_.playing() ? "PUSH · PART " + std::to_string(song_sel_ + 1) + " NEXT · PADS ADD AFTER IT" : "PUSH · PLAY FROM PART " + std::to_string(song_sel_ + 1) + " · PADS ADD AFTER IT")
                        : "PADS ADD SCENES · PUSH ADDS SCENE " + std::to_string(e_.playing_scene() + 1);
}

// SCENES' bottom line: what a push will do to the scene under the cursor.
std::string App::scene_text() {
  const int s = scene_cur_;
  const std::string name = "SCENE " + std::to_string(s + 1);
  if (e_.cued_scene() >= 0) return "SCENE " + std::to_string(e_.cued_scene() + 1) + " COMES IN AT THE NEXT " + (e_.launch_quantize == 1 ? "BEAT" : "BAR");
  if (!e_.scene_stored(s)) return "PUSH OR PAD · KEEP THIS AS " + name;
  if (s == e_.playing_scene() && !(e_.song_on && !e_.song.empty()) && e_.scene_changed()) return name + " IS OPEN · AN EMPTY PAD COPIES IT";
  if (!e_.playing()) return "PUSH OR PAD · OPEN " + name;
  if (e_.song_on && !e_.song.empty()) return "PUSH OR PAD · LEAVE THE SONG FOR " + name;
  return "PUSH OR PAD · PLAY " + name + " NEXT";
}

}  // namespace magpie
