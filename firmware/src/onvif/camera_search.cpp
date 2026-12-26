#include "camera_search.h"

#include <AsyncJson.h>
#include <WiFi.h>
#include <camera/camera.h>
#include <esp_heap_caps.h>
#include <esp_netif.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>

#include "../log.h"
#include "../pin_http.h"
#include "sockets.h"

namespace {

constexpr uint32_t kSearchMs = 4000;       // listening to the whole home network
constexpr uint32_t kOneCameraMs = 1500;    // to one address, before trying its usual ports
constexpr uint32_t kSearchBudgetMs = 6000;
constexpr uint32_t kPortConnectMs = 500;
constexpr uint32_t kReadBudgetMs = 15000;  // up to 12 streams, a few requests each
// Longest answer: a camera with many profiles sends tens of KB; without
// PSRAM, what is cut off is the last profiles.
constexpr size_t kBufferPsram = 64 * 1024;
constexpr size_t kBufferInternal = 20 * 1024;
constexpr uint32_t kTaskStackBytes = 8192;
constexpr size_t kMinInternalFree = 40 * 1024;  // as for the Camera relay
constexpr uint32_t kForgetMs = 10 * 60 * 1000;  // results nobody used

// Where cameras that don't answer the discovery often have their ONVIF service.
constexpr uint16_t kUsualPorts[] = {80, 2020, 8000, 8080, 8899};

// What must be free before a search: what the rest of the robot needs, and
// what the search takes from it.
size_t neededInternal() {
  const bool psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
  return kMinInternalFree + kTaskStackBytes + (psram ? 0 : kBufferInternal);
}

void sendError(AsyncWebServerRequest* request, int code, const char* error) {
  char body[48];
  snprintf(body, sizeof body, "{\"error\":\"%s\"}", error);
  request->send(code, "application/json", body);
}

void wipe(std::string& secret) {
  std::fill(secret.begin(), secret.end(), '\0');
  secret.clear();
}

onvif::HomeNetwork homeNetwork() {
  if (WiFi.status() != WL_CONNECTED) return {};
  return {ntohl(static_cast<uint32_t>(WiFi.localIP())), ntohl(static_cast<uint32_t>(WiFi.subnetMask()))};
}

}  // namespace

struct CameraSearch::Job {
  CameraSearch* owner;
  bool read;
  onvif::HomeNetwork home;
  uint32_t address = 0;  // the one typed by the owner, 0 = the whole network
  uint16_t port = 0;
  camera::Target service;  // for `read`
  std::string name;        // the camera's address in the API
  onvif::Login login;

  ~Job() {
    wipe(login.user);
    wipe(login.password);
  }
};

void CameraSearch::begin(AsyncWebServer& server, auth::PinGuard& pin, std::function<int64_t()> robotClock) {
  robotClock_ = std::move(robotClock);
  auto* read = new AsyncCallbackJsonWebHandler("/api/camera/search/read", [this, &pin](AsyncWebServerRequest* request, JsonVariant& body) {
    if (requirePin(pin, request)) postRead(request, body);
  });
  read->setMethod(HTTP_POST);
  server.addHandler(read);
  auto* search = new AsyncCallbackJsonWebHandler("/api/camera/search", [this, &pin](AsyncWebServerRequest* request, JsonVariant& body) {
    if (requirePin(pin, request)) postSearch(request, body);
  });
  search->setMethod(HTTP_POST);
  server.addHandler(search);
  // With the PIN, unlike other GETs: it lists devices of the home network.
  server.on("/api/camera/search", HTTP_GET, [this, &pin](AsyncWebServerRequest* request) {
    if (requirePin(pin, request)) get(request);
  });
}

void CameraSearch::get(AsyncWebServerRequest* request) {
  std::string body;
  {
    std::lock_guard<std::mutex> guard(lock_);
    if (!state_.busy() && millis() - changedMs_ > kForgetMs) state_ = {};
    body = onvif::stateJson(state_);
  }
  request->send(200, "application/json", body.c_str());
}

void CameraSearch::postSearch(AsyncWebServerRequest* request, JsonVariant& body) {
  JsonVariantConst address = body["address"];
  auto job = std::make_unique<Job>();
  job->owner = this;
  job->read = false;
  job->home = homeNetwork();
  if (job->home.address == 0) return sendError(request, 409, "no_wifi");
  if (!address.isNull()) {
    if (!address.is<const char*>() || !onvif::parseTyped(address.as<const char*>(), job->address, job->port)) {
      return sendError(request, 400, "invalid_search_address");
    }
    if (!job->home.has(job->address)) return sendError(request, 400, "not_home_network");
  }
  start(request, job.release());
}

void CameraSearch::postRead(AsyncWebServerRequest* request, JsonVariant& body) {
  JsonVariantConst user = body["user"];
  JsonVariantConst password = body["password"];
  auto job = std::make_unique<Job>();
  job->owner = this;
  job->read = true;
  job->home = homeNetwork();
  job->name = body["address"] | "";
  if (job->home.address == 0) return sendError(request, 409, "no_wifi");
  if (!user.isNull()) job->login.user = user | "";
  if (!password.isNull()) job->login.password = password | "";
  if ((!user.isNull() && !user.is<const char*>()) || !camera::validUser(job->login.user) ||
      (job->login.user.empty() && !job->login.password.empty())) {
    return sendError(request, 400, "invalid_camera_user");
  }
  if ((!password.isNull() && !password.is<const char*>()) || !camera::validPassword(job->login.password)) {
    return sendError(request, 400, "invalid_camera_password");
  }
  {
    // Only a camera found by the last search: nothing else gets the login.
    std::lock_guard<std::mutex> guard(lock_);
    for (const onvif::FoundCamera& camera : state_.cameras) {
      if (camera.address() == job->name) job->service = camera.service;
    }
  }
  if (job->service.host.empty()) return sendError(request, 404, "camera_not_found");
  start(request, job.release());
}

