#include "netbird.h"

#include <esp_heap_caps.h>
#include <soc/soc_caps.h>

// Chips that can't have PSRAM (the ESP32-C3) never run Remote access (#284):
// leave the client out of their firmware, it would only take flash.
#if SOC_SPIRAM_SUPPORTED

#include <netbird_lite.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../log.h"

using remote_access::Link;
using remote_access::wipe;

namespace {

// "100.92.4.7/16" -> the address (host byte order) and 16; 0 when malformed.
uint32_t parseAddress(const char* text, uint8_t& prefixLength) {
  uint32_t address = 0;
  const char* p = text;
  for (int part = 0; part < 4; ++part) {
    char* end = nullptr;
    long value = std::strtol(p, &end, 10);
    if (end == p || value < 0 || value > 255) return 0;
    address = address << 8 | static_cast<uint32_t>(value);
    p = end;
    if (part < 3) {
      if (*p != '.') return 0;
      ++p;
    }
  }
  prefixLength = 32;
  if (*p == '/') {
    long value = std::strtol(p + 1, nullptr, 10);
    prefixLength = value >= 1 && value <= 32 ? static_cast<uint8_t>(value) : 0;
  }
  return address;
}

}  // namespace

bool NetbirdProvider::available() const { return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0; }

bool NetbirdProvider::start(const std::string& key, const std::string& deviceName, const std::string& server) {
  if (ran_) return false;  // the core asks for a restart first
  std::string setupKey = key;
  nbl_config_t config = {};
  config.management_url = server.c_str();
  config.setup_key = setupKey.c_str();
  config.hostname = deviceName.c_str();
  // Copies what it needs: nothing here has to outlive the call.
  esp_err_t error = nbl_start(&config);
  wipe(setupKey);
  if (error == ESP_ERR_INVALID_STATE) ran_ = true;
  if (error != ESP_OK) return false;
  ran_ = true;
  running_ = true;
  return true;
}

void NetbirdProvider::stop() {
  if (!running_) return;
  nbl_stop();  // returns at once; the client's tasks end by themselves
  running_ = false;
}

// The device's WireGuard key and its registration: without them the robot
// joins as a new peer next time, with a setup key.
void NetbirdProvider::forget() { nbl_forget(); }

remote_access::ProviderStatus NetbirdProvider::status() const {
  remote_access::ProviderStatus s;
  if (!running_) return s;
  nbl_status_t st;
  nbl_get_status(&st);
  // What the client is doing, in the robot's log each time it changes: the
  // client itself only writes to the serial console.
  const std::string problem = remote_access::netbirdErrorText(st.last_error);
  static char logged[200] = "";
  char line[200];
  std::snprintf(line, sizeof line, "[netbird] state %d, signal %s, relay %s, peers %d/%d, relay reconnects %u%s%s",
                static_cast<int>(st.state), st.signal_up ? "up" : "down", st.relay_up ? "up" : "down", st.peers_up,
                st.peers, static_cast<unsigned>(st.relay_reconnects), problem.empty() ? "" : ", last error: ",
                problem.c_str());
  if (std::strcmp(line, logged) != 0) {
    std::strcpy(logged, line);
    logLine("%s", line);
  }
  s.address = parseAddress(st.ip, s.prefixLength);
  switch (st.state) {
    case NBL_SYNCED: s.link = st.relay_up ? Link::Connected : Link::Connecting; break;
    case NBL_FATAL:
      // A rejected login (setup key invalid, expired, revoked or used up; peer
      // removed), or the stored device key could not be read.
      s.link = std::strncmp(st.last_error, "Device key", 10) == 0 ? Link::Failed : Link::KeyRejected;
      break;
    case NBL_IDLE:
    case NBL_WAIT_TIME:
    case NBL_CONNECTING:
    case NBL_LOGIN:
    case NBL_RETRY_WAIT: s.link = Link::Connecting; break;
  }
  return s;  // never direct: everything goes through the NetBird relay
}

#else  // no PSRAM on this chip

bool NetbirdProvider::available() const { return false; }
bool NetbirdProvider::start(const std::string&, const std::string&, const std::string&) { return false; }
void NetbirdProvider::stop() {}
void NetbirdProvider::forget() {}
remote_access::ProviderStatus NetbirdProvider::status() const { return {}; }

#endif
