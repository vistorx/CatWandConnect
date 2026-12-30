#pragma once

// The sockets of the Camera relay's RTSP client (lib/camera/rtsp_client.h):
// one TCP connection to the camera, and a pair of UDP ports when it won't
// send its pictures over TCP. Plain BSD sockets, which lwIP has too, so
// tools/rtsp_bridge.cpp runs this very file on a computer.

#include <camera/relay.h>
#include <camera/rtsp_client.h>

#include <cstdint>
#include <string>

// What the link needs from where it runs.
class RtspHost : public camera::RtspOutput {
 public:
  virtual bool cancelled() = 0;  // the phone went away
  virtual uint32_t now() = 0;    // ms
  virtual uint32_t random() = 0;
  virtual void rest() = 0;  // lets other tasks run, now and then while packets keep coming
  virtual void* allocate(size_t n) = 0;  // nullptr when there is no room
  virtual void release(void* memory) = 0;
};

// Largest picture passed on; a larger one is left out.
constexpr size_t kRtspPictureBytes = 512 * 1024;

// Shows the camera until the phone goes away or something fails, then ends
// the camera's session. Blocks: call it from its own task. The error is None
// when pictures were shown.
camera::RelayError showRtsp(const camera::Target& target, const std::string& user, const std::string& password,
                            RtspHost& host);
