#include <camera/rtsp_client.h>
#include <unity.h>

#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "../rtp_packets.h"

using namespace camera;
using namespace cwc::test;

// Every camera here is synthetic: made from the RFCs and from documented
// habits of common cameras, not captured from real ones.

void setUp() {}
void tearDown() {}

bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

struct Output : RtspOutput {
  std::string type, data, lines;
  bool room = true;
  int asked = 0;
  bool begin(const std::string& contentType) override {
    type = contentType;
    return true;
  }
  bool admit(size_t n, bool) override {
    promised = n;
    ++asked;
    return room;
  }
  void write(const std::string& head, const uint8_t* body, size_t n) override {
    TEST_ASSERT_EQUAL(promised, head.size() + n);
    data += head + std::string(reinterpret_cast<const char*>(body), n);
  }
  void log(StageLog::Stage, const std::string&, const std::string& text) override { lines += text + "\n"; }
  size_t promised = 0;
};

const std::string kSprop = base64(kSps1080) + "," + base64(kPps);

struct Session {
  std::vector<uint8_t> readerMemory = std::vector<uint8_t>(RtspReader::kBufferBytes);
  std::vector<uint8_t> pictureMemory = std::vector<uint8_t>(20000);
  std::vector<uint8_t> reorderMemory = std::vector<uint8_t>(ReorderBuffer::kBufferBytes);
  Output out;
  Authenticator auth;
  std::unique_ptr<RtspClient> client;
  uint32_t now = 1000;
  std::string request;               // the last one
  std::vector<std::string> methods;  // all of them

  // What the camera answers: the lines after the CSeq, by default as below.
  std::function<std::string(const std::string& method)> answer = [this](const std::string& method) {
    return usual(method);
  };
  std::string sdp = "v=0\r\na=control:*\r\nm=video 0 RTP/AVP 96\r\na=rtpmap:96 H264/90000\r\n"
                    "a=fmtp:96 packetization-mode=1;sprop-parameter-sets=" + kSprop + "\r\na=control:track1\r\n";

  explicit Session(const std::string& address = "rtsp://10.0.0.5/live", const std::string& user = "",
                   const std::string& password = "", bool udp = false)
      : auth(user, password) {
    RtspClient::Options options;
    TEST_ASSERT_TRUE(parseTarget(address, options.target));
    options.user = user;
    options.password = password;
    options.udp = udp;
    options.rtpPort = 50000;
    options.self = 1;
    options.nonce = [] { return std::string("abc"); };
    client = std::make_unique<RtspClient>(
        options, RtspClient::Memory{readerMemory.data(), pictureMemory.data(), pictureMemory.size(), reorderMemory.data()},
        auth, out);
  }

  std::string described() const {
    return "200 OK\r\nContent-Base: rtsp://10.0.0.5/live/\r\nContent-Length: " + std::to_string(sdp.size()) + "\r\n\r\n" + sdp;
  }
  std::string usual(const std::string& method) const {
    if (method == "OPTIONS") return "200 OK\r\nPublic: DESCRIBE, SETUP, PLAY, GET_PARAMETER\r\nServer: Test Camera\r\n\r\n";
    if (method == "DESCRIBE") return described();
    if (method == "SETUP") return "200 OK\r\nSession: 777;timeout=60\r\nTransport: RTP/AVP/TCP;interleaved=0-1\r\n\r\n";
    return "200 OK\r\n\r\n";
  }

