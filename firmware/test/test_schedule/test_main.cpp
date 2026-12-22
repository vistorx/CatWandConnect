// The Schedule: Time slots, the guards of automatic starts and the Next Play
// session (lib/schedule).

#include <ArduinoJson.h>
#include <schedule/schedule.h>
#include <unity.h>

#include "../fakes.h"

using namespace schedule;
using cwc::test::FakeClock;
using cwc::test::FakeStorage;
using play_journal::Journal;
using play_journal::Reason;
using play_journal::RobotClock;
using play_journal::Source;
using play_journal::What;
using play_journal::ZoneOffsets;

namespace {

// Paris: UTC+2, UTC+1 from Sunday 2026-10-25 03:00 (01:00 UTC), UTC+2 from
// Sunday 2027-03-28 02:00 (01:00 UTC).
constexpr int64_t kFriday18h = 1792771200;  // 2026-10-23 18:00 in Paris
constexpr int64_t kAutumnChange = 1792890000;
constexpr int64_t kSpringChange = 1806195600;
constexpr int64_t kMinute = 60;
constexpr int64_t kHour = 3600;
constexpr int64_t kDay = 86400;

constexpr uint8_t kMonday = 1, kFriday = 16, kSaturday = 32, kSunday = 64, kEveryDay = 127;

const Situation kIdle{true, false, true};

ZoneOffsets paris() {
  ZoneOffsets zone;
  zone.count = 3;
  zone.entries[0] = {1790000000u, 120};
  zone.entries[1] = {static_cast<uint32_t>(kAutumnChange), 60};
  zone.entries[2] = {static_cast<uint32_t>(kSpringChange), 120};
  return zone;
}

TimeSlot slot(int hour, int minute, uint8_t days, uint8_t minutes = 0) {
  return {static_cast<uint16_t>(hour * 60 + minute), days, minutes};
}

struct Rig {
  FakeClock uptime;
  FakeStorage storage;
  RobotClock clock{uptime};
  Journal journal{storage, clock};
  Scheduler scheduler{storage, clock, journal};
  int decisions = 0;

  // No guard unless a test sets it, so each test shows one rule.
  explicit Rig(std::initializer_list<TimeSlot> slots = {}) {
    journal.begin();
    scheduler.begin();
    Config config = scheduler.config();
    config.zone = "Europe/Paris";
    config.offsets = paris();
    config.restMinutes = 0;
    config.dailyLimit = 0;
    for (const TimeSlot& s : slots) config.slots[config.count++] = s;
    TEST_ASSERT_TRUE(scheduler.save(config));
  }

  void change(void (*edit)(Config&)) {
    Config config = scheduler.config();
    edit(config);
    TEST_ASSERT_NULL(validate(config));
    TEST_ASSERT_TRUE(scheduler.save(config));
  }

  void setTime(int64_t epochS) { TEST_ASSERT_TRUE(clock.set(epochS * 1000, 0, "Europe/Paris")); }
  int64_t now() { return clock.nowMs() / 1000; }

  // Runs the main loop until `epochS`; the last decision that isn't Nothing.
  Decision runUntil(int64_t epochS, const Situation& situation = kIdle, uint32_t stepMs = 1000) {
    Decision last = scheduler.tick(situation);
    decisions = last.what != Decision::Nothing;
    while (clock.nowMs() < epochS * 1000) {
      uptime.advance(stepMs);
      Decision d = scheduler.tick(situation);
      if (d.what != Decision::Nothing) {
        last = d;
        ++decisions;
      }
    }
    return last;
  }

  // What happens at the 18:00 slot of Friday.
  Decision atSlot(const Situation& situation = kIdle) {
    setTime(kFriday18h - 5);
    return runUntil(kFriday18h + 5, situation);
  }
};

void assertSkipped(const Decision& d, Reason reason) {
  TEST_ASSERT_TRUE(d.what == Decision::Skip);
  TEST_ASSERT_EQUAL_STRING(reasonName(reason), reasonName(d.reason));
}

const char* apply(const std::string& json, Config& config) {
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, json));
  return applyJson(doc.as<JsonObjectConst>(), config);
}

}  // namespace

void setUp() {}
void tearDown() {}

// --- Which slot, when -----------------------------------------------------------

