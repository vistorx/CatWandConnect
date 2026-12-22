#include "remote_access/wireguard.h"

#include <cstring>

namespace remote_access::wireguard {

namespace {

bool space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

std::string trimmed(const std::string& text) {
  size_t start = 0;
  size_t end = text.size();
  while (start < end && space(text[start])) ++start;
  while (end > start && space(text[end - 1])) --end;
  return text.substr(start, end - start);
}

std::string lower(std::string text) {
  for (char& c : text) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return text;
}

std::vector<std::string> listOf(const std::string& text) {
  std::vector<std::string> items;
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find(',', start);
    if (end == std::string::npos) end = text.size();
    std::string item = trimmed(text.substr(start, end - start));
    if (!item.empty()) items.push_back(item);
    start = end + 1;
  }
  return items;
}

// A whole decimal number up to `max`; -1 when it isn't one.
int32_t number(const std::string& text, int32_t max) {
  if (text.empty() || text.size() > 9) return -1;
  int32_t value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') return -1;
    value = value * 10 + (c - '0');
  }
  return value <= max ? value : -1;
}

// "10.8.0.5/24", or "10.8.0.5" for a /32.
bool parseNetwork(const std::string& text, Network& out) {
  const size_t slash = text.find('/');
  int32_t prefix = 32;
  if (slash != std::string::npos) prefix = number(text.substr(slash + 1), 32);
  if (prefix < 0) return false;
  const std::string ip = text.substr(0, slash);
  uint32_t address = 0;
  size_t start = 0;
  for (int part = 0; part < 4; ++part) {
    size_t end = part < 3 ? ip.find('.', start) : ip.size();
    if (end == std::string::npos) return false;
    const int32_t value = number(ip.substr(start, end - start), 255);
    if (value < 0) return false;
    address = address << 8 | static_cast<uint32_t>(value);
    start = end + 1;
  }
  out.address = address;
  out.prefix = static_cast<uint8_t>(prefix);
  return true;
}

// An address a device can have: not 0/8, 127/8, multicast or reserved.
bool usableAddress(uint32_t address) {
  const uint32_t first = address >> 24;
  return first != 0 && first != 127 && first < 224;
}

bool tooWide(const Network& n) { return n.prefix < 8; }

int base64Value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

bool validKeyText(const std::string& text) {
  uint8_t key[32];
  const bool ok = decodeKey(text, key);
  std::memset(key, 0, sizeof(key));
  return ok;
}

ParseError parseEndpoint(const std::string& text, Config& config) {
  if (!text.empty() && text[0] == '[') return ParseError::EndpointIpv6;
  const size_t colon = text.find(':');
  if (colon == std::string::npos || colon == 0 || colon > kMaxEndpointHost) return ParseError::Endpoint;
  if (text.find(':', colon + 1) != std::string::npos) {
    // Several colons: a bare IPv6 address, or a URL.
    return text.find('/') == std::string::npos ? ParseError::EndpointIpv6 : ParseError::Endpoint;
  }
  const int32_t port = number(text.substr(colon + 1), 65535);
  if (port < 1) return ParseError::Endpoint;
  config.endpointHost = text.substr(0, colon);
  for (char c : config.endpointHost) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_';
    if (!ok) return ParseError::Endpoint;
  }
  config.endpointPort = static_cast<uint16_t>(port);
  return ParseError::Ok;
}

ParseError parseInterface(const std::string& key, const std::string& value, Config& config) {
  if (key == "privatekey") {
    if (!validKeyText(value)) return ParseError::PrivateKey;
    config.privateKey = value;
  } else if (key == "address") {
    for (const std::string& item : listOf(value)) {
      if (item.find(':') != std::string::npos) continue;  // IPv6
      Network n;
      if (!parseNetwork(item, n) || !usableAddress(n.address) || tooWide(n)) return ParseError::Address;
      if (config.address != 0) return ParseError::SeveralAddresses;
      config.address = n.address;
      config.prefix = n.prefix;
    }
  } else if (key == "listenport") {
    const int32_t port = number(value, 65535);
    if (port < 0) return ParseError::Number;
    config.listenPort = static_cast<uint16_t>(port);
  } else if (key == "mtu") {
    const int32_t mtu = number(value, 1420);
    if (mtu < 576) return ParseError::Number;
    config.mtu = static_cast<uint16_t>(mtu);
  }
  return ParseError::Ok;
}

