// MEASURE DSP: what each device really costs on this unit, against what its list entry says.
//
// The figures in the lists are estimates until they've been measured on the hardware, so this plays
// each device into nothing and writes the times to MAGPIE/dsp-costs.txt. It runs beside the music
// on another core; it's only for finding out, and changes no settings.
#include <chrono>
#include <cmath>
#include <cstdio>

#include "engine/files.hpp"
#include "ui/app.hpp"

namespace magpie {

void App::measure_next() {
  if (measuring_ < 0) return;
  if (measuring_ >= params::kDeviceCount) {
    measuring_ = -1;
    const bool ok = files::save_text(files::sd_root() + "/MAGPIE/dsp-costs.txt", "device  measured%  listed%  (of one core, at 128 samples)\n" + measured_);
    say(ok ? "SAVED MAGPIE/DSP-COSTS.TXT" : "COULDN'T WRITE TO THE CARD", 3000);
    return;
  }
  const auto& spec = params::kDevices[measuring_++];
  auto d = dsp::make_device(spec.id);
  if (!d) return;
  if (d->uses_sample()) {
    auto s = std::make_shared<dsp::Sample>();
    for (int i = 0; i < 44100; ++i) s->l.push_back(0.4f * std::sin(static_cast<float>(i) * 0.03f));
    s->r = s->l;
    d->set_sample(s);
  }
  const bool source = spec.kind == params::DeviceKind::Source;
  if (source) for (int k = 0; k < 8; ++k) d->note_on(d->id() == "sampler" ? 60 + k : k, 0.9f);  // every voice at once
  dsp::Ctx c;
  c.playing = true;
  std::array<float, dsp::kBlock> l{}, r{};
  constexpr int kPeriods = 200;
  const auto from = std::chrono::steady_clock::now();
  for (int k = 0; k < kPeriods; ++k) {
    for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = source ? 0.0f : 0.3f * std::sin(static_cast<float>(static_cast<size_t>(k) * l.size() + i) * 0.05f);
    d->process(l.data(), r.data(), dsp::kBlock, c);
    c.beat += static_cast<double>(dsp::kBlock) / static_cast<double>(c.samples_per_beat());
  }
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
  char row[96];
  std::snprintf(row, sizeof row, "%-10s %6.2f %6d\n", spec.id, took / kPeriods / (static_cast<double>(dsp::kBlock) / static_cast<double>(dsp::kSr)) * 100, spec.cost);
  measured_ += row;
  say("MEASURING " + std::to_string(measuring_) + "/" + std::to_string(params::kDeviceCount) + " · " + spec.name, 1500);
}

/* ---------------------------------------------------------------- reading the screen aloud */

std::string App::beside_cursor() const {
  if (list_.mode != ListState::Mode::None || help_) return "";
  const auto& tr = e_.track(t_);
  if (view_ == View::Step && !gen_page_ && engine::Engine::sequenced(tr.source())) {
    const bool strike = tr.source()->id() == "strike";
    const auto& st = tr.pattern.rows[static_cast<size_t>(strike ? strike_row_ : 0)][static_cast<size_t>(std::clamp(step_sel_, 0, engine::kSteps - 1))];
    return "step " + std::to_string(step_sel_ + 1) + (st.on ? ", on" : ", off");
  }
  if (view_ == View::Scene) return "scene " + std::to_string(scene_cur_ + 1) + (scene_cur_ == e_.playing_scene() ? ", playing" : e_.scene_stored(scene_cur_) ? ", stored" : ", empty");
  if (view_ == View::Mix) return std::string(tr.mix.mute ? "muted" : "") + (tr.mix.mute && tr.mix.solo ? ", " : "") + (tr.mix.solo ? "solo" : "");
  return "";
}

void App::speak_next() {
  if (now_ - spoke_at_ < 60) return;
  spoke_at_ = now_;
  {
    auto g = e_.lock();
    if (midi_.speak_again) { midi_.speak_again = false; speaker_.from_the_top(); }
    if (!midi_.speak) return;
  }
  const auto m = model();
  std::string extra;
  bool playing;
  { auto g = e_.lock(); extra = beside_cursor(); playing = e_.playing(); }
  auto say = speaker_.next(m, extra, playing, now_, now_ - input_at_);
  if (say.empty()) return;
  spoken_ = say; ++spoken_n_;
  if (say.size() > 700) say.resize(700);
  auto g = e_.lock();
  auto& out = midi_.speak_out;
  if (out.size() > 4000) out.clear();  // nobody's taking it
  for (int b : {0xF0, 0x7D, 0x43, 0x48, 0x01}) out.push_back(static_cast<uint8_t>(b));
  for (char c : say) out.push_back(static_cast<uint8_t>(c & 0x7F));
  out.push_back(0xF7);
}

// COMPARE CORES: whatever's playing, ten seconds on one core and ten on three. AVERAGE is how much of each period the
// sound needed, WORST the longest, LATE how many ran out of time (each one a click), and it's all kept in MAGPIE/cores.txt.
void App::compare_cores() {
  if (comparing_ >= 0) return;
  if (!e_.playing()) { say("PRESS PLAY FIRST · IT MEASURES YOUR SONG", 2000); return; }
  compared_from_ = e_.cores();
  comparing_ = 0;
  compare_at_ = now_;
}

void App::compare_next() {
  if (comparing_ < 0) return;
  constexpr int64_t kSettle = 1500, kLook = 10000;
  if (!e_.playing()) { comparing_ = -1; e_.set_cores(compared_from_); say("STOPPED COMPARING", 1500); return; }
  const int which = comparing_ / 2;  // 0: one core, 1: three
  if (comparing_ % 2 == 0) {
    if (now_ < compare_at_) return;
    e_.set_cores(which ? 3 : 1);
    { auto g = e_.lock(); e_.tally = {}; }
    say(which ? "NOW ON THREE CORES" : "ON ONE CORE · KEEP IT PLAYING", 2500);
    compare_at_ = now_ + kSettle;
    ++comparing_;
    return;
  }
  if (now_ < compare_at_) { auto g = e_.lock(); e_.tally = {}; return; }  // the change itself doesn't count
  if (now_ < compare_at_ + kLook) return;
  engine::Engine::Tally y;
  { auto g = e_.lock(); y = e_.tally; }
  char b[96];
  std::snprintf(b, sizeof b, "%d%% · WORST %d%% · LATE %d", static_cast<int>(std::lround(100 * y.sum / std::max(1, y.periods))), static_cast<int>(std::lround(100 * y.worst)), y.over);
  compared_[static_cast<size_t>(which)] = b;
  ++comparing_;
  compare_at_ = now_;
  if (which == 0) return;
  comparing_ = -1;
  e_.set_cores(compared_from_);
  const std::string was = files::load_text(files::sd_root() + "/MAGPIE/cores.txt");
  const bool ok = files::save_text(files::sd_root() + "/MAGPIE/cores.txt", was + "DSP LISTED " + std::to_string(e_.project_cost()) + "%\n  1 core:  " + compared_[0] + "\n  3 cores: " + compared_[1] + "\n");
  std::fprintf(stderr, "magpie: cores · one %s · three %s\n", compared_[0].c_str(), compared_[1].c_str());
  say("1 CORE " + compared_[0] + " · 3 CORES " + compared_[1] + (ok ? "" : " · NOT SAVED"), 9000);
}

}  // namespace magpie
