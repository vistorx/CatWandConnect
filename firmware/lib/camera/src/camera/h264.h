#pragma once

// H.264 over RTP (RFC 6184) put back into whole pictures, not decoded: the
// slices come out as they came, in the length-prefixed form MP4 wants.
// Every length comes from the network and is checked.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "camera/rtp.h"

namespace camera {

// What the sequence parameter set (SPS) says about the picture.
struct SpsInfo {
  uint8_t profile = 0, constraints = 0, level = 0;
  int chromaFormat = 1, bitDepthLuma = 8, bitDepthChroma = 8;
  int width = 0, height = 0;  // as shown: cropping applied
};
bool parseSps(const std::string& nal, SpsInfo& out);

// "avc1.640028", as browsers want it.
std::string codecString(const SpsInfo& sps);

// The latest parameter sets, from the description or in band.
class ParameterSets {
 public:
  // Keeps an SPS (type 7) or PPS (type 8); false for anything else or a broken one.
  bool add(const std::string& nal);
  bool ready() const { return !sps_.empty() && !pps_.empty(); }
  const std::string& sps() const { return sps_; }
  const SpsInfo& info() const { return info_; }
  const std::vector<std::string>& pps() const { return pps_; }
  uint32_t version() const { return version_; }  // changes when a set really changes

 private:
  std::string sps_;
  SpsInfo info_;
  std::vector<std::string> pps_;
  uint32_t version_ = 0;
};

// Takes the whole pictures.
class PictureSink {
 public:
  virtual ~PictureSink() = default;
  // `key`: shown without the ones before it. `data` is only valid during the call.
  virtual void picture(const uint8_t* data, size_t n, bool key, uint32_t timestamp) = 0;
};

// Gives whole pictures only, starting at an IDR picture; after a loss,
// nothing until the next IDR. A picture ends at the marker bit or, for
// cameras that set it wrong, when the timestamp changes.
class H264Depacketizer {
 public:
  // `buffer` holds one picture: a larger one is left out.
  H264Depacketizer(uint8_t* buffer, size_t size, ParameterSets& sets, PictureSink& sink)
      : buffer_(buffer), size_(size), sets_(sets), sink_(sink) {}

  void push(const RtpPacket& packet);  // in order
  void needKey() { needKey_ = true; }

  uint32_t tooLarge() const { return tooLarge_; }  // pictures left out for their size
  bool sawKey() const { return sawKey_; }          // an IDR picture came, usable or not

 private:
  void nal(const uint8_t* data, size_t n);  // a whole one
  bool beginSlice(uint8_t header, const uint8_t* rest, size_t n);
  void append(const uint8_t* data, size_t n);
  void other(const uint8_t* data, size_t n);
  void closeFragments();
  void finish();
  void reset();

  uint8_t* buffer_;
  size_t size_;
  ParameterSets& sets_;
  PictureSink& sink_;

  size_t used_ = 0;
  uint32_t timestamp_ = 0;
  bool open_ = false;     // a packet of the current timestamp came
  bool damaged_ = false;  // of the current picture
  bool overflow_ = false;
  bool slices_ = false, key_ = false;
  bool finished_ = false;       // the current timestamp's picture was given already
  bool ignoreMarker_ = false;

  bool inFragments_ = false;
  bool fragmentIsSlice_ = false;
  size_t fragmentStart_ = 0;  // of a slice's length field in the buffer
  size_t otherSize_ = 0;      // of another unit, kept past the slices meanwhile

  bool started_ = false;
  uint16_t last_ = 0;
  bool needKey_ = true;
  bool sawKey_ = false;
  uint32_t tooLarge_ = 0;
};

}  // namespace camera
