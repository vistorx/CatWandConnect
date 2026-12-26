#pragma once

// RTSP 1.0 (RFC 2326), the camera's side of the conversation: reads its
// answers and the interleaved RTP packets mixed with them from one TCP
// connection. Liberal about line ends, header case and missing headers, as
// cameras are. Everything here comes from the network: every length is
// checked, and nothing of it may be logged as is (it can repeat the address
// or the login).

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace camera {

struct RtspMessage {
  bool request = false;  // the camera asks us something, instead of answering
  int status = 0;
  int cseq = -1;  // -1: not given
  std::string session;
  int sessionTimeout = 60;  // seconds
  std::string transport, contentBase, contentLocation, location, publicMethods, server;
  std::vector<std::string> authenticate;  // the WWW-Authenticate values, for Authenticator
  std::string body;
};

class RtspReader {
 public:
  // Room for the largest interleaved frame and then some.
  static constexpr size_t kBufferBytes = 72 * 1024;

  RtspReader(uint8_t* buffer, size_t size) : buffer_(buffer), size_(size) {}

  // Where the next bytes of the connection go, then how many came. Invalidates frame().
  uint8_t* room(size_t& n);
  void commit(size_t n);

  // Failed: this isn't RTSP, or too long; close the connection.
  enum class Event { None, Message, Frame, Failed };
  Event next();

  const RtspMessage& message() const { return message_; }
  int channel() const { return channel_; }
  const uint8_t* frame() const { return frame_; }
  size_t frameSize() const { return frameSize_; }

 private:
  Event readMessage();

  uint8_t* buffer_;
  size_t size_;
  size_t start_ = 0, end_ = 0;
  bool lost_ = false;  // skipping bytes that are neither a frame nor a message
  bool talked_ = false;
  RtspMessage message_;
  int channel_ = 0;
  const uint8_t* frame_ = nullptr;
  size_t frameSize_ = 0;
};

std::string rtspRequest(const std::string& method, const std::string& url, int cseq, const std::string& headers);

// The address of a track (or of the whole session) from the description's
// `a=control`: absolute, relative to `base`, or `base` itself for "*", "" or
// one that can't go on a request line.
std::string controlUrl(const std::string& base, const std::string& control);

// Whether a text from the camera can go back to it on a request or header line.
bool sendable(const std::string& text);

struct RtspTransport {
  bool tcp = false;
  int channel = -1;        // TCP: RTP's interleaved channel, RTCP on the next one; -1: not given
  int serverRtcpPort = 0;  // UDP: where RTCP goes; 0: not given
};
RtspTransport parseTransport(const std::string& value);

// The camera's Server header made fit for the log: 40 plain characters at
// most, long numbers and addresses replaced by "#", "hidden" when it repeats
// one of `secrets` (host, user name, password), "none" when empty.
std::string safeServerName(const std::string& server, const std::vector<std::string>& secrets);

}  // namespace camera
