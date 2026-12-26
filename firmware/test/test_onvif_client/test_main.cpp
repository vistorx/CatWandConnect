#include <camera/http_auth.h>
// The camera answers below are synthetic: written from the ONVIF, SOAP and
// HTTP specifications to cover their variants, not captured from real cameras.

#include <onvif/client.h>
#include <onvif/http.h>
#include <onvif/state.h>
#include <unity.h>

#include <functional>
#include <string>
#include <vector>

using namespace onvif;

void setUp() {}
void tearDown() {}

// --- HTTP answers ----------------------------------------------------------------

struct Read {
  bool ok;
  HttpResponse response;
  std::string body;
  bool doneEarly;
};

Read read(const std::string& raw, size_t piece = 7, bool headOnly = false, size_t capacity = 64) {
  std::vector<char> buffer(capacity);
  ResponseReader reader(buffer.data(), capacity, headOnly);
  bool done = false;
  for (size_t at = 0; at < raw.size() && !done; at += piece) done = reader.feed(raw.data() + at, std::min(piece, raw.size() - at));
  Read out{reader.finish(), reader.response(), "", done};
  out.body = std::string(out.response.body);
  out.response.body = {};
  return out;
}

void test_http_with_a_length() {
  Read r = read("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nDate: Sat, 26 Dec 2026 03:04:05 GMT\r\ncontent-type: text/xml\r\n\r\nhellomore");
  TEST_ASSERT_TRUE(r.ok);
  TEST_ASSERT_TRUE(r.doneEarly);
  TEST_ASSERT_EQUAL(200, r.response.status);
  TEST_ASSERT_EQUAL_STRING("hello", r.body.c_str());
  TEST_ASSERT_EQUAL_STRING("text/xml", r.response.contentType.c_str());
  TEST_ASSERT_EQUAL_STRING("Sat, 26 Dec 2026 03:04:05 GMT", r.response.date.c_str());
}

void test_http_in_chunks() {
  for (size_t piece : {1, 3, 1000}) {
    Read r = read("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nhell\r\n2;x=y\r\no!\r\n0\r\n\r\n", piece);
    TEST_ASSERT_TRUE(r.ok && r.doneEarly);
    TEST_ASSERT_EQUAL_STRING("hello!", r.body.c_str());
  }
}

void test_http_until_the_camera_closes() {
  Read r = read("HTTP/1.0 200 OK\r\nServer: x\r\n\r\nhello");
  TEST_ASSERT_TRUE(r.ok);
  TEST_ASSERT_FALSE(r.doneEarly);
  TEST_ASSERT_EQUAL_STRING("hello", r.body.c_str());
  // Kept open without a length: done at the end of the envelope.
  r = read("HTTP/1.1 200 OK\r\n\r\n<s:Envelope></s:Envelope>\n");
  TEST_ASSERT_TRUE(r.ok && r.doneEarly);
}

void test_http_interim_answer_is_skipped() {
  Read r = read("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok");
  TEST_ASSERT_EQUAL(200, r.response.status);
  TEST_ASSERT_EQUAL_STRING("ok", r.body.c_str());
  // However many: read one after the other, not one inside the other.
  std::string many;
  for (int i = 0; i < 100000; ++i) many += "HTTP/1. 100\r\n\r\n";
  r = read(many + "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok");
  TEST_ASSERT_EQUAL(200, r.response.status);
}

void test_http_picks_the_digest_challenge() {
  Read r = read("HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"a\"\r\nWww-Authenticate: Digest realm=\"b\", nonce=\"c\"\r\nContent-Length: 0\r\n\r\n");
  TEST_ASSERT_TRUE(r.ok && r.doneEarly);
  TEST_ASSERT_EQUAL_STRING("Digest realm=\"b\", nonce=\"c\"", r.response.challenge.c_str());
}

