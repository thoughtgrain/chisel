// Keeping work safe, and getting it out.
//
//   AUTOSAVE   about once a minute, when something has changed and nobody's touching anything,
//              the project goes to MAGPIE/projects/AUTOSAVE. Taking it out of the engine takes
//              a few milliseconds; another thread writes it to the card, so nothing waits.
//              Leaving MAGPIE properly saves LAST-SESSION as it always has, and AUTOSAVE goes.
//   RECOVERY   so if AUTOSAVE is there at the start, the power went. It becomes the project
//              RECOVERED (and the one before that RECOVERED-2), and the first screen offers it.
//   POWER      the button asks, and a second press (or the push) means it: the session's kept as
//              LAST-SESSION and the unit switches off. It's in the MENU as well.
//   STEMS      recording the main output can write each track to a file of its own as well.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <system_error>

#include "engine/disk.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"

namespace magpie {

namespace {
constexpr int64_t kEvery = 60000, kQuiet = 1500, kAnyway = 180000;  // a minute, once the hands have been still a moment; three whatever they're doing
}

void App::autosave_tick() {
#if !defined(__wasm__)
  if (!autosave_) return;
  if (saving_.joinable()) {
    if (!saved_.load()) return;
    saving_.join();
    if (!save_error_.empty() && !save_told_) { save_told_ = true; say("AUTOSAVE CAN'T WRITE TO THE CARD: IT MAY BE FULL", 3500); std::fprintf(stderr, "magpie: autosave: %s\n", save_error_.c_str()); }
    if (save_error_.empty()) save_told_ = false;
  }
  if (!changed_) { autosave_at_ = now_; return; }
  const int64_t since = now_ - autosave_at_;
  if (since < kEvery || (now_ - input_at_ < kQuiet && since < kAnyway)) return;
  {
    auto g = e_.lock();
    if (e_.main_recording()) return;  // the card has enough to do, and it isn't finished
    for (int t = 0; t < engine::kTracks; ++t) if (const auto* s = e_.track(t).source(); s && s->recording()) return;
  }
  changed_ = false;
  autosave_at_ = now_;
  save_now();
#endif
}

void App::save_now() {
#if !defined(__wasm__)
  saved_ = false;
  save_error_.clear();
  saving_ = std::thread([this, p = files::pack(e_, "AUTOSAVE", &autosave_audio_)] {
    std::string err;
    if (!files::write(p, &err)) save_error_ = err;
    saved_ = true;
  });
#endif
}

void App::autosave_done() {  // leaving: everything's in LAST-SESSION
#if !defined(__wasm__)
  if (saving_.joinable()) saving_.join();
  if (!autosave_) return;
  std::error_code ec;
  std::filesystem::remove_all(files::projects_dir() + "/AUTOSAVE", ec);
#endif
}

void App::offer_recovery() {
#if !defined(__wasm__)
  namespace fs = std::filesystem;
  if (!autosave_) return;
  std::error_code ec;
  const fs::path dir = files::projects_dir(), left = dir / "AUTOSAVE";
  if (!fs::exists(left / "project.txt", ec)) { fs::remove_all(left, ec); return; }
  if (fs::exists(dir / "RECOVERED", ec)) { fs::remove_all(dir / "RECOVERED-2", ec); fs::rename(dir / "RECOVERED", dir / "RECOVERED-2", ec); }
  fs::rename(left, dir / "RECOVERED", ec);
  if (ec) return;
  auto g = e_.lock();
  list_ = ListState{};
  list_.mode = ListState::Mode::Recover;
  list_.title = "";
  list_.items = {"CARRY ON WHERE YOU WERE", "START FRESH"};
  list_.notes = {"", "KEEPS IT"};
  list_.ids = {"RECOVERED", ""};
  list_.flags = {0, 0};
#endif
}

void App::recover(const std::string& id) {  // engine lock held
  if (id.empty()) { say("IT'S IN PROJECT, AS RECOVERED", 2000); return; }
  std::string err;
  const bool ok = files::load_project(e_, id, &err);
  pos_ = 0; page_.clear();
  undo_.clear(); redo_.clear(); edit_target_ = nullptr;
  if (ok) touched_ = changed_ = true;
  say(ok ? "CARRYING ON" + (err.empty() ? std::string(" · SAVE IT IN PROJECT") : " · " + err) : "COULDN'T OPEN IT: " + err, 3000);
}

/* ---------------------------------------------------------------- POWER */

void App::power_pressed() {
  auto g = e_.lock();
  if (list_.mode == ListState::Mode::Power) {
    if (now_ - asked_off_ < 300) return;  // the same press, bouncing
    list_ = ListState{};
    off_ = quit_ = true;
    return;
  }
  if (view_ == View::Browser || view_ == View::Project) view_ = prev_view_;
  list_ = ListState{};
  list_.mode = ListState::Mode::Power;
  list_.title = "";
  list_.items = {"SWITCH OFF", "CARRY ON PLAYING"};
  list_.notes = {"SAVES IT", ""};
  list_.ids = {"off", ""};
  list_.flags = {0, 0};
  asked_off_ = now_;
}

/* ---------------------------------------------------------------- the main output, and stems */

void App::start_song_record() {  // engine lock held
  song_file_ = files::free_name(files::samples_dir(), "SONG-", ".wav");
  if (stems_on_) {
    e_.stems_mixed = stems_on_ == 1;
    const std::string base = files::samples_dir() + "/" + song_file_.substr(0, song_file_.rfind('.'));
    for (int t = 0; t < engine::kTracks; ++t) {
      std::string err;
      e_.stems[static_cast<size_t>(t)] = files::DiskRecorder::open(base + "-TRACK" + std::to_string(t + 1) + ".wav", &err, true);
      e_.stem_peak[static_cast<size_t>(t)] = 0;
      if (!e_.stems[static_cast<size_t>(t)]) say("NO STEMS: " + err, 2500);
    }
  }
  e_.start_main_record(static_cast<size_t>(dsp::kSr * 480));
}

// Takes the stems out under the lock, and finishes their files without it. Returns how many had anything in them.
int App::finish_stems(std::unique_lock<std::mutex>& g, bool keep) {
  std::array<dsp::SinkPtr, engine::kTracks> was;
  was.swap(e_.stems);
  const auto peak = e_.stem_peak;
  g.unlock();
  int n = 0;
  for (size_t t = 0; t < was.size(); ++t) {
    auto rec = std::static_pointer_cast<files::DiskRecorder>(was[t]);
    if (!rec) continue;
    const bool ok = rec->finish(nullptr) && keep && peak[t] > 0.0005f;  // a track that never made a sound has no stem
    if (ok) ++n; else std::remove(rec->path().c_str());
  }
  g.lock();
  return n;
}

void App::cancel_song_record(std::unique_lock<std::mutex>& g) {
  e_.main_armed = false;
  finish_stems(g, false);
  say("MAIN OUT: NOT RECORDING");
}

void App::finish_main_record(std::unique_lock<std::mutex>& g) {
  std::vector<float> l, r;
  e_.stop_main_record(l, r);
  const int n = finish_stems(g, true);
  g.unlock();  // writing minutes of audio to a card takes seconds
  std::string err, name = song_file_.empty() ? files::free_name(files::samples_dir(), "SONG-", ".wav") : song_file_;
  const bool ok = files::save_wav(files::samples_dir() + "/" + name, l, r, &err);
  g.lock();
  song_file_.clear();
  say(ok ? "SAVED " + name + (n ? " AND " + std::to_string(n) + (n == 1 ? " STEM" : " STEMS") : "") : "SAVE FAILED: " + err, 2500);
}

}  // namespace magpie
