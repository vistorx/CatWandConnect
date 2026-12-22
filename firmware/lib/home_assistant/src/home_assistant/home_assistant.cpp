#include "home_assistant/home_assistant.h"

#include <ArduinoJson.h>
#include <robot_core/settings.h>
#include <update_channel/update_channel.h>

#include <cstdlib>

namespace home_assistant {

namespace {

constexpr const char* kAxisNames[] = {"horizontal", "vertical"};
constexpr const char* kAxisTitles[] = {"Horizontal", "Vertical"};
constexpr const char* kStateKeys[] = {"h", "v"};
constexpr const char* kSpeedKeys[] = {"hs", "vs"};

struct OnOff {
  const char* object;
  const char* name;
  const char* icon;
  const char* key;  // in the state payload
  CommandKind command;
};
constexpr OnOff kScheduleSwitches[] = {
    {"schedule", "Schedule", "mdi:calendar-check", "sched", CommandKind::Schedule},
    {"automatic_sessions", "Automatic sessions", "mdi:autorenew", "auto", CommandKind::AutomaticSessions},
};

std::string nodeId(const Device& device) {
  std::string id = "catwandconnect_";
  for (char c : device.mac) {
    if (c == ':') continue;
    id += (c >= 'A' && c <= 'F') ? static_cast<char>(c - 'A' + 'a') : c;
  }
  return id;
}

// Readable entity ids follow the hostname: "catwandconnect-salon" gives
// button.catwandconnect_salon_stow. The unique id stays tied to the MAC.
std::string objectPrefix(const Device& device) {
  std::string prefix = device.entityPrefix.empty() ? device.hostname : device.entityPrefix;
  for (char& c : prefix) {
    if (c == '-') c = '_';
  }
  return prefix;
}

// Fields every entity shares: availability and the device it belongs to.
// `suffix` names the entity, e.g. "stow".
void common(JsonObject entity, const Device& device, const Topics& topics, const std::string& suffix) {
  entity["unique_id"] = nodeId(device) + "_" + suffix;
  entity["object_id"] = objectPrefix(device) + "_" + suffix;
  entity["availability_topic"] = topics.availability();
  JsonObject dev = entity["device"].to<JsonObject>();
  dev["identifiers"].to<JsonArray>().add(nodeId(device));
  dev["connections"].to<JsonArray>().add<JsonArray>().add("mac");
  dev["connections"][0].add(device.mac);
  dev["name"] = device.name;
  dev["manufacturer"] = "CatWandConnect";
  dev["model"] = "CatWandConnect";
  dev["sw_version"] = device.version;
  if (!device.url.empty()) dev["configuration_url"] = device.url;
}

Message config(const std::string& prefix, const char* component, const Device& device, const std::string& object,
               const JsonDocument& doc) {
  Message message;
  message.topic = prefix + "/" + component + "/" + nodeId(device) + "/" + object + "/config";
  serializeJson(doc, message.payload);
  return message;
}

bool parseNumber(const std::string& text, float& value) {
  if (text.empty()) return false;
  char* end = nullptr;
  value = std::strtof(text.c_str(), &end);
  return end != text.c_str() && *end == '\0';
}

}  // namespace

// Rounding and reading jitter tolerated before the end counts as moved.
constexpr uint32_t kPlayEndToleranceMs = 2000;

Topics::Topics(const Device& device) : base("catwandconnect/" + device.hostname) {}

bool homeAssistantOnline(const std::string& topic, const std::string& payload) {
  return topic == kHomeAssistantStatus && payload == kOnline;
}

std::string playRemainingPayload(uint32_t remainingS) { return std::to_string(remainingS); }

bool PlayRemainingReporter::due(uint32_t remainingS, uint32_t nowMs) {
  bool playing = remainingS > 0;
  uint32_t endMs = nowMs + remainingS * 1000u;
  int32_t moved = static_cast<int32_t>(endMs - endMs_);
  bool news = !known_ || playing != playing_ ||
              (playing && (moved > static_cast<int32_t>(kPlayEndToleranceMs) ||
                           moved < -static_cast<int32_t>(kPlayEndToleranceMs)));
  if (!news) return false;
  known_ = true;
  playing_ = playing;
  endMs_ = endMs;
  return true;
}

std::vector<Message> discovery(const Device& device, const std::string& prefix) {
  Topics topics(device);
  std::vector<Message> messages;

  {
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "stow");
    doc["name"] = "Stow";
    doc["icon"] = "mdi:home-import-outline";
    doc["command_topic"] = topics.base + "/stow/set";
    doc["payload_press"] = "PRESS";
    messages.push_back(config(prefix, "button", device, "stow", doc));
  }

