#include "remote_access/remote_access.h"

#include <cstring>

#include "remote_access/wireguard.h"

namespace remote_access {

namespace {

// Saved under kRecordKey as one fixed-size record: kRecordVersion, enabled
// (0/1), the chosen provider's id, the key's length and the key, the server's
// length and the server, padded with zeros. Turned off, the key is zeros: it
// is gone; the choice of provider and its server stay.
constexpr const char* kRecordKey = "remote";
constexpr uint8_t kRecordVersion = 2;
constexpr size_t kMaxProviderLength = 15;

struct Record {
  uint8_t version = 0;
  uint8_t enabled = 0;
  char provider[kMaxProviderLength + 1] = {};
  uint8_t keyLength = 0;
  char key[kMaxKeyLength] = {};
  uint8_t serverLength = 0;
  char server[kMaxServerLength] = {};
};

// A WireGuard configuration doesn't fit in the record's key: it has a record
// of its own, all zeros when WireGuard is off or not the choice.
constexpr const char* kWireguardKey = "wgconf";
constexpr uint8_t kWireguardVersion = 1;

struct WireguardRecord {
  uint8_t version = 0;
  uint8_t reserved = 0;
  uint16_t length = 0;
  char text[wireguard::kMaxSaved] = {};
};

// Version 1, before NetBird: Tailscale only.
struct RecordV1 {
  uint8_t version = 0;
  uint8_t enabled = 0;
  uint8_t keyLength = 0;
  char key[kMaxKeyLength] = {};
};

bool keyCharacter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
}

bool hexDigit(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

// A Headscale pre-auth key: "hskey-auth-" then letters, digits, dashes and
// underscores, or 48 hexadecimal digits (before Headscale 0.28).
bool validHeadscaleKey(const std::string& key) {
  if (key.size() < 16 || key.size() > kMaxKeyLength) return false;
  if (key.compare(0, 6, "tskey-") == 0) return false;
  if (key.compare(0, 6, "hskey-") == 0 && key.compare(0, 11, "hskey-auth-") != 0) return false;
  for (char c : key) {
    if (!keyCharacter(c) && c != '_') return false;
  }
  return true;
}

bool validTailscaleKey(const std::string& key) {
  static const std::string prefix = "tskey-";
  if (key.size() <= prefix.size() || key.size() > kMaxKeyLength) return false;
  if (key.compare(0, prefix.size(), prefix) != 0) return false;
  for (char c : key) {
    if (!keyCharacter(c)) return false;
  }
  return true;
}

// A UUID: 8-4-4-4-12 hexadecimal digits.
bool validNetbirdKey(const std::string& key) {
  if (key.size() != 36) return false;
  for (size_t i = 0; i < key.size(); ++i) {
    const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
    if (dash ? key[i] != '-' : !hexDigit(key[i])) return false;
  }
  return true;
}

bool hostCharacter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.';
}

// A host name of labels that don't start or end with a dash, as the Tailscale
// client wants it.
bool validHostName(const std::string& host) {
  size_t start = 0;
  while (start <= host.size()) {
    size_t end = host.find('.', start);
    if (end == std::string::npos) end = host.size();
    if (end == start || end - start > 63 || host[start] == '-' || host[end - 1] == '-') return false;
    start = end + 1;
  }
  return true;
}

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

uint32_t parseAddress(const std::string& text) {
  uint32_t address = 0;
  int parts = 0;
  size_t i = 0;
  while (parts < 4) {
    if (i >= text.size() || text[i] < '0' || text[i] > '9') return 0;
    uint32_t part = 0;
    while (i < text.size() && text[i] >= '0' && text[i] <= '9') part = part * 10 + (text[i++] - '0');
    if (part > 255) return 0;
    address = address << 8 | part;
    if (++parts < 4 && (i >= text.size() || text[i++] != '.')) return 0;
  }
  return i == text.size() ? address : 0;
}

}  // namespace

const char* stateName(State state) {
  switch (state) {
    case State::Off: return "off";
    case State::Connecting: return "connecting";
    case State::Connected: return "connected";
    case State::ConnectedDirect: return "connected_direct";
    case State::ConnectedRelay: return "connected_relay";
    case State::KeyExpired: return "key_expired";
    case State::Error: return "error";
    case State::Unsupported: return "unsupported";
    case State::RestartRequired: return "restart_required";
  }
  return "off";
}

