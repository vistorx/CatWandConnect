#include "tailscale.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <microlink.h>

#include "../../lib/microlink/extra/control_server.h"

extern "C" {
// lib/microlink/extra/key_expiry.c
int64_t cwc_microlink_key_expiry(const microlink_t* ml);
bool cwc_microlink_key_expired(const microlink_t* ml);
}

using remote_access::Link;

namespace {

void wipe(std::string& text) {
  text.assign(text.size(), '\0');
  text.clear();
}

bool readServerKey(const char* answer, size_t length, uint8_t key[32]) {
  return remote_access::parseServerKey(std::string(answer, length), key);
}

}  // namespace

// Long enough for the name lookup and two tries.
constexpr uint32_t kServerAnswerMs = 30000;

bool TailscaleProvider::available() const { return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0; }

bool TailscaleProvider::start(const std::string& key, const std::string& deviceName, const std::string& server) {
  if (ml_ != nullptr) stop();
  // Only an address this client can really use: microlink takes an empty host
  // for Tailscale's server.
  if (remote_access::checkServer(id(), server) != remote_access::Result::Ok) return false;
  host_ = server.empty() ? "" : remote_access::serverHost(server);
  if (!server.empty() && host_.empty()) return false;
  cwc_microlink_control_server(server.empty() ? 0 : remote_access::serverPort(server), readServerKey);
  startedAt_ = millis();
  key_ = key;
  deviceName_ = deviceName;

  microlink_config_t config = {};
  config.auth_key = key_.c_str();
  config.device_name = deviceName_.c_str();
  config.enable_derp = true;
  config.enable_stun = true;
  config.enable_disco = true;
  config.max_peers = 32;  // CONFIG_ML_MAX_PEERS, lib/microlink/config/microlink_kconfig.h
  if (!host_.empty()) {
    config.ctrl_host = host_.c_str();
    config.streaming_map_fetch = true;  // Headscale doesn't answer the one-shot request
  }
  config.advertise_routes = "";  // no route: the camera goes through the robot (camera relay, ADR 0016)

  ml_ = microlink_init(&config);
  if (ml_ == nullptr) {
    wipe(key_);
    return false;
  }
  if (microlink_start(ml_) != ESP_OK) {
    microlink_destroy(ml_);
    ml_ = nullptr;
    wipe(key_);
    return false;
  }
  return true;
}

void TailscaleProvider::stop() {
  if (ml_ == nullptr) return;
  microlink_destroy(ml_);  // stops first; waits up to CONFIG_ML_STOP_TIMEOUT_MS
  ml_ = nullptr;
  wipe(key_);
}

// The device's own keys (machine, node, disco) and its cached peers: without
// them the robot joins as a new device next time.
void TailscaleProvider::forget() { microlink_factory_reset(); }

void TailscaleProvider::networkChanged() {
  if (ml_ != nullptr) microlink_rebind(ml_);
}

remote_access::ProviderStatus TailscaleProvider::status() const {
  remote_access::ProviderStatus s;
  if (ml_ == nullptr) return s;
  s.address = microlink_get_vpn_ip(ml_);
  s.keyExpiry = cwc_microlink_key_expiry(ml_);
  switch (microlink_get_state(ml_)) {
    case ML_STATE_CONNECTED: s.link = Link::Connected; break;
    case ML_STATE_AUTH_FAILED:
    case ML_STATE_NEEDS_LOGIN: s.link = Link::KeyRejected; break;
    case ML_STATE_ERROR: s.link = Link::Failed; break;
    case ML_STATE_IDLE:
    case ML_STATE_WIFI_WAIT:
    case ML_STATE_CONNECTING:
    case ML_STATE_REGISTERING:
    case ML_STATE_RECONNECTING: s.link = Link::Connecting; break;
  }
  if (cwc_microlink_key_expired(ml_)) s.link = Link::KeyRejected;
  if (!host_.empty() && !cwc_microlink_server_answered() && millis() - startedAt_ > kServerAnswerMs) {
    s.problem = remote_access::kServerUnreachable;
  }
  // Direct when at least one device reaches the robot without the relay.
  int peers = microlink_get_peer_count(ml_);
  for (int i = 0; i < peers && !s.direct; ++i) {
    microlink_peer_info_t peer;
    if (microlink_get_peer_info(ml_, i, &peer) == ESP_OK && peer.direct_path) s.direct = true;
  }
  return s;
}