  void give(const std::string& bytes) {
    size_t n = 0;
    uint8_t* room = client->reader().room(n);
    TEST_ASSERT_GREATER_OR_EQUAL(bytes.size(), n);
    std::memcpy(room, bytes.data(), bytes.size());
    client->reader().commit(bytes.size());
    client->received(now);
  }
  // Answers what the client sends until it has nothing more to say.
  void talk() {
    for (int i = 0; i < 40; ++i) {
      std::string sent = client->takeOutgoing();
      if (sent.empty() || sent[0] == '$') return;
      request = sent;
      std::string method = sent.substr(0, sent.find(' '));
      methods.push_back(method);
      std::string reply = answer(method);
      if (reply.empty()) return;
      size_t at = sent.find("CSeq: ") + 6;
      size_t line = reply.find("\r\n");
      give("RTSP/1.0 " + reply.substr(0, line) + "\r\nCSeq: " + sent.substr(at, sent.find("\r\n", at) - at) +
           reply.substr(line));
    }
    TEST_FAIL_MESSAGE("endless conversation");
  }
  void start() {
    client->start(now);
    talk();
  }
  uint16_t sequence = 1;
  void picture(uint32_t timestamp, const std::string& nal, int type = 96, int channel = 0) {
    std::string packet = rtp(sequence++, timestamp, true, nal, type);
    if (udp()) return client->rtp(bytes(packet), packet.size(), now);
    std::string framed = "$";
    framed += static_cast<char>(channel);
    framed += static_cast<char>(packet.size() >> 8);
    framed += static_cast<char>(packet.size());
    give(framed + packet);
  }
  bool overUdp = false;
  bool udp() const { return overUdp; }
  void pass(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 100) {
      now += 100;
      client->tick(now);
      talk();
    }
  }
  std::string conversation() const {
    std::string all;
    for (const std::string& m : methods) all += m + " ";
    return all;
  }
};

const std::string kKey = slice(5, true, "KEY"), kNext = slice(1, true, "NEXT");

void test_from_options_to_the_first_pictures() {
  Session s;
  s.start();
  TEST_ASSERT_EQUAL_STRING("OPTIONS DESCRIBE SETUP PLAY ", s.conversation().c_str());
  TEST_ASSERT_TRUE(contains(s.request, "PLAY rtsp://10.0.0.5/live/ RTSP/1.0\r\n"));
  TEST_ASSERT_TRUE(contains(s.request, "Session: 777\r\n"));
  s.picture(0, kKey);
  s.picture(3600, kNext);
  TEST_ASSERT_TRUE(s.client->begun());
  TEST_ASSERT_EQUAL_STRING("video/mp4; codecs=\"avc1.42c028\"", s.out.type.c_str());
  TEST_ASSERT_EQUAL_STRING("ftyp", s.out.data.substr(4, 4).c_str());
  TEST_ASSERT_TRUE(contains(s.out.data, kKey));
  TEST_ASSERT_TRUE(contains(s.out.data, kNext));
  TEST_ASSERT_EQUAL(2, s.client->pictures());
  TEST_ASSERT_EQUAL_STRING(
      "OPTIONS 200, server: Test Camera\nDESCRIBE 200, H.264, packetization mode 1, parameter sets given\n"
      "SETUP over TCP 200\nPLAY 200\navc1.42c028 1920x1080, first key picture after 0 ms\n",
      s.out.lines.c_str());
  std::string end = s.client->teardown();
  TEST_ASSERT_TRUE(contains(end, "TEARDOWN rtsp://10.0.0.5/live/ RTSP/1.0\r\n"));
  TEST_ASSERT_TRUE(contains(end, "Session: 777\r\n"));
  TEST_ASSERT_EQUAL_STRING("", s.client->teardown().c_str());
}

void test_a_login_is_sent_only_when_asked_and_never_logged() {
  Session s("rtsp://10.0.0.5/live", "cat", "whiskers");
  s.answer = [&](const std::string& method) -> std::string {
    if (method != "OPTIONS" && !contains(s.request, "Authorization: Digest username=\"cat\"")) {
      return "401 Unauthorized\r\nWWW-Authenticate: Digest realm=\"cat 10.0.0.5\", nonce=\"secretnonce\"\r\n"
             "WWW-Authenticate: Basic realm=\"x\"\r\n\r\n";
    }
    return s.usual(method);
  };
  s.start();
  TEST_ASSERT_EQUAL_STRING("OPTIONS DESCRIBE DESCRIBE SETUP PLAY ", s.conversation().c_str());
  TEST_ASSERT_TRUE(contains(s.out.lines, "DESCRIBE 401, login asked for: Digest\n"));
  for (const char* secret : {"whiskers", "secretnonce", "10.0.0.5", "cat ", "realm", "777"}) {
    TEST_ASSERT_FALSE_MESSAGE(contains(s.out.lines, secret), secret);
  }
}

