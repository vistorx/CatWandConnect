#pragma once

// The NetBird client (netbird_lite, lib/netbird_lite) as a Remote access
// provider. Every call comes from the remote access task (service.cpp):
// netbird_lite is not called from anywhere else.
//
// netbird_lite starts once per boot: after nbl_stop() its network interface
// stays and nbl_start() refuses to run again, so the core asks for a restart
// before any later start (startsOncePerBoot()). All traffic goes through the
// owner's NetBird relay (no direct path), and it offers no routes.

#include <remote_access/remote_access.h>

#include <string>

class NetbirdProvider : public remote_access::Provider {
 public:
  const char* id() const override { return remote_access::kNetbird; }
  // Only with PSRAM, like Tailscale: Remote access as a whole needs a board
  // with PSRAM (#284).
  bool available() const override;
  bool routes() const override { return false; }
  bool startsOncePerBoot() const override { return true; }
  bool start(const std::string& key, const std::string& deviceName, const std::string& server) override;
  void stop() override;
  void forget() override;
  void networkChanged() override {}  // the client reconnects by itself
  remote_access::ProviderStatus status() const override;

 private:
  bool running_ = false;
  bool ran_ = false;  // nbl_start() succeeded once in this boot
};
