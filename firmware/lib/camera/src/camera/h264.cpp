#include "camera/h264.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace camera {

namespace {

constexpr size_t kMaxParameterBytes = 1024;
constexpr size_t kMaxPps = 8;
// Room between the slices and another unit's fragments, so that a slice
// inside that unit can be moved down in place.
constexpr size_t kOtherGap = 8;

// Reads bits of a NAL unit, without its emulation prevention bytes.
class Bits {
 public:
  explicit Bits(const std::string& nal) {
    int zeros = 0;
    for (size_t i = 1; i < nal.size(); ++i) {
      uint8_t byte = static_cast<uint8_t>(nal[i]);
      if (zeros >= 2 && byte == 3) {
        zeros = 0;
        continue;
      }
      zeros = byte == 0 ? zeros + 1 : 0;
      data_ += nal[i];
    }
  }
  bool ok() const { return ok_; }
  uint32_t bit() {
    if (at_ >= data_.size() * 8) {
      ok_ = false;
      return 0;
    }
    uint32_t value = static_cast<uint8_t>(data_[at_ / 8]) >> (7 - at_ % 8) & 1;
    ++at_;
    return value;
  }
  uint32_t bits(int n) {
    uint32_t value = 0;
    while (n-- > 0) value = value << 1 | bit();
    return value;
  }
  uint32_t ue() {
    int zeros = 0;
    while (ok_ && bit() == 0) {
      if (++zeros > 31) ok_ = false;
    }
    return ok_ ? (1u << zeros) - 1 + bits(zeros) : 0;
  }
  int32_t se() {
    uint32_t value = ue();
    return value & 1 ? static_cast<int32_t>(value / 2 + 1) : -static_cast<int32_t>(value / 2);
  }

 private:
  std::string data_;
  size_t at_ = 0;
  bool ok_ = true;
};

void skipScalingList(Bits& bits, int size) {
  int last = 8, next = 8;
  for (int i = 0; i < size && bits.ok(); ++i) {
    if (next != 0) next = (last + bits.se() + 256) & 255;
    if (next != 0) last = next;
  }
}

bool isSlice(int type) { return type >= 1 && type <= 5; }

}  // namespace

bool parseSps(const std::string& nal, SpsInfo& out) {
  if (nal.size() < 5 || (nal[0] & 31) != 7) return false;
  Bits b(nal);
  SpsInfo s;
  s.profile = static_cast<uint8_t>(b.bits(8));
  s.constraints = static_cast<uint8_t>(b.bits(8));
  s.level = static_cast<uint8_t>(b.bits(8));
  b.ue();  // its id
  bool separatePlanes = false;
  switch (s.profile) {
    case 100: case 110: case 122: case 244: case 44: case 83: case 86: case 118: case 128: case 138: case 139:
    case 134: case 135: {
      uint32_t chroma = b.ue();
      if (chroma > 3) return false;
      s.chromaFormat = static_cast<int>(chroma);
      if (chroma == 3) separatePlanes = b.bit();
      uint32_t luma = b.ue(), chromaDepth = b.ue();
      if (luma > 6 || chromaDepth > 6) return false;
      s.bitDepthLuma = 8 + static_cast<int>(luma);
      s.bitDepthChroma = 8 + static_cast<int>(chromaDepth);
      b.bit();
      if (b.bit()) {
        for (int i = 0; i < (chroma == 3 ? 12 : 8); ++i) {
          if (b.bit()) skipScalingList(b, i < 6 ? 16 : 64);
        }
      }
      break;
    }
    default: break;
  }
  b.ue();  // log2_max_frame_num
  uint32_t order = b.ue();
  if (order == 0) {
    b.ue();
  } else if (order == 1) {
    b.bit();
    b.se();
    b.se();
    uint32_t count = b.ue();
    if (count > 255) return false;
    for (uint32_t i = 0; i < count; ++i) b.se();
  }
  b.ue();   // reference frames
  b.bit();  // gaps allowed
  uint32_t mbWidth = b.ue(), mapHeight = b.ue();
  if (mbWidth > 1023 || mapHeight > 1023) return false;
  uint32_t frameOnly = b.bit();
  if (!frameOnly) b.bit();
  b.bit();
  uint32_t left = 0, right = 0, top = 0, bottom = 0;
  if (b.bit()) {
    left = b.ue();
    right = b.ue();
    top = b.ue();
    bottom = b.ue();
  }
  if (!b.ok() || left > 16384 || right > 16384 || top > 16384 || bottom > 16384) return false;
  const int planes = separatePlanes ? 0 : s.chromaFormat;
  const uint32_t unitX = planes == 1 || planes == 2 ? 2 : 1;
  const uint32_t unitY = (planes == 1 ? 2 : 1) * (2 - frameOnly);
  s.width = static_cast<int>((mbWidth + 1) * 16) - static_cast<int>(unitX * (left + right));
  s.height = static_cast<int>((2 - frameOnly) * (mapHeight + 1) * 16) - static_cast<int>(unitY * (top + bottom));
  if (s.width <= 0 || s.height <= 0) return false;
  out = s;
  return true;
}

