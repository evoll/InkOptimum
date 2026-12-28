#include "LibraryIndex.h"

#include "util/RecycleBinPaths.h"

#include <HalStorage.h>
#include <Logging.h>

#include <Epub.h>
#include <BookMeta.h>
#include <Codepage.h>

#include <Arduino.h>
#include <cstring>
#include <unordered_map>

#include "InkOptimumSettings.h"
#include "RecentBooksStore.h"

LibraryIndex LibraryIndex::instance;

namespace {
constexpr char INDEX_FILE_NAMES[] = "/.inkopt/library.idx";
constexpr char INDEX_FILE_META[] = "/.inkopt/library_meta.idx";
constexpr unsigned long META_BUDGET_MS = 90000;  // first scan reads books for at most this long
constexpr int MAX_DEPTH = 5;
constexpr size_t MAX_BOOKS = 2000;  // ~100 bytes per entry: bounded heap on the ESP32-C3

bool skipName(const char* name, bool isDir, bool atRoot) {
  if (name[0] == '.') return true;  // hidden, macOS metadata, our own /.inkopt
  if (isDir && (!strcmp(name, "System Volume Information") || !strcmp(name, "LOST.DIR"))) return true;
  if (atRoot && isDir && !strcasecmp(name, RecycleBin::FOLDER + 1)) return true;  // deleted books
  return false;
}

const char* indexFile() { return SETTINGS.libraryUseMetadata ? INDEX_FILE_META : INDEX_FILE_NAMES; }

bool endsWithNoCase(const std::string& s, const char* ext) { return library::hasExtension(s, ext); }

// FB2: <title-info> sits in the first kilobytes; the text is re-encoded to UTF-8 when the declaration says otherwise.
bool readFb2Metadata(const std::string& path, std::string& title, std::string& author) {
  FsFile f;
  if (!Storage.openFileForRead("LIB", path, f)) return false;
  std::string head(16 * 1024, '\0');
  const int n = f.read(reinterpret_cast<uint8_t*>(&head[0]), head.size());
  f.close();
  if (n <= 0) return false;
  head.resize(static_cast<size_t>(n));
  library::meta::parseFb2Metadata(head, title, author);
  const int cp = fictionbook::codepageFromName(library::meta::xmlEncoding(head));
  if (cp != 0) {
    auto recode = [cp](std::string& s) {
      std::string out;
      out.reserve(s.size() * 2);
      for (unsigned char c : s) {
        if (c < 0x80) out += static_cast<char>(c);
        else fictionbook::appendUtf8CodePoint(out, fictionbook::codepageToUnicode(cp, c));
      }
      s = std::move(out);
    };
    recode(title);
    recode(author);
  }
  return !title.empty() || !author.empty();
}

bool readBookMetadata(const std::string& path, std::string& title, std::string& author) {
  if (endsWithNoCase(path, ".epub")) return Epub(path, "/.inkopt").readOpfMetadata(title, author);
  if (endsWithNoCase(path, ".fb2")) return readFb2Metadata(path, title, author);
  return false;
}
}  // namespace

uint32_t LibraryIndex::rootSignature() const {
  uint32_t sig = 2166136261u;
  auto root = Storage.open("/");
  if (!root || !root.isDirectory()) return sig;
  root.rewindDirectory();
  char name[256];
  for (auto f = root.openNextFile(); f; f = root.openNextFile()) {
    f.getName(name, sizeof(name));
    if (!skipName(name, f.isDirectory(), true)) {
      sig = library::mixSignature(sig, name, f.isDirectory() ? 0 : static_cast<uint32_t>(f.size()));
    }
    f.close();
  }
  root.close();
  return sig;
}

void LibraryIndex::applyMetadata(library::Entry& e) {
  if (!SETTINGS.libraryUseMetadata) return;
  const auto it = previous.find(e.path);
  if (it != previous.end() && it->second.size == e.size) {
    e.title = it->second.title;
    e.author = it->second.author;
    return;
  }
  if (millis() - scanStartMs > META_BUDGET_MS) return;  // the rest is read on a later rescan
  std::string title, author;
  if (readBookMetadata(e.path, title, author)) {
    if (!title.empty()) e.title = std::move(title);
    if (!author.empty()) e.author = std::move(author);
  }
}

