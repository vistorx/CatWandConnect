#pragma once

// The Camera relay's pure parts (ADR 0016): what the robot sends to the
// camera, how it reads the camera's answer, and how many phones it serves at
// once. The ESP32 glue (src/camera_relay.cpp) owns the sockets and the task.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace camera {

// At most this many relayed images at once (each holds a camera connection,
// a task and a buffer); one more phone gets camera_busy.
constexpr int kMaxViewers = 2;

// Where the relay connects: host (without brackets for IPv6), port, and the
// path with its query.
struct Target {
  std::string host;
  uint16_t port = 80;
  std::string path = "/";
};

// The camera's http:// address as a Target; false for https://, a bad port
// or no host. The address holds no login (see takeCredentials()).
bool parseTarget(const std::string& address, Target& target);

std::string base64(const std::string& data);

// The HTTP request for the camera, with Basic auth when `user` is set.
std::string requestText(const Target& target, const std::string& user, const std::string& password);

// The status line and the headers the relay cares about.
struct ResponseHead {
  int status = 0;
  std::string contentType;
  bool chunked = false;
  long contentLength = -1;  // -1: not given
};

// `head`: everything up to and including the blank line.
bool parseResponseHead(const std::string& head, ResponseHead& out);

enum class RelayError { None, Busy, Auth, Unreachable, BadResponse, NotRelayed };
const char* relayErrorName(RelayError error);  // the API's error code
int relayErrorStatus(RelayError error);        // its HTTP status

// What the phone gets for the camera's answer: its image (2xx with an image
// or multipart type), camera_auth (401/403) or camera_bad_response.
RelayError classify(const ResponseHead& head);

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
