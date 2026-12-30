#include "camera/camera.h"

#include <cstdint>
#include <cstring>

#include "camera/relay.h"

namespace camera {

namespace {

// Stored under kKey in the settings storage. No record means "never set".
// Version 1 (before the relay): {1, mode (0 = stream, 1 = snapshot), length,
// address padded to kMaxAddressLength}; a login could only be in the address.
// Version 2 adds the relay choice and the login, each with its length.
constexpr const char* kKey = "camera";

struct RecordV1 {
  uint8_t version;
  uint8_t mode;
  uint8_t length;
  char address[kMaxAddressLength];
};

struct Record {
  uint8_t version;
  uint8_t mode;
  uint8_t relay;
  uint8_t length;
  char address[kMaxAddressLength];
  uint8_t userLength;
  char user[kMaxUserLength];
  uint8_t passwordLength;
  char password[kMaxPasswordLength];
};

constexpr uint8_t kRecordVersion = 2;

static_assert(kMaxAddressLength <= 255 && kMaxUserLength <= 255 && kMaxPasswordLength <= 255,
              "lengths are stored in one byte");

bool startsWithNoCase(const std::string& text, const char* prefix) {
  size_t n = std::strlen(prefix);
  if (text.size() < n) return false;
  for (size_t i = 0; i < n; ++i) {
    char c = text[i];
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (c != prefix[i]) return false;
  }
  return true;
}

// Where the authority (user:password@host:port) starts, or npos.
size_t authorityStart(const std::string& address) {
  if (startsWithNoCase(address, "http://")) return 7;
  if (startsWithNoCase(address, "https://")) return 8;
  if (startsWithNoCase(address, "rtsp://")) return 7;
  return std::string::npos;
}

// "scheme://host:port" in lowercase, without the login: who receives a login
// sent to `address`.
std::string serverOf(const std::string& address) {
  size_t start = authorityStart(address);
  if (start == std::string::npos) return "";
  std::string server = address.substr(0, address.find_first_of("/?#", start));
  size_t at = server.rfind('@');
  if (at != std::string::npos) server.erase(start, at + 1 - start);
  for (char& c : server) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  const std::string port = isRtsp(address) ? ":554" : start == 7 ? ":80" : ":443";
  if (server.size() > port.size() && server.compare(server.size() - port.size(), port.size(), port) == 0) {
    server.erase(server.size() - port.size());
  }
  return server;
}

bool printable(const std::string& text) {
  for (char c : text) {
    unsigned char u = static_cast<unsigned char>(c);
    if (u < 0x20 || u >= 0x7f) return false;
  }
  return true;
}

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string percentDecoded(const std::string& text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%' && i + 2 < text.size() && hexValue(text[i + 1]) >= 0 && hexValue(text[i + 2]) >= 0) {
      out += static_cast<char>(hexValue(text[i + 1]) * 16 + hexValue(text[i + 2]));
      i += 2;
    } else {
      out += text[i];
    }
  }
  return out;
}

}  // namespace

const char* modeName(Mode mode) { return mode == Mode::Snapshot ? "snapshot" : "stream"; }

bool parseMode(const std::string& name, Mode& mode) {
  if (name == "stream") mode = Mode::Stream;
  else if (name == "snapshot") mode = Mode::Snapshot;
  else return false;
  return true;
}

bool validAddress(const std::string& address) {
  if (address.empty()) return true;
  if (address.size() > kMaxAddressLength || authorityStart(address) == std::string::npos) return false;
  for (char c : address) {
    unsigned char u = static_cast<unsigned char>(c);
    if (u <= 0x20 || u >= 0x7f || c == '"' || c == '\'' || c == '<' || c == '>' || c == '\\' || c == '`') {
      return false;
    }
  }
  return !hostOf(address).empty();
}

std::string hostOf(const std::string& address) {
  size_t start = authorityStart(address);
  if (start == std::string::npos) return "";
  size_t end = address.find_first_of("/?#", start);
  std::string authority = address.substr(start, end == std::string::npos ? std::string::npos : end - start);
  size_t at = authority.rfind('@');
  if (at != std::string::npos) authority.erase(0, at + 1);
  if (!authority.empty() && authority[0] == '[') {  // IPv6
    size_t close = authority.find(']');
    return close == std::string::npos ? "" : authority.substr(1, close - 1);
  }
  return authority.substr(0, authority.find(':'));
}

bool isRtsp(const std::string& address) { return startsWithNoCase(address, "rtsp://"); }

bool relayable(const std::string& address) { return startsWithNoCase(address, "http://") || isRtsp(address); }

bool relayed(const Camera& camera, bool relaySupported) {
  return relaySupported && camera.set() && relayable(camera.address) && (camera.relay || camera.hasCredentials() || isRtsp(camera.address));
}

bool validUser(const std::string& user) {
  return user.size() <= kMaxUserLength && printable(user) && user.find(':') == std::string::npos;
}

bool validPassword(const std::string& password) {
  return password.size() <= kMaxPasswordLength && printable(password);
}

