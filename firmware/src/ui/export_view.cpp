// MENU, EXPORT THE SONG: the song to files without hearing it (engine/export.hpp does the work).
// A bar shows how far it's got. Using anything moves it to the corner, out of the way, and it
// comes back when the hands have been still a few seconds. The same menu line stops it.
#include "dsp/sources.hpp"
#include "engine/export.hpp"
#include "ui/app.hpp"

namespace magpie {

bool App::working() {
  if (!exporting_.joinable() && !bouncing_.joinable()) return false;
  say(exporting_.joinable() ? "WAIT FOR THE EXPORT · MENU, EXPORT THE SONG STOPS IT" : "WAIT FOR SOUND TO FILE", 2000);
  return true;
}

void App::open_export() {
#if defined(__wasm__)
  say("EXPORT NEEDS THE CARD: IT'S ON THE UNIT", 2000);
#else
  if (!exporting_.joinable() && working()) return;
  auto g = e_.lock();
  const bool song = !e_.song.empty(), going = exporting_.joinable();
  int bars = 0;
  for (const auto& p : e_.song) bars += p.bars;
  const int secs = static_cast<int>(static_cast<float>(bars) * 240.0f / e_.bpm() + 0.5f);
  const std::string secs2 = std::to_string(secs % 60);
  list_ = ListState{};
  list_.mode = ListState::Mode::Export;
  list_.title = "EXPORT";
  if (going) { list_.items = {"KEEP GOING", "STOP THE EXPORT"}; list_.notes = {"", ""}; list_.ids = {"", "stop"}; }
  else {
    const std::string long_is = song ? std::to_string(secs / 60) + ":" + (secs2.size() < 2 ? "0" : "") + secs2 : "ONE SCENE";
    list_.items = {"MIX AND FINISHED STEMS", "MIX AND PLAIN STEMS", "JUST THE MIX"};
    list_.notes = {long_is, long_is, long_is};
    list_.ids = {"mixed", "plain", "mix"};
  }
  list_.flags.assign(list_.items.size(), 0);
#endif
}

void App::start_export(const std::string& what) {
#if !defined(__wasm__)
  if (working()) return;
  {
    auto g = e_.lock();
    for (int t = 0; t < engine::kTracks; ++t) if (const auto* s = e_.track(t).source(); s && s->recording()) { say("FINISH RECORDING FIRST", 1600); return; }
  }
  for (;;) {  // a take that's only just finished becomes a sample both engines can play
    dsp::SampleSource* rec;
    { auto g = e_.lock(); rec = e_.to_settle(); }
    if (!rec) break;
    housekeeping();
  }
  auto song = files::copy_song(e_);
  export_name_ = files::free_name(files::samples_dir(), "SONG-", ".wav");
  export_name_.resize(export_name_.rfind('.'));
  export_done_ = 0; export_over_ = export_stop_ = false; export_error_.clear(); export_stems_ = 0;
  export_from_ = now_;
  exporting_ = std::thread([this, stems = what == "mixed" ? files::Stems::Mixed : what == "plain" ? files::Stems::Plain : files::Stems::None, song = std::move(song), base = files::samples_dir() + "/" + export_name_]() mutable {
    dsp::enable_flush_to_zero();
    std::string err;
    const int n = files::export_song(std::move(song), base, stems, &export_done_, &export_stop_, &err);
    if (n < 0) export_error_ = err; else export_stems_ = n;
    export_over_ = true;
  });
#else
  (void)what;
#endif
}

void App::export_tick() {
  if (!exporting_.joinable() || !export_over_) return;
  exporting_.join();
  exporting_ = {};
  if (!export_error_.empty()) { say(export_error_ == "STOPPED" ? "EXPORT STOPPED · NOTHING WAS KEPT" : "NOT EXPORTED: " + export_error_, 3000); return; }
  say("SAVED " + export_name_ + ".wav" + (export_stems_ ? " AND " + std::to_string(export_stems_) + (export_stems_ == 1 ? " STEM" : " STEMS") : "") + " IN MAGPIE/SAMPLES", 5000);
}

}  // namespace magpie
