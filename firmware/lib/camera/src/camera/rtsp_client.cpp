#include "camera/rtsp_client.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace camera {

namespace {

constexpr int kOtherTypePackets = 20;

std::string urlOf(const Target& target) {
  std::string host = target.host.find(':') != std::string::npos ? "[" + target.host + "]" : target.host;
  if (target.port != 554) host += ":" + std::to_string(target.port);
  return "rtsp://" + host + target.path;
}

bool absolute(const std::string& url) {
  static const char kScheme[] = "rtsp://";
  if (url.size() < 8 || !sendable(url)) return false;
  for (int i = 0; i < 7; ++i) {
    if (std::tolower(static_cast<unsigned char>(url[i])) != kScheme[i]) return false;
  }
  return true;
}

std::string sizeText(int width, int height) { return std::to_string(width) + "x" + std::to_string(height); }

}  // namespace

// --- Log ---------------------------------------------------------------------------

bool StageLog::fresh(Stage stage, const std::string& key, uint32_t nowMs, unsigned& skipped) {
  skipped = 0;
  for (Line& line : lines_[stage]) {
    if (line.key != key) continue;
    if (nowMs - line.at < kRepeatMs) {
      ++line.skipped;
      return false;
    }
    skipped = line.skipped;
    line.skipped = 0;
    line.at = nowMs;
    return true;
  }
  Line& line = lines_[stage][next_[stage]];
  next_[stage] = (next_[stage] + 1) % kKept;
  line.key = key;
  line.at = nowMs;
  line.skipped = 0;
  return true;
}

void StageLog::clear() {
  for (auto& stage : lines_) {
    for (Line& line : stage) line = Line{};
  }
}

// --- Slow phones ---------------------------------------------------------------------

bool PictureGate::admit(size_t n, bool key, size_t queued, size_t space, uint32_t nowMs) {
  if (!started_ || queued <= kCaughtUpBytes) caughtUp_ = nowMs;
  started_ = true;
  const bool behind = nowMs - caughtUp_ > kMaxBehindMs;
  if (n > space || behind || (needKey_ && !key)) {
    needKey_ = true;
    return false;
  }
  needKey_ = false;
  return true;
}

// --- The conversation ------------------------------------------------------------------

RtspClient::RtspClient(Options options, Memory memory, Authenticator& auth, RtspOutput& output)
    : options_(std::move(options)),
      memory_(memory),
      auth_(auth),
      output_(output),
      reader_(memory.reader, RtspReader::kBufferBytes),
      reorder_(memory.reorder) {}

const char* RtspClient::stepName(Step step) {
  switch (step) {
    case Step::Options: return "OPTIONS";
    case Step::Describe: return "DESCRIBE";
    case Step::Setup: return "SETUP";
    case Step::Play: return "PLAY";
    case Step::KeepAlive: return "keepalive";
    case Step::None: break;
  }
  return "";
}

void RtspClient::finish(End end, const char* reason, RelayError error) {
  if (end_ != End::None) return;
  end_ = end;
  reason_ = reason;
  error_ = error;
}

void RtspClient::problem(RelayError error, const std::string& what) {
  if (end_ != End::None) return;
  output_.log(StageLog::Problem, what, what);
  finish(End::Error, "", error);
}

std::string RtspClient::session() const { return session_.empty() ? "" : "Session: " + session_ + "\r\n"; }

void RtspClient::sendAgain(Request& request) {
  request.cseq = ++cseq_;
  outgoing_ += rtspRequest(request.method, request.url, request.cseq,
                           auth_.header(request.method, request.url, options_.nonce()) + request.headers);
  sentAt_ = now_;
}

void RtspClient::send(Step step, const char* method, const std::string& url, const std::string& headers) {
  Request& request = step == Step::KeepAlive ? keepAlive_ : pending_;
  request.step = step;
  request.method = method;
  request.url = url;
  request.headers = headers;
  askedLogin_ = false;
  sendAgain(request);
}