void test_a_refused_login_ends_at_once() {
  for (const char* user : {"cat", ""}) {
    Session s("rtsp://10.0.0.5/live", user, user[0] ? "wrong" : "");
    s.answer = [&](const std::string&) { return std::string("401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"x\"\r\n\r\n"); };
    s.start();
    TEST_ASSERT_EQUAL(RtspClient::End::Error, s.client->end());
    TEST_ASSERT_EQUAL(RelayError::Auth, s.client->error());
    TEST_ASSERT_LESS_OR_EQUAL(2, s.methods.size());
  }
}

void test_a_camera_that_hangs_up_after_asking_for_the_login() {
  Session s("rtsp://10.0.0.5/live", "cat", "whiskers");
  s.answer = [&](const std::string& method) -> std::string {
    if (method == "OPTIONS") return s.usual(method);
    if (contains(s.request, "Authorization")) return "";
    return "401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"x\"\r\n\r\n";
  };
  s.start();
  s.client->disconnected();
  TEST_ASSERT_EQUAL(RtspClient::End::Reconnect, s.client->end());
}

// Cameras lock an account after a few wrong logins.
void test_a_wrong_login_is_sent_once_to_a_camera_that_hangs_up_each_time() {
  Session s("rtsp://10.0.0.5/live", "cat", "wrong");
  auto refuse = [](Session& on) {
    on.answer = [&on](const std::string& method) -> std::string {
      if (method == "OPTIONS") return on.usual(method);
      return "401 Unauthorized\r\nWWW-Authenticate: Digest realm=\"x\", nonce=\"n\"\r\n\r\n";
    };
  };
  // The first connection ends right after the camera asked.
  s.client->start(s.now);
  s.answer = [&](const std::string& method) -> std::string {
    if (method == "OPTIONS") return s.usual(method);
    if (contains(s.request, "Authorization")) return "";
    return "401 Unauthorized\r\nWWW-Authenticate: Digest realm=\"x\", nonce=\"n\"\r\n\r\n";
  };
  s.talk();
  s.client->disconnected();
  TEST_ASSERT_EQUAL(RtspClient::End::Reconnect, s.client->end());
  // On the next one, an open OPTIONS proves nothing about the login.
  Session next("rtsp://10.0.0.5/live", "cat", "wrong");
  next.auth = s.auth.fork();
  refuse(next);
  next.start();
  TEST_ASSERT_EQUAL_STRING("OPTIONS DESCRIBE ", next.conversation().c_str());
  TEST_ASSERT_EQUAL(RtspClient::End::Error, next.client->end());
  TEST_ASSERT_EQUAL(RelayError::Auth, next.client->error());
  TEST_ASSERT_FALSE(next.auth.proven());
}

void test_udp_when_the_camera_refuses_tcp() {
  Session s;
  s.answer = [&](const std::string& method) {
    return method == "SETUP" ? std::string("461 Unsupported Transport\r\n\r\n") : s.usual(method);
  };
  s.start();
  TEST_ASSERT_EQUAL(RtspClient::End::UseUdp, s.client->end());
  TEST_ASSERT_TRUE(contains(s.out.lines, "SETUP over TCP 461\n"));

  Session ignores;  // says yes, but to UDP
  ignores.answer = [&](const std::string& method) {
    return method == "SETUP" ? std::string("200 OK\r\nSession: 1\r\nTransport: RTP/AVP;unicast;server_port=9-10\r\n\r\n")
                             : ignores.usual(method);
  };
  ignores.start();
  TEST_ASSERT_EQUAL(RtspClient::End::UseUdp, ignores.client->end());
}

void test_udp_when_nothing_comes_over_tcp() {
  Session s;
  s.start();
  s.pass(RtspClient::kSilentMs + 200);
  TEST_ASSERT_EQUAL(RtspClient::End::UseUdp, s.client->end());
}