void test_a_slot_starts_a_session_at_its_exact_minute() {
  Rig rig({slot(18, 0, kEveryDay, 15)});
  rig.setTime(kFriday18h - 90);
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h - 1).what == Decision::Nothing);
  Decision d = rig.runUntil(kFriday18h);
  TEST_ASSERT_TRUE(d.what == Decision::Start);
  TEST_ASSERT_EQUAL(15, d.minutes);
  rig.runUntil(kFriday18h + 10 * kMinute);
  TEST_ASSERT_EQUAL(0, rig.decisions);  // once
}

void test_a_slot_without_its_own_duration_says_so() {
  Rig rig({slot(18, 0, kEveryDay)});
  TEST_ASSERT_EQUAL(0, rig.atSlot().minutes);  // the Session duration
}

void test_the_slot_of_the_right_time_and_day_is_picked() {
  Rig rig({slot(18, 0, kSaturday, 5), slot(18, 0, kFriday, 20), slot(18, 1, kFriday, 30)});
  TEST_ASSERT_EQUAL(20, rig.atSlot().minutes);
}

void test_a_slot_at_midnight_belongs_to_the_day_that_starts() {
  Rig rig({slot(0, 0, kSaturday, 7)});
  rig.setTime(kFriday18h);
  Decision d = rig.runUntil(kFriday18h + 6 * kHour + 1);
  TEST_ASSERT_TRUE(d.what == Decision::Start);
  TEST_ASSERT_EQUAL(7, d.minutes);
}

void test_every_day_of_the_week_wraps_around() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.setTime(kFriday18h - 5);
  // 8 days later, an hour later in UTC since Sunday.
  rig.runUntil(kFriday18h + 8 * kDay + kHour + 5, kIdle, 5000);
  TEST_ASSERT_EQUAL(9, rig.decisions);
}

void test_nothing_starts_with_the_schedule_off_or_without_slots() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.change([](Config& c) { c.enabled = false; });
  TEST_ASSERT_TRUE(rig.atSlot().what == Decision::Nothing);
  Rig empty;
  TEST_ASSERT_TRUE(empty.atSlot().what == Decision::Nothing);
}

// --- Clock ------------------------------------------------------------------------

void test_nothing_starts_while_the_clock_is_unset() {
  Rig rig({slot(18, 0, kEveryDay)});
  for (int i = 0; i < 3 * 1440; ++i) {
    rig.uptime.advance(30000);
    TEST_ASSERT_TRUE(rig.scheduler.tick(kIdle).what == Decision::Nothing);
  }
  TEST_ASSERT_EQUAL_INT64(0, rig.scheduler.next());
}

void test_a_slot_missed_while_the_clock_was_unset_is_not_caught_up() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.setTime(kFriday18h + 10);  // within the slot's minute, but past its start
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + kHour).what == Decision::Nothing);
}

void test_a_clock_moved_past_a_slot_skips_it() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.setTime(kFriday18h - kHour);
  rig.runUntil(kFriday18h - 30 * kMinute);
  rig.setTime(kFriday18h + 20);  // even into its very minute
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + kHour).what == Decision::Nothing);
}

void test_a_small_correction_over_the_start_doesn_t_lose_the_slot() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.setTime(kFriday18h - 10);
  rig.runUntil(kFriday18h - 3);
  rig.setTime(kFriday18h + 2);  // a page opened: the clock was 5 s slow
  TEST_ASSERT_TRUE(rig.scheduler.tick(kIdle).what == Decision::Start);
}

void test_a_clock_moved_back_never_starts_a_slot_twice() {
  Rig rig({slot(18, 0, kEveryDay)});
  TEST_ASSERT_TRUE(rig.atSlot().what == Decision::Start);
  rig.setTime(kFriday18h - 3);
  TEST_ASSERT_EQUAL_INT64(kFriday18h + kDay, rig.scheduler.next());
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + 5).what == Decision::Nothing);
  rig.setTime(kFriday18h - kHour);
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + 5).what == Decision::Nothing);
  // The next day is another start.
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + kDay).what == Decision::Start);
}

void test_a_clock_that_was_a_year_ahead_doesn_t_block_the_schedule() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.setTime(kFriday18h + 365 * kDay);
  rig.runUntil(kFriday18h + 366 * kDay, kIdle, 5000);
  TEST_ASSERT_TRUE(rig.atSlot().what == Decision::Start);
}