  for (size_t i = 0; i < cwc::kAxisCount; ++i) {
    const std::string axis = kAxisNames[i];
    {
      JsonDocument doc;
      common(doc.to<JsonObject>(), device, topics, axis + "_position");
      doc["name"] = std::string(kAxisTitles[i]) + " position";
      doc["icon"] = "mdi:axis-arrow";
      doc["state_topic"] = topics.state();
      doc["value_template"] = std::string("{{ value_json.") + kStateKeys[i] + " }}";
      doc["command_topic"] = topics.base + "/" + axis + "/position/set";
      doc["min"] = 0;
      doc["max"] = 180;
      doc["step"] = 1;
      doc["mode"] = "slider";
      doc["unit_of_measurement"] = "°";
      messages.push_back(config(prefix, "number", device, axis + "_position", doc));
    }
    {
      JsonDocument doc;
      common(doc.to<JsonObject>(), device, topics, axis + "_max_speed");
      doc["name"] = std::string(kAxisTitles[i]) + " maximum speed";
      doc["icon"] = "mdi:speedometer";
      doc["entity_category"] = "config";
      doc["state_topic"] = topics.state();
      doc["value_template"] = std::string("{{ value_json.") + kSpeedKeys[i] + " }}";
      doc["command_topic"] = topics.base + "/" + axis + "/max_speed/set";
      doc["min"] = 10;
      doc["max"] = 360;
      doc["step"] = 5;
      doc["mode"] = "box";
      doc["unit_of_measurement"] = "°/s";
      messages.push_back(config(prefix, "number", device, axis + "_max_speed", doc));
    }
  }

  {
    // The main screen's speed slider: how fast Manual control moves,
    // joystick card included. A control, so not in the config category.
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "speed");
    doc["name"] = "Speed";
    doc["icon"] = "mdi:speedometer-medium";
    doc["state_topic"] = topics.state();
    doc["value_template"] = "{{ value_json.sp }}";
    doc["command_topic"] = topics.base + "/speed/set";
    doc["min"] = static_cast<int>(cwc::kMinPlaySpeed * 100 + 0.5f);
    doc["max"] = 100;
    doc["step"] = 5;
    doc["mode"] = "slider";
    doc["unit_of_measurement"] = "%";
    messages.push_back(config(prefix, "number", device, "speed", doc));
  }

  {
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "activity");
    doc["name"] = "Activity";
    doc["icon"] = "mdi:cat";
    doc["state_topic"] = topics.state();
    doc["value_template"] = "{{ value_json.activity }}";
    messages.push_back(config(prefix, "sensor", device, "activity", doc));
  }

  {
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "play_session");
    doc["name"] = "Play session";
    doc["icon"] = "mdi:play-circle-outline";
    doc["state_topic"] = topics.state();
    doc["value_template"] = "{{ value_json.play }}";
    doc["command_topic"] = topics.base + "/play_session/set";
    doc["payload_on"] = "ON";
    doc["payload_off"] = "OFF";
    doc["state_on"] = "ON";
    doc["state_off"] = "OFF";
    messages.push_back(config(prefix, "switch", device, "play_session", doc));
  }

  {
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "session_duration");
    doc["name"] = "Session duration";
    doc["icon"] = "mdi:timer-outline";
    doc["state_topic"] = topics.state();
    doc["value_template"] = "{{ value_json.sm }}";
    doc["command_topic"] = topics.base + "/session_duration/set";
    doc["min"] = cwc::kMinSessionMinutes;
    doc["max"] = cwc::kMaxSessionMinutes;
    doc["step"] = 1;
    doc["mode"] = "box";
    doc["unit_of_measurement"] = "min";
    messages.push_back(config(prefix, "number", device, "session_duration", doc));
  }

  {
    // Shows the installed and latest versions only: no command topic, the
    // robot can't download an update (ADR 0012).
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "firmware");
    doc["name"] = "Firmware";
    doc["device_class"] = "firmware";
    doc["entity_category"] = "config";
    doc["state_topic"] = topics.update();
    messages.push_back(config(prefix, "update", device, "firmware", doc));
  }

  {
    // Home Assistant shows it as "in 7 minutes" and counts down by itself.
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "play_session_end");
    doc["name"] = "Play session end";
    doc["icon"] = "mdi:timer-sand";
    doc["device_class"] = "timestamp";
    doc["state_topic"] = topics.playRemaining();
    // A rendered "None" reads as unknown in Home Assistant's MQTT sensor.
    doc["value_template"] =
        "{{ (now() + timedelta(seconds=value|int(0))).isoformat() if value|int(0) > 0 else None }}";
    messages.push_back(config(prefix, "sensor", device, "play_session_end", doc));
  }

  {
    // Fed by the Play session journal. Its own unique id: the switch already
    // has "_play_session". Same entity id as the Native integration's.
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "play_session_event");
    doc["object_id"] = objectPrefix(device) + "_play_session";
    doc["name"] = "Play session";
    doc["icon"] = "mdi:history";
    doc["state_topic"] = topics.playEvent();
    JsonArray types = doc["event_types"].to<JsonArray>();
    for (const char* type : {"started", "ended", "stopped", "refused"}) types.add(type);
    messages.push_back(config(prefix, "event", device, "play_session", doc));
  }

  {
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "sessions_today");
    doc["name"] = "Sessions today";
    doc["icon"] = "mdi:counter";
    doc["state_topic"] = topics.state();
    doc["value_template"] = "{{ value_json.today if value_json.today is not none else 'None' }}";
    doc["state_class"] = "total_increasing";
    messages.push_back(config(prefix, "sensor", device, "sessions_today", doc));
  }

  for (const OnOff& each : kScheduleSwitches) {
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, each.object);
    doc["name"] = each.name;
    doc["icon"] = each.icon;
    doc["state_topic"] = topics.state();
    doc["value_template"] = std::string("{{ value_json.") + each.key + " }}";
    doc["command_topic"] = topics.base + "/" + each.object + "/set";
    doc["payload_on"] = "ON";
    doc["payload_off"] = "OFF";
    doc["state_on"] = "ON";
    doc["state_off"] = "OFF";
    messages.push_back(config(prefix, "switch", device, each.object, doc));
  }

  {
    // Home Assistant's MQTT sensor reads the text "None" as unknown.
    JsonDocument doc;
    common(doc.to<JsonObject>(), device, topics, "next_play_session");
    doc["name"] = "Next Play session";
    doc["icon"] = "mdi:calendar-clock";
    doc["device_class"] = "timestamp";
    doc["state_topic"] = topics.state();
    doc["value_template"] = "{{ value_json.next | as_datetime if value_json.next else 'None' }}";
    messages.push_back(config(prefix, "sensor", device, "next_play_session", doc));
  }
  return messages;
}

