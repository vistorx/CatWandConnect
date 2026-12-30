#include <camera/camera.h>
#include <unity.h>

#include <cstring>

#include "../fakes.h"

using namespace camera;

Camera at(const std::string& address, Mode mode) {
  Camera camera;
  camera.address = address;
  camera.mode = mode;
  return camera;
}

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
  TEST_ASSERT_TRUE(save(storage, at("http://192.168.1.50:8080/video", Mode::Snapshot)));
  Camera loaded = load(storage);
  TEST_ASSERT_TRUE(loaded.set());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8080/video", loaded.address.c_str());
  TEST_ASSERT_EQUAL(Mode::Snapshot, loaded.mode);
}

void test_removing_the_camera_saves_an_empty_address() {
  cwc::test::FakeStorage storage;
  save(storage, at("http://cam.local/stream", Mode::Stream));
  save(storage, at("", Mode::Stream));
  TEST_ASSERT_FALSE(load(storage).set());
}

void test_the_longest_address_survives_a_restart() {
  cwc::test::FakeStorage storage;
  std::string address = "http://cam.local/" + std::string(kMaxAddressLength - 17, 'a');
  TEST_ASSERT_TRUE(validAddress(address));
  save(storage, at(address, Mode::Stream));
  TEST_ASSERT_EQUAL_STRING(address.c_str(), load(storage).address.c_str());
}

void test_a_damaged_record_reads_as_no_camera() {
  cwc::test::FakeStorage storage;
  save(storage, at("http://cam.local/stream", Mode::Stream));
  std::vector<uint8_t>& record = storage.blobs.begin()->second;
  record[3] = 250;  // a length past the address field
  TEST_ASSERT_FALSE(load(storage).set());
  record[3] = 23;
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
  TEST_ASSERT_FALSE(validAddress("rtsps://192.168.1.50/stream1"));  // no TLS in the relay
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


// --- Login and relay (#271) ----------------------------------------------------

Camera withLogin(const std::string& address) {
  Camera camera = at(address, Mode::Stream);
  camera.user = "admin";
  camera.password = "secret";
  return camera;
}

Update updateTo(const std::string& address) {
  Update u;
  u.address = address;
  return u;
}

void test_a_login_is_kept_with_the_address_and_survives_a_restart() {
  cwc::test::FakeStorage storage;
  Camera next;
  Update u = updateTo("http://192.168.1.129/stream");
  u.user = "admin";
  u.password = "s3cret pass";
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(Camera{}, u, true, next));
  TEST_ASSERT_TRUE(save(storage, next));
  Camera loaded = load(storage);
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.129/stream", loaded.address.c_str());
  TEST_ASSERT_EQUAL_STRING("admin", loaded.user.c_str());
  TEST_ASSERT_EQUAL_STRING("s3cret pass", loaded.password.c_str());
  TEST_ASSERT_TRUE(loaded.hasCredentials());
  TEST_ASSERT_TRUE(loaded.relay);
}

void test_an_empty_user_and_password_keep_the_saved_login() {
  Camera saved = withLogin("http://cam.local/stream");
  Camera next;
  Update u = updateTo("http://cam.local/capture");
  u.mode = Mode::Snapshot;
  u.user = "";
  u.password = "";
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, u, true, next));
  TEST_ASSERT_EQUAL_STRING("admin", next.user.c_str());
  TEST_ASSERT_EQUAL_STRING("secret", next.password.c_str());
  TEST_ASSERT_EQUAL(Mode::Snapshot, next.mode);
}

void test_a_new_user_without_a_password_keeps_the_saved_password() {
  Camera saved = withLogin("http://cam.local/stream");
  Camera next;
  Update u = updateTo("http://cam.local/stream");
  u.user = "viewer";
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, u, true, next));
  TEST_ASSERT_EQUAL_STRING("viewer", next.user.c_str());
  TEST_ASSERT_EQUAL_STRING("secret", next.password.c_str());
}

void test_forgetting_the_login_clears_user_and_password() {
  Camera saved = withLogin("http://cam.local/stream");
  Camera next;
  Update u = updateTo("http://cam.local/stream");
  u.forgetCredentials = true;
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, u, true, next));
  TEST_ASSERT_FALSE(next.hasCredentials());
  TEST_ASSERT_EQUAL_STRING("", next.password.c_str());
}

void test_removing_the_camera_forgets_its_login() {
  Camera saved = withLogin("http://cam.local/stream");
  Camera next;
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, updateTo(""), true, next));
  TEST_ASSERT_FALSE(next.set());
  TEST_ASSERT_FALSE(next.hasCredentials());
  TEST_ASSERT_EQUAL_STRING("", next.password.c_str());
}

