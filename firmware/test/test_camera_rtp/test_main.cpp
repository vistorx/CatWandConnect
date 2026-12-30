#include <camera/rtp.h>
#include <unity.h>

#include <string>
#include <vector>

#include "../rtp_packets.h"

using namespace camera;
using namespace cwc::test;

void setUp() {}
void tearDown() {}

void test_a_packet_is_read_past_its_extras() {
  RtpPacket p;
  std::string plain = rtp(0x1234, 0xdeadbeef, true, "abc", 26);
  TEST_ASSERT_TRUE(parseRtp(bytes(plain), plain.size(), p));
  TEST_ASSERT_EQUAL(26, p.payloadType);
  TEST_ASSERT_TRUE(p.marker);
  TEST_ASSERT_EQUAL_HEX16(0x1234, p.sequence);
  TEST_ASSERT_EQUAL_HEX32(0xdeadbeef, p.timestamp);
  TEST_ASSERT_EQUAL_HEX32(0x11223344, p.source);
  TEST_ASSERT_EQUAL(3, p.size);

  // One contributing source, a one-word extension, three bytes of padding.
  std::string full = rtp(1, 2, false, std::string("SRCS\xbe\xde\x00\x01" "EXT.abc\x00\x00\x03", 18));
  full[0] = static_cast<char>(0x80 | 0x20 | 0x10 | 1);
  TEST_ASSERT_TRUE(parseRtp(bytes(full), full.size(), p));
  TEST_ASSERT_EQUAL_STRING("abc", std::string(reinterpret_cast<const char*>(p.payload), p.size).c_str());
}

void test_packets_that_lie_about_their_length_are_refused() {
  RtpPacket p;
  std::string packet = rtp(1, 2, false, "abc");
  for (size_t n = 0; n < 12; ++n) TEST_ASSERT_FALSE(parseRtp(bytes(packet), n, p));
  std::string sources = packet, extension = packet, padding = packet, zero = packet, version = packet;
  sources[0] = static_cast<char>(0x8f);
  TEST_ASSERT_FALSE(parseRtp(bytes(sources), sources.size(), p));
  extension[0] = static_cast<char>(0x90);
  TEST_ASSERT_FALSE(parseRtp(bytes(extension), extension.size(), p));
  extension += std::string("\xff\xff", 2);
  TEST_ASSERT_FALSE(parseRtp(bytes(extension), extension.size(), p));
  padding[0] = static_cast<char>(0xa0);
  TEST_ASSERT_FALSE(parseRtp(bytes(padding), padding.size(), p));  // 'c' = 99 bytes of it
  zero[0] = static_cast<char>(0xa0);
  zero.back() = '\0';
  TEST_ASSERT_FALSE(parseRtp(bytes(zero), zero.size(), p));
  version[0] = 0x40;
  TEST_ASSERT_FALSE(parseRtp(bytes(version), version.size(), p));
}

struct Order {
  std::vector<uint8_t> memory = std::vector<uint8_t>(ReorderBuffer::kBufferBytes);
  ReorderBuffer buffer{memory.data()};
  std::string seen;
  ReorderBuffer::Deliver deliver = [this](const uint8_t* data, size_t n) {
    RtpPacket p;
    if (parseRtp(data, n, p)) seen += std::to_string(p.sequence) + " ";
  };
  void push(uint16_t sequence, uint32_t now = 0) {
    std::string packet = rtp(sequence, 0, false, "x");
    buffer.push(bytes(packet), packet.size(), now, deliver);
  }
};

void test_packets_are_put_back_in_order_across_the_wrap() {
  Order o;
  for (int s : {65533, 65535, 65534, 1, 0, 0, 65535, 2}) o.push(static_cast<uint16_t>(s));
  TEST_ASSERT_EQUAL_STRING("65533 65534 65535 0 1 2 ", o.seen.c_str());
}

void test_a_missing_packet_is_waited_for_then_left_out() {
  Order o;
  o.push(10, 1000);
  o.push(12, 1000);
  o.push(13, 1020);
  o.buffer.tick(1000 + ReorderBuffer::kMaxWaitMs - 1, o.deliver);
  TEST_ASSERT_EQUAL_STRING("10 ", o.seen.c_str());
  o.buffer.tick(1000 + ReorderBuffer::kMaxWaitMs, o.deliver);
  TEST_ASSERT_EQUAL_STRING("10 12 13 ", o.seen.c_str());
  o.push(11, 1200);  // too late
  o.push(14, 1200);
  TEST_ASSERT_EQUAL_STRING("10 12 13 14 ", o.seen.c_str());
}

