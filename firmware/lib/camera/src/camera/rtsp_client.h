#pragma once

// The Camera relay's RTSP client (ADR 0016), without its sockets: it is given
// what came from the camera and the time, and says what to send. From
// OPTIONS to TEARDOWN, over TCP (interleaved) or UDP, then H.264 to
// fragmented MP4 or JPEG to multipart, never decoded.
//
// Most cameras can't be tested by the project, so it accepts what common ones
// are known to do, and each stage leaves one line for the Diagnostic report.
// Those lines never hold anything the camera sent as is.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "camera/fmp4.h"
#include "camera/h264.h"
#include "camera/http_auth.h"
#include "camera/relay.h"
#include "camera/rtp.h"
#include "camera/rtp_jpeg.h"
#include "camera/rtsp.h"
#include "camera/sdp.h"

namespace camera {

// Keeps the log readable while the page tries again every few seconds: a line
// already logged for its stage isn't repeated for ten minutes.
class StageLog {
 public:
  enum Stage { Connection, Options, Describe, Video, Setup, Play, Picture, Problem, Close, kStages };
  static constexpr uint32_t kRepeatMs = 10 * 60 * 1000;

  // Whether to log `key` now; `skipped`: how often it was held back since the last time.
  bool fresh(Stage stage, const std::string& key, uint32_t nowMs, unsigned& skipped);
  void clear();  // another camera: everything is news

 private:
  static constexpr int kKept = 4;
  struct Line {
    std::string key;
    uint32_t at = 0;
    unsigned skipped = 0;
  };
  Line lines_[kStages][kKept];
  int next_[kStages] = {};
};

// Decides which pictures go into the phone's buffer: whole ones only. When
// the phone doesn't keep up, nothing until the next key picture, so the image
// skips instead of falling behind.
class PictureGate {
 public:
  static constexpr uint32_t kMaxBehindMs = 1500;
  static constexpr size_t kCaughtUpBytes = 8 * 1024;

  // `queued` and `space`: bytes waiting in the buffer and room left in it.
  bool admit(size_t n, bool key, size_t queued, size_t space, uint32_t nowMs);

 private:
  bool started_ = false;
  bool needKey_ = true;
  uint32_t caughtUp_ = 0;
};

// Where the client's pictures and log lines go.
class RtspOutput {
 public:
  virtual ~RtspOutput() = default;
  // The pictures are about to come, with this Content-Type. False: no memory.
  virtual bool begin(const std::string& contentType) = 0;
  // Whether there is room now for `n` bytes (see PictureGate); then write()
  // takes exactly those.
  virtual bool admit(size_t n, bool key) = 0;
  virtual void write(const std::string& head, const uint8_t* data, size_t n) = 0;
  // `key`: `text` without what changes every time (see StageLog).
  virtual void log(StageLog::Stage stage, const std::string& key, const std::string& text) = 0;
};

class RtspClient : private PictureSink {
 public:
  static constexpr uint32_t kAnswerMs = 4000;
  static constexpr uint32_t kSilentMs = 2500;     // after PLAY, before trying the other transport
  static constexpr uint32_t kFirstPictureMs = 16000;  // some cameras send few key pictures
  static constexpr uint32_t kStalledMs = 8000;    // no picture any more
  static constexpr uint32_t kReportMs = 5000;

  struct Options {
    Target target;
    std::string user, password;  // only to keep them out of the log
    bool udp = false;
    int rtpPort = 0;    // UDP: our even port, RTCP on the next one
    uint32_t self = 0;  // random, names us in RTCP
    std::function<std::string()> nonce;  // random letters and digits, new each time
  };
  struct Memory {
    uint8_t* reader;   // RtspReader::kBufferBytes
    uint8_t* picture;  // pictureBytes
    size_t pictureBytes;
    uint8_t* reorder;  // ReorderBuffer::kBufferBytes, UDP only
  };

  // How it ended, for the caller to act on.
  enum class End {
    None,       // still going
    Error,      // error(): what the phone gets
    Reconnect,  // connect again (the camera hung up after asking for the login)
    UseUdp,     // connect again with `udp`
    Closed,     // after some pictures
  };

