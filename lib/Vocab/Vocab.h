#pragma once
// Personal vocabulary log (docs/API_V1.md 4.3): one JSON object per line, appended when a word is looked up in the
// reader. Pure line/record helpers; the file handling (streaming, atomic rewrite) lives in src/util/VocabLog.
//   {"id":42,"word":"ephemeral","context":"...an ephemeral joy...","bookPath":"/Books/a.epub","time":0}

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vocab {

constexpr size_t kMaxWordBytes = 64;
constexpr size_t kMaxContextBytes = 300;
constexpr size_t kMaxPathBytes = 255;
constexpr size_t kMaxEntries = 2000;  // oldest entries are dropped beyond this (down to kTrimTo)
constexpr size_t kTrimTo = 1900;
constexpr size_t kMaxDeleteIds = 50;
constexpr size_t kMaxLimit = 24;

struct Entry {
  uint32_t id = 0;
  std::string word;
  std::string context;
  std::string bookPath;
  uint32_t time = 0;  // opaque number (seconds since boot), not a date
};

// Cuts at a character boundary so a UTF-8 sequence is never split.
std::string truncateUtf8(const std::string& s, size_t maxBytes);
// A window of `text` around [wordStart, wordStart+wordLen), at most maxBytes, cut on character boundaries and
// preferably on spaces, with "..." marking cut ends. Newlines and tabs become spaces.
std::string contextWindow(const std::string& text, size_t wordStart, size_t wordLen, size_t maxBytes = kMaxContextBytes);

// One line (without the newline) for the file; applies the limits to word/context/path.
std::string makeLine(const Entry& e);
bool parseLine(const std::string& line, Entry& out);

// Reads lines from a caller-supplied byte source (file or memory); lines longer than `maxLine` are skipped.
class LineReader {
 public:
  using ReadFn = std::function<int(uint8_t* dst, size_t len)>;  // returns bytes read, 0 at the end
  explicit LineReader(ReadFn read, size_t maxLine = 1024) : read_(std::move(read)), maxLine_(maxLine) {}
  bool next(std::string& line);  // false at the end of data

 private:
  ReadFn read_;
  size_t maxLine_;
  uint8_t buf_[128];
  size_t len_ = 0, pos_ = 0;
  bool eof_ = false;
};

// Selection for GET /vocab: entries with id > since, ascending, skip `offset`, at most `limit`.
struct Page {
  std::vector<Entry> items;
  bool more = false;
  size_t nextOffset = 0;
};
class PageCollector {
 public:
  PageCollector(uint32_t since, size_t offset, size_t limit) : since_(since), offset_(offset), limit_(limit) {}
  // Feed entries in file order; returns false once the page is full and `more` is known (stop reading).
  bool add(const Entry& e);
  Page finish() const;

 private:
  uint32_t since_;
  size_t offset_, limit_;
  size_t seen_ = 0;
  Page page_;
};

}  // namespace vocab
