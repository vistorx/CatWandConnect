#include "camera/http_auth.h"

#include <cstdio>
#include <cstring>

namespace camera {

namespace {

constexpr int kMaxRenewals = 2;
constexpr size_t kMaxValueLength = 256;  // of a realm, nonce or opaque

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool sameNoCase(const std::string& a, const char* b) {
  if (a.size() != std::strlen(b)) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (lower(a[i]) != b[i]) return false;
  }
  return true;
}

uint32_t rotl(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

void md5Block(const uint8_t* p, uint32_t* state) {
  static const uint32_t k[64] = {
      0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
      0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
      0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
      0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
      0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
      0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
      0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
      0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
  static const uint8_t r[16] = {7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21};
  uint32_t w[16];
  for (int i = 0; i < 16; ++i) {
    w[i] = p[4 * i] | p[4 * i + 1] << 8 | p[4 * i + 2] << 16 | static_cast<uint32_t>(p[4 * i + 3]) << 24;
  }
  uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
  for (int i = 0; i < 64; ++i) {
    uint32_t f;
    int g;
    if (i < 16) f = (b & c) | (~b & d), g = i;
    else if (i < 32) f = (d & b) | (~d & c), g = (5 * i + 1) & 15;
    else if (i < 48) f = b ^ c ^ d, g = (3 * i + 5) & 15;
    else f = c ^ (b | ~d), g = (7 * i) & 15;
    uint32_t next = b + rotl(a + f + k[i] + w[g], r[(i / 16) * 4 + (i & 3)]);
    a = d;
    d = c;
    c = b;
    b = next;
  }
  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
}

std::string quoted(const std::string& text) {
  std::string out = "\"";
  for (char c : text) {
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) continue;  // never a line end in a header
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  return out + "\"";
}

}  // namespace

std::string base64(const std::string& data) {
  static const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  size_t i = 0;
  for (; i + 2 < data.size(); i += 3) {
    uint32_t n = (uint8_t(data[i]) << 16) | (uint8_t(data[i + 1]) << 8) | uint8_t(data[i + 2]);
    out += kAlphabet[(n >> 18) & 63];
    out += kAlphabet[(n >> 12) & 63];
    out += kAlphabet[(n >> 6) & 63];
    out += kAlphabet[n & 63];
  }
  if (i + 1 == data.size()) {
    uint32_t n = uint8_t(data[i]) << 16;
    out += kAlphabet[(n >> 18) & 63];
    out += kAlphabet[(n >> 12) & 63];
    out += "==";
  } else if (i + 2 == data.size()) {
    uint32_t n = (uint8_t(data[i]) << 16) | (uint8_t(data[i + 1]) << 8);
    out += kAlphabet[(n >> 18) & 63];
    out += kAlphabet[(n >> 12) & 63];
    out += kAlphabet[(n >> 6) & 63];
    out += '=';
  }
  return out;
}

std::string md5Hex(const std::string& data) {
  uint32_t state[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
  std::string padded = data;
  padded += static_cast<char>(0x80);
  while (padded.size() % 64 != 56) padded += '\0';
  uint64_t bits = static_cast<uint64_t>(data.size()) * 8;
  for (int i = 0; i < 8; ++i) padded += static_cast<char>(bits >> (8 * i));
  for (size_t i = 0; i < padded.size(); i += 64) md5Block(reinterpret_cast<const uint8_t*>(padded.data()) + i, state);
  std::string out;
  for (uint32_t word : state) {
    for (int i = 0; i < 4; ++i) {
      static const char kHex[] = "0123456789abcdef";
      uint8_t byte = static_cast<uint8_t>(word >> (8 * i));
      out += kHex[byte >> 4];
      out += kHex[byte & 15];
    }
  }
  return out;
}

const char* Authenticator::schemeName() const {
  switch (challenge_.scheme) {
    case Scheme::Basic: return "Basic";
    case Scheme::Digest: return "Digest";
    case Scheme::None: break;
  }
  return "none";
}

// One header value may hold several challenges: `Basic realm="a", Digest
// realm="b", nonce="c"`. A word followed by a space (or the end) starts one,
// a word followed by `=` is a parameter of the current one.
void Authenticator::read(const std::string& value, Challenge& best) {
  Challenge current;
  bool usable = true;  // false: an algorithm or a qop we don't know
  auto close = [&] {
    bool known = current.scheme == Scheme::Basic ||
                 (current.scheme == Scheme::Digest && usable && !current.nonce.empty());
    if (known && (best.scheme == Scheme::None || (best.scheme == Scheme::Basic && current.scheme == Scheme::Digest))) {
      best = current;
    }
    current = Challenge{};
    usable = true;
  };
  size_t i = 0;
  const size_t n = value.size();
  auto separator = [&](char c) { return c == ' ' || c == '\t' || c == ','; };
  while (i < n) {
    while (i < n && separator(value[i])) ++i;
    size_t start = i;
    while (i < n && !separator(value[i]) && value[i] != '=') ++i;
    std::string word = value.substr(start, i - start);
    size_t after = i;
    while (after < n && (value[after] == ' ' || value[after] == '\t')) ++after;
    if (after >= n || value[after] != '=') {
      if (word.empty()) {
        ++i;
        continue;
      }
      close();
      if (sameNoCase(word, "basic")) current.scheme = Scheme::Basic;
      else if (sameNoCase(word, "digest")) current.scheme = Scheme::Digest;
      continue;
    }
    i = after + 1;
    while (i < n && (value[i] == ' ' || value[i] == '\t')) ++i;
    std::string text;
    if (i < n && value[i] == '"') {
      for (++i; i < n && value[i] != '"'; ++i) {
        if (value[i] == '\\' && i + 1 < n) ++i;
        text += value[i];
      }
      if (i < n) ++i;
    } else {
      while (i < n && !separator(value[i])) text += value[i++];
    }
    if (text.size() > kMaxValueLength) {
      usable = false;
    } else if (sameNoCase(word, "realm")) {
      current.realm = text;
    } else if (sameNoCase(word, "nonce")) {
      current.nonce = text;
    } else if (sameNoCase(word, "opaque")) {
      current.opaque = text;
      current.hasOpaque = true;
    } else if (sameNoCase(word, "stale")) {
      current.stale = sameNoCase(text, "true");
    } else if (sameNoCase(word, "algorithm")) {
      current.algorithm = true;
      if (!sameNoCase(text, "md5")) usable = false;
    } else if (sameNoCase(word, "qop")) {
      bool any = false;
      std::string option;
      for (char c : text + ",") {
        if (c != ',') {
          if (c != ' ') option += c;
          continue;
        }
        if (sameNoCase(option, "auth")) current.qopAuth = true;
        if (!option.empty()) any = true;
        option.clear();
      }
      if (any && !current.qopAuth) usable = false;  // auth-int only
    }
  }
  close();
}

bool Authenticator::challenged(const std::vector<std::string>& wwwAuthenticate) {
  if (user_.empty()) return false;
  Challenge asked;
  bool named = false;
  for (const std::string& value : wwwAuthenticate) {
    if (!value.empty()) named = true;
    read(value, asked);
  }
  if (asked.scheme == Scheme::None) {
    if (named || sent_) return false;
    asked.scheme = Scheme::Basic;  // it refused without saying how to log in
  }
  if (sent_) {
    bool again = asked.scheme == Scheme::Digest && (asked.stale || proven_ || challenge_.scheme != Scheme::Digest);
    if (!again || ++renewals_ > kMaxRenewals) return false;
  }
  challenge_ = asked;
  count_ = 0;
  sent_ = false;
  proven_ = false;
  return true;
}

void Authenticator::accepted() {
  if (!sent_) return;
  proven_ = true;
  renewals_ = 0;
}

Authenticator Authenticator::fork() {
  Authenticator copy = *this;
  copy.sent_ = false;
  copy.proven_ = challenge_.scheme != Scheme::None;
  copy.renewals_ = 0;
  ++count_;
  return copy;
}

std::string Authenticator::header(const std::string& method, const std::string& uri, const std::string& cnonce) {
  if (challenge_.scheme == Scheme::None || user_.empty()) return "";
  sent_ = true;
  if (challenge_.scheme == Scheme::Basic) return "Authorization: Basic " + base64(user_ + ":" + password_) + "\r\n";
  const std::string ha1 = md5Hex(user_ + ":" + challenge_.realm + ":" + password_);
  const std::string ha2 = md5Hex(method + ":" + uri);
  std::string out = "Authorization: Digest username=" + quoted(user_) + ", realm=" + quoted(challenge_.realm) +
                    ", nonce=" + quoted(challenge_.nonce) + ", uri=" + quoted(uri);
  if (challenge_.qopAuth) {
    char nc[9];
    snprintf(nc, sizeof nc, "%08x", static_cast<unsigned>(++count_));
    out += ", response=\"" + md5Hex(ha1 + ":" + challenge_.nonce + ":" + nc + ":" + cnonce + ":auth:" + ha2) + "\"";
    out += std::string(", qop=auth, nc=") + nc + ", cnonce=" + quoted(cnonce);
  } else {
    out += ", response=\"" + md5Hex(ha1 + ":" + challenge_.nonce + ":" + ha2) + "\"";
  }
  if (challenge_.hasOpaque) out += ", opaque=" + quoted(challenge_.opaque);
  if (challenge_.algorithm) out += ", algorithm=MD5";
  return out + "\r\n";
}

}  // namespace camera
