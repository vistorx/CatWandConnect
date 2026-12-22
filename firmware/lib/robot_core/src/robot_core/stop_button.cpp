#include "robot_core/stop_button.h"

namespace cwc {

bool StopButton::update(bool down) {
  uint32_t now = clock_.nowMs();
  if (down != down_) {
    down_ = down;
    changedMs_ = now;
  }
  if (down_ == pressed_ || now - changedMs_ < kDebounceMs) return false;
  pressed_ = down_;
  return pressed_;
}

}  // namespace cwc
