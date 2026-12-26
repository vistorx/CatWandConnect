#include <camera/http_auth.h>
#include <unity.h>

#include <string>
#include <vector>

using namespace camera;

void setUp() {}
void tearDown() {}

bool contains(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

// RFC 1321, appendix A.5.
void test_md5_matches_the_rfc_vectors() {
  TEST_ASSERT_EQUAL_STRING("d41d8cd98f00b204e9800998ecf8427e", md5Hex("").c_str());
  TEST_ASSERT_EQUAL_STRING("900150983cd24fb0d6963f7d28e17f72", md5Hex("abc").c_str());
  TEST_ASSERT_EQUAL_STRING("d174ab98d277d9f5a5611c2c9f419d9f",
                           md5Hex("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789").c_str());
  TEST_ASSERT_EQUAL_STRING(
      "57edf4a22be3c955ac49da2e2107b67a",
      md5Hex("12345678901234567890123456789012345678901234567890123456789012345678901234567890").c_str());
}

void test_nothing_is_sent_before_the_camera_asks() {
  Authenticator auth("cat", "whiskers");
  TEST_ASSERT_EQUAL_STRING("", auth.header("GET", "/stream", "c").c_str());
}

void test_basic_when_the_camera_asks_for_it() {
  Authenticator auth("Aladdin", "open sesame");
  TEST_ASSERT_TRUE(auth.challenged({"Basic realm=\"cam\""}));
  TEST_ASSERT_EQUAL_STRING(("Authorization: Basic " + base64("Aladdin:open sesame") + "\r\n").c_str(),
                           auth.header("GET", "/stream", "c").c_str());
}

// RFC 2617, section 3.5.
void test_digest_with_qop_matches_the_rfc_example() {
  Authenticator auth("Mufasa", "Circle Of Life");
  TEST_ASSERT_TRUE(auth.challenged({"Digest realm=\"testrealm@host.com\", qop=\"auth,auth-int\", "
                                    "nonce=\"dcd98b7102dd2f0e8b11d0f600bfb0c093\", "
                                    "opaque=\"5ccc069c403ebaf9f0171e9517f40e41\""}));
  std::string header = auth.header("GET", "/dir/index.html", "0a4f113b");
  TEST_ASSERT_TRUE(contains(header, "Authorization: Digest username=\"Mufasa\", realm=\"testrealm@host.com\", "
                                    "nonce=\"dcd98b7102dd2f0e8b11d0f600bfb0c093\", uri=\"/dir/index.html\""));
  TEST_ASSERT_TRUE(contains(header, "response=\"6629fae49393a05397450978507c4ef1\""));
  TEST_ASSERT_TRUE(contains(header, "opaque=\"5ccc069c403ebaf9f0171e9517f40e41\""));
  TEST_ASSERT_TRUE(contains(header, "qop=auth, nc=00000001, cnonce=\"0a4f113b\""));
  TEST_ASSERT_TRUE(contains(auth.header("GET", "/dir/index.html", "0a4f113b"), "nc=00000002"));
}

// RFC 2069, section 2.4, with the response of its erratum 749.
void test_digest_without_qop_is_the_legacy_form() {
  Authenticator auth("Mufasa", "CircleOfLife");
  TEST_ASSERT_TRUE(auth.challenged({"Digest realm=\"testrealm@host.com\",nonce=\"dcd98b7102dd2f0e8b11d0f600bfb0c093\","
                                    "opaque=\"5ccc069c403ebaf9f0171e9517f40e41\""}));
  std::string header = auth.header("GET", "/dir/index.html", "unused");
  TEST_ASSERT_TRUE(contains(header, "response=\"1949323746fe6a43ef61f9606e7febea\""));
  TEST_ASSERT_FALSE(contains(header, "qop"));
  TEST_ASSERT_FALSE(contains(header, "cnonce"));
}

void test_digest_is_preferred_to_basic_wherever_it_is_listed() {
  const std::vector<std::vector<std::string>> offers = {
      {"Basic realm=\"cam\"", "Digest realm=\"cam\", nonce=\"abc\""},
      {"Digest realm=\"cam\", nonce=\"abc\"", "Basic realm=\"cam\""},
      {"Basic realm=\"a, Digest b\", Digest realm=\"cam\", nonce=\"abc\", algorithm=MD5"},
  };
  for (const auto& offer : offers) {
    Authenticator auth("cat", "whiskers");
    TEST_ASSERT_TRUE(auth.challenged(offer));
    TEST_ASSERT_TRUE(contains(auth.header("GET", "/", "c"), "Digest username=\"cat\", realm=\"cam\", nonce=\"abc\""));
  }
}

void test_an_algorithm_it_does_not_know_is_left_for_one_it_does() {
  Authenticator auth("cat", "whiskers");
  TEST_ASSERT_TRUE(auth.challenged({"Digest realm=\"cam\", nonce=\"sha\", algorithm=SHA-256",
                                    "Digest realm=\"cam\", nonce=\"md5\", algorithm=\"MD5\""}));
  TEST_ASSERT_TRUE(contains(auth.header("GET", "/", "c"), "nonce=\"md5\""));
  Authenticator only("cat", "whiskers");
  TEST_ASSERT_FALSE(only.challenged({"Digest realm=\"cam\", nonce=\"sha\", algorithm=SHA-256"}));
  TEST_ASSERT_EQUAL_STRING("", only.header("GET", "/", "c").c_str());
}

void test_a_refused_login_is_not_tried_again() {
  Authenticator basic("cat", "wrong");
  TEST_ASSERT_TRUE(basic.challenged({"Basic realm=\"cam\""}));
  basic.header("GET", "/", "c");
  TEST_ASSERT_FALSE(basic.challenged({"Basic realm=\"cam\""}));

  Authenticator digest("cat", "wrong");
  TEST_ASSERT_TRUE(digest.challenged({"Digest realm=\"cam\", nonce=\"1\""}));
  digest.header("GET", "/", "c");
  TEST_ASSERT_FALSE(digest.challenged({"Digest realm=\"cam\", nonce=\"2\""}));
}

void test_an_expired_nonce_is_replaced() {
  Authenticator auth("cat", "whiskers");
  TEST_ASSERT_TRUE(auth.challenged({"Digest realm=\"cam\", nonce=\"1\""}));
  auth.header("GET", "/", "c");
  auth.accepted();
  // Some cameras don't say stale=true: a login that worked gets another go.
  auth.header("GET", "/", "c");
  TEST_ASSERT_TRUE(auth.challenged({"Digest realm=\"cam\", nonce=\"2\""}));
  TEST_ASSERT_TRUE(contains(auth.header("GET", "/", "c"), "nonce=\"2\""));
  TEST_ASSERT_TRUE(auth.challenged({"Digest realm=\"cam\", nonce=\"3\", stale=TRUE"}));
  // But not for ever.
  int more = 0;
  for (; more < 10; ++more) {
    auth.header("GET", "/", "c");
    if (!auth.challenged({"Digest realm=\"cam\", nonce=\"n\", stale=true"})) break;
  }
  TEST_ASSERT_LESS_THAN(5, more);
}

void test_a_refusal_without_a_readable_challenge_gets_basic_once() {
  Authenticator auth("cat", "whiskers");
  TEST_ASSERT_TRUE(auth.challenged({}));
  TEST_ASSERT_TRUE(contains(auth.header("GET", "/", "c"), "Authorization: Basic "));
  TEST_ASSERT_FALSE(auth.challenged({}));
}

void test_without_a_login_there_is_nothing_to_answer() {
  Authenticator auth("", "");
  TEST_ASSERT_FALSE(auth.challenged({"Basic realm=\"cam\""}));
  TEST_ASSERT_EQUAL_STRING("", auth.header("GET", "/", "c").c_str());
}

void test_quotes_are_escaped_and_line_ends_never_sent() {
  Authenticator auth("c\"at", "whiskers");
  TEST_ASSERT_TRUE(auth.challenged({"Digest realm=\"the \\\"cat\\\" cam\", nonce=\"a\r\nX-Evil: 1\""}));
  std::string header = auth.header("GET", "/", "c");
  TEST_ASSERT_TRUE(contains(header, "username=\"c\\\"at\", realm=\"the \\\"cat\\\" cam\""));
  TEST_ASSERT_EQUAL(header.size() - 2, header.find("\r\n"));
}

void test_garbled_challenges_are_survived() {
  for (const char* value : {"", ",", "Digest", "Digest realm", "Digest realm=\"", "Digest nonce=\"\\", "Digest =,=,=",
                            "Basic,Basic", "\"\"\"", "Digest realm=\"cam\", nonce="}) {
    Authenticator auth("cat", "whiskers");
    auth.challenged({value});
    auth.header("GET", "/", "c");
  }
}

void test_two_uses_of_a_remembered_login_never_share_a_count() {
  Authenticator saved("cat", "whiskers");
  TEST_ASSERT_TRUE(saved.challenged({"Digest realm=\"cam\", nonce=\"1\", qop=\"auth\""}));
  Authenticator first = saved.fork();
  Authenticator second = saved.fork();
  TEST_ASSERT_TRUE(contains(first.header("GET", "/", "c"), "nc=00000001"));
  TEST_ASSERT_TRUE(contains(second.header("GET", "/", "c"), "nc=00000002"));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_md5_matches_the_rfc_vectors);
  RUN_TEST(test_nothing_is_sent_before_the_camera_asks);
  RUN_TEST(test_basic_when_the_camera_asks_for_it);
  RUN_TEST(test_digest_with_qop_matches_the_rfc_example);
  RUN_TEST(test_digest_without_qop_is_the_legacy_form);
  RUN_TEST(test_digest_is_preferred_to_basic_wherever_it_is_listed);
  RUN_TEST(test_an_algorithm_it_does_not_know_is_left_for_one_it_does);
  RUN_TEST(test_a_refused_login_is_not_tried_again);
  RUN_TEST(test_an_expired_nonce_is_replaced);
  RUN_TEST(test_a_refusal_without_a_readable_challenge_gets_basic_once);
  RUN_TEST(test_without_a_login_there_is_nothing_to_answer);
  RUN_TEST(test_quotes_are_escaped_and_line_ends_never_sent);
  RUN_TEST(test_garbled_challenges_are_survived);
  RUN_TEST(test_two_uses_of_a_remembered_login_never_share_a_count);
  return UNITY_END();
}