void test_a_restart_right_after_a_start_doesn_t_repeat_it() {
  Rig rig({slot(18, 0, kEveryDay)});
  TEST_ASSERT_TRUE(rig.atSlot().what == Decision::Start);
  rig.journal.record(What::Started, Source::Schedule);

  FakeClock uptime;  // power cut; the phone that sets the time runs slow
  RobotClock clock{uptime};
  Journal journal{rig.storage, clock};
  Scheduler next{rig.storage, clock, journal};
  journal.begin();
  next.begin();
  TEST_ASSERT_EQUAL(1, next.config().count);
  clock.set((kFriday18h - 20) * 1000, 120, "Europe/Paris");
  for (int i = 0; i < 60; ++i) {
    TEST_ASSERT_TRUE(next.tick(kIdle).what == Decision::Nothing);
    uptime.advance(1000);
  }
}

void test_the_millisecond_counter_wrap_changes_nothing() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.uptime.now = 0xFFFFFFFFu - 2000;  // wraps 2 s from now
  rig.clock.uptimeMs();
  rig.setTime(kFriday18h - 5);
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + 5).what == Decision::Start);
  TEST_ASSERT_EQUAL(1, rig.decisions);
  TEST_ASSERT_EQUAL_INT64(kFriday18h + kDay, rig.scheduler.next());
}

// --- Summer time ------------------------------------------------------------------

void test_a_slot_keeps_its_local_time_after_a_change_with_no_page_opened() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.setTime(kFriday18h + kMinute);
  rig.runUntil(kFriday18h + 2 * kDay + kHour - 1, kIdle, 1000);
  TEST_ASSERT_EQUAL(1, rig.decisions);  // Saturday only: Sunday 17:59:59
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + 2 * kDay + kHour).what == Decision::Start);
}

void test_a_slot_in_the_skipped_hour_is_skipped() {
  Rig rig({slot(2, 30, kEveryDay)});  // 02:00 jumps to 03:00 on that Sunday
  rig.setTime(kSpringChange - 12 * kHour);
  rig.runUntil(kSpringChange + 12 * kHour, kIdle, 5000);
  TEST_ASSERT_EQUAL(0, rig.decisions);
  // Monday 02:30, UTC+2.
  TEST_ASSERT_EQUAL_INT64(kSpringChange + 23 * kHour + 30 * kMinute, rig.scheduler.next());
}

void test_a_slot_in_the_repeated_hour_starts_once_the_first_time() {
  Rig rig({slot(2, 30, kSunday)});  // 03:00 goes back to 02:00 on that Sunday
  rig.setTime(kAutumnChange - 12 * kHour);
  TEST_ASSERT_EQUAL_INT64(kAutumnChange - 30 * kMinute, rig.scheduler.next());
  rig.runUntil(kAutumnChange - 29 * kMinute, kIdle, 5000);
  TEST_ASSERT_EQUAL(1, rig.decisions);
  rig.runUntil(kAutumnChange + 12 * kHour, kIdle, 5000);
  TEST_ASSERT_EQUAL(0, rig.decisions);
}

// --- Next Play session ------------------------------------------------------------

void test_next_is_the_earliest_start_to_come() {
  Rig rig({slot(18, 0, kEveryDay), slot(10, 0, kSaturday | kSunday)});
  rig.setTime(kFriday18h - kHour);
  TEST_ASSERT_EQUAL_INT64(kFriday18h, rig.scheduler.next());
  rig.setTime(kFriday18h);
  TEST_ASSERT_EQUAL_INT64(kFriday18h + 16 * kHour, rig.scheduler.next());  // Saturday 10:00
}

void test_next_goes_around_the_week_and_over_a_change() {
  Rig rig({slot(18, 0, kFriday)});
  rig.setTime(kFriday18h + 1);
  TEST_ASSERT_EQUAL_INT64(kFriday18h + 7 * kDay + kHour, rig.scheduler.next());
}

void test_next_is_a_week_later_when_the_only_slot_falls_in_the_skipped_hour() {
  Rig rig({slot(2, 30, kSunday)});
  rig.setTime(kSpringChange - kDay);
  TEST_ASSERT_EQUAL_INT64(kSpringChange + 7 * kDay - 30 * kMinute, rig.scheduler.next());
}

