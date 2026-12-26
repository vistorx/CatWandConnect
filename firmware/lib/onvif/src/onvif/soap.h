#pragma once

// The SOAP texts of the Camera search: the requests, their WS-UsernameToken
// login, and what is read from the answers (ONVIF ver10 device and media
// services, ver20 media). Pure.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace onvif {

constexpr size_t kMaxProfiles = 12;

// --- Login --------------------------------------------------------------------

std::string sha1(std::string_view data);  // 20 raw bytes

// Base64(SHA-1(nonce + created + password)), as WS-UsernameToken wants it.
std::string passwordDigest(const std::string& nonce, const std::string& created, const std::string& password);
// The Header content that carries the login; the password is only in the digest.
std::string securityHeader(const std::string& user, const std::string& password, const std::string& nonce,
                           const std::string& created);
// "2026-12-26T03:04:05Z", from seconds since 1970 UTC.
std::string createdAt(int64_t epoch);

// --- Requests -------------------------------------------------------------------

std::string envelope(const std::string& header, const std::string& body);
std::string dateTimeBody();
std::string servicesBody();
std::string capabilitiesBody();
// `media2`: for the ver20 media service.
std::string profilesBody(bool media2);
std::string streamUriBody(const std::string& token, bool media2);
std::string snapshotUriBody(const std::string& token, bool media2);

// --- Answers ----------------------------------------------------------------------

// Seconds since 1970; 0 when missing or impossible. `local` is the camera's
// local time read as if it were UTC.
struct CameraClock {
  int64_t utc = 0;
  int64_t local = 0;
};
CameraClock parseClock(std::string_view xml);
// An HTTP Date header, 0 when unreadable.
int64_t parseHttpDate(std::string_view text);

// The media services' addresses, as the camera gives them; "" without one.
// From GetServices or GetCapabilities.
struct Services {
  std::string media;
  std::string media2;
};
Services parseServices(std::string_view xml);

// "" when the answer is no SOAP fault, else its most precise code, SOAP 1.1
// or 1.2, letters only and short: it goes to the log.
std::string faultCode(std::string_view xml);
bool authFault(const std::string& code);

enum class Codec { Unknown, H264, H265, Jpeg, Mpeg4 };
Codec parseCodec(std::string_view name);
const char* codecName(Codec codec);  // "h264"…, in the API and the log

// A media profile with a video encoder. 0: not given.
struct Profile {
  std::string token;
  std::string name;
  Codec codec = Codec::Unknown;
  int width = 0;
  int height = 0;
  int fps = 0;
};
// The profiles read before the end or the first mistake, kMaxProfiles at most.
std::vector<Profile> parseProfiles(std::string_view xml);

// The first Uri of a GetStreamUri or GetSnapshotUri answer, as given.
std::string parseUri(std::string_view xml);

}  // namespace onvif
