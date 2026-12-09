#include "Vocab.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace vocab {

std::string truncateUtf8(const std::string& s, const size_t maxBytes) {
  if (s.size() <= maxBytes) return s;
  size_t n = maxBytes;
  while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
  return s.substr(0, n);
}

static bool isContinuation(const std::string& s, const size_t i) {
  return i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80;
}

std::string contextWindow(const std::string& text, const size_t wordStart, const size_t wordLen, const size_t maxBytes) {
  if (wordStart > text.size()) return {};
  std::string flat = text;
  for (auto& c : flat) {
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
  }
  if (flat.size() <= maxBytes) return flat;
  const size_t ellipsis = 3;  // "..." per cut end
  const size_t budget = maxBytes > 2 * ellipsis ? maxBytes - 2 * ellipsis : maxBytes;
  const size_t wlen = std::min(wordLen, budget);
  const size_t spare = budget - wlen;
  size_t begin = wordStart > spare / 2 ? wordStart - spare / 2 : 0;
  size_t end = std::min(flat.size(), begin + budget);
  if (end - begin < budget && end == flat.size()) begin = flat.size() > budget ? flat.size() - budget : 0;
  while (begin < wordStart && isContinuation(flat, begin)) ++begin;
  while (end > wordStart + wlen && isContinuation(flat, end)) --end;
  if (begin > 0) {
    const size_t sp = flat.find(' ', begin);
    if (sp != std::string::npos && sp < wordStart && sp - begin < 12) begin = sp + 1;
  }
  if (end < flat.size()) {
    const size_t sp = flat.rfind(' ', end);
    if (sp != std::string::npos && sp > wordStart + wlen && end - sp < 12) end = sp;
  }
  std::string out = flat.substr(begin, end - begin);
  if (begin > 0) out = "..." + out;
  if (end < flat.size()) out += "...";
  return out;
}

static void appendEscaped(std::string& out, const std::string& s) {
  for (const unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
}

std::string makeLine(const Entry& e) {
  std::string out = "{\"id\":" + std::to_string(e.id) + ",\"word\":\"";
  appendEscaped(out, truncateUtf8(e.word, kMaxWordBytes));
  out += "\",\"context\":\"";
  appendEscaped(out, truncateUtf8(e.context, kMaxContextBytes));
  out += "\",\"bookPath\":\"";
  appendEscaped(out, truncateUtf8(e.bookPath, kMaxPathBytes));
  out += "\",\"time\":" + std::to_string(e.time) + "}";
  return out;
}

// Reads a JSON string starting at the opening quote; returns the index after the closing quote, npos on error.
static size_t readString(const std::string& s, size_t i, std::string& out) {
  if (i >= s.size() || s[i] != '"') return std::string::npos;
  out.clear();
  for (++i; i < s.size(); ++i) {
    const char c = s[i];
    if (c == '"') return i + 1;
    if (c != '\\') {
      out.push_back(c);
      continue;
    }
    if (++i >= s.size()) return std::string::npos;
    switch (s[i]) {
      case '"': out.push_back('"'); break;
      case '\\': out.push_back('\\'); break;
      case '/': out.push_back('/'); break;
      case 'n': out.push_back('\n'); break;
      case 'r': out.push_back('\r'); break;
      case 't': out.push_back('\t'); break;
      case 'u': {
        if (i + 4 >= s.size()) return std::string::npos;
        const unsigned v = static_cast<unsigned>(strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16));
        i += 4;
        if (v < 0x80) {
          out.push_back(static_cast<char>(v));
        } else if (v < 0x800) {
          out.push_back(static_cast<char>(0xC0 | (v >> 6)));
          out.push_back(static_cast<char>(0x80 | (v & 0x3F)));
        } else {
          out.push_back(static_cast<char>(0xE0 | (v >> 12)));
          out.push_back(static_cast<char>(0x80 | ((v >> 6) & 0x3F)));
          out.push_back(static_cast<char>(0x80 | (v & 0x3F)));
        }
        break;
      }
      default: return std::string::npos;
    }
  }
  return std::string::npos;
}

bool parseLine(const std::string& line, Entry& out) {
  // The file is written by makeLine(), so the keys come in a fixed order.
  if (line.compare(0, 6, "{\"id\":") != 0) return false;
  size_t i = 6;
  char* end = nullptr;
  const unsigned long id = strtoul(line.c_str() + i, &end, 10);
  if (end == line.c_str() + i) return false;
  i = static_cast<size_t>(end - line.c_str());
  Entry e;
  e.id = static_cast<uint32_t>(id);
  const struct {
    const char* key;
    std::string* dst;
  } fields[] = {{",\"word\":", &e.word}, {",\"context\":", &e.context}, {",\"bookPath\":", &e.bookPath}};
  for (const auto& f : fields) {
    const size_t klen = std::string(f.key).size();
    if (line.compare(i, klen, f.key) != 0) return false;
    i = readString(line, i + klen, *f.dst);
    if (i == std::string::npos) return false;
  }
  if (line.compare(i, 8, ",\"time\":") != 0) return false;
  i += 8;
  const unsigned long t = strtoul(line.c_str() + i, &end, 10);
  if (end == line.c_str() + i || *end != '}') return false;
  e.time = static_cast<uint32_t>(t);
  out = std::move(e);
  return true;
}

bool LineReader::next(std::string& line) {
  line.clear();
  bool tooLong = false;
  for (;;) {
    if (pos_ >= len_) {
      if (eof_) break;
      const int n = read_(buf_, sizeof(buf_));
      if (n <= 0) {
        eof_ = true;
        break;
      }
      len_ = static_cast<size_t>(n);
      pos_ = 0;
    }
    const uint8_t c = buf_[pos_++];
    if (c == '\n') {
      if (tooLong) {
        line.clear();
        tooLong = false;
        continue;  // skip an oversized line and read the next one
      }
      return true;
    }
    if (line.size() < maxLine_) {
      line.push_back(static_cast<char>(c));
    } else {
      tooLong = true;
    }
  }
  // Last line without a trailing newline (maybe a half-written append): the caller's parse decides.
  return !line.empty() && !tooLong;
}

bool PageCollector::add(const Entry& e) {
  if (e.id <= since_) return true;
  if (seen_++ < offset_) return true;
  if (page_.items.size() < limit_) {
    page_.items.push_back(e);
    return true;
  }
  page_.more = true;
  return false;
}

Page PageCollector::finish() const {
  Page p = page_;
  p.nextOffset = offset_ + p.items.size();
  return p;
}

}  // namespace vocab
