#include "schedule/schedule.h"

#include <cstdio>
#include <cstring>

namespace schedule {

namespace {

using play_journal::Reason;
using play_journal::ZoneOffsets;

// Stored under kKey, apart from the other settings: {kRecordVersion, flags,
// slot count, Daily limit, Rest time, zone length, offset count, 0, Quiet
// hours from and to (u16 LE)}, then kMaxSlots x {start (u16 LE), days,
// minutes}, the zone name, and ZoneOffsets::kMax x {from (u32 LE), offset
// (i16 LE)}. Anything unexpected reads as no Schedule.
constexpr const char* kKey = "schedule";
constexpr uint8_t kRecordVersion = 1;
constexpr uint8_t kEnabled = 1, kAutomatic = 2, kQuiet = 4;
constexpr size_t kSlotsAt = 12;
constexpr size_t kZoneAt = kSlotsAt + kMaxSlots * 4;
constexpr size_t kZoneSize = 64;
constexpr size_t kOffsetsAt = kZoneAt + kZoneSize;
constexpr size_t kRecordSize = kOffsetsAt + ZoneOffsets::kMax * 6;

// The clock may jump this far forward between two ticks (a small correction,
// a slow loop) without losing the slot in between.
constexpr int64_t kMaxStepS = 60;
// A session ends a little after its minute: Rest time over to the minute is over.
constexpr int64_t kRestToleranceS = 30;

constexpr int kDayMinutes = 24 * 60;

void put16(uint8_t* at, uint16_t value) {
  at[0] = static_cast<uint8_t>(value);
  at[1] = static_cast<uint8_t>(value >> 8);
}

uint16_t get16(const uint8_t* at) { return static_cast<uint16_t>(at[0] | at[1] << 8); }

bool load(cwc::Storage& storage, Config& out) {
  uint8_t record[kRecordSize];
  if (!storage.read(kKey, record, sizeof record) || record[0] != kRecordVersion) return false;
  if (record[2] > kMaxSlots || record[5] > kZoneSize || record[6] > ZoneOffsets::kMax) return false;
  Config c;
  c.enabled = record[1] & kEnabled;
  c.automatic = record[1] & kAutomatic;
  c.quiet = record[1] & kQuiet;
  c.count = record[2];
  c.dailyLimit = record[3];
  c.restMinutes = record[4];
  c.quietFrom = get16(record + 8);
  c.quietTo = get16(record + 10);
  for (size_t i = 0; i < c.count; ++i) {
    const uint8_t* at = record + kSlotsAt + i * 4;
    c.slots[i] = {get16(at), at[2], at[3]};
  }
  c.zone.assign(reinterpret_cast<const char*>(record + kZoneAt), record[5]);
  c.offsets.count = record[6];
  for (size_t i = 0; i < c.offsets.count; ++i) {
    const uint8_t* at = record + kOffsetsAt + i * 6;
    c.offsets.entries[i].from = get16(at) | static_cast<uint32_t>(get16(at + 2)) << 16;
    c.offsets.entries[i].offset = static_cast<int16_t>(get16(at + 4));
  }
  if (validate(c) != nullptr) return false;
  out = c;
  return true;
}

bool store(cwc::Storage& storage, const Config& c) {
  uint8_t record[kRecordSize] = {};
  record[0] = kRecordVersion;
  record[1] = (c.enabled ? kEnabled : 0) | (c.automatic ? kAutomatic : 0) | (c.quiet ? kQuiet : 0);
  record[2] = c.count;
  record[3] = c.dailyLimit;
  record[4] = c.restMinutes;
  record[5] = static_cast<uint8_t>(c.zone.size());
  record[6] = c.offsets.count;
  put16(record + 8, c.quietFrom);
  put16(record + 10, c.quietTo);
  for (size_t i = 0; i < c.count; ++i) {
    uint8_t* at = record + kSlotsAt + i * 4;
    put16(at, c.slots[i].startMin);
    at[2] = c.slots[i].days;
    at[3] = c.slots[i].minutes;
  }
  std::memcpy(record + kZoneAt, c.zone.data(), c.zone.size());
  for (size_t i = 0; i < c.offsets.count; ++i) {
    uint8_t* at = record + kOffsetsAt + i * 6;
    put16(at, static_cast<uint16_t>(c.offsets.entries[i].from));
    put16(at + 2, static_cast<uint16_t>(c.offsets.entries[i].from >> 16));
    put16(at + 4, static_cast<uint16_t>(c.offsets.entries[i].offset));
  }
  return storage.write(kKey, record, sizeof record);
}

// "HH:MM"; false for anything else.
bool readTime(JsonVariantConst value, uint16_t& minutes) {
  const char* text = value.as<const char*>();
  if (text == nullptr || std::strlen(text) != 5 || text[2] != ':') return false;
  for (int i : {0, 1, 3, 4}) {
    if (text[i] < '0' || text[i] > '9') return false;
  }
  int hour = (text[0] - '0') * 10 + text[1] - '0';
  int minute = (text[3] - '0') * 10 + text[4] - '0';
  if (hour > 23 || minute > 59) return false;
  minutes = static_cast<uint16_t>(hour * 60 + minute);
  return true;
}

std::string timeText(uint16_t minutes) {
  char text[16];
  std::snprintf(text, sizeof text, "%02u:%02u", unsigned(minutes / 60 % 24), unsigned(minutes % 60));
  return text;
}

// A whole number from `low` to `high`.
bool readNumber(JsonVariantConst value, int low, int high, uint8_t& out) {
  if (!value.is<int>() || value.as<int>() < low || value.as<int>() > high) return false;
  out = static_cast<uint8_t>(value.as<int>());
  return true;
}

bool readFlag(JsonVariantConst value, bool& out) {
  if (value.isNull()) return true;
  if (!value.is<bool>()) return false;
  out = value.as<bool>();
  return true;
}

bool inQuietHours(const Config& c, int minute) {
  if (!c.quiet) return false;
  if (c.quietFrom < c.quietTo) return minute >= c.quietFrom && minute < c.quietTo;
  return minute >= c.quietFrom || minute < c.quietTo;
}

// 1970-01-01 was a Thursday; bit 0 is Monday.
uint8_t dayBit(int64_t localDay) { return static_cast<uint8_t>(1u << ((localDay + 3) % 7)); }

bool same(const ZoneOffsets& a, const ZoneOffsets& b) {
  if (a.count != b.count) return false;
  for (size_t i = 0; i < a.count; ++i) {
    if (a.entries[i].from != b.entries[i].from || a.entries[i].offset != b.entries[i].offset) return false;
  }
  return true;
}

// When the local clock first shows `minute` on that local day; -1 when it
// never does (the hour skipped in spring).
int64_t startOf(int64_t localDay, int minute, const ZoneOffsets& zone) {
  int64_t first = -1;
  for (size_t i = 0; i < zone.count; ++i) {
    int64_t t = localDay * 86400 + (minute - zone.entries[i].offset) * 60;
    if (zone.at(t) == zone.entries[i].offset && (first < 0 || t < first)) first = t;
  }
  return first;
}

}  // namespace

const char* validate(const Config& c) {
  if (c.count > kMaxSlots) return "too_many_slots";
  for (size_t i = 0; i < c.count; ++i) {
    const TimeSlot& s = c.slots[i];
    if (s.startMin >= kDayMinutes) return "slot_start_invalid";
    if (s.days == 0 || s.days > 127) return "slot_days_invalid";
    if (s.minutes > 60) return "slot_minutes_invalid";
    for (size_t j = 0; j < i; ++j) {
      if (c.slots[j].startMin == s.startMin && (c.slots[j].days & s.days)) return "slot_duplicate";
    }
  }
  if (c.restMinutes > kMaxRestMinutes) return "rest_time_out_of_range";
  if (c.dailyLimit > kMaxDailyLimit) return "daily_limit_out_of_range";
  if (c.quietFrom >= kDayMinutes || c.quietTo >= kDayMinutes) return "quiet_hours_invalid";
  if (c.quiet && c.quietFrom == c.quietTo) return "quiet_hours_invalid";
  if (!play_journal::validZone(c.zone)) return "invalid_zone";
  if (c.zone.empty() ? c.offsets.count != 0 : !c.offsets.valid()) return "invalid_zone";
  return nullptr;
}

const char* applyJson(JsonObjectConst in, Config& config) {
  Config c = config;
  if (!readFlag(in["enabled"], c.enabled) || !readFlag(in["automatic"], c.automatic)) return "invalid_request";
  JsonVariantConst slots = in["slots"];
  if (!slots.isNull()) {
    if (!slots.is<JsonArrayConst>()) return "invalid_request";
    if (slots.size() > kMaxSlots) return "too_many_slots";
    c.count = 0;
    for (JsonVariantConst each : slots.as<JsonArrayConst>()) {
      TimeSlot s;
      if (!readTime(each["start"], s.startMin)) return "slot_start_invalid";
      if (!readNumber(each["days"], 1, 127, s.days)) return "slot_days_invalid";
      if (!each["minutes"].isNull() && !readNumber(each["minutes"], 1, 60, s.minutes)) return "slot_minutes_invalid";
      c.slots[c.count++] = s;
    }
  }
  if (!in["restMinutes"].isNull() && !readNumber(in["restMinutes"], 0, kMaxRestMinutes, c.restMinutes)) {
    return "rest_time_out_of_range";
  }
  if (!in["dailyLimit"].isNull() && !readNumber(in["dailyLimit"], 0, kMaxDailyLimit, c.dailyLimit)) {
    return "daily_limit_out_of_range";
  }
  JsonVariantConst quiet = in["quietHours"];
  if (!quiet.isNull()) {
    if (!quiet.is<JsonObjectConst>()) return "invalid_request";
    if (!readFlag(quiet["enabled"], c.quiet)) return "invalid_request";
    if (!quiet["from"].isNull() && !readTime(quiet["from"], c.quietFrom)) return "quiet_hours_invalid";
    if (!quiet["to"].isNull() && !readTime(quiet["to"], c.quietTo)) return "quiet_hours_invalid";
  }
  // The zone comes with its offsets; the saved name alone (as GET returns it) changes nothing.
  if (!in["zone"].isNull() ? !in["zone"].is<const char*>() : !in["offsets"].isNull()) return "invalid_request";
  const char* zone = in["zone"].as<const char*>();
  if (zone != nullptr && (c.zone != zone || !in["offsets"].isNull())) {
    c.zone = zone;
    if (c.zone.empty() || !play_journal::readOffsets(in["offsets"], c.offsets)) return "invalid_zone";
  }
  if (const char* error = validate(c)) return error;
  config = c;
  return nullptr;
}

void Scheduler::begin() {
  if (!load(storage_, config_)) config_ = Config{};
  if (!config_.zone.empty()) clock_.useZone(config_.zone, config_.offsets);
  // A restart within the minute of a start must not repeat it.
  for (size_t i = journal_.size(); i-- > 0;) {
    const play_journal::Event& e = journal_.newest(i);
    bool start = e.what == play_journal::What::Started || e.what == play_journal::What::Refused;
    if (start && e.source == play_journal::Source::Schedule && e.epochS != 0) remember(e.epochS / 60 * 60);
  }
}

bool Scheduler::save(const Config& config) {
  Config c = config;
  // A page may have given the clock a newer list for the same zone since.
  if (!c.zone.empty() && c.zone == clock_.zone() && same(c.offsets, config_.offsets)) c.offsets = clock_.offsets();
  if (!store(storage_, c)) return false;
  config_ = c;
  if (!config_.zone.empty()) clock_.useZone(config_.zone, config_.offsets);
  nextMinute_ = -1;
  return true;
}

bool Scheduler::handled(int64_t startS) const {
  for (int64_t each : handled_) {
    if (each == startS) return true;
  }
  return false;
}

void Scheduler::remember(int64_t startS) {
  handled_[handledAt_] = startS;
  handledAt_ = (handledAt_ + 1) % kMaxSlots;
}

const TimeSlot* Scheduler::slotAt(int64_t epochS) const {
  int offset = clock_.offsetAt(epochS);
  int64_t day = play_journal::localDay(epochS, offset);
  int minute = static_cast<int>((epochS + offset * 60 - day * 86400) / 60);
  for (size_t i = 0; i < config_.count; ++i) {
    const TimeSlot& s = config_.slots[i];
    // The second pass of a repeated hour is not the slot's start.
    if (s.startMin == minute && (s.days & dayBit(day)) && startOf(day, minute, clock_.offsets()) == epochS) return &s;
  }
  return nullptr;
}

Decision Scheduler::tick(const Situation& situation) {
  if (!clock_.isSet()) {
    lastS_ = -1;
    return {};
  }
  int64_t now = clock_.nowMs() / 1000;
  int64_t last = lastS_;
  lastS_ = now;
  if (last < 0 || now <= last || now - last > kMaxStepS || now / 60 == last / 60) return {};
  if (!config_.enabled) return {};
  int64_t start = now / 60 * 60;
  const TimeSlot* slot = slotAt(start);
  if (slot == nullptr || handled(start)) return {};
  remember(start);
  nextMinute_ = -1;
  return decide(*slot, situation);
}

Decision Scheduler::decide(const TimeSlot& slot, const Situation& situation) {
  Decision d;
  d.what = Decision::Skip;
  int64_t since = journal_.sinceLastSessionS();
  if (situation.playing) {
    d.what = Decision::CarryOn;
  } else if (!config_.automatic) {
    d.reason = Reason::AutomaticOff;
  } else if (inQuietHours(config_, slot.startMin)) {
    d.reason = Reason::QuietHours;
  } else if (!situation.calibrated) {
    d.reason = Reason::NotCalibrated;
  } else if (!situation.idle) {
    d.reason = Reason::Busy;
  } else if (config_.dailyLimit > 0 && journal_.sessionsToday() >= config_.dailyLimit) {
    d.reason = Reason::DailyLimit;
  } else if (since >= 0 && since + kRestToleranceS < config_.restMinutes * 60) {
    d.reason = Reason::RestTime;
  } else {
    d.what = Decision::Start;
    d.minutes = slot.minutes;
  }
  return d;
}

int64_t Scheduler::next() {
  if (!clock_.isSet()) return 0;
  int64_t now = clock_.nowMs() / 1000;
  if (nextMinute_ != now / 60 || nextChanges_ != clock_.changes()) {
    next_ = findNext(now);
    nextMinute_ = now / 60;
    nextChanges_ = clock_.changes();
  }
  return next_;
}

int64_t Scheduler::findNext(int64_t nowS) const {
  if (!config_.enabled || !config_.automatic) return 0;
  int64_t today = play_journal::localDay(nowS, clock_.offsetAt(nowS));
  // Two weeks: a weekly slot may fall in the skipped hour.
  for (int64_t day = today; day <= today + 14; ++day) {
    int64_t first = 0;
    for (size_t i = 0; i < config_.count; ++i) {
      const TimeSlot& s = config_.slots[i];
      if (!(s.days & dayBit(day)) || inQuietHours(config_, s.startMin)) continue;
      int64_t start = startOf(day, s.startMin, clock_.offsets());
      if (start <= nowS || handled(start)) continue;
      if (first == 0 || start < first) first = start;
    }
    if (first != 0) return first;
  }
  return 0;
}

std::string Scheduler::json() {
  JsonDocument doc;
  doc["enabled"] = config_.enabled;
  doc["automatic"] = config_.automatic;
  JsonArray slots = doc["slots"].to<JsonArray>();
  for (size_t i = 0; i < config_.count; ++i) {
    const TimeSlot& s = config_.slots[i];
    JsonObject o = slots.add<JsonObject>();
    o["start"] = timeText(s.startMin);
    o["days"] = s.days;
    if (s.minutes > 0) o["minutes"] = s.minutes;
    else o["minutes"] = nullptr;
  }
  doc["restMinutes"] = config_.restMinutes;
  doc["dailyLimit"] = config_.dailyLimit;
  JsonObject quiet = doc["quietHours"].to<JsonObject>();
  quiet["enabled"] = config_.quiet;
  quiet["from"] = timeText(config_.quietFrom);
  quiet["to"] = timeText(config_.quietTo);
  doc["zone"] = config_.zone;
  doc["clockSet"] = clock_.isSet();
  int64_t start = next();
  if (start > 0) doc["next"] = start;
  else doc["next"] = nullptr;
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::string Scheduler::reportText() {
  std::string out = "Schedule: ";
  out += config_.enabled ? "on, " : "off, ";
  out += std::to_string(config_.count) + " Time slot(s), next ";
  int64_t start = next();
  out += start > 0 ? "in " + std::to_string((start - clock_.nowMs() / 1000) / 60) + " min" : "unknown";
  out += "\nAutomatic sessions: ";
  out += config_.automatic ? "on" : "off";
  out += ", Rest time " + std::to_string(config_.restMinutes) + " min, Daily limit " +
         std::to_string(config_.dailyLimit) + ", Quiet hours " + (config_.quiet ? "on" : "off") + "\n";
  return out;
}

}  // namespace schedule