void test_next_is_unknown_when_nothing_will_start() {
  Rig rig({slot(18, 0, kEveryDay)});
  TEST_ASSERT_EQUAL_INT64(0, rig.scheduler.next());  // no clock
  rig.setTime(kFriday18h - kHour);
  TEST_ASSERT_EQUAL_INT64(kFriday18h, rig.scheduler.next());
  rig.change([](Config& c) { c.enabled = false; });
  TEST_ASSERT_EQUAL_INT64(0, rig.scheduler.next());
  rig.change([](Config& c) { c.enabled = true; c.automatic = false; });
  TEST_ASSERT_EQUAL_INT64(0, rig.scheduler.next());
  rig.change([](Config& c) { c.automatic = true; c.count = 0; });
  TEST_ASSERT_EQUAL_INT64(0, rig.scheduler.next());
}

void test_next_leaves_out_slots_inside_quiet_hours() {
  Rig rig({slot(18, 0, kEveryDay), slot(23, 0, kEveryDay)});
  rig.change([](Config& c) { c.quiet = true; });  // 22:00 to 07:00
  rig.setTime(kFriday18h);
  TEST_ASSERT_EQUAL_INT64(kFriday18h + kDay, rig.scheduler.next());
}

// --- Conditions and guards ----------------------------------------------------------

void test_a_running_session_carries_on() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.change([](Config& c) { c.dailyLimit = 1; });
  TEST_ASSERT_TRUE(rig.atSlot({false, true, true}).what == Decision::CarryOn);
}

void test_a_busy_robot_skips_its_slot_without_retry() {
  Rig rig({slot(18, 0, kEveryDay)});
  assertSkipped(rig.atSlot({false, false, true}), Reason::Busy);
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + kHour).what == Decision::Nothing);
}

void test_an_uncalibrated_robot_skips_its_slot() {
  Rig rig({slot(18, 0, kEveryDay)});
  assertSkipped(rig.atSlot({true, false, false}), Reason::NotCalibrated);
}

void test_automatic_sessions_off_skips_the_slot() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.change([](Config& c) { c.automatic = false; });
  assertSkipped(rig.atSlot(), Reason::AutomaticOff);
}

void test_rest_time_after_any_session() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.change([](Config& c) { c.restMinutes = 30; });
  rig.setTime(kFriday18h - 29 * kMinute);
  rig.journal.record(What::Stopped, Source::DeviceInterface, Reason::Stow);  // started by hand
  assertSkipped(rig.runUntil(kFriday18h), Reason::RestTime);
}

void test_rest_time_over_to_the_minute_lets_the_slot_start() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.change([](Config& c) { c.restMinutes = 30; });
  rig.uptime.advance(700);
  rig.setTime(kFriday18h - 30 * kMinute);
  rig.uptime.advance(400);  // a session ends a little after its minute
  rig.journal.record(What::Ended, Source::Schedule);
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h, kIdle, 100).what == Decision::Start);
}

void test_the_daily_limit_counts_every_session_of_the_local_day() {
  Rig rig({slot(18, 0, kEveryDay), slot(0, 30, kSaturday)});
  rig.change([](Config& c) { c.dailyLimit = 2; });
  rig.setTime(kFriday18h - kHour);
  rig.journal.record(What::Started, Source::DeviceInterface);
  rig.journal.record(What::Started, Source::HomeAssistantMqtt);
  assertSkipped(rig.runUntil(kFriday18h), Reason::DailyLimit);
  TEST_ASSERT_TRUE(rig.runUntil(kFriday18h + 6 * kHour + 30 * kMinute).what == Decision::Start);
}

void test_quiet_hours_across_midnight() {
  Rig rig({slot(21, 59, kEveryDay, 1), slot(22, 0, kEveryDay, 2), slot(3, 0, kEveryDay, 3), slot(6, 59, kEveryDay, 4),
           slot(7, 0, kEveryDay, 5)});
  rig.change([](Config& c) { c.quiet = true; });  // 22:00 to 07:00
  int64_t evening = kFriday18h + 4 * kHour;
  rig.setTime(evening - 2 * kMinute);
  TEST_ASSERT_TRUE(rig.runUntil(evening - kMinute).what == Decision::Start);
  assertSkipped(rig.runUntil(evening), Reason::QuietHours);
  assertSkipped(rig.runUntil(evening + 5 * kHour), Reason::QuietHours);
  assertSkipped(rig.runUntil(evening + 9 * kHour - kMinute), Reason::QuietHours);
  TEST_ASSERT_TRUE(rig.runUntil(evening + 9 * kHour).what == Decision::Start);
}

