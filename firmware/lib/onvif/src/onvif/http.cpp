#include "onvif/http.h"

#include <cstring>

#include "onvif/xml.h"

namespace onvif {

namespace {

std::string hostHeader(const camera::Target& target) {
  return target.port == 80 ? target.host : target.host + ":" + std::to_string(target.port);
}

bool sameNoCase(std::string_view text, std::string_view lower) {
  if (text.size() != lower.size()) return false;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (c != lower[i]) return false;
  }
  return true;
}

}  // namespace

std::string postText(const camera::Target& target, const std::string& soap, const std::string& authorization) {
  return "POST " + target.path + " HTTP/1.1\r\nHost: " + hostHeader(target) +
         "\r\nUser-Agent: CatWandConnect\r\nContent-Type: application/soap+xml; charset=utf-8\r\nContent-Length: " + std::to_string(soap.size()) +
         "\r\n" + (authorization.empty() ? "" : "Authorization: " + authorization + "\r\n") + "Connection: close\r\n\r\n" + soap;
}

std::string getText(const camera::Target& target) {
  return "GET " + target.path + " HTTP/1.1\r\nHost: " + hostHeader(target) + "\r\nUser-Agent: CatWandConnect\r\nConnection: close\r\n\r\n";
}

bool ResponseReader::feed(const char* data, size_t size) {
  if (done_ || failed_) return true;
  if (headDone_) return feedBody(data, size);
  const size_t before = head_.size();
  head_.append(data, size);
  while (!headDone_) {
    size_t end = head_.find("\r\n\r\n", before > 3 && head_.size() > before ? before - 3 : 0);
    if (end == std::string::npos) {
      if (head_.size() > kMaxHead) failed_ = true;
      return failed_;
    }
    std::string rest = head_.substr(end + 4);
    head_.resize(end + 4);
    if (!readHead()) {
      failed_ = true;
      return true;
    }
    if (response_.status >= 100 && response_.status < 200) {  // 100 Continue: the answer follows
      response_ = HttpResponse{};
      head_ = rest;
      if (head_.empty()) return false;
      std::string again;
      again.swap(head_);
      return feed(again.data(), again.size());
    }
    headDone_ = true;
    if (headOnly_ || left_ == 0) {
      done_ = true;
      return true;
    }
    return feedBody(rest.data(), rest.size());
  }
  return false;
}

bool ResponseReader::readHead() {
  camera::ResponseHead head;
  if (!camera::parseResponseHead(head_, head)) return false;
  response_.status = head.status;
  response_.contentType = head.contentType;
  chunked_ = head.chunked;
  left_ = head.chunked ? -1 : head.contentLength;
  std::string_view lines = head_;
  while (!lines.empty()) {
    size_t end = lines.find("\r\n");
    std::string_view line = lines.substr(0, end);
    size_t colon = line.find(':');
    if (colon != std::string_view::npos) {
      std::string_view name = line.substr(0, colon);
      std::string value(trimmed(line.substr(colon + 1)));
      if (sameNoCase(name, "date")) response_.date = value;
      else if (sameNoCase(name, "www-authenticate") && (response_.challenge.empty() || sameNoCase(value.substr(0, 6), "digest"))) {
        response_.challenge = value;
      }
    }
    if (end == std::string_view::npos) break;
    lines.remove_prefix(end + 2);
  }
  return true;
}

bool ResponseReader::feedBody(const char* data, size_t size) {
  if (chunked_) {
    char decoded[256];
    while (size > 0 && !dechunker_.done() && !dechunker_.failed()) {
      size_t piece = size < sizeof decoded ? size : sizeof decoded;
      size_t n = dechunker_.feed(data, piece, decoded);
      if (n > capacity_ - size_) n = capacity_ - size_;
      std::memcpy(buffer_ + size_, decoded, n);
      size_ += n;
      data += piece;
      size -= piece;
    }
    if (dechunker_.failed() && size_ == 0) failed_ = true;
    done_ = dechunker_.done() || dechunker_.failed() || size_ == capacity_;
  } else {
    if (left_ >= 0 && size > static_cast<size_t>(left_)) size = static_cast<size_t>(left_);
    if (left_ > 0) left_ -= static_cast<long>(size);
    if (size > capacity_ - size_) size = capacity_ - size_;
    if (size > 0) std::memcpy(buffer_ + size_, data, size);
    size_ += size;
    done_ = left_ == 0 || size_ == capacity_;
    if (left_ < 0 && !done_) {  // no length: the end of the envelope is the end
      std::string_view text = trimmed(std::string_view(buffer_, size_));
      constexpr std::string_view kEnd = "Envelope>";
      done_ = text.size() > kEnd.size() && text.substr(text.size() - kEnd.size()) == kEnd && text.find("</") != std::string_view::npos;
    }
  }
  return done_;
}

bool ResponseReader::finish() {
  if (failed_ || !headDone_) return false;
  response_.body = std::string_view(buffer_, size_);
  return true;
}

}  // namespace onvif
