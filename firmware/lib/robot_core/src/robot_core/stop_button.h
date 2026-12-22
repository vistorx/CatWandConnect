#pragma once

// The Stop button: an optional push button on the robot that Stows the wand
// (CONTEXT.md). Pure: the firmware polls the pin and passes its level in;
// Robot::pressStopButton() does the rest.

#include "robot_core/ports.h"

namespace cwc {

class StopButton {
 public:
  // The level must hold this long to count, so contact bounce and
  // interference on the wire don't.
  static constexpr uint32_t kDebounceMs = 30;

  explicit StopButton(Clock& clock) : clock_(clock) {}

  // Call it often from the main loop with whether the button is down now.
  // True once per press, while the button is still down. A button held or
  // stuck since boot doesn't count until it has been released once.
  bool update(bool down);

 private:
  Clock& clock_;
  // Taken as pressed at boot, so only a release arms it.
  bool pressed_ = true;  // debounced
  bool down_ = true;     // as last read
  uint32_t changedMs_ = 0;
};

}  // namespace cwc
