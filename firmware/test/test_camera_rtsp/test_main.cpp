#include <camera/rtsp.h>
#include <camera/sdp.h>
#include <unity.h>

#include <cstring>
#include <string>
#include <vector>

using namespace camera;

// The camera answers here are synthetic: written from the RFCs and from
// documented habits of common cameras, not captured from real ones.

void setUp() {}
void tearDown() {}

using Event = RtspReader::Event;

struct Reader {
  std::vector<uint8_t> memory = std::vector<uint8_t>(RtspReader::kBufferBytes);
  RtspReader reader{memory.data(), memory.size()};

  void give(const std::string& bytes) {
    size_t at = 0;
    while (at < bytes.size()) {
      size_t n = 0;
      uint8_t* room = reader.room(n);
      TEST_ASSERT_GREATER_THAN(0, n);
      if (n > bytes.size() - at) n = bytes.size() - at;
      std::memcpy(room, bytes.data() + at, n);
      reader.commit(n);
      at += n;
    }
  }
  std::string frame() const { return std::string(reinterpret_cast<const char*>(reader.frame()), reader.frameSize()); }
};

std::string interleaved(int channel, const std::string& data) {
  std::string out = "$";
  out += static_cast<char>(channel);
  out += static_cast<char>(data.size() >> 8);
  out += static_cast<char>(data.size());
  return out + data;
}

void test_an_answer_is_read_with_its_headers_and_body() {
  Reader r;
  r.give("RTSP/1.0 200 OK\r\nCSeq: 2\r\nContent-Base: rtsp://10.0.0.5/live/\r\nServer: Cam/1\r\n"
         "Content-Type: application/sdp\r\nContent-Length: 5\r\n\r\nv=0\r\nRTSP/1.0 401 Unauthorized\r\nCSeq: 3\r\n"
         "WWW-Authenticate: Digest realm=\"a\", nonce=\"b\"\r\nWWW-Authenticate: Basic realm=\"a\"\r\n\r\n");
  TEST_ASSERT_EQUAL(Event::Message, r.reader.next());
  const RtspMessage& m = r.reader.message();
  TEST_ASSERT_EQUAL(200, m.status);
  TEST_ASSERT_EQUAL(2, m.cseq);
  TEST_ASSERT_EQUAL_STRING("rtsp://10.0.0.5/live/", m.contentBase.c_str());
  TEST_ASSERT_EQUAL_STRING("Cam/1", m.server.c_str());
  TEST_ASSERT_EQUAL_STRING("v=0\r\n", m.body.c_str());
  TEST_ASSERT_EQUAL(Event::Message, r.reader.next());
  TEST_ASSERT_EQUAL(401, r.reader.message().status);
  TEST_ASSERT_EQUAL(2, r.reader.message().authenticate.size());
  TEST_ASSERT_EQUAL(Event::None, r.reader.next());
}

void test_lower_case_headers_bare_line_feeds_and_no_space_after_the_colon() {
  Reader r;
  r.give("\r\nRTSP/1.0 200 OK\ncseq:7\nsession:  1A2B ; Timeout = 90 \ncontent-length:3\n\nabc");
  TEST_ASSERT_EQUAL(Event::Message, r.reader.next());
  const RtspMessage& m = r.reader.message();
  TEST_ASSERT_EQUAL(7, m.cseq);
  TEST_ASSERT_EQUAL_STRING("1A2B", m.session.c_str());
  TEST_ASSERT_EQUAL(90, m.sessionTimeout);
  TEST_ASSERT_EQUAL_STRING("abc", m.body.c_str());
}

