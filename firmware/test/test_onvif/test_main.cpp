#include <onvif/address.h>
#include <onvif/discovery.h>
#include <onvif/soap.h>
#include <onvif/xml.h>
#include <unity.h>

#include <string>

using namespace onvif;

void setUp() {}
void tearDown() {}

// --- XML reader ----------------------------------------------------------------

// The document as "open(name) close(name=text)" events, "!" on an error.
std::string events(const std::string& xml) {
  XmlReader reader(xml);
  std::string out;
  for (;;) {
    switch (reader.next()) {
      case XmlReader::Event::Open: out += "<" + std::string(reader.name()); break;
      case XmlReader::Event::Close: out += ">" + std::string(reader.name()) + "=" + reader.text(); break;
      case XmlReader::Event::End: return out;
      case XmlReader::Event::Error: return out + "!";
    }
  }
}

void test_xml_ignores_namespace_prefixes() {
  TEST_ASSERT_EQUAL_STRING("<Envelope<Body<Uri>Uri=x>Body=>Envelope=",
                           events("<?xml version=\"1.0\"?><s:Envelope xmlns:s='u'><s:Body><Uri> x </Uri></s:Body></s:Envelope>").c_str());
}

void test_xml_reads_attributes_with_either_quote() {
  XmlReader reader("<trt:Profiles fixed=\"true\" token = 'a&amp;b>c'/>");
  TEST_ASSERT_TRUE(reader.next() == XmlReader::Event::Open);
  TEST_ASSERT_EQUAL_STRING("a&b>c", reader.attribute("token").c_str());
  TEST_ASSERT_EQUAL_STRING("true", reader.attribute("fixed").c_str());
  TEST_ASSERT_EQUAL_STRING("", reader.attribute("oken").c_str());
  TEST_ASSERT_TRUE(reader.next() == XmlReader::Event::Close);
  TEST_ASSERT_TRUE(reader.next() == XmlReader::Event::End);
}

void test_xml_decodes_entities_comments_and_cdata() {
  TEST_ASSERT_EQUAL_STRING("<a>a=1&2<3>\"'\xC3\xA9\xE2\x82\xAC&bad;&",
                           events("<a>1&amp;2&lt;3&gt;&quot;&apos;&#233;&#x20AC;&bad;&</a>").c_str());
  TEST_ASSERT_EQUAL_STRING("<a>a=xy&amp;z", events("<!-- <b> --><a>x<!-- > -->y<![CDATA[&amp;z]]></a>").c_str());
}

void test_xml_refuses_what_a_camera_never_sends() {
  TEST_ASSERT_EQUAL_STRING("!", events("<!DOCTYPE a [<!ENTITY b \"c\">]><a>&b;</a>").c_str());
  TEST_ASSERT_EQUAL_STRING("!", events("").c_str());
  TEST_ASSERT_EQUAL_STRING("!", events("not xml").c_str());
  TEST_ASSERT_EQUAL_STRING("<a<b!", events("<a><b></a></b>").c_str());
  TEST_ASSERT_EQUAL_STRING("<a!", events("<a><b").c_str());
  TEST_ASSERT_EQUAL_STRING("<a!", events("<a>text").c_str());
  TEST_ASSERT_EQUAL_STRING("<a!", events("<a><!-- never closed").c_str());
  TEST_ASSERT_EQUAL_STRING("!", events("<a b=\"never closed>").c_str());
  TEST_ASSERT_EQUAL_STRING("!", events("</a>").c_str());
  TEST_ASSERT_EQUAL_STRING("!", events("<>").c_str());
}

void test_xml_is_bounded_in_depth_and_text() {
  std::string deep;
  for (int i = 0; i < 5000; ++i) deep += "<a>";
  std::string seen = events(deep);
  TEST_ASSERT_EQUAL_CHAR('!', seen.back());
  TEST_ASSERT_TRUE(seen.size() < 200);
  std::string text = events("<a>" + std::string(100000, 'x') + "</a>");
  TEST_ASSERT_TRUE(text.size() < 3000);
}

// --- Home network and addresses --------------------------------------------------

uint32_t ip(const char* text) {
  uint32_t value = 0;
  TEST_ASSERT_TRUE(parseIpv4(text, value));
  return value;
}

