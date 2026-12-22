#include <robot_core/hardware.h>
#include <robot_core/robot.h>
#include <unity.h>

#include <vector>

#include "../fakes.h"

using namespace cwc;
using namespace cwc::test;

void setUp() {}
void tearDown() {}

void test_defaults_are_valid_on_every_chip() {
  for (Chip chip : {Chip::Esp32, Chip::Esp32S3, Chip::Esp32C3}) {
    TEST_ASSERT_TRUE(validateHardware(defaultHardware(chip), chip).ok());
  }
}

void test_esp32_defaults_match_the_proof_of_concept_wiring() {
  HardwareConfig hw = defaultHardware(Chip::Esp32);
  TEST_ASSERT_EQUAL(18, hw.axis(Axis::Horizontal).pin);
  TEST_ASSERT_EQUAL(19, hw.axis(Axis::Vertical).pin);
}

void test_rejects_flash_strapping_input_only_and_usb_pins() {
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32, 6));    // flash
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32, 0));    // strapping
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32, 34));   // input-only
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32, 1));    // serial console
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32S3, 19)); // USB
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32S3, 35)); // octal PSRAM
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32C3, 9));  // strapping
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32C3, 18)); // USB
  TEST_ASSERT_TRUE(pinAllowed(Chip::Esp32, 25));
  TEST_ASSERT_TRUE(pinAllowed(Chip::Esp32S3, 18));
  TEST_ASSERT_TRUE(pinAllowed(Chip::Esp32C3, 4));
}

void test_rejects_a_pin_the_chip_cannot_use() {
  HardwareConfig hw = defaultHardware(Chip::Esp32C3);
  hw.axis(Axis::Vertical).pin = 19;

  HardwareCheck check = validateHardware(hw, Chip::Esp32C3);

  TEST_ASSERT_TRUE(check.error == HardwareError::PinNotAllowed);
  TEST_ASSERT_TRUE(check.axis == Axis::Vertical);
}

void test_rejects_both_servos_on_one_pin() {
  HardwareConfig hw = defaultHardware(Chip::Esp32);
  hw.axis(Axis::Vertical).pin = 18;

  TEST_ASSERT_TRUE(validateHardware(hw, Chip::Esp32).error == HardwareError::PinDuplicate);
}

void test_rejects_bad_pulse_ranges() {
  HardwareConfig hw = defaultHardware(Chip::Esp32);
  hw.axis(Axis::Horizontal).minPulseUs = 100;
  TEST_ASSERT_TRUE(validateHardware(hw, Chip::Esp32).error == HardwareError::PulseOutOfRange);

  hw = defaultHardware(Chip::Esp32);
  hw.axis(Axis::Vertical).maxPulseUs = 900;  // below min + span
  TEST_ASSERT_TRUE(validateHardware(hw, Chip::Esp32).error == HardwareError::PulseOutOfRange);
}

void test_inversion_or_pulse_change_invalidates_calibration_but_pins_do_not() {
  HardwareConfig before = defaultHardware(Chip::Esp32);

  HardwareConfig pins = before;
  pins.axis(Axis::Horizontal).pin = 25;
  TEST_ASSERT_FALSE(invalidatesCalibration(before, pins));

  HardwareConfig inverted = before;
  inverted.axis(Axis::Vertical).inverted = true;
  TEST_ASSERT_TRUE(invalidatesCalibration(before, inverted));

  HardwareConfig pulse = before;
  pulse.axis(Axis::Horizontal).maxPulseUs = 2400;
  TEST_ASSERT_TRUE(invalidatesCalibration(before, pulse));
}

void test_saved_hardware_survives_a_reboot() {
  FakeStorage storage;
  HardwareConfig hw = defaultHardware(Chip::Esp32);
  hw.axis(Axis::Horizontal).pin = 25;
  hw.axis(Axis::Horizontal).inverted = true;

  saveHardware(storage, hw, Chip::Esp32);
  HardwareConfig loaded = loadHardware(storage, Chip::Esp32);

  TEST_ASSERT_EQUAL(25, loaded.axis(Axis::Horizontal).pin);
  TEST_ASSERT_TRUE(loaded.axis(Axis::Horizontal).inverted);
}