void test_a_login_in_the_address_moves_to_the_login_fields() {
  Camera next;
  TEST_ASSERT_EQUAL(UpdateError::None,
                    applyUpdate(Camera{}, updateTo("http://admin:p%40ss@192.168.1.129:81/stream"), true, next));
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.129:81/stream", next.address.c_str());
  TEST_ASSERT_EQUAL_STRING("admin", next.user.c_str());
  TEST_ASSERT_EQUAL_STRING("p@ss", next.password.c_str());
}

void test_a_password_needs_a_user_name() {
  Camera next;
  Update u = updateTo("http://cam.local/stream");
  u.password = "secret";
  TEST_ASSERT_EQUAL(UpdateError::InvalidUser, applyUpdate(Camera{}, u, true, next));
}

void test_user_names_and_passwords_a_camera_cannot_take_are_refused() {
  Camera next;
  Update u = updateTo("http://cam.local/stream");
  u.user = "ad:min";  // Basic auth splits at the first colon
  TEST_ASSERT_EQUAL(UpdateError::InvalidUser, applyUpdate(Camera{}, u, true, next));
  u.user = std::string(kMaxUserLength + 1, 'a');
  TEST_ASSERT_EQUAL(UpdateError::InvalidUser, applyUpdate(Camera{}, u, true, next));
  u.user = "admin";
  u.password = "caf\xc3\xa9";
  TEST_ASSERT_EQUAL(UpdateError::InvalidPassword, applyUpdate(Camera{}, u, true, next));
  u.password = std::string(kMaxPasswordLength + 1, 'a');
  TEST_ASSERT_EQUAL(UpdateError::InvalidPassword, applyUpdate(Camera{}, u, true, next));
  u.password = std::string(kMaxPasswordLength, 'a');
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(Camera{}, u, true, next));
}

void test_a_login_needs_a_board_that_can_relay() {
  Camera next;
  Update u = updateTo("http://cam.local/stream");
  u.user = "admin";
  u.password = "secret";
  TEST_ASSERT_EQUAL(UpdateError::RelayUnsupported, applyUpdate(Camera{}, u, false, next));
  TEST_ASSERT_EQUAL(UpdateError::RelayUnsupported,
                    applyUpdate(Camera{}, updateTo("http://admin:secret@cam.local/stream"), false, next));
}

void test_a_login_needs_an_http_address() {
  Camera next;
  Update u = updateTo("https://cam.local/stream");
  u.user = "admin";
  u.password = "secret";
  TEST_ASSERT_EQUAL(UpdateError::RelayNeedsHttp, applyUpdate(Camera{}, u, true, next));
}

void test_a_login_turns_the_relay_on() {
  Camera next;
  Update u = updateTo("http://cam.local/stream");
  u.user = "admin";
  u.relay = false;
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(Camera{}, u, true, next));
  TEST_ASSERT_TRUE(next.relay);
}

void test_the_relay_is_on_by_default_and_can_be_turned_off() {
  Camera next;
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(Camera{}, updateTo("http://cam.local/stream"), true, next));
  TEST_ASSERT_TRUE(next.relay);
  Camera saved = next;
  Update u = updateTo("http://cam.local/stream");
  u.relay = false;
  applyUpdate(saved, u, true, next);
  TEST_ASSERT_FALSE(next.relay);
  saved = next;
  applyUpdate(saved, updateTo("http://cam.local/stream"), true, next);  // left out: kept
  TEST_ASSERT_FALSE(next.relay);
}

void test_the_image_goes_through_the_robot_only_on_a_relaying_board_and_for_http() {
  Camera http = at("http://cam.local/stream", Mode::Stream);
  TEST_ASSERT_TRUE(relayed(http, true));
  TEST_ASSERT_FALSE(relayed(http, false));  // no PSRAM: the phone loads it
  Camera off = http;
  off.relay = false;
  TEST_ASSERT_FALSE(relayed(off, true));
  Camera https = at("https://cam.local/stream", Mode::Stream);
  TEST_ASSERT_FALSE(relayed(https, true));
  TEST_ASSERT_FALSE(relayed(Camera{}, true));
}

