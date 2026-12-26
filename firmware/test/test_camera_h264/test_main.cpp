#include <camera/h264.h>
#include <unity.h>

#include <random>
#include <string>
#include <vector>

#include "../rtp_packets.h"

using namespace camera;
using namespace cwc::test;

// Synthetic packets, written from RFC 6184 and from documented habits of
// common cameras, not captured from real ones.

void setUp() {}
void tearDown() {}

void checkSps(const std::string& nal, int width, int height, const char* codec) {
  SpsInfo info;
  TEST_ASSERT_TRUE(parseSps(nal, info));
  TEST_ASSERT_EQUAL(width, info.width);
  TEST_ASSERT_EQUAL(height, info.height);
  TEST_ASSERT_EQUAL_STRING(codec, codecString(info).c_str());
}

// The sizes are the ones x264 was given.
void test_the_picture_size_and_codec_are_read() {
  checkSps(kSps1080, 1920, 1080, "avc1.42c028");  // cropped from 1088
  checkSps(kSps360, 640, 360, "avc1.42c01e");
  checkSps(fromHex("6742c032da0090028ec044000003000400000300a03c60ca80"), 2304, 1296, "avc1.42c032");
  checkSps(fromHex("677a0015bcb40b84fc447e0220000003002000000501e2c5d4"), 354, 290, "avc1.7a0015");  // 4:2:2
  checkSps(fromHex("6764001eace402d0936022000003000200000300643e285490"), 720, 576, "avc1.64001e");  // interlaced
}

void test_broken_parameter_sets_are_refused() {
  SpsInfo info;
  for (size_t n = 0; n < 8; ++n) TEST_ASSERT_FALSE(parseSps(kSps1080.substr(0, n), info));
  TEST_ASSERT_FALSE(parseSps(kPps, info));
  TEST_ASSERT_FALSE(parseSps(std::string("\x67\x42\xc0\x28", 4) + std::string(60, '\0'), info));
  std::mt19937 random(1);
  for (int i = 0; i < 20000; ++i) {
    std::string nal = i % 2 ? kSps1080 : fromHex("6764001eace402d0936022000003000200000300643e285490");
    for (int k = 0; k < 3; ++k) nal[1 + random() % (nal.size() - 1)] = static_cast<char>(random());
    if (parseSps(nal, info)) {
      TEST_ASSERT_TRUE(info.width > 0 && info.width <= 16384 && info.height > 0 && info.height <= 32768);
    }
  }
  ParameterSets sets;
  TEST_ASSERT_FALSE(sets.add(""));
  TEST_ASSERT_FALSE(sets.add(kSps1080 + std::string(5000, 'x')));
  for (int i = 0; i < 100; ++i) sets.add(std::string("\x68") + static_cast<char>(i) + static_cast<char>(i));
  TEST_ASSERT_LESS_OR_EQUAL(8, sets.pps().size());
}

struct Stream {
  std::vector<uint8_t> memory;
  ParameterSets sets;
  Pictures out;
  H264Depacketizer depacketizer;
  uint16_t sequence = 65530;  // wraps soon

  explicit Stream(size_t size = 4096, bool described = true)
      : memory(size), depacketizer(memory.data(), memory.size(), sets, out) {
    if (!described) return;
    sets.add(kSps1080);
    sets.add(kPps);
  }
  void push(uint32_t timestamp, bool marker, const std::string& payload) {
    std::string packet = rtp(sequence++, timestamp, marker, payload);
    RtpPacket p;
    TEST_ASSERT_TRUE(parseRtp(bytes(packet), packet.size(), p));
    depacketizer.push(p);
  }
  void lose(int packets = 1) { sequence = static_cast<uint16_t>(sequence + packets); }
};

std::string stapA(const std::vector<std::string>& nals) {
  std::string out = "\x78";
  for (const std::string& nal : nals) {
    out += static_cast<char>(nal.size() >> 8);
    out += static_cast<char>(nal.size());
    out += nal;
  }
  return out;
}

std::vector<std::string> fuA(const std::string& nal, size_t size) {
  std::vector<std::string> out;
  for (size_t at = 1; at < nal.size(); at += size) {
    std::string part;
    part += static_cast<char>((nal[0] & 0xe0) | 28);
    part += static_cast<char>((nal[0] & 31) | (at == 1 ? 0x80 : 0) | (at + size >= nal.size() ? 0x40 : 0));
    out.push_back(part + nal.substr(at, size));
  }
  return out;
}