void test_http_is_bounded() {
  Read r = read("HTTP/1.1 200 OK\r\n\r\n" + std::string(100000, 'x'));
  TEST_ASSERT_TRUE(r.ok && r.doneEarly);
  TEST_ASSERT_EQUAL(64, r.body.size());
  TEST_ASSERT_FALSE(read("HTTP/1.1 200 OK\r\nX: " + std::string(100000, 'x')).ok);
  TEST_ASSERT_FALSE(read("").ok);
  TEST_ASSERT_FALSE(read("RTSP/1.0 200 OK\r\n\r\n").ok);
  TEST_ASSERT_FALSE(read("HTTP/1.1 200 OK\r\nContent-Le").ok);
  TEST_ASSERT_FALSE(read("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n").ok);
  TEST_ASSERT_TRUE(read("HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\n\r\n", 7, true).doneEarly);
}

void test_http_requests() {
  camera::Target target{"192.168.1.50", 2020, "/onvif/device_service"};
  std::string post = postText(target, "<x/>", "Digest y");
  TEST_ASSERT_EQUAL_STRING(
      "POST /onvif/device_service HTTP/1.1\r\nHost: 192.168.1.50:2020\r\nUser-Agent: CatWandConnect\r\n"
      "Content-Type: application/soap+xml; charset=utf-8\r\nContent-Length: 4\r\nAuthorization: Digest y\r\nConnection: close\r\n\r\n<x/>",
      post.c_str());
  TEST_ASSERT_TRUE(postText(target, "<x/>", "").find("Authorization") == std::string::npos);
}

// --- A synthetic camera ----------------------------------------------------------

std::string between(const std::string& text, const std::string& from, const std::string& to) {
  size_t start = text.find(from);
  if (start == std::string::npos) return "";
  start += from.size();
  return text.substr(start, text.find(to, start) - start);
}

struct FakeProfile {
  std::string token, name, codec, width, height, fps, stream, snapshot;
};

struct FakeCamera : Transport {
  // What this camera does.
  std::string prefix = "SOAP-ENV:";
  bool soap11 = false;
  bool needsLogin = true;
  bool clockNeedsLogin = false;
  bool sendsDate = false;
  bool wsLogin = true;      // checks WS-UsernameToken
  bool httpLogin = false;   // asks for HTTP Digest
  bool hasServices = true, hasCapabilities = true, hasMedia2 = false;
  bool snapshotOpen = false;
  uint16_t mediaPort = 80;  // where its media service really is
  std::string mediaAddress = "http://0.0.0.0/onvif/media";
  std::string media2Address = "http://0.0.0.0/onvif/media2";
  std::vector<FakeProfile> profiles = {
      {"p1", "mainStream", "H264", "2560", "1440", "20", "rtsp://admin:pw@10.0.0.9:554/main?a=1&amp;b=2", "http://0.0.0.0/snap?ch=1"},
      {"p2", "subStream", "H264", "640", "360", "15", "rtsp://10.0.0.9:554/sub", "http://0.0.0.0/snap?ch=2"},
  };
  std::vector<FakeProfile> profiles2;
  std::string user = "owner", password = "s3cret";

  // What it saw.
  std::vector<std::string> asked;
  int refused = 0;
  std::string lastCreated;
  std::string body;

  Failure answer(int status, const std::string& content, HttpResponse& response) {
    body = "<?xml version=\"1.0\"?><" + prefix + "Envelope><" + prefix + "Header/><" + prefix + "Body>" + content + "</" + prefix + "Body></" + prefix + "Envelope>";
    response = HttpResponse{};
    response.status = status;
    response.contentType = "application/soap+xml";
    if (sendsDate) response.date = "Sat, 26 Dec 2026 03:04:05 GMT";
    response.body = body;
    return Failure::None;
  }