  // `auth` outlives the connection: it knows what the camera asked for.
  RtspClient(Options options, Memory memory, Authenticator& auth, RtspOutput& output);

  void start(uint32_t nowMs);  // connected
  // Bytes from the TCP connection go into reader().room() and commit(), then:
  RtspReader& reader() { return reader_; }
  void received(uint32_t nowMs);
  void disconnected();  // the camera closed the connection
  void rtp(const uint8_t* data, size_t n, uint32_t nowMs);  // from UDP
  void rtcp(const uint8_t* data, size_t n);
  void tick(uint32_t nowMs);  // several times a second

  std::string takeOutgoing();  // for the TCP connection
  std::string takeReport();    // RTCP for the camera's reportPort() over UDP
  int reportPort() const { return reportPort_; }
  std::string teardown();      // the last thing to send, "" when there is nothing to end

  End end() const { return end_; }
  RelayError error() const { return error_; }
  bool begun() const { return begun_; }
  const char* reason() const { return reason_; }

  uint32_t pictures() const { return pictures_; }
  uint32_t dropped() const { return dropped_; }  // the phone was too slow
  uint32_t lost() const { return stats_.lost(); }
  uint64_t bytes() const { return bytes_; }

 private:
  enum class Step { None, Options, Describe, Setup, Play, KeepAlive };
  struct Request {
    Step step = Step::None;
    std::string method, url, headers;
    int cseq = 0;
  };

  void send(Step step, const char* method, const std::string& url, const std::string& headers);
  void sendAgain(Request& request);
  void message(const RtspMessage& m);
  void described(const RtspMessage& m);
  void setUp();
  void settled(const RtspMessage& m);
  void setupRefused(int status);
  void play();
  void keepAlive();
  void packet(const uint8_t* data, size_t n);
  void picture(const uint8_t* data, size_t n, bool key, uint32_t timestamp) override;
  void finish(End end, const char* reason, RelayError error = RelayError::None);
  void problem(RelayError error, const std::string& what);
  std::string session() const;
  static const char* stepName(Step step);

  Options options_;
  Memory memory_;
  Authenticator& auth_;
  RtspOutput& output_;
  RtspReader reader_;
  ReorderBuffer reorder_;
  uint32_t now_ = 0, startedAt_ = 0, sentAt_ = 0;
  std::string outgoing_, report_;

  Request pending_;    // waiting for its answer
  Request keepAlive_;  // the last one, whose answer may never come
  int cseq_ = 0;
  std::string server_;
  bool redirected_ = false;
  bool askedLogin_ = false;  // the pending request was sent again with a login

  std::string url_;       // of the camera's address
  std::string base_;      // what the description's relative addresses start from
  std::string aggregate_; // the whole session
  std::string track_;
  bool otherTrack_ = false, otherPlay_ = false;  // second tries made
  SdpVideo video_;
  std::string session_;
  int sessionTimeout_ = 60;
  bool getParameter_ = false;
  int channel_ = 0;
  int reportPort_ = 0;

  bool playing_ = false;
  uint32_t playedAt_ = 0, keptAliveAt_ = 0, reportedAt_ = 0, pictureAt_ = 0;
  RtpStats stats_;
  int payloadType_ = -1;
  int otherType_ = 0;  // packets of another payload type, before any of the right one

  ParameterSets sets_;
  std::unique_ptr<H264Depacketizer> h264_;
  std::unique_ptr<JpegDepacketizer> jpeg_;
  std::unique_ptr<Fmp4Muxer> muxer_;
  std::string codec_;
  uint32_t headerVersion_ = 0;
  bool needHeader_ = true;
  bool begun_ = false;

  uint32_t pictures_ = 0, dropped_ = 0;
  uint32_t tooLargeLogged_ = 0;
  uint64_t bytes_ = 0;
  End end_ = End::None;
  RelayError error_ = RelayError::None;
  const char* reason_ = "";
};

}  // namespace camera
