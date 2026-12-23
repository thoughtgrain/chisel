#include "dsp/tuning.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace chisel::dsp {

namespace {
float ratio_cents(double r) { return static_cast<float>(1200.0 * std::log2(r)); }

std::vector<float> edo(int n, float period = 1200.0f) {
  std::vector<float> c;
  for (int i = 1; i <= n; ++i) c.push_back(period * static_cast<float>(i) / static_cast<float>(n));
  return c;
}

std::vector<float> ratios(std::initializer_list<double> rs) {
  std::vector<float> c;
  for (double r : rs) c.push_back(ratio_cents(r));
  return c;
}

std::vector<Tuning>& tables() {
  static std::vector<Tuning> t = [] {
    std::vector<Tuning> v(12);
    v[0].cents = edo(12);
    v[1].cents = ratios({16.0 / 15, 9.0 / 8, 6.0 / 5, 5.0 / 4, 4.0 / 3, 45.0 / 32, 3.0 / 2, 8.0 / 5, 5.0 / 3, 9.0 / 5, 15.0 / 8, 2.0});
    v[2].cents = ratios({256.0 / 243, 9.0 / 8, 32.0 / 27, 81.0 / 64, 4.0 / 3, 729.0 / 512, 3.0 / 2, 128.0 / 81, 27.0 / 16, 16.0 / 9, 243.0 / 128, 2.0});
    v[3].cents = edo(19);
    v[4].cents = edo(22);
    v[5].cents = edo(24);
    v[6].cents = edo(31);
    v[7].cents = edo(13, ratio_cents(3.0));  // Bohlen-Pierce: 13 equal steps of the tritave
    v[8].cents = {120, 270, 540, 670, 785, 950, 1200};  // a common pelog approximation
    v[9].cents = {240, 480, 720, 960, 1200};             // slendro, equal approximation
    v[10].cents = ratios({9.0 / 8, 10.0 / 8, 11.0 / 8, 12.0 / 8, 13.0 / 8, 14.0 / 8, 15.0 / 8, 2.0});  // harmonics 8-16
    v[11].cents = edo(12);  // USER .SCL until one is loaded
    return v;
  }();
  return t;
}
}  // namespace

float Tuning::hz(int degree, float root_midi) const {
  int n = size();
  int period_idx = degree >= 0 ? degree / n : -((-degree + n - 1) / n);
  int step = degree - period_idx * n;
  float c = static_cast<float>(period_idx) * period() + (step == 0 ? 0.0f : cents[static_cast<size_t>(step - 1)]);
  return midi_hz(root_midi) * std::exp2(c / 1200.0f);
}

const Tuning& tuning(int index) {
  auto& t = tables();
  return t[static_cast<size_t>(std::clamp(index, 0, static_cast<int>(t.size()) - 1))];
}

int degrees_per_period(int index) { return tuning(index).size(); }
float bend_ratio(int index, int degree, float bend) {
  if (bend == 0) return 1.0f;
  const auto& t = tuning(index);
  const float full = t.hz(degree + (bend > 0 ? 2 : -2), 60) / t.hz(degree, 60);
  return std::pow(full, std::fabs(bend));
}

