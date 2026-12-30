#include <camera/fmp4.h>
#include <camera/rtp_jpeg.h>
#include <unity.h>

#include <random>
#include <string>
#include <vector>

#include "../rtp_packets.h"

using namespace camera;
using namespace cwc::test;

void setUp() {}
void tearDown() {}

// --- MP4 -------------------------------------------------------------------------

uint32_t be32(const std::string& data, size_t at) {
  uint32_t value = 0;
  for (int i = 0; i < 4; ++i) value = value << 8 | static_cast<uint8_t>(data.at(at + i));
  return value;
}

// The body of the box at `path` ("moov/trak"), found by walking the sizes.
std::string boxAt(const std::string& data, const std::string& path) {
  std::string name = path.substr(0, 4);
  size_t at = 0;
  while (at + 8 <= data.size()) {
    uint32_t size = be32(data, at);
    TEST_ASSERT_TRUE(size >= 8 && at + size <= data.size());
    if (data.compare(at + 4, 4, name) == 0) {
      std::string body = data.substr(at + 8, size - 8);
      return path.size() > 4 ? boxAt(body, path.substr(5)) : body;
    }
    at += size;
  }
  TEST_FAIL_MESSAGE(path.c_str());
  return "";
}

void test_the_header_describes_the_picture() {
  ParameterSets sets;
  sets.add(kSps1080);
  sets.add(kPps);
  std::string header = Fmp4Muxer(90000).header(sets);
  TEST_ASSERT_EQUAL_STRING("ftyp", header.substr(4, 4).c_str());
  std::string size = boxAt(header, "moov/trak/tkhd");
  TEST_ASSERT_EQUAL(1920, be32(size, size.size() - 8) >> 16);
  TEST_ASSERT_EQUAL(1080, be32(size, size.size() - 4) >> 16);
  TEST_ASSERT_EQUAL(90000, be32(boxAt(header, "moov/trak/mdia/mdhd"), 12));
  boxAt(header, "moov/mvex/trex");
  std::string entry = boxAt(header, "moov/trak/mdia/minf/stbl/stsd").substr(8);
  TEST_ASSERT_EQUAL_STRING("avc1", entry.substr(4, 4).c_str());
  std::string config = boxAt(entry.substr(8 + 78), "avcC");
  std::string expected = std::string("\x01\x42\xc0\x28\xff\xe1\x00", 7) + static_cast<char>(kSps1080.size()) + kSps1080 +
                         std::string("\x01\x00\x04", 3) + kPps;
  TEST_ASSERT_TRUE(expected == config);
}

void test_each_picture_is_its_own_fragment() {
  Fmp4Muxer muxer(90000);
  std::string first = muxer.fragment(1000, true, 5000);
  std::string second = muxer.fragment(50, false, 8600);
  TEST_ASSERT_EQUAL(Fmp4Muxer::kFragmentBytes, second.size());
  std::string whole = second + std::string(50, 'x');
  std::string run = boxAt(whole, "moof/traf/trun");
  TEST_ASSERT_EQUAL(second.size(), be32(run, 8));  // where the picture starts
  TEST_ASSERT_EQUAL(50, be32(run, 16));
  TEST_ASSERT_EQUAL_HEX32(0x01010000, be32(run, 20));  // needs others
  TEST_ASSERT_EQUAL(2, be32(boxAt(whole, "moof/mfhd"), 4));
  TEST_ASSERT_EQUAL(50, boxAt(whole, "mdat").size());
  std::string key = boxAt(first + std::string(1000, 'x'), "moof/traf/trun");
  TEST_ASSERT_EQUAL_HEX32(0x02000000, be32(key, 20));
  // It starts where the first one ends.
  TEST_ASSERT_EQUAL(be32(key, 12), be32(boxAt(whole, "moof/traf/tfdt"), 8));
}

void test_the_timeline_has_no_hole_and_follows_the_camera() {
  Timeline timeline(90000);
  std::mt19937 random(3);
  uint32_t timestamp = 0xffffff00u;  // wraps at once
  uint64_t expected = 0;
  int64_t camera = 0;
  for (int i = 0; i < 5000; ++i) {
    Timeline::Slot slot = timeline.next(timestamp);
    TEST_ASSERT_EQUAL_UINT64(expected, slot.decode);
    TEST_ASSERT_GREATER_THAN(0, slot.duration);
    if (i > 1) TEST_ASSERT_EQUAL(0, slot.offset);
    TEST_ASSERT_INT64_WITHIN(9000, camera, static_cast<int64_t>(slot.decode));  // within 0.1 s
    expected = slot.decode + slot.duration;
    uint32_t step = 6000 + random() % 1800 - 900;  // 15 images a second, irregular
    timestamp += step;
    camera += step;
  }
}

