#include "RecycleBin.h"

#include <HalStorage.h>
#include <Logging.h>

#include "BookCacheUtils.h"
#include "BookMoveUtils.h"
#include "InkOptimumSettings.h"
#include "RecycleRestore.h"
#include "ShelfFile.h"
#include "activities/home/BookActions.h"

namespace {

std::string withoutSlash(std::string path) {
  while (path.size() > 1 && path.back() == '/') path.pop_back();
  return path;
}

// Makes the folder of `target`, picks a free name and renames. Returns the name used, empty on failure.
std::string moveAway(const std::string& source, std::string target, const bool isDirectory) {
  const size_t slash = target.find_last_of('/');
  if (slash != 0 && slash != std::string::npos) {
    const std::string parent = target.substr(0, slash);
    if (!Storage.exists(parent.c_str()) && !Storage.mkdir(parent.c_str())) return {};
  }
  const std::string wanted = target;
  for (unsigned number = 2; Storage.exists(target.c_str()); ++number) {
    if (number > 999) return {};
    target = RecycleBin::numbered(wanted, number, isDirectory);
  }
  if (!Storage.rename(source.c_str(), target.c_str())) return {};
  return target;
}

// Deletes the caches and bookmarks of every book under `folder`; the files themselves stay for removeDir().
void forgetBookState(const std::string& folder, const int depth) {
  if (depth > 8) return;
  HalFile dir = Storage.open(folder.c_str());
  if (!dir || !dir.isDirectory()) return;
  char name[256];
  for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    entry.getName(name, sizeof(name));
    const bool isDirectory = entry.isDirectory();
    entry.close();
    if (name[0] == '\0') continue;
    const std::string child = folder + "/" + name;
    if (isDirectory) {
      forgetBookState(child, depth + 1);
      continue;
    }
    const std::string cache = bookCachePath(child);
    if (!cache.empty()) BookActions::clearFileMetadata(child);
    if (!cache.empty() && Storage.exists(cache.c_str())) Storage.removeDir(cache.c_str());
  }
  dir.close();
}

bool isFolder(const std::string& path) {
  HalFile dir = Storage.open(path.c_str());
  return dir && dir.isDirectory();
}

// The card for RecycleRestore.h.
struct CardFs {
  bool isDirectory(const std::string& path) const { return isFolder(path); }
  std::vector<std::pair<std::string, bool>> list(const std::string& folder) const {
    std::vector<std::pair<std::string, bool>> entries;
    HalFile dir = Storage.open(folder.c_str());
    if (!dir || !dir.isDirectory()) return entries;
    char name[256];
    for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      entry.getName(name, sizeof(name));
      const bool isDirectory = entry.isDirectory();
      entry.close();
      if (name[0] != '\0') entries.emplace_back(name, isDirectory);
    }
    return entries;
  }
  bool move(const std::string& source, const std::string& target, const bool isDirectory) const {
    const std::string used = moveAway(source, target, isDirectory);
    if (used.empty()) {
      LOG_ERR("TRASH", "Cannot restore %s", source.c_str());
      return false;
    }
    BookMoveUtils::onPathMoved(source, used, isDirectory, /*keepInRecents=*/false);
    return true;
  }
  bool removeIfEmpty(const std::string& folder) const { return Storage.rmdir(folder.c_str()); }
};

}  // namespace

namespace RecycleBin {

bool shouldTrash(const std::string& path) { return SETTINGS.recycleBin != 0 && !isInTrash(withoutSlash(path)); }

bool moveToTrash(const std::string& path, const bool isDirectory) {
  const std::string source = withoutSlash(path);
  if (source.size() < 2 || isInTrash(source)) return false;
  const std::string target = moveAway(source, trashPathFor(source), isDirectory);
  if (target.empty()) {
    LOG_ERR("TRASH", "Cannot move %s to the recycle bin", source.c_str());
    return false;
  }
  BookMoveUtils::onPathMoved(source, target, isDirectory, /*keepInRecents=*/false);
  // A shelf lists books one can read: a deleted one leaves it until it is restored.
  ShelfFile::moveToBin(target, isDirectory);
  return true;
}

bool restore(const std::string& path, const bool isDirectory) {
  const std::string source = withoutSlash(path);
  if (!isRestorable(source)) return false;
  const std::string original = originalPathFor(source);
  CardFs fs;
  const bool restored = isDirectory && isFolder(original) ? mergeFolder(fs, source, original)
                                                          : fs.move(source, original, isDirectory);
  removeEmptyParents(fs, source);
  return restored;
}

bool isEmpty() {
  HalFile dir = Storage.open(FOLDER);
  if (!dir || !dir.isDirectory()) return true;
  HalFile first = dir.openNextFile();
  const bool empty = !first;
  if (first) first.close();
  dir.close();
  return empty;
}

bool empty() {
  if (Storage.exists(FOLDER)) {
    forgetBookState(FOLDER, 0);
    if (!Storage.removeDir(FOLDER)) {
      LOG_ERR("TRASH", "Cannot empty the recycle bin");
      return false;
    }
  }
  ShelfFile::forgetBin();
  return true;
}

}  // namespace RecycleBin
