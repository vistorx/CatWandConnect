#pragma once

// The camera's description of its stream (SDP, RFC 4566): only what the
// Camera relay needs to ask for the video track and read it.

#include <cstdint>
#include <string>
#include <vector>

namespace camera {

enum class VideoCodec { None, H264, H265, Jpeg, Other };
const char* codecName(VideoCodec codec);  // for the log

struct SdpVideo {
  VideoCodec codec = VideoCodec::None;
  int payloadType = -1;
  uint32_t clockRate = 90000;
  std::string control;
  int packetizationMode = 0;                // H.264
  std::vector<std::string> parameterSets;   // H.264: NAL units from sprop-parameter-sets
  int width = 0, height = 0;                // JPEG larger than its packets can say
};

struct Sdp {
  std::string control;  // of the whole session
  SdpVideo video;       // H.264 if there is any, else JPEG, else the first video track
};

// False when there is no video track.
bool parseSdp(const std::string& text, Sdp& out);

std::string unbase64(const std::string& text);  // stops at the first character that isn't base64

}  // namespace camera
