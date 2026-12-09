#include "ShelfFile.h"

#include <FileReplace.h>
#include <HalStorage.h>
#include <Logging.h>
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
}  // namespace

void load(shelves::ShelfStore& store) {
  ensureRandomSource();
  // A crash between the two renames of FileReplace leaves "<file>.old": the previous complete version.
  if (!Storage.exists(PATH) && Storage.exists("/.crosspoint/shelves.txt.old")) {
    Storage.rename("/.crosspoint/shelves.txt.old", PATH);
  }
  store.beginLoad();
  HalFile f;
  if (Storage.exists(PATH) && Storage.openFileForRead("SHELF", PATH, f)) {
    std::string line;
    uint8_t buf[256];
    int n;
    while ((n = f.read(buf, sizeof(buf))) > 0) {
      for (int i = 0; i < n; ++i) {
        if (buf[i] == '\n') {
          store.loadLine(line);
          line.clear();
        } else if (line.size() < 2 * shelves::ShelfStore::kMaxPathBytes) {
          line += static_cast<char>(buf[i]);
        }
      }
    }
    if (!line.empty()) store.loadLine(line);
    f.close();
  }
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

}  // namespace ShelfFile