void test_pictures_over_udp_with_reports() {
  Session s("rtsp://10.0.0.5/live", "", "", true);
  s.overUdp = true;
  s.answer = [&](const std::string& method) {
    if (method == "SETUP") {
      TEST_ASSERT_TRUE(contains(s.request, "Transport: RTP/AVP;unicast;client_port=50000-50001\r\n"));
      return std::string("200 OK\r\nSession: 5\r\nTransport: RTP/AVP;unicast;client_port=50000-50001;server_port=6970-6971\r\n\r\n");
    }
    return s.usual(method);
  };
  s.start();
  TEST_ASSERT_EQUAL(6971, s.client->reportPort());
  s.picture(0, kKey);
  s.pass(200);
  TEST_ASSERT_EQUAL(1, s.client->pictures());
  TEST_ASSERT_EQUAL(48, s.client->takeReport().size());
  s.pass(RtspClient::kStalledMs + 200);
  TEST_ASSERT_EQUAL(RtspClient::End::Closed, s.client->end());

  Session silent("rtsp://10.0.0.5/live", "", "", true);
  silent.answer = s.answer = [&](const std::string& method) {
    return method == "SETUP" ? std::string("200 OK\r\nSession: 5\r\n\r\n") : silent.usual(method);
  };
  silent.start();
  silent.pass(RtspClient::kSilentMs + 200);
  TEST_ASSERT_EQUAL(RelayError::Silent, silent.client->error());
}

void test_the_session_is_kept_alive() {
  Session s;
  bool announced = true;
  s.answer = [&](const std::string& method) -> std::string {
    if (method == "SETUP") return "200 OK\r\nSession: 777;timeout=20\r\nTransport: RTP/AVP/TCP;interleaved=0-1\r\n\r\n";
    if (method == "GET_PARAMETER" && !announced) return "501 Not Implemented\r\n\r\n";
    return s.usual(method);
  };
  s.start();
  s.methods.clear();
  auto run = [&](int seconds) {
    for (int i = 0; i < seconds; ++i) {
      s.picture(static_cast<uint32_t>(s.now) * 90, kKey);
      s.pass(1000);
    }
  };
  run(25);
  TEST_ASSERT_EQUAL_STRING("GET_PARAMETER GET_PARAMETER ", s.conversation().c_str());
  TEST_ASSERT_TRUE(contains(s.request, "Session: 777\r\n"));
  announced = false;  // said it could, then couldn't
  s.methods.clear();
  run(20);
  TEST_ASSERT_EQUAL_STRING("GET_PARAMETER OPTIONS ", s.conversation().c_str());
  // No answer to a keepalive is no problem; a forgotten session is.
  s.answer = [](const std::string&) { return std::string(); };
  run(15);
  TEST_ASSERT_EQUAL(RtspClient::End::None, s.client->end());
  s.answer = [](const std::string&) { return std::string("454 Session Not Found\r\n\r\n"); };
  run(15);
  TEST_ASSERT_EQUAL(RtspClient::End::Closed, s.client->end());
}

void test_descriptions_with_odd_addresses() {
  struct Case {
    const char* head;     // extra headers of the DESCRIBE answer
    const char* session;  // the session's a=control
    const char* track;    // the track's
    const char* setup;    // what SETUP and PLAY must ask for
    const char* play;
  };
  const Case cases[] = {
      // No Content-Base: the address asked for.
      {"", "*", "track1", "rtsp://10.0.0.5/live/track1", "rtsp://10.0.0.5/live"},
      {"Content-Base: rtsp://10.0.0.5:554/live/\r\n", "", "trackID=0", "rtsp://10.0.0.5:554/live/trackID=0", "rtsp://10.0.0.5:554/live/"},
      {"content-location: rtsp://10.0.0.5/x\r\n", "*", "track1", "rtsp://10.0.0.5/x/track1", "rtsp://10.0.0.5/x"},
      {"", "rtsp://10.0.0.5/abs/", "rtsp://10.0.0.5/abs/track1", "rtsp://10.0.0.5/abs/track1", "rtsp://10.0.0.5/abs/"},
      {"", "rtsp://10.0.0.5/abs/", "video", "rtsp://10.0.0.5/abs/video", "rtsp://10.0.0.5/abs/"},
      // Unusable ones are ignored.
      {"Content-Base: /live/\r\n", "a b", "", "rtsp://10.0.0.5/live", "rtsp://10.0.0.5/live"},
  };
  for (const Case& c : cases) {
    Session s;
    std::string setup, play;
    s.sdp = std::string("v=0\n") + (c.session[0] ? "a=control:" + std::string(c.session) + "\n" : "") +
            "m=video 0 RTP/AVP 96\na=rtpmap:96 H264/90000\n" + (c.track[0] ? "a=control:" + std::string(c.track) + "\n" : "");
    s.answer = [&](const std::string& method) {
      std::string url = s.request.substr(method.size() + 1);
      url = url.substr(0, url.find(" RTSP"));
      if (method == "SETUP") setup = url;
      if (method == "PLAY") play = url;
      if (method != "DESCRIBE") return s.usual(method);
      return std::string("200 OK\r\n") + c.head + "Content-Length: " + std::to_string(s.sdp.size()) + "\r\n\r\n" + s.sdp;
    };
    s.start();
    TEST_ASSERT_EQUAL_STRING(c.setup, setup.c_str());
    TEST_ASSERT_EQUAL_STRING(c.play, play.c_str());
  }
}

