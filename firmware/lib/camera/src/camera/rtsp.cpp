#include "camera/rtsp.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace camera {

namespace {

constexpr size_t kMaxHeadBytes = 8 * 1024;
constexpr size_t kMaxBodyBytes = 32 * 1024;
constexpr size_t kMaxValueBytes = 1024;  // a longer header value is ignored
constexpr size_t kMaxChallenges = 4;

std::string lowered(std::string text) {
  for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

std::string trimmed(const std::string& text) {
  size_t start = text.find_first_not_of(" \t\r");
  if (start == std::string::npos) return "";
  return text.substr(start, text.find_last_not_of(" \t\r") - start + 1);
}

// A whole number from 0 to `max`, or -1.
long number(const std::string& text, long max) {
  if (text.empty()) return -1;
  long value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') return -1;
    value = value * 10 + (c - '0');
    if (value > max) return -1;
  }
  return value;
}

// Calls `found(name in lowercase, value)` for each `;`-separated parameter.
template <typename F>
void parameters(const std::string& text, F found) {
  size_t at = 0;
  while (at <= text.size()) {
    size_t end = std::min(text.find(';', at), text.size());
    std::string item = text.substr(at, end - at);
    size_t equals = item.find('=');
    found(lowered(trimmed(item.substr(0, equals))),
          equals == std::string::npos ? std::string() : trimmed(item.substr(equals + 1)));
    at = end + 1;
  }
}

bool upper(uint8_t c) { return (c >= 'A' && c <= 'Z') || c == '_'; }

}  // namespace

bool sendable(const std::string& text) {
  if (text.size() > kMaxValueBytes) return false;
  for (char c : text) {
    if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7f) return false;
  }
  return true;
}

uint8_t* RtspReader::room(size_t& n) {
  frame_ = nullptr;
  frameSize_ = 0;
  if (start_ > 0) {
    std::memmove(buffer_, buffer_ + start_, end_ - start_);
    end_ -= start_;
    start_ = 0;
  }
  n = size_ - end_;
  return buffer_ + end_;
}

void RtspReader::commit(size_t n) { end_ += std::min(n, size_ - end_); }

RtspReader::Event RtspReader::next() {
  while (start_ < end_) {
    const uint8_t* p = buffer_ + start_;
    const size_t n = end_ - start_;
    if (*p == '$') {
      if (n < 4 || (lost_ && n < 5)) return Event::None;
      const size_t length = p[2] << 8 | p[3];
      // Looking for the way back, a '$' could be anything: it must look like RTP.
      if (lost_ && (p[1] > 3 || length < 8 || p[4] >> 6 != 2)) {
        ++start_;
        continue;
      }
      if (n < 4 + length) return Event::None;
      lost_ = false;
      talked_ = true;
      start_ += 4 + length;
      if (length == 0) continue;
      channel_ = p[1];
      frame_ = p + 4;
      frameSize_ = length;
      return Event::Frame;
    }
    if (*p == '\r' || *p == '\n') {
      ++start_;
      continue;
    }
    // "RTSP/1.0 200 OK", or a request: capitals, then a space.
    static const char kVersion[] = "RTSP/";
    size_t same = 0;
    while (same < 5 && same < n && p[same] == static_cast<uint8_t>(kVersion[same])) ++same;
    size_t word = 0;
    while (word < n && word < 16 && upper(p[word])) ++word;
    const bool answer = same == 5;
    const bool request = !lost_ && word >= 4 && word < n && p[word] == ' ';
    if (answer || request) {
      Event event = readMessage();
      if (event != Event::None) lost_ = false;
      return event;
    }
    if (same == n || (!lost_ && word == n && n < 16)) return Event::None;  // not enough of it yet
    if (!talked_) return Event::Failed;  // a web server, or anything else
    lost_ = true;
    ++start_;
  }
  return Event::None;
}