  Failure fault(const std::string& code, HttpResponse& response) {
    if (soap11) {
      return answer(500, "<" + prefix + "Fault><faultcode>ter:" + code + "</faultcode><faultstring>no</faultstring></" + prefix + "Fault>", response);
    }
    return answer(400, "<" + prefix + "Fault><" + prefix + "Code><" + prefix + "Value>x:Sender</" + prefix + "Value><" + prefix + "Subcode><" + prefix +
                  "Value>ter:" + code + "</" + prefix + "Value></" + prefix + "Subcode></" + prefix + "Code></" + prefix + "Fault>", response);
  }

  bool loginOk(const std::string& request) {
    if (httpLogin) return request.find("Authorization: Digest answer-for-" + user + "-" + password) != std::string::npos;
    if (!wsLogin) return true;
    lastCreated = between(request, "wssecurity-utility-1.0.xsd\">", "</Created>");
    std::string digest = between(request, "#PasswordDigest\">", "<");
    std::string nonce64 = between(request, "#Base64Binary\">", "<");
    // Decoded here, on its own, to recompute the digest.
    std::string nonce;
    uint32_t bits = 0;
    int count = 0;
    for (char c : nonce64) {
      const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
      size_t value = alphabet.find(c);
      if (value == std::string::npos) break;
      bits = bits << 6 | static_cast<uint32_t>(value);
      count += 6;
      if (count >= 8) nonce += static_cast<char>(bits >> (count -= 8) & 255);
    }
    return nonce.size() == 16 && between(request, "<Username>", "<") == user && digest == passwordDigest(nonce, lastCreated, password);
  }

  Failure exchange(const camera::Target& target, const std::string& request, bool, HttpResponse& response) override {
    TEST_ASSERT_EQUAL_STRING("192.168.1.50", target.host.c_str());  // never anywhere else
    if (request.compare(0, 4, "GET ") == 0) {
      asked.push_back("GET");
      TEST_ASSERT_TRUE(request.find("Authorization") == std::string::npos);
      response = HttpResponse{};
      response.status = snapshotOpen ? 200 : 401;
      response.contentType = snapshotOpen ? "image/jpeg" : "text/html";
      return Failure::None;
    }
    std::string action = between(between(request, "<e:Body>", ">"), "<", " ");
    asked.push_back(action);
    const bool device = target.path == "/onvif/device_service";
    if (!device && target.port != mediaPort) return Failure::NoConnection;
    const bool login = action == "GetSystemDateAndTime" ? clockNeedsLogin : needsLogin && action != "GetServices" && action != "GetCapabilities";
    const bool given = request.find("<Security") != std::string::npos || request.find("Authorization") != std::string::npos;
    if (login || (needsLogin && given)) {
      if (!loginOk(request)) {
        if (given) ++refused;
        if (httpLogin) {
          answer(401, "", response);
          response.challenge = "Digest realm=\"r\", nonce=\"n\"";
          return Failure::None;
        }
        return fault("NotAuthorized", response);
      }
    }
    if (action == "GetSystemDateAndTime") {
      return answer(200, "<R><UTCDateTime><Time><Hour>3</Hour><Minute>4</Minute><Second>5</Second></Time><Date><Year>2026</Year><Month>12</Month>"
                         "<Day>26</Day></Date></UTCDateTime></R>", response);
    }
    if (action == "GetServices") {
      if (!hasServices) return fault("ActionNotSupported", response);
      std::string list = "<t:Service><t:Namespace>http://www.onvif.org/ver10/media/wsdl</t:Namespace><t:XAddr>" + mediaAddress + "</t:XAddr></t:Service>";
      if (hasMedia2) list += "<t:Service><t:Namespace>http://www.onvif.org/ver20/media/wsdl</t:Namespace><t:XAddr>" + media2Address + "</t:XAddr></t:Service>";
      return answer(200, "<t:GetServicesResponse>" + list + "</t:GetServicesResponse>", response);
    }
    if (action == "GetCapabilities") {
      if (!hasCapabilities) return fault("ActionNotSupported", response);
      return answer(200, "<Capabilities><Media><XAddr>" + mediaAddress + "</XAddr></Media></Capabilities>", response);
    }
    const bool media2 = request.find("ver20/media") != std::string::npos;
    const std::vector<FakeProfile>& list = media2 ? profiles2 : profiles;
    if (action == "GetProfiles") {
      std::string out;
      for (const FakeProfile& p : list) {
        const std::string encoder = media2 ? "VideoEncoder" : "VideoEncoderConfiguration";
        out += "<Profiles token=\"" + p.token + "\"><Name>" + p.name + "</Name><" + encoder + "><Encoding>" + p.codec + "</Encoding><Resolution><Width>" +
               p.width + "</Width><Height>" + p.height + "</Height></Resolution><RateControl><FrameRateLimit>" + p.fps +
               "</FrameRateLimit></RateControl></" + encoder + "></Profiles>";
      }
      return answer(200, out, response);
    }
    const std::string token = between(request, "<ProfileToken>", "<");
    for (const FakeProfile& p : list) {
      if (p.token != token) continue;
      const std::string& uri = action == "GetStreamUri" ? p.stream : p.snapshot;
      if (uri.empty()) return fault("ActionNotSupported", response);
      return answer(200, "<MediaUri><Uri>" + uri + "</Uri></MediaUri>", response);
    }
    return fault("NoProfile", response);
  }
};

