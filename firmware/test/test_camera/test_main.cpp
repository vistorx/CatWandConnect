#include <camera/camera.h>
#include <unity.h>

#include "../fakes.h"

using namespace camera;

void setUp() {}
void tearDown() {}

void test_no_camera_until_one_is_saved() {
  cwc::test::FakeStorage storage;
  Camera loaded = load(storage);
  TEST_ASSERT_FALSE(loaded.set());
  TEST_ASSERT_EQUAL_STRING("", loaded.address.c_str());
  TEST_ASSERT_EQUAL(Mode::Stream, loaded.mode);
}

void test_the_camera_survives_a_restart() {
  cwc::test::FakeStorage storage;
  TEST_ASSERT_TRUE(save(storage, {"http://192.168.1.50:8080/video", Mode::Snapshot}));
  Camera loaded = load(storage);
  TEST_ASSERT_TRUE(loaded.set());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8080/video", loaded.address.c_str());
  TEST_ASSERT_EQUAL(Mode::Snapshot, loaded.mode);
}

void test_removing_the_camera_saves_an_empty_address() {
  cwc::test::FakeStorage storage;
  save(storage, {"http://cam.local/stream", Mode::Stream});
  save(storage, {"", Mode::Stream});
  TEST_ASSERT_FALSE(load(storage).set());
}

void test_the_longest_address_survives_a_restart() {
  cwc::test::FakeStorage storage;
  std::string address = "http://cam.local/" + std::string(kMaxAddressLength - 17, 'a');
  TEST_ASSERT_TRUE(validAddress(address));
  save(storage, {address, Mode::Stream});
  TEST_ASSERT_EQUAL_STRING(address.c_str(), load(storage).address.c_str());
}

void test_a_damaged_record_reads_as_no_camera() {
  cwc::test::FakeStorage storage;
  save(storage, {"http://cam.local/stream", Mode::Stream});
  std::vector<uint8_t>& record = storage.blobs.begin()->second;
  record[2] = 250;  // a length past the address field
  TEST_ASSERT_FALSE(load(storage).set());
  record[2] = 23;
  record[0] = 99;  // an unknown record version
  TEST_ASSERT_FALSE(load(storage).set());
}

void test_http_and_https_addresses_are_accepted() {
  TEST_ASSERT_TRUE(validAddress(""));  // no camera
  TEST_ASSERT_TRUE(validAddress("http://192.168.1.50/mjpeg"));
  TEST_ASSERT_TRUE(validAddress("https://go2rtc.local:1984/api/frame.jpeg?src=cat"));
  TEST_ASSERT_TRUE(validAddress("HTTP://CAM.LOCAL/"));
  TEST_ASSERT_TRUE(validAddress("http://user:secret@192.168.1.50/video"));
  TEST_ASSERT_TRUE(validAddress("http://[fd00::12]:8080/video"));
}

void test_addresses_a_browser_cannot_show_are_refused() {
  TEST_ASSERT_FALSE(validAddress("rtsp://192.168.1.50:554/stream1"));  // through go2rtc
  TEST_ASSERT_FALSE(validAddress("192.168.1.50/video"));
  TEST_ASSERT_FALSE(validAddress("javascript:alert(1)"));
  TEST_ASSERT_FALSE(validAddress("http://"));
  TEST_ASSERT_FALSE(validAddress("http:///video"));
  TEST_ASSERT_FALSE(validAddress("http://cam.local/my video"));
  TEST_ASSERT_FALSE(validAddress("http://cam.local/\"onerror=\"x"));
  TEST_ASSERT_FALSE(validAddress("http://cam.local/<x>"));
  TEST_ASSERT_FALSE(validAddress("http://cam.local/\x01"));
  TEST_ASSERT_FALSE(validAddress("http://cam.local/\xc3\xa9"));
  TEST_ASSERT_FALSE(validAddress("http://cam.local/" + std::string(kMaxAddressLength, 'a')));
}

void test_host_of_an_address_leaves_out_credentials_path_and_port() {
  TEST_ASSERT_EQUAL_STRING("192.168.1.50", hostOf("http://192.168.1.50:8080/video").c_str());
  TEST_ASSERT_EQUAL_STRING("cam.local", hostOf("https://user:pw@cam.local/x?y=1").c_str());
  TEST_ASSERT_EQUAL_STRING("cam.local", hostOf("http://cam.local").c_str());
  TEST_ASSERT_EQUAL_STRING("fd00::12", hostOf("http://[fd00::12]:8080/").c_str());
  TEST_ASSERT_EQUAL_STRING("", hostOf("").c_str());
}

void test_mode_names() {
  Mode mode = Mode::Stream;
  TEST_ASSERT_TRUE(parseMode("snapshot", mode));
  TEST_ASSERT_EQUAL(Mode::Snapshot, mode);
  TEST_ASSERT_TRUE(parseMode("stream", mode));
  TEST_ASSERT_EQUAL(Mode::Stream, mode);
  TEST_ASSERT_FALSE(parseMode("rtsp", mode));
  TEST_ASSERT_EQUAL_STRING("stream", modeName(Mode::Stream));
  TEST_ASSERT_EQUAL_STRING("snapshot", modeName(Mode::Snapshot));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_no_camera_until_one_is_saved);
  RUN_TEST(test_the_camera_survives_a_restart);
  RUN_TEST(test_removing_the_camera_saves_an_empty_address);
  RUN_TEST(test_the_longest_address_survives_a_restart);
  RUN_TEST(test_a_damaged_record_reads_as_no_camera);
  RUN_TEST(test_http_and_https_addresses_are_accepted);
  RUN_TEST(test_addresses_a_browser_cannot_show_are_refused);
  RUN_TEST(test_host_of_an_address_leaves_out_credentials_path_and_port);
  RUN_TEST(test_mode_names);
  return UNITY_END();
}