std::string codecString(const SpsInfo& sps) {
  char text[16];
  snprintf(text, sizeof text, "avc1.%02x%02x%02x", sps.profile, sps.constraints, sps.level);
  return text;
}

bool ParameterSets::add(const std::string& nal) {
  if (nal.size() < 2 || nal.size() > kMaxParameterBytes) return false;
  if ((nal[0] & 31) == 7) {
    if (nal == sps_) return true;
    SpsInfo info;
    if (!parseSps(nal, info)) return false;
    sps_ = nal;
    info_ = info;
    ++version_;
    return true;
  }
  if ((nal[0] & 31) != 8) return false;
  uint32_t id = Bits(nal).ue();
  for (std::string& known : pps_) {
    if (Bits(known).ue() != id) continue;
    if (known != nal) {
      known = nal;
      ++version_;
    }
    return true;
  }
  if (pps_.size() >= kMaxPps) return false;
  pps_.push_back(nal);
  ++version_;
  return true;
}

void H264Depacketizer::reset() {
  used_ = 0;
  damaged_ = overflow_ = slices_ = key_ = false;
  inFragments_ = false;
  otherSize_ = 0;
}

void H264Depacketizer::append(const uint8_t* data, size_t n) {
  if (overflow_ || n > size_ - used_) {
    overflow_ = true;
    return;
  }
  std::memmove(buffer_ + used_, data, n);  // `data` may be further on in the buffer
  used_ += n;
}

// The length field of a slice, still empty, and its header byte. False when
// the slice can't be the next one of a whole picture.
bool H264Depacketizer::beginSlice(uint8_t header, const uint8_t* rest, size_t n) {
  // first_mb_in_slice is 0, a single 1 bit, in a picture's first slice.
  const bool first = n > 0 && (rest[0] & 0x80);
  if (finished_) {
    // The marker came in the middle of the picture: don't believe it again.
    finished_ = false;
    ignoreMarker_ = true;
    damaged_ = true;
    needKey_ = true;
  }
  if (!slices_ && !first) damaged_ = true;  // its beginning is missing
  slices_ = true;
  if ((header & 31) == 5) key_ = sawKey_ = true;
  fragmentStart_ = used_;
  static const uint8_t kLength[4] = {};
  append(kLength, 4);
  append(&header, 1);
  return !overflow_;
}

void H264Depacketizer::closeFragments() {
  inFragments_ = false;
  if (!fragmentIsSlice_) {
    size_t n = otherSize_;
    otherSize_ = 0;
    nal(buffer_ + used_ + kOtherGap, n);
    return;
  }
  if (overflow_) return;
  size_t n = used_ - fragmentStart_ - 4;
  for (int i = 0; i < 4; ++i) buffer_[fragmentStart_ + i] = static_cast<uint8_t>(n >> (24 - 8 * i));
}

// Adds to the fragments of a unit that isn't a slice.
void H264Depacketizer::other(const uint8_t* data, size_t n) {
  const size_t start = used_ + kOtherGap + otherSize_;
  if (start > size_ || n > size_ - start) {
    overflow_ = slices_ = true;
    return;
  }
  std::memcpy(buffer_ + start, data, n);
  otherSize_ += n;
}