void RtspClient::start(uint32_t nowMs) {
  now_ = startedAt_ = nowMs;
  url_ = urlOf(options_.target);
  send(Step::Options, "OPTIONS", url_, "");
}

void RtspClient::received(uint32_t nowMs) {
  now_ = nowMs;
  while (end_ == End::None) {
    switch (reader_.next()) {
      case RtspReader::Event::None: return;
      case RtspReader::Event::Failed:
        if (begun_) finish(End::Closed, "garbled answer");
        else problem(RelayError::BadResponse, "the answer isn't RTSP");
        return;
      case RtspReader::Event::Message: message(reader_.message()); break;
      case RtspReader::Event::Frame:
        if (!playing_ && pending_.step != Step::Play) break;
        if (reader_.channel() == channel_ + 1) rtcp(reader_.frame(), reader_.frameSize());
        else packet(reader_.frame(), reader_.frameSize());  // whatever channel it said: the payload type tells
        break;
    }
  }
}

void RtspClient::disconnected() {
  if (begun_) return finish(End::Closed, "camera closed the connection");
  if (askedLogin_) return finish(End::Reconnect, "");
  if (playing_ && !options_.udp && stats_.received() == 0) return finish(End::UseUdp, "");
  problem(RelayError::Unreachable, std::string("the camera hung up after ") +
                                       stepName(playing_ ? Step::Play : pending_.step));
}

void RtspClient::message(const RtspMessage& m) {
  if (m.request) {
    outgoing_ += "RTSP/1.0 200 OK\r\nCSeq: " + std::to_string(std::max(0, m.cseq)) + "\r\n\r\n";
    return;
  }
  const bool forKeepAlive = keepAlive_.step != Step::None && m.cseq == keepAlive_.cseq;
  if (forKeepAlive) {
    if (m.status == 401) {
      if (auth_.challenged(m.authenticate)) sendAgain(keepAlive_);
      return;
    }
    if (m.status == 454) return finish(End::Closed, "session forgotten by the camera");
    if (m.status < 300) auth_.accepted();
    else getParameter_ = false;  // it announced it, but OPTIONS it is
    keepAlive_.step = Step::None;
    return;
  }
  // No CSeq at all: it can only be the answer we wait for.
  if (pending_.step == Step::None || (m.cseq >= 0 && m.cseq != pending_.cseq) || m.status < 200) return;
  const Step step = pending_.step;
  if (server_.empty() && !m.server.empty()) {
    server_ = safeServerName(m.server, {options_.target.host, options_.user, options_.password});
  }
  const std::string status = std::to_string(m.status);

  if (m.status == 401) {
    const bool again = auth_.challenged(m.authenticate);
    std::string text = std::string(stepName(step)) + " 401, login asked for: " +
                       (again ? auth_.schemeName() : options_.user.empty() ? "none saved" : "refused");
    output_.log(StageLog::Describe, text, text);
    if (!again) return finish(End::Error, "", RelayError::Auth);
    askedLogin_ = true;
    sendAgain(pending_);
    return;
  }
  // OPTIONS is open on most cameras: its answer says nothing about the login,
  // unless the camera had just asked for it.
  const bool judged = step != Step::Options || askedLogin_;
  askedLogin_ = false;
  if (m.status == 403) return problem(RelayError::Auth, std::string(stepName(step)) + " 403, refused");
  if (m.status < 300 && judged) auth_.accepted();
  if (!m.session.empty() && sendable(m.session)) {
    session_ = m.session;
    sessionTimeout_ = m.sessionTimeout;
  }

  pending_.step = Step::None;
  switch (step) {
    case Step::Options: {
      // Whatever it says: some don't know OPTIONS.
      getParameter_ = m.publicMethods.find("GET_PARAMETER") != std::string::npos;
      std::string text = "OPTIONS " + status + ", server: " + (server_.empty() ? "not named" : server_);
      output_.log(StageLog::Options, text, text);
      send(Step::Describe, "DESCRIBE", url_, "Accept: application/sdp\r\n");
      break;
    }
    case Step::Describe: described(m); break;
    case Step::Setup:
      if (m.status < 300) settled(m);
      else setupRefused(m.status);
      break;
    case Step::Play:
      if (m.status < 300) {
        output_.log(StageLog::Play, "PLAY " + status, "PLAY " + status);
        playing_ = true;
        playedAt_ = keptAliveAt_ = now_;
        reportedAt_ = now_ - kReportMs;
      } else if (!otherPlay_) {
        // Some want the track's address, or no Range.
        otherPlay_ = true;
        output_.log(StageLog::Play, "PLAY " + status, "PLAY " + status + ", trying the track alone");
        send(Step::Play, "PLAY", track_, session());
      } else {
        problem(RelayError::BadResponse, "PLAY " + status);
      }
      break;
    case Step::KeepAlive:
    case Step::None: break;
  }
}