void test_a_session_without_a_timeout_lasts_a_minute() {
  Reader r;
  r.give("RTSP/1.0 200 OK\r\nSession: 42\r\n\r\nRTSP/1.0 200 OK\r\nSession: 43;timeout=0\r\n\r\n"
         "RTSP/1.0 200 OK\r\nSession: 44;timeout=99999999999\r\n\r\n");
  for (int i = 0; i < 3; ++i) {
    TEST_ASSERT_EQUAL(Event::Message, r.reader.next());
    TEST_ASSERT_EQUAL(-1, r.reader.message().cseq);
    TEST_ASSERT_EQUAL(60, r.reader.message().sessionTimeout);
  }
}

void test_images_and_answers_mixed_and_cut_anywhere_come_out_the_same() {
  std::string rtp(700, '\x80');
  std::string stream = interleaved(0, rtp) + "RTSP/1.0 200 OK\r\nCSeq: 5\r\nContent-Length: 2\r\n\r\n$$" +
                       interleaved(1, "rtcp") + interleaved(0, "") + interleaved(0, "RTSP/1.0");
  for (size_t cut = 1; cut < stream.size(); ++cut) {
    Reader r;
    std::string seen;
    for (const std::string& part : {stream.substr(0, cut), stream.substr(cut)}) {
      r.give(part);
      for (Event e = r.reader.next(); e != Event::None; e = r.reader.next()) {
        TEST_ASSERT_NOT_EQUAL(Event::Failed, e);
        if (e == Event::Message) seen += "[" + r.reader.message().body + "]";
        else seen += std::to_string(r.reader.channel()) + ":" + std::to_string(r.reader.frameSize()) + " ";
      }
    }
    TEST_ASSERT_EQUAL_STRING("0:700 [$$]1:4 0:8 ", seen.c_str());
  }
}

void test_the_largest_interleaved_frame_fits() {
  Reader r;
  std::string big(65535, 'x');
  r.give(interleaved(0, big).substr(0, 60000));
  TEST_ASSERT_EQUAL(Event::None, r.reader.next());
  r.give(interleaved(0, big).substr(60000) + interleaved(1, "ok"));
  TEST_ASSERT_EQUAL(Event::Frame, r.reader.next());
  TEST_ASSERT_EQUAL(65535, r.reader.frameSize());
  TEST_ASSERT_EQUAL(Event::Frame, r.reader.next());
  TEST_ASSERT_EQUAL_STRING("ok", r.frame().c_str());
}

void test_it_finds_its_way_back_after_garbage_between_frames() {
  Reader r;
  std::string rtp = std::string("\x80\x60\x00\x01", 4) + std::string(20, 'a');
  r.give(interleaved(0, rtp) + "\x01\x02$\x77garbage" + interleaved(0, rtp) + "\x05\x05RTSP/1.0 200 OK\r\nCSeq: 1\r\n\r\n");
  TEST_ASSERT_EQUAL(Event::Frame, r.reader.next());
  TEST_ASSERT_EQUAL(Event::Frame, r.reader.next());
  TEST_ASSERT_TRUE(rtp == r.frame());
  TEST_ASSERT_EQUAL(Event::Message, r.reader.next());
  TEST_ASSERT_EQUAL(200, r.reader.message().status);
}

void test_a_request_from_the_camera_is_told_apart() {
  Reader r;
  r.give("OPTIONS rtsp://10.0.0.9/ RTSP/1.0\r\nCSeq: 11\r\n\r\n");
  TEST_ASSERT_EQUAL(Event::Message, r.reader.next());
  TEST_ASSERT_TRUE(r.reader.message().request);
  TEST_ASSERT_EQUAL(11, r.reader.message().cseq);
}

void test_answers_without_end_are_refused() {
  Reader endless;
  endless.give("RTSP/1.0 200 OK\r\nX: " + std::string(20000, 'a'));
  TEST_ASSERT_EQUAL(Event::Failed, endless.reader.next());
  for (const char* length : {"99999999", "-1", "18446744073709551617", "abc"}) {
    Reader r;
    r.give(std::string("RTSP/1.0 200 OK\r\nContent-Length: ") + length + "\r\n\r\n");
    Event e = r.reader.next();
    TEST_ASSERT_TRUE_MESSAGE(e == Event::Failed || (e == Event::Message && r.reader.message().body.empty()), length);
  }
  Reader web;
  web.give("HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\n\r\n");
  TEST_ASSERT_EQUAL(Event::Failed, web.reader.next());
}

