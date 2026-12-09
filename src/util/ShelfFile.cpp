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
  if (!Storage.exists(PATH)) {
    store.load("");
    return;
  }
  const String text = Storage.readFile(PATH);
  store.load(std::string(text.c_str(), text.length()));
}

bool save(const shelves::ShelfStore& store) {
  Storage.mkdir("/.crosspoint");
  Storage.remove(TMP_PATH);
  // Written next to the target and renamed over it, so a power loss leaves the old or the new file, never half.
  if (!Storage.writeFile(TMP_PATH, store.serialize().c_str()) || !FileReplace::replace(Storage, TMP_PATH, PATH)) {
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