void LibraryIndex::scanDir(const std::string& dir, int depth) {
  auto d = Storage.open(dir.c_str());
  if (!d || !d.isDirectory()) {
    if (d) d.close();
    return;
  }
  d.rewindDirectory();
  char name[256];
  std::vector<std::string> subdirs;
  for (auto f = d.openNextFile(); f && entries.size() < MAX_BOOKS; f = d.openNextFile()) {
    f.getName(name, sizeof(name));
    const bool isDir = f.isDirectory();
    if (!skipName(name, isDir, dir == "/")) {
      if (isDir) {
        subdirs.emplace_back(name);
      } else if (library::isBookFileName(name)) {
        library::Entry e;
        e.path = (dir == "/" ? "/" : dir + "/") + name;
        e.size = static_cast<uint32_t>(f.size());
        library::parseFileName(name, e.title, e.author);
        applyMetadata(e);
        entries.push_back(std::move(e));
      }
    }
    f.close();
  }
  d.close();
  if (depth >= MAX_DEPTH) return;
  for (const auto& s : subdirs) {
    if (entries.size() >= MAX_BOOKS) break;
    scanDir((dir == "/" ? "/" : dir + "/") + s, depth + 1);
  }
}

void LibraryIndex::overlayRecents() {
  for (const auto& rb : RECENT_BOOKS.getBooks()) {
    for (auto& e : entries) {
      if (e.path == rb.path) {
        if (!rb.title.empty()) e.title = rb.title;
        if (!rb.author.empty()) e.author = rb.author;
        break;
      }
    }
  }
}

// The index is streamed in both directions: a few thousand books must never exist as one big String on the heap.
void LibraryIndex::save(uint32_t signature) const {
  Storage.ensureDirectoryExists("/.inkopt");
  FsFile f;
  if (!Storage.openFileForWrite("LIB", indexFile(), f)) return;
  const std::string header = library::indexHeader(signature);
  f.write(reinterpret_cast<const uint8_t*>(header.data()), header.size());
  for (const auto& e : entries) {
    const std::string line = library::indexLine(e);
    f.write(reinterpret_cast<const uint8_t*>(line.data()), line.size());
  }
  f.close();
}

bool LibraryIndex::loadCache(uint32_t signature, bool ignoreSignature) {
  FsFile f;
  if (!Storage.exists(indexFile()) || !Storage.openFileForRead("LIB", indexFile(), f)) return false;
  std::vector<library::Entry> parsed;
  std::string line;
  bool headerSeen = false;
  bool ok = true;
  uint8_t buf[256];
  int n;
  while (ok && (n = f.read(buf, sizeof(buf))) > 0) {
    for (int i = 0; i < n && ok; ++i) {
      if (buf[i] != '\n') {
        if (line.size() < 1024) line += static_cast<char>(buf[i]);
        continue;
      }
      if (!headerSeen) {
        uint32_t sig = 0;
        ok = library::parseIndexHeader(line, sig) && (ignoreSignature || sig == signature);
        headerSeen = true;
      } else {
        library::Entry e;
        if (library::parseIndexLine(line, e)) parsed.push_back(std::move(e));
      }
      line.clear();
    }
  }
  f.close();
  if (!ok || !headerSeen) return false;
  entries = std::move(parsed);
  return true;
}

namespace {
constexpr char DIRTY_PATH[] = "/.inkopt/library.dirty";
}

void LibraryIndex::markDirty() {
  if (!Storage.exists(DIRTY_PATH)) Storage.writeFile(DIRTY_PATH, String("1"));
}

bool LibraryIndex::ensureLoaded(bool forceRescan) {
  const bool dirty = Storage.exists(DIRTY_PATH);
  forceRescan = forceRescan || dirty;
  const uint32_t sig = rootSignature();
  if (!forceRescan && loaded && loadedMode == SETTINGS.libraryUseMetadata) return !entries.empty();
  entries.clear();
  if (forceRescan || !loadCache(sig)) {
    previous.clear();
    if (SETTINGS.libraryUseMetadata && loadCache(sig, true)) {
      // Books already read keep their metadata while their size is unchanged; only new/changed ones are opened.
      for (auto& e : entries) {
        std::string pt, pa;
        library::parseFileName(e.path.substr(e.path.find_last_of('/') + 1), pt, pa);
        if (e.title != pt || e.author != pa) previous.emplace(e.path, e);
      }
      entries.clear();
    }
    scanStartMs = millis();
    scanDir("/", 0);
    previous.clear();
    library::sortByTitle(entries);
    save(sig);
    if (dirty) Storage.remove(DIRTY_PATH);
    LOG_DBG("LIB", "Scanned %u books", static_cast<unsigned>(entries.size()));
  }
  overlayRecents();
  loaded = true;
  loadedMode = SETTINGS.libraryUseMetadata;
  return !entries.empty();
}

void LibraryIndex::removePath(const std::string& path) {
  for (auto it = entries.begin(); it != entries.end(); ++it) {
    if (it->path == path) {
      entries.erase(it);
      save(rootSignature());
      return;
    }
  }
}
