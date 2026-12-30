#pragma once

// The HTTP side of the Camera search: one request per connection, and the
// camera's answer read into a fixed buffer whatever way it ends (length,
// chunks, or just closing). Pure: the sockets are in src/onvif.

#include <camera/relay.h>

#include <cstddef>
#include <string>
#include <string_view>

namespace onvif {

struct HttpResponse {
  int status = 0;
  std::string contentType;
  std::string challenge;  // WWW-Authenticate, the Digest one when there are several
  std::string date;
  std::string_view body;  // valid until the next exchange
};

// POST of a SOAP envelope; `authorization` is the header's value, "" for none.
std::string postText(const camera::Target& target, const std::string& soap, const std::string& authorization);
std::string getText(const camera::Target& target);

class ResponseReader {
 public:
  // The body goes to `buffer`; past `capacity` it is cut short.
  ResponseReader(char* buffer, size_t capacity, bool headOnly) : buffer_(buffer), capacity_(capacity), headOnly_(headOnly) {}

  // The next bytes from the camera; true once nothing more is needed.
  bool feed(const char* data, size_t size);
  // The camera closed, or went quiet. False when what came is no answer.
  bool finish();
  const HttpResponse& response() const { return response_; }

 private:
  bool readHead();
  bool feedBody(const char* data, size_t size);

  static constexpr size_t kMaxHead = 4096;

  char* buffer_;
  size_t capacity_;
  bool headOnly_;
  std::string head_;
  bool headDone_ = false;
  bool done_ = false;
  bool failed_ = false;
  bool chunked_ = false;
  long left_ = -1;  // Content-Length still to come, -1 unknown
  size_t size_ = 0;
  camera::Dechunker dechunker_;
  HttpResponse response_;
};

}  // namespace onvif
