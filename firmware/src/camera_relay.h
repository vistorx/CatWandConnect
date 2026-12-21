#pragma once

// The Camera relay (ADR 0016): GET /api/camera/stream. On a board with
// PSRAM, the robot connects to the camera on the home network with the saved
// login and passes its answer on to the phone (an MJPEG stream as is, or one
// JPEG per request for a snapshot camera). So the image shows through Remote
// access too, and the login never reaches a browser.
//
// Each relayed image has its own FreeRTOS task holding the camera
// connection, and a ring buffer in PSRAM that the web server's response
// drains. At most camera::kMaxViewers at once; the camera connection closes
// as soon as the phone goes away. No PIN, like GET /api/camera: the main
// screen is open to anyone on the network.

#include <ESPAsyncWebServer.h>
#include <camera/camera.h>

#include <functional>

class CameraRelay {
 public:
  // Whether this board can relay: it has PSRAM (same rule as Remote access).
  static bool supported();

  // `camera` returns the saved camera (any task). Register before any
  // handler of /api/camera, which would also match /api/camera/stream.
  void begin(AsyncWebServer& server, std::function<camera::Camera()> camera);

 private:
  void handle(AsyncWebServerRequest* request);

  std::function<camera::Camera()> camera_;
};
