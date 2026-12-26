#include "onvif/address.h"

#include "onvif/xml.h"

namespace onvif {

namespace {

std::string lowercase(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

// A whole number up to `max`, digits only.
bool parseNumber(std::string_view text, uint32_t max, uint32_t& value) {
  if (text.empty() || text.size() > 5) return false;
  value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') return false;
    value = value * 10 + static_cast<uint32_t>(c - '0');
  }
  return value <= max;
}

bool parsePort(std::string_view text, uint16_t& port) {
  uint32_t value = 0;
  if (!parseNumber(text, 65535, value) || value == 0) return false;
  port = static_cast<uint16_t>(value);
  return true;
}

bool isLoginParameter(std::string_view parameter) {
  const std::string key = lowercase(parameter.substr(0, parameter.find('=')));
  for (const char* login : {"user", "usr", "username", "loginuse", "password", "passwd", "pwd", "pass", "loginpas"}) {
    if (key == login) return true;
  }
  return false;
}

}  // namespace

bool parseIpv4(std::string_view text, uint32_t& address) {
  uint32_t result = 0;
  for (int part = 0; part < 4; ++part) {
    size_t dot = part < 3 ? text.find('.') : text.size();
    if (dot == std::string_view::npos) return false;
    std::string_view digits = text.substr(0, dot);
    uint32_t value = 0;
    if (!parseNumber(digits, 255, value) || (digits.size() > 1 && digits[0] == '0')) return false;
    result = result << 8 | value;
    if (part < 3) text.remove_prefix(dot + 1);
  }
  address = result;
  return true;
}

std::string ipv4Text(uint32_t address) {
  std::string out;
  for (int shift = 24; shift >= 0; shift -= 8) {
    out += std::to_string(address >> shift & 255);
    if (shift > 0) out += '.';
  }
  return out;
}

bool parseTyped(std::string_view text, uint32_t& address, uint16_t& port) {
  size_t colon = text.find(':');
  uint16_t typed = 0;
  if (colon != std::string_view::npos && !parsePort(text.substr(colon + 1), typed)) return false;
  if (!parseIpv4(text.substr(0, colon), address)) return false;
  port = typed;
  return true;
}

bool HomeNetwork::has(uint32_t other) const {
  return address != 0 && mask != 0 && (other & mask) == (address & mask) && other != address &&
         other != (address & mask) && other != (address | ~mask);
}

bool splitUri(std::string_view text, Uri& uri) {
  text = trimmed(text);
  size_t colon = text.find("://");
  if (colon == std::string_view::npos || colon == 0) return false;
  Uri result;
  result.scheme = lowercase(text.substr(0, colon));
  text.remove_prefix(colon + 3);
  size_t end = text.find_first_of("/?#");
  std::string_view authority = text.substr(0, end);
  std::string_view path = end == std::string_view::npos ? std::string_view() : text.substr(end);
  size_t at = authority.rfind('@');
  if (at != std::string_view::npos) authority.remove_prefix(at + 1);
  std::string_view port;
  bool hasPort = false;
  if (!authority.empty() && authority[0] == '[') {
    size_t close = authority.find(']');
    if (close == std::string_view::npos) return false;
    result.host = std::string(authority.substr(0, close + 1));
    authority.remove_prefix(close + 1);
    hasPort = !authority.empty();
    if (hasPort && authority[0] != ':') return false;
    if (hasPort) port = authority.substr(1);
  } else {
    size_t portAt = authority.find(':');
    result.host = std::string(authority.substr(0, portAt));
    hasPort = portAt != std::string_view::npos;
    if (hasPort) port = authority.substr(portAt + 1);
  }
  if (result.host.empty() || (hasPort && !parsePort(port, result.port))) return false;
  path = path.substr(0, path.find('#'));
  if (path.empty() || path[0] != '/') result.path = "/";
  result.path += path;
  uri = result;
  return true;
}

UriCheck cameraUri(std::string_view raw, std::string_view scheme, const std::string& host, std::string& out) {
  Uri uri;
  if (!splitUri(raw, uri) || uri.scheme != scheme) return UriCheck::Invalid;
  size_t query = uri.path.find('?');
  std::string path = uri.path.substr(0, query);
  const std::string lower = lowercase(path);
  // The rest of a login with a "/" or "?" in its password.
  if (uri.path.find('@') != std::string::npos) return UriCheck::LoginInside;
  for (const char* login : {"password=", "passwd=", "pwd="}) {
    if (lower.find(login) != std::string::npos) return UriCheck::LoginInside;
  }
  if (query != std::string::npos) {
    std::string_view rest = std::string_view(uri.path).substr(query + 1);
    std::string kept;
    while (!rest.empty()) {
      size_t end = rest.find('&');
      std::string_view parameter = rest.substr(0, end);
      if (!parameter.empty() && !isLoginParameter(parameter)) {
        kept += kept.empty() ? '?' : '&';
        kept += parameter;
      }
      if (end == std::string_view::npos) break;
      rest.remove_prefix(end + 1);
    }
    path += kept;
  }
  std::string result = uri.scheme + "://" + host;
  const uint16_t usual = uri.scheme == "rtsp" ? 554 : 80;
  if (uri.port != 0 && uri.port != usual) result += ":" + std::to_string(uri.port);
  result += path;
  if (result.size() > kMaxUriLength) return UriCheck::Invalid;
  for (char c : result) {
    unsigned char u = static_cast<unsigned char>(c);
    if (u <= 0x20 || u >= 0x7f || c == '"' || c == '\'' || c == '<' || c == '>' || c == '\\' || c == '`') return UriCheck::Invalid;
  }
  out = result;
  return UriCheck::Ok;
}

}  // namespace onvif