void test_hardware_from_another_chip_falls_back_to_defaults() {
  FakeStorage storage;
  HardwareConfig hw = defaultHardware(Chip::Esp32);
  hw.axis(Axis::Horizontal).pin = 25;
  saveHardware(storage, hw, Chip::Esp32);

  HardwareConfig loaded = loadHardware(storage, Chip::Esp32C3);

  TEST_ASSERT_EQUAL(4, loaded.axis(Axis::Horizontal).pin);
}

void test_invalidating_calibration_restores_default_limits() {
  FakeMotorDriver motors;
  FakeClock clock;
  FakeStorage storage;
  FakeRandom random;
  Robot robot(motors, clock, storage, random);
  robot.begin();
  RobotSettings s = robot.settings();
  s.axis(Axis::Horizontal).travel = {20, 160};
  s.calibrated = true;
  saveSettings(storage, s);
  robot.begin();
  TEST_ASSERT_EQUAL_FLOAT(160, robot.travelLimits(Axis::Horizontal).max);

  robot.invalidateCalibration();

  TEST_ASSERT_EQUAL_FLOAT(kDefaultTravel.max, robot.travelLimits(Axis::Horizontal).max);
  TEST_ASSERT_FALSE(loadSettings(storage).calibrated);
}

// --- Stop button ------------------------------------------------------------------

namespace {

// Horizontal on GPIO 25, reversed, 500-2500 us; Vertical on GPIO 26,
// 600-2400 us, exactly as firmware up to 0.3.0-beta.3 stored it on an ESP32.
const std::vector<uint8_t> kStoredBefore = {
    0x31, 0x43, 0x57, 0x48, 0x01, 0x00, 0x00, 0x0c,  // "HWC1", version 1, ESP32, 12 bytes
    25,   1,    0xf4, 0x01, 0xc4, 0x09,              // Horizontal
    26,   0,    0x58, 0x02, 0x60, 0x09,              // Vertical
};

HardwareConfig withStopButton(uint8_t pin) {
  HardwareConfig hw = defaultHardware(Chip::Esp32);
  hw.stopButtonPin = pin;
  return hw;
}

}  // namespace

void test_no_stop_button_by_default() {
  for (Chip chip : {Chip::Esp32, Chip::Esp32S3, Chip::Esp32C3}) {
    TEST_ASSERT_EQUAL(kNoPin, defaultHardware(chip).stopButtonPin);
  }
  TEST_ASSERT_FALSE(pinAllowed(Chip::Esp32, kNoPin));
}

void test_wiring_stored_by_earlier_firmware_loads_unchanged() {
  FakeStorage storage;
  storage.blobs["hw"] = kStoredBefore;

  HardwareConfig hw = loadHardware(storage, Chip::Esp32);

  TEST_ASSERT_EQUAL(25, hw.axis(Axis::Horizontal).pin);
  TEST_ASSERT_TRUE(hw.axis(Axis::Horizontal).inverted);
  TEST_ASSERT_EQUAL(500, hw.axis(Axis::Horizontal).minPulseUs);
  TEST_ASSERT_EQUAL(2500, hw.axis(Axis::Horizontal).maxPulseUs);
  TEST_ASSERT_EQUAL(26, hw.axis(Axis::Vertical).pin);
  TEST_ASSERT_FALSE(hw.axis(Axis::Vertical).inverted);
  TEST_ASSERT_EQUAL(600, hw.axis(Axis::Vertical).minPulseUs);
  TEST_ASSERT_EQUAL(2400, hw.axis(Axis::Vertical).maxPulseUs);
  TEST_ASSERT_EQUAL(kNoPin, hw.stopButtonPin);
}

// Going back to an earlier firmware must not lose the servo wiring either.
void test_earlier_firmware_can_still_read_the_servo_wiring() {
  FakeStorage storage;
  storage.blobs["hw"] = kStoredBefore;
  HardwareConfig hw = loadHardware(storage, Chip::Esp32);
  hw.stopButtonPin = 27;

  TEST_ASSERT_TRUE(saveHardware(storage, hw, Chip::Esp32));

  TEST_ASSERT_TRUE(storage.blobs["hw"] == kStoredBefore);
}

void test_the_stop_button_pin_survives_a_reboot_and_can_be_removed() {
  FakeStorage storage;
  saveHardware(storage, withStopButton(27), Chip::Esp32);
  TEST_ASSERT_EQUAL(27, loadHardware(storage, Chip::Esp32).stopButtonPin);

  saveHardware(storage, withStopButton(kNoPin), Chip::Esp32);
  TEST_ASSERT_EQUAL(kNoPin, loadHardware(storage, Chip::Esp32).stopButtonPin);
}

