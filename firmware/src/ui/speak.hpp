// The screen in words, for reading aloud: what someone would say to a friend who can't see it.
//
// A new screen is described from the top: the track, the screen, what B1-B3 do, what the knobs
// turn. After that only what I just changed is said, so turning a knob says the setting and its
// value once it's come to rest, and moving through a list says the line I'm on.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "ui/screen.hpp"

namespace magpie {

// Symbols and short forms as words. Plain ASCII, because it travels as MIDI (SysEx is 7-bit).
std::string in_words(const std::string& s);

class Speaker {
 public:
  // extra: what the cursor is on when the screen shows it only as a picture ("STEP 5, ON").
  // since_input: ms since something was last touched. Returns what to say, or "".
  std::string next(const screen::Model& m, const std::string& extra, bool playing, int64_t now, int64_t since_input);
  void from_the_top() { where_.clear(); }  // describe the whole screen next time
  static std::string describe(const screen::Model& m, const std::string& extra);

 private:
  std::string where_, overlay_, line_, extra_, waiting_;
  std::vector<std::string> cells_;
  bool playing_ = false, about_step_ = false;
  int64_t since_ = 0;
};

}  // namespace magpie
