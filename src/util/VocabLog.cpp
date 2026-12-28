#include "VocabLog.h"

#include <FileReplace.h>
#include <SafeWrite.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdlib>

#include "InkOptimumSettings.h"

namespace VocabLog {
namespace {

constexpr const char* TMP_PATH = "/.crosspoint/vocab.jsonl.tmp";

bool g_ready = false;
uint32_t g_seq = 0;      // last id handed out
size_t g_count = 0;      // entries in the file
std::string g_lastWord;  // for "same word from the same book twice in a row"
std::string g_lastBook;

std::string lowerAscii(std::string s) {
  for (auto& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

vocab::LineReader readerFor(HalFile& f) {
  return vocab::LineReader([&f](uint8_t* dst, size_t len) -> int { return f.read(dst, len); });
}

void saveSeq() {
  Storage.mkdir("/.crosspoint");
  Storage.writeFile(SEQ_PATH, String(static_cast<unsigned long>(g_seq)));
}

// One pass over the file: entry count and the highest id in it; combined with the counter file so that ids are never
// reused even when the newest entries were deleted.
void ensureReady() {
  if (g_ready) return;
  g_ready = true;
  g_seq = 0;
  g_count = 0;
  safewrite::recover(Storage, PATH);  // a power cut during a rewrite can leave only the backup
  const String seqText = Storage.exists(SEQ_PATH) ? Storage.readFile(SEQ_PATH) : String();
  if (seqText.length()) g_seq = static_cast<uint32_t>(strtoul(seqText.c_str(), nullptr, 10));
  HalFile f;
  if (!Storage.exists(PATH) || !Storage.openFileForRead("VOCAB", PATH, f)) return;
  auto rd = readerFor(f);
  std::string line;
  vocab::Entry e;
  while (rd.next(line)) {
    if (!vocab::parseLine(line, e)) continue;
    g_count++;
    if (e.id > g_seq) g_seq = e.id;
  }
  f.close();
}

// Rewrites the file without the entries for which `drop(index, entry)` is true; false on an I/O error.
template <class Drop>
bool rewrite(Drop drop, size_t& removed) {
  removed = 0;
  HalFile in, out;
  if (!Storage.openFileForRead("VOCAB", PATH, in)) return false;
  Storage.remove(TMP_PATH);
  if (!Storage.openFileForWrite("VOCAB", TMP_PATH, out)) {
    in.close();
    return false;
  }
  auto rd = readerFor(in);
  std::string line;
  vocab::Entry e;
  size_t index = 0, kept = 0;
  bool ok = true;
  while (ok && rd.next(line)) {
    if (!vocab::parseLine(line, e)) continue;  // unreadable lines (older format, half-written append) are dropped
    if (drop(index++, e)) {
      removed++;
      continue;
    }
    line += '\n';
    ok = out.write(reinterpret_cast<const uint8_t*>(line.data()), line.size()) == line.size();
    kept++;
  }
  in.close();
  const bool closed = out.close();
  if (!ok || !closed) {
    Storage.remove(TMP_PATH);
    return false;
  }
  if (removed == 0) {  // nothing to drop: keep the file as it is
    Storage.remove(TMP_PATH);
    return true;
  }
  if (!FileReplace::replace(Storage, TMP_PATH, PATH)) {
    Storage.remove(TMP_PATH);
    return false;
  }
  g_count = kept;
  return true;
}

}  // namespace

void append(const std::string& word, const std::string& context, const std::string& bookPath) {
  if (!SETTINGS.vocabularyLog || word.empty()) return;
  ensureReady();
  const std::string key = lowerAscii(word);
  if (key == g_lastWord && bookPath == g_lastBook) return;
  if (g_count >= vocab::kMaxEntries) {
    const size_t drop = g_count - vocab::kTrimTo;
    size_t removed = 0;
    if (!rewrite([drop](size_t i, const vocab::Entry&) { return i < drop; }, removed)) {
      LOG_ERR("VOCAB", "Cannot trim %s", PATH);
      return;
    }
  }
  vocab::Entry e;
  e.id = g_seq + 1;
  e.word = word;
  e.context = context;
  e.bookPath = bookPath;
  e.time = millis() / 1000;
  std::string line = vocab::makeLine(e);
  line += '\n';
  g_seq = e.id;
  saveSeq();  // first: a crash after this only skips an id
  Storage.mkdir("/.crosspoint");
  HalFile f = Storage.open(PATH, O_WRONLY | O_CREAT | O_APPEND);
  if (!f) {
    LOG_ERR("VOCAB", "Cannot open %s", PATH);
    return;
  }
  const bool ok = f.write(reinterpret_cast<const uint8_t*>(line.data()), line.size()) == line.size();
  f.close();
  if (ok) {
    g_count++;
    g_lastWord = key;
    g_lastBook = bookPath;
  }
}

bool readPage(const uint32_t since, const size_t offset, const size_t limit, vocab::Page& out) {
  out = vocab::Page();
  if (!Storage.exists(PATH)) return true;  // nothing yet
  HalFile f;
  if (!Storage.openFileForRead("VOCAB", PATH, f)) return false;
  vocab::PageCollector collector(since, offset, limit);
  auto rd = readerFor(f);
  std::string line;
  vocab::Entry e;
  while (rd.next(line)) {
    if (!vocab::parseLine(line, e)) continue;
    if (!collector.add(e)) break;
  }
  f.close();
  out = collector.finish();
  return true;
}

int deleteIds(const std::vector<uint32_t>& ids) {
  if (ids.empty() || !Storage.exists(PATH)) return 0;
  ensureReady();
  size_t removed = 0;
  if (!rewrite([&ids](size_t, const vocab::Entry& e) { return std::find(ids.begin(), ids.end(), e.id) != ids.end(); },
               removed)) {
    return -1;
  }
  if (removed > 0) {
    g_lastWord.clear();  // the next lookup of the same word is a new entry again
    g_lastBook.clear();
  }
  return static_cast<int>(removed);
}

}  // namespace VocabLog
