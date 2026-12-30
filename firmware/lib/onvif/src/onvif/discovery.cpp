#include "onvif/discovery.h"

#include "onvif/address.h"
#include "onvif/xml.h"

namespace onvif {

namespace {

constexpr size_t kMaxNameBytes = 64;
constexpr std::string_view kScope = "onvif://www.onvif.org/";

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// A scope's value: percent-decoded, without control characters, short.
std::string cleanName(std::string_view text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == '%' && i + 2 < text.size() && hexValue(text[i + 1]) >= 0 && hexValue(text[i + 2]) >= 0) {
      c = static_cast<char>(hexValue(text[i + 1]) * 16 + hexValue(text[i + 2]));
      i += 2;
    }
    if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7f) out += c;
  }
  if (out.size() > kMaxNameBytes) {
    size_t end = kMaxNameBytes;
    while (end > 0 && (static_cast<unsigned char>(out[end]) & 0xC0) == 0x80) --end;  // whole characters
    out.resize(end);
  }
  return std::string(trimmed(out));
}

// Calls `f` with each word of a space-separated list.
template <class F>
void eachWord(std::string_view list, F&& f) {
  for (;;) {
    list = trimmed(list);
    if (list.empty()) return;
    size_t end = list.find_first_of(" \t\r\n");
    f(list.substr(0, end));
    if (end == std::string_view::npos) return;
    list.remove_prefix(end);
  }
}

struct Match {
  std::string types, scopes, addresses;
};

MatchResult add(const Match& match, uint32_t sender, std::vector<FoundCamera>& found) {
  FoundCamera camera;
  camera.service.host = ipv4Text(sender);
  camera.service.path = kDevicePath;
  bool isCamera = match.types.find("NetworkVideoTransmitter") != std::string::npos;
  eachWord(match.scopes, [&](std::string_view scope) {
    if (scope.substr(0, kScope.size()) != kScope) return;
    isCamera = true;
    scope.remove_prefix(kScope.size());
    if (scope.substr(0, 5) == "name/") camera.name = cleanName(scope.substr(5));
    else if (scope.substr(0, 9) == "hardware/") camera.hardware = cleanName(scope.substr(9));
  });
  if (!isCamera) return MatchResult::NotCamera;
  // The first plain http address at the sender, else the first one elsewhere
  // (0.0.0.0, an old address): its port and path are still the best guess.
  bool exact = false, any = false;
  eachWord(match.addresses, [&](std::string_view address) {
    Uri uri;
    if (exact || !splitUri(address, uri) || uri.scheme != "http" || uri.host[0] == '[') return;
    exact = uri.host == camera.service.host;
    if (!exact && any) return;
    any = true;
    camera.service.port = uri.port != 0 ? uri.port : 80;
    camera.service.path = uri.path;
  });
  for (FoundCamera& known : found) {
    if (known.service.host != camera.service.host || known.service.port != camera.service.port) continue;
    if (known.name.empty()) known.name = camera.name;
    if (known.hardware.empty()) known.hardware = camera.hardware;
    return MatchResult::Known;
  }
  if (found.size() >= kMaxCameras) return MatchResult::Full;
  found.push_back(camera);
  return MatchResult::Added;
}

}  // namespace

std::string FoundCamera::address() const {
  return service.port == 80 ? service.host : service.host + ":" + std::to_string(service.port);
}

std::string SearchCount::text(size_t cameras) const {
  int answers = outside;
  for (int n : results) answers += n;
  std::string out = std::to_string(probes) + " probes sent, " + std::to_string(answers) + " answers, " + std::to_string(cameras) + " cameras";
  const char* separator = "; ignored: ";
  auto ignored = [&](int n, const char* why) {
    if (n == 0) return;
    out += separator + std::to_string(n) + why;
    separator = ", ";
  };
  ignored(results[static_cast<int>(MatchResult::Known)], " repeated");
  ignored(results[static_cast<int>(MatchResult::NotCamera)], " not a camera");
  ignored(results[static_cast<int>(MatchResult::Unreadable)], " unreadable");
  ignored(results[static_cast<int>(MatchResult::Full)], " too many");
  ignored(outside, " outside the home network");
  if (sendErrors > 0) out += "; " + std::to_string(sendErrors) + " not sent (error " + std::to_string(lastError) + ")";
  return out;
}

std::string probeText(const std::string& uuid, bool devices) {
  const char* type = devices ? "<d:Types xmlns:tds=\"http://www.onvif.org/ver10/device/wsdl\">tds:Device</d:Types>"
                             : "<d:Types xmlns:dn=\"http://www.onvif.org/ver10/network/wsdl\">dn:NetworkVideoTransmitter</d:Types>";
  return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
         "<e:Envelope xmlns:e=\"http://www.w3.org/2003/05/soap-envelope\" xmlns:a=\"http://schemas.xmlsoap.org/ws/2004/08/addressing\""
         " xmlns:d=\"http://schemas.xmlsoap.org/ws/2005/04/discovery\"><e:Header><a:MessageID>uuid:" + uuid +
         "</a:MessageID><a:To>urn:schemas-xmlsoap-org:ws:2005:04:discovery</a:To>"
         "<a:Action>http://schemas.xmlsoap.org/ws/2005/04/discovery/Probe</a:Action></e:Header><e:Body><d:Probe>" + type +
         "</d:Probe></e:Body></e:Envelope>";
}

MatchResult addMatches(std::string_view xml, uint32_t sender, std::vector<FoundCamera>& found) {
  XmlReader reader(xml);
  Match match;
  MatchResult result = MatchResult::NotCamera;
  for (;;) {
    switch (reader.next()) {
      case XmlReader::Event::Open:
        if (reader.name() == "ProbeMatch") match = Match{};
        break;
      case XmlReader::Event::Close:
        if (reader.name() == "ProbeMatch") {
          MatchResult one = add(match, sender, found);
          if (result != MatchResult::Added) result = one;
        } else if (reader.parent() == "ProbeMatch") {
          if (reader.name() == "Types") match.types = reader.text();
          else if (reader.name() == "Scopes") match.scopes = reader.text();
          else if (reader.name() == "XAddrs") match.addresses = reader.text();
        }
        break;
      case XmlReader::Event::End:
        return result;
      case XmlReader::Event::Error:
        return result == MatchResult::Added ? result : MatchResult::Unreadable;
    }
  }
}

}  // namespace onvif
