#include <camera/relay.h>
#include <unity.h>

#include <string>

using namespace camera;

void setUp() {}
void tearDown() {}

void test_the_relay_reaches_the_cameras_host_port_and_path() {
  Target t;
  TEST_ASSERT_TRUE(parseTarget("http://192.168.1.129/stream", t));
  TEST_ASSERT_EQUAL_STRING("192.168.1.129", t.host.c_str());
  TEST_ASSERT_EQUAL(80, t.port);
  TEST_ASSERT_EQUAL_STRING("/stream", t.path.c_str());

  TEST_ASSERT_TRUE(parseTarget("HTTP://cam.local:8080", t));
  TEST_ASSERT_EQUAL_STRING("cam.local", t.host.c_str());
  TEST_ASSERT_EQUAL(8080, t.port);
  TEST_ASSERT_EQUAL_STRING("/", t.path.c_str());

  TEST_ASSERT_TRUE(parseTarget("http://go2rtc.lan:1984/api/frame.jpeg?src=cat", t));
  TEST_ASSERT_EQUAL_STRING("/api/frame.jpeg?src=cat", t.path.c_str());

  TEST_ASSERT_TRUE(parseTarget("http://[fd00::12]:81/stream", t));
  TEST_ASSERT_EQUAL_STRING("fd00::12", t.host.c_str());
  TEST_ASSERT_EQUAL(81, t.port);
  TEST_ASSERT_FALSE(t.rtsp);

  TEST_ASSERT_TRUE(parseTarget("RTSP://cam.local/stream1?x=1#top", t));
  TEST_ASSERT_TRUE(t.rtsp);
  TEST_ASSERT_EQUAL(554, t.port);
  TEST_ASSERT_EQUAL_STRING("/stream1?x=1", t.path.c_str());
}

void test_the_relay_refuses_what_it_cannot_reach() {
  Target t;
  TEST_ASSERT_FALSE(parseTarget("https://cam.local/stream", t));  // no TLS in the relay
  TEST_ASSERT_FALSE(parseTarget("http://cam.local:0/stream", t));
  TEST_ASSERT_FALSE(parseTarget("http://cam.local:99999/stream", t));
  TEST_ASSERT_FALSE(parseTarget("http://cam.local:8o/stream", t));
  TEST_ASSERT_FALSE(parseTarget("", t));
}

void test_the_request_carries_the_login_only_when_there_is_one() {
  Target t{"192.168.1.129", 80, "/stream"};
  TEST_ASSERT_EQUAL_STRING(
      "GET /stream HTTP/1.1\r\nHost: 192.168.1.129\r\nUser-Agent: CatWandConnect\r\n"
      "Authorization: Basic QWxhZGRpbjpvcGVuIHNlc2FtZQ==\r\nConnection: close\r\n\r\n",
      requestText(t, "Authorization: Basic QWxhZGRpbjpvcGVuIHNlc2FtZQ==\r\n").c_str());
  Target other{"fd00::12", 8080, "/capture"};
  TEST_ASSERT_EQUAL_STRING(
      "GET /capture HTTP/1.1\r\nHost: [fd00::12]:8080\r\nUser-Agent: CatWandConnect\r\nConnection: close\r\n\r\n",
      requestText(other, "").c_str());
}

void test_base64_pads_like_rfc_4648() {
  TEST_ASSERT_EQUAL_STRING("", base64("").c_str());
  TEST_ASSERT_EQUAL_STRING("Zg==", base64("f").c_str());
  TEST_ASSERT_EQUAL_STRING("Zm8=", base64("fo").c_str());
  TEST_ASSERT_EQUAL_STRING("Zm9v", base64("foo").c_str());
  TEST_ASSERT_EQUAL_STRING("Zm9vYmFy", base64("foobar").c_str());
}

