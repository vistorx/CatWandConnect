#include "camera/rtp.h"

#include <algorithm>
#include <cstring>

namespace camera {

namespace {

uint16_t be16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
uint32_t be32(const uint8_t* p) { return static_cast<uint32_t>(be16(p)) << 16 | be16(p + 2); }

void put32(std::string& out, uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) out += static_cast<char>(value >> shift);
}

constexpr int kRestartJump = 1000;  // sequence numbers: more is another stream, not a loss
constexpr int kOldInARow = 20;

}  // namespace

bool parseRtp(const uint8_t* data, size_t n, RtpPacket& out) {
  if (n < 12 || data[0] >> 6 != 2) return false;
  size_t head = 12 + 4 * static_cast<size_t>(data[0] & 15);
  if (data[0] & 0x10) {
    if (n < head + 4) return false;
    head += 4 + 4 * static_cast<size_t>(be16(data + head + 2));
  }
  if (n < head) return false;
  size_t size = n - head;
  if (data[0] & 0x20) {
    if (size == 0 || data[n - 1] == 0 || data[n - 1] > size) return false;
    size -= data[n - 1];
  }
  out.payloadType = data[1] & 0x7f;
  out.marker = data[1] >> 7;
  out.sequence = be16(data + 2);
  out.timestamp = be32(data + 4);
  out.source = be32(data + 8);
  out.payload = data + head;
  out.size = size;
  return true;
}

void ReorderBuffer::advance(const Deliver& deliver) {
  size_t s = slot(expected_++);
  if (sizes_[s] == 0) return;
  size_t n = sizes_[s];
  sizes_[s] = 0;
  --stored_;
  deliver(buffer_ + s * kSlotBytes, n);
}

void ReorderBuffer::drain(uint32_t nowMs, const Deliver& deliver) {
  while (stored_ > 0 && sizes_[slot(expected_)] > 0) advance(deliver);
  waitingSince_ = nowMs;
}

void ReorderBuffer::push(const uint8_t* data, size_t n, uint32_t nowMs, const Deliver& deliver) {
  if (n < 12 || data[0] >> 6 != 2) return;
  const uint16_t sequence = be16(data + 2);
  if (!started_) {
    started_ = true;
    expected_ = sequence;
  }
  int ahead = static_cast<int16_t>(sequence - expected_);
  if (ahead < 0 && ahead > -kRestartJump && ++old_ < kOldInARow) return;
  old_ = 0;
  if (ahead < 0 || ahead >= kRestartJump) {
    while (stored_ > 0) advance(deliver);
    expected_ = sequence;
    ahead = 0;
  }
  while (ahead >= static_cast<int>(kSlots)) {
    advance(deliver);
    --ahead;
  }
  if (ahead == 0) {
    ++expected_;
    deliver(data, n);
    drain(nowMs, deliver);
    return;
  }
  size_t s = slot(sequence);
  if (n > kSlotBytes || sizes_[s] > 0) return;
  if (stored_ == 0) waitingSince_ = nowMs;
  std::memcpy(buffer_ + s * kSlotBytes, data, n);
  sizes_[s] = static_cast<uint16_t>(n);
  ++stored_;
  drain(stored_ == 1 ? nowMs : waitingSince_, deliver);
}

void ReorderBuffer::tick(uint32_t nowMs, const Deliver& deliver) {
  if (stored_ == 0 || nowMs - waitingSince_ < kMaxWaitMs) return;
  while (sizes_[slot(expected_)] == 0) ++expected_;
  drain(nowMs, deliver);
}

void RtpStats::add(const RtpPacket& packet) {
  ++received_;
  int ahead = static_cast<int16_t>(packet.sequence - static_cast<uint16_t>(highest_));
  if (!started_ || packet.source != source_ || ahead <= -kRestartJump || ahead >= kRestartJump) {
    started_ = true;
    source_ = packet.source;
    highest_ = packet.sequence;
    return;
  }
  if (ahead <= 0) return;
  lost_ += static_cast<uint32_t>(ahead - 1);
  highest_ += static_cast<uint32_t>(ahead);
}

std::string RtpStats::report(uint32_t self) const {
  std::string out;
  out += static_cast<char>(started_ ? 0x81 : 0x80);  // version 2, one report block or none
  out += static_cast<char>(201);
  out += '\0';
  out += static_cast<char>(started_ ? 7 : 1);  // length in words, minus one
  put32(out, self);
  if (started_) {
    put32(out, source_);
    put32(out, std::min<uint32_t>(lost_, 0x7fffff));  // fraction 0, then the total
    put32(out, highest_);
    put32(out, 0);  // jitter, not measured
    put32(out, 0);  // no sender report quoted
    put32(out, 0);
  }
  // Source description: our CNAME, padded to a whole word.
  static const char kName[] = "robot";
  out += static_cast<char>(0x81);
  out += static_cast<char>(202);
  out += '\0';
  out += static_cast<char>(3);
  put32(out, self);
  out += '\x01';
  out += static_cast<char>(sizeof kName - 1);
  out += kName;
  out += '\0';
  return out;
}

bool rtcpBye(const uint8_t* data, size_t n) {
  while (n >= 4 && data[0] >> 6 == 2) {
    if (data[1] == 203) return true;
    size_t size = 4 * (static_cast<size_t>(be16(data + 2)) + 1);
    if (size > n) return false;
    data += size;
    n -= size;
  }
  return false;
}

}  // namespace camera