RtspReader::Event RtspReader::readMessage() {
  const char* text = reinterpret_cast<const char*>(buffer_ + start_);
  const size_t n = end_ - start_;
  // The head ends at an empty line, with \r\n or a bare \n.
  size_t headEnd = 0;
  for (size_t i = 0; i < n && i < kMaxHeadBytes; ++i) {
    if (text[i] != '\n') continue;
    size_t after = i + 1;
    if (after < n && text[after] == '\r') ++after;
    if (after < n && text[after] == '\n') {
      headEnd = after + 1;
      break;
    }
  }
  if (headEnd == 0) return n >= kMaxHeadBytes ? Event::Failed : Event::None;

  RtspMessage m;
  size_t length = 0;
  bool first = true;
  size_t at = 0;
  while (at < headEnd) {
    size_t end = at;
    while (text[end] != '\n') ++end;  // the head ends with one
    std::string line(text + at, end - at);
    at = end + 1;
    if (first) {
      first = false;
      m.request = line.compare(0, 5, "RTSP/") != 0;
      if (!m.request) {
        size_t space = line.find(' ');
        if (space == std::string::npos) return Event::Failed;
        m.status = static_cast<int>(number(line.substr(space + 1, 3), 999));
        if (m.status < 100) return Event::Failed;
      }
      continue;
    }
    size_t colon = line.find(':');
    if (colon == std::string::npos || line.size() - colon > kMaxValueBytes) continue;
    std::string name = lowered(trimmed(line.substr(0, colon)));
    std::string value = trimmed(line.substr(colon + 1));
    if (name == "cseq") m.cseq = static_cast<int>(number(value, 100000000));
    else if (name == "content-length") {
      long given = number(value, 100000000);
      if (given > static_cast<long>(kMaxBodyBytes)) return Event::Failed;
      if (given > 0) length = static_cast<size_t>(given);
    }
    else if (name == "session") {
      m.session = trimmed(value.substr(0, value.find(';')));
      parameters(value, [&](const std::string& key, const std::string& v) {
        long seconds = key == "timeout" ? number(v, 86400) : -1;
        if (seconds > 0) m.sessionTimeout = static_cast<int>(seconds);
      });
    }
    else if (name == "transport") m.transport = value;
    else if (name == "content-base") m.contentBase = value;
    else if (name == "content-location") m.contentLocation = value;
    else if (name == "location") m.location = value;
    else if (name == "public") m.publicMethods = value;
    else if (name == "server") m.server = value;
    else if (name == "www-authenticate" && m.authenticate.size() < kMaxChallenges) m.authenticate.push_back(value);
  }
  if (n < headEnd + length) return Event::None;
  m.body.assign(text + headEnd, length);
  start_ += headEnd + length;
  talked_ = true;
  message_ = std::move(m);
  return Event::Message;
}

std::string rtspRequest(const std::string& method, const std::string& url, int cseq, const std::string& headers) {
  return method + " " + url + " RTSP/1.0\r\nCSeq: " + std::to_string(cseq) + "\r\nUser-Agent: CatWandConnect\r\n" +
         headers + "\r\n";
}

std::string controlUrl(const std::string& base, const std::string& control) {
  if (control.empty() || control == "*" || !sendable(control)) return base;
  if (lowered(control.substr(0, 7)) == "rtsp://") return control;
  if (control[0] == '/') {
    size_t host = base.find("//");
    size_t path = host == std::string::npos ? std::string::npos : base.find('/', host + 2);
    return base.substr(0, path) + control;
  }
  return !base.empty() && base.back() == '/' ? base + control : base + "/" + control;
}

RtspTransport parseTransport(const std::string& value) {
  RtspTransport t;
  t.tcp = lowered(value.substr(0, value.find(';'))).find("/tcp") != std::string::npos;
  parameters(value, [&](const std::string& key, const std::string& v) {
    size_t dash = v.find('-');
    long first = number(v.substr(0, dash), 65535);
    long second = dash == std::string::npos ? -1 : number(v.substr(dash + 1), 65535);
    if (key == "interleaved") {
      t.tcp = true;
      t.channel = first >= 0 && first <= 254 ? static_cast<int>(first) : -1;
    } else if (key == "server_port") {
      if (second > 0) t.serverRtcpPort = static_cast<int>(second);
      else if (first > 0 && first < 65535) t.serverRtcpPort = static_cast<int>(first) + 1;
    }
  });
  return t;
}

std::string safeServerName(const std::string& server, const std::vector<std::string>& secrets) {
  const std::string all = lowered(server);
  for (const std::string& secret : secrets) {
    if (!secret.empty() && all.find(lowered(secret)) != std::string::npos) return "hidden";
  }
  std::string out;
  size_t i = 0;
  while (i < server.size() && out.size() < 40) {
    // A run that could be an address or a serial number: hex digits with dots,
    // colons or dashes, at least five digits among them.
    size_t end = i;
    int digits = 0, hex = 0;
    while (end < server.size() && (std::isxdigit(static_cast<unsigned char>(server[end])) ||
                                   (end > i && std::strchr(".:-", server[end])))) {
      if (std::isdigit(static_cast<unsigned char>(server[end]))) ++digits;
      if (std::isxdigit(static_cast<unsigned char>(server[end]))) ++hex;
      ++end;
    }
    bool whole = i == 0 || !std::isalnum(static_cast<unsigned char>(server[i - 1]));
    if (digits >= 5 || (whole && digits >= 1 && hex >= 8)) {
      out += '#';
      i = end;
      continue;
    }
    char c = server[i++];
    bool plain = std::isalnum(static_cast<unsigned char>(c)) || std::strchr("._/()-", c);
    if (c != '\0' && plain) out += c;
    else if (!out.empty() && out.back() != ' ') out += ' ';
  }
  out = trimmed(out);
  return out.empty() ? "none" : out;
}

}  // namespace camera