void test_control_addresses_are_resolved_like_cameras_expect() {
  const std::string base = "rtsp://10.0.0.5:554/live/";
  TEST_ASSERT_EQUAL_STRING("rtsp://10.0.0.5:554/live/track1", controlUrl(base, "track1").c_str());
  TEST_ASSERT_EQUAL_STRING("rtsp://10.0.0.5:554/live/trackID=0", controlUrl("rtsp://10.0.0.5:554/live", "trackID=0").c_str());
  TEST_ASSERT_EQUAL_STRING(base.c_str(), controlUrl(base, "*").c_str());
  TEST_ASSERT_EQUAL_STRING(base.c_str(), controlUrl(base, "").c_str());
  TEST_ASSERT_EQUAL_STRING("RTSP://10.0.0.5/x/track1", controlUrl(base, "RTSP://10.0.0.5/x/track1").c_str());
  TEST_ASSERT_EQUAL_STRING("rtsp://10.0.0.5:554/track1", controlUrl(base, "/track1").c_str());
  // The track goes after the query.
  TEST_ASSERT_EQUAL_STRING("rtsp://10.0.0.5/cam/realmonitor?channel=1&subtype=0/trackID=0",
                           controlUrl("rtsp://10.0.0.5/cam/realmonitor?channel=1&subtype=0", "trackID=0").c_str());
  // Nothing that would break out of the request line.
  TEST_ASSERT_EQUAL_STRING(base.c_str(), controlUrl(base, "track1 RTSP/1.0").c_str());
}

void test_the_transport_the_camera_chose() {
  RtspTransport t = parseTransport("RTP/AVP/TCP;unicast;interleaved=2-3;ssrc=1234");
  TEST_ASSERT_TRUE(t.tcp);
  TEST_ASSERT_EQUAL(2, t.channel);
  t = parseTransport("rtp/avp;UNICAST;client_port=5000-5001; Server_Port=6970-6971;source=10.0.0.5");
  TEST_ASSERT_FALSE(t.tcp);
  TEST_ASSERT_EQUAL(6971, t.serverRtcpPort);
  t = parseTransport("RTP/AVP/UDP;server_port=6970");
  TEST_ASSERT_EQUAL(6971, t.serverRtcpPort);
  t = parseTransport("RTP/AVP/TCP;interleaved=999-1000");
  TEST_ASSERT_EQUAL(-1, t.channel);
  TEST_ASSERT_EQUAL(0, parseTransport("RTP/AVP;server_port=99999999").serverRtcpPort);
  parseTransport("");
  parseTransport(";;;=;interleaved=");
}

void test_a_server_name_is_safe_to_log() {
  TEST_ASSERT_EQUAL_STRING("Rtsp Server/2.0", safeServerName("Rtsp Server/2.0", {"cam.local"}).c_str());
  TEST_ASSERT_EQUAL_STRING("none", safeServerName("", {}).c_str());
  TEST_ASSERT_EQUAL_STRING("hidden", safeServerName("Cam at CAM.local", {"cam.local"}).c_str());
  TEST_ASSERT_EQUAL_STRING("Cam # v1.2", safeServerName("Cam 00A1B2C3D4E5 v1.2", {}).c_str());
  TEST_ASSERT_EQUAL_STRING("Cam #", safeServerName("Cam 192.168.1.50", {}).c_str());
  TEST_ASSERT_EQUAL_STRING("Cam #", safeServerName("Cam 00:a1:b2:c3:d4:e5", {}).c_str());
  TEST_ASSERT_EQUAL_STRING("a s b", safeServerName("a\x01\"<%s>\xff" "b", {}).c_str());
  TEST_ASSERT_LESS_OR_EQUAL(40, safeServerName(std::string(500, 'z'), {}).size());
}

