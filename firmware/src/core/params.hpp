// Parameters: every device's pages, units, ranges and defaults, generated from
// docs/data/chisel-map.json by tools/gen_params.py, plus the maths to turn a
// knob position (0-1) into a value the DSP uses and text the screen shows.
#pragma once
#include <string>
#include <string_view>

namespace chisel::params {

// Settings a device can have: five pages of six on the screen.
inline constexpr int kMaxParams = 30;
inline constexpr int kEqPage = 90;         // slots from here are the EQ page: LOW, MID, HIGH, LOW CUT, MID HZ, HIGH CUT
inline constexpr int kEnvelopePage = 100;  // slots from here on are the ENVELOPE page: ENVELOPE, ATTACK, DECAY, SUSTAIN, RELEASE and one more

enum class Unit { Pct, Bip, Int, Semi, Db, Hz, Ms, Sec, Ratio, Dec1, Dec2, Div, Enum };
enum class DeviceKind { Source, Core, Insert };

struct ParamSpec {
  const char* label;
  Unit unit;
  float lo, hi, def;          // in the unit; for Enum/Div, indexes
  const char* const* names;   // Enum/Div only
  int count;                  // number of names
  int slot;                   // page * 8 + row * 4 + column
};

struct DeviceSpec {
  const char* id;
  const char* name;
  DeviceKind kind;
  int cost;                   // DSP budget, percent
  int pages;
  const ParamSpec* params;
  int count;
  const char* actions[4];
  const char* visual;
};

struct VoiceModels { const char* name; const char* const* models; int count; };

#include "../../gen/devices.inc"

const DeviceSpec* find(std::string_view id);
// Devices that aren't in the table above: the ones from files (src/modules). They answer to the
// same names everywhere, so the rest of CHISEL doesn't know the difference.
extern const DeviceSpec* (*find_more)(std::string_view id);
int device_index(std::string_view id);              // into kDevices, -1 if unknown
int param_index(const DeviceSpec& d, std::string_view label);  // -1 if absent
int at_slot(const DeviceSpec& d, int slot);          // param index at a page slot, -1 if empty

float to_real(const ParamSpec& p, float norm);
float to_norm(const ParamSpec& p, float real);
float default_norm(const ParamSpec& p);
int steps(const ParamSpec& p);                       // discrete positions, 0 = continuous
int to_index(const ParamSpec& p, float norm);        // Enum/Div/Int
std::string format(const ParamSpec& p, float norm);  // at most 6 characters

// Musical divisions (Div names) as quarter-note beats: "1/16" = 0.25.
float div_beats(std::string_view name);
float db_to_gain(float db);

}  // namespace chisel::params
