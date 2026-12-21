#include "remote_access/remote_access.h"

#include <cstring>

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

void wipe(std::string& text) {
  text.assign(text.size(), '\0');
  text.clear();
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
  }
  return nullptr;
}

bool validKey(const std::string& provider, const std::string& key) {
  if (provider == kTailscale) return validTailscaleKey(key);
  if (provider == kNetbird) return validNetbirdKey(key);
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

bool isTailnetAddress(uint32_t address) { return (address & 0xffc00000u) == ((100u << 24) | (64u << 16)); }

bool viaRemoteAccess(const Status& status, uint32_t from) {
  if (isTailnetAddress(from)) return true;
  const uint32_t own = parseAddress(status.address);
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
      for (size_t i = 0; i < providers_.size(); ++i) {
        if (id != providers_[i]->id()) continue;
        chosen_ = i;
        if (id == kNetbird && validServer(server)) server_ = server;
        if (record.enabled == 1 && validKey(id, key) && (id != kNetbird || !server_.empty())) {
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
  if (!validKey(provider, key)) return Result::InvalidKey;
  std::string target;
  if (provider == kNetbird) {
    target = server.empty() ? kNetbirdCloud : server;
    if (!validServer(target)) return Result::InvalidServer;
  }
  // Another provider, server or key replaces the device the robot joined as.
  if (started_ || enabled_) leaving_ = &chosen();
  chosen_ = index;
  enabled_ = true;
  wipe(key_);
  key_ = key;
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

bool RemoteAccess::save() {
  Record record;
  record.version = kRecordVersion;
  std::strncpy(record.provider, chosen().id(), kMaxProviderLength);
  record.serverLength = static_cast<uint8_t>(server_.size());
  std::memcpy(record.server, server_.data(), server_.size());
  if (enabled_) {
    record.enabled = 1;
    record.keyLength = static_cast<uint8_t>(key_.size());
    std::memcpy(record.key, key_.data(), key_.size());
  }
  bool saved = storage_.write(kRecordKey, &record, sizeof(record));
  record = Record{};
  return saved;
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
  switch (p.link) {
    case Link::Connected: s.state = p.direct ? State::ConnectedDirect : State::ConnectedRelay; break;
    case Link::KeyRejected: s.state = State::KeyExpired; break;
    case Link::Failed: s.state = State::Error; break;
    case Link::Stopped:
    case Link::Connecting: s.state = State::Connecting; break;
  }
  return s;
}

}  // namespace remote_access