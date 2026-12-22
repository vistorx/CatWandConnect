#include "service.h"

#include <ArduinoJson.h>
#include <AsyncJson.h>
#include <Preferences.h>
#include <WiFi.h>

#include <algorithm>
#include <cstring>

#include "../log.h"
#include "../pin_http.h"
#include "netbird.h"
#include "tailscale.h"
#include "wireguard_provider.h"

using remote_access::Result;
using remote_access::State;
using remote_access::wipe;

namespace {

// Its own NVS namespace: the task writes it while the main loop writes "cwc".
class RemoteStorage : public cwc::Storage {
 public:
  void begin() { prefs_.begin("remote", false); }
  bool read(const char* key, void* data, size_t size) override {
    if (prefs_.getBytesLength(key) != size) return false;
    return prefs_.getBytes(key, data, size) == size;
  }
  bool write(const char* key, const void* data, size_t size) override {
    return prefs_.putBytes(key, data, size) == size;
  }

 private:
  Preferences prefs_;
};

class ArduinoClock : public cwc::Clock {
 public:
  uint32_t nowMs() const override { return millis(); }
};

constexpr uint32_t kTickMs = 250;
// Long enough for the page to see `restart_required` before the restart.
constexpr uint32_t kRestartAfterMs = 3000;

// The private network address's label in the redacted Diagnostic report.
const char* addressLabel(const char* provider) {
  if (std::strcmp(provider, remote_access::kNetbird) == 0) return "netbird-ip";
  return std::strcmp(provider, remote_access::kWireguard) == 0 ? "wireguard-ip" : "tailnet-ip";
}

}  // namespace

RemoteAccessService* RemoteAccessService::active_ = nullptr;

void RemoteAccessService::begin(AsyncWebServer& server, auth::PinGuard& pin, const String& hostname,
                                std::function<void()> restart) {
  active_ = this;
  pin_ = &pin;
  hostname_ = hostname.c_str();
  restart_ = std::move(restart);

  server.on("/api/remote-access", HTTP_GET, [this](AsyncWebServerRequest* request) { getStatus(request); });
  auto* put = new AsyncCallbackJsonWebHandler(
      "/api/remote-access", [this](AsyncWebServerRequest* request, JsonVariant& body) { putStatus(request, body); });
  put->setMethod(HTTP_PUT);
  server.addHandler(put);

  // The core reads its setting on the task, before the first status is asked for.
  xTaskCreate(taskEntry, "remote", 8192, this, 1, nullptr);
}

void RemoteAccessService::taskEntry(void* self) {
  static_cast<RemoteAccessService*>(self)->run();
  vTaskDelete(nullptr);
}

void RemoteAccessService::run() {
  static RemoteStorage storage;
  static ArduinoClock clock;
  static TailscaleProvider tailscale;
  static NetbirdProvider netbird;
  static WireguardProvider wireguard;
  storage.begin();
  remote_access::RemoteAccess remote({&tailscale, &netbird, &wireguard}, storage, clock);
  remote.begin(hostname_);

  // No client can run here (no PSRAM): nothing will ever change, so give the
  // task's RAM back. A key saved by an older firmware goes too.
  remote_access::Status first = remote.status();
  if (std::none_of(first.providers.begin(), first.providers.end(), [](const auto& p) { return p.available; })) {
    if (first.enabled) {
      remote.turnOff();
      remote.tick(false);  // erases what the client kept, too
    }
    std::lock_guard<std::mutex> guard(lock_);
    published_ = remote.status();
    unsupported_ = true;
    return;
  }

  State logged = State::Off;
  std::string loggedAddress;
  uint32_t restartAt = 0;
  for (;;) {
    Change change;
    std::string provider, key, server;
    {
      std::lock_guard<std::mutex> guard(lock_);
      change = pending_;
      pending_ = Change::None;
      provider.swap(pendingProvider_);
      key.swap(pendingKey_);
      server.swap(pendingServer_);
    }
    if (change == Change::On) {
      Result result = remote.turnOn(provider, key, server);
      logLine("[remote] turned on (%s)%s", provider.c_str(),
              result == Result::Ok ? "" : ", could not save the setting");
    } else if (change == Change::Off) {
      remote.turnOff();
      logLine("[remote] turned off, key forgotten");
    }
    wipe(key);

    remote.tick(WiFi.status() == WL_CONNECTED);

    remote_access::Status status = remote.status();
    if (status.state != logged) {
      logged = status.state;
      logLine("[remote] %s", remote_access::stateName(status.state));
      if (status.state == State::RestartRequired) {
        logLine("[remote] restarting to start %s", status.provider);
        restartAt = millis() + kRestartAfterMs;
      }
    }
    if (restartAt != 0 && static_cast<int32_t>(millis() - restartAt) >= 0) {
      restartAt = 0;
      if (restart_) restart_();
    }
    if (status.address != loggedAddress) {
      loggedAddress = status.address;
      if (!status.address.empty()) {
        notePersonal(status.address.c_str(), addressLabel(status.provider));
        logLine("[remote] address %s", status.address.c_str());
      }
    }
    {
      std::lock_guard<std::mutex> guard(lock_);
      published_ = status;
      // Until the task has read it, show the owner's change at once.
      if (pending_ == Change::On) published_.enabled = true;
      if (pending_ == Change::Off) published_.enabled = false;
    }
    vTaskDelay(pdMS_TO_TICKS(kTickMs));
  }
}

