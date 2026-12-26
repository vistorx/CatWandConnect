#pragma once

// The Camera search as GET /api/camera/search returns it. Pure.

#include <string>
#include <vector>

#include "onvif/client.h"
#include "onvif/discovery.h"

namespace onvif {

struct SearchState {
  enum class Phase { Idle, Searching, Reading, Done, Failed };
  Phase phase = Phase::Idle;
  std::string error;  // with Failed: the API's error code
  std::vector<FoundCamera> cameras;
  std::string readAddress;  // the camera last read, "" for none
  std::vector<Stream> streams;

  bool busy() const { return phase == Phase::Searching || phase == Phase::Reading; }
};

std::string stateJson(const SearchState& state);

}  // namespace onvif