void test_quiet_hours_within_a_day() {
  Rig rig({slot(18, 0, kEveryDay)});
  rig.change([](Config& c) { c.quiet = true; c.quietFrom = 17 * 60; c.quietTo = 18 * 60; });
  TEST_ASSERT_TRUE(rig.atSlot().what == Decision::Start);  // over at 18:00
  Rig later({slot(18, 0, kEveryDay)});
  later.change([](Config& c) { c.quiet = true; c.quietFrom = 18 * 60; c.quietTo = 19 * 60; });
  assertSkipped(later.atSlot(), Reason::QuietHours);
}

// --- Defaults, validation and JSON ----------------------------------------------------

void test_defaults() {
  Config c;
  TEST_ASSERT_NULL(validate(c));
  TEST_ASSERT_TRUE(c.enabled);
  TEST_ASSERT_TRUE(c.automatic);
  TEST_ASSERT_EQUAL(0, c.count);
  TEST_ASSERT_EQUAL(30, c.restMinutes);
  TEST_ASSERT_EQUAL(8, c.dailyLimit);
  TEST_ASSERT_FALSE(c.quiet);
}

void test_reads_a_whole_schedule_from_json() {
  Config c;
  TEST_ASSERT_NULL(apply(
      R"({"enabled":false,"automatic":false,"slots":[{"start":"18:00","days":127,"minutes":15},
          {"start":"09:05","days":96,"minutes":null}],"restMinutes":0,"dailyLimit":50,
          "quietHours":{"enabled":true,"from":"23:00","to":"06:30"},
          "zone":"Europe/Paris","offsets":[[1790000000,120],[1792890000,60]]})",
      c));
  TEST_ASSERT_FALSE(c.enabled);
  TEST_ASSERT_FALSE(c.automatic);
  TEST_ASSERT_EQUAL(2, c.count);
  TEST_ASSERT_EQUAL(18 * 60, c.slots[0].startMin);
  TEST_ASSERT_EQUAL(15, c.slots[0].minutes);
  TEST_ASSERT_EQUAL(9 * 60 + 5, c.slots[1].startMin);
  TEST_ASSERT_EQUAL(96, c.slots[1].days);
  TEST_ASSERT_EQUAL(0, c.slots[1].minutes);
  TEST_ASSERT_EQUAL(0, c.restMinutes);
  TEST_ASSERT_EQUAL(50, c.dailyLimit);
  TEST_ASSERT_TRUE(c.quiet);
  TEST_ASSERT_EQUAL(23 * 60, c.quietFrom);
  TEST_ASSERT_EQUAL(6 * 60 + 30, c.quietTo);
  TEST_ASSERT_EQUAL_STRING("Europe/Paris", c.zone.c_str());
  TEST_ASSERT_EQUAL(2, c.offsets.count);
}

void test_absent_fields_keep_their_value() {
  Config c;
  c.slots[c.count++] = slot(18, 0, kMonday, 15);
  TEST_ASSERT_NULL(apply(R"({"enabled":false})", c));
  TEST_ASSERT_FALSE(c.enabled);
  TEST_ASSERT_EQUAL(1, c.count);
  TEST_ASSERT_EQUAL(15, c.slots[0].minutes);
}

