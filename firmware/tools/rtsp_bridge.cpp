// The robot's Camera relay for RTSP, on a computer: connects to an RTSP camera
// with the firmware's own code and writes what the phone would get, to try a
// camera, or changes to the client, without a robot. From firmware/:
//
//   g++ -std=c++17 -O2 -Ilib/camera/src -Ilib/robot_core/src -Isrc -o rtsp_bridge
//     tools/rtsp_bridge.cpp src/rtsp_link.cpp lib/camera/src/camera/*.cpp   (one line)
//   ./rtsp_bridge rtsp://192.168.1.50/stream1 > out.mp4
//
// The login goes in RTSP_USER and RTSP_PASSWORD. The log goes to stderr,
// after a first line with the Content-Type once pictures come, or
// "error: <the API's error code>". dev_server.mjs uses it with RTSP_BRIDGE.
// SLOW=<bytes per second> plays a phone on a slow connection.

#include <poll.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>

#include "rtsp_link.h"

namespace {

constexpr size_t kBufferBytes = 768 * 1024;  // as on the robot

class Bridge : public RtspHost {
 public:
  bool begin(const std::string& contentType) override {
    fprintf(stderr, "type: %s\n", contentType.c_str());
    return true;
  }
  bool admit(size_t n, bool key) override {
    drain();
    return gate_.admit(n, key, queue_.size(), kBufferBytes - queue_.size(), now());
  }
  void write(const std::string& head, const uint8_t* data, size_t n) override {
    queue_ += head;
    queue_.append(reinterpret_cast<const char*>(data), n);
    drain();
  }
  void log(camera::StageLog::Stage stage, const std::string& key, const std::string& text) override {
    unsigned skipped = 0;
    if (log_.fresh(stage, key, now(), skipped)) fprintf(stderr, "%s\n", text.c_str());
  }
  bool cancelled() override {
    drain();
    pollfd out = {STDOUT_FILENO, 0, 0};
    return gone_ || (poll(&out, 1, 0) > 0 && (out.revents & (POLLERR | POLLHUP)));
  }
  uint32_t now() override {
    using namespace std::chrono;
    return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
  }
  uint32_t random() override { return random_(); }
  void rest() override {}
  void* allocate(size_t n) override { return malloc(n); }
  void release(void* memory) override { free(memory); }

 private:
  // The phone's side: takes what it can, never waits.
  void drain() {
    size_t allowed = queue_.size();
    if (slow_ > 0) {
      const uint32_t t = now();
      allowed = std::min<size_t>(allowed, static_cast<size_t>(slow_) * (t - drained_) / 1000);
      if (allowed == 0) return;
      drained_ = t;
    }
    while (allowed > 0) {
      pollfd out = {STDOUT_FILENO, POLLOUT, 0};
      if (poll(&out, 1, 0) <= 0 || !(out.revents & POLLOUT)) return;
      ssize_t n = ::write(STDOUT_FILENO, queue_.data(), std::min<size_t>(allowed, 4096));
      if (n <= 0) {
        gone_ = true;
        return;
      }
      queue_.erase(0, static_cast<size_t>(n));
      allowed -= static_cast<size_t>(n);
    }
  }

  std::string queue_;
  camera::PictureGate gate_;
  camera::StageLog log_;
  std::mt19937 random_{std::random_device{}()};
  const long slow_ = getenv("SLOW") ? atol(getenv("SLOW")) : 0;
  uint32_t drained_ = now();
  bool gone_ = false;
};

std::string environment(const char* name) {
  const char* value = getenv(name);
  return value ? value : "";
}

}  // namespace

int main(int argc, char** argv) {
  signal(SIGPIPE, SIG_IGN);
  camera::Target target;
  if (argc != 2 || !camera::parseTarget(argv[1], target) || !target.rtsp) {
    fprintf(stderr, "usage: rtsp_bridge rtsp://<camera>/<path>\n");
    return 2;
  }
  Bridge bridge;
  camera::RelayError error = showRtsp(target, environment("RTSP_USER"), environment("RTSP_PASSWORD"), bridge);
  if (error == camera::RelayError::None) return 0;
  fprintf(stderr, "error: %s\n", camera::relayErrorName(error));
  return 1;
}
