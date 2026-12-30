#pragma once

// The conversation with one camera: its clock, its media services, its
// profiles and their addresses. Tolerant: what a camera doesn't do is
// skipped, and each step leaves one short log line, so a failure can be
// understood from a Diagnostic report. Those lines never hold the camera's
// address, port, path, name, login or tokens. Pure: the sockets, the clock
// and the random numbers are given.

#include <functional>
#include <string>
#include <vector>

#include "onvif/http.h"
#include "onvif/soap.h"

namespace onvif {

// What an exchange that brought no HTTP answer died of, for the log.
enum class Failure { None, NoConnection, NoAnswer, NotHttp, OutOfTime };

class Transport {
 public:
  virtual ~Transport() = default;
  // Connects to `target`, sends `request` and reads the answer. `headOnly`:
  // the body isn't needed.
  virtual Failure exchange(const camera::Target& target, const std::string& request, bool headOnly, HttpResponse& response) = 0;
};

struct Login {
  std::string user;  // "": none
  std::string password;
};

// The Authorization header for a camera that wants HTTP authentication on
// its ONVIF service (instead of, or on top of, WS-UsernameToken), from its
// WWW-Authenticate `challenge`; "" when it can't.
using Authorizer = std::function<std::string(const std::string& challenge, const std::string& method, const std::string& path, const Login& login)>;

// The one the robot uses: Digest only (camera/http_auth.h). Not Basic: any
// device can answer the search as a camera, and would get the password in
// clear. `random` makes the client nonces.
Authorizer httpAuthorizer(std::function<uint32_t()> random);

struct Tools {
  Transport& transport;
  std::function<uint32_t()> nowMs;
  std::function<uint32_t()> random;
  std::function<void(const std::string&)> log;
  std::function<bool()> outOfTime;  // the steps left are skipped
  int64_t robotClock = 0;           // seconds since 1970 when the robot knows the time, else 0
  Authorizer authorize;             // may be empty: no HTTP authentication
};

struct Stream {
  std::string name;
  Codec codec = Codec::Unknown;
  int width = 0;
  int height = 0;
  int fps = 0;
  std::string address;   // rtsp://, "" when the camera gave none that can be used
  std::string snapshot;  // http://, "" likewise
  bool snapshotLogin = true;  // false: the snapshot was seen without a login
  bool loginInside = false;   // an address was dropped: the camera puts its login in the path
  bool recommended = false;

  bool playable() const { return codec == Codec::H264 || codec == Codec::Jpeg; }
};

enum class ReadError { None, Unreachable, BadAnswer, Auth, NoStream };
const char* readErrorName(ReadError error);  // the API's error code

// Reads the streams of the camera whose device service is `service`. A
// refused login is not tried again: cameras lock out after a few.
ReadError readCamera(const camera::Target& service, const Login& login, const Tools& tools, std::vector<Stream>& streams);

// Whether an ONVIF device service answers at `service`, without a login.
bool answersOnvif(const camera::Target& service, Transport& transport);

// Marks the stream to choose: the smallest H.264 one of about 360 lines or
// more, since the picture goes through the robot's Wi-Fi; else the biggest
// one below, else the same among the JPEG ones.
void recommend(std::vector<Stream>& streams);

}  // namespace onvif