void test_refuses_bad_values_and_changes_nothing() {
  struct Case {
    const char* json;
    const char* error;
  };
  const Case cases[] = {
      {R"({"enabled":1})", "invalid_request"},
      {R"({"slots":{}})", "invalid_request"},
      {R"({"quietHours":5})", "invalid_request"},
      {R"({"zone":5})", "invalid_request"},
      {R"({"offsets":[[1792771200,60]]})", "invalid_request"},
      {R"({"slots":["18:00"]})", "slot_start_invalid"},
      {R"({"slots":[{"start":"24:00","days":1}]})", "slot_start_invalid"},
      {R"({"slots":[{"start":"18:60","days":1}]})", "slot_start_invalid"},
      {R"({"slots":[{"start":"8:00","days":1}]})", "slot_start_invalid"},
      {R"({"slots":[{"start":"18:00","days":0}]})", "slot_days_invalid"},
      {R"({"slots":[{"start":"18:00","days":128}]})", "slot_days_invalid"},
      {R"({"slots":[{"start":"18:00"}]})", "slot_days_invalid"},
      {R"({"slots":[{"start":"18:00","days":1,"minutes":0}]})", "slot_minutes_invalid"},
      {R"({"slots":[{"start":"18:00","days":1,"minutes":61}]})", "slot_minutes_invalid"},
      {R"({"slots":[{"start":"18:00","days":1,"minutes":"5"}]})", "slot_minutes_invalid"},
      {R"({"slots":[{"start":"18:00","days":3},{"start":"18:00","days":2}]})", "slot_duplicate"},
      {R"({"slots":[{"start":"18:00","days":1},{"start":"18:01","days":1},{"start":"18:02","days":1},
          {"start":"18:03","days":1},{"start":"18:04","days":1},{"start":"18:05","days":1},{"start":"18:06","days":1},
          {"start":"18:07","days":1},{"start":"18:08","days":1}]})", "too_many_slots"},
      {R"({"restMinutes":241})", "rest_time_out_of_range"},
      {R"({"restMinutes":-1})", "rest_time_out_of_range"},
      {R"({"dailyLimit":51})", "daily_limit_out_of_range"},
      {R"({"quietHours":{"from":"7h"}})", "quiet_hours_invalid"},
      {R"({"quietHours":{"enabled":true,"from":"07:00","to":"07:00"}})", "quiet_hours_invalid"},
      {R"({"zone":"Europe/Paris"})", "invalid_zone"},
      {R"({"zone":"","offsets":[[1,0]]})", "invalid_zone"},
      {R"({"zone":"<b>","offsets":[[1,0]]})", "invalid_zone"},
      {R"({"zone":"Europe/Paris","offsets":[]})", "invalid_zone"},
  };
  for (const Case& each : cases) {
    Config c;
    c.slots[c.count++] = slot(12, 0, kMonday);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(each.error, apply(each.json, c), each.json);
    TEST_ASSERT_EQUAL(1, c.count);
    TEST_ASSERT_EQUAL(12 * 60, c.slots[0].startMin);
    TEST_ASSERT_EQUAL(30, c.restMinutes);
    TEST_ASSERT_TRUE(c.zone.empty());
  }
}

void test_the_same_time_on_other_days_is_not_a_duplicate() {
  Config c;
  TEST_ASSERT_NULL(apply(R"({"slots":[{"start":"18:00","days":1},{"start":"18:00","days":2}]})", c));
}

void test_json_says_what_is_saved_and_what_comes_next() {
  Rig rig({slot(18, 0, kFriday, 15), slot(9, 5, kMonday)});
  JsonDocument doc;
  deserializeJson(doc, rig.scheduler.json());
  TEST_ASSERT_TRUE(doc["enabled"]);
  TEST_ASSERT_TRUE(doc["automatic"]);
  TEST_ASSERT_EQUAL(2, doc["slots"].size());
  TEST_ASSERT_EQUAL_STRING("18:00", doc["slots"][0]["start"]);
  TEST_ASSERT_EQUAL(16, doc["slots"][0]["days"]);
  TEST_ASSERT_EQUAL(15, doc["slots"][0]["minutes"]);
  TEST_ASSERT_EQUAL_STRING("09:05", doc["slots"][1]["start"]);
  TEST_ASSERT_TRUE(doc["slots"][1]["minutes"].isNull());
  TEST_ASSERT_EQUAL(0, doc["restMinutes"]);
  TEST_ASSERT_EQUAL(0, doc["dailyLimit"]);
  TEST_ASSERT_FALSE(doc["quietHours"]["enabled"]);
  TEST_ASSERT_EQUAL_STRING("22:00", doc["quietHours"]["from"]);
  TEST_ASSERT_EQUAL_STRING("07:00", doc["quietHours"]["to"]);
  TEST_ASSERT_EQUAL_STRING("Europe/Paris", doc["zone"]);
  TEST_ASSERT_FALSE(doc["clockSet"]);
  TEST_ASSERT_TRUE(doc["next"].isNull());
  rig.setTime(kFriday18h - kHour);
  deserializeJson(doc, rig.scheduler.json());
  TEST_ASSERT_TRUE(doc["clockSet"]);
  TEST_ASSERT_EQUAL_INT64(kFriday18h, doc["next"].as<int64_t>());
  // What GET returns can be sent back as is.
  Config c = rig.scheduler.config();
  TEST_ASSERT_NULL(applyJson(doc.as<JsonObjectConst>(), c));
}