const char* errorCode(Result result) {
  switch (result) {
    case Result::Ok: return nullptr;
    case Result::InvalidKey: return "invalid_key";
    case Result::Unsupported: return "unsupported";
    case Result::StorageFailed: return "storage";
    case Result::InvalidServer: return "invalid_url";
    case Result::UnknownProvider: return "invalid_provider";
    case Result::ServerTooLong: return "url_too_long";
    case Result::ServerNotHttps: return "url_not_https";
    case Result::ServerHasPath: return "url_path";
  }
  return nullptr;
}

bool validKey(const std::string& provider, const std::string& key, const std::string& server) {
  if (provider == kTailscale) return server.empty() ? validTailscaleKey(key) : validHeadscaleKey(key);
  if (provider == kNetbird) return validNetbirdKey(key);
  if (provider == kWireguard) {
    wireguard::Config config;
    return wireguard::parse(key, config) == wireguard::ParseError::Ok;
  }
  return false;
}

bool validServer(const std::string& url) {
  static const std::string scheme = "https://";
  if (url.size() > kMaxServerLength || url.compare(0, scheme.size(), scheme) != 0) return false;
  size_t i = scheme.size();
  const size_t hostStart = i;
  while (i < url.size() && hostCharacter(url[i])) ++i;
  if (i == hostStart) return false;
  if (i < url.size() && url[i] == ':') {
    const size_t portStart = ++i;
    uint32_t port = 0;
    while (i < url.size() && url[i] >= '0' && url[i] <= '9' && i - portStart < 5) port = port * 10 + (url[i++] - '0');
    if (i == portStart || port < 1 || port > 65535) return false;
  }
  if (i < url.size() && url[i] == '/') ++i;
  return i == url.size();
}

Result checkServer(const std::string& provider, const std::string& server) {
  if (provider == kNetbird) return validServer(server) ? Result::Ok : Result::InvalidServer;
  if (provider != kTailscale || server.empty()) return Result::Ok;
  static const std::string scheme = "https://";
  if (server.compare(0, scheme.size(), scheme) != 0) return Result::ServerNotHttps;
  const std::string host = serverHost(server);
  const size_t slash = server.find('/', scheme.size());
  if (slash != std::string::npos && slash + 1 < server.size()) return Result::ServerHasPath;
  if (host.size() > kMaxHeadscaleHost || server.size() > kMaxServerLength) return Result::ServerTooLong;
  return validServer(server) && validHostName(host) ? Result::Ok : Result::InvalidServer;
}

std::string serverHost(const std::string& url) {
  const size_t start = std::strlen("https://");
  if (url.size() <= start) return "";
  return url.substr(start, url.find_first_of(":/", start) - start);
}

uint16_t serverPort(const std::string& url) {
  const size_t colon = url.find(':', std::strlen("https://"));
  if (colon == std::string::npos) return 443;
  uint32_t port = 0;
  for (size_t i = colon + 1; i < url.size() && url[i] >= '0' && url[i] <= '9'; ++i) port = port * 10 + (url[i] - '0');
  return static_cast<uint16_t>(port);
}

void wipe(std::string& text) {
  text.assign(text.size(), '\0');
  text.clear();
}

std::string netbirdErrorText(const std::string& error) {
  // The client's messages that never name a server or an address.
  static const char* const kPlain[] = {
      "invalid server key",          "cannot decrypt login response", "Signal registration timed out",
      "Firewall update failed",      "Out of memory",                 "Cannot start the sync stream",
      "Management connection lost",  "Sync stream closed by server",  "Device key",
  };
  if (error.empty()) return "";
  for (const char* plain : kPlain) {
    if (error.compare(0, std::strlen(plain), plain) == 0) return error;
  }
  auto starts = [&error](const char* text) { return error.compare(0, std::strlen(text), text) == 0; };
  if (starts("Connection to management")) return "management server unreachable";
  if (starts("Signal connection")) return "signal server unreachable";
  if (starts("Unsupported signal protocol") || starts("Cannot parse signal URI")) return "signal server address not usable";
  if (starts("Login failed")) return "Login failed";
  if (starts("GetServerKey failed")) return "management server gave no key";
  if (starts("Setting the NetBird address")) return "could not set the NetBird address";
  return "other error";
}

bool parseServerKey(const std::string& answer, uint8_t key[32]) {
  // "HTTP/1.1 200 OK"
  if (answer.size() < 13) return false;
  if (answer.compare(0, 7, "HTTP/1.") != 0 || answer.compare(8, 5, " 200 ") != 0) return false;
  static const std::string name = "\"publicKey\"";
  static const std::string prefix = "\"mkey:";
  size_t at = answer.find(name);
  if (at == std::string::npos) return false;
  at += name.size();
  while (at < answer.size() && (answer[at] == ' ' || answer[at] == ':')) ++at;
  if (answer.compare(at, prefix.size(), prefix) != 0) return false;
  at += prefix.size();
  if (answer.size() < at + 65 || answer[at + 64] != '"') return false;
  uint8_t read[32];
  uint8_t any = 0;
  for (size_t i = 0; i < 32; ++i) {
    const int high = hexValue(answer[at + 2 * i]);
    const int low = hexValue(answer[at + 2 * i + 1]);
    if (high < 0 || low < 0) return false;
    read[i] = static_cast<uint8_t>(high << 4 | low);
    any |= read[i];
  }
  if (any == 0) return false;
  std::memcpy(key, read, sizeof(read));
  return true;
}

