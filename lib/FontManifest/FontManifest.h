#pragma once

// Reads a fonts.json catalogue one family at a time, so RAM does not grow with the size of the file
// (the CrossPoint catalogue is ~70 KB, far too much for a whole-document parse on the ESP32-C3).
// Streaming approach after CrossPoint's FontManifestReader (MIT).
//
// Source: `int read()` (-1 at the end), `bool seek(size_t)`, `size_t position()`.

#include <ArduinoJson.h>

#include <cstddef>
#include <cstring>
#include <string>

namespace fontmanifest {

// Scripts the reader cannot shape; a family listed for one of them is not offered.
inline bool isUnsupportedScript(const char* tag) {
  static constexpr const char* kUnsupported[] = {"devanagari", "bengali", "gurmukhi",  "gujarati", "oriya",
                                                 "tamil",      "telugu",  "kannada",   "malayalam", "sinhala"};
  if (!tag) return false;
  for (const char* u : kUnsupported) {
    if (std::strcmp(tag, u) == 0) return true;
  }
  return false;
}

// URL of one font file: the name percent-encoded after baseUrl. GitHub release assets expose spaces as dots.
inline std::string assetUrl(const std::string& baseUrl, std::string name) {
  if (baseUrl.rfind("https://github.com/", 0) == 0 && baseUrl.find("/releases/download/") != std::string::npos) {
    for (char& c : name) {
      if (c == ' ') c = '.';
    }
  }
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string url = baseUrl;
  for (const unsigned char c : name) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.' || c == '~') {
      url.push_back(static_cast<char>(c));
    } else {
      url.push_back('%');
      url.push_back(kHex[c >> 4]);
      url.push_back(kHex[c & 0x0F]);
    }
  }
  return url;
}

template <typename Source>
class Reader {
 public:
  explicit Reader(Source& source) : source_(source) {}

  // ArduinoJson reader interface.
  int read() { return source_.read(); }
  size_t readBytes(char* buffer, size_t length) {
    size_t n = 0;
    for (; n < length; ++n) {
      const int c = source_.read();
      if (c < 0) break;
      buffer[n] = static_cast<char>(c);
    }
    return n;
  }

  // Only "version" and "baseUrl"; everything else is skipped without being stored.
  DeserializationError readHeader(JsonDocument& header) {
    if (!source_.seek(0)) return DeserializationError::InvalidInput;
    JsonDocument filter;
    filter["version"] = true;
    filter["baseUrl"] = true;
    return deserializeJson(header, *this, DeserializationOption::Filter(filter));
  }

  // Positions the source after the '[' of the top-level "families" array.
  bool openFamilies() {
    if (!source_.seek(0)) return false;
    int depth = 0;
    char word[9] = {};
    size_t length = 0;
    for (int c = source_.read(); c >= 0; c = source_.read()) {
      if (c == '{' || c == '[') {
        ++depth;
      } else if (c == '}' || c == ']') {
        --depth;
      } else if (c == '"') {
        length = 0;
        for (c = source_.read(); c >= 0 && c != '"'; c = source_.read()) {
          if (c == '\\') source_.read();
          if (length < sizeof(word)) word[length] = static_cast<char>(c);
          ++length;
        }
        if (depth != 1 || length != 8 || std::memcmp(word, "families", 8) != 0) continue;
        if (token() != ':') continue;  // a value that happens to be "families"
        if (token() != '[') return false;
        first_ = true;
        return true;
      }
    }
    return false;
  }

  // One family into `family`; `done` is set at the closing ']'.
  DeserializationError nextFamily(JsonDocument& family, bool& done) {
    done = false;
    int c = token();
    if (c == ']') {
      done = true;
      return DeserializationError::Ok;
    }
    if (!first_) {
      if (c != ',') return DeserializationError::InvalidInput;
      c = token();
    }
    first_ = false;
    if (c != '{' || !source_.seek(source_.position() - 1)) return DeserializationError::InvalidInput;
    return deserializeJson(family, *this);
  }

 private:
  int token() {
    int c;
    do {
      c = source_.read();
    } while (c == ' ' || c == '\t' || c == '\r' || c == '\n');
    return c;
  }

  Source& source_;
  bool first_ = true;
};

}  // namespace fontmanifest
