#include "ShelfFile.h"

#include <FileReplace.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrashShelves.h>
#include <esp_random.h>

#include <string>

namespace ShelfFile {
namespace {
constexpr const char* TMP_PATH = "/.crosspoint/shelves.txt.tmp";

uint32_t hardwareRandom() { return esp_random(); }

void ensureRandomSource() {
  static bool done = false;
  if (done) return;
  done = true;
  shelves::ShelfStore::setRandomSource(hardwareRandom);
}

constexpr const char* BIN_PATH = "/.crosspoint/trash_shelves.txt";
constexpr const char* BIN_TMP_PATH = "/.crosspoint/trash_shelves.txt.tmp";
constexpr const char* BIN_OLD_PATH = "/.crosspoint/trash_shelves.txt.old";

// Feeds a file to `onLine` line by line. A crash between the two renames of FileReplace leaves "<file>.old".
template <typename OnLine>
void readLines(const char* path, const char* oldPath, const OnLine& onLine) {
  if (!Storage.exists(path) && Storage.exists(oldPath)) Storage.rename(oldPath, path);
  HalFile f;
  if (!Storage.exists(path) || !Storage.openFileForRead("SHELF", path, f)) return;
  std::string line;
  uint8_t buf[256];
  int n;
  while ((n = f.read(buf, sizeof(buf))) > 0) {
    for (int i = 0; i < n; ++i) {
      if (buf[i] == '\n') {
        onLine(line);
        line.clear();
      } else if (line.size() < 2 * shelves::ShelfStore::kMaxPathBytes) {
        line += static_cast<char>(buf[i]);
      }
    }
  }
  if (!line.empty()) onLine(line);
  f.close();
}

void loadBin(shelves::TrashRecords& records) {
  readLines(BIN_PATH, BIN_OLD_PATH, [&records](const std::string& line) { records.loadLine(line); });
}

void saveBin(const shelves::TrashRecords& records) {
  if (records.empty()) {
    ShelfFile::forgetBin();
    return;
  }
  Storage.mkdir("/.crosspoint");
  Storage.remove(BIN_TMP_PATH);
  HalFile f;
  if (!Storage.openFileForWrite("SHELF", BIN_TMP_PATH, f)) return;
  bool ok = true;
  for (size_t i = 0; ok && i < records.size(); ++i) {
    const std::string line = records.line(i) + "\n";
    ok = f.write(reinterpret_cast<const uint8_t*>(line.data()), line.size()) == line.size();
  }
  const bool closed = f.close();
  if (!ok || !closed || !FileReplace::replace(Storage, BIN_TMP_PATH, BIN_PATH)) {
    Storage.remove(BIN_TMP_PATH);
    LOG_ERR("SHELF", "Cannot write %s", BIN_PATH);
  }
}
}  // namespace

void load(shelves::ShelfStore& store) {
  ensureRandomSource();
  store.beginLoad();
  readLines(PATH, "/.crosspoint/shelves.txt.old", [&store](const std::string& line) { store.loadLine(line); });
  store.endLoad();
}

bool save(const shelves::ShelfStore& store) {
  Storage.mkdir("/.crosspoint");
  Storage.remove(TMP_PATH);
  // Streamed line by line into a temporary file (the whole text can be ~200 KB, too much for one String), then
  // renamed over the target: a power loss leaves the old or the new file, never half of it.
  HalFile f;
  if (!Storage.openFileForWrite("SHELF", TMP_PATH, f)) {
    LOG_ERR("SHELF", "Cannot write %s", TMP_PATH);
    return false;
  }
  bool ok = true;
  const auto put = [&f, &ok](const std::string& line) {
    if (ok) ok = f.write(reinterpret_cast<const uint8_t*>(line.data()), line.size()) == line.size();
  };
  put("R\t" + std::to_string(store.rev()) + "\n");
  for (const auto& sh : store.shelves()) {
    put("S\t" + sh.name + "\t" + sh.id + "\n");
    for (const auto& b : sh.books) put("B\t" + b + "\n");
  }
  const bool closed = f.close();
  if (!ok || !closed || !FileReplace::replace(Storage, TMP_PATH, PATH)) {
    Storage.remove(TMP_PATH);
    LOG_ERR("SHELF", "Cannot write %s", PATH);
    return false;
  }
  return true;
}

void onPathRenamed(const char* from, const char* to) {
  if (!Storage.exists(PATH)) return;
  shelves::ShelfStore s;
  load(s);
  const uint32_t before = s.rev();
  s.renamePath(from, to);
  if (s.rev() != before) save(s);
}

void onPathDeleted(const char* path) {
  if (!Storage.exists(PATH)) return;
  shelves::ShelfStore s;
  load(s);
  const uint32_t before = s.rev();
  s.forgetPath(path);
  if (s.rev() != before) save(s);
}

void moveToBin(const std::string& binPath, const bool isFolder) {
  if (!Storage.exists(PATH)) return;
  shelves::ShelfStore s;
  load(s);
  shelves::TrashRecords records;
  loadBin(records);
  const bool changed = records.take(s, binPath, isFolder);
  // The records first: a power cut between the two writes must not lose the shelves of the book.
  saveBin(records);
  if (changed) save(s);
}

void restoreFromBin(const std::string& binPath, const std::string& to, const bool isFolder) {
  shelves::TrashRecords records;
  loadBin(records);
  if (records.empty()) return;
  shelves::ShelfStore s;
  load(s);
  const uint32_t before = s.rev();
  if (!records.putBack(s, binPath, to, isFolder)) return;
  if (s.rev() != before && !save(s)) return;
  saveBin(records);
}

void forgetBin() {
  Storage.remove(BIN_PATH);
  Storage.remove(BIN_OLD_PATH);
  Storage.remove(BIN_TMP_PATH);
}

}  // namespace ShelfFile