struct Session {
  FakeCamera camera;
  Login login{"owner", "s3cret"};
  std::vector<std::string> log;
  std::vector<Stream> streams;
  int64_t robotClock = 0;
  Authorizer authorize;
  int steps = 1000;  // exchanges before the time is up

  ReadError run() {
    uint32_t now = 1000, seed = 1;
    Tools tools{camera, [&] { return now += 100; }, [&] { return seed = seed * 1103515245 + 12345; },
                [&](const std::string& line) { log.push_back(line); }, [&] { return int(camera.asked.size()) >= steps; }, robotClock, authorize};
    ReadError error = readCamera({"192.168.1.50", 80, "/onvif/device_service"}, login, tools, streams);
    checkLog();
    return error;
  }

  bool logged(const std::string& text) const {
    for (const std::string& line : log) {
      if (line.find(text) != std::string::npos) return true;
    }
    return false;
  }

  // Short enough for the 200-line log, and nothing personal in it.
  void checkLog() {
    TEST_ASSERT_TRUE(log.size() <= 12);
    for (const std::string& line : log) {
      TEST_ASSERT_TRUE_MESSAGE(line.size() < 160, line.c_str());
      for (const char* secret : {"192.168", "10.0.0", "0.0.0", "owner", "s3cret", "admin", "Stream", "p1", "://", "/onvif", "/snap", "Digest r", "nonce"}) {
        TEST_ASSERT_TRUE_MESSAGE(line.find(secret) == std::string::npos, line.c_str());
      }
    }
  }
};

#define ASSERT_READ(session, expected) TEST_ASSERT_EQUAL_STRING(readErrorName(expected), readErrorName((session).run()))

