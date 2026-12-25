// The POWER button. Akai's app is what normally listens for it, and that's stopped while MAGPIE
// runs, so MAGPIE has to. It's an ordinary Linux key (KEY_POWER, from the power chip's own driver),
// and holding it down until the unit goes dark still works whatever the software is doing.
#pragma once
#include <vector>

namespace magpie::power {

class Button {
 public:
  Button();   // every input device that has the key, held for this program alone while it runs
  ~Button();  // and given back, so Akai's app has it again
  Button(const Button&) = delete;
  Button& operator=(const Button&) = delete;
  bool found() const { return !fds_.empty(); }
  bool pressed();  // true once a press. Never waits

 private:
  std::vector<int> fds_;
};

bool switch_off();  // asks the system to shut down in order. Everything has to be saved first

}  // namespace magpie::power
