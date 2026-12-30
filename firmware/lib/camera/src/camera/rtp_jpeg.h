#pragma once

// JPEG over RTP (RFC 2435) put back into whole JPEG pictures: the packets
// leave out the headers (sizes, quantisation and Huffman tables), which are
// written again here. The picture itself is passed on as it came.

#include <cstddef>
#include <cstdint>
#include <string>

#include "camera/h264.h"
#include "camera/rtp.h"

namespace camera {

class JpegDepacketizer {
 public:
  // `buffer` holds one picture. `width` and `height`: from the description,
  // for pictures too large for the packets to say (0: not given).
  JpegDepacketizer(uint8_t* buffer, size_t size, int width, int height, PictureSink& sink)
      : buffer_(buffer), size_(size), width_(width), height_(height), sink_(sink) {}

  void push(const RtpPacket& packet);  // in order

  uint32_t tooLarge() const { return tooLarge_; }
  uint32_t unsupported() const { return unsupported_; }  // packets of a kind this doesn't know
  int width() const { return lastWidth_; }
  int height() const { return lastHeight_; }

 private:
  bool begin(const uint8_t* data, size_t n, int type, int q, int width, int height, int restart, size_t& used);

  uint8_t* buffer_;
  size_t size_;
  int width_, height_;
  PictureSink& sink_;

  size_t used_ = 0;      // of the buffer
  size_t scanned_ = 0;   // bytes of the picture itself
  uint32_t timestamp_ = 0;
  bool open_ = false;    // whole so far
  bool started_ = false;
  uint16_t last_ = 0;
  std::string tables_;   // the last in-band quantisation tables, kept for their Q
  int tablesQ_ = -1;
  int tablesPrecision_ = 0;
  int lastWidth_ = 0, lastHeight_ = 0;
  uint32_t tooLarge_ = 0, unsupported_ = 0;
};

// The multipart answer browsers show as a moving image.
extern const char* const kMultipartType;
std::string multipartHead(size_t pictureSize);

}  // namespace camera