void test_a_camera_saved_before_the_relay_keeps_working_and_loses_its_inline_login() {
  // A version 1 record: {1, mode, length, address[200]}.
  cwc::test::FakeStorage storage;
  std::string address = "http://admin:secret@cam.local:81/stream";
  std::vector<uint8_t> record(3 + kMaxAddressLength, 0);
  record[0] = 1;
  record[1] = 1;  // snapshot
  record[2] = static_cast<uint8_t>(address.size());
  std::memcpy(record.data() + 3, address.data(), address.size());
  storage.blobs["camera"] = record;
  Camera loaded = load(storage);
  TEST_ASSERT_EQUAL_STRING("http://cam.local:81/stream", loaded.address.c_str());
  TEST_ASSERT_EQUAL(Mode::Snapshot, loaded.mode);
  TEST_ASSERT_TRUE(loaded.relay);
  TEST_ASSERT_EQUAL_STRING("admin", loaded.user.c_str());
  TEST_ASSERT_EQUAL_STRING("secret", loaded.password.c_str());
}

void test_the_login_stays_with_its_camera() {
  Camera saved = withLogin("http://cam.local/stream");
  Camera next;
  for (const char* same : {"http://cam.local/other", "HTTP://Cam.Local:80/stream", "http://cam.local?a=1"}) {
    TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, updateTo(same), true, next));
    TEST_ASSERT_EQUAL_STRING_MESSAGE("secret", next.password.c_str(), same);
  }
  // Another host or port would receive this camera's login.
  for (const char* other : {"http://192.168.1.66/stream", "http://cam.local:81/stream", "http://cam.local.evil/stream",
                            "https://cam.local/stream"}) {
    TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, updateTo(other), true, next));
    TEST_ASSERT_FALSE_MESSAGE(next.hasCredentials(), other);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", next.password.c_str(), other);
  }
  // A new user name there doesn't bring the old password along.
  Update u = updateTo("http://192.168.1.66/stream");
  u.user = "viewer";
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, u, true, next));
  TEST_ASSERT_EQUAL_STRING("", next.password.c_str());
}

void test_a_saved_login_that_cannot_be_used_does_not_block_changes() {
  // From an older firmware: a login in the address, on a board without PSRAM
  // or with an https:// camera.
  Camera next;
  Update u = updateTo("http://cam.local/stream");
  u.mode = Mode::Snapshot;
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(withLogin("http://cam.local/stream"), u, false, next));
  TEST_ASSERT_FALSE(next.hasCredentials());
  TEST_ASSERT_EQUAL(Mode::Snapshot, next.mode);
  TEST_ASSERT_EQUAL(UpdateError::None,
                    applyUpdate(withLogin("https://cam.local/stream"), updateTo("https://cam.local/stream"), true, next));
  TEST_ASSERT_FALSE(next.hasCredentials());
  Camera passwordOnly = at("http://cam.local/stream", Mode::Stream);
  passwordOnly.password = "secret";
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(passwordOnly, updateTo("http://cam.local/stream"), true, next));
  TEST_ASSERT_EQUAL_STRING("", next.password.c_str());
}

void test_update_error_names() {
  TEST_ASSERT_EQUAL_STRING("invalid_camera_address", updateErrorName(UpdateError::InvalidAddress));
  TEST_ASSERT_EQUAL_STRING("invalid_camera_user", updateErrorName(UpdateError::InvalidUser));
  TEST_ASSERT_EQUAL_STRING("invalid_camera_password", updateErrorName(UpdateError::InvalidPassword));
  TEST_ASSERT_EQUAL_STRING("camera_relay_unsupported", updateErrorName(UpdateError::RelayUnsupported));
  TEST_ASSERT_EQUAL_STRING("camera_relay_https", updateErrorName(UpdateError::RelayNeedsHttp));
  TEST_ASSERT_EQUAL_STRING("camera_rtsp_unsupported", updateErrorName(UpdateError::RtspUnsupported));
}

// --- RTSP ------------------------------------------------------------------------

void test_an_rtsp_address_is_accepted_on_a_board_that_can_relay() {
  Camera next;
  TEST_ASSERT_TRUE(validAddress("rtsp://192.168.1.50:554/stream1"));
  TEST_ASSERT_FALSE(validAddress("rtsp://"));
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(Camera{}, updateTo("RTSP://192.168.1.50/stream1"), true, next));
  TEST_ASSERT_EQUAL_STRING("RTSP://192.168.1.50/stream1", next.address.c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.1.50", hostOf(next.address).c_str());
  TEST_ASSERT_TRUE(isRtsp(next.address));
  TEST_ASSERT_FALSE(isRtsp("http://192.168.1.50/rtsp://"));
  TEST_ASSERT_TRUE(relayed(next, true));
  TEST_ASSERT_FALSE(relayed(next, false));

  TEST_ASSERT_EQUAL(UpdateError::RtspUnsupported, applyUpdate(Camera{}, updateTo("rtsp://cam.local/1"), false, next));
  TEST_ASSERT_EQUAL(UpdateError::RtspUnsupported, applyUpdate(Camera{}, updateTo("rtsp://a:b@cam.local/1"), false, next));
  TEST_ASSERT_EQUAL(UpdateError::InvalidAddress, applyUpdate(Camera{}, updateTo("rtsp://cam.local:99999/1"), true, next));
}