void RtspClient::described(const RtspMessage& m) {
  const std::string status = std::to_string(m.status);
  if (m.status >= 300 && m.status < 400 && !redirected_) {
    // Followed on the same camera only: another one must not get the login.
    Target next;
    if (absolute(m.location) && parseTarget(m.location, next) && next.host == options_.target.host &&
        next.port == options_.target.port) {
      redirected_ = true;
      url_ = urlOf(next);
      send(Step::Describe, "DESCRIBE", url_, "Accept: application/sdp\r\n");
      return;
    }
    return problem(RelayError::BadResponse, "DESCRIBE " + status + ", sent elsewhere");
  }
  if (m.status >= 300) return problem(RelayError::BadResponse, "DESCRIBE " + status);
  Sdp sdp;
  if (!parseSdp(m.body, sdp)) return problem(RelayError::Codec, "DESCRIBE " + status + ", no video in the description");
  video_ = sdp.video;
  for (const std::string& nal : video_.parameterSets) sets_.add(nal);
  std::string text = "DESCRIBE " + status + ", " + codecName(video_.codec);
  if (video_.codec == VideoCodec::H264) {
    text += ", packetization mode " + std::to_string(video_.packetizationMode) +
            (sets_.ready() ? ", parameter sets given" : ", no parameter sets yet");
  }
  output_.log(StageLog::Describe, text, text);
  if (video_.codec == VideoCodec::H265) return finish(End::Error, "", RelayError::H265);
  if (video_.codec == VideoCodec::Other) return finish(End::Error, "", RelayError::Codec);

  base_ = absolute(m.contentBase)       ? m.contentBase
          : absolute(m.contentLocation) ? m.contentLocation
                                        : url_;
  aggregate_ = controlUrl(base_, sdp.control);
  // An absolute session address also carries the tracks.
  if (absolute(sdp.control)) base_ = sdp.control;
  track_ = controlUrl(base_, video_.control);
  payloadType_ = video_.payloadType;
  setUp();
}

void RtspClient::setUp() {
  std::string transport = "Transport: RTP/AVP/TCP;unicast;interleaved=0-1\r\n";
  if (options_.udp) {
    transport = "Transport: RTP/AVP;unicast;client_port=" + std::to_string(options_.rtpPort) + "-" +
                std::to_string(options_.rtpPort + 1) + "\r\n";
  }
  send(Step::Setup, "SETUP", track_, transport + session());
}

void RtspClient::setupRefused(int status) {
  const std::string text =
      std::string("SETUP over ") + (options_.udp ? "UDP " : "TCP ") + std::to_string(status);
  output_.log(StageLog::Setup, text, text);
  // Perhaps not the transport but the track's address, made from a wrong base.
  const std::string other = controlUrl(url_, video_.control);
  if (status != 461 && !otherTrack_ && other != track_) {
    otherTrack_ = true;
    track_ = other;
    return setUp();
  }
  if (!options_.udp) return finish(End::UseUdp, "");
  finish(End::Error, "", RelayError::BadResponse);
}