const std::string kIdr = slice(5, true, std::string(900, 'I'));
const std::string kP = slice(1, true, "PPPP");

void sendKey(Stream& s, uint32_t timestamp) {
  std::vector<std::string> parts = fuA(kIdr, 300);
  for (size_t i = 0; i < parts.size(); ++i) s.push(timestamp, i + 1 == parts.size(), parts[i]);
}

void test_whole_pictures_come_out_of_every_kind_of_packet() {
  Stream s(4096, false);
  s.push(100, false, stapA({kSps1080, kPps}));
  sendKey(s, 100);
  s.push(200, true, kP);
  s.push(300, false, kP);
  s.push(300, true, slice(1, false, "second"));
  TEST_ASSERT_EQUAL(3, s.out.all.size());
  TEST_ASSERT_TRUE(s.out.all[0].key);
  TEST_ASSERT_EQUAL(100, s.out.all[0].timestamp);
  TEST_ASSERT_TRUE(prefixed(kIdr) == s.out.all[0].data);
  TEST_ASSERT_FALSE(s.out.all[1].key);
  TEST_ASSERT_TRUE(prefixed(kP) == s.out.all[1].data);
  TEST_ASSERT_TRUE(prefixed(kP) + prefixed(slice(1, false, "second")) == s.out.all[2].data);
}

void test_it_starts_at_a_key_picture_with_known_parameters() {
  Stream s(4096, false);
  s.push(1, true, kP);
  sendKey(s, 2);  // no SPS and PPS yet, neither described nor in band
  s.push(3, true, kP);
  TEST_ASSERT_EQUAL(0, s.out.all.size());
  TEST_ASSERT_TRUE(s.depacketizer.sawKey());
  s.push(4, false, kSps1080);
  s.push(4, false, kPps);
  sendKey(s, 4);
  s.push(5, true, kP);
  TEST_ASSERT_EQUAL(2, s.out.all.size());
}

void test_parameter_sets_in_their_own_picture_time() {
  // SPS and PPS with their own timestamps, the marker set on each.
  Stream s(4096, false);
  s.push(1, true, kSps1080);
  s.push(2, true, kPps);
  sendKey(s, 3);
  TEST_ASSERT_EQUAL(1, s.out.all.size());
}

void test_after_a_loss_nothing_until_the_next_key_picture() {
  Stream s;
  sendKey(s, 1);
  s.lose();
  s.push(3, true, kP);
  s.push(4, true, kP);
  sendKey(s, 5);
  s.push(6, true, kP);
  TEST_ASSERT_EQUAL(3, s.out.all.size());
  TEST_ASSERT_EQUAL(5, s.out.all[1].timestamp);
  // Inside a key picture: that one goes too.
  std::vector<std::string> parts = fuA(kIdr, 300);
  s.push(7, false, parts[0]);
  s.lose();
  s.push(7, true, parts[2]);
  s.push(8, true, kP);
  TEST_ASSERT_EQUAL(3, s.out.all.size());
  // Its first packet missing, or its last one.
  s.lose();
  s.push(9, false, parts[1]);
  s.push(9, true, parts[2]);
  s.push(10, false, parts[0]);
  s.push(10, false, parts[1]);
  s.lose();
  s.push(11, true, kP);
  TEST_ASSERT_EQUAL(3, s.out.all.size());
  // Lost just before a key picture: that one is whole.
  s.lose();
  sendKey(s, 12);
  TEST_ASSERT_EQUAL(4, s.out.all.size());
}

void test_a_camera_that_never_sets_the_marker() {
  Stream s;
  std::vector<std::string> parts = fuA(kIdr, 300);
  for (const std::string& part : parts) s.push(1, false, part);
  s.push(2, false, kP);
  s.push(3, false, kP);
  TEST_ASSERT_EQUAL(2, s.out.all.size());
  TEST_ASSERT_TRUE(prefixed(kIdr) == s.out.all[0].data);
}

void test_a_camera_that_sets_the_marker_on_every_packet() {
  Stream s;
  auto key = [&](uint32_t timestamp) {
    for (const std::string& part : fuA(kIdr, 300)) s.push(timestamp, true, part);
    s.push(timestamp, true, slice(5, false, "second"));
  };
  key(1);
  s.push(2, true, kP);
  key(3);
  s.push(4, true, kP);
  s.push(5, true, kP);
  // The first picture was cut short; from the next key one on, they are whole.
  TEST_ASSERT_EQUAL(3, s.out.all.size());
  TEST_ASSERT_TRUE(prefixed(kIdr) + prefixed(slice(5, false, "second")) == s.out.all[1].data);
  TEST_ASSERT_EQUAL(4, s.out.all[2].timestamp);
}