void test_only_plain_ipv4_addresses() {
  uint32_t value = 0;
  TEST_ASSERT_TRUE(parseIpv4("192.168.1.50", value));
  TEST_ASSERT_EQUAL_HEX32(0xC0A80132, value);
  TEST_ASSERT_EQUAL_STRING("192.168.1.50", ipv4Text(value).c_str());
  for (const char* bad : {"", "192.168.1", "192.168.1.256", "192.168.1.5.6", "192.168.1.", "a.b.c.d", "0300.168.1.5",
                          "192.168.01.5", " 192.168.1.5", "192.168.1.5 ", "0xC0.1.1.1", "3232235826", "192.168..5"}) {
    TEST_ASSERT_FALSE_MESSAGE(parseIpv4(bad, value), bad);
  }
}

void test_only_other_devices_of_the_home_network() {
  const HomeNetwork home{ip("192.168.1.20"), ip("255.255.255.0")};
  TEST_ASSERT_TRUE(home.has(ip("192.168.1.50")));
  TEST_ASSERT_FALSE(home.has(ip("192.168.2.50")));
  TEST_ASSERT_FALSE(home.has(ip("8.8.8.8")));
  TEST_ASSERT_FALSE(home.has(ip("127.0.0.1")));
  TEST_ASSERT_FALSE(home.has(ip("100.101.102.103")));
  TEST_ASSERT_FALSE(home.has(ip("192.168.1.20")));   // the robot itself
  TEST_ASSERT_FALSE(home.has(ip("192.168.1.255")));  // broadcast
  TEST_ASSERT_FALSE(home.has(ip("192.168.1.0")));
  TEST_ASSERT_FALSE((HomeNetwork{0, 0}.has(ip("192.168.1.50"))));  // not on Wi-Fi
}

void test_an_address_typed_by_the_owner() {
  uint32_t host = 0;
  uint16_t port = 1;
  TEST_ASSERT_TRUE(parseTyped("192.168.1.50", host, port));
  TEST_ASSERT_EQUAL(0, port);
  TEST_ASSERT_TRUE(parseTyped("192.168.1.50:2020", host, port));
  TEST_ASSERT_EQUAL_HEX32(0xC0A80132, host);
  TEST_ASSERT_EQUAL(2020, port);
  for (const char* bad : {"192.168.1.50:", "192.168.1.50:0", "192.168.1.50:65536", "192.168.1.50:80a", "camera.local",
                          "http://192.168.1.50", "192.168.1.50/x"}) {
    TEST_ASSERT_FALSE_MESSAGE(parseTyped(bad, host, port), bad);
  }
}

std::string uri(const char* raw, const char* scheme) {
  std::string out;
  switch (cameraUri(raw, scheme, "192.168.1.50", out)) {
    case UriCheck::Ok: return out;
    case UriCheck::LoginInside: return "login";
    case UriCheck::Invalid: break;
  }
  return "invalid";
}

