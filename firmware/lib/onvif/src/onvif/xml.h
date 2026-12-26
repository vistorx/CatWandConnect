#pragma once

// A small tolerant XML reader for what cameras send (WS-Discovery and SOAP
// answers): one pass over the text, nothing kept but the open elements.
// Namespace prefixes are ignored: every camera picks its own. Bounded in
// depth and in text length; a DOCTYPE, which could define entities, is
// refused. Pure.

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace onvif {

class XmlReader {
 public:
  static constexpr int kMaxDepth = 24;
  static constexpr size_t kMaxText = 2048;  // of one element; the rest is dropped

  enum class Event { Open, Close, End, Error };

  explicit XmlReader(std::string_view text) : xml_(text) {}  // `text` must outlive the reader

  Event next();

  // The element just opened or closed, without its prefix.
  std::string_view name() const { return name_; }
  // 1 for the document's element.
  int depth() const { return depth_; }
  // The open element `up` levels above the current one (1 = its parent).
  std::string_view parent(int up = 1) const { return depth_ > up ? open_[depth_ - up - 1] : std::string_view(); }
  // Whether the current element is somewhere inside a `name` element.
  bool inside(std::string_view name) const;
  // On Close: the element's own text, decoded and trimmed (meant for the
  // elements that hold nothing else).
  std::string text() const;
  // On Open: an attribute's decoded value, "" without it.
  std::string attribute(std::string_view name) const;

 private:
  Event fail() { failed_ = true; return Event::Error; }

  std::string_view xml_;
  size_t at_ = 0;
  std::array<std::string_view, kMaxDepth> open_;
  int depth_ = 0;
  bool popped_ = false;  // the last event closed name_: depth_ goes down on the next one
  bool selfClosing_ = false;
  bool seenRoot_ = false;
  bool failed_ = false;
  std::string_view name_;
  std::string_view attributes_;
  std::string text_;
};

// &amp; and the like, and &#…; as UTF-8. Anything else stays as it is.
std::string xmlDecoded(std::string_view text);
std::string xmlEscaped(std::string_view text);

std::string_view trimmed(std::string_view text);

}  // namespace onvif