bool takeCredentials(std::string& address, std::string& user, std::string& password) {
  size_t start = authorityStart(address);
  if (start == std::string::npos) return false;
  size_t end = address.find_first_of("/?#", start);
  size_t at = address.rfind('@', end == std::string::npos ? std::string::npos : end - 1);
  if (at == std::string::npos || at < start) return false;
  std::string userinfo = address.substr(start, at - start);
  size_t colon = userinfo.find(':');
  user = percentDecoded(userinfo.substr(0, colon));
  password = colon == std::string::npos ? "" : percentDecoded(userinfo.substr(colon + 1));
  address.erase(start, at + 1 - start);
  return true;
}

const char* updateErrorName(UpdateError error) {
  switch (error) {
    case UpdateError::InvalidAddress: return "invalid_camera_address";
    case UpdateError::InvalidUser: return "invalid_camera_user";
    case UpdateError::InvalidPassword: return "invalid_camera_password";
    case UpdateError::RelayUnsupported: return "camera_relay_unsupported";
    case UpdateError::RelayNeedsHttp: return "camera_relay_https";
    case UpdateError::RtspUnsupported: return "camera_rtsp_unsupported";
    case UpdateError::None: break;
  }
  return "";
}

UpdateError applyUpdate(const Camera& saved, const Update& update, bool relaySupported, Camera& next) {
  if (!validAddress(update.address)) return UpdateError::InvalidAddress;
  Camera result;
  result.mode = update.mode;
  result.relay = update.relay.value_or(saved.set() ? saved.relay : true);
  if (update.address.empty()) {
    next = result;  // no camera, no login
    return UpdateError::None;
  }
  result.address = update.address;
  if (isRtsp(result.address)) {
    if (!relaySupported) return UpdateError::RtspUnsupported;
    result.mode = Mode::Stream;
    result.relay = true;
  }
  // The saved login stays with the camera it was typed for: another server
  // must not receive it. One that can't be used (saved in the address by an
  // older firmware) is dropped rather than refused.
  if (!update.forgetCredentials && saved.hasCredentials() && relaySupported && relayable(result.address) &&
      serverOf(result.address) == serverOf(saved.address)) {
    result.user = saved.user;
    result.password = saved.password;
  }
  std::string inlineUser, inlinePassword;
  if (takeCredentials(result.address, inlineUser, inlinePassword)) {
    result.user = inlineUser;
    result.password = inlinePassword;
  }
  Target target;
  if (isRtsp(result.address) && !parseTarget(result.address, target)) return UpdateError::InvalidAddress;
  if (update.user && !update.user->empty()) result.user = *update.user;
  if (update.password && !update.password->empty()) result.password = *update.password;
  if (!validUser(result.user)) return UpdateError::InvalidUser;
  if (!validPassword(result.password)) return UpdateError::InvalidPassword;
  if (result.user.empty() && !result.password.empty()) return UpdateError::InvalidUser;
  if (result.hasCredentials()) {
    if (!relaySupported) return UpdateError::RelayUnsupported;
    if (!relayable(result.address)) return UpdateError::RelayNeedsHttp;
    result.relay = true;
  }
  next = result;
  return UpdateError::None;
}

Camera load(cwc::Storage& storage) {
  Camera camera;
  Record record{};
  if (storage.read(kKey, &record, sizeof(record))) {
    if (record.version != kRecordVersion || record.mode > 1 || record.length > kMaxAddressLength ||
        record.userLength > kMaxUserLength || record.passwordLength > kMaxPasswordLength) {
      return camera;
    }
    std::string address(record.address, record.length);
    std::string user(record.user, record.userLength);
    std::string password(record.password, record.passwordLength);
    if (!validAddress(address) || !validUser(user) || !validPassword(password)) return camera;
    camera.address = address;
    camera.mode = record.mode == 1 ? Mode::Snapshot : Mode::Stream;
    camera.relay = record.relay != 0;
    camera.user = user;
    camera.password = password;
    return camera;
  }
  RecordV1 old{};
  if (!storage.read(kKey, &old, sizeof(old)) || old.version != 1 || old.mode > 1 || old.length > kMaxAddressLength) {
    return camera;
  }
  std::string address(old.address, old.length);
  if (!validAddress(address)) return camera;
  std::string user, password;
  takeCredentials(address, user, password);
  if (!validUser(user) || !validPassword(password)) user = password = "";
  camera.address = address;
  camera.mode = old.mode == 1 ? Mode::Snapshot : Mode::Stream;
  camera.user = user;
  camera.password = password;
  return camera;
}

bool save(cwc::Storage& storage, const Camera& camera) {
  if (!validAddress(camera.address) || !validUser(camera.user) || !validPassword(camera.password)) return false;
  Record record{};
  record.version = kRecordVersion;
  record.mode = camera.mode == Mode::Snapshot ? 1 : 0;
  record.relay = camera.relay ? 1 : 0;
  record.length = static_cast<uint8_t>(camera.address.size());
  std::memcpy(record.address, camera.address.data(), camera.address.size());
  record.userLength = static_cast<uint8_t>(camera.user.size());
  std::memcpy(record.user, camera.user.data(), camera.user.size());
  record.passwordLength = static_cast<uint8_t>(camera.password.size());
  std::memcpy(record.password, camera.password.data(), camera.password.size());
  return storage.write(kKey, &record, sizeof(record));
}

}  // namespace camera