void test_second_tries_when_the_camera_refuses_an_address() {
  // SETUP refused under a wrong Content-Base, then PLAY for the whole session.
  Session s;
  s.answer = [&](const std::string& method) -> std::string {
    if (method == "DESCRIBE") {
      return "200 OK\r\nContent-Base: rtsp://192.168.0.1/wrong/\r\nContent-Length: " + std::to_string(s.sdp.size()) + "\r\n\r\n" + s.sdp;
    }
    if (method == "SETUP" && contains(s.request, "wrong")) return "404 Not Found\r\n\r\n";
    if (method == "PLAY" && !contains(s.request, "track1")) return "454 Session Not Found\r\n\r\n";
    return s.usual(method);
  };
  s.start();
  s.picture(0, kKey);
  TEST_ASSERT_TRUE(s.client->begun());
  TEST_ASSERT_EQUAL_STRING("OPTIONS DESCRIBE SETUP SETUP PLAY PLAY ", s.conversation().c_str());
}

void test_parameter_sets_that_come_late_or_in_band_only() {
  Session s;
  s.sdp = "v=0\r\nm=video 0 RTP/AVP 96\r\na=rtpmap:96 H264/90000\r\n";
  s.start();
  s.picture(0, kKey);
  TEST_ASSERT_FALSE(s.client->begun());
  s.picture(3600, kSps360);
  s.picture(3600, kPps);
  s.picture(7200, kKey);
  TEST_ASSERT_TRUE(s.client->begun());
  TEST_ASSERT_TRUE(contains(s.out.lines, "no parameter sets yet"));
  TEST_ASSERT_TRUE(contains(s.out.lines, "640x360"));
}

void test_new_parameter_sets_on_the_way() {
  Session s;
  s.start();
  s.picture(0, kKey);
  size_t before = s.out.data.size();
  s.picture(3600, fromHex("68ce0fc9"));  // another PPS, same codec: a new header
  s.picture(3600, kKey);
  TEST_ASSERT_EQUAL_STRING("ftyp", s.out.data.substr(before + 4, 4).c_str());
  s.picture(7200, kSps360);  // another codec string: the page starts over
  s.picture(7200, kKey);
  TEST_ASSERT_EQUAL(RtspClient::End::Closed, s.client->end());
}

void test_answers_without_cseq_and_a_missing_play_answer() {
  Session s;
  s.client->start(s.now);
  for (const char* method : {"OPTIONS", "DESCRIBE", "SETUP"}) {
    TEST_ASSERT_TRUE(contains(s.client->takeOutgoing(), method));
    s.give("RTSP/1.0 " + s.usual(method));
  }
  TEST_ASSERT_TRUE(contains(s.client->takeOutgoing(), "PLAY"));
  s.answer = [](const std::string&) { return std::string(); };
  for (int i = 0; i < 60; ++i) {
    s.picture(static_cast<uint32_t>(i) * 9000, kKey);
    s.pass(100);
  }
  TEST_ASSERT_EQUAL(RtspClient::End::None, s.client->end());
  TEST_ASSERT_EQUAL(60, s.client->pictures());
}

void test_pictures_on_another_channel_or_with_another_type() {
  Session s;
  s.start();
  s.picture(0, kKey, 96, 4);
  TEST_ASSERT_TRUE(s.client->begun());
  Session other;
  other.start();
  for (int i = 0; i < 40; ++i) other.picture(static_cast<uint32_t>(i) * 3600, kKey, 97);
  TEST_ASSERT_TRUE(other.client->begun());
}

void test_a_request_from_the_camera_is_answered() {
  Session s;
  s.start();
  s.give("OPTIONS * RTSP/1.0\r\nCSeq: 31\r\n\r\n");
  TEST_ASSERT_EQUAL_STRING("RTSP/1.0 200 OK\r\nCSeq: 31\r\n\r\n", s.client->takeOutgoing().c_str());
}

