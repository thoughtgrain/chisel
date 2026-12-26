// What MAGPIE knows about effects besides the effects themselves: the sets the PAD FX pads can play,
// and the chains of two or three that go on a track in one go.
#pragma once
#include <memory>
#include <string_view>

#include "core/params.hpp"
#include "dsp/device.hpp"

namespace magpie::engine {

// "LABEL=VALUE;LABEL=VALUE", with values as they're read on the screen.
struct RackFx { const char* id; const char* settings; };

// One pad moves up to four settings of up to four effects. Amounts are parts of a knob's whole turn.
struct PadMove { const char* device = ""; const char* param = ""; float amount = 0; };
struct PadFx { const char* tag; const char* name; PadMove moves[4]; };
constexpr int kPadCount = 12, kPadFxMax = 6;
struct PadSet {
  const char* name; const char* note;
  RackFx fx[kPadFxMax];     // how the effects are set before a pad moves them, when the track has none of its own
  PadFx pads[kPadCount];
};
extern const PadSet kPadSets[];
extern const int kPadSetCount;
int pad_set_named(std::string_view name);  // CLASSIC when there's none

struct Chain { const char* name; RackFx fx[params::kFxMax]; };
extern const Chain kChains[];
extern const int kChainCount;

std::unique_ptr<dsp::Device> make_rack_fx(const RackFx& fx);  // set up as it says

}  // namespace magpie::engine