// Owns `job`.
void CameraSearch::start(AsyncWebServerRequest* request, Job* job) {
  std::string body;
  const char* error = nullptr;
  {
    std::lock_guard<std::mutex> guard(lock_);
    if (state_.busy()) {
      error = "camera_search_busy";
    } else if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < neededInternal()) {
      error = "low_memory";
    } else {
      state_.phase = job->read ? onvif::SearchState::Phase::Reading : onvif::SearchState::Phase::Searching;
      state_.error.clear();
      state_.readAddress.clear();
      state_.streams.clear();
      if (!job->read) state_.cameras.clear();
      body = onvif::stateJson(state_);
      if (xTaskCreate(task, "camera-search", kTaskStackBytes, job, 1, nullptr) != pdPASS) {
        state_.phase = onvif::SearchState::Phase::Idle;
        error = "low_memory";
      }
    }
  }
  if (error) {
    delete job;
    return sendError(request, strcmp(error, "low_memory") == 0 ? 503 : 409, error);
  }
  request->send(202, "application/json", body.c_str());
}

void CameraSearch::task(void* arg) {
  auto* job = static_cast<Job*>(arg);
  job->owner->run(*job);
  delete job;
  vTaskDelete(nullptr);
}

void CameraSearch::run(Job& job) {
  const bool psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
  const size_t capacity = psram ? kBufferPsram : kBufferInternal;
  char* buffer = static_cast<char*>(heap_caps_malloc(capacity, psram ? MALLOC_CAP_SPIRAM : MALLOC_CAP_8BIT));
  // The Wi-Fi's own interface: a Remote access tunnel is another one.
  char interface[8] = "";
  if (!buffer || esp_netif_get_netif_impl_name(WiFi.STA.netif(), interface) != ESP_OK || !interface[0]) {
    logLine("[onvif] not started: %s", buffer ? "no Wi-Fi interface" : "not enough memory");
    std::lock_guard<std::mutex> guard(lock_);
    state_.phase = onvif::SearchState::Phase::Failed;
    state_.error = buffer ? "no_wifi" : "low_memory";
    changedMs_ = millis();
  } else {
    OnvifSockets sockets({job.home, interface, [] { return uint32_t(millis()); }, [] { return esp_random(); },
                          job.read ? kReadBudgetMs : kSearchBudgetMs, buffer, capacity});
    if (job.read) read(job, sockets);
    else search(job, sockets);
  }
  if (buffer) heap_caps_free(buffer);
}

void CameraSearch::search(Job& job, OnvifSockets& sockets) {
  std::vector<onvif::FoundCamera> found;
  const bool one = job.address != 0;
  onvif::SearchCount count = sockets.discover(one ? job.address : onvif::kDiscoveryGroup, one ? kOneCameraMs : kSearchMs, found);
  logLine("[onvif] %s: %s", one ? "one address" : "search", count.text(found.size()).c_str());
  if (one && job.port != 0 && !found.empty() && found[0].service.port != job.port) found.clear();  // the owner's port wins
  if (one && found.empty()) {
    sockets.connectTimeout(kPortConnectMs);
    camera::Target service;
    service.host = onvif::ipv4Text(job.address);
    service.path = onvif::kDevicePath;
    int tried = 0;
    for (uint16_t port : kUsualPorts) {
      service.port = job.port != 0 ? job.port : port;
      ++tried;
      if (onvif::answersOnvif(service, sockets)) {
        onvif::FoundCamera camera;
        camera.service = service;
        found.push_back(camera);
      }
      if (!found.empty() || job.port != 0 || sockets.outOfTime()) break;
    }
    logLine("[onvif] one address: %d port(s) asked, %s", tried, found.empty() ? "no ONVIF answer" : "a camera answered");
  }
  std::lock_guard<std::mutex> guard(lock_);
  state_.cameras = std::move(found);
  state_.phase = onvif::SearchState::Phase::Done;
  changedMs_ = millis();
}

void CameraSearch::read(Job& job, OnvifSockets& sockets) {
  const uint32_t start = millis();
  std::vector<onvif::Stream> streams;
  onvif::Tools tools{sockets,
                     [] { return uint32_t(millis()); },
                     [] { return esp_random(); },
                     [](const std::string& line) { logLine("[onvif] %s", line.c_str()); },
                     [&sockets] { return sockets.outOfTime(); },
                     robotClock_(),
                     onvif::httpAuthorizer([] { return esp_random(); })};
  onvif::ReadError error = onvif::readCamera(job.service, job.login, tools, streams);
  logLine("[onvif] read %s in %u ms, login %s", error == onvif::ReadError::None ? "done" : onvif::readErrorName(error),
          unsigned(millis() - start), job.login.user.empty() ? "none" : "given");
  std::lock_guard<std::mutex> guard(lock_);
  if (error == onvif::ReadError::None) {
    state_.phase = onvif::SearchState::Phase::Done;
    state_.readAddress = job.name;
    state_.streams = std::move(streams);
  } else {
    state_.phase = onvif::SearchState::Phase::Failed;
    state_.error = onvif::readErrorName(error);
  }
  changedMs_ = millis();
}
