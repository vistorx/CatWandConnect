#pragma once

// The Camera search's sockets: the discovery probes and the HTTP exchanges
// with a camera, on the Wi-Fi interface only (never through a Remote access
// tunnel) and only with other devices of the home network. Plain BSD
// sockets, which lwIP and a computer share, with every wait bounded.
// Blocking: runs on the search's own task.

#include <onvif/address.h>
#include <onvif/client.h>
#include <onvif/discovery.h>

#include <functional>
#include <string>
#include <vector>

class OnvifSockets : public onvif::Transport {
 public:
  struct Config {
    onvif::HomeNetwork home;
    std::string interface;  // the Wi-Fi's name for SO_BINDTODEVICE; "" leaves the choice to the system
    std::function<uint32_t()> nowMs;
    std::function<uint32_t()> random;
    uint32_t budgetMs;  // from now, for everything done with this object
    char* buffer;       // for one answer at a time
    size_t capacity;
  };

  explicit OnvifSockets(const Config& config) : config_(config), startMs_(config.nowMs()) {}

  bool outOfTime() const { return leftMs() == 0; }
  void connectTimeout(uint32_t ms) { connectMs_ = ms; }

  // Sends the probes to `to` (the discovery group, or one camera) and adds
  // the cameras that answer within `durationMs`; for one camera, stops at
  // its first answer.
  onvif::SearchCount discover(uint32_t to, uint32_t durationMs, std::vector<onvif::FoundCamera>& found);

  onvif::Failure exchange(const camera::Target& target, const std::string& request, bool headOnly,
                          onvif::HttpResponse& response) override;

 private:
  uint32_t leftMs() const;
  int open(int type) const;
  void probe(int fd, uint32_t to, onvif::SearchCount& count);

  Config config_;
  uint32_t startMs_;
  uint32_t connectMs_ = 1500;
};