std::string updatePayload(const UpdateInfo& info) {
  JsonDocument doc;
  doc["installed_version"] = info.installed;
  doc["title"] = "CatWandConnect firmware";
  if (update_channel::isNewer(info.latest, info.installed)) {
    doc["latest_version"] = info.latest;
    doc["release_url"] = info.notes.empty()
                             ? "https://github.com/vistorx/CatWandConnect/releases/tag/v" + info.latest
                             : info.notes;
  } else {
    doc["latest_version"] = info.installed;
  }
  std::string payload;
  serializeJson(doc, payload);
  return payload;
}

std::string statePayload(const State& state) {
  JsonDocument doc;
  for (size_t i = 0; i < cwc::kAxisCount; ++i) {
    doc[kStateKeys[i]] = static_cast<int>(state.position[i] + (state.position[i] < 0 ? -0.5f : 0.5f));
    doc[kSpeedKeys[i]] = state.maxSpeed[i];
  }
  doc["activity"] = state.activity;
  doc["play"] = std::string(state.activity) == "playing" ? "ON" : "OFF";
  doc["sm"] = state.sessionMinutes;
  doc["sp"] = static_cast<int>(state.playSpeed * 100 + 0.5f);
  if (state.sessionsToday >= 0) doc["today"] = state.sessionsToday;
  else doc["today"] = nullptr;
  doc["sched"] = state.scheduleOn ? "ON" : "OFF";
  doc["auto"] = state.automaticOn ? "ON" : "OFF";
  if (state.nextPlayS > 0) doc["next"] = state.nextPlayS;
  else doc["next"] = nullptr;
  std::string payload;
  serializeJson(doc, payload);
  return payload;
}

std::string eventPayload(const char* what, const char* source, const char* reason) {
  JsonDocument doc;
  doc["event_type"] = what;
  doc["source"] = source;
  if (reason) doc["reason"] = reason;
  else doc["reason"] = nullptr;
  std::string payload;
  serializeJson(doc, payload);
  return payload;
}

Command parseCommand(const Topics& topics, const std::string& topic, const std::string& payload) {
  Command command;
  if (topic == topics.base + "/stow/set") {
    if (payload == "PRESS") command.kind = CommandKind::Stow;
    return command;
  }
  if (topic == topics.base + "/play_session/set") {
    if (payload == "ON") command.kind = CommandKind::StartPlay;
    if (payload == "OFF") command.kind = CommandKind::StopPlay;
    return command;
  }
  for (const OnOff& each : kScheduleSwitches) {
    if (topic != topics.base + "/" + each.object + "/set") continue;
    if (payload == "ON" || payload == "OFF") command.kind = each.command;
    command.on = payload == "ON";
    return command;
  }
  if (topic == topics.base + "/speed/set") {
    if (parseNumber(payload, command.value)) {
      command.kind = CommandKind::Speed;
      command.value /= 100;
    }
    return command;
  }
  if (topic == topics.base + "/session_duration/set") {
    if (parseNumber(payload, command.value)) command.kind = CommandKind::SessionDuration;
    return command;
  }
  for (size_t i = 0; i < cwc::kAxisCount; ++i) {
    const std::string axis = topics.base + "/" + kAxisNames[i];
    CommandKind kind = topic == axis + "/position/set"    ? CommandKind::Position
                       : topic == axis + "/max_speed/set" ? CommandKind::MaxSpeed
                                                          : CommandKind::None;
    if (kind == CommandKind::None) continue;
    if (parseNumber(payload, command.value)) {
      command.kind = kind;
      command.axis = cwc::kAxes[i];
    }
    return command;
  }
  return command;
}

}  // namespace home_assistant
