#pragma once

// The Tailscale client (microlink, lib/microlink) as a Remote access
// provider, with Tailscale's coordination server or the owner's own Headscale
// server. Every call comes from the remote access task (remote_access.cpp):
// microlink is not called from anywhere else.

#include <remote_access/remote_access.h>

#include <string>

struct microlink_s;

class TailscaleProvider : public remote_access::Provider {
 public:
  const char* id() const override { return remote_access::kTailscale; }
  // Only with PSRAM: on a board without it, the client and the robot don't
  // fit in RAM together (#284), so Remote access stays off there.
  bool available() const override;
  bool routes() const override { return true; }
  bool start(const std::string& key, const std::string& deviceName, const std::string& server) override;
  void stop() override;
  void forget() override;
  void networkChanged() override;
  remote_access::ProviderStatus status() const override;

 private:
  microlink_s* ml_ = nullptr;
  // microlink keeps pointers to these until it is destroyed.
  std::string key_;
  std::string deviceName_;
  std::string host_;  // the owner's own server, empty for Tailscale's
  uint32_t startedAt_ = 0;
};