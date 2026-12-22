#include "mqtt_bridge.h"

#include <AsyncJson.h>
#include <PubSubClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <home_assistant/home_assistant.h>
#include <identity/identity.h>

#include "device_api.h"
#include "log.h"
#include "pin_http.h"

namespace {

constexpr uint32_t kRetryMs = 10000;
constexpr uint32_t kStateIntervalMs = 500;
constexpr uint32_t kStateRefreshMs = 60000;  // republish even when nothing changed

WiFiClient tcp;
PubSubClient client(tcp);
MqttBridge* instance = nullptr;

const char* activityName(cwc::Activity activity) {
  switch (activity) {
    case cwc::Activity::Manual: return "manual";
    case cwc::Activity::Stowing: return "stowing";
    case cwc::Activity::Calibrating: return "calibrating";
    case cwc::Activity::TuningSpeed: return "tuning_speed";
    case cwc::Activity::Playing: return "playing";
    case cwc::Activity::Idle: break;
  }
  return "idle";
}

MqttConfig loadConfig() {
  MqttConfig config;
  Preferences prefs;
  if (prefs.begin("mqtt", true)) {
    config.enabled = prefs.getBool("enabled", false);
    config.host = prefs.getString("host", "");
    config.port = prefs.getUShort("port", 1883);
    config.user = prefs.getString("user", "");
    config.password = prefs.getString("pass", "");
    prefs.end();
  }
  return config;
}

void saveConfig(const MqttConfig& config) {
  Preferences prefs;
  prefs.begin("mqtt", false);
  prefs.putBool("enabled", config.enabled);
  prefs.putString("host", config.host);
  prefs.putUShort("port", config.port);
  prefs.putString("user", config.user);
  prefs.putString("pass", config.password);
  prefs.end();
}

home_assistant::Device deviceInfo(const String& name, const String& hostname) {
  home_assistant::Device device{name.c_str(), hostname.c_str(), WiFi.macAddress().c_str(), CWC_VERSION,
                                ("http://" + WiFi.localIP().toString() + "/").c_str()};
  // Entity ids follow the name, without the Device ID suffix a default-named
  // robot's hostname gets (#195): the documented catwandconnect_* ids.
  device.entityPrefix = identity::hostnameFor(name.c_str());
  return device;
}

}  // namespace

void MqttBridge::begin(AsyncWebServer& server, auth::PinGuard& pin, DeviceApi& api, const String& name,
                       const String& hostname) {
  api_ = &api;
  pin_ = &pin;
  name_ = name;
  hostname_ = hostname;
  config_ = loadConfig();
  instance = this;

  server.on("/api/mqtt", HTTP_GET, [this](AsyncWebServerRequest* request) { getConfig(request); });
  auto* put = new AsyncCallbackJsonWebHandler(
      "/api/mqtt", [this](AsyncWebServerRequest* request, JsonVariant& body) { putConfig(request, body); });
  put->setMethod(HTTP_PUT);
  server.addHandler(put);

  client.setBufferSize(1024);  // discovery payloads are several hundred bytes
  client.setSocketTimeout(3);
  client.setCallback([](char* topic, uint8_t* payload, unsigned int length) {
    instance->handleMessage(topic, payload, length);
  });
  xTaskCreate(taskEntry, "mqtt", 8192, this, 1, nullptr);
}

void MqttBridge::taskEntry(void* self) { static_cast<MqttBridge*>(self)->run(); }

