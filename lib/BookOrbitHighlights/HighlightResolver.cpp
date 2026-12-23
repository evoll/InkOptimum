// Ported from agosez/CrossInk-Bookorbit (MIT); see HighlightResolver.h for the notice and the changes.
#include "HighlightResolver.h"

#include <Utf8.h>
#include <expat.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>
#include <vector>

namespace bookorbithighlights {
namespace {
inline std::string stripPrefix(const XML_Char* name) {
  if (!name) {
    return "";
  }

  const char* local = std::strrchr(name, ':');
  return local ? std::string(local + 1) : std::string(name);
}

struct NameCounter {
  std::string name;
  int count;
};

struct ParentState {
  std::vector<NameCounter> children;

  int nextIndex(const std::string& name) {
    for (auto& child : children) {
      if (child.name == name) {
        child.count++;
        return child.count;
      }
    }

    children.push_back({name, 1});
    return 1;
  }
};

struct PathSegment {
  std::string name;
  int index;
};

// Always emits the text-node offset, including offset 0: a
// highlight starting on a paragraph's first character still needs a range the server can
// resolve, and the paragraph-level form it would otherwise degrade to spans nothing.
inline std::string buildTextXPointer(const int spineIndex, const std::vector<PathSegment>& path,
                                     const int textNodeIndex, const size_t charOffset) {
  std::string xpath = "/body/DocFragment[" + std::to_string(spineIndex + 1) + "]/body";
  for (const auto& segment : path) {
    xpath += "/" + segment.name + "[" + std::to_string(segment.index) + "]";
  }
  xpath += "/text()[" + std::to_string(textNodeIndex > 0 ? textNodeIndex : 1) + "]." + std::to_string(charOffset);
  return xpath;
}

inline bool equalsTag(const std::string_view name, const std::string_view tag) {
  if (name.size() != tag.size()) return false;
  for (size_t i = 0; i < name.size(); i++) {
    const char c = name[i] >= 'A' && name[i] <= 'Z' ? static_cast<char>(name[i] + ('a' - 'A')) : name[i];
    if (c != tag[i]) return false;
  }
  return true;
}

inline bool isNonVisibleTextTag(const std::string_view name) {
  return equalsTag(name, "head") || equalsTag(name, "style") || equalsTag(name, "script") || equalsTag(name, "title") ||
         equalsTag(name, "rp") || equalsTag(name, "rt");
}

bool isXmlSpace(const unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// Byte length of a Unicode space at `p`, or 0. Mirrors the JavaScript \s class the server
// collapses with: French EPUBs put non-breaking (often narrow) spaces before punctuation, and
// a collapse that does not treat those as whitespace diverges from the server's on exactly
// those passages.
size_t utf8SpaceLen(const unsigned char* p, const unsigned char* end) {
  if (p >= end) return 0;
  if (p[0] == 0xC2 && p + 1 < end && p[1] == 0xA0) return 2;                  // U+00A0
  if (p[0] == 0xE1 && p + 2 < end && p[1] == 0x9A && p[2] == 0x80) return 3;  // U+1680
  if (p[0] == 0xE2 && p + 2 < end && p[1] == 0x80) {
    const unsigned char c2 = p[2];
    if ((c2 >= 0x80 && c2 <= 0x8A) || c2 == 0xA8 || c2 == 0xA9 || c2 == 0xAF)
      return 3;  // U+2000-200A, 2028, 2029, 202F
  }
  if (p[0] == 0xE2 && p + 2 < end && p[1] == 0x81 && p[2] == 0x9F) return 3;  // U+205F
  if (p[0] == 0xE3 && p + 2 < end && p[1] == 0x80 && p[2] == 0x80) return 3;  // U+3000
  if (p[0] == 0xEF && p + 2 < end && p[1] == 0xBB && p[2] == 0xBF) return 3;  // U+FEFF
  return 0;
}

// The elements the server's chapter text index (BookOrbit's ChapterTextIndex) treats as block
// boundaries. Text anywhere in <body> is highlightable -- a chapter can be all <blockquote> or
// <div> with no <p> at all -- so the boundaries must be the server's, not just <p>.
bool isBlockTag(const std::string_view name) {
  static constexpr std::string_view BLOCK_TAGS[] = {
      "address",  "article",    "aside",  "blockquote", "body", "caption", "dd", "div", "dl",  "dt",
      "fieldset", "figcaption", "figure", "footer",     "form", "h1",      "h2", "h3",  "h4",  "h5",
      "h6",       "header",     "hr",     "li",         "main", "nav",     "ol", "p",   "pre", "section",
      "table",    "tbody",      "td",     "tfoot",      "th",   "thead",   "tr", "ul"};
  for (const auto tag : BLOCK_TAGS) {
    if (equalsTag(name, tag)) return true;
  }
  return false;
}

/**
 * Streams a chapter through the crengine-style whitespace collapse and hands every visible
 * codepoint of its body text to a consumer, with the position data an xpointer needs.
 *
 * Both resolution passes (locate, then extract) must see byte-identical streams, so the
 * collapse lives here once: whitespace runs become one space, leading whitespace after a
 * block boundary drops, inline elements do not interrupt the flow, and block boundaries
 * arrive as a separator that belongs to no node -- the exact model the server resolves
 * xpointer offsets against. Soft hyphens pass through as ordinary codepoints (the server
 * keeps them too); consumers that must ignore them do so themselves.
 *
 * Memory is deliberately flat: nothing of the chapter is retained beyond the current path,
 * which is what lets this run at highlight-creation time on a heap the reader has already
 * mostly spoken for. An earlier version captured whole paragraphs and their mapping tables
 * first (~40 KB for a long window) and took the device down with allocation aborts.
 */
class CollapsedParagraphStream final {
 public:
  class Consumer {
   public:
    virtual ~Consumer() = default;
    // One collapsed codepoint of body text. `path`/`textNodeIndex`/`offsetInNode` locate it
    // for buildTextXPointer; `paragraphOrdinal` is the running <p> count, counted the way the
    // layout counts its paragraph hint. Return false to stop the parse.
    virtual bool onCodepoint(const char* bytes, size_t byteLength, const std::vector<PathSegment>& path,
                             int textNodeIndex, uint16_t offsetInNode, int paragraphOrdinal) = 0;
    // A block boundary between two visible codepoints (belongs to no node).
    virtual void onParagraphBreak() = 0;
  };

  explicit CollapsedParagraphStream(Consumer& consumer) : consumer(consumer) {
    parser = XML_ParserCreate(nullptr);
    if (!parser) {
      return;
    }
    XML_SetUserData(parser, this);
    XML_SetElementHandler(parser, &CollapsedParagraphStream::startElement, &CollapsedParagraphStream::endElement);
    XML_SetCharacterDataHandler(parser, &CollapsedParagraphStream::characterData);
  }

  ~CollapsedParagraphStream() {
    if (parser) XML_ParserFree(parser);
  }
  CollapsedParagraphStream(const CollapsedParagraphStream&) = delete;
  CollapsedParagraphStream& operator=(const CollapsedParagraphStream&) = delete;

  bool ok() const { return parser != nullptr && parseOk; }

  bool finish() {
    if (!parser || !parseOk || stopped) {
      return parseOk;
    }
    if (XML_Parse(parser, "", 0, XML_TRUE) == XML_STATUS_ERROR) {
      parseOk = false;
    }
    return parseOk;
  }

  // False once nothing more is wanted: the parse failed or the consumer has what it needs.
  bool write(const uint8_t* buffer, size_t size) {
    if (!parser || !parseOk || stopped) {
      return false;
    }
    if (XML_Parse(parser, reinterpret_cast<const char*>(buffer), static_cast<int>(size), XML_FALSE) != XML_STATUS_OK) {
      const enum XML_Error error = XML_GetErrorCode(parser);
      if (error != XML_ERROR_ABORTED) {
        parseOk = false;
      }
    }
    return parseOk && !stopped;
  }

 private:
  static void XMLCALL startElement(void* userData, const XML_Char* name, const XML_Char**) {
    static_cast<CollapsedParagraphStream*>(userData)->onStartElement(name);
  }
  static void XMLCALL endElement(void* userData, const XML_Char* name) {
    static_cast<CollapsedParagraphStream*>(userData)->onEndElement(name);
  }
  static void XMLCALL characterData(void* userData, const XML_Char* data, const int len) {
    static_cast<CollapsedParagraphStream*>(userData)->onCharacterData(data, len);
  }

  void onStartElement(const XML_Char* rawName) {
    const std::string name = stripPrefix(rawName);
    if (!insideBody) {
      if (name == "body") {
        insideBody = true;
        bodyDepth = depth;
        parentStates.emplace_back();
        textNodeCounts.push_back(0);
      }
      depth++;
      return;
    }

    const int siblingIndex = parentStates.back().nextIndex(name);
    path.push_back({name, siblingIndex});
    parentStates.emplace_back();
    textNodeCounts.push_back(0);
    atNodeBoundary = true;

    if (equalsTag(name, "p")) paragraphOrdinal++;
    if (isBlockTag(name)) onBlockBoundary();
    if (nonVisibleDepth > 0 || isNonVisibleTextTag(name)) nonVisibleDepth++;
    depth++;
  }

  void onEndElement(const XML_Char* rawName) {
    const std::string name = stripPrefix(rawName);
    depth--;
    if (!insideBody) {
      return;
    }
    if (nonVisibleDepth > 0) nonVisibleDepth--;
    if (depth == bodyDepth && name == "body") {
      insideBody = false;
      nonVisibleDepth = 0;
      parentStates.clear();
      textNodeCounts.clear();
      path.clear();
      return;
    }
    if (isBlockTag(name)) onBlockBoundary();
    if (!path.empty()) path.pop_back();
    if (!parentStates.empty()) parentStates.pop_back();
    if (!textNodeCounts.empty()) textNodeCounts.pop_back();
    atNodeBoundary = true;
  }

  void onBlockBoundary() {
    atBlockBoundary = true;
    if (emittedAnything) pendingParagraphBreak = true;
  }

  void onCharacterData(const XML_Char* data, const int len) {
    if (!insideBody || nonVisibleDepth > 0 || len <= 0 || textNodeCounts.empty()) {
      return;
    }
    if (atNodeBoundary) {
      textNodeCounts.back()++;
      emittedInNode = 0;
      atNodeBoundary = false;
    }

    const unsigned char* ptr = reinterpret_cast<const unsigned char*>(data);
    const unsigned char* end = ptr + len;
    while (ptr < end && !stopped) {
      const unsigned char* charStart = ptr;
      utf8NextCodepoint(&ptr);
      const size_t byteLength = static_cast<size_t>(ptr - charStart);

      const bool isSpace = (byteLength == 1 && isXmlSpace(*charStart)) || utf8SpaceLen(charStart, end) == byteLength;
      if (isSpace) {
        if (!atBlockBoundary && !lastWasSpace) {
          emit(" ", 1);
          lastWasSpace = true;
        }
        continue;
      }
      emit(reinterpret_cast<const char*>(charStart), byteLength);
      atBlockBoundary = false;
      lastWasSpace = false;
    }
  }

  void emit(const char* bytes, const size_t byteLength) {
    if (pendingParagraphBreak) {
      consumer.onParagraphBreak();
      pendingParagraphBreak = false;
    }
    emittedAnything = true;
    if (!consumer.onCodepoint(bytes, byteLength, path, textNodeCounts.back(), emittedInNode, paragraphOrdinal)) {
      stopped = true;
      XML_StopParser(parser, XML_FALSE);
      return;
    }
    emittedInNode++;
  }

  Consumer& consumer;
  XML_Parser parser = nullptr;
  bool parseOk = true;
  bool insideBody = false;
  bool stopped = false;
  bool atNodeBoundary = true;
  bool atBlockBoundary = true;
  bool lastWasSpace = false;
  bool pendingParagraphBreak = false;
  bool emittedAnything = false;
  int depth = 0;
  int bodyDepth = -1;
  int nonVisibleDepth = 0;
  int paragraphOrdinal = 0;
  uint16_t emittedInNode = 0;
  std::vector<ParentState> parentStates;
  std::vector<PathSegment> path;
  std::vector<int> textNodeCounts;
};

bool isIgnored(const char* bytes, const size_t byteLength) {
  if (byteLength == 1) return bytes[0] == ' ' || bytes[0] == '-';
  return byteLength == 2 && static_cast<unsigned char>(bytes[0]) == 0xC2 &&
         static_cast<unsigned char>(bytes[1]) == 0xAD;
}

/**
 * Pass 1: find the highlight's text in the chapter's collapsed stream.
 *
 * KMP over the byte stream with spaces and soft hyphens dropped from both sides -- the
 * clipping's text was rebuilt from rendered words, so its spacing cannot be trusted and the
 * rendered words consumed the source's soft hyphens. Costs the pattern, its prefix table and
 * a small ring of recent codepoint ordinals; nothing of the chapter is kept.
 *
 * Several occurrences are recorded (a short highlight can repeat), and the caller picks
 * the one closest to where the highlight is known to be.
 */
class HighlightLocatePass final : public CollapsedParagraphStream::Consumer {
 public:
  struct Match {
    size_t startOrdinal = 0;  // stripped-codepoint ordinal of the first matched codepoint
    size_t endOrdinal = 0;    // ordinal of the last matched codepoint (inclusive)
    int paragraphOrdinal = 0;
  };
  static constexpr size_t MAX_MATCHES = 32;

  explicit HighlightLocatePass(const std::string& strippedNeedle) : needle(strippedNeedle) {
    prefixTable.assign(needle.size(), 0);
    for (size_t i = 1; i < needle.size(); i++) {
      size_t k = prefixTable[i - 1];
      while (k > 0 && needle[i] != needle[k]) k = prefixTable[k - 1];
      if (needle[i] == needle[k]) k++;
      prefixTable[i] = static_cast<uint16_t>(k);
    }
    ordinalRing.assign(needle.size(), 0);
  }

  bool onCodepoint(const char* bytes, const size_t byteLength, const std::vector<PathSegment>&, int, uint16_t,
                   const int paragraphOrdinal) override {
    if (isIgnored(bytes, byteLength)) return true;

    for (size_t i = 0; i < byteLength; i++) {
      ordinalRing[ringAt] = strippedOrdinal;
      ringAt = (ringAt + 1) % ordinalRing.size();
      const char c = bytes[i];
      while (matched > 0 && c != needle[matched]) matched = prefixTable[matched - 1];
      if (c == needle[matched]) matched++;
      if (matched == needle.size()) {
        Match match;
        // The ring slot now at `ringAt` holds the ordinal of the byte needle.size() back:
        // the first byte of this occurrence.
        match.startOrdinal = ordinalRing[ringAt];
        match.endOrdinal = strippedOrdinal;
        match.paragraphOrdinal = paragraphOrdinal;
        if (matches.size() < MAX_MATCHES) matches.push_back(match);
        matched = prefixTable[matched - 1];
      }
    }
    strippedOrdinal++;
    return true;
  }

  void onParagraphBreak() override {}

  const std::vector<Match>& getMatches() const { return matches; }
  size_t totalOrdinals() const { return strippedOrdinal; }

 private:
  const std::string& needle;
  std::vector<uint16_t> prefixTable;
  std::vector<size_t> ordinalRing;  // stripped ordinal of each of the last needle-size bytes
  size_t ringAt = 0;
  size_t matched = 0;
  size_t strippedOrdinal = 0;
  std::vector<Match> matches;
};

/**
 * Pass 2: walk the same stream again and, at the located ordinals, take what pass 1 could
 * not afford to keep: the xpointer coordinates of both edges and the exact source text in
 * between (paragraph breaks as newlines, spaces and soft hyphens preserved -- that text is
 * what the server reads back at these positions). Stops as soon as the end is captured.
 */
class HighlightExtractPass final : public CollapsedParagraphStream::Consumer {
 public:
  HighlightExtractPass(const size_t startOrdinal, const size_t endOrdinal, const int spineIndex,
                       const size_t sourceTextCap)
      : startOrdinal(startOrdinal), endOrdinal(endOrdinal), spineIndex(spineIndex), sourceTextCap(sourceTextCap) {}

  bool onCodepoint(const char* bytes, const size_t byteLength, const std::vector<PathSegment>& path,
                   const int textNodeIndex, const uint16_t offsetInNode, int) override {
    const bool counts = !isIgnored(bytes, byteLength);

    if (inSpan && sourceText.size() + byteLength <= sourceTextCap) {
      if (pendingBreak) {
        sourceText.push_back('\n');
        pendingBreak = false;
      }
      sourceText.append(bytes, byteLength);
    }

    if (!counts) return true;

    if (strippedOrdinal == startOrdinal) {
      pos0 = buildTextXPointer(spineIndex, path, textNodeIndex, offsetInNode);
      inSpan = true;
      pendingBreak = false;
      sourceText.append(bytes, byteLength);
    }
    if (strippedOrdinal == endOrdinal) {
      pos1 = buildTextXPointer(spineIndex, path, textNodeIndex, offsetInNode + 1);
      return false;  // everything needed is in hand
    }
    strippedOrdinal++;
    return true;
  }

  void onParagraphBreak() override {
    if (inSpan) pendingBreak = true;
  }

  bool complete() const { return !pos0.empty() && !pos1.empty(); }

  std::string pos0;
  std::string pos1;
  std::string sourceText;

 private:
  const size_t startOrdinal;
  const size_t endOrdinal;
  const int spineIndex;
  const size_t sourceTextCap;
  size_t strippedOrdinal = 0;
  bool inSpan = false;
  bool pendingBreak = false;
};

bool feed(const ChapterFeeder& feeder, CollapsedParagraphStream& stream) {
  return stream.ok() && feeder([&stream](const uint8_t* data, size_t size) { return stream.write(data, size); });
}
}  // namespace

std::string strippedText(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  const unsigned char* ptr = reinterpret_cast<const unsigned char*>(text.data());
  const unsigned char* end = ptr + text.size();
  while (ptr < end) {
    if (*ptr == 0xC2 && ptr + 1 < end && ptr[1] == 0xAD) {
      ptr += 2;
      continue;
    }
    const size_t spaceLen = utf8SpaceLen(ptr, end);
    if (spaceLen > 0) {
      ptr += spaceLen;
      continue;
    }
    if (isXmlSpace(*ptr) || *ptr == '-') {
      ptr++;
      continue;
    }
    out.push_back(static_cast<char>(*ptr++));
  }
  return out;
}

bool resolveHighlight(const ChapterFeeder& feeder, const int spineIndex, const float fraction, const std::string& text,
                      TextRange& out) {
  out = TextRange{};
  const std::string needle = strippedText(text);
  // The prefix table holds 16-bit values; clippings are far shorter anyway.
  if (!feeder || spineIndex < 0 || needle.empty() || needle.size() > 4096) return false;

  HighlightLocatePass locate(needle);
  {
    CollapsedParagraphStream stream(locate);
    if (!feed(feeder, stream) || !stream.finish()) return false;
  }
  if (locate.getMatches().empty() || locate.totalOrdinals() == 0) return false;

  const float total = static_cast<float>(locate.totalOrdinals());
  const HighlightLocatePass::Match* best = &locate.getMatches().front();
  for (const auto& match : locate.getMatches()) {
    if (std::fabs(static_cast<float>(match.startOrdinal) / total - fraction) <
        std::fabs(static_cast<float>(best->startOrdinal) / total - fraction)) {
      best = &match;
    }
  }

  HighlightExtractPass extract(best->startOrdinal, best->endOrdinal, spineIndex, text.size() + 512);
  {
    CollapsedParagraphStream stream(extract);
    // The parse stops itself once the end is captured, which the feeder may report as a failed read.
    feed(feeder, stream);
    stream.finish();
  }
  if (!extract.complete()) return false;

  out.pos0 = std::move(extract.pos0);
  out.pos1 = std::move(extract.pos1);
  out.text = std::move(extract.sourceText);
  return true;
}

}  // namespace bookorbithighlights
