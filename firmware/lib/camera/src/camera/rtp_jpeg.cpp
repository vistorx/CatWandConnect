#include "camera/rtp_jpeg.h"

#include <algorithm>
#include <cstring>

namespace camera {

namespace {

// RFC 2435, appendix A: the tables of quality 50, in zigzag order.
const uint8_t kLuma[64] = {16, 11, 12, 14,  12,  10, 16, 14, 13, 14,  18,  17, 16,  19,  24,  40,
                           26, 24, 22, 22,  24,  49, 35, 37, 29, 40,  58,  51, 61,  60,  57,  51,
                           56, 55, 64, 72,  92,  78, 64, 68, 87, 69,  55,  56, 80,  109, 81,  87,
                           95, 98, 103, 104, 103, 62, 77, 113, 121, 112, 100, 120, 92, 101, 103, 99};
const uint8_t kChroma[64] = {17, 18, 18, 24, 21, 24, 47, 26, 26, 47, 99, 66, 56, 66, 99, 99,
                             99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
                             99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
                             99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};

// The standard Huffman tables (ITU T.81, annex K.3), as DHT segments: class
// and id, 16 counts, then the symbols.
const uint8_t kDcLuma[] = {0x00, 0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
const uint8_t kDcChroma[] = {0x01, 0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
const uint8_t kAcLuma[] = {
    0x10, 0,    2,    1,    3,    3,    2,    4,    3,    5,    5,    4,    4,    0,    0,    1,    0x7d,
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71,
    0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72,
    0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37,
    0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
    0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83,
    0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3,
    0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3,
    0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2,
    0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
const uint8_t kAcChroma[] = {
    0x11, 0,    2,    1,    2,    4,    4,    3,    4,    7,    5,    4,    4,    0,    1,    2,    0x77,
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22,
    0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1,
    0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36,
    0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
    0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a,
    0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a,
    0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba,
    0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda,
    0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
static_assert(sizeof kDcLuma == 29 && sizeof kDcChroma == 29 && sizeof kAcLuma == 179 && sizeof kAcChroma == 179,
              "the Huffman tables are complete");

void put16(std::string& out, int value) {
  out += static_cast<char>(value >> 8);
  out += static_cast<char>(value);
}

void segment(std::string& out, uint8_t marker, const std::string& body) {
  out += '\xff';
  out += static_cast<char>(marker);
  put16(out, static_cast<int>(body.size()) + 2);
  out += body;
}

template <size_t N>
void huffman(std::string& out, const uint8_t (&table)[N]) {
  segment(out, 0xc4, std::string(reinterpret_cast<const char*>(table), N));
}

}  // namespace

const char* const kMultipartType = "multipart/x-mixed-replace; boundary=picture";

std::string multipartHead(size_t pictureSize) {
  return "\r\n--picture\r\nContent-Type: image/jpeg\r\nContent-Length: " + std::to_string(pictureSize) + "\r\n\r\n";
}

// The first packet of a picture, after its main header: finds the tables and
// writes the JPEG header. `used`: how much of `data` they took.
bool JpegDepacketizer::begin(const uint8_t* data, size_t n, int type, int q, int width, int height, int restart,
                             size_t& used) {
  used = 0;
  std::string tables;
  int precision = 0;
  if (q >= 128) {
    if (n < 4) return false;
    precision = data[1] & 3;
    size_t length = data[2] << 8 | data[3];
    if (length > n - 4) return false;
    used = 4 + length;
    if (length > 0) {
      tables.assign(reinterpret_cast<const char*>(data + 4), length);
      if (tables.size() == static_cast<size_t>(precision & 1 ? 128 : 64)) {  // one for both
        tables += tables;
        precision = precision & 1 ? 3 : 0;
      }
      if (tables.size() != static_cast<size_t>((precision & 1 ? 128 : 64) + (precision & 2 ? 128 : 64))) return false;
      tables_ = tables;
      tablesQ_ = q;
      tablesPrecision_ = precision;
    } else {
      if (tablesQ_ != q) return false;  // not seen yet
      tables = tables_;
      precision = tablesPrecision_;
    }
  } else {
    const int quality = std::clamp(q, 1, 99);
    const int factor = quality < 50 ? 5000 / quality : 200 - 2 * quality;
    for (const uint8_t* table : {kLuma, kChroma}) {
      for (int i = 0; i < 64; ++i) tables += static_cast<char>(std::clamp((table[i] * factor + 50) / 100, 1, 255));
    }
  }
  std::string head = "\xff\xd8";
  const size_t lumaSize = precision & 1 ? 128 : 64;
  segment(head, 0xdb, std::string(1, static_cast<char>((precision & 1) << 4)) + tables.substr(0, lumaSize));
  segment(head, 0xdb, std::string(1, static_cast<char>((precision & 2) << 3 | 1)) + tables.substr(lumaSize));
  std::string frame(1, '\x08');
  put16(frame, height);
  put16(frame, width);
  const char components[] = {3, 1, static_cast<char>((type & 1) ? 0x22 : 0x21), 0, 2, 0x11, 1, 3, 0x11, 1};
  segment(head, 0xc0, frame + std::string(components, sizeof components));
  huffman(head, kDcLuma);
  huffman(head, kAcLuma);
  huffman(head, kDcChroma);
  huffman(head, kAcChroma);
  if (restart > 0) {
    std::string interval;
    put16(interval, restart);
    segment(head, 0xdd, interval);
  }
  const char scan[] = {3, 1, 0, 2, 0x11, 3, 0x11, 0, 63, 0};
  segment(head, 0xda, std::string(scan, sizeof scan));
  if (head.size() > size_) return false;
  std::memcpy(buffer_, head.data(), head.size());
  used_ = head.size();
  scanned_ = 0;
  lastWidth_ = width;
  lastHeight_ = height;
  return true;
}

void JpegDepacketizer::push(const RtpPacket& packet) {
  if (started_ && packet.sequence != static_cast<uint16_t>(last_ + 1)) open_ = false;
  started_ = true;
  last_ = packet.sequence;
  if (open_ && packet.timestamp != timestamp_) open_ = false;  // its end never came
  const uint8_t* p = packet.payload;
  size_t n = packet.size;
  if (n < 8) {
    open_ = false;
    return;
  }
  const size_t offset = static_cast<size_t>(p[1]) << 16 | p[2] << 8 | p[3];
  const int type = p[4], q = p[5];
  int width = p[6] * 8, height = p[7] * 8;
  if (width == 0 || height == 0) {
    width = width_;
    height = height_;
  }
  p += 8;
  n -= 8;
  if ((type & 63) > 1 || type > 127 || width == 0 || height == 0 || q == 0 || (q >= 100 && q < 128)) {
    ++unsupported_;
    open_ = false;
    return;
  }
  int restart = 0;
  if (type >= 64) {
    if (n < 4) {
      open_ = false;
      return;
    }
    restart = p[0] << 8 | p[1];
    p += 4;
    n -= 4;
  }
  if (offset == 0) {
    size_t used = 0;
    open_ = begin(p, n, type, q, width, height, restart, used);
    timestamp_ = packet.timestamp;
    if (!open_) return;
    p += used;
    n -= used;
  }
  if (!open_ || offset != scanned_) {
    open_ = false;
    return;
  }
  if (n + 2 > size_ - used_) {
    ++tooLarge_;
    open_ = false;
    return;
  }
  std::memcpy(buffer_ + used_, p, n);
  used_ += n;
  scanned_ += n;
  if (!packet.marker) return;
  open_ = false;
  if (scanned_ < 2) return;
  if (buffer_[used_ - 2] != 0xff || buffer_[used_ - 1] != 0xd9) {
    buffer_[used_++] = 0xff;
    buffer_[used_++] = 0xd9;
  }
  sink_.picture(buffer_, used_, true, packet.timestamp);
}

}  // namespace camera