void test_a_camera_answer_is_read_from_its_head() {
  ResponseHead head;
  TEST_ASSERT_TRUE(parseResponseHead(
      "HTTP/1.1 200 OK\r\ncontent-type: multipart/x-mixed-replace;boundary=123456789000000000000987654321\r\n"
      "Transfer-Encoding: chunked\r\nAccess-Control-Allow-Origin: *\r\n\r\n",
      head));
  TEST_ASSERT_EQUAL(200, head.status);
  TEST_ASSERT_EQUAL_STRING("multipart/x-mixed-replace;boundary=123456789000000000000987654321", head.contentType.c_str());
  TEST_ASSERT_TRUE(head.chunked);
  TEST_ASSERT_EQUAL(-1, head.contentLength);

  TEST_ASSERT_TRUE(parseResponseHead("HTTP/1.0 200 OK\r\nContent-Type:image/jpeg\r\nContent-Length: 12345\r\n\r\n", head));
  TEST_ASSERT_EQUAL_STRING("image/jpeg", head.contentType.c_str());
  TEST_ASSERT_FALSE(head.chunked);
  TEST_ASSERT_EQUAL(12345, head.contentLength);

  TEST_ASSERT_TRUE(parseResponseHead("HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"cam\"\r\n\r\n", head));
  TEST_ASSERT_EQUAL(401, head.status);
  TEST_ASSERT_EQUAL(1, head.authenticate.size());
  TEST_ASSERT_EQUAL_STRING("Basic realm=\"cam\"", head.authenticate[0].c_str());
}

void test_a_garbled_head_is_refused() {
  ResponseHead head;
  TEST_ASSERT_FALSE(parseResponseHead("", head));
  TEST_ASSERT_FALSE(parseResponseHead("SSH-2.0-OpenSSH\r\n\r\n", head));
  TEST_ASSERT_FALSE(parseResponseHead("HTTP/1.1 abc OK\r\n\r\n", head));
}

void test_the_cameras_answer_decides_what_the_phone_gets() {
  ResponseHead head;
  head.status = 200;
  head.contentType = "image/jpeg";
  TEST_ASSERT_EQUAL(RelayError::None, classify(head));
  head.contentType = "multipart/x-mixed-replace; boundary=frame";
  TEST_ASSERT_EQUAL(RelayError::None, classify(head));
  head.contentType = "text/html";  // a login page, not an image
  TEST_ASSERT_EQUAL(RelayError::BadResponse, classify(head));
  head.contentType = "image/jpeg";
  head.status = 401;
  TEST_ASSERT_EQUAL(RelayError::Auth, classify(head));
  head.status = 403;
  TEST_ASSERT_EQUAL(RelayError::Auth, classify(head));
  head.status = 404;
  TEST_ASSERT_EQUAL(RelayError::BadResponse, classify(head));
}

void test_relay_errors_have_a_name_and_a_status() {
  TEST_ASSERT_EQUAL_STRING("camera_busy", relayErrorName(RelayError::Busy));
  TEST_ASSERT_EQUAL(503, relayErrorStatus(RelayError::Busy));
  TEST_ASSERT_EQUAL_STRING("camera_auth", relayErrorName(RelayError::Auth));
  TEST_ASSERT_EQUAL(502, relayErrorStatus(RelayError::Auth));
  TEST_ASSERT_EQUAL_STRING("camera_unreachable", relayErrorName(RelayError::Unreachable));
  TEST_ASSERT_EQUAL(502, relayErrorStatus(RelayError::Unreachable));
  TEST_ASSERT_EQUAL_STRING("camera_bad_response", relayErrorName(RelayError::BadResponse));
  TEST_ASSERT_EQUAL(502, relayErrorStatus(RelayError::BadResponse));
  TEST_ASSERT_EQUAL_STRING("camera_not_relayed", relayErrorName(RelayError::NotRelayed));
  TEST_ASSERT_EQUAL(404, relayErrorStatus(RelayError::NotRelayed));
  TEST_ASSERT_EQUAL_STRING("camera_h265", relayErrorName(RelayError::H265));
  TEST_ASSERT_EQUAL_STRING("camera_codec", relayErrorName(RelayError::Codec));
  TEST_ASSERT_EQUAL_STRING("camera_silent", relayErrorName(RelayError::Silent));
  TEST_ASSERT_EQUAL_STRING("camera_too_large", relayErrorName(RelayError::TooLarge));
  TEST_ASSERT_EQUAL(502, relayErrorStatus(RelayError::H265));
}

std::string dechunk(Dechunker& d, const std::string& in) {
  std::string out(in.size(), '\0');
  out.resize(d.feed(in.data(), in.size(), &out[0]));
  return out;
}

void test_a_chunked_answer_is_passed_on_without_its_chunk_framing() {
  Dechunker d;
  std::string body = "4\r\nWiki\r\n6;ext=1\r\npedia \r\nE\r\nin \r\n\r\nchunks.\r\n0\r\n\r\n";
  TEST_ASSERT_EQUAL_STRING("Wikipedia in \r\n\r\nchunks.", dechunk(d, body).c_str());
  TEST_ASSERT_TRUE(d.done());
  TEST_ASSERT_FALSE(d.failed());
}