void RtspClient::settled(const RtspMessage& m) {
  const RtspTransport transport = parseTransport(m.transport);
  if (!options_.udp && !m.transport.empty() && !transport.tcp) {
    output_.log(StageLog::Setup, "SETUP not TCP", "SETUP over TCP 200, but the camera chose UDP");
    return finish(End::UseUdp, "");
  }
  if (options_.udp && transport.tcp) options_.udp = false;  // it insists on TCP
  if (transport.channel >= 0) channel_ = transport.channel;
  reportPort_ = transport.serverRtcpPort;
  const std::string text = std::string("SETUP over ") + (options_.udp ? "UDP " : "TCP ") + std::to_string(m.status);
  output_.log(StageLog::Setup, text, text);
  play();
}

void RtspClient::play() {
  if (video_.codec == VideoCodec::Jpeg) {
    jpeg_ = std::make_unique<JpegDepacketizer>(memory_.picture, memory_.pictureBytes, video_.width, video_.height,
                                               static_cast<PictureSink&>(*this));
  } else {
    h264_ = std::make_unique<H264Depacketizer>(memory_.picture, memory_.pictureBytes, sets_,
                                               static_cast<PictureSink&>(*this));
    muxer_ = std::make_unique<Fmp4Muxer>(video_.clockRate);
  }
  send(Step::Play, "PLAY", aggregate_, session() + "Range: npt=0.000-\r\n");
}

void RtspClient::keepAlive() {
  keptAliveAt_ = now_;
  send(Step::KeepAlive, getParameter_ ? "GET_PARAMETER" : "OPTIONS", aggregate_, session());
}

std::string RtspClient::teardown() {
  if (session_.empty()) return "";
  Request request{Step::None, "TEARDOWN", aggregate_, session(), 0};
  outgoing_.clear();
  sendAgain(request);
  session_.clear();
  return takeOutgoing();
}

std::string RtspClient::takeOutgoing() { return std::exchange(outgoing_, std::string()); }
std::string RtspClient::takeReport() { return std::exchange(report_, std::string()); }

void RtspClient::tick(uint32_t nowMs) {
  now_ = nowMs;
  if (options_.udp) {
    reorder_.tick(nowMs, [this](const uint8_t* data, size_t n) { packet(data, n); });
  }
  if (end_ != End::None) return;
  if (pending_.step != Step::None && now_ - sentAt_ > kAnswerMs) {
    if (pending_.step == Step::Play && stats_.received() > 0) {
      pending_.step = Step::None;  // the pictures come: that is an answer
      playing_ = true;
      playedAt_ = keptAliveAt_ = reportedAt_ = now_;
    } else {
      return problem(RelayError::Unreachable, std::string("no answer to ") + stepName(pending_.step));
    }
  }
  if (!playing_) return;

  const uint32_t tooLarge = h264_ ? h264_->tooLarge() : jpeg_->tooLarge();
  if (tooLarge > tooLargeLogged_) {
    tooLargeLogged_ = tooLarge;
    output_.log(StageLog::Problem, "too large",
                "picture over " + std::to_string(memory_.pictureBytes / 1024) + " KB left out");
  }
  if (stats_.received() == 0 && now_ - playedAt_ > kSilentMs) {
    if (options_.udp) return problem(RelayError::Silent, "nothing came over UDP");
    output_.log(StageLog::Problem, "no TCP", "nothing came over TCP, trying UDP");
    return finish(End::UseUdp, "");
  }
  if (!begun_ && now_ - startedAt_ > kFirstPictureMs) {
    if (tooLarge > 0) return problem(RelayError::TooLarge, "only pictures too large");
    if (jpeg_ && jpeg_->unsupported() > 0) return problem(RelayError::Codec, "a kind of JPEG over RTP not known");
    const char* what = !h264_             ? "no whole picture"
                       : !sets_.ready()   ? "no parameter sets (SPS, PPS)"
                       : h264_->sawKey()  ? "no whole key picture"
                                          : "no key picture";
    return problem(RelayError::Silent, std::string(what) + " in " + std::to_string(stats_.received()) + " packets, " +
                                           std::to_string(stats_.lost()) + " lost");
  }
  if (begun_ && now_ - pictureAt_ > kStalledMs) return finish(End::Closed, "no picture any more");
  // Well before the session ends, and often enough for those that lie about it.
  const uint32_t every = static_cast<uint32_t>(std::clamp(sessionTimeout_ / 2, 5, 25)) * 1000;
  if (now_ - keptAliveAt_ >= every) keepAlive();
  if (now_ - reportedAt_ >= kReportMs) {
    reportedAt_ = now_;
    const std::string report = stats_.report(options_.self);
    if (options_.udp) {
      report_ = report;
    } else {
      outgoing_ += '$';
      outgoing_ += static_cast<char>(channel_ + 1);
      outgoing_ += static_cast<char>(report.size() >> 8);
      outgoing_ += static_cast<char>(report.size());
      outgoing_ += report;
    }
  }
}

