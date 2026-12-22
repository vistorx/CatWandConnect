#pragma once

#include <remote_access/wireguard.h>

#include <vector>

// The owner's own WireGuard server as a Remote access provider: one tunnel to
// it, on the WireGuard code NetBird's client brings along (lib/netbird_lite/
// extra). remote_access::wireguard decides what goes through the tunnel and
// follows the connection. Every call comes from the Remote access task.
class WireguardProvider : public remote_access::Provider {
 public:
  const char* id() const override { return remote_access::kWireguard; }
  // Like the others, only on boards with PSRAM (#284).
  bool available() const override;
  bool routes() const override { return false; }
  // `key` is the client configuration.
  bool start(const std::string& key, const std::string& deviceName, const std::string& server) override;
  void stop() override;
  void forget() override {}  // keeps nothing: the configuration is the core's
  void networkChanged() override { lookUp_ = true; }
  void tick() override;
  remote_access::ProviderStatus status() const override;

 private:
  bool timeKnown();
  bool open(const std::vector<remote_access::Network>& home);
  void close();

  remote_access::wireguard::Config config_;
  remote_access::wireguard::Routes routes_;
  remote_access::wireguard::LinkWatch watch_;
  remote_access::Network home_;  // the home network the tunnel was opened on
  bool running_ = false;
  bool open_ = false;
  bool lookUp_ = false;  // the network came back: the server may have moved
  bool wasUp_ = false;
  bool askedTime_ = false;
  uint32_t startedAt_ = 0;
  uint32_t openAt_ = 0;  // the next try after a failed one
  const char* problem_ = "";
};
