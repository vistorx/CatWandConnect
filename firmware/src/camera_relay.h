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
#include <soc/soc_caps.h>

#include <functional>

// Whether this firmware has the RTSP part (about 60 KB of flash). Left out on
// the ESP32-C3, which can't have PSRAM, and on the classic ESP32, whose app
// slot is nearly full and whose boards hardly ever have any.
#if SOC_SPIRAM_SUPPORTED && !defined(CONFIG_IDF_TARGET_ESP32)
#define CWC_CAMERA_RTSP 1
#else
#define CWC_CAMERA_RTSP 0
#endif

class CameraRelay {
 public:
  // Whether this board can relay: it has PSRAM (same rule as Remote access).
  static bool supported();
  // Whether it can relay rtsp:// cameras too.
  static bool rtspSupported();

  // The owner saved the camera: a login it refused may be sent again.
  static void cameraSaved();

  // `camera` returns the saved camera (any task). Register before any
  // handler of /api/camera, which would also match /api/camera/stream.
  void begin(AsyncWebServer& server, std::function<camera::Camera()> camera);

 private:
  void handle(AsyncWebServerRequest* request);

  std::function<camera::Camera()> camera_;
};