void test_a_uri_always_points_to_the_camera_that_answered() {
  TEST_ASSERT_EQUAL_STRING("rtsp://192.168.1.50/live?ch=1&s=2", uri(" rtsp://192.168.1.50:554/live?ch=1&s=2\n", "rtsp").c_str());
  TEST_ASSERT_EQUAL_STRING("rtsp://192.168.1.50:8554/a", uri("RTSP://0.0.0.0:8554/a#x", "rtsp").c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/snap.jpg", uri("http://10.0.0.7/snap.jpg", "http").c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/x", uri("http://evil.example.com/x", "http").c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:81/x", uri("http://[fe80::1]:81/x", "http").c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/", uri("http://192.168.1.50", "http").c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/?a", uri("http://192.168.1.50?a", "http").c_str());
}

void test_a_uri_never_keeps_a_login() {
  TEST_ASSERT_EQUAL_STRING("rtsp://192.168.1.50/live", uri("rtsp://admin:se@cret@192.168.1.50/live", "rtsp").c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/snap?cmd=x&ch=1",
                           uri("http://192.168.1.50/snap?cmd=x&usr=admin&Pwd=secret&ch=1", "http").c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/snap", uri("http://192.168.1.50/snap?user=a&password=b", "http").c_str());
  TEST_ASSERT_EQUAL_STRING("login", uri("rtsp://192.168.1.50/user=admin_password=tl_channel=1.sdp?real_stream", "rtsp").c_str());
  TEST_ASSERT_EQUAL_STRING("login", uri("rtsp://admin:12/34@192.168.1.50/live", "rtsp").c_str());
  TEST_ASSERT_EQUAL_STRING("login", uri("rtsp://admin:12?34@192.168.1.50/live", "rtsp").c_str());
}

void test_a_uri_the_settings_would_refuse_is_dropped() {
  for (const char* bad : {"", "http://192.168.1.50/x", "rtsps://192.168.1.50/x", "rtsp://", "rtsp:///x", "rtsp://192.168.1.50:0/x",
                          "rtsp://192.168.1.50:99999/x", "rtsp://192.168.1.50:8a/x", "rtsp://192.168.1.50/a b",
                          "rtsp://192.168.1.50/\"onerror=", "rtsp://192.168.1.50/<b>", "rtsp://192.168.1.50/a\r\nHost: b",
                          "rtsp://192.168.1.50/\xC3\xA9", "rtsp://[fe80::1/x"}) {
    TEST_ASSERT_EQUAL_STRING_MESSAGE("invalid", uri(bad, "rtsp").c_str(), bad);
  }
  TEST_ASSERT_EQUAL_STRING("invalid", uri(("rtsp://192.168.1.50/" + std::string(300, 'a')).c_str(), "rtsp").c_str());
}

// --- WS-Discovery ------------------------------------------------------------------

std::string match(const std::string& types, const std::string& scopes, const std::string& xaddrs) {
  return "<d:ProbeMatch><a:EndpointReference><a:Address>urn:uuid:1419d68a-1dd2-11b2-a105-000000000000</a:Address>"
         "</a:EndpointReference><d:Types>" + types + "</d:Types><d:Scopes>" + scopes + "</d:Scopes><d:XAddrs>" + xaddrs +
         "</d:XAddrs><d:MetadataVersion>10</d:MetadataVersion></d:ProbeMatch>";
}

std::string matches(const std::string& inside) {
  return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<SOAP-ENV:Envelope xmlns:SOAP-ENV=\"http://www.w3.org/2003/05/soap-envelope\">"
         "<SOAP-ENV:Header><a:MessageID>uuid:1</a:MessageID></SOAP-ENV:Header><SOAP-ENV:Body><d:ProbeMatches>" + inside +
         "</d:ProbeMatches></SOAP-ENV:Body></SOAP-ENV:Envelope>";
}

const char* const kNvt = "dn:NetworkVideoTransmitter tds:Device";
const char* const kScopes =
    "onvif://www.onvif.org/type/video_encoder onvif://www.onvif.org/name/Living%20Room\n "
    "onvif://www.onvif.org/hardware/C200 onvif://www.onvif.org/location/";

void test_the_probe_asks_for_cameras() {
  std::string probe = probeText("00112233-4455-4677-8899-aabbccddeeff", false);
  TEST_ASSERT_TRUE(probe.find("<a:MessageID>uuid:00112233-4455-4677-8899-aabbccddeeff</a:MessageID>") != std::string::npos);
  TEST_ASSERT_TRUE(probe.find("http://schemas.xmlsoap.org/ws/2005/04/discovery/Probe") != std::string::npos);
  TEST_ASSERT_TRUE(probe.find("urn:schemas-xmlsoap-org:ws:2005:04:discovery") != std::string::npos);
  TEST_ASSERT_TRUE(probe.find("dn:NetworkVideoTransmitter") != std::string::npos);
  TEST_ASSERT_TRUE(probeText("x", true).find("tds:Device") != std::string::npos);
  TEST_ASSERT_EQUAL_CHAR('!', (events(probe) + "!").back());
  TEST_ASSERT_TRUE(events(probe).back() != '!');  // well-formed
}

void test_a_camera_that_answers() {
  std::vector<FoundCamera> found;
  addMatches(matches(match(kNvt, kScopes, "http://192.168.1.50:2020/onvif/device_service")), ip("192.168.1.50"), found);
  TEST_ASSERT_EQUAL(1, found.size());
  TEST_ASSERT_EQUAL_STRING("192.168.1.50:2020", found[0].address().c_str());
  TEST_ASSERT_EQUAL_STRING("/onvif/device_service", found[0].service.path.c_str());
  TEST_ASSERT_EQUAL_STRING("Living Room", found[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("C200", found[0].hardware.c_str());
}

void test_several_addresses_ipv6_ignored() {
  std::vector<FoundCamera> found;
  addMatches(matches(match(kNvt, "", "http://[fe80::1]/onvif/six https://192.168.1.50/onvif/tls http://169.254.3.4:8000/other "
                                     "http://192.168.1.50:8000/onvif/device_service")),
             ip("192.168.1.50"), found);
  TEST_ASSERT_EQUAL(1, found.size());
  TEST_ASSERT_EQUAL_STRING("192.168.1.50:8000", found[0].address().c_str());
  TEST_ASSERT_EQUAL_STRING("/onvif/device_service", found[0].service.path.c_str());
  TEST_ASSERT_EQUAL_STRING("", found[0].name.c_str());
}

void test_a_wrong_host_becomes_the_one_that_answered() {
  std::vector<FoundCamera> found;
  addMatches(matches(match(kNvt, "", "http://0.0.0.0/onvif/device_service")), ip("192.168.1.50"), found);
  addMatches(matches(match(kNvt, "", "http://93.184.216.34:81/dev")), ip("192.168.1.51"), found);
  addMatches(matches(match(kNvt, "", "http://[fe80::1]/onvif/six")), ip("192.168.1.52"), found);
  addMatches(matches(match(kNvt, "", "")), ip("192.168.1.53"), found);
  TEST_ASSERT_EQUAL(4, found.size());
  TEST_ASSERT_EQUAL_STRING("192.168.1.50", found[0].address().c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.1.51:81", found[1].address().c_str());
  TEST_ASSERT_EQUAL_STRING("/dev", found[1].service.path.c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.1.52", found[2].address().c_str());
  TEST_ASSERT_EQUAL_STRING("/onvif/device_service", found[2].service.path.c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.1.53", found[3].address().c_str());
}

void test_one_line_per_camera() {
  std::vector<FoundCamera> found;
  const std::string answer = matches(match(kNvt, "", "http://192.168.1.50/onvif/device_service"));
  const std::string named = matches(match(kNvt, kScopes, "http://192.168.1.50/onvif/device_service"));
  addMatches(answer, ip("192.168.1.50"), found);
  addMatches(named, ip("192.168.1.50"), found);  // the answer to the second probe
  addMatches(answer, ip("192.168.1.51"), found);  // same uuid: cheap cameras share one
  TEST_ASSERT_EQUAL(2, found.size());
  TEST_ASSERT_EQUAL_STRING("Living Room", found[0].name.c_str());
  for (uint32_t i = 60; i < 200; ++i) addMatches(answer, ip("192.168.1.0") + i, found);
  TEST_ASSERT_EQUAL(kMaxCameras, found.size());
}

void test_other_devices_and_nonsense_are_not_cameras() {
  std::vector<FoundCamera> found;
  addMatches(matches(match("wsdp:Device pub:Computer", "ldap:///ou=x", "http://192.168.1.9:5357/uuid/")), ip("192.168.1.9"), found);
  addMatches(matches(match("wprt:PrintDeviceType", "", "http://192.168.1.9/")), ip("192.168.1.9"), found);
  addMatches("", ip("192.168.1.9"), found);
  addMatches("garbage", ip("192.168.1.9"), found);
  addMatches(std::string("\0\xff\xfe<", 4), ip("192.168.1.9"), found);
  addMatches(matches(match(kNvt, "", "http://192.168.1.9/")).substr(0, 300), ip("192.168.1.9"), found);
  addMatches("<Envelope><Body><Hello><Types>dn:NetworkVideoTransmitter</Types></Hello></Body></Envelope>", ip("192.168.1.9"), found);
  TEST_ASSERT_EQUAL(0, found.size());
  // No type, but ONVIF scopes: a camera.
  addMatches(matches(match("", kScopes, "")), ip("192.168.1.9"), found);
  TEST_ASSERT_EQUAL(1, found.size());
}

void test_the_search_in_one_log_line() {
  SearchCount count;
  TEST_ASSERT_EQUAL_STRING("0 probes sent, 0 answers, 0 cameras", count.text(0).c_str());
  count.probes = 6;
  for (MatchResult result : {MatchResult::Added, MatchResult::Known, MatchResult::NotCamera, MatchResult::NotCamera, MatchResult::Unreadable}) count.answered(result);
  count.outside = 2;
  TEST_ASSERT_EQUAL_STRING("6 probes sent, 7 answers, 1 cameras; ignored: 1 repeated, 2 not a camera, 1 unreadable, 2 outside the home network", count.text(1).c_str());
  count = SearchCount{};
  count.sendErrors = 1;
  count.lastError = 118;
  TEST_ASSERT_EQUAL_STRING("0 probes sent, 0 answers, 0 cameras; 1 not sent (error 118)", count.text(0).c_str());
}

void test_names_are_cleaned() {
  std::vector<FoundCamera> found;
  addMatches(matches(match(kNvt, "onvif://www.onvif.org/name/a%00b%0Ac%zz%C3%A9 onvif://www.onvif.org/hardware/" + std::string(63, 'h') + "%C3%A9%C3%A9", "")),
             ip("192.168.1.50"), found);
  TEST_ASSERT_EQUAL_STRING("abc%zz\xC3\xA9", found[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING(std::string(63, 'h').c_str(), found[0].hardware.c_str());  // never half a character
}

// --- SOAP ----------------------------------------------------------------------------

std::string hex(const std::string& bytes) {
  std::string out;
  char two[3];
  for (unsigned char c : bytes) {
    snprintf(two, sizeof two, "%02x", c);
    out += two;
  }
  return out;
}

void test_sha1_known_answers() {
  TEST_ASSERT_EQUAL_STRING("da39a3ee5e6b4b0d3255bfef95601890afd80709", hex(sha1("")).c_str());
  TEST_ASSERT_EQUAL_STRING("a9993e364706816aba3e25717850c26c9cd0d89d", hex(sha1("abc")).c_str());
  TEST_ASSERT_EQUAL_STRING("84983e441c3bd26ebaae4aa1f95129e5e54670f1",
                           hex(sha1("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")).c_str());
  TEST_ASSERT_EQUAL_STRING("34aa973cd4c4daa4f61eeb2bdbad27316534016f", hex(sha1(std::string(1000000, 'a'))).c_str());
}

// The worked example of ONVIF's Application Programmer's Guide.
void test_password_digest_of_the_onvif_guide() {
  const std::string nonce("\x2c\xaa\x88\xe8\x6f\xc0\x8a\x42\x82\x42\xb3\x74\xce\xa6\x45\x96", 16);
  TEST_ASSERT_EQUAL_STRING("tuOSpGlFlIXsozq4HFNeeGeFLEI=", passwordDigest(nonce, "2010-09-16T07:50:45Z", "userpassword").c_str());
  std::string header = securityHeader("us<er&", "userpassword", nonce, "2010-09-16T07:50:45Z");
  TEST_ASSERT_TRUE(header.find("tuOSpGlFlIXsozq4HFNeeGeFLEI=") != std::string::npos);
  TEST_ASSERT_TRUE(header.find("LKqI6G/AikKCQrN0zqZFlg==") != std::string::npos);
  TEST_ASSERT_TRUE(header.find("<Username>us&lt;er&amp;</Username>") != std::string::npos);
  TEST_ASSERT_TRUE(header.find("userpassword") == std::string::npos);
  TEST_ASSERT_TRUE(events(envelope(header, streamUriBody("a\"b", false))).back() != '!');
}

void test_every_request_is_well_formed() {
  for (const std::string& body : {dateTimeBody(), servicesBody(), capabilitiesBody(), profilesBody(false), profilesBody(true),
                                  streamUriBody("t", false), streamUriBody("t", true), snapshotUriBody("t", false), snapshotUriBody("t", true)}) {
    TEST_ASSERT_TRUE_MESSAGE(events(envelope("", body)).back() != '!', body.c_str());
  }
}

std::string soap(const std::string& body) {
  return "<?xml version=\"1.0\"?><env:Envelope xmlns:env=\"http://www.w3.org/2003/05/soap-envelope\"><env:Body>" + body + "</env:Body></env:Envelope>";
}

std::string dateTime(const char* element, const char* hour) {
  return std::string("<tt:") + element + "><tt:Time><tt:Hour>" + hour + "</tt:Hour><tt:Minute>4</tt:Minute><tt:Second>5</tt:Second></tt:Time>"
         "<tt:Date><tt:Year>2026</tt:Year><tt:Month>12</tt:Month><tt:Day>26</tt:Day></tt:Date></tt:" + element + ">";
}

void test_the_camera_clock() {
  CameraClock clock = parseClock(soap("<tds:GetSystemDateAndTimeResponse><tds:SystemDateAndTime>" + dateTime("UTCDateTime", "3") +
                                      dateTime("LocalDateTime", "4") + "</tds:SystemDateAndTime></tds:GetSystemDateAndTimeResponse>"));
  TEST_ASSERT_EQUAL_INT64(1798254245, clock.utc);
  TEST_ASSERT_EQUAL_INT64(1798257845, clock.local);
  TEST_ASSERT_EQUAL_STRING("2026-12-26T03:04:05Z", createdAt(clock.utc).c_str());
  TEST_ASSERT_EQUAL_STRING("2024-02-29T23:59:59Z", createdAt(1709251199).c_str());
  TEST_ASSERT_EQUAL_INT64(0, parseClock(soap(dateTime("UTCDateTime", "25"))).utc);
  TEST_ASSERT_EQUAL_INT64(0, parseClock(soap(dateTime("UTCDateTime", "x"))).utc);
  TEST_ASSERT_EQUAL_INT64(0, parseClock("").utc);
}

void test_the_http_date() {
  TEST_ASSERT_EQUAL_INT64(1798254245, parseHttpDate("Sat, 26 Dec 2026 03:04:05 GMT"));
  for (const char* bad : {"", "Sat, 26 Foo 2026 03:04:05 GMT", "26 Dec", "Sat, 99 Dec 2026 03:04:05 GMT"}) {
    TEST_ASSERT_EQUAL_INT64(0, parseHttpDate(bad));
  }
}

void test_services_from_either_request() {
  Services a = parseServices(soap(
      "<tds:GetServicesResponse><tds:Service><tds:Namespace>http://www.onvif.org/ver10/device/wsdl</tds:Namespace><tds:XAddr>http://c/dev</tds:XAddr>"
      "</tds:Service><tds:Service><tds:Namespace>http://www.onvif.org/ver10/media/wsdl</tds:Namespace><tds:XAddr>http://c/m1</tds:XAddr></tds:Service>"
      "<tds:Service><tds:XAddr>http://c/m2</tds:XAddr><tds:Namespace> http://www.onvif.org/ver20/media/wsdl </tds:Namespace></tds:Service>"
      "</tds:GetServicesResponse>"));
  TEST_ASSERT_EQUAL_STRING("http://c/m1", a.media.c_str());
  TEST_ASSERT_EQUAL_STRING("http://c/m2", a.media2.c_str());
  Services b = parseServices(soap(
      "<GetCapabilitiesResponse><Capabilities><Device><XAddr>http://c/dev</XAddr></Device><Media><XAddr>http://c/m</XAddr><StreamingCapabilities/>"
      "</Media><PTZ><XAddr>http://c/ptz</XAddr></PTZ></Capabilities></GetCapabilitiesResponse>"));
  TEST_ASSERT_EQUAL_STRING("http://c/m", b.media.c_str());
  TEST_ASSERT_EQUAL_STRING("", b.media2.c_str());
}

void test_faults_of_soap_12_and_11() {
  TEST_ASSERT_EQUAL_STRING("NotAuthorized", faultCode(soap(
      "<env:Fault><env:Code><env:Value>env:Sender</env:Value><env:Subcode><env:Value>ter:NotAuthorized</env:Value></env:Subcode></env:Code>"
      "<env:Reason><env:Text xml:lang=\"en\">Sender not Authorized</env:Text></env:Reason></env:Fault>")).c_str());
  TEST_ASSERT_EQUAL_STRING("NoProfile", faultCode(soap(
      "<f:Fault><f:Code><f:Value>f:Sender</f:Value><f:Subcode><f:Value>ter:InvalidArgVal</f:Value><f:Subcode><f:Value>ter:NoProfile</f:Value>"
      "</f:Subcode></f:Subcode></f:Code></f:Fault>")).c_str());
  TEST_ASSERT_EQUAL_STRING("FailedAuthentication", faultCode(soap(
      "<SOAP-ENV:Fault><faultcode>wsse:FailedAuthentication</faultcode><faultstring>x</faultstring></SOAP-ENV:Fault>")).c_str());
  TEST_ASSERT_EQUAL_STRING("NotAuthorized", faultCode(soap(
      "<Fault><faultcode>SOAP-ENV:Client</faultcode><faultstring>Authority failure: UNAUTHORIZED</faultstring></Fault>")).c_str());
  TEST_ASSERT_EQUAL_STRING("Fault", faultCode(soap("<Fault/>")).c_str());
  TEST_ASSERT_EQUAL_STRING("", faultCode(soap("<GetServicesResponse/>")).c_str());
  // Written in the log: letters only, and short.
  TEST_ASSERT_EQUAL_STRING("rtsp", faultCode(soap("<Fault><faultcode>a:rtsp//admin@192.168.1.5</faultcode></Fault>")).c_str());
  TEST_ASSERT_TRUE(faultCode(soap("<Fault><faultcode>" + std::string(400, 'x') + "</faultcode></Fault>")).size() <= 32);
  TEST_ASSERT_TRUE(authFault("NotAuthorized"));
  TEST_ASSERT_TRUE(authFault("FailedAuthentication"));
  TEST_ASSERT_FALSE(authFault("NoProfile"));
}

std::string encoder(const char* codec, const char* width, const char* height, const char* fps) {
  return std::string("<tt:VideoEncoderConfiguration token=\"VEC\"><tt:Name>enc</tt:Name><tt:Encoding>") + codec +
         "</tt:Encoding><tt:Resolution><tt:Width>" + width + "</tt:Width><tt:Height>" + height +
         "</tt:Height></tt:Resolution><tt:RateControl><tt:FrameRateLimit>" + fps + "</tt:FrameRateLimit></tt:RateControl></tt:VideoEncoderConfiguration>";
}

void test_profiles_of_the_first_media_service() {
  std::vector<Profile> profiles = parseProfiles(soap(
      "<trt:GetProfilesResponse><trt:Profiles token=\"p1\" fixed=\"true\"><tt:Name>mainStream</tt:Name><tt:VideoSourceConfiguration token=\"v\">"
      "<tt:Name>source</tt:Name><tt:Bounds width=\"1\" height=\"2\"/></tt:VideoSourceConfiguration><tt:AudioEncoderConfiguration><tt:Encoding>AAC</tt:Encoding>"
      "</tt:AudioEncoderConfiguration>" + encoder("H264", "2560", "1440", "20") + "</trt:Profiles><trt:Profiles token=\"p2\"><tt:Name>sub</tt:Name>" +
      encoder("JPEG", "640", "360", "12.5") + "</trt:Profiles><trt:Profiles token=\"meta\"><tt:Name>no video</tt:Name></trt:Profiles>"
      "<trt:Profiles><tt:Name>no token</tt:Name>" + encoder("H264", "1", "1", "1") + "</trt:Profiles></trt:GetProfilesResponse>"));
  TEST_ASSERT_EQUAL(2, profiles.size());
  TEST_ASSERT_EQUAL_STRING("p1", profiles[0].token.c_str());
  TEST_ASSERT_EQUAL_STRING("mainStream", profiles[0].name.c_str());
  TEST_ASSERT_TRUE(profiles[0].codec == Codec::H264);
  TEST_ASSERT_EQUAL(2560, profiles[0].width);
  TEST_ASSERT_EQUAL(1440, profiles[0].height);
  TEST_ASSERT_EQUAL(20, profiles[0].fps);
  TEST_ASSERT_TRUE(profiles[1].codec == Codec::Jpeg);
  TEST_ASSERT_EQUAL(13, profiles[1].fps);
}

void test_profiles_of_the_second_media_service() {
  std::vector<Profile> profiles = parseProfiles(soap(
      "<tr2:GetProfilesResponse><tr2:Profiles token=\"a\"><tr2:Name>Main</tr2:Name><tr2:Configurations><tr2:VideoSource token=\"s\"><tt:Name>x</tt:Name>"
      "</tr2:VideoSource><tr2:VideoEncoder token=\"e\" GovLength=\"50\"><tt:Encoding>H265</tt:Encoding><tt:Resolution><tt:Width>3840</tt:Width>"
      "<tt:Height>2160</tt:Height></tt:Resolution></tr2:VideoEncoder></tr2:Configurations></tr2:Profiles></tr2:GetProfilesResponse>"));
  TEST_ASSERT_EQUAL(1, profiles.size());
  TEST_ASSERT_TRUE(profiles[0].codec == Codec::H265);
  TEST_ASSERT_EQUAL(0, profiles[0].fps);
}

void test_hostile_profiles() {
  std::string many;
  for (int i = 0; i < 500; ++i) many += "<Profiles token=\"" + std::to_string(i) + "\">" + encoder("H264", "640", "360", "15") + "</Profiles>";
  TEST_ASSERT_EQUAL(kMaxProfiles, parseProfiles(soap(many)).size());
  // Cut short by the size limit: the whole ones are kept.
  TEST_ASSERT_EQUAL(2, parseProfiles(soap(many).substr(0, 900)).size());
  std::vector<Profile> odd = parseProfiles(soap("<Profiles token=\"" + std::string(200, 't') + "\">" + encoder("H264", "1", "1", "1") +
                                                "</Profiles><Profiles token=\"x\">" + encoder("<b/>", "-5", "99999999999", "nan") + "</Profiles>"));
  TEST_ASSERT_EQUAL(1, odd.size());  // a token over 64 characters is not one
  TEST_ASSERT_TRUE(odd[0].codec == Codec::Unknown);
  TEST_ASSERT_EQUAL(0, odd[0].width);
  TEST_ASSERT_EQUAL(0, odd[0].height);
  TEST_ASSERT_EQUAL(0, odd[0].fps);
}

void test_codec_names() {
  TEST_ASSERT_TRUE(parseCodec("h.264") == Codec::H264);
  TEST_ASSERT_TRUE(parseCodec("HEVC") == Codec::H265);
  TEST_ASSERT_TRUE(parseCodec("H265") == Codec::H265);
  TEST_ASSERT_TRUE(parseCodec("MJPEG") == Codec::Jpeg);
  TEST_ASSERT_TRUE(parseCodec("MPV4-ES") == Codec::Mpeg4);
  TEST_ASSERT_TRUE(parseCodec("") == Codec::Unknown);
}

void test_the_uri_of_either_media_service() {
  TEST_ASSERT_EQUAL_STRING("rtsp://c/1?a=1&b=2", parseUri(soap(
      "<trt:GetStreamUriResponse><trt:MediaUri><tt:Uri>rtsp://c/1?a=1&amp;b=2</tt:Uri><tt:Timeout>PT0S</tt:Timeout></trt:MediaUri></trt:GetStreamUriResponse>")).c_str());
  TEST_ASSERT_EQUAL_STRING("rtsp://c/2", parseUri(soap("<tr2:GetStreamUriResponse><tr2:Uri>rtsp://c/2</tr2:Uri></tr2:GetStreamUriResponse>")).c_str());
  TEST_ASSERT_EQUAL_STRING("", parseUri(soap("<GetStreamUriResponse/>")).c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_xml_ignores_namespace_prefixes);
  RUN_TEST(test_xml_reads_attributes_with_either_quote);
  RUN_TEST(test_xml_decodes_entities_comments_and_cdata);
  RUN_TEST(test_xml_refuses_what_a_camera_never_sends);
  RUN_TEST(test_xml_is_bounded_in_depth_and_text);
  RUN_TEST(test_only_plain_ipv4_addresses);
  RUN_TEST(test_only_other_devices_of_the_home_network);
  RUN_TEST(test_an_address_typed_by_the_owner);
  RUN_TEST(test_a_uri_always_points_to_the_camera_that_answered);
  RUN_TEST(test_a_uri_never_keeps_a_login);
  RUN_TEST(test_a_uri_the_settings_would_refuse_is_dropped);
  RUN_TEST(test_the_probe_asks_for_cameras);
  RUN_TEST(test_a_camera_that_answers);
  RUN_TEST(test_several_addresses_ipv6_ignored);
  RUN_TEST(test_a_wrong_host_becomes_the_one_that_answered);
  RUN_TEST(test_one_line_per_camera);
  RUN_TEST(test_other_devices_and_nonsense_are_not_cameras);
  RUN_TEST(test_the_search_in_one_log_line);
  RUN_TEST(test_names_are_cleaned);
  RUN_TEST(test_sha1_known_answers);
  RUN_TEST(test_password_digest_of_the_onvif_guide);
  RUN_TEST(test_every_request_is_well_formed);
  RUN_TEST(test_the_camera_clock);
  RUN_TEST(test_the_http_date);
  RUN_TEST(test_services_from_either_request);
  RUN_TEST(test_faults_of_soap_12_and_11);
  RUN_TEST(test_profiles_of_the_first_media_service);
  RUN_TEST(test_profiles_of_the_second_media_service);
  RUN_TEST(test_hostile_profiles);
  RUN_TEST(test_codec_names);
  RUN_TEST(test_the_uri_of_either_media_service);
  return UNITY_END();
}