remote_access::Status RemoteAccessService::status() {
  std::lock_guard<std::mutex> guard(lock_);
  return published_;
}

bool RemoteAccessService::viaRemoteAccess(AsyncWebServerRequest* request) {
  IPAddress from = request->client()->remoteIP();
  if (from.type() != IPv4) return false;
  IPAddress to = request->client()->localIP();
  uint32_t address = uint32_t(from[0]) << 24 | uint32_t(from[1]) << 16 | uint32_t(from[2]) << 8 | from[3];
  if (active_ == nullptr) return remote_access::isTailnetAddress(address);
  uint32_t own = to.type() == IPv4 ? uint32_t(to[0]) << 24 | uint32_t(to[1]) << 16 | uint32_t(to[2]) << 8 | to[3] : 0;
  return remote_access::viaRemoteAccess(active_->status(), address, own);
}

void RemoteAccessService::getStatus(AsyncWebServerRequest* request) {
  remote_access::Status s = status();
  JsonDocument doc;
  doc["enabled"] = s.enabled;
  doc["state"] = remote_access::stateName(s.state);
  doc["provider"] = s.provider;
  doc["managementUrl"] = s.server;
  JsonArray providers = doc["providers"].to<JsonArray>();
  for (const auto& choice : s.providers) {
    JsonObject p = providers.add<JsonObject>();
    p["id"] = choice.id;
    p["available"] = choice.available;
    p["routes"] = choice.routes;
  }
  doc["address"] = s.address;
  doc["deviceName"] = s.deviceName;
  if (s.keyExpiry > 0) {
    doc["keyExpiry"] = s.keyExpiry;
  } else {
    doc["keyExpiry"] = nullptr;
  }
  if (*s.problem != 0) {
    doc["problem"] = s.problem;
  } else {
    doc["problem"] = nullptr;
  }
  doc["routes"] = s.routes;
  doc["viaRemoteAccess"] = viaRemoteAccess(request);
  String body;
  serializeJson(doc, body);
  request->send(200, "application/json", body);
}

void RemoteAccessService::putStatus(AsyncWebServerRequest* request, JsonVariant& body) {
  if (!requirePin(*pin_, request)) return;
  if (!body["enabled"].is<bool>()) {
    request->send(400, "application/json", "{\"error\":\"invalid_request\"}");
    return;
  }
  const bool enable = body["enabled"];
  std::string key = body["key"] | "";
  remote_access::Status now = status();
  // The provider: the chosen one unless the body picks another.
  std::string provider = body["provider"].is<const char*>() ? body["provider"].as<const char*>() : now.provider;
  const remote_access::ProviderChoice* choice = nullptr;
  for (const auto& p : now.providers) {
    if (provider == p.id) choice = &p;
  }
  // The provider's server (NetBird's management URL, a Headscale server): as
  // sent ("" = the provider's own), else the current one when the provider
  // stays, else the provider's own.
  std::string server;
  if (body["managementUrl"].is<const char*>()) {
    server = body["managementUrl"].as<const char*>();
  } else if (provider == now.provider) {
    server = now.server;
  }
  if (provider == remote_access::kNetbird && server.empty()) server = remote_access::kNetbirdCloud;
  if (provider == remote_access::kWireguard) server.clear();  // in its configuration
  const Result serverResult = remote_access::checkServer(provider, server);
  const bool sameDevice = now.enabled && provider == now.provider && server == now.server;
  const char* error = nullptr;
  if (choice == nullptr) {
    error = "invalid_provider";
  } else if (enable && !choice->available) {
    error = "unsupported";
  } else if (enable && serverResult != Result::Ok) {
    error = remote_access::errorCode(serverResult);
  } else if (enable && key.empty() && !sameDevice) {
    error = "key_required";
  } else if (enable && !key.empty() && !remote_access::validKey(provider, key, server)) {
    error = "invalid_key";
    if (provider == remote_access::kWireguard) {
      remote_access::wireguard::Config config;
      error = remote_access::wireguard::errorCode(remote_access::wireguard::parse(key, config));
    }
  }
  if (error != nullptr) {
    wipe(key);
    request->send(400, "application/json", String("{\"error\":\"") + error + "\"}");
    return;
  }
  bool unsupported;
  {
    std::lock_guard<std::mutex> guard(lock_);
    unsupported = unsupported_;
  }
  if (!unsupported && (!enable || !key.empty())) {
    std::lock_guard<std::mutex> guard(lock_);
    pending_ = enable ? Change::On : Change::Off;
    pendingProvider_ = provider;
    wipe(pendingKey_);
    pendingKey_.swap(key);
    pendingServer_ = server;
    published_.enabled = enable;
    if (enable) {
      for (const auto& p : published_.providers) {
        if (provider == p.id) {
          published_.provider = p.id;
          published_.routes = p.routes;
        }
      }
      published_.server = server;
    }
    if (!enable) {
      published_.state = State::Off;
      published_.address.clear();
      published_.networks.clear();
      published_.keyExpiry = 0;
      published_.problem = "";
    } else {
      published_.state = State::Connecting;
      published_.address.clear();
      published_.networks.clear();
      published_.prefixLength = 0;
      published_.keyExpiry = 0;
      published_.problem = "";
    }
  }
  wipe(key);
  getStatus(request);
}