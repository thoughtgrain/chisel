// The start screen: the magpie, the name, and a line to say what's happening.
#pragma once
#include <string>

#include "hal/display.hpp"

namespace magpie::screen {
void splash(display::Canvas& c, const std::string& line);
}
