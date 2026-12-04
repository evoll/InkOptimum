#pragma once
// Title/author extraction from the head of a book file (pure logic, covered by native tests).
//  - EPUB: the <metadata> block of the package (.opf): dc:title, dc:creator
//  - FB2 : <title-info>: book-title, author (first-name / middle-name / last-name, nickname)
// The caller hands over the first bytes of the document; no file or heap-heavy XML parser is involved.
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace library::meta {

inline void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// Removes nested tags, decodes the XML entities and collapses whitespace.
inline std::string cleanText(std::string_view raw) {
  std::string out;
  out.reserve(raw.size());
  bool inTag = false;
  bool space = false;
  for (size_t i = 0; i < raw.size(); ++i) {
    const char c = raw[i];
    if (inTag) {
      if (c == '>') inTag = false;
      continue;
    }
    if (c == '<') {
      if (raw.substr(i, 9) == "<![CDATA[") {
        const size_t end = raw.find("]]>", i);
        const size_t stop = end == std::string_view::npos ? raw.size() : end;
        out.append(raw.substr(i + 9, stop - (i + 9)));
        i = end == std::string_view::npos ? raw.size() : end + 2;
        continue;
      }
      inTag = true;
      continue;
    }
    if (c == '&') {
      const size_t semi = raw.find(';', i);
      if (semi != std::string_view::npos && semi - i <= 10) {
        const std::string_view ent = raw.substr(i + 1, semi - i - 1);
        bool ok = true;
        if (space) {
          out += ' ';
          space = false;
        }
        if (ent == "amp") out += '&';
        else if (ent == "lt") out += '<';
        else if (ent == "gt") out += '>';
        else if (ent == "quot") out += '"';
        else if (ent == "apos") out += '\'';
        else if (!ent.empty() && ent[0] == '#') {
          const bool hex = ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X');
          const std::string digits(ent.substr(hex ? 2 : 1));
          char* endp = nullptr;
          const unsigned long cp = std::strtoul(digits.c_str(), &endp, hex ? 16 : 10);
          if (!digits.empty() && endp && *endp == '\0' && cp > 0 && cp < 0x110000) appendUtf8(out, static_cast<uint32_t>(cp));
          else ok = false;
        } else {
          ok = false;
        }
        if (ok) {
          i = semi;
          continue;
        }
      }
    }
    if (std::isspace(static_cast<unsigned char>(c))) {
      space = !out.empty();
      continue;
    }
    if (space) out += ' ';
    space = false;
    out += c;
  }
  return out;
}

// Finds the next <name ...>inner</name> at or after `from` (name matched exactly, so "title" never matches
// "titles"). Returns false when absent; `next` is where to continue searching.
inline bool nextElement(std::string_view text, std::string_view name, size_t from, std::string_view& inner,
                        size_t& next) {
  size_t pos = from;
  while ((pos = text.find('<', pos)) != std::string_view::npos) {
    const size_t nameStart = pos + 1;
    if (text.substr(nameStart, name.size()) == name) {
      const size_t after = nameStart + name.size();
      const char c = after < text.size() ? text[after] : '\0';
      if (c == '>' || c == '/' || std::isspace(static_cast<unsigned char>(c))) {
        const size_t gt = text.find('>', after);
        if (gt == std::string_view::npos) return false;
        if (text[gt - 1] == '/') {  // <name/>: empty
          inner = std::string_view();
          next = gt + 1;
          return true;
        }
        const std::string close = "</" + std::string(name);
        const size_t end = text.find(close, gt + 1);
        if (end == std::string_view::npos) return false;
        inner = text.substr(gt + 1, end - gt - 1);
        next = end + close.size();
        return true;
      }
    }
    pos = nameStart;
  }
  return false;
}

inline std::string joinNames(const std::string& a, const std::string& b) { return a.empty() ? b : a + ", " + b; }

inline bool containsName(const std::string& list, const std::string& name) {
  return (", " + list + ", ").find(", " + name + ", ") != std::string::npos;
}

// EPUB package document. Reads dc:title and up to three dc:creator names (prefixed or not).
inline void parseOpfMetadata(std::string_view opf, std::string& title, std::string& author) {
  title.clear();
  author.clear();
  const size_t metaEnd = opf.find("</metadata");
  if (metaEnd != std::string_view::npos) opf = opf.substr(0, metaEnd);
  std::string_view inner;
  size_t next = 0;
  for (const char* tag : {"dc:title", "title"}) {
    if (nextElement(opf, tag, 0, inner, next)) {
      title = cleanText(inner);
      if (!title.empty()) break;
    }
  }
  int found = 0;
  for (const char* tag : {"dc:creator", "creator"}) {
    size_t from = 0;
    while (found < 3 && nextElement(opf, tag, from, inner, next)) {
      from = next;
      const std::string name = cleanText(inner);
      if (!name.empty() && !containsName(author, name)) {
        author = joinNames(author, name);
        found++;
      }
    }
    if (found) break;
  }
}

// Value of encoding="..." in the XML declaration ("" when absent).
inline std::string xmlEncoding(std::string_view head) {
  if (head.substr(0, 5) != "<?xml") return "";
  const size_t end = head.find("?>");
  const std::string_view decl = head.substr(0, end == std::string_view::npos ? head.size() : end);
  size_t p = decl.find("encoding");
  if (p == std::string_view::npos) return "";
  p = decl.find_first_of("\"'", p);
  if (p == std::string_view::npos) return "";
  const char q = decl[p];
  const size_t e = decl.find(q, p + 1);
  if (e == std::string_view::npos) return "";
  return std::string(decl.substr(p + 1, e - p - 1));
}

// FictionBook 2. Text is returned as found (in the document's own encoding, see xmlEncoding); entities are decoded.
inline void parseFb2Metadata(std::string_view fb2, std::string& title, std::string& author) {
  title.clear();
  author.clear();
  std::string_view info;
  size_t next = 0;
  if (!nextElement(fb2, "title-info", 0, info, next)) return;
  std::string_view inner;
  if (nextElement(info, "book-title", 0, inner, next)) title = cleanText(inner);
  int found = 0;
  size_t from = 0;
  std::string_view block;
  while (found < 3 && nextElement(info, "author", from, block, next)) {
    from = next;
    std::string name;
    size_t n2 = 0;
    for (const char* part : {"first-name", "middle-name", "last-name"}) {
      std::string_view v;
      if (nextElement(block, part, 0, v, n2)) {
        const std::string p = cleanText(v);
        if (!p.empty()) name += (name.empty() ? "" : " ") + p;
      }
    }
    if (name.empty()) {
      std::string_view v;
      if (nextElement(block, "nickname", 0, v, n2)) name = cleanText(v);
    }
    if (!name.empty() && !containsName(author, name)) {
      author = joinNames(author, name);
      found++;
    }
  }
}

}  // namespace library::meta
