#pragma once

// Logging in to a camera, over HTTP or RTSP (same headers): Basic, and Digest
// with MD5 (RFC 2617 with qop=auth, and the older RFC 2069 form without qop).
// Nothing is sent before the camera asks, so a login never goes out in clear
// to a camera that can do Digest. Pure and self-contained: the caller gives
// the random client nonce. Never log a header or a challenge.

#include <cstdint>
#include <string>
#include <vector>

namespace camera {

std::string base64(const std::string& data);
std::string md5Hex(const std::string& data);  // lowercase

class Authenticator {
 public:
  enum class Scheme { None, Basic, Digest };

  Authenticator() = default;
  Authenticator(std::string user, std::string password) : user_(std::move(user)), password_(std::move(password)) {}

  // The "Authorization: …\r\n" line for one request, or "" when there is no
  // login or the camera hasn't asked for one yet. `uri` exactly as on the
  // request line; `cnonce`: random letters and digits, new each time.
  std::string header(const std::string& method, const std::string& uri, const std::string& cnonce);

  // After a 401, with the values of its WWW-Authenticate headers: whether to
  // send the request again (with the new header()). False: the login is
  // refused, or there is none, or no scheme we know.
  bool challenged(const std::vector<std::string>& wwwAuthenticate);

  // The camera took the last header().
  void accepted();

  // A copy for another connection to the same camera, which starts with what
  // the camera last asked for instead of a refused request.
  Authenticator fork();

  // The camera has taken this login. Until then, a second refusal is final:
  // cameras lock an account after a few wrong logins.
  bool proven() const { return proven_; }

  Scheme scheme() const { return challenge_.scheme; }
  const char* schemeName() const;  // for the log: "none", "Basic", "Digest"

 private:
  struct Challenge {
    Scheme scheme = Scheme::None;
    std::string realm, nonce, opaque;
    bool hasOpaque = false;
    bool qopAuth = false;
    bool algorithm = false;  // the camera named MD5: name it back
    bool stale = false;
  };
  static void read(const std::string& value, Challenge& best);

  std::string user_, password_;
  Challenge challenge_;
  uint32_t count_ = 0;     // uses of the nonce
  bool sent_ = false;      // the last request carried a login
  bool proven_ = false;    // this challenge came from an earlier exchange that worked
  int renewals_ = 0;       // new nonces in a row without a success
};

}  // namespace camera