ParseError parsePeer(const std::string& key, const std::string& value, Config& config) {
  if (key == "publickey") {
    if (!validKeyText(value)) return ParseError::PublicKey;
    config.publicKey = value;
  } else if (key == "presharedkey") {
    if (!validKeyText(value)) return ParseError::PresharedKey;
    config.presharedKey = value;
  } else if (key == "endpoint") {
    return parseEndpoint(value, config);
  } else if (key == "allowedips") {
    for (const std::string& item : listOf(value)) {
      if (item.find(':') != std::string::npos) continue;  // IPv6
      Network n;
      if (!parseNetwork(item, n)) return ParseError::AllowedIps;
      if (config.allowed.size() == kMaxRanges) return ParseError::TooManyRanges;
      config.allowed.push_back(n);
    }
  } else if (key == "persistentkeepalive") {
    const int32_t seconds = lower(value) == "off" ? 0 : number(value, 65535);
    if (seconds < 0) return ParseError::Number;
    // 0 would leave the robot unreachable behind its router.
    config.keepalive = seconds == 0 ? kDefaultKeepalive
                                    : static_cast<uint16_t>(seconds < kMaxKeepalive ? seconds : kMaxKeepalive);
  }
  return ParseError::Ok;
}

// addressText() says "" for 0.0.0.0, no address: here it is a network.
std::string networkText(const Network& n) {
  return (n.address == 0 ? "0.0.0.0" : addressText(n.address)) + "/" + std::to_string(n.prefix);
}

}  // namespace

const char* errorCode(ParseError error) {
  switch (error) {
    case ParseError::Ok: return nullptr;
    case ParseError::Empty: return "wg_empty";
    case ParseError::TooLong: return "wg_too_long";
    case ParseError::Syntax: return "wg_syntax";
    case ParseError::PrivateKey: return "wg_private_key";
    case ParseError::PublicKey: return "wg_public_key";
    case ParseError::PresharedKey: return "wg_preshared_key";
    case ParseError::NoAddress: return "wg_no_address";
    case ParseError::Address: return "wg_address";
    case ParseError::SeveralAddresses: return "wg_several_addresses";
    case ParseError::NoPeer: return "wg_no_peer";
    case ParseError::SeveralPeers: return "wg_several_peers";
    case ParseError::NoEndpoint: return "wg_no_endpoint";
    case ParseError::Endpoint: return "wg_endpoint";
    case ParseError::EndpointIpv6: return "wg_endpoint_ipv6";
    case ParseError::NoAllowedIps: return "wg_no_allowed_ips";
    case ParseError::AllowedIps: return "wg_allowed_ips";
    case ParseError::TooManyRanges: return "wg_too_many_ranges";
    case ParseError::AllowedEverything: return "wg_allowed_everything";
    case ParseError::Number: return "wg_number";
  }
  return "wg_syntax";
}

bool decodeKey(const std::string& text, uint8_t key[32]) {
  if (text.size() != 44 || text[43] != '=') return false;
  uint32_t bits = 0;
  int count = 0;
  size_t length = 0;
  for (size_t i = 0; i < 43; ++i) {
    const int value = base64Value(text[i]);
    if (value < 0) return false;
    bits = bits << 6 | static_cast<uint32_t>(value);
    count += 6;
    if (count >= 8) {
      count -= 8;
      key[length++] = static_cast<uint8_t>(bits >> count);
    }
  }
  // 43 characters carry 258 bits: the last two must be zero.
  return length == 32 && (bits & 3u) == 0;
}

