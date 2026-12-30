#include "camera/relay.h"

#include <cctype>
#include <cstdlib>

namespace camera {

namespace {

bool startsWithNoCase(const std::string& text, size_t at, const char* prefix) {
  for (size_t i = 0; prefix[i]; ++i) {
    if (at + i >= text.size() || std::tolower(static_cast<unsigned char>(text[at + i])) != prefix[i]) return false;
  }
  return true;
}

std::string trimmed(const std::string& text) {
  size_t start = text.find_first_not_of(" \t");
  if (start == std::string::npos) return "";
  size_t end = text.find_last_not_of(" \t");
  return text.substr(start, end - start + 1);
}

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

bool parseTarget(const std::string& address, Target& target) {
  const bool rtsp = startsWithNoCase(address, 0, "rtsp://");
  if (!rtsp && !startsWithNoCase(address, 0, "http://")) return false;
  size_t start = 7;
  size_t end = address.find_first_of("/?#", start);
  std::string authority = address.substr(start, end == std::string::npos ? std::string::npos : end - start);
  Target t;
  t.rtsp = rtsp;
  if (rtsp) t.port = 554;
  std::string port;
  if (!authority.empty() && authority[0] == '[') {
    size_t close = authority.find(']');
    if (close == std::string::npos) return false;
    t.host = authority.substr(1, close - 1);
    if (close + 1 < authority.size()) {
      if (authority[close + 1] != ':') return false;
      port = authority.substr(close + 2);
    }
  } else {
    size_t colon = authority.find(':');
    t.host = authority.substr(0, colon);
    if (colon != std::string::npos) port = authority.substr(colon + 1);
  }
  if (t.host.empty() || t.host.find('@') != std::string::npos) return false;
  if (!port.empty()) {
    if (port.size() > 5) return false;
    long value = 0;
    for (char c : port) {
      if (c < '0' || c > '9') return false;
      value = value * 10 + (c - '0');
    }
    if (value < 1 || value > 65535) return false;
    t.port = static_cast<uint16_t>(value);
  }
  if (end != std::string::npos && address[end] != '#') {
    t.path = address.substr(end, address.find('#', end) - end);
    if (t.path[0] == '?') t.path = "/" + t.path;
  }
  target = t;
  return true;
}

std::string requestText(const Target& target, const std::string& authorization) {
  std::string host = target.host.find(':') != std::string::npos ? "[" + target.host + "]" : target.host;
  if (target.port != 80) host += ":" + std::to_string(target.port);
  std::string out = "GET " + target.path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: CatWandConnect\r\n";
  return out + authorization + "Connection: close\r\n\r\n";
}

bool parseResponseHead(const std::string& head, ResponseHead& out) {
  ResponseHead result;
  size_t lineEnd = head.find("\r\n");
  if (lineEnd == std::string::npos || !startsWithNoCase(head, 0, "http/1.")) return false;
  size_t space = head.find(' ');
  if (space == std::string::npos || space > lineEnd || space + 4 > head.size()) return false;
  for (size_t i = space + 1; i < space + 4; ++i) {
    if (head[i] < '0' || head[i] > '9') return false;
  }
  result.status = std::atoi(head.substr(space + 1, 3).c_str());
  size_t pos = lineEnd + 2;
  while (pos < head.size()) {
    size_t end = head.find("\r\n", pos);
    if (end == std::string::npos || end == pos) break;
    std::string line = head.substr(pos, end - pos);
    size_t colon = line.find(':');
    if (colon != std::string::npos) {
      std::string value = trimmed(line.substr(colon + 1));
      if (startsWithNoCase(line, 0, "content-type:")) {
        result.contentType = value;
      } else if (startsWithNoCase(line, 0, "transfer-encoding:")) {
        result.chunked = startsWithNoCase(value, 0, "chunked");
      } else if (startsWithNoCase(line, 0, "www-authenticate:")) {
        result.authenticate.push_back(value);
      } else if (startsWithNoCase(line, 0, "content-length:")) {
        char* rest = nullptr;
        long length = std::strtol(value.c_str(), &rest, 10);
        if (rest && *rest == 0 && length >= 0) result.contentLength = length;
      }
    }
    pos = end + 2;
  }
  out = result;
  return true;
}

const char* relayErrorName(RelayError error) {
  switch (error) {
    case RelayError::Busy: return "camera_busy";
    case RelayError::Auth: return "camera_auth";
    case RelayError::Unreachable: return "camera_unreachable";
    case RelayError::BadResponse: return "camera_bad_response";
    case RelayError::NotRelayed: return "camera_not_relayed";
    case RelayError::H265: return "camera_h265";
    case RelayError::Codec: return "camera_codec";
    case RelayError::Silent: return "camera_silent";
    case RelayError::TooLarge: return "camera_too_large";
    case RelayError::None: break;
  }
  return "";
}

int relayErrorStatus(RelayError error) {
  switch (error) {
    case RelayError::Busy: return 503;
    case RelayError::NotRelayed: return 404;
    case RelayError::None: return 200;
    default: return 502;
  }
}

RelayError classify(const ResponseHead& head) {
  if (head.status == 401 || head.status == 403) return RelayError::Auth;
  if (head.status < 200 || head.status > 299) return RelayError::BadResponse;
  if (!startsWithNoCase(head.contentType, 0, "image/") && !startsWithNoCase(head.contentType, 0, "multipart/")) {
    return RelayError::BadResponse;
  }
  return RelayError::None;
}

size_t Dechunker::feed(const char* in, size_t n, char* out) {
  size_t produced = 0;
  for (size_t i = 0; i < n; ++i) {
    char c = in[i];
    switch (state_) {
      case State::Size:
        if (hexValue(c) >= 0 && digits_ < 8) {
          remaining_ = remaining_ * 16 + hexValue(c);
          ++digits_;
        } else if (digits_ > 0 && (c == ';' || c == ' ' || c == '\t')) {
          state_ = State::Extension;
        } else if (digits_ > 0 && c == '\r') {
          state_ = State::SizeLf;
        } else {
          state_ = State::Failed;
        }
        break;
      case State::Extension:
        if (c == '\r') state_ = State::SizeLf;
        break;
      case State::SizeLf:
        if (c != '\n') {
          state_ = State::Failed;
        } else if (remaining_ == 0) {
          state_ = State::Trailer;
          lineEmpty_ = true;
        } else {
          state_ = State::Data;
        }
        break;
      case State::Data: {
        size_t take = n - i < remaining_ ? n - i : remaining_;
        for (size_t k = 0; k < take; ++k) out[produced++] = in[i + k];
        remaining_ -= take;
        i += take - 1;
        if (remaining_ == 0) state_ = State::DataCr;
        break;
      }
      case State::DataCr:
        state_ = c == '\r' ? State::DataLf : State::Failed;
        break;
      case State::DataLf:
        if (c == '\n') {
          state_ = State::Size;
          digits_ = 0;
          remaining_ = 0;
        } else {
          state_ = State::Failed;
        }
        break;
      case State::Trailer:
        if (c == '\r') state_ = State::TrailerLf;
        else lineEmpty_ = false;
        break;
      case State::TrailerLf:
        if (c != '\n') {
          state_ = State::Failed;
        } else if (lineEmpty_) {
          state_ = State::Done;
        } else {
          state_ = State::Trailer;
          lineEmpty_ = true;
        }
        break;
      case State::Done:
      case State::Failed:
        return produced;
    }
    if (state_ == State::Failed) return produced;
  }
  return produced;
}

bool mayWantLogin(const ResponseHead& head) {
  return head.status == 403 || (head.status == 200 && startsWithNoCase(head.contentType, 0, "text/html"));
}

void RefusedLogin::refused(const std::string& address, const std::string& user, const std::string& password, uint32_t nowMs) {
  address_ = address;
  user_ = user;
  password_ = password;
  at_ = nowMs;
}

bool RefusedLogin::holds(const std::string& address, const std::string& user, const std::string& password, uint32_t nowMs) {
  if (user_.empty() || address_ != address || user_ != user || password_ != password) return false;
  if (nowMs - at_ < kHoldMs) return true;
  forget();
  return false;
}

bool ViewerSlots::acquire() {
  int used = used_.load();
  while (used < max_) {
    if (used_.compare_exchange_weak(used, used + 1)) return true;
  }
  return false;
}

void ViewerSlots::release() {
  int used = used_.load();
  while (used > 0 && !used_.compare_exchange_weak(used, used - 1)) {
  }
}

}  // namespace camera
