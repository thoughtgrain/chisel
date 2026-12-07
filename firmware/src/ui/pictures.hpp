// Per-device pictures: one drawing for each insert and each sample engine.
//
// Each picture reads the device's own parameter values and live state (see
// dsp::Visual) and draws what the device is doing to the sound, so two
// effects never share a drawing and turning a knob always changes it.
#pragma once
#include "dsp/device.hpp"
#include "hal/display.hpp"

namespace chisel::pictures {

// The insert named by v.effect. Returns false for an id it doesn't know.
bool insert(display::Canvas& c, const dsp::Visual& v, display::Rect area);

// STREAM, LOOPER, SAMPLER and STRETCH (v.kind says which).
void sample(display::Canvas& c, const dsp::Visual& v, display::Rect area);

}  // namespace chisel::pictures
