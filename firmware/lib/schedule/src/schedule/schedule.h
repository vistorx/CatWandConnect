#pragma once

// The Schedule (CONTEXT.md): up to 8 Time slots that start a Play session by
// themselves, and the guards of every automatic start: Automatic sessions,
// Quiet hours, Daily limit and Rest time. Pure: it reads the Robot clock and
// the Play session journal, and says what to do; the firmware does it. Starts
// by hand never come here.

#include <ArduinoJson.h>
#include <play_journal/play_journal.h>
#include <robot_core/ports.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace schedule {

constexpr size_t kMaxSlots = 8;
constexpr int kMaxRestMinutes = 240;
constexpr int kMaxDailyLimit = 50;

struct TimeSlot {
  uint16_t startMin = 0;  // local time, minutes since midnight
  uint8_t days = 0;       // bit 0 = Monday ... bit 6 = Sunday
  uint8_t minutes = 0;    // 1-60; 0 = the Session duration
};

struct Config {
  bool enabled = true;    // the Schedule switch: off pauses every slot
  bool automatic = true;  // Automatic sessions: off refuses every automatic start
  uint8_t count = 0;
  TimeSlot slots[kMaxSlots];
  uint8_t restMinutes = 30;  // Rest time after any session; 0 = none
  uint8_t dailyLimit = 8;    // sessions per local day; 0 = none
  bool quiet = false;        // Quiet hours, from quietFrom until quietTo
  uint16_t quietFrom = 22 * 60;
  uint16_t quietTo = 7 * 60;
  // The robot's time zone; empty until a Device interface saves the Schedule.
  std::string zone;
  play_journal::ZoneOffsets offsets;
};

// nullptr, or the API's error code for the first invalid value.
const char* validate(const Config& config);

// Overlays the fields present in a PUT /api/schedule body. Returns nullptr,
// or an error code with `config` left as it was.
const char* applyJson(JsonObjectConst in, Config& config);

// What the robot is doing when a slot is due.
struct Situation {
  bool idle = false;
  bool playing = false;
  bool calibrated = false;
};

struct Decision {
  enum What : uint8_t {
    Nothing,
    Start,    // for `minutes`; 0 = the Session duration
    Skip,     // refused, see `reason`; never retried
    CarryOn,  // a session already runs: it goes on, nothing to record
  };
  What what = Nothing;
  uint8_t minutes = 0;
  play_journal::Reason reason = play_journal::Reason::None;
};

class Scheduler {
 public:
  Scheduler(cwc::Storage& storage, play_journal::RobotClock& clock, play_journal::Journal& journal)
      : storage_(storage), clock_(clock), journal_(journal) {}

  // Loads the saved Schedule, after the journal. No valid record: no slots.
  void begin();

  const Config& config() const { return config_; }
  // Saves and applies a valid config; false, nothing changed, when it can't be stored.
  bool save(const Config& config);

  // Call it from the main loop. A slot is due once, as the clock reaches its
  // start: never for a start already past when the clock is set or moved.
  Decision tick(const Situation& situation);

  // When the next slot starts (seconds since 1970 UTC), leaving out those
  // inside Quiet hours; 0 when none will or the clock is unset.
  int64_t next();

  // GET /api/schedule.
  std::string json();
  // The Diagnostic report's lines; no times nor zone, which tell the owner's habits.
  std::string reportText();

 private:
  Decision decide(const TimeSlot& slot, const Situation& situation);
  const TimeSlot* slotAt(int64_t epochS) const;
  bool handled(int64_t startS) const;
  void remember(int64_t startS);
  int64_t findNext(int64_t nowS) const;

  cwc::Storage& storage_;
  play_journal::RobotClock& clock_;
  play_journal::Journal& journal_;
  Config config_;

  int64_t lastS_ = -1;  // the clock at the last tick; -1 while unset
  // The last starts dealt with: a clock moved back must not repeat them.
  int64_t handled_[kMaxSlots] = {};
  size_t handledAt_ = 0;

  int64_t next_ = 0;  // cached for this minute, clock setting and config
  int64_t nextMinute_ = -1;
  uint32_t nextChanges_ = 0;
};

}  // namespace schedule
