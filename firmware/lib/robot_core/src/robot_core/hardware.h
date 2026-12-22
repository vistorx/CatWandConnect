#pragma once

// How the servos are wired: GPIO, direction and pulse range per Axis, and the
// optional Stop button's GPIO, with the pin rules of each supported chip.
// Changing it takes a restart.

#include "robot_core/ports.h"

namespace cwc {

enum class Chip : uint8_t { Esp32, Esp32S3, Esp32C3 };

struct ServoHardware {
  uint8_t pin;
  bool inverted;         // swaps the direction: 0° becomes 180°
  uint16_t minPulseUs;   // pulse at 0°
  uint16_t maxPulseUs;   // pulse at 180°
};

constexpr uint8_t kNoPin = 0xFF;

struct HardwareConfig {
  ServoHardware axes[kAxisCount];
  uint8_t stopButtonPin = kNoPin;  // to GND through the button; kNoPin: no Stop button

  ServoHardware& axis(Axis a) { return axes[static_cast<size_t>(a)]; }
  const ServoHardware& axis(Axis a) const { return axes[static_cast<size_t>(a)]; }
};

constexpr uint16_t kMinPulseUs = 300;
constexpr uint16_t kMaxPulseUs = 2700;
constexpr uint16_t kMinPulseSpanUs = 500;

HardwareConfig defaultHardware(Chip chip);

// GPIOs that may drive a servo or read the Stop button: never flash, PSRAM,
// USB, the serial console, strapping or input-only pins. All of them have the
// internal pull-up the button needs (on these chips, only the ESP32's
// input-only GPIO 34-39 have none).
struct PinList {
  const uint8_t* pins;
  size_t count;
};
PinList allowedPins(Chip chip);
bool pinAllowed(Chip chip, uint8_t pin);

enum class HardwareError : uint8_t {
  None,
  PinNotAllowed,
  PinDuplicate,
  PulseOutOfRange,
  StopButtonPinNotAllowed,
  StopButtonPinDuplicate,  // already drives a servo
};

struct HardwareCheck {
  HardwareError error = HardwareError::None;
  Axis axis = Axis::Horizontal;  // of a servo error, see hasAxis()

  bool hasAxis() const {
    return error != HardwareError::StopButtonPinNotAllowed && error != HardwareError::StopButtonPinDuplicate;
  }
  bool ok() const { return error == HardwareError::None; }
};

HardwareCheck validateHardware(const HardwareConfig& config, Chip chip);
const char* hardwareErrorName(HardwareError error);

// True when the change mirrors or rescales the servo angles, so Travel limits
// found by Calibration no longer match the real positions.
bool invalidatesCalibration(const HardwareConfig& before, const HardwareConfig& after);

// Defaults when nothing valid for this chip is stored. The Stop button has its
// own record: the servo record keeps the format of every earlier firmware, so
// neither an update nor going back loses the servo wiring. A Stop button
// record that is missing or no longer fits means no Stop button.
HardwareConfig loadHardware(Storage& storage, Chip chip);
bool saveHardware(Storage& storage, const HardwareConfig& config, Chip chip);

}  // namespace cwc