// --- The pictures ----------------------------------------------------------------------

void RtspClient::rtp(const uint8_t* data, size_t n, uint32_t nowMs) {
  now_ = nowMs;
  if (end_ != End::None || (!h264_ && !jpeg_)) return;
  reorder_.push(data, n, nowMs, [this](const uint8_t* packetData, size_t size) { packet(packetData, size); });
}

void RtspClient::rtcp(const uint8_t* data, size_t n) {
  if (begun_ && rtcpBye(data, n)) finish(End::Closed, "camera ended the stream");
}

void RtspClient::packet(const uint8_t* data, size_t n) {
  RtpPacket p;
  if (end_ != End::None || !parseRtp(data, n, p)) return;
  if (p.payloadType != payloadType_) {
    // Another number than described: taken once it is clear no other comes.
    if (stats_.received() > 0 || ++otherType_ < kOtherTypePackets) return;
    payloadType_ = p.payloadType;
  }
  stats_.add(p);
  if (h264_) h264_->push(p);
  else if (jpeg_) jpeg_->push(p);
}

void RtspClient::picture(const uint8_t* data, size_t n, bool key, uint32_t timestamp) {
  if (end_ != End::None) return;
  if (h264_ && (!begun_ || (key && sets_.version() != headerVersion_))) {
    const std::string codec = codecString(sets_.info());
    if (begun_ && codec != codec_) return finish(End::Closed, "picture format changed");
    codec_ = codec;
    headerVersion_ = sets_.version();
    needHeader_ = true;
  }
  if (!begun_) {
    const std::string size = h264_ ? sizeText(sets_.info().width, sets_.info().height)
                                   : sizeText(jpeg_->width(), jpeg_->height());
    if (!output_.begin(h264_ ? "video/mp4; codecs=\"" + codec_ + "\"" : kMultipartType)) {
      return problem(RelayError::Busy, "not enough memory for one more image");
    }
    begun_ = true;
    const std::string video = (h264_ ? codec_ : std::string("JPEG")) + " " + size;
    output_.log(StageLog::Picture, video,
                video + ", first key picture after " + std::to_string(now_ - startedAt_) + " ms");
  }
  pictureAt_ = now_;
  std::string header = h264_ && needHeader_ ? muxer_->header(sets_) : "";
  std::string head = h264_ ? "" : multipartHead(n);
  if (!output_.admit(header.size() + (h264_ ? Fmp4Muxer::kFragmentBytes : head.size()) + n, key)) {
    ++dropped_;
    return;
  }
  if (h264_) head = header + muxer_->fragment(n, key, timestamp);
  needHeader_ = false;
  output_.write(head, data, n);
  ++pictures_;
  bytes_ += head.size() + n;
}

}  // namespace camera
