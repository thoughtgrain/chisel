#include "dsp/device.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "dsp/effects.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"

namespace magpie::dsp {

Device::Device(const params::DeviceSpec& s) : spec_(s) {
  for (int i = 0; i < s.count && i < params::kMaxParams; ++i) norm_[static_cast<size_t>(i)] = params::default_norm(s.params[i]);
  if (s.kind == params::DeviceKind::Source) eq_at_ = params::param_index(s, "EQ LOW");
}

void Device::set(int i, float n) {
  if (i < 0 || i >= spec_.count) return;
  norm_[static_cast<size_t>(i)] = std::clamp(n, 0.0f, 1.0f);
}

void Device::read(Settings& s) {
  for (int k = 0; k < count(); ++k) s.v[static_cast<size_t>(k)] = get(k);
  s.touch = touch;
  s.join = join;
  int n = 0;
  if (const float* m = touch_more(&n)) std::copy_n(m, n, s.into.begin());
  if (const float* m = drums(&n)) std::copy_n(m, n, s.drums.begin());
}

void Device::write(const Settings& a, const Settings* b, float t) {
  auto mix = [&](float x, float y) { return b ? lerp(x, y, t) : x; };
  auto pick = [&](float x, float y) { return b && t >= 0.5f ? y : x; };  // a choice from a list: one or the other
  const Settings& to = b ? *b : a;
  for (int k = 0; k < count(); ++k)
    if (!per_drum(k)) set(k, mix(a.v[static_cast<size_t>(k)], to.v[static_cast<size_t>(k)]));
  for (size_t k = 0; k < touch.size(); ++k) touch[k] = k == 0 ? pick(a.touch[k], to.touch[k]) : mix(a.touch[k], to.touch[k]);
  for (size_t k = 0; k < join.size(); ++k) join[k] = k == kJoinBy || k == kJoinKind ? pick(a.join[k], to.join[k]) : mix(a.join[k], to.join[k]);
  int n = 0;
  if (float* m = touch_more(&n)) for (int k = 0; k < n; ++k) m[k] = pick(a.into[static_cast<size_t>(k)], to.into[static_cast<size_t>(k)]);
  if (float* m = drums(&n)) for (int k = 0; k < n; ++k) m[k] = k < 64 && k % 8 == 1 ? pick(a.drums[static_cast<size_t>(k)], to.drums[static_cast<size_t>(k)]) : mix(a.drums[static_cast<size_t>(k)], to.drums[static_cast<size_t>(k)]);
}

void Device::tone(float* l, float* r, int n) {
  if (eq_at_ < 0 || id() == "strike") return;
  eq_.aim(eq_set([this](int i) { return v(i); }));
  eq_.run(l, r, n);
  for (int s = 0; s < n; ++s) scope_.add((l[s] + r[s]) * 0.5f);
}
void Device::eq_visual(Visual& v) const {
  v.kind = Visual::Kind::Eq;
  const auto t = eq_shown();
  v.na = 64;
  for (int i = 0; i < 64; ++i) v.a[static_cast<size_t>(i)] = SoundEq::curve(t, 20.0f * std::pow(1000.0f, static_cast<float>(i) / 63.0f));
}

int Device::P(std::string_view label) const {
  int i = params::param_index(spec_, label);
  if (i < 0) {  // a label mismatch between the map and the DSP is a programming error
    std::fprintf(stderr, "magpie: %s has no parameter %.*s\n", spec_.id, static_cast<int>(label.size()), label.data());
    std::abort();
  }
  return i;
}

std::unique_ptr<Device> (*make_more)(std::string_view id) = nullptr;

std::unique_ptr<Device> make_device(std::string_view id) {
  if (id == "empty") return std::make_unique<Empty>();
  if (id == "stream") return std::make_unique<Stream>();
  if (id == "looper") return std::make_unique<Looper>();
  if (id == "sampler") return std::make_unique<Sampler>();
  if (id == "stretch") return std::make_unique<Stretch>();
  if (id == "slicer") return std::make_unique<Slicer>();
  if (id == "shuffle") return std::make_unique<Shuffle>();
  if (id == "mosaic") return std::make_unique<Mosaic>();
  if (id == "crumbs") return std::make_unique<Crumbs>();
  if (id == "strike") return std::make_unique<Strike>();
  if (id == "lattice") return std::make_unique<Lattice>();
  if (id == "wavetable") return std::make_unique<Wavetable>();
  if (id == "swarm") return std::make_unique<Swarm>();
  if (id == "grains") return std::make_unique<Grains>();
  if (id == "resonator") return std::make_unique<Resonator>();
  if (id == "drive") return std::make_unique<Drive>();
  if (id == "echo") return std::make_unique<Echo>();
  if (const auto* s = params::find(id); s && s->kind == params::DeviceKind::Insert) return params::device_index(id) >= 0 ? std::unique_ptr<Device>(std::make_unique<InsertFx>(*s)) : make_more ? make_more(id) : nullptr;
  return make_more ? make_more(id) : nullptr;
}

void Visual::params_from(const Device& d) {
  const auto& sp = d.spec();
  for (int i = 0; i < sp.count && i < static_cast<int>(k.size()); ++i) {
    auto u = sp.params[i].unit;
    k[static_cast<size_t>(i)] = u == params::Unit::Enum || u == params::Unit::Div ? static_cast<float>(d.index(i)) : d.value(i);
  }
}

}  // namespace magpie::dsp
