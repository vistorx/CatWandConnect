#pragma once

// WireGuard as a Remote access provider (CONTEXT.md, docs/adr/0015): the
// owner pastes a client configuration of his own WireGuard server. This is
// the pure part: reading the configuration, deciding what may go through the
// tunnel, and following the connection. The tunnel itself is
// src/remote_access/wireguard_provider.cpp.

#include <cstdint>
#include <string>
#include <vector>

#include "remote_access/remote_access.h"

namespace remote_access::wireguard {

constexpr size_t kMaxText = 4096;         // what the owner may paste
constexpr size_t kMaxSaved = 640;         // serialize()'s longest text
constexpr size_t kMaxEndpointHost = 100;
constexpr size_t kMaxRanges = 8;          // IPv4 ranges in AllowedIPs
constexpr uint16_t kDefaultMtu = 1280;    // fits every internet connection
constexpr uint16_t kDefaultKeepalive = 25;
constexpr uint16_t kMaxKeepalive = 120;   // a WireGuard session lasts 180 s

// One [Interface] and one [Peer], IPv4 only. Holds secrets: never log it.
struct Config {
  std::string privateKey;    // keys in base64, checked
  std::string publicKey;     // the server's
  std::string presharedKey;  // empty = none
  uint32_t address = 0;      // the robot's, host byte order
  uint8_t prefix = 32;
  uint16_t listenPort = 0;   // 0 = any
  uint16_t mtu = kDefaultMtu;
  std::string endpointHost;  // a name or an IPv4 address
  uint16_t endpointPort = 0;
  uint16_t keepalive = kDefaultKeepalive;
  std::vector<Network> allowed;  // AllowedIPs as written
};

enum class ParseError : uint8_t {
  Ok,
  Empty,
  TooLong,
  Syntax,
  PrivateKey,
  PublicKey,
  PresharedKey,
  NoAddress,
  Address,
  SeveralAddresses,
  NoPeer,
  SeveralPeers,
  NoEndpoint,
  Endpoint,
  EndpointIpv6,
  NoAllowedIps,
  AllowedIps,
  TooManyRanges,
  AllowedEverything,  // 0.0.0.0/0 with a /32 address: the tunnel's network is not known
  Number,
};

// The API's error code: "wg_empty", "wg_private_key"…; nullptr for Ok.
const char* errorCode(ParseError error);

// Reads a standard client configuration. IPv6 addresses and ranges, DNS and
// the keys only wg-quick uses are left aside. `out` is only filled when Ok.
ParseError parse(const std::string& text, Config& out);

// The configuration as the robot saves it: parse() reads it back.
std::string serialize(const Config& config);

// A base64 key of 32 bytes.
bool decodeKey(const std::string& text, uint8_t key[32]);

// What may go through the tunnel, both ways.
struct Routes {
  std::vector<Network> allowed;
  bool overlapsHome = false;  // the tunnel can't be used on this home network
  bool leftOut = false;       // a range isn't used because it overlaps the home network
};

// AllowedIPs without what would take the home network away: a range that
// covers everything (shorter than /8) or overlaps one of the `home` networks
// is cut down to the tunnel's own network when it holds it, else left out.
// `overlapsHome` when the tunnel's own network overlaps the home network, or
// when nothing is left.
Routes routesFor(const Config& config, const std::vector<Network>& home);

// Follows the connection: when to look the server's name up (and connect to
// it), and what to tell the owner. Connected only while WireGuard has a
// session, which takes a real handshake with the server.
class LinkWatch {
 public:
  void start(uint32_t now);
  // `up`: WireGuard has a session. True when the server's address must be
  // looked up (again) and connected to: then call resolved().
  bool tick(uint32_t now, bool up);
  void resolved(uint32_t now, bool found);

  Link link() const { return link_; }
  const char* problem() const;

  static constexpr uint32_t kHandshakeMs = 90000;   // without one: Failed
  static constexpr uint32_t kLookupMs = 60000;      // between two lookups without a session
  static constexpr uint32_t kRetryLookupMs = 15000; // after a name that wasn't found
  static constexpr uint32_t kGraceMs = 10000;       // between two sessions

 private:
  Link link_ = Link::Stopped;
  uint32_t since_ = 0;     // without a session since
  bool down_ = true;
  bool found_ = true;
  uint32_t lookupAt_ = 0;  // the next lookup
};

}  // namespace remote_access::wireguard