void test_an_rtsp_camera_is_always_a_stream_through_the_robot() {
  Camera next;
  Update u = updateTo("rtsp://cam.local/1");
  u.mode = Mode::Snapshot;
  u.relay = false;
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(Camera{}, u, true, next));
  TEST_ASSERT_TRUE(next.relay);
  TEST_ASSERT_EQUAL(Mode::Stream, next.mode);
}

void test_an_rtsp_login_follows_the_same_rules() {
  Camera next;
  TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(Camera{}, updateTo("rtsp://cat:p%40ss@cam.local/1"), true, next));
  TEST_ASSERT_EQUAL_STRING("rtsp://cam.local/1", next.address.c_str());
  TEST_ASSERT_EQUAL_STRING("cat", next.user.c_str());
  TEST_ASSERT_EQUAL_STRING("p@ss", next.password.c_str());

  Camera saved = next;
  for (const char* same : {"rtsp://cam.local/2", "RTSP://CAM.local:554/1"}) {
    TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, updateTo(same), true, next));
    TEST_ASSERT_TRUE_MESSAGE(next.hasCredentials(), same);
  }
  for (const char* other : {"rtsp://cam.local:8554/1", "http://cam.local/1", "http://cam.local:554/1", "rtsp://cam2.local/1"}) {
    TEST_ASSERT_EQUAL(UpdateError::None, applyUpdate(saved, updateTo(other), true, next));
    TEST_ASSERT_FALSE_MESSAGE(next.hasCredentials(), other);
  }
}

void test_an_rtsp_camera_survives_a_restart() {
  cwc::test::FakeStorage storage;
  TEST_ASSERT_TRUE(save(storage, withLogin("rtsp://cam.local/1")));
  Camera loaded = load(storage);
  TEST_ASSERT_EQUAL_STRING("rtsp://cam.local/1", loaded.address.c_str());
  TEST_ASSERT_EQUAL_STRING("secret", loaded.password.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_an_rtsp_address_is_accepted_on_a_board_that_can_relay);
  RUN_TEST(test_an_rtsp_camera_is_always_a_stream_through_the_robot);
  RUN_TEST(test_an_rtsp_login_follows_the_same_rules);
  RUN_TEST(test_an_rtsp_camera_survives_a_restart);
  RUN_TEST(test_no_camera_until_one_is_saved);
  RUN_TEST(test_the_camera_survives_a_restart);
  RUN_TEST(test_removing_the_camera_saves_an_empty_address);
  RUN_TEST(test_the_longest_address_survives_a_restart);
  RUN_TEST(test_a_damaged_record_reads_as_no_camera);
  RUN_TEST(test_http_and_https_addresses_are_accepted);
  RUN_TEST(test_addresses_a_browser_cannot_show_are_refused);
  RUN_TEST(test_host_of_an_address_leaves_out_credentials_path_and_port);
  RUN_TEST(test_mode_names);
  RUN_TEST(test_a_login_is_kept_with_the_address_and_survives_a_restart);
  RUN_TEST(test_an_empty_user_and_password_keep_the_saved_login);
  RUN_TEST(test_a_new_user_without_a_password_keeps_the_saved_password);
  RUN_TEST(test_forgetting_the_login_clears_user_and_password);
  RUN_TEST(test_removing_the_camera_forgets_its_login);
  RUN_TEST(test_the_login_stays_with_its_camera);
  RUN_TEST(test_a_saved_login_that_cannot_be_used_does_not_block_changes);
  RUN_TEST(test_a_login_in_the_address_moves_to_the_login_fields);
  RUN_TEST(test_a_password_needs_a_user_name);
  RUN_TEST(test_user_names_and_passwords_a_camera_cannot_take_are_refused);
  RUN_TEST(test_a_login_needs_a_board_that_can_relay);
  RUN_TEST(test_a_login_needs_an_http_address);
  RUN_TEST(test_a_login_turns_the_relay_on);
  RUN_TEST(test_the_relay_is_on_by_default_and_can_be_turned_off);
  RUN_TEST(test_the_image_goes_through_the_robot_only_on_a_relaying_board_and_for_http);
  RUN_TEST(test_a_camera_saved_before_the_relay_keeps_working_and_loses_its_inline_login);
  RUN_TEST(test_update_error_names);
  return UNITY_END();
}
