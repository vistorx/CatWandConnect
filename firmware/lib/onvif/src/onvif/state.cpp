#include "onvif/state.h"

#include <ArduinoJson.h>

namespace onvif {

namespace {

const char* phaseName(SearchState::Phase phase) {
  switch (phase) {
    case SearchState::Phase::Searching: return "searching";
    case SearchState::Phase::Reading: return "reading";
    case SearchState::Phase::Done: return "done";
    case SearchState::Phase::Failed: return "error";
    case SearchState::Phase::Idle: break;
  }
  return "idle";
}

}  // namespace

std::string stateJson(const SearchState& state) {
  JsonDocument doc;
  doc["state"] = phaseName(state.phase);
  if (state.phase == SearchState::Phase::Failed) doc["error"] = state.error;
  else doc["error"] = nullptr;
  JsonArray cameras = doc["cameras"].to<JsonArray>();
  for (const FoundCamera& camera : state.cameras) {
    JsonObject o = cameras.add<JsonObject>();
    o["address"] = camera.address();
    o["name"] = camera.name;
    o["hardware"] = camera.hardware;
  }
  if (state.readAddress.empty()) {
    doc["camera"] = nullptr;
  } else {
    doc["camera"]["address"] = state.readAddress;
    JsonArray streams = doc["camera"]["streams"].to<JsonArray>();
    for (const Stream& stream : state.streams) {
      JsonObject o = streams.add<JsonObject>();
      o["name"] = stream.name;
      o["codec"] = codecName(stream.codec);
      o["width"] = stream.width;
      o["height"] = stream.height;
      o["fps"] = stream.fps;
      o["address"] = stream.address;
      o["snapshot"] = stream.snapshot;
      o["snapshotLogin"] = stream.snapshotLogin;
      o["loginInside"] = stream.loginInside;
      o["playable"] = stream.playable();
      o["recommended"] = stream.recommended;
    }
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

}  // namespace onvif