void test_the_zone_is_the_one_saved_never_a_visitor_s() {
  FakeClock uptime;
  FakeStorage storage;
  RobotClock clock{uptime};
  Journal journal{storage, clock};
  Scheduler scheduler{storage, clock, journal};
  scheduler.begin();
  clock.set(kFriday18h * 1000, 120, "Europe/Paris");
  JsonDocument doc;
  deserializeJson(doc, scheduler.json());
  TEST_ASSERT_EQUAL_STRING("", doc["zone"]);
  Config c;
  TEST_ASSERT_NULL(applyJson(doc.as<JsonObjectConst>(), c));
}

void test_saving_a_switch_keeps_the_newer_offsets_a_page_gave() {
  Rig rig({slot(18, 0, kEveryDay)});
  ZoneOffsets newer = paris();
  newer.entries[2].from += 7 * 86400;  // the rules changed
  rig.clock.set(kFriday18h * 1000, 120, "Europe/Paris", newer);
  rig.change([](Config& c) { c.enabled = false; });
  TEST_ASSERT_EQUAL(60, rig.clock.offsetAt(kSpringChange));
  TEST_ASSERT_EQUAL(60, rig.scheduler.config().offsets.at(kSpringChange));
}

// --- Kept in flash -----------------------------------------------------------------

void test_the_schedule_is_kept_across_a_restart() {
  Rig rig({slot(18, 0, kFriday, 15)});
  rig.change([](Config& c) { c.quiet = true; c.quietFrom = 1; c.quietTo = 1439; c.restMinutes = 240; c.dailyLimit = 50; });
  FakeClock uptime;
  RobotClock clock{uptime};
  Journal journal{rig.storage, clock};
  Scheduler next{rig.storage, clock, journal};
  next.begin();
  const Config& c = next.config();
  TEST_ASSERT_EQUAL(1, c.count);
  TEST_ASSERT_EQUAL(18 * 60, c.slots[0].startMin);
  TEST_ASSERT_EQUAL(16, c.slots[0].days);
  TEST_ASSERT_EQUAL(15, c.slots[0].minutes);
  TEST_ASSERT_TRUE(c.quiet);
  TEST_ASSERT_EQUAL(1439, c.quietTo);
  TEST_ASSERT_EQUAL(240, c.restMinutes);
  TEST_ASSERT_EQUAL(50, c.dailyLimit);
  TEST_ASSERT_EQUAL_STRING("Europe/Paris", c.zone.c_str());
  // The zone is back too, whoever sets the time.
  clock.set(kFriday18h * 1000, -420, "America/Los_Angeles");
  TEST_ASSERT_EQUAL(120, clock.offsetMinutes());
}

void test_a_missing_or_corrupt_record_means_no_schedule() {
  Rig rig({slot(18, 0, kFriday, 15)});
  const std::vector<uint8_t> good = rig.storage.blobs["schedule"];
  std::vector<std::vector<uint8_t>> bad;
  bad.push_back(std::vector<uint8_t>(good.size(), 0xFF));
  bad.push_back(std::vector<uint8_t>(good.size(), 0));
  bad.push_back(good);
  bad.back()[0] = 99;  // a version this firmware doesn't know
  bad.push_back(good);
  bad.back()[2] = 200;  // more slots than there can be
  bad.push_back(std::vector<uint8_t>(good.begin(), good.end() - 1));
  for (const auto& record : bad) {
    FakeStorage storage;
    storage.blobs["schedule"] = record;
    Journal journal{storage, rig.clock};
    Scheduler scheduler{storage, rig.clock, journal};
    scheduler.begin();
    TEST_ASSERT_EQUAL(0, scheduler.config().count);
    TEST_ASSERT_NULL(validate(scheduler.config()));
    TEST_ASSERT_EQUAL(0, storage.writes);
  }
}

