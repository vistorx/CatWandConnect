#pragma once

// WS-Discovery: the question sent to the home network ("which cameras are
// there?") and the cameras found in the answers. Pure.

#include <camera/relay.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace onvif {

constexpr uint32_t kDiscoveryGroup = 0xEFFFFFFA;  // 239.255.255.250
constexpr uint16_t kDiscoveryPort = 3702;
constexpr size_t kMaxCameras = 16;
constexpr const char* kDevicePath = "/onvif/device_service";

// A camera of the home network, as it introduces itself. All personal data.
struct FoundCamera {
  camera::Target service;  // its ONVIF device service; the host is the address that answered
  std::string name;        // "" when it gives none
  std::string hardware;

  // "192.168.1.50", with ":port" when it isn't 80: how the API names it.
  std::string address() const;
};

// `devices`: asks for tds:Device, for the cameras that don't answer to
// NetworkVideoTransmitter.
std::string probeText(const std::string& uuid, bool devices);

// What one answer brought. The names go to the log.
enum class MatchResult { Added, Known, NotCamera, Unreadable, Full };

// Adds the cameras of a ProbeMatches answer from `sender`, one per address
// and port. Every address in it is brought back to `sender`.
MatchResult addMatches(std::string_view xml, uint32_t sender, std::vector<FoundCamera>& found);

// What happened to the probes and their answers, for the log.
struct SearchCount {
  int probes = 0;
  int sendErrors = 0;
  int lastError = 0;  // errno of the last one
  int outside = 0;    // answers from outside the home network
  int results[5] = {};  // by MatchResult

  void answered(MatchResult result) { ++results[static_cast<int>(result)]; }
  std::string text(size_t cameras) const;
};

}  // namespace onvif
