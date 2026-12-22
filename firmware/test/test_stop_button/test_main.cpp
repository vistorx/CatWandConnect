// The Stop button: when a press counts, and what it does to the robot.

#include <robot_core/robot.h>
#include <robot_core/stop_button.h>
#include <unity.h>

#include "../fakes.h"

using namespace cwc;
using namespace cwc::test;

namespace {

struct ButtonRig {
  FakeClock clock;
  StopButton button{clock};
  int presses = 0;

  // Polls every 5 ms, like the main loop.
  void hold(bool down, uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 5) {
      if (button.update(down)) ++presses;
      clock.advance(5);
    }
  }
};

}  // namespace

void setUp() {}
void tearDown() {}

struct RobotRig {
  FakeMotorDriver motors;
  FakeClock clock;
  FakeStorage storage;
  FakeRandom random;
  FakePlayObserver observer;
  Robot robot{motors, clock, storage, random};

  RobotRig() {
    RobotSettings s = defaultSettings();
    s.calibrated = true;
    saveSettings(storage, s);
    robot.setPlayObserver(&observer);
    robot.begin();
  }

  void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 10) {
      clock.advance(10);
      robot.tick();
    }
  }

  // Milliseconds until the wand rests at the Stow position.
  uint32_t stowTime() {
    uint32_t ms = 0;
    for (; robot.activity() == Activity::Stowing && ms < 60000; ms += 10) run(10);
    return ms;
  }
};

void assertPressStows(RobotRig& rig) {
  TEST_ASSERT_TRUE(rig.robot.pressStopButton());
  TEST_ASSERT_TRUE(rig.robot.activity() == Activity::Stowing);
  rig.robot.manualMove(1, 1);  // can't be interrupted
  rig.run(15000);
  TEST_ASSERT_TRUE(rig.robot.activity() == Activity::Idle);
  for (Axis axis : kAxes) {
    TEST_ASSERT_EQUAL_FLOAT(rig.robot.settings().axis(axis).stow, rig.robot.position(axis));
    TEST_ASSERT_FALSE(rig.robot.held(axis));
  }
}

// --- When a press counts --------------------------------------------------------

void test_a_press_fires_while_the_button_is_still_down() {
  ButtonRig rig;
  rig.hold(false, 100);
  TEST_ASSERT_EQUAL(0, rig.presses);
  rig.hold(true, 40);
  TEST_ASSERT_EQUAL(1, rig.presses);
}

void test_a_held_button_fires_once() {
  ButtonRig rig;
  rig.hold(false, 100);
  rig.hold(true, 60000);
  rig.hold(false, 100);
  TEST_ASSERT_EQUAL(1, rig.presses);
}

void test_each_press_fires() {
  ButtonRig rig;
  rig.hold(false, 100);
  for (int i = 0; i < 3; ++i) {
    rig.hold(true, 80);
    rig.hold(false, 80);
  }
  TEST_ASSERT_EQUAL(3, rig.presses);
}

void test_contact_bounce_counts_as_one_press() {
  ButtonRig rig;
  rig.hold(false, 100);
  for (int i = 0; i < 4; ++i) {  // pressing
    rig.hold(true, 10);
    rig.hold(false, 5);
  }
  TEST_ASSERT_EQUAL(0, rig.presses);
  rig.hold(true, 100);
  TEST_ASSERT_EQUAL(1, rig.presses);
  for (int i = 0; i < 4; ++i) {  // releasing
    rig.hold(false, 10);
    rig.hold(true, 5);
  }
  rig.hold(false, 100);
  TEST_ASSERT_EQUAL(1, rig.presses);
}

// Interference on the wire, e.g. when a servo starts.
void test_a_spike_shorter_than_a_press_is_ignored() {
  ButtonRig rig;
  rig.hold(false, 100);
  rig.hold(true, 25);
  rig.hold(false, 100);
  TEST_ASSERT_EQUAL(0, rig.presses);
}

void test_held_or_stuck_at_boot_never_fires_until_released_once() {
  ButtonRig rig;
  rig.hold(true, 60000);
  TEST_ASSERT_EQUAL(0, rig.presses);
  rig.hold(false, 10);  // a bounce is not a release
  rig.hold(true, 1000);
  TEST_ASSERT_EQUAL(0, rig.presses);
  rig.hold(false, 100);
  TEST_ASSERT_EQUAL(0, rig.presses);
  rig.hold(true, 100);
  TEST_ASSERT_EQUAL(1, rig.presses);
}