void test_the_report_has_no_times_nor_zone() {
  Rig rig({slot(18, 0, kFriday, 15)});
  rig.setTime(kFriday18h - 90 * kMinute);
  std::string text = rig.scheduler.reportText();
  TEST_ASSERT_NOT_NULL(strstr(text.c_str(), "Schedule: on, 1 Time slot(s), next in 90 min"));
  TEST_ASSERT_NOT_NULL(strstr(text.c_str(), "Automatic sessions: on, Rest time 0 min, Daily limit 0, Quiet hours off"));
  TEST_ASSERT_NULL(strstr(text.c_str(), "Paris"));
  TEST_ASSERT_NULL(strstr(text.c_str(), "18:00"));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_a_slot_starts_a_session_at_its_exact_minute);
  RUN_TEST(test_a_slot_without_its_own_duration_says_so);
  RUN_TEST(test_the_slot_of_the_right_time_and_day_is_picked);
  RUN_TEST(test_a_slot_at_midnight_belongs_to_the_day_that_starts);
  RUN_TEST(test_every_day_of_the_week_wraps_around);
  RUN_TEST(test_nothing_starts_with_the_schedule_off_or_without_slots);
  RUN_TEST(test_nothing_starts_while_the_clock_is_unset);
  RUN_TEST(test_a_slot_missed_while_the_clock_was_unset_is_not_caught_up);
  RUN_TEST(test_a_clock_moved_past_a_slot_skips_it);
  RUN_TEST(test_a_small_correction_over_the_start_doesn_t_lose_the_slot);
  RUN_TEST(test_a_clock_moved_back_never_starts_a_slot_twice);
  RUN_TEST(test_a_clock_that_was_a_year_ahead_doesn_t_block_the_schedule);
  RUN_TEST(test_a_restart_right_after_a_start_doesn_t_repeat_it);
  RUN_TEST(test_the_millisecond_counter_wrap_changes_nothing);
  RUN_TEST(test_a_slot_keeps_its_local_time_after_a_change_with_no_page_opened);
  RUN_TEST(test_a_slot_in_the_skipped_hour_is_skipped);
  RUN_TEST(test_a_slot_in_the_repeated_hour_starts_once_the_first_time);
  RUN_TEST(test_next_is_the_earliest_start_to_come);
  RUN_TEST(test_next_goes_around_the_week_and_over_a_change);
  RUN_TEST(test_next_is_a_week_later_when_the_only_slot_falls_in_the_skipped_hour);
  RUN_TEST(test_next_is_unknown_when_nothing_will_start);
  RUN_TEST(test_next_leaves_out_slots_inside_quiet_hours);
  RUN_TEST(test_a_running_session_carries_on);
  RUN_TEST(test_a_busy_robot_skips_its_slot_without_retry);
  RUN_TEST(test_an_uncalibrated_robot_skips_its_slot);
  RUN_TEST(test_automatic_sessions_off_skips_the_slot);
  RUN_TEST(test_rest_time_after_any_session);
  RUN_TEST(test_rest_time_over_to_the_minute_lets_the_slot_start);
  RUN_TEST(test_the_daily_limit_counts_every_session_of_the_local_day);
  RUN_TEST(test_quiet_hours_across_midnight);
  RUN_TEST(test_quiet_hours_within_a_day);
  RUN_TEST(test_defaults);
  RUN_TEST(test_reads_a_whole_schedule_from_json);
  RUN_TEST(test_absent_fields_keep_their_value);
  RUN_TEST(test_refuses_bad_values_and_changes_nothing);
  RUN_TEST(test_the_same_time_on_other_days_is_not_a_duplicate);
  RUN_TEST(test_json_says_what_is_saved_and_what_comes_next);
  RUN_TEST(test_the_zone_is_the_one_saved_never_a_visitor_s);
  RUN_TEST(test_saving_a_switch_keeps_the_newer_offsets_a_page_gave);
  RUN_TEST(test_the_schedule_is_kept_across_a_restart);
  RUN_TEST(test_a_missing_or_corrupt_record_means_no_schedule);
  RUN_TEST(test_the_report_has_no_times_nor_zone);
  return UNITY_END();
}