void test_a_pause_or_a_new_camera_clock_leaves_no_hole_either() {
  Timeline timeline(90000);
  uint64_t expected = 0;
  uint32_t timestamp = 1000;
  for (int i = 0; i < 100; ++i) {
    if (i == 30) timestamp += 90000 * 5;     // five seconds lost
    if (i == 50) timestamp = 77;             // another clock
    if (i == 70) timestamp += 0x80000000u;
    Timeline::Slot slot = timeline.next(timestamp);
    TEST_ASSERT_EQUAL_UINT64(expected, slot.decode);
    TEST_ASSERT_LESS_THAN(90000, slot.duration);
    expected = slot.decode + slot.duration;
    timestamp += 3600;
  }
  TEST_ASSERT_LESS_THAN(90000 * 6, expected);  // 4 s of pictures, not minutes
}

void test_pictures_sent_out_of_showing_order_keep_their_time() {
  Timeline timeline(90000);
  const int order[] = {0, 3, 1, 2, 6, 4, 5, 9, 7, 8, 12, 10, 11, 15, 13, 14, 18, 16, 17};
  int64_t shown[19];
  uint64_t expected = 0;
  for (int frame : order) {
    Timeline::Slot slot = timeline.next(1000 + 3600 * static_cast<uint32_t>(frame));
    TEST_ASSERT_EQUAL_UINT64(expected, slot.decode);
    expected = slot.decode + slot.duration;
    shown[frame] = static_cast<int64_t>(slot.decode) + slot.offset;
  }
  for (int i = 1; i < 19; ++i) TEST_ASSERT_EQUAL(3600, shown[i] - shown[i - 1]);
}

// --- JPEG ------------------------------------------------------------------------

struct JpegStream {
  std::vector<uint8_t> memory;
  Pictures out;
  JpegDepacketizer depacketizer;
  uint16_t sequence = 65535;

  explicit JpegStream(size_t size = 8192, int width = 0, int height = 0)
      : memory(size), depacketizer(memory.data(), memory.size(), width, height, out) {}
  void push(uint32_t timestamp, bool marker, const std::string& payload) {
    std::string packet = rtp(sequence++, timestamp, marker, payload, 26);
    RtpPacket p;
    TEST_ASSERT_TRUE(parseRtp(bytes(packet), packet.size(), p));
    depacketizer.push(p);
  }
};

std::string jpegHead(size_t offset, int type, int q, int width, int height) {
  std::string out(1, '\0');
  for (int shift : {16, 8, 0}) out += static_cast<char>(offset >> shift);
  for (int value : {type, q, width / 8, height / 8}) out += static_cast<char>(value);
  return out;
}

// The body of the JPEG segment `marker` (the nth one).
std::string jpegSegment(const std::string& jpeg, uint8_t marker, int nth = 0) {
  size_t at = 2;
  while (at + 4 <= jpeg.size() && static_cast<uint8_t>(jpeg[at]) == 0xff) {
    size_t size = static_cast<uint8_t>(jpeg[at + 2]) << 8 | static_cast<uint8_t>(jpeg[at + 3]);
    if (static_cast<uint8_t>(jpeg[at + 1]) == marker && nth-- == 0) return jpeg.substr(at + 4, size - 2);
    at += 2 + size;
  }
  return "";
}

void test_a_jpeg_gets_its_header_back() {
  JpegStream s;
  s.push(1, false, jpegHead(0, 1, 50, 640, 480) + "abc");
  s.push(1, true, jpegHead(3, 1, 50, 640, 480) + "def");
  TEST_ASSERT_EQUAL(1, s.out.all.size());
  const std::string& jpeg = s.out.all[0].data;
  TEST_ASSERT_TRUE(jpeg.substr(0, 2) == "\xff\xd8");
  TEST_ASSERT_TRUE(jpeg.substr(jpeg.size() - 8) == "abcdef\xff\xd9");
  // Quality 50 is the standard table itself.
  TEST_ASSERT_EQUAL(65, jpegSegment(jpeg, 0xdb).size());
  TEST_ASSERT_EQUAL(16, jpegSegment(jpeg, 0xdb)[1]);
  TEST_ASSERT_EQUAL(17, jpegSegment(jpeg, 0xdb, 1)[1]);
  std::string frame = jpegSegment(jpeg, 0xc0);
  TEST_ASSERT_TRUE(frame.substr(0, 5) == std::string("\x08\x01\xe0\x02\x80", 5));
  TEST_ASSERT_EQUAL_HEX8(0x22, frame[7]);
  TEST_ASSERT_EQUAL_STRING("", jpegSegment(jpeg, 0xdd).c_str());
}

