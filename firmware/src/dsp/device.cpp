#include "dsp/device.hpp"

#include <cstdio>
#include <cstdlib>

#include "dsp/effects.hpp"
#include "dsp/sources.hpp"

namespace chisel::dsp {

Device::Device(const params::DeviceSpec& s) : spec_(s) {
  for (int i = 0; i < s.count && i < 16; ++i) norm_[static_cast<size_t>(i)] = params::default_norm(s.params[i]);
}

void Device::set(int i, float n) {
  if (i < 0 || i >= spec_.count) return;
  norm_[static_cast<size_t>(i)] = std::clamp(n, 0.0f, 1.0f);
}

int Device::P(std::string_view label) const {
  int i = params::param_index(spec_, label);
  if (i < 0) {  // a label mismatch between the map and the DSP is a programming error
    std::fprintf(stderr, "chisel: %s has no parameter %.*s\n", spec_.id, static_cast<int>(label.size()), label.data());
    std::abort();
  }
  return i;
}

std::unique_ptr<Device> make_device(std::string_view id) {
  if (id == "empty") return std::make_unique<Empty>();
  if (id == "stream") return std::make_unique<Stream>();
  if (id == "looper") return std::make_unique<Looper>();
  if (id == "sampler") return std::make_unique<Sampler>();
  if (id == "stretch") return std::make_unique<Stretch>();
  if (id == "strike") return std::make_unique<Strike>();
  if (id == "lattice") return std::make_unique<Lattice>();
  if (id == "wavetable") return std::make_unique<Wavetable>();
  if (id == "swarm") return std::make_unique<Swarm>();
  if (id == "grains") return std::make_unique<Grains>();
  if (id == "resonator") return std::make_unique<Resonator>();
  if (id == "drive") return std::make_unique<Drive>();
  if (id == "echo") return std::make_unique<Echo>();
  if (const auto* s = params::find(id); s && s->kind == params::DeviceKind::Insert) return std::make_unique<InsertFx>(*s);
  return nullptr;
}

void Visual::params_from(const Device& d) {
  const auto& sp = d.spec();
  for (int i = 0; i < sp.count && i < static_cast<int>(k.size()); ++i) {
    auto u = sp.params[i].unit;
    k[static_cast<size_t>(i)] = u == params::Unit::Enum || u == params::Unit::Div ? static_cast<float>(d.index(i)) : d.value(i);
  }
}

}  // namespace chisel::dsp
