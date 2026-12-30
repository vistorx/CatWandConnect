#include "camera/sdp.h"

#include <algorithm>
#include <cctype>

namespace camera {

namespace {

constexpr size_t kMaxParameterSets = 16;
constexpr size_t kMaxFormats = 16;

std::string lowered(std::string text) {
  for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

std::string trimmed(const std::string& text) {
  size_t start = text.find_first_not_of(" \t\r");
  if (start == std::string::npos) return "";
  return text.substr(start, text.find_last_not_of(" \t\r") - start + 1);
}

// The number `text` starts with, up to `max`; -1 for none or a larger one.
// `rest` starts after it.
long leadingNumber(const std::string& text, long max, std::string* rest = nullptr) {
  size_t i = 0;
  long value = 0;
  while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
    value = value * 10 + (text[i++] - '0');
    if (value > max) return -1;
  }
  if (rest) *rest = trimmed(text.substr(i));
  return i == 0 ? -1 : value;
}

struct Format {
  int type;
  std::string encoding;  // lowercase
  long clockRate = 0;
  std::string parameters;
};

struct Track {
  std::vector<Format> formats;
  std::string control;
  int width = 0, height = 0;
};

VideoCodec codecOf(const Format& format) {
  const std::string& e = format.encoding;
  if (e == "h264") return VideoCodec::H264;
  if (e == "h265" || e == "hevc") return VideoCodec::H265;
  if (e == "jpeg") return VideoCodec::Jpeg;
  if (!e.empty()) return VideoCodec::Other;
  if (format.type == 26) return VideoCodec::Jpeg;
  const std::string p = lowered(format.parameters);
  if (p.find("sprop-vps") != std::string::npos) return VideoCodec::H265;
  if (p.find("packetization-mode") != std::string::npos || p.find("sprop-parameter-sets") != std::string::npos ||
      p.find("profile-level-id") != std::string::npos) {
    return VideoCodec::H264;
  }
  return VideoCodec::Other;
}

int preference(VideoCodec codec) {
  switch (codec) {
    case VideoCodec::H264: return 4;
    case VideoCodec::Jpeg: return 3;
    case VideoCodec::H265: return 2;
    case VideoCodec::Other: return 1;
    case VideoCodec::None: break;
  }
  return 0;
}

void readH264(const std::string& text, SdpVideo& video) {
  size_t at = 0;
  while (at < text.size()) {
    size_t end = std::min(text.find(';', at), text.size());
    std::string item = trimmed(text.substr(at, end - at));
    at = end + 1;
    size_t equals = item.find('=');  // the first one: base64 may end with some
    if (equals == std::string::npos) continue;
    std::string name = lowered(trimmed(item.substr(0, equals)));
    std::string value = trimmed(item.substr(equals + 1));
    if (name == "packetization-mode") {
      video.packetizationMode = static_cast<int>(std::max(0L, leadingNumber(value, 2)));
    } else if (name == "sprop-parameter-sets") {
      size_t from = 0;
      while (from < value.size() && video.parameterSets.size() < kMaxParameterSets) {
        size_t comma = std::min(value.find(',', from), value.size());
        std::string nal = unbase64(trimmed(value.substr(from, comma - from)));
        if (!nal.empty()) video.parameterSets.push_back(nal);
        from = comma + 1;
      }
    }
  }
}

}  // namespace

const char* codecName(VideoCodec codec) {
  switch (codec) {
    case VideoCodec::H264: return "H.264";
    case VideoCodec::H265: return "H.265";
    case VideoCodec::Jpeg: return "JPEG";
    case VideoCodec::Other: return "unknown codec";
    case VideoCodec::None: break;
  }
  return "no video";
}

std::string unbase64(const std::string& text) {
  std::string out;
  uint32_t bits = 0;
  int count = 0;
  for (char c : text) {
    int value;
    if (c >= 'A' && c <= 'Z') value = c - 'A';
    else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
    else if (c >= '0' && c <= '9') value = c - '0' + 52;
    else if (c == '+') value = 62;
    else if (c == '/') value = 63;
    else break;
    bits = bits << 6 | static_cast<uint32_t>(value);
    count += 6;
    if (count >= 8) {
      count -= 8;
      out += static_cast<char>(bits >> count);
    }
  }
  return out;
}

bool parseSdp(const std::string& text, Sdp& out) {
  Sdp sdp;
  Track track;
  bool inVideo = false, inSession = true, found = false;

  auto close = [&] {
    if (!inVideo) return;
    found = true;
    for (const Format& format : track.formats) {
      VideoCodec codec = codecOf(format);
      if (preference(codec) <= preference(sdp.video.codec)) continue;
      SdpVideo video;
      video.codec = codec;
      video.payloadType = format.type;
      if (format.clockRate > 0) video.clockRate = static_cast<uint32_t>(format.clockRate);
      video.control = track.control;
      video.width = track.width;
      video.height = track.height;
      if (codec == VideoCodec::H264) readH264(format.parameters, video);
      sdp.video = video;
    }
  };
  auto format = [&](long type) -> Format* {
    for (Format& f : track.formats) {
      if (f.type == type) return &f;
    }
    // Some cameras list another number on the m= line than in the rtpmap.
    if (type < 0 || type > 127 || track.formats.size() >= kMaxFormats) return nullptr;
    track.formats.push_back(Format{static_cast<int>(type), "", 0, ""});
    return &track.formats.back();
  };

  size_t at = 0;
  while (at < text.size()) {
    size_t end = std::min(text.find('\n', at), text.size());
    std::string line = trimmed(text.substr(at, end - at));
    at = end + 1;
    if (line.compare(0, 2, "m=") == 0) {
      close();
      inSession = false;
      track = Track{};
      inVideo = lowered(line.substr(2, 5)) == "video";
      if (!inVideo) continue;
      // m=video <port> <protocol> <format> <format>…
      size_t from = line.find(' ');
      for (int i = 0; i < 2 && from != std::string::npos; ++i) from = line.find(' ', from + 1);
      while (from != std::string::npos) {
        format(leadingNumber(line.substr(from + 1), 127));
        from = line.find(' ', from + 1);
      }
    } else if (line.compare(0, 2, "a=") == 0) {
      size_t colon = line.find(':');
      if (colon == std::string::npos) continue;
      std::string name = lowered(line.substr(2, colon - 2));
      std::string value = trimmed(line.substr(colon + 1));
      if (name == "control") {
        if (inSession) sdp.control = value;
        else if (inVideo) track.control = value;
      } else if (inVideo && (name == "rtpmap" || name == "fmtp")) {
        std::string rest;
        Format* f = format(leadingNumber(value, 127, &rest));
        if (!f) continue;
        if (name == "fmtp") {
          f->parameters = rest;
          continue;
        }
        size_t slash = rest.find('/');
        f->encoding = lowered(trimmed(rest.substr(0, slash)));
        long rate = slash == std::string::npos ? -1 : leadingNumber(rest.substr(slash + 1), 10000000);
        if (rate >= 1000) f->clockRate = rate;
      } else if (inVideo && name == "x-dimensions") {
        std::string rest;
        long width = leadingNumber(value, 16384, &rest);
        long height = rest.size() > 1 ? leadingNumber(trimmed(rest.substr(1)), 16384) : -1;
        if (width > 0 && height > 0) {
          track.width = static_cast<int>(width);
          track.height = static_cast<int>(height);
        }
      }
    }
  }
  close();
  out = sdp;
  return found && sdp.video.codec != VideoCodec::None;
}

}  // namespace camera