const char* kSdp =
    "v=0\r\no=- 1 1 IN IP4 10.0.0.5\r\ns=cam\r\nt=0 0\r\na=control:*\r\n"
    "m=audio 0 RTP/AVP 8\r\na=control:track2\r\na=rtpmap:8 PCMA/8000\r\n"
    "m=video 0 RTP/AVP 96\r\nb=AS:5000\r\na=control:track1\r\na=rtpmap:96 H264/90000\r\n"
    "a=fmtp:96 packetization-mode=1;profile-level-id=640028; sprop-parameter-sets=Z2QAKA==,aO4=\r\n"
    "m=application 0 RTP/AVP 107\r\na=control:track3\r\na=rtpmap:107 vnd.onvif.metadata/90000\r\n";

void test_the_video_track_is_picked_from_the_description() {
  Sdp sdp;
  TEST_ASSERT_TRUE(parseSdp(kSdp, sdp));
  TEST_ASSERT_EQUAL_STRING("*", sdp.control.c_str());
  TEST_ASSERT_EQUAL(VideoCodec::H264, sdp.video.codec);
  TEST_ASSERT_EQUAL(96, sdp.video.payloadType);
  TEST_ASSERT_EQUAL(90000, sdp.video.clockRate);
  TEST_ASSERT_EQUAL_STRING("track1", sdp.video.control.c_str());
  TEST_ASSERT_EQUAL(1, sdp.video.packetizationMode);
  TEST_ASSERT_EQUAL(2, sdp.video.parameterSets.size());
  TEST_ASSERT_EQUAL_HEX8(0x67, sdp.video.parameterSets[0][0]);
  TEST_ASSERT_EQUAL(4, sdp.video.parameterSets[0].size());
  TEST_ASSERT_EQUAL_HEX8(0x68, sdp.video.parameterSets[1][0]);
}

void test_descriptions_with_less_in_them() {
  Sdp sdp;
  // Bare line feeds, lower case, no fmtp, no control anywhere.
  TEST_ASSERT_TRUE(parseSdp("v=0\nm=video 0 RTP/AVP 35\na=rtpmap:35 h264/90000\n", sdp));
  TEST_ASSERT_EQUAL(VideoCodec::H264, sdp.video.codec);
  TEST_ASSERT_EQUAL(0, sdp.video.parameterSets.size());
  TEST_ASSERT_EQUAL_STRING("", sdp.video.control.c_str());
  // No rtpmap: the fmtp gives H.264 away; payload type 26 is JPEG by itself.
  TEST_ASSERT_TRUE(parseSdp("v=0\r\nm=video 0 RTP/AVP 96\r\na=fmtp:96 packetization-mode=1\r\n", sdp));
  TEST_ASSERT_EQUAL(VideoCodec::H264, sdp.video.codec);
  TEST_ASSERT_TRUE(parseSdp("v=0\r\nm=video 0 RTP/AVP 26\r\na=x-dimensions:1920,1080\r\n", sdp));
  TEST_ASSERT_EQUAL(VideoCodec::Jpeg, sdp.video.codec);
  TEST_ASSERT_EQUAL(1920, sdp.video.width);
  TEST_ASSERT_EQUAL(1080, sdp.video.height);
}

