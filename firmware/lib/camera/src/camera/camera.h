#pragma once

// The Camera address (CONTEXT.md): an IP camera's image the Device interface
// shows behind the joystick, with the camera's optional login. On a board
// with PSRAM the robot relays the image (Camera relay, ADR 0016): the phone
// loads it from the robot, which connects to the camera with the login, so
// the image also shows through Remote access and the login never reaches a
// browser. Otherwise the browser loads it straight from the camera. The
// address is personal data (redacted in the Diagnostic report); the password
// is never returned, logged or reported. Pure: the Device API stores it
// through the Storage port.

#include <robot_core/ports.h>

#include <cstddef>
#include <optional>
#include <string>

namespace camera {

// How the Device interface loads the image: an MJPEG stream it shows as is,
// or a JPEG snapshot it fetches again about every second.
enum class Mode { Stream, Snapshot };

constexpr size_t kMaxAddressLength = 200;
constexpr size_t kMaxUserLength = 64;
constexpr size_t kMaxPasswordLength = 64;

struct Camera {
  std::string address;  // empty: no camera; never holds a login
  Mode mode = Mode::Stream;
  bool relay = true;     // the owner's choice; see relayed()
  std::string user;      // empty: no login
  std::string password;

  bool set() const { return !address.empty(); }
  bool hasCredentials() const { return !user.empty(); }
};

const char* modeName(Mode mode);  // "stream" / "snapshot"
bool parseMode(const std::string& name, Mode& mode);

// Whether it can be a camera's address: empty (no camera), or an http://,
// https:// or rtsp:// address with a host, at most kMaxAddressLength
// printable ASCII characters, without spaces, quotes or angle brackets.
bool validAddress(const std::string& address);

// The camera's host name or IP address, without credentials, port or path,
// for redaction. Empty when there is none.
std::string hostOf(const std::string& address);

// An rtsp:// address: only the robot can show it, never the browser itself.
bool isRtsp(const std::string& address);

// Whether the robot can relay it: an http:// or rtsp:// address (the relay
// speaks no TLS).
bool relayable(const std::string& address);

// Whether the Device interface loads the image from the robot
// (GET /api/camera/stream) rather than from the camera: on a board that can
// relay (with PSRAM), for an http:// or rtsp:// camera, when the relay is on.
// A login or RTSP always turns it on.
bool relayed(const Camera& camera, bool relaySupported);

// Basic auth rules: printable ASCII, at most kMaxUserLength /
// kMaxPasswordLength characters, and no colon in the user name.
bool validUser(const std::string& user);
bool validPassword(const std::string& password);

// Moves a "user:password@" out of an address into `user` and
// `password` (percent-decoded). False, and nothing changed, when there is none.
bool takeCredentials(std::string& address, std::string& user, std::string& password);

// A change from Settings (PUT /api/camera). A user name or password left
// empty keeps the saved one; forgetCredentials clears both.
struct Update {
  std::string address;
  Mode mode = Mode::Stream;
  std::optional<bool> relay;  // left out: kept (on for a new camera)
  std::optional<std::string> user;
  std::optional<std::string> password;
  bool forgetCredentials = false;
};

enum class UpdateError { None, InvalidAddress, InvalidUser, InvalidPassword, RelayUnsupported, RelayNeedsHttp, RtspUnsupported };
const char* updateErrorName(UpdateError error);  // the API's error code

// The camera after `update`, from `saved`. A login needs a board that can
// relay and an http:// or rtsp:// address, and turns the relay on; so does an
// rtsp:// address, always a stream. Removing the camera forgets its login.
UpdateError applyUpdate(const Camera& saved, const Update& update, bool relaySupported, Camera& next);

// The saved camera, or none when never set or unreadable. A camera saved by
// an older firmware keeps working, the login in its address moved out.
Camera load(cwc::Storage& storage);
bool save(cwc::Storage& storage, const Camera& camera);

}  // namespace camera