void test_a_chunked_answer_split_anywhere_decodes_the_same() {
  std::string body = "4\r\nWiki\r\n1a\r\nabcdefghijklmnopqrstuvwxyz\r\n0\r\n\r\n";
  for (size_t cut = 1; cut < body.size(); ++cut) {
    Dechunker d;
    std::string out = dechunk(d, body.substr(0, cut));
    out += dechunk(d, body.substr(cut));
    TEST_ASSERT_EQUAL_STRING("Wikiabcdefghijklmnopqrstuvwxyz", out.c_str());
    TEST_ASSERT_TRUE(d.done());
  }
}

void test_a_garbled_chunk_size_stops_the_relay() {
  Dechunker d;
  dechunk(d, "zz\r\nabc");
  TEST_ASSERT_TRUE(d.failed());
}

void test_viewers_are_capped() {
  ViewerSlots slots(2);
  TEST_ASSERT_TRUE(slots.acquire());
  TEST_ASSERT_TRUE(slots.acquire());
  TEST_ASSERT_FALSE(slots.acquire());
  TEST_ASSERT_EQUAL(2, slots.inUse());
  slots.release();
  TEST_ASSERT_TRUE(slots.acquire());
  slots.release();
  slots.release();
  slots.release();  // one too many: stays at zero
  TEST_ASSERT_EQUAL(0, slots.inUse());
}

void test_only_a_camera_that_may_want_it_gets_an_unasked_login() {
  ResponseHead head;
  head.status = 403;
  TEST_ASSERT_TRUE(mayWantLogin(head));
  head.status = 200;
  head.contentType = "Text/HTML; charset=utf-8";
  TEST_ASSERT_TRUE(mayWantLogin(head));
  head.contentType = "image/jpeg";
  TEST_ASSERT_FALSE(mayWantLogin(head));
  head.contentType = "text/html";
  for (int status : {0, 302, 404, 500, 503}) {
    head.status = status;
    TEST_ASSERT_FALSE(mayWantLogin(head));
  }
}

void test_a_refused_login_is_held_back() {
  RefusedLogin login;
  TEST_ASSERT_FALSE(login.holds("http://c/", "", "", 0));
  const uint32_t at = 0xFFFFFF00u;  // across the clock's wrap
  login.refused("http://c/", "cat", "wrong", at);
  TEST_ASSERT_TRUE(login.holds("http://c/", "cat", "wrong", at + 5000));
  // Another password, user or address is another try.
  TEST_ASSERT_FALSE(login.holds("http://c/", "cat", "right", at + 5000));
  TEST_ASSERT_FALSE(login.holds("http://c/", "dog", "wrong", at + 5000));
  TEST_ASSERT_FALSE(login.holds("http://d/", "cat", "wrong", at + 5000));
  TEST_ASSERT_TRUE(login.holds("http://c/", "cat", "wrong", at + RefusedLogin::kHoldMs - 1));
  TEST_ASSERT_FALSE(login.holds("http://c/", "cat", "wrong", at + RefusedLogin::kHoldMs));
  login.refused("http://c/", "cat", "wrong", at);
  login.forget();  // the owner saved the camera
  TEST_ASSERT_FALSE(login.holds("http://c/", "cat", "wrong", at + 1));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_the_relay_reaches_the_cameras_host_port_and_path);
  RUN_TEST(test_the_relay_refuses_what_it_cannot_reach);
  RUN_TEST(test_the_request_carries_the_login_only_when_there_is_one);
  RUN_TEST(test_base64_pads_like_rfc_4648);
  RUN_TEST(test_a_camera_answer_is_read_from_its_head);
  RUN_TEST(test_a_garbled_head_is_refused);
  RUN_TEST(test_the_cameras_answer_decides_what_the_phone_gets);
  RUN_TEST(test_relay_errors_have_a_name_and_a_status);
  RUN_TEST(test_a_chunked_answer_is_passed_on_without_its_chunk_framing);
  RUN_TEST(test_a_chunked_answer_split_anywhere_decodes_the_same);
  RUN_TEST(test_a_garbled_chunk_size_stops_the_relay);
  RUN_TEST(test_viewers_are_capped);
  RUN_TEST(test_only_a_camera_that_may_want_it_gets_an_unasked_login);
  RUN_TEST(test_a_refused_login_is_held_back);
  return UNITY_END();
}
