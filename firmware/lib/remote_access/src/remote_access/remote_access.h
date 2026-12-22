#pragma once

// Remote access (CONTEXT.md, docs/adr/0015): the robot joins the owner's
// private network through a Remote access provider, so its page opens from
// anywhere. Off by default; the owner turns it on with a key from his
// provider account, and turning it off disconnects and forgets the key.
//
// Pure: the provider client sits behind the Provider port, the settings go
// through the Storage port, and nothing here blocks. Everything that may take
// time (joining, leaving) happens in tick(), which the firmware runs on its
// own task.

#include <robot_core/ports.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace remote_access {

// What the provider's client says about its connection.
enum class Link : uint8_t {
  Stopped,
  Connecting,   // joining, registering or reconnecting
  Connected,
  KeyRejected,  // the key expired or was revoked: a new one is needed
  Failed,
};

// An IPv4 network, address in host byte order.
struct Network {
  uint32_t address = 0;
  uint8_t prefix = 32;

  uint32_t mask() const { return prefix == 0 ? 0 : 0xffffffffu << (32 - prefix); }
  bool contains(uint32_t ip) const { return ((ip ^ address) & mask()) == 0; }
  bool overlaps(const Network& other) const {
    return prefix <= other.prefix ? contains(other.address) : other.contains(address);
  }
};

struct ProviderStatus {
  Link link = Link::Stopped;
  bool direct = false;     // when connected: a direct path to a device, not only the provider's relay
  uint32_t address = 0;    // the robot's IPv4 address on the private network, 0 = none yet
  uint8_t prefixLength = 0;  // the private network around `address` (16 for a /16), 0 = not known
  int64_t keyExpiry = 0;   // Unix time the robot's key expires at, 0 = never or not known
  const char* problem = "";  // what keeps it from connecting, when the client knows (kServerUnreachable…)
  bool viaOwnServer = false;  // when connected: through the owner's server, neither a relay nor a direct path
  std::vector<Network> networks = {};  // the addresses that reach the robot through it, when the client knows
};

// The owner's own server doesn't answer, or not as such a server.
constexpr const char* kServerUnreachable = "server_unreachable";
// WireGuard: the server's name isn't found, it never answers the handshake,
// or the tunnel uses the home network's addresses.
constexpr const char* kServerNotFound = "server_not_found";
constexpr const char* kNoHandshake = "no_handshake";
// WireGuard: no NTP server gave the robot the time its handshake needs.
constexpr const char* kNoTime = "no_time";
constexpr const char* kOverlapsHome = "overlaps_home";
// WireGuard, connected: some of AllowedIPs aren't used, they overlap the home
// network.
constexpr const char* kRangesLeftOut = "ranges_left_out";

// One Remote access provider's client: Tailscale, NetBird or WireGuard.
class Provider {
 public:
  virtual ~Provider() = default;

  virtual const char* id() const = 0;  // "tailscale", "netbird", "wireguard"
  // False when this firmware has no client for the chip it runs on.
  virtual bool available() const = 0;
  // Whether it can offer routes to other devices of the home network (#271).
  virtual bool routes() const = 0;
  // True when its client can start only once per boot: once it ran, any
  // later start (of any provider) needs a restart of the robot.
  virtual bool startsOncePerBoot() const { return false; }

  // Joins the private network with `key` (a WireGuard configuration for
  // WireGuard), as `deviceName`. `server` is the
  // provider's coordination server: NetBird's management URL, or the owner's
  // own Headscale server for Tailscale, empty for Tailscale's. False when the
  // client could not even start (out of memory).
  virtual bool start(const std::string& key, const std::string& deviceName, const std::string& server) = 0;
  // Disconnects. May take a few seconds.
  virtual void stop() = 0;
  // Erases what the client kept to rejoin as the same device.
  virtual void forget() = 0;
  // The Wi-Fi came back after a drop: reopen the connections.
  virtual void networkChanged() = 0;
  // Called again and again while started and on Wi-Fi, for a client that
  // doesn't follow its connection by itself. May take a few seconds.
  virtual void tick() {}
  virtual ProviderStatus status() const = 0;
};

enum class State : uint8_t {
  Off,
  Connecting,
  Connected,  // through the owner's own server (WireGuard)
  ConnectedDirect,
  ConnectedRelay,
  KeyExpired,
  Error,
  Unsupported,      // no client for this chip in this firmware
  RestartRequired,  // the change needs a restart of the robot to take effect
};

// "off", "connecting", "connected", "connected_direct", "connected_relay", "key_expired",
// "error", "unsupported", "restart_required": the API's and the Diagnostic
// report's words.
const char* stateName(State state);

// A provider this firmware has, as the owner may choose it.
struct ProviderChoice {
  const char* id = "";
  bool available = false;
  bool routes = false;
};

// What the owner sees. Never carries the key.
struct Status {
  State state = State::Off;
  bool enabled = false;
  const char* provider = "";  // the chosen provider, also when off
  bool routes = false;
  std::string server;      // the chosen provider's server (NetBird's management URL, a Headscale server),
                           // empty for Tailscale's own
  std::string address;     // "100.101.102.103", empty until known
  uint8_t prefixLength = 0;  // the private network around `address`, 0 = not known
  std::string deviceName;  // the robot's name on the private network
  int64_t keyExpiry = 0;   // Unix time, 0 = never or not known
  const char* problem = "";  // ProviderStatus::problem while turned on
  std::vector<Network> networks;  // ProviderStatus::networks
  std::vector<ProviderChoice> providers;
};

enum class Result : uint8_t {
  Ok,
  InvalidKey,
  Unsupported,
  StorageFailed,
  InvalidServer,
  UnknownProvider,
  ServerTooLong,
  ServerNotHttps,
  ServerHasPath,
};

