#include "camera/camera.h"

#include <cstdint>
#include <cstring>

namespace camera {

namespace {

// Stored as {kRecordVersion, mode (0 = stream, 1 = snapshot), length,
// address padded to kMaxAddressLength} under kKey in the settings storage.
// No record means "never set".
constexpr const char* kKey = "camera";
constexpr uint8_t kRecordVersion = 1;

struct Record {
  uint8_t version;
  uint8_t mode;
  uint8_t length;
  char address[kMaxAddressLength];
};

static_assert(kMaxAddressLength <= 255, "the length is stored in one byte");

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
  return std::string::npos;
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

Camera load(cwc::Storage& storage) {
  Record record{};
  Camera camera;
  if (!storage.read(kKey, &record, sizeof(record)) || record.version != kRecordVersion || record.mode > 1 ||
      record.length > kMaxAddressLength) {
    return camera;
  }
  std::string address(record.address, record.length);
  if (!validAddress(address)) return camera;
  camera.address = address;
  camera.mode = record.mode == 1 ? Mode::Snapshot : Mode::Stream;
  return camera;
}

bool save(cwc::Storage& storage, const Camera& camera) {
  if (!validAddress(camera.address)) return false;
  Record record{};
  record.version = kRecordVersion;
  record.mode = camera.mode == Mode::Snapshot ? 1 : 0;
  record.length = static_cast<uint8_t>(camera.address.size());
  std::memcpy(record.address, camera.address.data(), camera.address.size());
  return storage.write(kKey, &record, sizeof(record));
}

}  // namespace camera
