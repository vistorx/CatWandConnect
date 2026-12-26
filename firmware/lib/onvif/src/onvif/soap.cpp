#include "onvif/soap.h"

#include <camera/relay.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "onvif/xml.h"

namespace onvif {

namespace {

constexpr size_t kMaxToken = 64;
constexpr size_t kMaxProfileName = 64;

uint32_t rotated(uint32_t value, int bits) { return value << bits | value >> (32 - bits); }

void sha1Block(uint32_t (&h)[5], const uint8_t* block) {
  uint32_t w[80];
  for (int i = 0; i < 16; ++i) {
    w[i] = uint32_t(block[4 * i]) << 24 | uint32_t(block[4 * i + 1]) << 16 | uint32_t(block[4 * i + 2]) << 8 | block[4 * i + 3];
  }
  for (int i = 16; i < 80; ++i) w[i] = rotated(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
  for (int i = 0; i < 80; ++i) {
    uint32_t f, k;
    if (i < 20) f = (b & c) | (~b & d), k = 0x5A827999;
    else if (i < 40) f = b ^ c ^ d, k = 0x6ED9EBA1;
    else if (i < 60) f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
    else f = b ^ c ^ d, k = 0xCA62C1D6;
    uint32_t next = rotated(a, 5) + f + e + k + w[i];
    e = d;
    d = c;
    c = rotated(b, 30);
    b = a;
    a = next;
  }
  h[0] += a;
  h[1] += b;
  h[2] += c;
  h[3] += d;
  h[4] += e;
}

// Days since 1970 of a Gregorian date.
int64_t daysFrom(int64_t year, int month, int day) {
  year -= month <= 2;
  const int64_t era = year / 400;
  const int64_t yearOfEra = year - era * 400;
  const int64_t dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  return era * 146097 + yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear - 719468;
}

struct DateTime {
  int year = -1, month = -1, day = -1, hour = -1, minute = -1, second = -1;

  int64_t epoch() const {
    if (year < 1970 || year > 2200 || month < 1 || month > 12 || day < 1 || day > 31 || hour < 0 || hour > 23 ||
        minute < 0 || minute > 59 || second < 0 || second > 60) {
      return 0;
    }
    return daysFrom(year, month, day) * 86400 + hour * 3600 + minute * 60 + second;
  }
};

// A whole number of at most 5 digits, or `otherwise`.
int number(const std::string& text, int otherwise) {
  if (text.empty() || text.size() > 5) return otherwise;
  for (char c : text) {
    if (c < '0' || c > '9') return otherwise;
  }
  return std::atoi(text.c_str());
}

// Frames per second, "25" or "12.5". By hand: strtod would cost 4 KB of flash.
int frameRate(const std::string& text) {
  size_t dot = text.find('.');
  int whole = number(text.substr(0, dot), -1);
  if (whole < 0 || whole > 1000) return 0;
  if (dot != std::string::npos && dot + 1 < text.size() && text[dot + 1] >= '5' && text[dot + 1] <= '9') ++whole;
  return whole;
}

std::string_view localPart(std::string_view name) {
  size_t colon = name.rfind(':');
  return colon == std::string_view::npos ? name : name.substr(colon + 1);
}

// "a:NotAuthorized" as the log shows it: its first letters.
std::string cleanCode(std::string_view code) {
  std::string out;
  for (char c : localPart(trimmed(code))) {
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) || out.size() == 32) break;
    out += c;
  }
  return out;
}

std::string lowercase(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

std::string mediaBody(const char* request, bool media2, const std::string& inside) {
  const char* space = media2 ? "http://www.onvif.org/ver20/media/wsdl" : "http://www.onvif.org/ver10/media/wsdl";
  return std::string("<") + request + " xmlns=\"" + space + "\">" + inside + "</" + request + ">";
}

std::string deviceBody(const char* request, const char* inside) {
  return std::string("<") + request + " xmlns=\"http://www.onvif.org/ver10/device/wsdl\">" + inside + "</" + request + ">";
}

}  // namespace

std::string sha1(std::string_view data) {
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  const auto* bytes = reinterpret_cast<const uint8_t*>(data.data());
  size_t left = data.size();
  for (; left >= 64; left -= 64, bytes += 64) sha1Block(h, bytes);
  uint8_t tail[128] = {};
  if (left > 0) std::memcpy(tail, bytes, left);
  tail[left] = 0x80;
  const size_t size = left < 56 ? 64 : 128;
  const uint64_t bits = uint64_t(data.size()) * 8;
  for (int i = 0; i < 8; ++i) tail[size - 1 - i] = static_cast<uint8_t>(bits >> (8 * i));
  for (size_t at = 0; at < size; at += 64) sha1Block(h, tail + at);
  std::string out;
  for (uint32_t word : h) {
    for (int shift = 24; shift >= 0; shift -= 8) out += static_cast<char>(word >> shift & 255);
  }
  return out;
}

std::string passwordDigest(const std::string& nonce, const std::string& created, const std::string& password) {
  return camera::base64(sha1(nonce + created + password));
}

std::string securityHeader(const std::string& user, const std::string& password, const std::string& nonce,
                           const std::string& created) {
  return "<Security e:mustUnderstand=\"1\" xmlns=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-secext-1.0.xsd\">"
         "<UsernameToken><Username>" + xmlEscaped(user) +
         "</Username><Password Type=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-username-token-profile-1.0#PasswordDigest\">" +
         passwordDigest(nonce, created, password) +
         "</Password><Nonce EncodingType=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-soap-message-security-1.0#Base64Binary\">" +
         camera::base64(nonce) +
         "</Nonce><Created xmlns=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd\">" + created +
         "</Created></UsernameToken></Security>";
}

std::string createdAt(int64_t epoch) {
  int64_t days = epoch / 86400;
  const int seconds = static_cast<int>(epoch % 86400);
  int year = 1970 + static_cast<int>(days / 366);
  while (daysFrom(year + 1, 1, 1) <= days) ++year;
  int month = 1;
  while (month < 12 && daysFrom(year, month + 1, 1) <= days) ++month;
  const int day = static_cast<int>(days - daysFrom(year, month, 1)) + 1;
  char text[48];
  snprintf(text, sizeof text, "%04d-%02d-%02dT%02d:%02d:%02dZ", year, month, day, seconds / 3600, seconds / 60 % 60, seconds % 60);
  return text;
}

std::string envelope(const std::string& header, const std::string& body) {
  return "<?xml version=\"1.0\" encoding=\"UTF-8\"?><e:Envelope xmlns:e=\"http://www.w3.org/2003/05/soap-envelope\">" +
         (header.empty() ? "" : "<e:Header>" + header + "</e:Header>") + "<e:Body>" + body + "</e:Body></e:Envelope>";
}

std::string dateTimeBody() { return deviceBody("GetSystemDateAndTime", ""); }
std::string servicesBody() { return deviceBody("GetServices", "<IncludeCapability>false</IncludeCapability>"); }
std::string capabilitiesBody() { return deviceBody("GetCapabilities", "<Category>All</Category>"); }

std::string profilesBody(bool media2) {
  return mediaBody("GetProfiles", media2, media2 ? "<Type>VideoEncoder</Type>" : "");
}

std::string streamUriBody(const std::string& token, bool media2) {
  const std::string profile = "<ProfileToken>" + xmlEscaped(token) + "</ProfileToken>";
  if (media2) return mediaBody("GetStreamUri", true, "<Protocol>RTSP</Protocol>" + profile);
  return mediaBody("GetStreamUri", false,
                   "<StreamSetup><Stream xmlns=\"http://www.onvif.org/ver10/schema\">RTP-Unicast</Stream>"
                   "<Transport xmlns=\"http://www.onvif.org/ver10/schema\"><Protocol>RTSP</Protocol></Transport></StreamSetup>" + profile);
}

std::string snapshotUriBody(const std::string& token, bool media2) {
  return mediaBody("GetSnapshotUri", media2, "<ProfileToken>" + xmlEscaped(token) + "</ProfileToken>");
}

CameraClock parseClock(std::string_view xml) {
  XmlReader reader(xml);
  DateTime utc, local;
  for (XmlReader::Event event; (event = reader.next()) == XmlReader::Event::Open || event == XmlReader::Event::Close;) {
    if (event != XmlReader::Event::Close) continue;
    DateTime* time = reader.inside("UTCDateTime") ? &utc : reader.inside("LocalDateTime") ? &local : nullptr;
    if (!time) continue;
    const std::string_view name = reader.name();
    int* field = name == "Year" ? &time->year : name == "Month" ? &time->month : name == "Day" ? &time->day
               : name == "Hour" ? &time->hour : name == "Minute" ? &time->minute : name == "Second" ? &time->second : nullptr;
    if (field) *field = number(reader.text(), -1);
  }
  return {utc.epoch(), local.epoch()};
}

int64_t parseHttpDate(std::string_view text) {
  // "Sat, 26 Dec 2026 03:04:05 GMT", always these columns. By hand: sscanf
  // would cost 9 KB of flash.
  if (text.size() < 25) return 0;
  auto digits = [&](size_t at, size_t length) { return number(std::string(text.substr(at, length)), -1); };
  constexpr std::string_view kMonths = "JanFebMarAprMayJunJulAugSepOctNovDec";
  size_t month = kMonths.find(text.substr(8, 3));
  if (month == std::string_view::npos || month % 3 != 0) return 0;
  DateTime time;
  time.year = digits(12, 4);
  time.month = static_cast<int>(month / 3) + 1;
  time.day = digits(5, 2);
  time.hour = digits(17, 2);
  time.minute = digits(20, 2);
  time.second = digits(23, 2);
  return time.epoch();
}

Services parseServices(std::string_view xml) {
  XmlReader reader(xml);
  Services services;
  std::string space, address;
  for (XmlReader::Event event; (event = reader.next()) == XmlReader::Event::Open || event == XmlReader::Event::Close;) {
    if (event == XmlReader::Event::Open) {
      if (reader.name() == "Service") space.clear(), address.clear();
      continue;
    }
    if (reader.name() == "Service") {
      if (space.find("/ver10/media/") != std::string::npos) services.media = address;
      else if (space.find("/ver20/media/") != std::string::npos) services.media2 = address;
    } else if (reader.parent() == "Service") {
      if (reader.name() == "Namespace") space = reader.text();
      else if (reader.name() == "XAddr") address = reader.text();
    } else if (reader.name() == "XAddr") {  // GetCapabilities
      if (reader.parent() == "Media") services.media = reader.text();
      else if (reader.parent() == "Media2") services.media2 = reader.text();
    }
  }
  return services;
}

std::string faultCode(std::string_view xml) {
  XmlReader reader(xml);
  bool fault = false;
  std::string code, reason;
  for (XmlReader::Event event; (event = reader.next()) == XmlReader::Event::Open || event == XmlReader::Event::Close;) {
    if (reader.name() == "Fault") fault = true;
    if (event != XmlReader::Event::Close || !reader.inside("Fault")) continue;
    // The innermost Subcode comes last; the outer code only says whose fault.
    if ((reader.name() == "Value" && reader.inside("Code")) || reader.name() == "faultcode") {
      std::string one = cleanCode(reader.text());
      if (!one.empty() && one != "Sender" && one != "Receiver" && one != "Client" && one != "Server") code = one;
    } else if (reader.name() == "Text" || reader.name() == "faultstring") {
      reason = lowercase(reader.text());
    }
  }
  if (!fault) return "";
  if (!authFault(code) && (reason.find("not authorized") != std::string::npos || reason.find("unauthorized") != std::string::npos ||
                           reason.find("authentication") != std::string::npos)) {
    return "NotAuthorized";
  }
  return code.empty() ? "Fault" : code;
}

bool authFault(const std::string& code) {
  for (const char* known : {"NotAuthorized", "NotAuthorised", "Unauthorized", "SenderNotAuthorized", "FailedAuthentication", "InvalidSecurity",
                            "InvalidSecurityToken"}) {
    if (code == known) return true;
  }
  return false;
}

Codec parseCodec(std::string_view name) {
  std::string plain;
  for (char c : lowercase(name)) {
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) plain += c;
  }
  if (plain == "h264" || plain == "avc") return Codec::H264;
  if (plain == "h265" || plain == "hevc") return Codec::H265;
  if (plain == "jpeg" || plain == "mjpeg") return Codec::Jpeg;
  if (plain == "mpeg4" || plain == "mpv4es") return Codec::Mpeg4;
  return Codec::Unknown;
}