void test_works_across_the_millisecond_counter_wrap() {
  ButtonRig rig;
  rig.clock.now = 0xFFFFFF90u;  // 112 ms before the wrap
  rig.hold(false, 100);
  rig.hold(true, 60);
  TEST_ASSERT_EQUAL(1, rig.presses);
}

// --- What a press does ----------------------------------------------------------

void test_a_press_stows_from_every_activity() {
  RobotRig rig;
  rig.run(15000);
  rig.robot.manualGoto(Axis::Horizontal, 110);  // left away from Stow, idle
  rig.run(5000);
  TEST_ASSERT_TRUE(rig.robot.activity() == Activity::Idle);
  assertPressStows(rig);

  rig.robot.manualMove(1, 0);
  rig.run(300);
  TEST_ASSERT_TRUE(rig.robot.activity() == Activity::Manual);
  assertPressStows(rig);

  rig.robot.startPlaySession(10);
  rig.run(1000);
  TEST_ASSERT_TRUE(rig.robot.activity() == Activity::Playing);
  assertPressStows(rig);

  rig.robot.startCalibration();
  rig.run(1000);
  TEST_ASSERT_TRUE(rig.robot.activity() == Activity::Calibrating);
  assertPressStows(rig);
  TEST_ASSERT_TRUE(rig.robot.calibrationStep() == CalibrationStep::None);
  TEST_ASSERT_TRUE(rig.robot.settings().calibrated);  // the saved one is kept

  rig.robot.startSpeedTuning(Axis::Horizontal, SpeedBound::Maximum);
  rig.run(1000);
  TEST_ASSERT_TRUE(rig.robot.activity() == Activity::TuningSpeed);
  assertPressStows(rig);

  rig.robot.startAccelTuning(Axis::Vertical);
  rig.run(1000);
  TEST_ASSERT_TRUE(rig.robot.tuningAccel());
  assertPressStows(rig);
}

void test_a_press_during_a_play_session_reports_one_stop() {
  RobotRig rig;
  rig.run(15000);
  rig.robot.startPlaySession(10);
  rig.run(1000);
  rig.robot.pressStopButton();
  rig.robot.pressStopButton();
  rig.run(15000);
  TEST_ASSERT_EQUAL(2, rig.observer.reports.size());
  TEST_ASSERT_TRUE(rig.observer.reports[1].event == PlayEvent::Stopped);
  TEST_ASSERT_TRUE(rig.observer.reports[1].cause == PlayCause::Stow);
}

// The power-up Stow crawls: a press must not speed it up.
void test_a_press_during_a_stow_changes_nothing() {
  RobotRig first;
  first.run(15000);
  first.robot.manualGoto(Axis::Horizontal, 120);
  first.run(5000);

  RobotRig untouched, pressed;
  untouched.storage = first.storage;
  untouched.robot.begin();
  pressed.storage = first.storage;
  pressed.robot.begin();
  untouched.run(100);
  pressed.run(100);
  TEST_ASSERT_TRUE(pressed.robot.activity() == Activity::Stowing);
  TEST_ASSERT_FALSE(pressed.robot.pressStopButton());
  uint32_t expected = untouched.stowTime();
  TEST_ASSERT_GREATER_THAN(1000, expected);
  TEST_ASSERT_EQUAL(expected, pressed.stowTime());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_a_press_fires_while_the_button_is_still_down);
  RUN_TEST(test_a_held_button_fires_once);
  RUN_TEST(test_each_press_fires);
  RUN_TEST(test_contact_bounce_counts_as_one_press);
  RUN_TEST(test_a_spike_shorter_than_a_press_is_ignored);
  RUN_TEST(test_held_or_stuck_at_boot_never_fires_until_released_once);
  RUN_TEST(test_works_across_the_millisecond_counter_wrap);
  RUN_TEST(test_a_press_stows_from_every_activity);
  RUN_TEST(test_a_press_during_a_play_session_reports_one_stop);
  RUN_TEST(test_a_press_during_a_stow_changes_nothing);
  return UNITY_END();
}
