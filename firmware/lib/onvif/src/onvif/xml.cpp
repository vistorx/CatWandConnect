#include "onvif/xml.h"

#include <cstdint>

namespace onvif {

namespace {

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

std::string_view localName(std::string_view name) {
  size_t colon = name.rfind(':');
  return colon == std::string_view::npos ? name : name.substr(colon + 1);
}

void addUtf8(std::string& out, uint32_t code) {
  if (code < 0x80) {
    out += static_cast<char>(code);
  } else if (code < 0x800) {
    out += static_cast<char>(0xC0 | (code >> 6));
    out += static_cast<char>(0x80 | (code & 63));
  } else if (code < 0x10000) {
    out += static_cast<char>(0xE0 | (code >> 12));
    out += static_cast<char>(0x80 | ((code >> 6) & 63));
    out += static_cast<char>(0x80 | (code & 63));
  } else {
    out += static_cast<char>(0xF0 | (code >> 18));
    out += static_cast<char>(0x80 | ((code >> 12) & 63));
    out += static_cast<char>(0x80 | ((code >> 6) & 63));
    out += static_cast<char>(0x80 | (code & 63));
  }
}

// "#233" or "#xE9"; 0 when it isn't a character.
uint32_t characterCode(std::string_view entity) {
  const bool hex = entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X');
  uint32_t code = 0;
  size_t i = hex ? 2 : 1;
  if (i >= entity.size()) return 0;
  for (; i < entity.size(); ++i) {
    char c = entity[i];
    uint32_t digit;
    if (c >= '0' && c <= '9') digit = c - '0';
    else if (hex && c >= 'a' && c <= 'f') digit = c - 'a' + 10;
    else if (hex && c >= 'A' && c <= 'F') digit = c - 'A' + 10;
    else return 0;
    code = code * (hex ? 16 : 10) + digit;
    if (code > 0x10FFFF) return 0;
  }
  return code >= 0xD800 && code < 0xE000 ? 0 : code;
}

}  // namespace

std::string_view trimmed(std::string_view text) {
  while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
  while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
  return text;
}

std::string xmlDecoded(std::string_view text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '&') {
      size_t end = text.substr(i, 12).find(';');
      if (end != std::string_view::npos) {
        std::string_view entity = text.substr(i + 1, end - 1);
        uint32_t code = 0;
        if (entity == "amp") code = '&';
        else if (entity == "lt") code = '<';
        else if (entity == "gt") code = '>';
        else if (entity == "quot") code = '"';
        else if (entity == "apos") code = '\'';
        else if (!entity.empty() && entity[0] == '#') code = characterCode(entity);
        if (code != 0) {
          addUtf8(out, code);
          i += end;
          continue;
        }
      }
    }
    out += text[i];
  }
  return out;
}

std::string xmlEscaped(std::string_view text) {
  std::string out;
  for (char c : text) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
  return out;
}

bool XmlReader::inside(std::string_view name) const {
  for (int i = 0; i < depth_ - 1; ++i) {
    if (open_[i] == name) return true;
  }
  return false;
}

std::string XmlReader::text() const { return std::string(trimmed(text_)); }

std::string XmlReader::attribute(std::string_view name) const {
  std::string_view rest = attributes_;
  for (;;) {
    size_t equals = rest.find('=');
    if (equals == std::string_view::npos) return "";
    std::string_view key = localName(trimmed(rest.substr(0, equals)));
    rest = trimmed(rest.substr(equals + 1));
    if (rest.empty() || (rest[0] != '"' && rest[0] != '\'')) return "";
    size_t end = rest.find(rest[0], 1);
    if (end == std::string_view::npos) return "";
    if (key == name) return xmlDecoded(rest.substr(1, end - 1).substr(0, kMaxText));
    rest.remove_prefix(end + 1);
  }
}

XmlReader::Event XmlReader::next() {
  if (failed_) return Event::Error;
  if (popped_) {
    popped_ = false;
    --depth_;
    text_.clear();
  }
  if (selfClosing_) {
    selfClosing_ = false;
    popped_ = true;
    return Event::Close;
  }
  for (;;) {
    size_t tag = xml_.find('<', at_);
    std::string_view between = xml_.substr(at_, tag == std::string_view::npos ? std::string_view::npos : tag - at_);
    if (tag == std::string_view::npos) {
      if (depth_ > 0 || !seenRoot_) return fail();
      return Event::End;
    }
    if (depth_ > 0 && text_.size() < kMaxText) text_ += xmlDecoded(between.substr(0, kMaxText - text_.size()));
    std::string_view rest = xml_.substr(tag);
    auto skipPast = [&](std::string_view end, size_t from) {
      size_t found = rest.find(end, from);
      if (found == std::string_view::npos) return false;
      at_ = tag + found + end.size();
      return true;
    };
    if (rest.substr(0, 4) == "<!--") {
      if (!skipPast("-->", 4)) return fail();
      continue;
    }
    if (rest.substr(0, 9) == "<![CDATA[") {
      if (depth_ == 0 || !skipPast("]]>", 9)) return fail();
      std::string_view data = xml_.substr(tag + 9, at_ - 3 - (tag + 9));
      if (text_.size() < kMaxText) text_ += data.substr(0, kMaxText - text_.size());
      continue;
    }
    if (rest.substr(0, 2) == "<?") {
      if (!skipPast("?>", 2)) return fail();
      continue;
    }
    if (rest.size() < 2 || rest[1] == '!') return fail();
    // The tag's end: a '>' outside quotes.
    size_t end = 1;
    char quote = 0;
    for (; end < rest.size(); ++end) {
      char c = rest[end];
      if (quote) {
        if (c == quote) quote = 0;
      } else if (c == '"' || c == '\'') {
        quote = c;
      } else if (c == '>') {
        break;
      }
    }
    if (end >= rest.size()) return fail();
    at_ = tag + end + 1;
    std::string_view inside = rest.substr(1, end - 1);
    if (!inside.empty() && inside[0] == '/') {
      name_ = localName(trimmed(inside.substr(1)));
      if (depth_ == 0 || open_[depth_ - 1] != name_) return fail();
      attributes_ = {};
      popped_ = true;
      return Event::Close;
    }
    if (!inside.empty() && inside.back() == '/') {
      selfClosing_ = true;
      inside.remove_suffix(1);
    }
    size_t nameEnd = 0;
    while (nameEnd < inside.size() && !isSpace(inside[nameEnd])) ++nameEnd;
    name_ = localName(inside.substr(0, nameEnd));
    if (name_.empty() || depth_ == kMaxDepth || (depth_ == 0 && seenRoot_)) return fail();
    seenRoot_ = true;
    attributes_ = inside.substr(nameEnd);
    open_[depth_++] = name_;
    text_.clear();
    return Event::Open;
  }
}

}  // namespace onvif