const char* codecName(Codec codec) {
  switch (codec) {
    case Codec::H264: return "h264";
    case Codec::H265: return "h265";
    case Codec::Jpeg: return "jpeg";
    case Codec::Mpeg4: return "mpeg4";
    case Codec::Unknown: break;
  }
  return "unknown";
}

std::vector<Profile> parseProfiles(std::string_view xml) {
  XmlReader reader(xml);
  std::vector<Profile> profiles;
  Profile profile;
  bool video = false;
  for (XmlReader::Event event; (event = reader.next()) == XmlReader::Event::Open || event == XmlReader::Event::Close;) {
    const std::string_view name = reader.name();
    if (event == XmlReader::Event::Open) {
      if (name == "Profiles") {
        profile = Profile{};
        profile.token = reader.attribute("token");
        video = false;
      } else if (name == "VideoEncoderConfiguration" || name == "VideoEncoder") {
        video = true;
      }
      continue;
    }
    if (name == "Profiles") {
      if (video && !profile.token.empty() && profile.token.size() <= kMaxToken) profiles.push_back(profile);
      if (profiles.size() == kMaxProfiles) break;
    } else if (name == "Name" && reader.parent() == "Profiles") {
      profile.name = reader.text();
      size_t end = profile.name.size();
      if (end > kMaxProfileName) {
        end = kMaxProfileName;
        while (end > 0 && (static_cast<unsigned char>(profile.name[end]) & 0xC0) == 0x80) --end;
      }
      profile.name.resize(end);
    } else if (reader.inside("VideoEncoderConfiguration") || reader.inside("VideoEncoder")) {
      if (name == "Encoding") profile.codec = parseCodec(reader.text());
      else if (name == "Width") profile.width = number(reader.text(), 0);
      else if (name == "Height") profile.height = number(reader.text(), 0);
      else if (name == "FrameRateLimit") profile.fps = frameRate(reader.text());
    }
  }
  return profiles;
}

std::string parseUri(std::string_view xml) {
  XmlReader reader(xml);
  for (XmlReader::Event event; (event = reader.next()) == XmlReader::Event::Open || event == XmlReader::Event::Close;) {
    if (event == XmlReader::Event::Close && reader.name() == "Uri") return reader.text();
  }
  return "";
}

}  // namespace onvif
