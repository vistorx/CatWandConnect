#pragma once

// H.264 pictures wrapped as fragmented MP4 for the browser's Media Source
// Extensions, without decoding or re-encoding: a header once, then one
// moof + mdat per picture.

#include <cstddef>
#include <cstdint>
#include <string>

#include "camera/h264.h"

namespace camera {

// Turns RTP timestamps (which wrap, jitter and jump) into one continuous MP4
// timeline: browsers drop everything up to the next key picture when a
// picture doesn't start where the last one ended.
class Timeline {
 public:
  explicit Timeline(uint32_t clockRate) : clock_(clockRate), interval_(clockRate / 25) {}

  struct Slot {
    uint64_t decode = 0;
    uint32_t duration = 0;
    int32_t offset = 0;  // shown at decode + offset; not 0 only with B pictures or after a pause
  };
  Slot next(uint32_t timestamp);

 private:
  int64_t clock_;
  int64_t interval_;   // between two pictures
  int64_t decode_ = 0;  // of the next picture
  int64_t shown_ = 0;   // the last picture's timestamp on this timeline
  int64_t latest_ = 0;  // the largest one so far
  uint32_t last_ = 0;
  bool started_ = false, measured_ = false, reordered_ = false;
};

class Fmp4Muxer {
 public:
  static constexpr size_t kFragmentBytes = 112;  // what fragment() returns, always

  explicit Fmp4Muxer(uint32_t clockRate) : clockRate_(clockRate), timeline_(clockRate) {}

  // ftyp + moov, before the first picture and when the parameter sets change.
  std::string header(const ParameterSets& sets) const;

  // moof and the start of mdat; the picture's `size` bytes follow as they are.
  std::string fragment(size_t size, bool key, uint32_t timestamp);

 private:
  uint32_t clockRate_;
  Timeline timeline_;
  uint32_t sequence_ = 0;
};

}  // namespace camera
