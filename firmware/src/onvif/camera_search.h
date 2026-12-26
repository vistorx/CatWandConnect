#pragma once

// The Camera search (ADR 0016): /api/camera/search and
// /api/camera/search/read (docs/api.md). Finds the ONVIF cameras of the home
// network and reads the streams of the one the owner picks. One at a time, on its own
// short-lived task, only when the owner asks. The camera's login stays in
// the request being made: the owner saves it with the Camera address, or not
// at all. The log tells what happened without anything personal.

#include <ESPAsyncWebServer.h>
#include <auth/pin_guard.h>
#include <onvif/state.h>

#include <functional>
#include <mutex>

class CameraSearch {
 public:
  // `robotClock`: seconds since 1970, 0 while the Robot clock is unset (any
  // task). Register before any handler of /api/camera, which would also
  // match these paths.
  void begin(AsyncWebServer& server, auth::PinGuard& pin, std::function<int64_t()> robotClock);

 private:
  struct Job;

  void get(AsyncWebServerRequest* request);
  void postSearch(AsyncWebServerRequest* request, JsonVariant& body);
  void postRead(AsyncWebServerRequest* request, JsonVariant& body);
  void start(AsyncWebServerRequest* request, Job* job);
  void run(Job& job);
  void search(Job& job, class OnvifSockets& sockets);
  void read(Job& job, class OnvifSockets& sockets);
  static void task(void* arg);

  std::function<int64_t()> robotClock_;
  std::mutex lock_;
  onvif::SearchState state_;  // under lock_
  uint32_t changedMs_ = 0;    // under lock_
};