bool isTailnetAddress(uint32_t address) { return (address & 0xffc00000u) == ((100u << 24) | (64u << 16)); }

bool viaRemoteAccess(const Status& status, uint32_t from, uint32_t to) {
  if (isTailnetAddress(from)) return true;
  for (const Network& network : status.networks) {
    if (network.contains(from)) return true;
  }
  const uint32_t own = parseAddress(status.address);
  if (own != 0 && to == own) return true;
  if (own == 0 || status.prefixLength == 0 || status.prefixLength > 32) return false;
  const uint32_t mask = status.prefixLength == 32 ? 0xffffffffu : ~(0xffffffffu >> status.prefixLength);
  return (from & mask) == (own & mask);
}

std::string addressText(uint32_t address) {
  if (address == 0) return "";
  return std::to_string(address >> 24) + "." + std::to_string(address >> 16 & 0xff) + "." +
         std::to_string(address >> 8 & 0xff) + "." + std::to_string(address & 0xff);
}

Provider* RemoteAccess::find(const std::string& id) const {
  for (Provider* provider : providers_) {
    if (id == provider->id()) return provider;
  }
  return nullptr;
}

void RemoteAccess::begin(const std::string& deviceName) {
  deviceName_ = deviceName;
  Record record;
  RecordV1 old;
  if (storage_.read(kRecordKey, &record, sizeof(record))) {
    if (record.version == kRecordVersion && record.provider[kMaxProviderLength] == '\0' &&
        record.keyLength <= kMaxKeyLength && record.serverLength <= kMaxServerLength) {
      std::string id(record.provider);
      std::string key(record.key, record.keyLength);
      std::string server(record.server, record.serverLength);
      if (id == kWireguard) {
        WireguardRecord saved;
        key.clear();
        if (storage_.read(kWireguardKey, &saved, sizeof(saved)) && saved.version == kWireguardVersion &&
            saved.length <= sizeof(saved.text)) {
          key.assign(saved.text, saved.length);
        }
        saved = WireguardRecord{};
      }
      for (size_t i = 0; i < providers_.size(); ++i) {
        if (id != providers_[i]->id()) continue;
        chosen_ = i;
        // A server that can't be used leaves Remote access off: never the
        // provider's own server instead.
        const bool serverOk = checkServer(id, server) == Result::Ok;
        if (serverOk) server_ = server;
        if (record.enabled == 1 && serverOk && validKey(id, key, server)) {
          enabled_ = true;
          key_ = key;
        }
      }
      wipe(key);
    }
  } else if (storage_.read(kRecordKey, &old, sizeof(old))) {
    if (old.version == 1 && old.enabled == 1 && old.keyLength <= kMaxKeyLength) {
      std::string key(old.key, old.keyLength);
      for (size_t i = 0; i < providers_.size(); ++i) {
        if (std::strcmp(providers_[i]->id(), kTailscale) == 0 && validKey(kTailscale, key)) {
          chosen_ = i;
          enabled_ = true;
          key_ = key;
        }
      }
      wipe(key);
    }
    save();
  }
  record = Record{};
  old = RecordV1{};
}

Result RemoteAccess::turnOn(const std::string& provider, const std::string& key, const std::string& server) {
  size_t index = providers_.size();
  for (size_t i = 0; i < providers_.size(); ++i) {
    if (provider == providers_[i]->id()) index = i;
  }
  if (index == providers_.size()) return Result::UnknownProvider;
  if (!providers_[index]->available()) return Result::Unsupported;
  std::string target = provider == kWireguard ? "" : server;
  if (provider == kNetbird && server.empty()) target = kNetbirdCloud;
  const Result serverResult = checkServer(provider, target);
  if (serverResult != Result::Ok) return serverResult;
  if (!validKey(provider, key, target)) return Result::InvalidKey;
  // Another provider, server or key replaces the device the robot joined as.
  if (started_ || enabled_) leaving_ = &chosen();
  chosen_ = index;
  enabled_ = true;
  wipe(key_);
  key_ = key;
  if (provider == kWireguard) {
    wireguard::Config config;
    wireguard::parse(key, config);
    key_ = wireguard::serialize(config);  // what the robot uses, in a form that fits its record
    wipe(config.privateKey);
    wipe(config.presharedKey);
  }
  server_ = target;
  startFailed_ = false;
  return save() ? Result::Ok : Result::StorageFailed;
}

