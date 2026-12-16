#pragma once

// The Camera address (CONTEXT.md): an IP camera's image the Device interface
// shows behind the joystick. The browser loads it straight from the camera;
// the robot only keeps the address, which is personal data (redacted in the
// Diagnostic report). Pure: the Device API stores it through the Storage port.

#include <robot_core/ports.h>

#include <cstddef>
#include <string>

namespace camera {

// How the Device interface loads the image: an MJPEG stream it shows as is,
// or a JPEG snapshot it fetches again about every second.
enum class Mode { Stream, Snapshot };

constexpr size_t kMaxAddressLength = 200;

struct Camera {
  std::string address;  // empty: no camera
  Mode mode = Mode::Stream;

  bool set() const { return !address.empty(); }
};

const char* modeName(Mode mode);  // "stream" / "snapshot"
bool parseMode(const std::string& name, Mode& mode);

// Whether a browser can load it as an image: empty (no camera), or an
// http:// or https:// address with a host, at most kMaxAddressLength
// printable ASCII characters, without spaces, quotes or angle brackets.
// RTSP is refused: browsers cannot play it (go2rtc turns it into MJPEG).
bool validAddress(const std::string& address);

// The camera's host name or IP address, without credentials, port or path,
// for redaction. Empty when there is none.
std::string hostOf(const std::string& address);

// The saved camera, or none when never set or unreadable.
Camera load(cwc::Storage& storage);
bool save(cwc::Storage& storage, const Camera& camera);

}  // namespace camera
