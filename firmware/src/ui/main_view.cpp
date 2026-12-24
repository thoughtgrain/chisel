// MAIN: what happens to the whole mix (MIX, B3). Three pages, and presets for all of it.
//
//   LEVEL    COMP     WARMTH     then     100 HZ   300 HZ   1 KHZ
//   BASS     WIDTH    DSP                 3 KHZ    10 KHZ   AMOUNT      and a third: OTT  TIME  COLOR
//
// B1 goes round them and B2 is PRESETS. A preset sets the EQ, BASS, WIDTH and WARMTH and leaves
// LEVEL and COMP alone. It's a place to start: turn any knob and it's mine, and the list's first
// line saves it to CHISEL/presets as MAIN-1.main.
#include <algorithm>
#include <cmath>
#include <sstream>

#include "engine/files.hpp"
#include "ui/app.hpp"

namespace chisel {

namespace {
struct Named { const char* name; const char* says; dsp::MainTone t; };
constexpr Named kMains[] = {  //          100   300    1k    3k   10k   amount bass width warmth
    {"FLAT", "AS IT IS", {}},
    {"WARM", "ROUND", {{2, 1, 0, -1.5f, -2}, 1, 0.1f, 1, 0.35f}},
    {"CLEAR", "LESS MUD", {{0, -3, -0.5f, 1.5f, 2}, 1, 0, 1.1f, 0}},
    {"BRIGHT", "MORE TOP", {{0, -1, 0, 2, 4.5f}, 1, 0, 1.05f, 0}},
    {"AIR", "OPEN", {{-0.5f, -1, 0, 0.5f, 6}, 1, 0, 1.3f, 0}},
    {"PUNCH", "DRUMS UP", {{3, -3, 0, 2.5f, 1}, 1, 0.15f, 1, 0.2f}},
    {"DEEP", "BIG BOTTOM", {{4, -1.5f, -1, 0, 0.5f}, 1, 0.55f, 1, 0.1f}},
    {"SMILE", "SCOOPED", {{5, 0, -3.5f, 0, 5}, 1, 0.2f, 1.1f, 0}},
    {"FORWARD", "MIDS UP", {{-1, 1, 3, 2.5f, -1}, 1, 0, 0.95f, 0.15f}},
    {"WIDE", "SPREAD", {{0.5f, -1, 0, 1, 2}, 1, 0, 1.7f, 0}},
    {"LOUD", "THICK", {{2.5f, -1, 0, 2, 2}, 1, 0.2f, 1.1f, 0.75f}},
    {"TAPE", "SOFT TOP", {{2, 1, 0.5f, -1, -5}, 1, 0.1f, 0.95f, 0.6f}},
    {"DUSTY", "OLD RECORD", {{-2, 3, 1.5f, -3, -9}, 1, 0, 0.6f, 0.55f}},
    {"SMALL SPEAKER", "PHONES", {{-3, 2, 1, 2.5f, 1}, 1, 0, 1, 0.45f}},
    {"NIGHT", "GENTLE", {{-4, 0, 1, 0, -3}, 1, 0, 0.9f, 0}},
    {"OTT", "ALL UP FRONT", {{0, 0, 0, 0, 0}, 1, 0, 1, 0, 0.3f, 1, 0}},
    {"HYPER", "OTT AND WIDE", {{1, -2, 0, 1, 1}, 1, 0.15f, 1.3f, 0.2f, 0.5f, 0.5f, 0.2f}},
    {"RADIO", "MIDS ONLY", {{-12, -4, 6, 2, -12}, 1, 0, 0, 0.5f}},
};
std::string signed_db(float x) { char b[12]; std::snprintf(b, sizeof b, "%+.1f", static_cast<double>(x)); return std::fabs(x) < 0.05f ? "0.0" : b; }
std::string percent(float x) { return std::to_string(static_cast<int>(std::lround(x * 100))) + "%"; }
constexpr const char* kLabels[15] = {"LEVEL", "COMP", "WARMTH", "BASS", "WIDTH", "DSP", "100 HZ", "300 HZ", "1 KHZ", "3 KHZ", "10 KHZ", "AMOUNT", "OTT", "TIME", "COLOR"};
}  // namespace

float* App::main_value(int i, float* lo, float* hi) {
  auto& m = e_.main_tone;
  *lo = 0; *hi = 1;
  switch (i) {
    case 0: *lo = -24; *hi = 6; return &e_.main_db;
    case 1: return &e_.main_comp;
    case 2: return &m.warmth;
    case 3: return &m.bass;
    case 4: *hi = 2; return &m.width;
    case 5: return nullptr;  // DSP: only to read
    case 11: return &m.amount;
    case 12: return &m.ott;
    case 13: *lo = 0.1f; *hi = 10; return &m.ott_time;
    case 14: *lo = -1; return &m.ott_color;
    case 15: case 16: case 17: return nullptr;
    default: *lo = -12; *hi = 12; return &m.eq[static_cast<size_t>(i - 6)];
  }
}

namespace {
float main_pos(int i, float x, float lo, float hi) { return i == 13 ? std::log10(x * 10) / 2 : (x - lo) / (hi - lo); }  // TIME: 100% in the middle
}

std::optional<App::KnobTarget> App::main_target(int k) {
  float lo, hi;
  const float* x = main_value((mix_page_ - 1) * 6 + k, &lo, &hi);
  if (!x) return std::nullopt;
  return KnobTarget{x, 0, main_pos((mix_page_ - 1) * 6 + k, *x, lo, hi)};
}

void App::main_knob(int k, float pos01) {
  const int i = (mix_page_ - 1) * 6 + k;
  float lo, hi;
  float* x = main_value(i, &lo, &hi);
  if (i > 14) return;
  if (!x) { say("DSP IN USE: NOTHING TO SET", 900); return; }
  if (erase_) { *x = i == 4 || i == 11 || i == 13 ? 1.0f : i == 1 ? 0.2f : 0.0f; say(std::string(kLabels[i]) + " RESET", 700); return; }
  *x = dsp::lerp(lo, hi, pos01);
  if (i == 13) *x = std::pow(10.0f, pos01 * 2 - 1);
  if (i == 14 && std::fabs(*x) < 0.03f) *x = 0;
  if (i >= 6 && i < 11 && std::fabs(*x) < 0.25f) *x = 0;  // easy to find the middle again
  if (i == 4 && std::fabs(*x - 1) < 0.025f) *x = 1;
}

void App::main_button(int i) {
  if (i == 2 && !shift()) { mix_page_ = 0; for (auto& k : knob_) k = Pickup{}; return; }
  if (i == 0) { mix_page_ = mix_page_ % 3 + 1; for (auto& k : knob_) k = Pickup{}; return; }
  open_main_presets();
}

void App::main_model(screen::Model& m) {  // engine lock held
  m.device = mix_page_ == 3 ? "MAIN OTT" : mix_page_ == 2 ? "MAIN EQ" : "MAIN";
  m.page = std::to_string(mix_page_) + "/3";
  m.right = e_.main_name + (main_is(e_.main_name) ? "" : "*");
  m.b = {mix_page_ == 1 ? "EQ" : mix_page_ == 2 ? "OTT" : "LEVELS", "PRESETS", "TRACK"};
  m.b_on = -1;
  std::vector<screen::Cell> cells;
  for (int k = 0; k < (mix_page_ == 3 ? 3 : 6); ++k) {
    const int i = (mix_page_ - 1) * 6 + k;
    float lo, hi;
    const float* x = main_value(i, &lo, &hi);
    screen::Cell c;
    c.label = kLabels[i];
    c.value = !x ? percent(e_.load()) : i == 0 || (i >= 6 && i < 11) ? signed_db(*x) : i == 14 ? (*x < 0 ? "LOW " : *x > 0 ? "HIGH " : "") + std::to_string(std::abs(static_cast<int>(std::lround(*x * 100)))) : percent(*x);
    c.bar = !x ? e_.load() : main_pos(i, *x, lo, hi);
    cells.push_back(c);
  }
  fill_six(m, cells, 0);
  m.vis = screen::Model::Vis::Device;
  m.dv = dsp::Visual{};
  m.dv.kind = dsp::Visual::Kind::Eq;
  m.dv.na = 64;
  for (int i = 0; i < 64; ++i) m.dv.a[static_cast<size_t>(i)] = mix_page_ == 3 ? e_.ott().curve(20.0f * std::pow(1000.0f, static_cast<float>(i) / 63.0f)) : dsp::MainEq::curve(e_.main_tone, 20.0f * std::pow(1000.0f, static_cast<float>(i) / 63.0f));
  behind(m.dv, e_.main_scope());
  m.acts_wide = "THE WHOLE MIX · B2 PRESETS · B3 TRACKS";
}

void App::behind(dsp::Visual& v, const dsp::Scope& s) {
  if (seen_of_ != &s) { seen_of_ = &s; seen_.fill(0); }
  const auto now = s.spectrum();
  for (size_t i = 0; i < now.size(); ++i) v.b[i] = seen_[i] = std::max(now[i], seen_[i] - 0.03f);
  v.nb = 64;
}

/* ---------------------------------------------------------------- presets */

void App::scan_mains() {
  mains_.clear();
  for (const auto& n : kMains) mains_.push_back({n.name, n.says, n.t});
  const size_t built_in = mains_.size();
  for (const auto& f : files::list_dir(files::presets_dir(), ".main")) {
    if (f.back() == '/') continue;
    std::istringstream in(files::load_text(files::presets_dir() + "/" + f));
    MainPreset p{f.substr(0, f.rfind('.')), "YOURS", {}};
    std::string line, key;
    auto num = [](std::istream& s, float& x, float scale, float lo, float hi) { float v; if (s >> v) x = std::clamp(v * scale, lo, hi); };
    while (std::getline(in, line)) {
      std::istringstream l(line);
      if (!(l >> key) || key[0] == '#') continue;
      if (key == "name") { std::getline(l >> std::ws, line); while (!line.empty() && line.back() == '\r') line.pop_back(); if (!line.empty()) p.name = line.substr(0, 14); }
      if (key == "eq") for (float& x : p.tone.eq) num(l, x, 1, -12, 12);
      if (key == "amount") num(l, p.tone.amount, 0.01f, 0, 1);
      if (key == "bass") num(l, p.tone.bass, 0.01f, 0, 1);
      if (key == "width") num(l, p.tone.width, 0.01f, 0, 2);
      if (key == "warmth") num(l, p.tone.warmth, 0.01f, 0, 1);
      if (key == "ott") num(l, p.tone.ott, 0.01f, 0, 1);
      if (key == "ott_time") num(l, p.tone.ott_time, 0.01f, 0.1f, 10);
      if (key == "ott_color") num(l, p.tone.ott_color, 0.01f, -1, 1);
    }
    for (char& c : p.name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    mains_.push_back(p);
  }
  std::rotate(mains_.begin(), mains_.begin() + static_cast<std::ptrdiff_t>(built_in), mains_.end());  // mine first
}

bool App::main_is(const std::string& name) const {
  for (const auto& p : mains_) if (p.name == name) {
    const auto &a = p.tone, &b = e_.main_tone;
    bool same = std::fabs(a.amount - b.amount) < 0.004f && std::fabs(a.bass - b.bass) < 0.004f && std::fabs(a.width - b.width) < 0.004f && std::fabs(a.warmth - b.warmth) < 0.004f && std::fabs(a.ott - b.ott) < 0.006f && std::fabs(a.ott_time - b.ott_time) < 0.006f && std::fabs(a.ott_color - b.ott_color) < 0.006f;
    for (size_t k = 0; k < 5; ++k) same &= std::fabs(a.eq[k] - b.eq[k]) < 0.05f;
    if (same) return true;
  }
  return false;
}

void App::open_main_presets() {  // engine lock held
  scan_mains();
  list_ = ListState{};
  list_.mode = ListState::Mode::Main;
  list_.title = "MAIN PRESETS";
  auto line = [&](std::string name, std::string note) { list_.items.push_back(name); list_.ids.push_back(std::move(name)); list_.notes.push_back(std::move(note)); list_.flags.push_back(0); };
  line("SAVE THIS AS NEW", "");
  for (size_t i = 0; i < mains_.size(); ++i) { line(mains_[i].name, mains_[i].says); if (mains_[i].name == e_.main_name) { list_.index = static_cast<int>(i) + 1; list_.flags.back() = 1; } }
  main_was_ = std::make_unique<MainPreset>(MainPreset{e_.main_name, "", e_.main_tone});
  say("TURN TO HEAR THEM · PUSH KEEPS · B1 BACK", 1500);
}

void App::hear_main() {  // engine lock held: the list moved
  if (!main_was_) return;
  const auto& p = list_.index <= 0 ? *main_was_ : mains_[std::min(static_cast<size_t>(list_.index) - 1, mains_.size() - 1)];
  e_.main_tone = p.tone; e_.main_name = p.name;
  overlay_.clear();
}

void App::end_main(bool keep) {  // engine lock held
  if (main_was_ && !keep) { e_.main_tone = main_was_->tone; e_.main_name = main_was_->name; say("THE MIX IS AS IT WAS", 900); }
  main_was_.reset();
  for (auto& k : knob_) k = Pickup{};
}

void App::save_main() {  // engine lock held
  const std::string file = files::free_name(files::presets_dir(), "MAIN-", ".main"), name = file.substr(0, file.rfind('.'));
  const auto& t = e_.main_tone;
  std::ostringstream o;
  o << "# What MAIN does to the whole mix, saved on the unit. Change the name to anything up to 14 letters.\nname " << name << "\n# dB at 100, 300, 1k, 3k and 10k\neq";
  for (float x : t.eq) o << " " << std::lround(x * 10) / 10.0;
  o << "\namount " << std::lround(t.amount * 100) << "\nbass " << std::lround(t.bass * 100) << "\nwidth " << std::lround(t.width * 100) << "\nwarmth " << std::lround(t.warmth * 100) << "\nott " << std::lround(t.ott * 100) << "\nott_time " << std::lround(t.ott_time * 100) << "\nott_color " << std::lround(t.ott_color * 100) << "\n";
  const bool ok = files::save_text(files::presets_dir() + "/" + file, o.str());
  list_ = ListState{};
  end_main(true);
  if (ok) { e_.main_name = name; scan_mains(); }
  say(ok ? "SAVED " + name + " · RENAME IT IN THE FILE" : "CAN'T WRITE TO THE CARD", 2200);
}

// The EQ page every sound has, wherever I am.
int App::eq_page(const dsp::Device* d) const {
  if (!d || !d->has_eq()) return -1;
  const auto l = plist(d);
  for (size_t i = 0; i < l.size(); ++i) if (l[i] >= 0 && d->spec().params[l[i]].slot == params::kEqPage) return static_cast<int>(i) / kPerPage;
  return -1;
}
bool App::on_eq(const dsp::Device* d) const { return d && eq_page(d) >= 0 && std::min(page(d), dev_pages(d) - 1) == eq_page(d); }
void App::open_eq() {
  if (view_ != View::Sound) set_view(View::Sound);
  auto g = e_.lock();
  panel_ = Panel::None;
  auto* d = dev();
  const int p = eq_page(d);
  if (p < 0) { say(d->id() == "empty" ? "EQ: PICK A SOUND FIRST" : "THIS SOUND HAS NO EQ OF ITS OWN", 1800); return; }
  page_[page_key(d)] = p;
  for (auto& k : knob_) k = Pickup{};
}

}  // namespace chisel
