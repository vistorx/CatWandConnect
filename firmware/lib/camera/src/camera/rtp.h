#pragma once

// RTP and RTCP (RFC 3550) as the Camera relay needs them: reading packets,
// putting those that came over UDP back in order, and the receiver reports
// some cameras stop without. Every length is checked.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace camera {

struct RtpPacket {
  int payloadType = 0;
  bool marker = false;
  uint16_t sequence = 0;
  uint32_t timestamp = 0;
  uint32_t source = 0;  // SSRC
  const uint8_t* payload = nullptr;
  size_t size = 0;
};

// Reads the header; `out.payload` points into `data`, without extension and padding.
bool parseRtp(const uint8_t* data, size_t n, RtpPacket& out);

// Puts UDP packets back in order. A missing one is waited for until
// kMaxWaitMs passed or the window is full, then left out: what reads the
// packets sees the jump in the sequence. Duplicates and late packets go.
class ReorderBuffer {
 public:
  static constexpr size_t kSlots = 64;
  static constexpr size_t kSlotBytes = 1600;  // an Ethernet packet; a larger one is dropped
  static constexpr size_t kBufferBytes = kSlots * kSlotBytes;
  static constexpr uint32_t kMaxWaitMs = 80;
  using Deliver = std::function<void(const uint8_t* data, size_t n)>;

  explicit ReorderBuffer(uint8_t* buffer) : buffer_(buffer) {}  // kBufferBytes

  void push(const uint8_t* data, size_t n, uint32_t nowMs, const Deliver& deliver);
  void tick(uint32_t nowMs, const Deliver& deliver);  // often: gives up on missing packets

 private:
  size_t slot(uint16_t sequence) const { return sequence % kSlots; }
  void advance(const Deliver& deliver);        // delivers the expected one if it is there
  void drain(uint32_t nowMs, const Deliver& deliver);  // and all that follow it

  uint8_t* buffer_;
  uint16_t sizes_[kSlots] = {};  // 0: empty
  int stored_ = 0;
  uint16_t expected_ = 0;
  bool started_ = false;
  uint32_t waitingSince_ = 0;
  int old_ = 0;  // packets in a row from behind: the camera started over
};

// What was received and what is missing, for the receiver reports and the log.
class RtpStats {
 public:
  void add(const RtpPacket& packet);
  uint32_t received() const { return received_; }
  uint32_t lost() const { return lost_; }
  // One RTCP packet: a receiver report and the source description RFC 3550
  // wants with it. `self`: our own random SSRC.
  std::string report(uint32_t self) const;

 private:
  bool started_ = false;
  uint32_t source_ = 0;
  uint32_t highest_ = 0;  // extended with the wraps
  uint32_t received_ = 0, lost_ = 0;
};

// Whether an RTCP packet says the camera is done (BYE).
bool rtcpBye(const uint8_t* data, size_t n);

}  // namespace camera