Result RemoteAccess::turnOn(const std::string& key) { return turnOn(chosen().id(), key, server_); }

Result RemoteAccess::turnOff() {
  if (started_ || enabled_) leaving_ = &chosen();
  enabled_ = false;
  wipe(key_);
  startFailed_ = false;
  restartRequired_ = false;
  return save() ? Result::Ok : Result::StorageFailed;
}

// Writes the WireGuard configuration, or zeros over a former one.
bool RemoteAccess::saveWireguard() {
  WireguardRecord record;
  const bool used = enabled_ && std::strcmp(chosen().id(), kWireguard) == 0;
  if (!used && (!storage_.read(kWireguardKey, &record, sizeof(record)) || record.version == 0)) return true;
  record = WireguardRecord{};
  if (used) {
    if (key_.size() > sizeof(record.text)) return false;
    record.version = kWireguardVersion;
    record.length = static_cast<uint16_t>(key_.size());
    std::memcpy(record.text, key_.data(), key_.size());
  }
  const bool saved = storage_.write(kWireguardKey, &record, sizeof(record));
  record = WireguardRecord{};
  return saved;
}

bool RemoteAccess::save() {
  const bool wireguardSaved = saveWireguard();
  Record record;
  record.version = kRecordVersion;
  std::strncpy(record.provider, chosen().id(), kMaxProviderLength);
  record.serverLength = static_cast<uint8_t>(server_.size());
  std::memcpy(record.server, server_.data(), server_.size());
  if (enabled_) {
    record.enabled = 1;
    if (std::strcmp(chosen().id(), kWireguard) != 0) {
      record.keyLength = static_cast<uint8_t>(key_.size());
      std::memcpy(record.key, key_.data(), key_.size());
    }
  }
  bool saved = storage_.write(kRecordKey, &record, sizeof(record));
  record = Record{};
  return saved && wireguardSaved;
}

void RemoteAccess::tick(bool wifiConnected) {
  const bool wifiCameBack = wifiConnected && !wifiWas_;
  wifiWas_ = wifiConnected;

  if (leaving_ != nullptr) {
    leaving_->stop();
    leaving_->forget();
    leaving_ = nullptr;
    started_ = false;
  }
  Provider& provider = chosen();
  if (!enabled_ || !provider.available() || !wifiConnected) return;

  if (started_) {
    if (wifiCameBack) provider.networkChanged();
    provider.tick();
    return;
  }
  // A client that starts once per boot already ran: only a restart helps.
  if (startedOnce_) {
    restartRequired_ = true;
    return;
  }
  const uint32_t now = clock_.nowMs();
  if (startFailed_ && static_cast<int32_t>(now - (failedAt_ + kRetryMs)) < 0) return;
  started_ = provider.start(key_, deviceName_, server_);
  startFailed_ = !started_;
  failedAt_ = now;
  if (started_ && provider.startsOncePerBoot()) startedOnce_ = true;
}

Status RemoteAccess::status() const {
  Status s;
  const Provider& provider = chosen();
  s.enabled = enabled_;
  s.provider = provider.id();
  s.routes = provider.routes();
  s.server = server_;
  s.deviceName = deviceName_;
  for (const Provider* p : providers_) s.providers.push_back({p->id(), p->available(), p->routes()});
  if (!provider.available()) {
    s.state = State::Unsupported;
    return s;
  }
  if (!enabled_) return s;
  if (restartRequired_) {
    s.state = State::RestartRequired;
    return s;
  }
  if (startFailed_) {
    s.state = State::Error;
    return s;
  }
  s.state = State::Connecting;
  if (!started_) return s;
  ProviderStatus p = provider.status();
  s.address = addressText(p.address);
  s.prefixLength = p.address != 0 ? p.prefixLength : 0;
  s.keyExpiry = p.keyExpiry;
  s.problem = p.problem;
  s.networks = p.networks;
  switch (p.link) {
    case Link::Connected:
      s.state = p.viaOwnServer ? State::Connected : p.direct ? State::ConnectedDirect : State::ConnectedRelay;
      break;
    case Link::KeyRejected: s.state = State::KeyExpired; break;
    case Link::Failed: s.state = State::Error; break;
    case Link::Stopped:
    case Link::Connecting: s.state = State::Connecting; break;
  }
  return s;
}

}  // namespace remote_access