#pragma once

// Where the Camera search may connect: only to other devices of the home
// network, and only to the camera that answered. Pure.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace onvif {

// The same limit as the Camera address (lib/camera).
constexpr size_t kMaxUriLength = 200;

// Dotted IPv4 only ("192.168.1.50", no leading zero): no name to look up, so
// nothing can point the robot elsewhere. In host byte order.
bool parseIpv4(std::string_view text, uint32_t& address);
std::string ipv4Text(uint32_t address);

// "192.168.1.50" or "192.168.1.50:2020" as the owner types it; port 0 when
// left out.
bool parseTyped(std::string_view text, uint32_t& address, uint16_t& port);

// The robot's Wi-Fi network, in host byte order; {0, 0} while it has none.
struct HomeNetwork {
  uint32_t address = 0;  // the robot's
  uint32_t mask = 0;

  // Whether `other` is another device on it.
  bool has(uint32_t other) const;
};

// An http:// or rtsp:// address split up, its login left out.
struct Uri {
  std::string scheme;  // lowercase
  std::string host;
  uint16_t port = 0;  // 0: the scheme's own
  std::string path;   // with the query, without the fragment; starts with "/"
};
bool splitUri(std::string_view text, Uri& uri);

enum class UriCheck { Ok, Invalid, LoginInside };

// An address given by the camera at `host`, made fit to be saved: it must
// have this scheme; its host becomes `host`, the one that answered (cameras
// say 0.0.0.0 or an old address, and must not point the robot elsewhere);
// "user:password@" and login parameters are taken out. LoginInside: a login
// that can't be taken out, in the path.
UriCheck cameraUri(std::string_view raw, std::string_view scheme, const std::string& host, std::string& out);

}  // namespace onvif