void test_a_usual_camera() {
  Session s;
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_EQUAL(2, s.streams.size());
  TEST_ASSERT_EQUAL_STRING("mainStream", s.streams[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("rtsp://192.168.1.50/main?a=1&b=2", s.streams[0].address.c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/snap?ch=2", s.streams[1].snapshot.c_str());
  TEST_ASSERT_TRUE(s.streams[1].snapshotLogin);
  TEST_ASSERT_FALSE(s.streams[0].recommended);
  TEST_ASSERT_TRUE(s.streams[1].recommended);
  TEST_ASSERT_EQUAL_STRING("2026-12-26T03:04", s.camera.lastCreated.substr(0, 16).c_str());  // the camera's own clock
  TEST_ASSERT_TRUE(s.logged("clock: http 200"));
  TEST_ASSERT_TRUE(s.logged("profiles: http 200, 2: h264 2560x1440@20, h264 640x360@15"));
}

void test_the_clock_offset_is_logged() {
  Session s;
  s.robotClock = 1798254245 - 3600;
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_TRUE(s.logged("camera +3600 s"));
}

void test_a_wrong_login_is_not_repeated() {
  Session s;
  s.login.password = "wrong";
  ASSERT_READ(s, ReadError::Auth);
  TEST_ASSERT_EQUAL(1, s.camera.refused);
  TEST_ASSERT_TRUE(s.logged("NotAuthorized"));
}

void test_a_missing_login() {
  Session s;
  s.login = {};
  ASSERT_READ(s, ReadError::Auth);
  s.camera.needsLogin = false;
  s.camera.snapshotOpen = true;
  s.streams.clear();
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_FALSE(s.streams[0].snapshotLogin);
}

void test_soap_11_answers_and_other_prefixes() {
  for (const char* prefix : {"", "s:", "env:", "SOAP-ENV:"}) {
    Session s;
    s.camera.prefix = prefix;
    s.camera.soap11 = true;
    ASSERT_READ(s, ReadError::None);
    Session wrong;
    wrong.camera.prefix = prefix;
    wrong.camera.soap11 = true;
    wrong.login.password = "wrong";
    ASSERT_READ(wrong, ReadError::Auth);
  }
}

void test_only_capabilities_or_only_services() {
  Session capabilities;
  capabilities.camera.hasServices = false;
  ASSERT_READ(capabilities, ReadError::None);
  TEST_ASSERT_EQUAL(2, capabilities.streams.size());
  TEST_ASSERT_TRUE(capabilities.logged("services: http 400 ActionNotSupported"));
  Session services;
  services.camera.hasCapabilities = false;
  ASSERT_READ(services, ReadError::None);
  // Neither: the media requests go to the device service.
  Session neither;
  neither.camera.hasServices = neither.camera.hasCapabilities = false;
  ASSERT_READ(neither, ReadError::None);
  TEST_ASSERT_EQUAL(2, neither.streams.size());
}

void test_the_media_service_on_another_port() {
  Session s;
  s.camera.mediaPort = 8899;
  s.camera.mediaAddress = "http://10.0.0.9:8899/media";
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_EQUAL(2, s.streams.size());
  TEST_ASSERT_TRUE(s.logged("other port"));
  // A port that doesn't answer: the device service's is tried.
  Session wrong;
  wrong.camera.mediaAddress = "http://10.0.0.9:8899/media";
  ASSERT_READ(wrong, ReadError::None);
  TEST_ASSERT_EQUAL(2, wrong.streams.size());
}

void test_a_clock_that_wants_a_login() {
  // The HTTP date of the refusal gives the time.
  Session date;
  date.camera.clockNeedsLogin = date.camera.sendsDate = true;
  ASSERT_READ(date, ReadError::None);
  TEST_ASSERT_EQUAL_STRING("2026-12-26T03:04", date.camera.lastCreated.substr(0, 16).c_str());
  TEST_ASSERT_TRUE(date.logged("time from http"));
  // Without one, the Robot clock.
  Session robot;
  robot.camera.clockNeedsLogin = true;
  robot.robotClock = 1709251199;
  ASSERT_READ(robot, ReadError::None);
  TEST_ASSERT_EQUAL_STRING("2024-0", robot.camera.lastCreated.substr(0, 6).c_str());
  TEST_ASSERT_TRUE(robot.logged("time from the robot"));
  // Without any, it still tries.
  Session none;
  none.camera.clockNeedsLogin = true;
  ASSERT_READ(none, ReadError::None);
  TEST_ASSERT_TRUE(none.logged("no time"));
}

void test_a_camera_that_wants_http_digest() {
  Session s;
  s.camera.httpLogin = s.camera.clockNeedsLogin = true;
  s.authorize = [](const std::string& challenge, const std::string& method, const std::string& path, const Login& login) {
    TEST_ASSERT_EQUAL_STRING("Digest realm=\"r\", nonce=\"n\"", challenge.c_str());
    TEST_ASSERT_EQUAL_STRING("POST", method.c_str());
    TEST_ASSERT_EQUAL_CHAR('/', path[0]);
    return "Digest answer-for-" + login.user + "-" + login.password;
  };
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_EQUAL(2, s.streams.size());
  TEST_ASSERT_TRUE(s.logged("http login"));
  // Not known how to answer: said in the log.
  Session unable;
  unable.camera.httpLogin = true;
  ASSERT_READ(unable, ReadError::Auth);
  TEST_ASSERT_TRUE(unable.logged("wants an http login"));
}

void test_the_robots_http_login() {
  uint32_t n = 0;
  Authorizer authorize = httpAuthorizer([&n] { return ++n; });
  const Login login{"owner", "s3cret"};
  const std::string ha1 = camera::md5Hex("owner:r:s3cret");
  const std::string ha2 = camera::md5Hex("POST:/onvif/media");
  // Without qop, then with it. The value only, on one line.
  std::string plain = authorize("Digest realm=\"r\", nonce=\"n\"", "POST", "/onvif/media", login);
  TEST_ASSERT_EQUAL(0, plain.find("Digest "));
  TEST_ASSERT_TRUE(plain.find("response=\"" + camera::md5Hex(ha1 + ":n:" + ha2) + "\"") != std::string::npos);
  TEST_ASSERT_TRUE(plain.find("uri=\"/onvif/media\"") != std::string::npos);
  TEST_ASSERT_TRUE(plain.find_first_of("\r\n") == std::string::npos);
  std::string qop = authorize("Digest realm=\"r\", nonce=\"n\", qop=\"auth\"", "POST", "/onvif/media", login);
  const std::string cnonce = between(qop, "cnonce=\"", "\"");
  TEST_ASSERT_EQUAL(16, cnonce.size());
  TEST_ASSERT_TRUE(qop.find(camera::md5Hex(ha1 + ":n:00000001:" + cnonce + ":auth:" + ha2)) != std::string::npos);
  // Never the password in clear; nothing for a scheme it can't do.
  TEST_ASSERT_EQUAL_STRING("", authorize("Basic realm=\"r\"", "POST", "/", login).c_str());
  TEST_ASSERT_EQUAL_STRING("", authorize("Digest realm=\"r\", nonce=\"n\", algorithm=SHA-256", "POST", "/", login).c_str());
}

void test_no_snapshot_address() {
  Session s;
  for (FakeProfile& p : s.camera.profiles) p.snapshot.clear();
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_EQUAL_STRING("", s.streams[0].snapshot.c_str());
  TEST_ASSERT_TRUE(s.logged("addresses: 2 of 2 streams, 0 snapshots"));
}

void test_missing_optional_elements() {
  Session s;
  s.camera.profiles = {{"p1", "", "H264", "", "", "", "rtsp://c/1", ""}};
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_EQUAL(0, s.streams[0].height);
  TEST_ASSERT_TRUE(s.streams[0].recommended);
}

void test_the_second_media_service_tells_the_real_codec() {
  Session s;
  s.camera.hasMedia2 = true;
  s.camera.profiles2 = {{"p1", "mainStream", "H265", "2560", "1440", "20", "", ""}, {"p3", "third", "H265", "1280", "720", "10", "", ""}};
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_EQUAL(3, s.streams.size());
  TEST_ASSERT_TRUE(s.streams[0].codec == Codec::H265);
  TEST_ASSERT_TRUE(s.streams[1].codec == Codec::H264);
  TEST_ASSERT_TRUE(s.streams[2].codec == Codec::H265);
  TEST_ASSERT_TRUE(s.streams[1].recommended);
  // Only the second one: its addresses are asked there.
  Session only;
  only.camera.hasMedia2 = true;
  only.camera.profiles2 = only.camera.profiles;
  only.camera.profiles.clear();
  ASSERT_READ(only, ReadError::None);
  TEST_ASSERT_EQUAL_STRING("rtsp://192.168.1.50/sub", only.streams[1].address.c_str());
}

void test_h265_only() {
  Session s;
  for (FakeProfile& p : s.camera.profiles) p.codec = "H265";
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_FALSE(s.streams[0].playable());
  TEST_ASSERT_FALSE(s.streams[0].recommended || s.streams[1].recommended);
}

void test_no_profile_and_no_camera() {
  Session s;
  s.camera.profiles.clear();
  ASSERT_READ(s, ReadError::NoStream);
  struct Dead : Transport {
    Failure exchange(const camera::Target&, const std::string&, bool, HttpResponse&) override { return Failure::NoConnection; }
  } dead;
  std::vector<std::string> log;
  Tools tools{dead, [] { return 0u; }, [] { return 0u; }, [&](const std::string& line) { log.push_back(line); }, [] { return false; }, 0, nullptr};
  std::vector<Stream> streams;
  TEST_ASSERT_TRUE(readCamera({"192.168.1.50", 80, "/"}, {}, tools, streams) == ReadError::Unreachable);
  TEST_ASSERT_EQUAL(1, log.size());
  TEST_ASSERT_FALSE(answersOnvif({"192.168.1.50", 80, "/"}, dead));
  FakeCamera camera;
  TEST_ASSERT_TRUE(answersOnvif({"192.168.1.50", 80, "/onvif/device_service"}, camera));
}

void test_a_web_page_is_no_camera() {
  struct Page : Transport {
    Failure exchange(const camera::Target&, const std::string&, bool, HttpResponse& response) override {
      response = HttpResponse{};
      response.status = 200;
      response.body = "<!DOCTYPE html><html><body>router</body></html>";
      return Failure::None;
    }
  } page;
  Tools tools{page, [] { return 0u; }, [] { return 0u; }, [](const std::string&) {}, [] { return false; }, 0, nullptr};
  std::vector<Stream> streams;
  TEST_ASSERT_TRUE(readCamera({"192.168.1.50", 80, "/"}, {}, tools, streams) == ReadError::BadAnswer);
  TEST_ASSERT_FALSE(answersOnvif({"192.168.1.50", 80, "/"}, page));
}

void test_out_of_time_keeps_what_was_read() {
  Session s;
  s.steps = 5;  // clock, services, profiles, and two addresses
  ASSERT_READ(s, ReadError::None);
  TEST_ASSERT_EQUAL(2, s.streams.size());
  TEST_ASSERT_TRUE(s.logged("out of time"));
}

Stream stream(Codec codec, int width, int height) {
  Stream s;
  s.codec = codec;
  s.width = width;
  s.height = height;
  s.address = "rtsp://c/";
  return s;
}

int recommended(std::vector<Stream> streams) {
  recommend(streams);
  int found = -1;
  for (size_t i = 0; i < streams.size(); ++i) {
    if (!streams[i].recommended) continue;
    TEST_ASSERT_EQUAL(-1, found);
    found = static_cast<int>(i);
  }
  return found;
}

void test_the_recommended_stream() {
  const Codec h264 = Codec::H264, h265 = Codec::H265, jpeg = Codec::Jpeg;
  TEST_ASSERT_EQUAL(1, recommended({stream(h264, 2560, 1440), stream(h264, 640, 360), stream(h264, 320, 180)}));
  TEST_ASSERT_EQUAL(1, recommended({stream(h264, 1920, 1080), stream(h264, 640, 352)}));  // about 360
  TEST_ASSERT_EQUAL(1, recommended({stream(h264, 1920, 1080), stream(h264, 360, 640)}));  // upright
  TEST_ASSERT_EQUAL(1, recommended({stream(h264, 176, 144), stream(h264, 352, 288)}));
  TEST_ASSERT_EQUAL(1, recommended({stream(h265, 640, 360), stream(h264, 1920, 1080), stream(jpeg, 640, 360)}));
  TEST_ASSERT_EQUAL(1, recommended({stream(h265, 640, 360), stream(jpeg, 640, 360)}));
  TEST_ASSERT_EQUAL(-1, recommended({stream(h265, 640, 360)}));
  TEST_ASSERT_EQUAL(-1, recommended({}));
  Stream noAddress = stream(h264, 640, 360);
  noAddress.address.clear();
  TEST_ASSERT_EQUAL(1, recommended({noAddress, stream(h264, 1920, 1080)}));
}

// --- What the API returns ----------------------------------------------------------

void test_the_state_as_json() {
  SearchState state;
  TEST_ASSERT_EQUAL_STRING("{\"state\":\"idle\",\"error\":null,\"cameras\":[],\"camera\":null}", stateJson(state).c_str());
  state.phase = SearchState::Phase::Done;
  FoundCamera camera;
  camera.service = {"192.168.1.50", 2020, "/onvif/device_service"};
  camera.name = "a\"<b>";
  camera.hardware = "C1";
  state.cameras.push_back(camera);
  state.readAddress = "192.168.1.50:2020";
  Stream s = stream(Codec::H264, 640, 360);
  s.name = "sub";
  s.fps = 15;
  s.recommended = true;
  state.streams.push_back(s);
  TEST_ASSERT_EQUAL_STRING(
      "{\"state\":\"done\",\"error\":null,\"cameras\":[{\"address\":\"192.168.1.50:2020\",\"name\":\"a\\\"<b>\",\"hardware\":\"C1\"}],"
      "\"camera\":{\"address\":\"192.168.1.50:2020\",\"streams\":[{\"name\":\"sub\",\"codec\":\"h264\",\"width\":640,\"height\":360,\"fps\":15,"
      "\"address\":\"rtsp://c/\",\"snapshot\":\"\",\"snapshotLogin\":true,\"loginInside\":false,\"playable\":true,\"recommended\":true}]}}",
      stateJson(state).c_str());
  state.phase = SearchState::Phase::Failed;
  state.error = "camera_auth";
  TEST_ASSERT_TRUE(stateJson(state).find("\"state\":\"error\",\"error\":\"camera_auth\"") != std::string::npos);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_http_with_a_length);
  RUN_TEST(test_http_in_chunks);
  RUN_TEST(test_http_until_the_camera_closes);
  RUN_TEST(test_http_interim_answer_is_skipped);
  RUN_TEST(test_http_picks_the_digest_challenge);
  RUN_TEST(test_http_is_bounded);
  RUN_TEST(test_http_requests);
  RUN_TEST(test_a_usual_camera);
  RUN_TEST(test_the_clock_offset_is_logged);
  RUN_TEST(test_a_wrong_login_is_not_repeated);
  RUN_TEST(test_a_missing_login);
  RUN_TEST(test_soap_11_answers_and_other_prefixes);
  RUN_TEST(test_only_capabilities_or_only_services);
  RUN_TEST(test_the_media_service_on_another_port);
  RUN_TEST(test_a_clock_that_wants_a_login);
  RUN_TEST(test_a_camera_that_wants_http_digest);
  RUN_TEST(test_the_robots_http_login);
  RUN_TEST(test_no_snapshot_address);
  RUN_TEST(test_missing_optional_elements);
  RUN_TEST(test_the_second_media_service_tells_the_real_codec);
  RUN_TEST(test_h265_only);
  RUN_TEST(test_no_profile_and_no_camera);
  RUN_TEST(test_a_web_page_is_no_camera);
  RUN_TEST(test_out_of_time_keeps_what_was_read);
  RUN_TEST(test_the_recommended_stream);
  RUN_TEST(test_the_state_as_json);
  return UNITY_END();
}
