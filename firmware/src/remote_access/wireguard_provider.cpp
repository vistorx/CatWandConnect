#include "wireguard_provider.h"

#include <esp_heap_caps.h>
#include <soc/soc_caps.h>

// Chips that can't have PSRAM (the ESP32-C3) never run Remote access (#284):
// leave the client out of their firmware, it would only take flash.
#if SOC_SPIRAM_SUPPORTED

#include <Arduino.h>
#include <WiFi.h>
#include <esp_random.h>
#include <esp_sntp.h>
#include <lwip/netdb.h>

#include <cstring>
#include <ctime>

#include "../../lib/netbird_lite/extra/wg_tunnel.h"
#include "../log.h"

using remote_access::Link;
using remote_access::wipe;
using Range = remote_access::Network;  // Arduino has a global called Network
namespace wg = remote_access::wireguard;

namespace {

static_assert(wg::kMaxRanges == CWC_WG_MAX_RANGES, "as many ranges as the tunnel takes");

constexpr time_t kTimeKnown = 1700000000;  // before: the clock was never set
constexpr uint32_t kTimeMs = 30000;        // for an NTP server to answer
constexpr uint32_t kReopenMs = 10000;

uint32_t hostOrder(const IPAddress& ip) {
  return uint32_t(ip[0]) << 24 | uint32_t(ip[1]) << 16 | uint32_t(ip[2]) << 8 | ip[3];
}

Range homeNetwork() {
  Range home{hostOrder(WiFi.localIP()), 0};
  for (uint32_t mask = hostOrder(WiFi.subnetMask()); mask & 0x80000000u; mask <<= 1) ++home.prefix;
  home.address &= home.mask();
  return home;
}

// 0 when the name isn't found.
uint32_t lookUp(const std::string& host) {
  addrinfo hints = {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  addrinfo* found = nullptr;
  if (getaddrinfo(host.c_str(), nullptr, &hints, &found) != 0 || found == nullptr) return 0;
  const uint32_t ip = ntohl(reinterpret_cast<sockaddr_in*>(found->ai_addr)->sin_addr.s_addr);
  freeaddrinfo(found);
  return ip;
}

}  // namespace

bool WireguardProvider::available() const { return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0; }

bool WireguardProvider::start(const std::string& key, const std::string&, const std::string&) {
  stop();
  if (wg::parse(key, config_) != wg::ParseError::Ok) return false;
  running_ = true;
  startedAt_ = openAt_ = millis();
  problem_ = "";
  return true;  // tick() opens the tunnel
}

void WireguardProvider::stop() {
  close();
  if (askedTime_) esp_sntp_stop();
  askedTime_ = false;
  running_ = false;
  wipe(config_.privateKey);
  wipe(config_.presharedKey);
  config_ = {};
}

void WireguardProvider::close() {
  if (open_) cwc_wg_close();
  open_ = false;
  routes_ = {};
}

// The server refuses a handshake dated before the last one it saw, so the
// robot needs the time before the first: after a power cut it has none (ADR
// 0013). As NetBird's client does, ask an NTP server, only while WireGuard is
// on and the time isn't known.
bool WireguardProvider::timeKnown() {
  if (time(nullptr) > kTimeKnown) {
    if (askedTime_) esp_sntp_stop();  // once is enough: it would ask again every few hours
    askedTime_ = false;
    return true;
  }
  if (!askedTime_ && !esp_sntp_enabled()) {
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();
    askedTime_ = true;
  }
  if (millis() - startedAt_ > kTimeMs) problem_ = remote_access::kNoTime;
  return false;
}

bool WireguardProvider::open(const std::vector<Range>& home) {
  problem_ = "";  // the time is known by now
  routes_ = wg::routesFor(config_, home);
  if (routes_.overlapsHome) {
    problem_ = remote_access::kOverlapsHome;
    return false;
  }
  cwc_wg_range_t allowed[CWC_WG_MAX_RANGES];
  size_t count = 0;
  for (const Range& n : routes_.allowed) {
    if (count < CWC_WG_MAX_RANGES) allowed[count++] = {n.address & n.mask(), n.prefix};
  }
  uint8_t preshared[32];
  const bool hasPreshared = !config_.presharedKey.empty() && wg::decodeKey(config_.presharedKey, preshared);

  cwc_wg_config_t c = {};
  c.private_key = config_.privateKey.c_str();
  c.public_key = config_.publicKey.c_str();
  c.preshared_key = hasPreshared ? preshared : nullptr;
  c.address = config_.address;
  c.prefix = config_.prefix;
  c.mtu = config_.mtu;
  c.listen_port = config_.listenPort != 0 ? config_.listenPort : 49152 + esp_random() % 16384;
  c.keepalive = config_.keepalive;
  c.allowed = allowed;
  c.allowed_count = count;
  open_ = cwc_wg_open(&c);
  memset(preshared, 0, sizeof(preshared));
  if (!open_) {
    logLine("[wireguard] could not open the tunnel");
    return false;
  }
  wasUp_ = false;
  lookUp_ = false;
  watch_.start(millis());
  return true;
}

void WireguardProvider::tick() {
  if (!running_ || !timeKnown()) return;

  // Another home network (the owner moved the robot, or changed its router):
  // what may go through the tunnel changes with it.
  const Range home = homeNetwork();
  if (home.address == 0) return;
  if (home.address != home_.address || home.prefix != home_.prefix) {
    close();
    home_ = home;
    openAt_ = millis();
  }
  if (!open_) {
    if (static_cast<int32_t>(millis() - openAt_) < 0) return;
    openAt_ = millis() + kReopenMs;
    if (!open({home})) return;
  }

  const bool up = cwc_wg_up();
  bool look = watch_.tick(millis(), up);
  if (up && !wasUp_) logLine("[wireguard] handshake done, lwIP stack left: %u", unsigned(cwc_wg_stack_left()));
  if (!up && wasUp_) logLine("[wireguard] session lost");
  wasUp_ = up;
  if (lookUp_) look = true;
  if (!look) return;
  lookUp_ = false;
  const uint32_t ip = lookUp(config_.endpointHost);
  const bool connected = ip != 0 && cwc_wg_connect(ip, config_.endpointPort);
  if (ip == 0) logLine("[wireguard] server name not found");
  watch_.resolved(millis(), connected);
}

remote_access::ProviderStatus WireguardProvider::status() const {
  remote_access::ProviderStatus s;
  if (!running_) return s;
  s.viaOwnServer = true;
  s.problem = problem_;
  if (!open_) {
    s.link = problem_ == remote_access::kOverlapsHome ? Link::Failed : Link::Connecting;
    return s;
  }
  s.link = watch_.link();
  s.problem = watch_.problem();
  if (s.link == Link::Connected && routes_.leftOut) s.problem = remote_access::kRangesLeftOut;
  s.address = config_.address;
  s.prefixLength = config_.prefix;
  s.networks = routes_.allowed;
  return s;
}

#else  // no PSRAM on this chip

bool WireguardProvider::available() const { return false; }
bool WireguardProvider::start(const std::string&, const std::string&, const std::string&) { return false; }
void WireguardProvider::stop() {}
void WireguardProvider::tick() {}
remote_access::ProviderStatus WireguardProvider::status() const { return {}; }

#endif