void test_h264_is_preferred_and_h265_recognised() {
  Sdp sdp;
  TEST_ASSERT_TRUE(parseSdp("v=0\r\nm=video 0 RTP/AVP 98\r\na=rtpmap:98 H265/90000\r\n"
                            "m=video 0 RTP/AVP 96\r\na=rtpmap:96 H264/90000\r\na=control:b\r\n", sdp));
  TEST_ASSERT_EQUAL(VideoCodec::H264, sdp.video.codec);
  TEST_ASSERT_EQUAL_STRING("b", sdp.video.control.c_str());
  TEST_ASSERT_TRUE(parseSdp("v=0\r\nm=video 0 RTP/AVP 98\r\na=rtpmap:98 H265/90000\r\n", sdp));
  TEST_ASSERT_EQUAL(VideoCodec::H265, sdp.video.codec);
  TEST_ASSERT_TRUE(parseSdp("v=0\r\nm=video 0 RTP/AVP 98\r\na=rtpmap:98 HEVC/90000\r\n", sdp));
  TEST_ASSERT_EQUAL(VideoCodec::H265, sdp.video.codec);
  TEST_ASSERT_TRUE(parseSdp("v=0\r\nm=video 0 RTP/AVP 98\r\na=rtpmap:98 MP4V-ES/90000\r\n", sdp));
  TEST_ASSERT_EQUAL(VideoCodec::Other, sdp.video.codec);
}

void test_descriptions_without_video_or_garbled() {
  Sdp sdp;
  TEST_ASSERT_FALSE(parseSdp("", sdp));
  TEST_ASSERT_FALSE(parseSdp("v=0\r\nm=audio 0 RTP/AVP 0\r\n", sdp));
  TEST_ASSERT_FALSE(parseSdp("<html>", sdp));
  parseSdp("m=video\r\na=rtpmap:\r\na=fmtp:\r\na=fmtp:96\r\n", sdp);
  parseSdp("m=video 0 RTP/AVP 999999999999\r\na=rtpmap:96 H264/99999999999999\r\na=x-dimensions:-5,999999\r\n", sdp);
  TEST_ASSERT_GREATER_THAN(0, sdp.video.clockRate);
  // A huge one, with far too many parameter sets.
  std::string many = "v=0\r\nm=video 0 RTP/AVP 96\r\na=rtpmap:96 H264/90000\r\na=fmtp:96 sprop-parameter-sets=";
  for (int i = 0; i < 5000; ++i) many += "Z2QAKA==,";
  TEST_ASSERT_TRUE(parseSdp(many, sdp));
  TEST_ASSERT_LESS_OR_EQUAL(16, sdp.video.parameterSets.size());
}

void test_base64_is_decoded_whatever_its_padding() {
  TEST_ASSERT_EQUAL_STRING("foobar", unbase64("Zm9vYmFy").c_str());
  TEST_ASSERT_EQUAL_STRING("fo", unbase64("Zm8=").c_str());
  TEST_ASSERT_EQUAL_STRING("fo", unbase64("Zm8").c_str());
  TEST_ASSERT_EQUAL_STRING("", unbase64("!").c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_an_answer_is_read_with_its_headers_and_body);
  RUN_TEST(test_lower_case_headers_bare_line_feeds_and_no_space_after_the_colon);
  RUN_TEST(test_a_session_without_a_timeout_lasts_a_minute);
  RUN_TEST(test_images_and_answers_mixed_and_cut_anywhere_come_out_the_same);
  RUN_TEST(test_the_largest_interleaved_frame_fits);
  RUN_TEST(test_it_finds_its_way_back_after_garbage_between_frames);
  RUN_TEST(test_a_request_from_the_camera_is_told_apart);
  RUN_TEST(test_answers_without_end_are_refused);
  RUN_TEST(test_control_addresses_are_resolved_like_cameras_expect);
  RUN_TEST(test_the_transport_the_camera_chose);
  RUN_TEST(test_a_server_name_is_safe_to_log);
  RUN_TEST(test_the_video_track_is_picked_from_the_description);
  RUN_TEST(test_descriptions_with_less_in_them);
  RUN_TEST(test_h264_is_preferred_and_h265_recognised);
  RUN_TEST(test_descriptions_without_video_or_garbled);
  RUN_TEST(test_base64_is_decoded_whatever_its_padding);
  return UNITY_END();
}