void test_a_stop_button_record_that_does_not_fit_leaves_the_servo_wiring() {
  // Stored for another chip.
  FakeStorage storage;
  saveHardware(storage, withStopButton(27), Chip::Esp32);
  TEST_ASSERT_EQUAL(kNoPin, loadHardware(storage, Chip::Esp32C3).stopButtonPin);

  // An earlier firmware, in between, moved a servo to the Stop button's pin.
  storage.blobs["hw"] = kStoredBefore;
  saveHardware(storage, withStopButton(25), Chip::Esp32);
  storage.blobs["hw"] = kStoredBefore;
  HardwareConfig hw = loadHardware(storage, Chip::Esp32);
  TEST_ASSERT_EQUAL(kNoPin, hw.stopButtonPin);
  TEST_ASSERT_EQUAL(25, hw.axis(Axis::Horizontal).pin);
  TEST_ASSERT_EQUAL(26, hw.axis(Axis::Vertical).pin);
}

void test_rejects_a_stop_button_pin_the_chip_cannot_use() {
  TEST_ASSERT_TRUE(validateHardware(withStopButton(27), Chip::Esp32).ok());
  for (uint8_t pin : {0, 6, 34, 39}) {  // strapping, flash, input-only without a pull-up
    HardwareCheck check = validateHardware(withStopButton(pin), Chip::Esp32);
    TEST_ASSERT_TRUE(check.error == HardwareError::StopButtonPinNotAllowed);
  }
  TEST_ASSERT_EQUAL_STRING("stop_button_pin_not_allowed", hardwareErrorName(HardwareError::StopButtonPinNotAllowed));
}

void test_rejects_a_stop_button_on_a_servo_pin() {
  for (uint8_t pin : {18, 19}) {
    HardwareCheck check = validateHardware(withStopButton(pin), Chip::Esp32);
    TEST_ASSERT_TRUE(check.error == HardwareError::StopButtonPinDuplicate);
  }
  TEST_ASSERT_EQUAL_STRING("stop_button_pin_duplicate", hardwareErrorName(HardwareError::StopButtonPinDuplicate));
}

// The button relies on the internal pull-up. On the ESP32, GPIO 34-39 have
// none; on the S3 and C3 every GPIO has one.
void test_every_allowed_pin_has_an_internal_pull_up() {
  PinList list = allowedPins(Chip::Esp32);
  for (size_t i = 0; i < list.count; ++i) TEST_ASSERT_LESS_THAN(34, list.pins[i]);
}

void test_the_stop_button_pin_does_not_invalidate_calibration() {
  TEST_ASSERT_FALSE(invalidatesCalibration(withStopButton(kNoPin), withStopButton(27)));
  TEST_ASSERT_FALSE(invalidatesCalibration(withStopButton(27), withStopButton(kNoPin)));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_are_valid_on_every_chip);
  RUN_TEST(test_esp32_defaults_match_the_proof_of_concept_wiring);
  RUN_TEST(test_rejects_flash_strapping_input_only_and_usb_pins);
  RUN_TEST(test_rejects_a_pin_the_chip_cannot_use);
  RUN_TEST(test_rejects_both_servos_on_one_pin);
  RUN_TEST(test_rejects_bad_pulse_ranges);
  RUN_TEST(test_inversion_or_pulse_change_invalidates_calibration_but_pins_do_not);
  RUN_TEST(test_saved_hardware_survives_a_reboot);
  RUN_TEST(test_hardware_from_another_chip_falls_back_to_defaults);
  RUN_TEST(test_invalidating_calibration_restores_default_limits);
  RUN_TEST(test_no_stop_button_by_default);
  RUN_TEST(test_wiring_stored_by_earlier_firmware_loads_unchanged);
  RUN_TEST(test_earlier_firmware_can_still_read_the_servo_wiring);
  RUN_TEST(test_the_stop_button_pin_survives_a_reboot_and_can_be_removed);
  RUN_TEST(test_a_stop_button_record_that_does_not_fit_leaves_the_servo_wiring);
  RUN_TEST(test_rejects_a_stop_button_pin_the_chip_cannot_use);
  RUN_TEST(test_rejects_a_stop_button_on_a_servo_pin);
  RUN_TEST(test_every_allowed_pin_has_an_internal_pull_up);
  RUN_TEST(test_the_stop_button_pin_does_not_invalidate_calibration);
  return UNITY_END();
}