bool parse_scl(const std::string& text, std::vector<float>* out, std::string* error) {
  // Scala format: '!' comments, a description line, a count, then one pitch per
  // line, either cents (contains '.') or a ratio (a/b or an integer).
  auto bad = [&](const std::string& s) { if (error) *error = s; return false; };
  std::istringstream in(text);
  std::vector<std::string> lines;
  for (std::string s; std::getline(in, s);) {
    if (!s.empty() && s[0] == '!') continue;
    lines.push_back(s);
  }
  if (lines.size() < 2) return bad("NOT A .SCL FILE");
  const int count = std::atoi(lines[1].c_str());
  if (count < 1 || count > 128 || static_cast<int>(lines.size()) < 2 + count) return bad("IT DOESN'T HAVE THE NOTES IT SAYS IT DOES");
  std::vector<float> cents;
  for (int i = 0; i < count; ++i) {
    std::istringstream ls(lines[static_cast<size_t>(2 + i)]);
    std::string tok;
    ls >> tok;
    char* end = nullptr;
    const double num = std::strtod(tok.c_str(), &end);
    if (end == tok.c_str()) return bad("NOTE " + std::to_string(i + 1) + " ISN'T A NUMBER");
    float c;
    if (tok.find('.') != std::string::npos) c = static_cast<float>(num);
    else {
      const double den = *end == '/' ? std::strtod(end + 1, nullptr) : 1.0;
      if (num <= 0 || den <= 0) return bad("NOTE " + std::to_string(i + 1) + " ISN'T A RATIO");
      c = ratio_cents(num / den);
    }
    if (!std::isfinite(c) || std::fabs(c) > 12000) return bad("NOTE " + std::to_string(i + 1) + " IS TOO FAR AWAY");
    cents.push_back(c);
  }
  if (cents.back() <= 0) return bad("THE LAST NOTE HAS TO BE ABOVE THE ROOT");
  *out = std::move(cents);
  return true;
}
void set_user_tuning(std::vector<float>& cents) {
  tables()[11].cents.swap(cents);
}
bool load_scl(const std::string& path, std::string* error) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) { if (error) *error = "CAN'T OPEN IT"; return false; }
  std::string text;
  char chunk[4096];
  for (size_t n; (n = std::fread(chunk, 1, sizeof chunk, f)) > 0;) text.append(chunk, n);
  std::fclose(f);
  std::vector<float> cents;
  if (!parse_scl(text, &cents, error)) return false;
  set_user_tuning(cents);
  return true;
}

void Apx::on_note(bool hold_seed, uint32_t seed) {
  if (hold_seed) rng.s = seed ? seed : 1;
  float t = stage(amount, 0), j = stage(amount, 50);
  cents = rng.bi() * 35.0f * t;
  start_delay = static_cast<int>(rng.uni() * j * ms_samples(30));
  wob_rate = (0.5f + rng.uni() * 6.0f) / kSr;
}

float Apx::pitch_cents() {
  float j = stage(amount, 50);
  if (j <= 0) return cents;
  wob_phase += wob_rate;
  if (wob_phase > 1) { wob_phase -= 1; wob_rate = (0.5f + rng.uni() * 6.0f) / kSr; }
  return cents + j * 25.0f * std::sin(kTwoPi * wob_phase);
}

float Apx::process(float x) {
  float nz = stage(amount, 25), g = stage(amount, 75);
  if (nz > 0) {
    hiss.set_hz(3000.0f + 6000.0f * nz);
    x += hiss.hp(rng.bi()) * 0.25f * nz * (0.3f + std::fabs(x));
  }
  if (glitch.buf.empty()) return x;
  glitch.push(x);
  if (g <= 0) return x;
  if (slice_left <= 0) {
    // decide the next slice: repeat a short piece of what just played, or pass through
    if (rng.uni() < 0.35f * g) {
      slice_len = static_cast<int>(ms_samples(lerp(120.0f, 12.0f, rng.uni() * g)));
      slice_pos = 0;
      slice_k = 0;
      slice_left = slice_len * (1 + static_cast<int>(rng.uni() * 4.0f * g));
    } else {
      slice_len = 0;
      slice_left = static_cast<int>(ms_samples(40.0f + rng.uni() * 160.0f));
    }
  }
  --slice_left;
  if (slice_len <= 0) return x;
  // repeat the slice that ended when this one began: it is (slice_len + k - k % len) samples back
  float y = glitch.at(static_cast<uint32_t>(slice_len + slice_k - slice_pos));
  ++slice_k;
  slice_pos = (slice_pos + 1) % slice_len;
  return lerp(x, y, std::min(1.0f, g * 1.5f));
}

}  // namespace chisel::dsp