void MqttBridge::run() {
  uint32_t lastAttempt = 0;
  bool attempted = false;
  for (;;) {
    bool enabled;
    bool reconfigure;
    {
      std::lock_guard<std::mutex> guard(lock_);
      enabled = config_.enabled;
      reconfigure = reconfigure_;
      reconfigure_ = false;
    }
    if (reconfigure && client.connected()) {
      client.publish(home_assistant::Topics(deviceInfo(name_, hostname_)).availability().c_str(),
                     home_assistant::kOffline, true);
      client.disconnect();
    }
    if (reconfigure) attempted = false;

    if (!enabled || WiFi.status() != WL_CONNECTED) {
      if (client.connected()) client.disconnect();
      {
        std::lock_guard<std::mutex> guard(lock_);
        connected_ = false;
      }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    if (!client.connected() && (!attempted || millis() - lastAttempt >= kRetryMs)) {
      attempted = true;
      lastAttempt = millis();
      bool ok = connect();
      std::lock_guard<std::mutex> guard(lock_);
      connected_ = ok;
    }
    if (client.connected()) {
      client.loop();
      publishJournal();
      publishState(false);
      if (api_->availableUpdateGeneration() != updateGeneration_) publishUpdate();
    } else {
      std::lock_guard<std::mutex> guard(lock_);
      connected_ = false;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

bool MqttBridge::connect() {
  MqttConfig config;
  {
    std::lock_guard<std::mutex> guard(lock_);
    config = config_;
  }
  home_assistant::Device device = deviceInfo(name_, hostname_);
  home_assistant::Topics topics(device);
  String clientId = "catwandconnect-" + WiFi.macAddress();
  clientId.replace(":", "");

  client.setServer(config.host.c_str(), config.port);
  const char* user = config.user.isEmpty() ? nullptr : config.user.c_str();
  const char* pass = config.user.isEmpty() ? nullptr : config.password.c_str();
  bool ok = client.connect(clientId.c_str(), user, pass, topics.availability().c_str(), 1, true,
                           home_assistant::kOffline);
  if (!ok) {
    int state = client.state();
    std::lock_guard<std::mutex> guard(lock_);
    // PubSubClient states: negative for network trouble, 4/5 for refused logins.
    error_ = state == MQTT_CONNECT_BAD_CREDENTIALS || state == MQTT_CONNECT_UNAUTHORIZED ? "bad_credentials"
             : state < 0                                                                ? "unreachable"
                                                                                        : "refused";
    logLine("[mqtt] connection to %s:%u failed (state %d)", config.host.c_str(), config.port, state);
    return false;
  }

  for (const auto& message : home_assistant::discovery(device)) {
    client.publish(message.topic.c_str(), message.payload.c_str(), true);
  }
  client.subscribe(topics.commands().c_str());  // stow, play_session, session_duration, schedule...
  client.subscribe(topics.axisCommands().c_str());
  client.subscribe(home_assistant::kHomeAssistantStatus);  // its restarts: resend the time left
  client.publish(topics.availability().c_str(), home_assistant::kOnline, true);
  playRemaining_.force();
  journalId_ = api_->journalLastId();  // events are news, never replayed
  publishState(true);
  publishUpdate();
  {
    std::lock_guard<std::mutex> guard(lock_);
    error_ = "";
  }
  logLine("[mqtt] connected to %s:%u", config.host.c_str(), config.port);
  return true;
}

void MqttBridge::publishState(bool force) {
  uint32_t now = millis();
  if (!force && now - lastStateMs_ < kStateIntervalMs) return;

  uint32_t remainingS = 0;
  home_assistant::State state = api_->withRobot([&remainingS](cwc::Robot& robot) {
    remainingS = robot.playRemainingS();
    home_assistant::State s{};
    for (cwc::Axis axis : cwc::kAxes) {
      size_t i = static_cast<size_t>(axis);
      s.position[i] = robot.position(axis);
      s.maxSpeed[i] = robot.settings().axis(axis).maxSpeed;
    }
    s.activity = activityName(robot.activity());
    s.sessionMinutes = robot.settings().sessionMinutes;
    s.playSpeed = robot.settings().playSpeed;
    return s;
  });
  home_assistant::Topics topics(deviceInfo(name_, hostname_));
  // Retained, so a Home Assistant that subscribes late still gets it; a stale
  // copy replayed at its restart is replaced right after its birth message.
  if (playRemaining_.due(remainingS, now)) {
    client.publish(topics.playRemaining().c_str(), home_assistant::playRemainingPayload(remainingS).c_str(), true);
  }

  state.sessionsToday = api_->sessionsToday();
  DeviceApi::ScheduleState schedule = api_->scheduleState();
  state.scheduleOn = schedule.enabled;
  state.automaticOn = schedule.automatic;
  state.nextPlayS = schedule.next;
  String payload = home_assistant::statePayload(state).c_str();
  bool stale = now - lastStateMs_ >= kStateRefreshMs;
  if (!force && payload == lastState_ && !stale) return;

  client.publish(topics.state().c_str(), payload.c_str(), true);
  lastState_ = payload;
  lastStateMs_ = now;
}

// The Play session event entity: each new journal event, not retained, so
// Home Assistant never fires an old one again.
void MqttBridge::publishJournal() {
  if (api_->journalLastId() == journalId_) return;
  home_assistant::Topics topics(deviceInfo(name_, hostname_));
  for (const DeviceApi::JournalEvent& e : api_->journalSince(journalId_)) {
    client.publish(topics.playEvent().c_str(), home_assistant::eventPayload(e.what, e.source, e.reason).c_str(), false);
    journalId_ = e.id;
  }
  publishState(true);  // Sessions today
}

// The Firmware entity: installed version, and the latest one the Device
// interface reported from the Update feed.
void MqttBridge::publishUpdate() {
  updateGeneration_ = api_->availableUpdateGeneration();
  DeviceApi::AvailableUpdate available = api_->availableUpdate();
  std::string payload =
      home_assistant::updatePayload({CWC_VERSION, available.version.c_str(), available.notes.c_str()});
  home_assistant::Topics topics(deviceInfo(name_, hostname_));
  client.publish(topics.update().c_str(), payload.c_str(), true);
}

void MqttBridge::handleMessage(const char* topic, const uint8_t* payload, unsigned int length) {
  home_assistant::Topics topics(deviceInfo(name_, hostname_));
  std::string text(reinterpret_cast<const char*>(payload), length);
  if (home_assistant::homeAssistantOnline(topic, text)) {
    playRemaining_.force();
    publishState(true);
    return;
  }
  home_assistant::Command command = home_assistant::parseCommand(topics, topic, text);

  // They take the robot lock themselves.
  if (command.kind == home_assistant::CommandKind::Schedule ||
      command.kind == home_assistant::CommandKind::AutomaticSessions) {
    bool saved = command.kind == home_assistant::CommandKind::Schedule ? api_->setSchedule(command.on)
                                                                       : api_->setAutomaticSessions(command.on);
    if (!saved) logLine("[mqtt] could not save the Schedule");
    publishState(true);
    return;
  }

  api_->withRobotFrom(play_journal::Source::HomeAssistantMqtt, [&](cwc::Robot& robot) {
    switch (command.kind) {
      case home_assistant::CommandKind::Stow:
        robot.stow();
        break;
      case home_assistant::CommandKind::Position:
        robot.manualGoto(command.axis, command.value);
        break;
      case home_assistant::CommandKind::MaxSpeed: {
        cwc::RobotSettings settings = robot.settings();
        cwc::AxisSettings& a = settings.axis(command.axis);
        a.maxSpeed = command.value;
        // Home Assistant knows only the maximum: a lower maximum takes the
        // minimum speed down with it rather than being refused.
        if (a.minSpeed >= a.maxSpeed) a.minSpeed = cwc::defaultMinSpeed(a.maxSpeed);
        if (!robot.applySettings(settings).ok()) logLine("[mqtt] rejected maximum speed %s", text.c_str());
        break;
      }
      // Refusals republish the real state below, so the switch flips back;
      // the Play session journal records them with their reason.
      case home_assistant::CommandKind::StartPlay:
        robot.startPlaySession(robot.settings().sessionMinutes);
        break;
      case home_assistant::CommandKind::StopPlay:
        robot.stopPlaySession();
        break;
      case home_assistant::CommandKind::SessionDuration: {
        // Whole minutes only; setSessionMinutes() enforces 1–60 and persists
        // once the robot is idle.
        float minutes = command.value;
        bool valid = minutes >= 0 && minutes <= 255 && minutes == static_cast<float>(static_cast<int>(minutes));
        if (!valid || !robot.setSessionMinutes(static_cast<uint8_t>(minutes))) {
          logLine("[mqtt] rejected Session duration %s", text.c_str());
        }
        break;
      }
      case home_assistant::CommandKind::Speed: {
        // The main screen's speed slider; the Robot core enforces 10–100 %
        // and every open page follows through /ws.
        cwc::RobotSettings settings = robot.settings();
        settings.playSpeed = command.value;
        if (!robot.applySettings(settings).ok()) logLine("[mqtt] rejected Speed %s", text.c_str());
        break;
      }
      case home_assistant::CommandKind::Schedule:  // handled above
      case home_assistant::CommandKind::AutomaticSessions:
      case home_assistant::CommandKind::None:
        break;
    }
    return 0;
  });
  publishState(true);
}

MqttStatus MqttBridge::status() {
  std::lock_guard<std::mutex> guard(lock_);
  return {config_.enabled, connected_, config_.host, config_.port, config_.user, error_};
}

// --- REST: broker settings ----------------------------------------------------------

void MqttBridge::getConfig(AsyncWebServerRequest* request) {
  JsonDocument doc;
  {
    std::lock_guard<std::mutex> guard(lock_);
    doc["enabled"] = config_.enabled;
    doc["host"] = config_.host;
    doc["port"] = config_.port;
    doc["user"] = config_.user;
    doc["passwordSet"] = !config_.password.isEmpty();
    doc["connected"] = connected_;
    doc["error"] = error_;
  }
  doc["baseTopic"] = home_assistant::Topics(deviceInfo(name_, hostname_)).base;
  String body;
  serializeJson(doc, body);
  request->send(200, "application/json", body);
}

void MqttBridge::putConfig(AsyncWebServerRequest* request, JsonVariant& body) {
  if (!requirePin(*pin_, request)) return;
  MqttConfig next;
  {
    std::lock_guard<std::mutex> guard(lock_);
    next = config_;
  }
  if (body["enabled"].is<bool>()) next.enabled = body["enabled"];
  if (body["host"].is<const char*>()) {
    next.host = body["host"].as<const char*>();
    next.host.trim();
  }
  if (body["port"].is<int>()) next.port = body["port"].as<int>();
  if (body["user"].is<const char*>()) next.user = body["user"].as<const char*>();
  if (body["password"].is<const char*>()) next.password = body["password"].as<const char*>();  // omitted: kept

  if (next.enabled && next.host.isEmpty()) {
    request->send(400, "application/json", "{\"error\":\"mqtt_host_required\"}");
    return;
  }
  if (!body["port"].isNull() && (body["port"].as<int>() < 1 || body["port"].as<int>() > 65535)) {
    request->send(400, "application/json", "{\"error\":\"mqtt_port_invalid\"}");
    return;
  }
  saveConfig(next);
  {
    std::lock_guard<std::mutex> guard(lock_);
    config_ = next;
    reconfigure_ = true;
    error_ = "";
  }
  getConfig(request);
}