// The API's error code for a refused change: "invalid_key", "unsupported",
// "storage", "invalid_url", "invalid_provider", "url_too_long",
// "url_not_https", "url_path"; nullptr for Ok.
const char* errorCode(Result result);

constexpr const char* kTailscale = "tailscale";
constexpr const char* kNetbird = "netbird";
constexpr const char* kWireguard = "wireguard";
// NetBird's own management server, for owners with a NetBird cloud account.
constexpr const char* kNetbirdCloud = "https://api.netbird.io";

constexpr size_t kMaxKeyLength = 120;
// Whether `key` looks like a key of `provider`. Tailscale: an auth key,
// "tskey-" then letters, digits and dashes, at most kMaxKeyLength characters
// in all; with the owner's own Headscale `server`, a Headscale pre-auth key
// ("hskey-auth-…", or 48 hexadecimal digits before Headscale 0.28). NetBird: a
// setup key, a UUID (8-4-4-4-12 hexadecimal digits). WireGuard: a client
// configuration (wireguard.h, which also says what is wrong with it).
bool validKey(const std::string& provider, const std::string& key, const std::string& server = "");

// Whether `url` can be a NetBird management URL: "https://", a host name or
// IPv4 address, an optional port, an optional final "/"; kMaxServerLength
// characters at most.
constexpr size_t kMaxServerLength = 127;
bool validServer(const std::string& url);

// Whether `server` can be `provider`'s server, and if not, what is wrong with
// it. Tailscale: empty (Tailscale's own) or a Headscale server, an address as
// for validServer() with a host name of kMaxHeadscaleHost characters at most
// (the client's limit). HTTPS only: the robot reads the server's public key
// there, and nothing else proves it is the owner's.
constexpr size_t kMaxHeadscaleHost = 63;
Result checkServer(const std::string& provider, const std::string& server);

// The host name and the port (443 by default) of a valid server address.
std::string serverHost(const std::string& url);
uint16_t serverPort(const std::string& url);

// What the robot's log says of an error of the NetBird client: the client's
// text, without the names of the owner's servers, which the redacted
// Diagnostic report hides. Empty when there is none.
std::string netbirdErrorText(const std::string& error);

// Overwrites a key before letting go of it.
void wipe(std::string& text);

// Reads a Headscale server's public key from its answer to
// `GET /key?v=<version>` (the whole HTTP answer, headers included):
// {"publicKey":"mkey:<64 hexadecimal digits>"}. False when it isn't there.
bool parseServerKey(const std::string& answer, uint8_t key[32]);

// Whether an IPv4 address (host byte order) is on a tailnet: 100.64.0.0/10,
// where Tailscale gives each device its address, and NetBird too by default.
bool isTailnetAddress(uint32_t address);

// Whether a request from `from` (IPv4, host byte order) comes over remote
// access: from 100.64.0.0/10, from the private network the robot is on (a
// NetBird or WireGuard network may use another range), or to the robot's
// address there (`to`, 0 = not known).
bool viaRemoteAccess(const Status& status, uint32_t from, uint32_t to = 0);

// "a.b.c.d" for an IPv4 address in host byte order, empty for 0.
std::string addressText(uint32_t address);

class RemoteAccess {
 public:
  // `providers`: every provider this firmware has; the first is the default
  // choice.
  RemoteAccess(std::vector<Provider*> providers, cwc::Storage& storage, const cwc::Clock& clock)
      : providers_(std::move(providers)), storage_(storage), clock_(clock) {}
  RemoteAccess(Provider& provider, cwc::Storage& storage, const cwc::Clock& clock)
      : RemoteAccess(std::vector<Provider*>{&provider}, storage, clock) {}

  // Reads the saved setting; `deviceName` is the robot's name on the private
  // network (its hostname).
  void begin(const std::string& deviceName);

  // The owner turns it on with `provider` and a key from his account there
  // (Settings → Network → Remote access). `server`: NetBird's management URL,
  // empty for NetBird's cloud; or the owner's Headscale server for Tailscale,
  // empty for Tailscale's own; ignored for WireGuard, whose `key` is the whole
  // configuration. Saved at once; joining
  // happens in the next tick() with Wi-Fi. Another provider, server or key
  // replaces the device the robot joined as.
  Result turnOn(const std::string& provider, const std::string& key, const std::string& server = "");
  // The same with the chosen provider and its server.
  Result turnOn(const std::string& key);
  // Disconnects and forgets the key, in the next tick().
  Result turnOff();

  // Joins, leaves or reconnects as the setting and the Wi-Fi require.
  // `wifiConnected`: the robot is on the home network.
  void tick(bool wifiConnected);

  Status status() const;

  // Wait before trying again when the client could not start.
  static constexpr uint32_t kRetryMs = 30000;

 private:
  bool save();
  bool saveWireguard();
  Provider* find(const std::string& id) const;
  Provider& chosen() const { return *providers_[chosen_]; }

  std::vector<Provider*> providers_;
  cwc::Storage& storage_;
  const cwc::Clock& clock_;
  std::string deviceName_;

  size_t chosen_ = 0;        // index in providers_
  bool enabled_ = false;
  std::string key_;
  std::string server_;

  bool started_ = false;     // the chosen provider was started and not stopped since
  Provider* leaving_ = nullptr;  // stop and forget this one before anything else
  bool startedOnce_ = false;  // a provider that starts once per boot was started
  bool restartRequired_ = false;
  bool startFailed_ = false;
  uint32_t failedAt_ = 0;
  bool wifiWas_ = false;     // Wi-Fi at the previous tick
};

}  // namespace remote_access