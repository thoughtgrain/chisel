#include "dsp/tuning.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace magpie::dsp {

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

namespace {
uint32_t scramble(uint32_t x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
float fixed(uint32_t x) { return static_cast<float>(scramble(x) >> 8) * (2.0f / 16777216.0f) - 1.0f; }  // -1 to 1, the same every time
}  // namespace

void Apx::on_note(int key, uint32_t engine, bool hold, float wide, float pace) {
  const uint32_t id = static_cast<uint32_t>(key + 4096) * 2654435761u + engine * 40503u;
  pitch_ = fixed(id); tone_ = fixed(id ^ 0x5bd1e995u);
  wide_ = wide; pace_ = pace;
  if (hold) rng.s = scramble(id) | 1u;  // HOLD: this key's glitches are the same every time too
  kind_ = Kind::None; len_ = 0; since_ = 0;
  left_ = static_cast<int>(ms_samples(lerp(60.0f, 160.0f, rng.uni()) * pace_));  // the start of a note is always clean
}

float Apx::pitch_cents() const {
  const float s = stage(amount, 0, 50);
  return pitch_ * wide_ * 70.0f * s * std::sqrt(s);  // gentle at first: 30 is up to a third of a semitone either way
}

float Apx::process(float x) {
  if (const float s = stage(amount, 0, 50); s > 0) {  // darker keys can go further than bright ones
    const float low = body_.lp(x);
    x = low + (x - low) * (1.0f + tone_ * s * (tone_ < 0 ? 0.7f : 0.35f));
  } else body_.z = x;
  if (past.buf.empty()) return x;
  past.push(x);
  if (since_ < 1 << 30) ++since_;
  const float slips = stage(amount, 50), wild = stage(amount, 75);
  if (left_ <= 0) {
    kind_ = Kind::None;
    if (rng.uni() < 0.6f * slips + 0.15f * wild) {
      len_ = static_cast<int>(ms_samples(lerp(lerp(140.0f, 70.0f, rng.uni()), lerp(90.0f, 30.0f, rng.uni()), wild)));  // 30 ms at the least: 33 a second is a stutter, not a tone
      if (len_ < since_) {  // only this note's own sound, never the last one's
        const float pick = rng.uni() * (wild > 0 ? 1.0f : 0.5f);
        kind_ = pick < 0.55f ? Kind::Repeat : pick < 0.75f ? Kind::Back : pick < 0.9f ? Kind::Half : Kind::Drop;
        const int most = std::max(1, (static_cast<int>(past.mask) - 4) / len_ - 1);
        left_ = len_ * std::min(most, kind_ == Kind::Drop ? 1 : 1 + static_cast<int>(rng.uni() * (1.0f + 4.0f * wild)));
        pos_ = k_ = 0; fall_ = 0.85f; mix_ = std::min(1.0f, slips * 1.5f);
      }
    }
    if (kind_ == Kind::None) left_ = static_cast<int>(ms_samples(lerp(lerp(80.0f, 240.0f, rng.uni()), lerp(40.0f, 160.0f, rng.uni()), wild) * pace_));
  }
  --left_;
  if (kind_ == Kind::None) { dull_.z = x; return x; }
  // sample j of the piece that ended when the glitch began is len + k - j back
  const float at = kind_ == Kind::Back ? static_cast<float>(len_ - 1 - pos_) : kind_ == Kind::Half ? static_cast<float>(pos_) * 0.5f : static_cast<float>(pos_);
  const float y = kind_ == Kind::Drop ? 0.0f : dull_.lp(past.read(static_cast<float>(len_ + k_ + 1) - at)) * fall_;
  constexpr float kFade = 0.005f * kSr;
  const float edge = std::min(1.0f, static_cast<float>(std::min(pos_, len_ - 1 - pos_)) / kFade);
  ++k_;
  if (++pos_ >= len_) { pos_ = 0; fall_ *= 0.8f; }
  return lerp(x, y, mix_ * edge);
}

}  // namespace magpie::dsp