void test_what_the_owner_is_told_when_it_cannot_work() {
  auto ends = [](const std::string& sdp, const char* status = nullptr) {
    Session s;
    s.sdp = sdp;
    if (status) {
      s.answer = [&](const std::string& method) { return method == "DESCRIBE" ? status + std::string("\r\n\r\n") : s.usual(method); };
    }
    s.start();
    TEST_ASSERT_EQUAL(RtspClient::End::Error, s.client->end());
    return s.client->error();
  };
  TEST_ASSERT_EQUAL(RelayError::H265, ends("v=0\r\nm=video 0 RTP/AVP 98\r\na=rtpmap:98 H265/90000\r\n"));
  TEST_ASSERT_EQUAL(RelayError::Codec, ends("v=0\r\nm=video 0 RTP/AVP 98\r\na=rtpmap:98 MP4V-ES/90000\r\n"));
  TEST_ASSERT_EQUAL(RelayError::Codec, ends("v=0\r\nm=audio 0 RTP/AVP 0\r\n"));
  TEST_ASSERT_EQUAL(RelayError::BadResponse, ends("", "404 Not Found"));
  TEST_ASSERT_EQUAL(RelayError::Auth, ends("", "403 Forbidden"));

  Session noKey;
  noKey.start();
  for (int i = 0; i < 200 && noKey.client->end() == RtspClient::End::None; ++i) {
    noKey.picture(static_cast<uint32_t>(i) * 9000, kNext);
    noKey.pass(100);
  }
  TEST_ASSERT_EQUAL(RelayError::Silent, noKey.client->error());
  TEST_ASSERT_TRUE(contains(noKey.out.lines, "no key picture in "));

  Session large;
  large.start();
  std::string half = std::string("\x7c\x85", 2) + std::string(15000, '\x88'), rest = std::string("\x7c\x45", 2) + std::string(15000, 'x');
  for (int i = 0; i < 200 && large.client->end() == RtspClient::End::None; ++i) {
    large.picture(static_cast<uint32_t>(i) * 9000, half);
    large.picture(static_cast<uint32_t>(i) * 9000, rest);
    large.pass(100);
  }
  TEST_ASSERT_EQUAL(RelayError::TooLarge, large.client->error());

  Session mute;
  mute.answer = [](const std::string&) { return std::string(); };
  mute.start();
  mute.pass(RtspClient::kAnswerMs + 200);
  TEST_ASSERT_EQUAL(RelayError::Unreachable, mute.client->error());
}

void test_a_redirection_is_followed_on_the_same_camera_only() {
  for (bool same : {true, false}) {
    Session s;
    s.answer = [&](const std::string& method) -> std::string {
      if (method == "DESCRIBE" && !contains(s.request, "/new")) {
        return std::string("302 Moved\r\nLocation: rtsp://") + (same ? "10.0.0.5" : "10.0.0.6") + "/new\r\n\r\n";
      }
      return s.usual(method);
    };
    s.start();
    TEST_ASSERT_EQUAL(same ? RtspClient::End::None : RtspClient::End::Error, s.client->end());
  }
}

void test_jpeg_pictures_come_as_a_multipart_stream() {
  Session s;
  s.sdp = "v=0\r\nm=video 0 RTP/AVP 26\r\na=control:track1\r\n";
  s.start();
  s.picture(0, std::string("\0\0\0\0\1\x32\x50\x3c", 8) + "scan", 26);
  TEST_ASSERT_EQUAL_STRING("multipart/x-mixed-replace; boundary=picture", s.out.type.c_str());
  TEST_ASSERT_TRUE(contains(s.out.data, "--picture\r\nContent-Type: image/jpeg\r\nContent-Length: "));
  TEST_ASSERT_TRUE(contains(s.out.lines, "JPEG 640x480"));
}

void test_the_end_of_the_stream() {
  Session s;
  s.start();
  s.picture(0, kKey);
  s.out.room = false;
  s.picture(3600, kNext);
  TEST_ASSERT_EQUAL(1, s.client->dropped());
  s.give(std::string("$\1\0\x08\x81\xcb\0\1SSRC", 12));
  TEST_ASSERT_EQUAL(RtspClient::End::Closed, s.client->end());
  TEST_ASSERT_EQUAL_STRING("camera ended the stream", s.client->reason());
}