void test_restart_markers_and_tables_sent_in_band() {
  JpegStream s;
  std::string luma(64, '\x05'), chroma(64, '\x07');
  std::string restart("\x00\x0a\xff\xff", 4), tables = std::string("\0\0\0\x80", 4) + luma + chroma;
  s.push(1, false, jpegHead(0, 64, 255, 320, 240) + restart + tables + "abc");
  s.push(1, true, jpegHead(3, 64, 255, 320, 240) + restart + "def\xff\xd9");
  TEST_ASSERT_EQUAL(1, s.out.all.size());
  const std::string& jpeg = s.out.all[0].data;
  TEST_ASSERT_TRUE(jpegSegment(jpeg, 0xdb) == std::string(1, '\0') + luma);
  TEST_ASSERT_TRUE(jpegSegment(jpeg, 0xdb, 1) == "\x01" + chroma);
  TEST_ASSERT_TRUE(jpegSegment(jpeg, 0xdd) == std::string("\x00\x0a", 2));
  TEST_ASSERT_EQUAL_HEX8(0x21, jpegSegment(jpeg, 0xc0)[7]);
  TEST_ASSERT_TRUE(jpeg.substr(jpeg.size() - 8) == "abcdef\xff\xd9");  // one end, not two
  // Left out later on: the same tables again.
  s.push(2, true, jpegHead(0, 0, 200, 320, 240) + std::string(4, '\0') + "abc");
  TEST_ASSERT_EQUAL(1, s.out.all.size());  // another Q, never seen
  s.push(3, true, jpegHead(0, 0, 255, 320, 240) + std::string(4, '\0') + "abc");
  TEST_ASSERT_EQUAL(2, s.out.all.size());
}

void test_a_jpeg_with_a_missing_piece_is_left_out() {
  JpegStream s;
  s.push(1, false, jpegHead(0, 1, 50, 640, 480) + "abc");
  ++s.sequence;
  s.push(1, true, jpegHead(6, 1, 50, 640, 480) + "ghi");
  s.push(2, true, jpegHead(3, 1, 50, 640, 480) + "def");
  s.push(3, false, jpegHead(0, 1, 50, 640, 480) + "abc");
  s.push(4, true, jpegHead(3, 1, 50, 640, 480) + "def");
  TEST_ASSERT_EQUAL(0, s.out.all.size());
  s.push(5, true, jpegHead(0, 1, 50, 640, 480) + "abc");
  TEST_ASSERT_EQUAL(1, s.out.all.size());
}

void test_a_wide_jpeg_takes_its_size_from_the_description() {
  JpegStream unknown;
  unknown.push(1, true, jpegHead(0, 1, 50, 0, 0) + "abc");
  TEST_ASSERT_EQUAL(0, unknown.out.all.size());
  TEST_ASSERT_EQUAL(1, unknown.depacketizer.unsupported());
  JpegStream s(8192, 2560, 1440);
  s.push(1, true, jpegHead(0, 1, 50, 0, 0) + "abc");
  TEST_ASSERT_EQUAL(1, s.out.all.size());
  TEST_ASSERT_TRUE(jpegSegment(s.out.all[0].data, 0xc0).substr(1, 4) == std::string("\x05\xa0\x0a\x00", 4));
}

void test_jpeg_packets_that_lie_are_survived() {
  JpegStream s(2000);
  s.push(1, true, jpegHead(0, 1, 255, 640, 480) + std::string("\0\0\xff\xff", 4));
  s.push(2, true, jpegHead(0, 1, 255, 640, 480) + std::string("\0\0\0\x20", 4) + std::string(32, 'x'));
  s.push(3, true, jpegHead(0, 70, 50, 640, 480) + "ab");
  s.push(4, true, "short");
  s.push(5, true, jpegHead(0, 1, 50, 640, 480) + std::string(3000, 'x'));
  TEST_ASSERT_EQUAL(0, s.out.all.size());
  TEST_ASSERT_EQUAL(1, s.depacketizer.tooLarge());
  std::mt19937 random(5);
  for (int i = 0; i < 100000; ++i) {
    std::string payload = jpegHead(random() % 4 ? 0 : random() % 3000, random() % 130, random() % 256, 640, 480);
    for (size_t n = random() % 300; n > 0; --n) payload += static_cast<char>(random() % 3 ? 0 : random());
    s.push(static_cast<uint32_t>(i / 3), random() % 3 == 0, payload);
    if (s.out.all.size() > 100) s.out.all.clear();
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_the_header_describes_the_picture);
  RUN_TEST(test_each_picture_is_its_own_fragment);
  RUN_TEST(test_the_timeline_has_no_hole_and_follows_the_camera);
  RUN_TEST(test_a_pause_or_a_new_camera_clock_leaves_no_hole_either);
  RUN_TEST(test_pictures_sent_out_of_showing_order_keep_their_time);
  RUN_TEST(test_a_jpeg_gets_its_header_back);
  RUN_TEST(test_restart_markers_and_tables_sent_in_band);
  RUN_TEST(test_a_jpeg_with_a_missing_piece_is_left_out);
  RUN_TEST(test_a_wide_jpeg_takes_its_size_from_the_description);
  RUN_TEST(test_jpeg_packets_that_lie_are_survived);
  return UNITY_END();
}
