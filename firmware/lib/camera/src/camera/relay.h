#pragma once

// The Camera relay's pure parts (ADR 0016): what the robot sends to the
// camera, how it reads the camera's answer, and how many phones it serves at
// once. The ESP32 glue (src/camera_relay.cpp) owns the sockets and the task.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "camera/http_auth.h"

namespace camera {

// At most this many relayed images at once (each holds a camera connection,
// a task and a buffer); one more phone gets camera_busy.
constexpr int kMaxViewers = 2;

// Where the relay connects: host (without brackets for IPv6), port, and the
// path with its query, over HTTP or RTSP.
struct Target {
  std::string host;
  uint16_t port = 80;
  std::string path = "/";
  bool rtsp = false;
};

// The camera's http:// or rtsp:// address as a Target; false for https://, a bad port
// or no host. The address holds no login (see takeCredentials()).
bool parseTarget(const std::string& address, Target& target);

// The HTTP request for the camera, with `authorization`, a whole header line
// from Authenticator::header() or "".
std::string requestText(const Target& target, const std::string& authorization);

// The status line and the headers the relay cares about.
struct ResponseHead {
  int status = 0;
  std::string contentType;
  bool chunked = false;
  long contentLength = -1;  // -1: not given
  std::vector<std::string> authenticate;  // the WWW-Authenticate values, for Authenticator
};

// `head`: everything up to and including the blank line.
bool parseResponseHead(const std::string& head, ResponseHead& out);

enum class RelayError {
  None, Busy, Auth, Unreachable, BadResponse, NotRelayed,
  // RTSP only:
  H265,      // a codec most browsers can't play
  Codec,     // another one
  Silent,    // the camera agreed, then no usable picture came
  TooLarge,  // its pictures don't fit
};
const char* relayErrorName(RelayError error);  // the API's error code
int relayErrorStatus(RelayError error);        // its HTTP status

// What the phone gets for the camera's answer: its image (2xx with an image
// or multipart type), camera_auth (401/403) or camera_bad_response.
RelayError classify(const ResponseHead& head);

// Whether an answer other than a 401 may still be a camera asking for the
// login its own way: a plain 403, or a web page instead of the image. Not a
// 404 or a busy camera: those must not get a login in clear.
bool mayWantLogin(const ResponseHead& head);

// The login the camera refused. Pages try again by themselves, and cameras
// lock an account after a few wrong logins: it isn't sent again until the
// owner saves the camera, or for kHoldMs (it may have been changed on the
// camera). Not thread safe.
class RefusedLogin {
 public:
  static constexpr uint32_t kHoldMs = 30 * 60 * 1000;

  void refused(const std::string& address, const std::string& user, const std::string& password, uint32_t nowMs);
  bool holds(const std::string& address, const std::string& user, const std::string& password, uint32_t nowMs);
  void forget() { *this = RefusedLogin(); }

 private:
  std::string address_, user_, password_;  // no user: nothing refused
  uint32_t at_ = 0;
};

// Removes the chunked transfer framing from a camera's answer, so the relay
// passes on the bytes the camera meant (its own response is chunked again).
class Dechunker {
 public:
  // Decodes `n` bytes into `out` (room for `n` bytes); returns how many.
  size_t feed(const char* in, size_t n, char* out);
  bool done() const { return state_ == State::Done; }
  bool failed() const { return state_ == State::Failed; }

 private:
  enum class State { Size, Extension, SizeLf, Data, DataCr, DataLf, Trailer, TrailerLf, Done, Failed };
  State state_ = State::Size;
  size_t remaining_ = 0;
  int digits_ = 0;
  bool lineEmpty_ = true;  // in Trailer: nothing on the current line yet
};

// Counts the relayed images; safe from any task.
class ViewerSlots {
 public:
  explicit ViewerSlots(int max) : max_(max) {}
  bool acquire();
  void release();
  int inUse() const { return used_.load(); }

 private:
  const int max_;
  std::atomic<int> used_{0};
};

}  // namespace camera