ParseError parse(const std::string& text, Config& out) {
  if (text.size() > kMaxText) return ParseError::TooLong;
  Config config;
  enum class Section : uint8_t { None, Interface, Peer } section = Section::None;
  int peers = 0;
  bool any = false;
  size_t start = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;  // byte order mark
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    start = end + 1;
    line = trimmed(line.substr(0, line.find_first_of("#;")));
    if (line.empty()) continue;
    any = true;
    if (line[0] == '[') {
      const std::string name = lower(line);
      if (name == "[interface]") {
        section = Section::Interface;
      } else if (name == "[peer]") {
        section = Section::Peer;
        if (++peers > 1) return ParseError::SeveralPeers;
      } else {
        return ParseError::Syntax;
      }
      continue;
    }
    const size_t equals = line.find('=');
    if (equals == std::string::npos || equals == 0 || section == Section::None) return ParseError::Syntax;
    const std::string key = lower(trimmed(line.substr(0, equals)));
    const std::string value = trimmed(line.substr(equals + 1));
    const ParseError error =
        section == Section::Interface ? parseInterface(key, value, config) : parsePeer(key, value, config);
    if (error != ParseError::Ok) return error;
  }
  if (!any) return ParseError::Empty;
  if (config.privateKey.empty()) return ParseError::PrivateKey;
  if (config.address == 0) return ParseError::NoAddress;
  if (peers == 0) return ParseError::NoPeer;
  if (config.publicKey.empty()) return ParseError::PublicKey;
  if (config.endpointHost.empty()) return ParseError::NoEndpoint;
  if (config.allowed.empty()) return ParseError::NoAllowedIps;
  if (config.prefix == 32) {
    bool usable = false;
    for (const Network& n : config.allowed) usable = usable || !tooWide(n);
    if (!usable) return ParseError::AllowedEverything;
  }
  out = config;
  return ParseError::Ok;
}

std::string serialize(const Config& c) {
  std::string text = "[Interface]\nPrivateKey=" + c.privateKey + "\nAddress=" + networkText({c.address, c.prefix}) + "\n";
  if (c.listenPort != 0) text += "ListenPort=" + std::to_string(c.listenPort) + "\n";
  text += "MTU=" + std::to_string(c.mtu) + "\n[Peer]\nPublicKey=" + c.publicKey + "\n";
  if (!c.presharedKey.empty()) text += "PresharedKey=" + c.presharedKey + "\n";
  text += "Endpoint=" + c.endpointHost + ":" + std::to_string(c.endpointPort) + "\nAllowedIPs=";
  for (size_t i = 0; i < c.allowed.size(); ++i) text += (i == 0 ? "" : ",") + networkText(c.allowed[i]);
  text += "\nPersistentKeepalive=" + std::to_string(c.keepalive) + "\n";
  return text;
}

Routes routesFor(const Config& config, const std::vector<Network>& home) {
  Routes routes;
  const Network tunnel{config.address, config.prefix};
  auto atHome = [&home](const Network& n) {
    for (const Network& h : home) {
      if (n.overlaps(h)) return true;
    }
    return false;
  };
  if (atHome(tunnel)) {
    routes.overlapsHome = true;
    return routes;
  }
  bool tunnelAdded = false;
  for (const Network& n : config.allowed) {
    if (!tooWide(n) && !atHome(n)) {
      routes.allowed.push_back(n);
      continue;
    }
    if (!tooWide(n)) routes.leftOut = true;
    // 0.0.0.0/1 and 128.0.0.0/1 together mean everything too.
    if (tunnel.prefix < 32 && (tooWide(n) || n.contains(tunnel.address)) && !tunnelAdded) {
      routes.allowed.push_back(tunnel);
      tunnelAdded = true;
    }
  }
  routes.overlapsHome = routes.allowed.empty();
  return routes;
}

void LinkWatch::start(uint32_t now) {
  link_ = Link::Connecting;
  since_ = now;
  down_ = true;
  found_ = true;
  lookupAt_ = now;
}

bool LinkWatch::tick(uint32_t now, bool up) {
  if (up) {
    link_ = Link::Connected;
    down_ = false;
    found_ = true;
    return false;
  }
  if (!down_) {
    down_ = true;
    since_ = now;
  }
  if (link_ == Link::Connected) {
    if (now - since_ < kGraceMs) return false;
    link_ = Link::Connecting;
    lookupAt_ = now;
  }
  if (now - since_ >= kHandshakeMs) link_ = Link::Failed;
  return static_cast<int32_t>(now - lookupAt_) >= 0;
}

void LinkWatch::resolved(uint32_t now, bool found) {
  found_ = found;
  lookupAt_ = now + (found ? kLookupMs : kRetryLookupMs);
}

const char* LinkWatch::problem() const {
  if (link_ == Link::Connected || link_ == Link::Stopped) return "";
  if (!found_) return kServerNotFound;
  return link_ == Link::Failed ? kNoHandshake : "";
}

}  // namespace remote_access::wireguard