void H264Depacketizer::nal(const uint8_t* data, size_t n) {
  while (true) {
    // Some cameras leave start codes in, or even several units in one.
    while (n > 0 && data[0] == 0) ++data, --n;
    if (n > 0 && data[0] == 1) ++data, --n;
    if (n < 2) return;
    const int type = data[0] & 31;
    if (isSlice(type)) {
      if (!beginSlice(data[0], data + 1, n - 1)) return;
      append(data + 1, n - 1);
      fragmentIsSlice_ = true;
      closeFragments();
      return;
    }
    size_t end = 0;
    while (end < n && !(end + 2 < n && data[end] == 0 && data[end + 1] == 0 && data[end + 2] == 1)) ++end;
    if (type == 7 || type == 8) {
      size_t size = end;
      while (size > 1 && data[size - 1] == 0) --size;
      if (size <= kMaxParameterBytes) sets_.add(std::string(reinterpret_cast<const char*>(data), size));
    }
    // Anything else (delimiters, SEI, filler) isn't needed to show the picture.
    data += end;
    n -= end;
  }
}

void H264Depacketizer::finish() {
  if (inFragments_) damaged_ = true;
  if (slices_ && overflow_) {
    ++tooLarge_;
    needKey_ = true;
  } else if (slices_ && damaged_) {
    needKey_ = true;
  } else if (slices_ && (key_ || !needKey_)) {
    if (sets_.ready()) {
      needKey_ = false;
      sink_.picture(buffer_, used_, key_, timestamp_);
    } else {
      needKey_ = true;
    }
  }
  reset();
}

void H264Depacketizer::push(const RtpPacket& packet) {
  const bool gap = started_ && packet.sequence != static_cast<uint16_t>(last_ + 1);
  started_ = true;
  last_ = packet.sequence;
  if (gap) {
    needKey_ = true;
    if (open_ && !finished_) damaged_ = true;  // its end, or something in it
  }
  if (!open_ || packet.timestamp != timestamp_) {
    if (open_ && !finished_) finish();
    reset();
    open_ = true;
    finished_ = false;
    timestamp_ = packet.timestamp;
  } else if (gap && finished_) {
    finished_ = false;
    damaged_ = true;
  }
  const uint8_t* p = packet.payload;
  const size_t n = packet.size;
  if (n >= 1) {
    const int type = p[0] & 31;
    if (type != 28 && inFragments_) {
      damaged_ = true;
      inFragments_ = false;
    }
    if (type == 24) {
      size_t at = 1;
      while (at + 2 <= n) {
        size_t size = p[at] << 8 | p[at + 1];
        at += 2;
        if (size > n - at) {
          damaged_ = true;
          break;
        }
        if (size > 0) nal(p + at, size);
        at += size;
      }
    } else if (type == 28) {
      if (n < 2) {
        damaged_ = true;
      } else {
        const bool start = p[1] & 0x80, end = p[1] & 0x40;
        const uint8_t header = static_cast<uint8_t>((p[0] & 0xe0) | (p[1] & 31));
        if (start) {
          if (inFragments_) damaged_ = true;
          inFragments_ = true;
          fragmentIsSlice_ = isSlice(header & 31);
          otherSize_ = 0;
          if (fragmentIsSlice_) beginSlice(header, p + 2, n - 2);
          else other(&header, 1);
        } else if (!inFragments_) {
          // Its beginning is missing.
          damaged_ = true;
          slices_ = slices_ || isSlice(header & 31);
        }
        if (inFragments_) {
          if (fragmentIsSlice_) append(p + 2, n - 2);
          else other(p + 2, n - 2);
          if (end) closeFragments();
        }
      }
    } else if (type <= 23) {
      nal(p, n);
    } else {
      damaged_ = true;  // interleaved modes, never negotiated
    }
  }
  if (packet.marker && !ignoreMarker_ && !inFragments_ && slices_) {
    finish();
    finished_ = true;
  }
}

}  // namespace camera
