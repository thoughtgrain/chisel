#include "core/params.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace chisel::params {

namespace {
float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
bool is_log(Unit u) { return u == Unit::Hz || u == Unit::Ratio; }
bool is_time(Unit u) { return u == Unit::Ms || u == Unit::Sec; }
}  // namespace

const DeviceSpec* (*find_more)(std::string_view id) = nullptr;

const DeviceSpec* find(std::string_view id) {
  int i = device_index(id);
  return i >= 0 ? &kDevices[i] : find_more ? find_more(id) : nullptr;
}

int device_index(std::string_view id) {
  for (int i = 0; i < kDeviceCount; ++i)
    if (id == kDevices[i].id) return i;
  return -1;
}

int param_index(const DeviceSpec& d, std::string_view label) {
  for (int i = 0; i < d.count; ++i)
    if (label == d.params[i].label) return i;
  return -1;
}

int at_slot(const DeviceSpec& d, int slot) {
  for (int i = 0; i < d.count; ++i)
    if (d.params[i].slot == slot) return i;
  return -1;
}

float to_real(const ParamSpec& p, float n) {
  n = clamp01(n);
  if (p.unit == Unit::Enum || p.unit == Unit::Div) return static_cast<float>(to_index(p, n));
  if (is_log(p.unit)) return std::exp(std::log(p.lo) + n * (std::log(p.hi) - std::log(p.lo)));
  if (is_time(p.unit)) {
    float o = p.lo <= 0 ? 1.0f : 0.0f;
    return std::exp(std::log(p.lo + o) + n * (std::log(p.hi + o) - std::log(p.lo + o))) - o;
  }
  float v = p.lo + n * (p.hi - p.lo);
  if (p.unit == Unit::Int || p.unit == Unit::Semi) v = std::round(v);
  return v;
}

float to_norm(const ParamSpec& p, float v) {
  if (p.hi <= p.lo) return 0;
  if (is_log(p.unit)) return clamp01((std::log(std::max(v, p.lo)) - std::log(p.lo)) / (std::log(p.hi) - std::log(p.lo)));
  if (is_time(p.unit)) {
    float o = p.lo <= 0 ? 1.0f : 0.0f;
    return clamp01((std::log(std::max(v, p.lo) + o) - std::log(p.lo + o)) / (std::log(p.hi + o) - std::log(p.lo + o)));
  }
  return clamp01((v - p.lo) / (p.hi - p.lo));
}

float default_norm(const ParamSpec& p) { return to_norm(p, p.def); }

int steps(const ParamSpec& p) {
  switch (p.unit) {
    case Unit::Enum: case Unit::Div: return p.count;
    case Unit::Int: case Unit::Semi: return static_cast<int>(p.hi - p.lo) + 1;
    case Unit::Pct: case Unit::Bip: return static_cast<int>(p.hi - p.lo) + 1;
    default: return 0;
  }
}

int to_index(const ParamSpec& p, float n) {
  int s = steps(p);
  if (s <= 1) return 0;
  return std::clamp(static_cast<int>(std::lround(clamp01(n) * static_cast<float>(s - 1))), 0, s - 1);
}

std::string format(const ParamSpec& p, float n) {
  char b[16];
  float v = to_real(p, n);
  switch (p.unit) {
    case Unit::Enum: case Unit::Div: return p.names[to_index(p, n)];
    case Unit::Pct: std::snprintf(b, sizeof b, "%d", static_cast<int>(std::lround(v))); break;
    case Unit::Int:
      if (p.lo < 0) std::snprintf(b, sizeof b, "%+d", static_cast<int>(std::lround(v)));
      else std::snprintf(b, sizeof b, "%d", static_cast<int>(std::lround(v)));
      break;
    case Unit::Bip: case Unit::Semi: std::snprintf(b, sizeof b, "%+d", static_cast<int>(std::lround(v))); break;
    case Unit::Db:
      if (n <= 0.0f && p.lo <= -60) return "-INF";
      if (p.lo <= -24 && std::string_view(p.label) != "THRESH") std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v));
      else std::snprintf(b, sizeof b, "%+d", static_cast<int>(std::lround(v)));
      break;
    case Unit::Hz: case Unit::Ms:
      if (v < 1000) std::snprintf(b, sizeof b, "%d", static_cast<int>(std::lround(v)));
      else if (v < 9950) std::snprintf(b, sizeof b, "%.1fk", static_cast<double>(v / 1000));
      else std::snprintf(b, sizeof b, "%dk", static_cast<int>(std::lround(v / 1000)));
      break;
    case Unit::Sec:
      if (v < 9.95f) std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v));
      else if (v < 59.5f) std::snprintf(b, sizeof b, "%ds", static_cast<int>(std::lround(v)));
      else { const int t = static_cast<int>(std::lround(v)); std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60); }  // minutes, like a tape counter
      break;
    case Unit::Ratio: case Unit::Dec2: std::snprintf(b, sizeof b, "%.2f", static_cast<double>(v)); break;
    case Unit::Dec1: std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v)); break;
  }
  return b;
}

float div_beats(std::string_view s) {
  if (s == "OFF") return 0;
  bool triplet = !s.empty() && s.back() == 'T';
  if (triplet) s.remove_suffix(1);
  auto slash = s.find('/');
  if (slash == std::string_view::npos) return 1;
  float num = std::stof(std::string(s.substr(0, slash))), den = std::stof(std::string(s.substr(slash + 1)));
  float beats = 4.0f * num / den;  // whole note = 4 beats
  return triplet ? beats * 2.0f / 3.0f : beats;
}

float db_to_gain(float db) { return db <= -59.9f ? 0.0f : std::pow(10.0f, db / 20.0f); }

}  // namespace chisel::params
