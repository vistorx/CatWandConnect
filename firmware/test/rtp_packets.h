#pragma once

// RTP packets made by hand for the camera tests. Synthetic: nothing here was
// captured from a real camera.

#include <camera/h264.h>
#include <camera/rtp.h>

#include <string>
#include <vector>

namespace cwc::test {

inline std::string rtp(uint16_t sequence, uint32_t timestamp, bool marker, const std::string& payload, int type = 96,
                       uint32_t source = 0x11223344) {
  std::string out = "\x80";
  out += static_cast<char>((marker ? 0x80 : 0) | type);
  for (int shift : {8, 0}) out += static_cast<char>(sequence >> shift);
  for (int shift : {24, 16, 8, 0}) out += static_cast<char>(timestamp >> shift);
  for (int shift : {24, 16, 8, 0}) out += static_cast<char>(source >> shift);
  return out + payload;
}

inline const uint8_t* bytes(const std::string& text) { return reinterpret_cast<const uint8_t*>(text.data()); }

inline std::string fromHex(const std::string& hex) {
  std::string out;
  for (size_t i = 0; i + 1 < hex.size(); i += 2) out += static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16));
  return out;
}

// Parameter sets written by x264 for known picture sizes.
inline const std::string kSps1080 = fromHex("6742c028da01e0089f97011000000300100000030320f1832a");
inline const std::string kSps360 = fromHex("6742c01eda0280bfe5c044000003000400000300c83c58ba80");
inline const std::string kPps = fromHex("68ce0fc8");

// Slices: only their type and first_mb_in_slice (0: the first bit is 1) matter.
inline std::string slice(int type, bool first, const std::string& data) {
  std::string out(1, static_cast<char>(0x60 | type));
  out += static_cast<char>(first ? 0x88 : 0x40);
  return out + data;
}

struct Pictures : camera::PictureSink {
  struct One {
    std::string data;
    bool key;
    uint32_t timestamp;
  };
  std::vector<One> all;
  void picture(const uint8_t* data, size_t n, bool key, uint32_t timestamp) override {
    all.push_back({std::string(reinterpret_cast<const char*>(data), n), key, timestamp});
  }
};

// The MP4 form: a 4-byte length, then the unit.
inline std::string prefixed(const std::string& nal) {
  std::string out;
  for (int shift : {24, 16, 8, 0}) out += static_cast<char>(nal.size() >> shift);
  return out + nal;
}

}  // namespace cwc::test