// --- Slow phones and the log ----------------------------------------------------------

void test_a_slow_phone_skips_to_the_next_key_picture() {
  PictureGate gate;
  TEST_ASSERT_FALSE(gate.admit(10, false, 0, 1000, 0));  // starts with a key one
  TEST_ASSERT_TRUE(gate.admit(10, true, 0, 1000, 0));
  TEST_ASSERT_TRUE(gate.admit(10, false, 0, 1000, 10));
  TEST_ASSERT_FALSE(gate.admit(2000, false, 0, 1000, 20));  // no room
  TEST_ASSERT_FALSE(gate.admit(10, false, 0, 1000, 30));
  TEST_ASSERT_TRUE(gate.admit(10, true, 0, 1000, 40));
  // Room left, but the phone falls behind.
  const size_t queued = PictureGate::kCaughtUpBytes + 1;
  TEST_ASSERT_TRUE(gate.admit(10, false, queued, 100000, 1000));
  TEST_ASSERT_FALSE(gate.admit(10, false, queued, 100000, 41 + PictureGate::kMaxBehindMs));
  TEST_ASSERT_FALSE(gate.admit(10, true, queued, 100000, 42 + PictureGate::kMaxBehindMs));
  TEST_ASSERT_TRUE(gate.admit(10, true, 0, 100000, 5000));
}

void test_the_log_says_things_once() {
  StageLog log;
  unsigned skipped = 0;
  TEST_ASSERT_TRUE(log.fresh(StageLog::Setup, "TCP 461", 0, skipped));
  TEST_ASSERT_TRUE(log.fresh(StageLog::Setup, "UDP 200", 10, skipped));
  for (uint32_t t = 0; t < 100; ++t) {
    TEST_ASSERT_FALSE(log.fresh(StageLog::Setup, "TCP 461", 1000 + 5000 * t, skipped));
    TEST_ASSERT_FALSE(log.fresh(StageLog::Setup, "UDP 200", 1000 + 5000 * t, skipped));
  }
  TEST_ASSERT_TRUE(log.fresh(StageLog::Play, "TCP 461", 20, skipped));  // another stage
  TEST_ASSERT_TRUE(log.fresh(StageLog::Setup, "TCP 461", StageLog::kRepeatMs, skipped));
  TEST_ASSERT_EQUAL(100, skipped);
  log.clear();
  TEST_ASSERT_TRUE(log.fresh(StageLog::Setup, "TCP 461", StageLog::kRepeatMs + 1, skipped));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_from_options_to_the_first_pictures);
  RUN_TEST(test_a_login_is_sent_only_when_asked_and_never_logged);
  RUN_TEST(test_a_refused_login_ends_at_once);
  RUN_TEST(test_a_camera_that_hangs_up_after_asking_for_the_login);
  RUN_TEST(test_a_wrong_login_is_sent_once_to_a_camera_that_hangs_up_each_time);
  RUN_TEST(test_udp_when_the_camera_refuses_tcp);
  RUN_TEST(test_udp_when_nothing_comes_over_tcp);
  RUN_TEST(test_pictures_over_udp_with_reports);
  RUN_TEST(test_the_session_is_kept_alive);
  RUN_TEST(test_descriptions_with_odd_addresses);
  RUN_TEST(test_second_tries_when_the_camera_refuses_an_address);
  RUN_TEST(test_parameter_sets_that_come_late_or_in_band_only);
  RUN_TEST(test_new_parameter_sets_on_the_way);
  RUN_TEST(test_answers_without_cseq_and_a_missing_play_answer);
  RUN_TEST(test_pictures_on_another_channel_or_with_another_type);
  RUN_TEST(test_a_request_from_the_camera_is_answered);
  RUN_TEST(test_what_the_owner_is_told_when_it_cannot_work);
  RUN_TEST(test_a_redirection_is_followed_on_the_same_camera_only);
  RUN_TEST(test_jpeg_pictures_come_as_a_multipart_stream);
  RUN_TEST(test_the_end_of_the_stream);
  RUN_TEST(test_a_slow_phone_skips_to_the_next_key_picture);
  RUN_TEST(test_the_log_says_things_once);
  return UNITY_END();
}