void test_start_codes_left_in_the_packets() {
  const std::string code("\0\0\0\1", 4);
  Stream s(4096, false);
  s.push(1, false, code + kSps1080 + code + kPps);
  s.push(1, true, code + kIdr);
  TEST_ASSERT_EQUAL(1, s.out.all.size());
  TEST_ASSERT_TRUE(prefixed(kIdr) == s.out.all[0].data);
  // Everything in one fragmented unit that starts as an SPS.
  Stream one(4096, false);
  std::vector<std::string> parts = fuA(kSps1080 + code + kPps + code + kIdr, 200);
  for (size_t i = 0; i < parts.size(); ++i) one.push(1, i + 1 == parts.size(), parts[i]);
  TEST_ASSERT_EQUAL(1, one.out.all.size());
  TEST_ASSERT_TRUE(prefixed(kIdr) == one.out.all[0].data);
}

void test_a_picture_too_large_is_left_out() {
  Stream s(1000);
  std::vector<std::string> parts = fuA(slice(5, true, std::string(3000, 'I')), 300);
  for (size_t i = 0; i < parts.size(); ++i) s.push(1, i + 1 == parts.size(), parts[i]);
  s.push(2, true, kP);
  TEST_ASSERT_EQUAL(0, s.out.all.size());
  TEST_ASSERT_EQUAL(1, s.depacketizer.tooLarge());
  sendKey(s, 3);
  TEST_ASSERT_EQUAL(1, s.out.all.size());
}

void test_garbled_payloads_never_make_a_picture() {
  Stream s;
  for (const std::string& payload : std::vector<std::string>{
           "", "\x7c", "\x78", std::string("\x78\xff\xff", 3), std::string("\x78\x00\x05" "ab", 5), std::string("\x78\x00\x00", 3),
           "\x7d" "abc", "\x7e" "abc", "\x7f", std::string(1, '\0'), std::string(50, '\0'), "\x65"}) {
    s.push(1, true, payload);
  }
  TEST_ASSERT_EQUAL(0, s.out.all.size());
}

void test_random_packets_are_survived() {
  std::mt19937 random(7);
  Stream s(2000);
  const std::string code("\0\0\1", 3);
  for (int i = 0; i < 200000; ++i) {
    std::string payload;
    const int types[] = {28, 28, 28, 24, 7, 8, 5, 1, 6};
    payload += static_cast<char>(0x60 | types[random() % 9]);
    if (random() % 2) payload += static_cast<char>((random() & 0xc0) | types[random() % 9]);
    for (size_t n = random() % 200; n > 0; --n) payload += static_cast<char>(random());
    if (random() % 3 == 0) payload.insert(random() % (payload.size() + 1), code);
    if (random() % 20 == 0) s.lose(static_cast<int>(random() % 5));
    s.push(static_cast<uint32_t>(i / 6), random() % 6 == 0, payload);
    if (s.out.all.size() > 100) s.out.all.clear();
  }
  // Thousands of tiny units in one: no deep recursion.
  std::string many;
  for (int i = 0; i < 20000; ++i) many += code + "\x06\x01";
  s.push(1000000, true, many);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_the_picture_size_and_codec_are_read);
  RUN_TEST(test_broken_parameter_sets_are_refused);
  RUN_TEST(test_whole_pictures_come_out_of_every_kind_of_packet);
  RUN_TEST(test_it_starts_at_a_key_picture_with_known_parameters);
  RUN_TEST(test_parameter_sets_in_their_own_picture_time);
  RUN_TEST(test_after_a_loss_nothing_until_the_next_key_picture);
  RUN_TEST(test_a_camera_that_never_sets_the_marker);
  RUN_TEST(test_a_camera_that_sets_the_marker_on_every_packet);
  RUN_TEST(test_start_codes_left_in_the_packets);
  RUN_TEST(test_a_picture_too_large_is_left_out);
  RUN_TEST(test_garbled_payloads_never_make_a_picture);
  RUN_TEST(test_random_packets_are_survived);
  return UNITY_END();
}