void test_a_full_window_lets_go_of_the_missing_packet() {
  Order o;
  o.push(0);
  std::string expected = "0 ";
  for (int s = 2; s < 2 + static_cast<int>(ReorderBuffer::kSlots); ++s) {
    o.push(static_cast<uint16_t>(s));
    expected += std::to_string(s) + " ";
  }
  TEST_ASSERT_EQUAL_STRING(expected.c_str(), o.seen.c_str());
}

void test_a_camera_that_starts_over_is_followed() {
  Order far;
  for (int s : {100, 30000, 30001}) far.push(static_cast<uint16_t>(s));
  TEST_ASSERT_EQUAL_STRING("100 30000 30001 ", far.seen.c_str());
  Order near;
  for (int i = 0; i < 100; ++i) near.push(static_cast<uint16_t>(500 + i));
  near.seen.clear();
  for (int i = 0; i < 60; ++i) near.push(static_cast<uint16_t>(400 + i));
  TEST_ASSERT_TRUE(near.seen.find("459 ") != std::string::npos);
}

void test_oversized_and_broken_packets_are_dropped() {
  Order o;
  o.push(1);
  std::string big = rtp(3, 0, false, std::string(5000, 'x'));
  o.buffer.push(bytes(big), big.size(), 0, o.deliver);
  o.buffer.push(bytes(big), 5, 0, o.deliver);
  o.push(2);
  TEST_ASSERT_EQUAL_STRING("1 2 ", o.seen.c_str());
}

void test_losses_are_counted_and_reported() {
  RtpStats stats;
  for (int s : {65534, 65535, 2, 3, 1}) {
    std::string packet = rtp(static_cast<uint16_t>(s), 0, false, "x");
    RtpPacket p;
    parseRtp(bytes(packet), packet.size(), p);
    stats.add(p);
  }
  TEST_ASSERT_EQUAL(5, stats.received());
  TEST_ASSERT_EQUAL(2, stats.lost());
  std::string report = stats.report(0xaabbccdd);
  TEST_ASSERT_EQUAL(32 + 16, report.size());
  const uint8_t expected[] = {0x81, 201, 0, 7, 0xaa, 0xbb, 0xcc, 0xdd, 0x11, 0x22, 0x33, 0x44, 0, 0, 0, 2, 0, 1, 0, 3};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, report.data(), sizeof expected);
  TEST_ASSERT_EQUAL_HEX8(202, static_cast<uint8_t>(report[33]));
  TEST_ASSERT_EQUAL(8 + 16, RtpStats().report(1).size());
}

void test_the_cameras_goodbye_is_found() {
  std::string sender = std::string("\x80\xc8\x00\x01", 4) + "SSRC", bye = std::string("\x81\xcb\x00\x01", 4) + "SSRC";
  std::string both = sender + bye;
  TEST_ASSERT_TRUE(rtcpBye(bytes(both), both.size()));
  TEST_ASSERT_FALSE(rtcpBye(bytes(sender), sender.size()));
  std::string liar = std::string("\x80\xc8\xff\xff", 4) + bye;
  TEST_ASSERT_FALSE(rtcpBye(bytes(liar), liar.size()));
  TEST_ASSERT_FALSE(rtcpBye(bytes(both), 3));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_a_packet_is_read_past_its_extras);
  RUN_TEST(test_packets_that_lie_about_their_length_are_refused);
  RUN_TEST(test_packets_are_put_back_in_order_across_the_wrap);
  RUN_TEST(test_a_missing_packet_is_waited_for_then_left_out);
  RUN_TEST(test_a_full_window_lets_go_of_the_missing_packet);
  RUN_TEST(test_a_camera_that_starts_over_is_followed);
  RUN_TEST(test_oversized_and_broken_packets_are_dropped);
  RUN_TEST(test_losses_are_counted_and_reported);
  RUN_TEST(test_the_cameras_goodbye_is_found);
  return UNITY_END();
}
