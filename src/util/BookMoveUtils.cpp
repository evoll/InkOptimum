#include "BookMoveUtils.h"

#include <FsHelpers.h>
#include <HalStorage.h>
#include <Library.h>
#include <Logging.h>
#include <strings.h>

#include "BookCacheUtils.h"
#include "BookmarkStore.h"
#include "ClippingStore.h"
#include "InkOptimumState.h"
#include "LibraryIndex.h"
#include "RecentBooksStore.h"
#include "RecycleBinPaths.h"
#include "ShelfFile.h"

namespace {
constexpr char READ_FOLDER[] = "/Read";
}

namespace BookMoveUtils {

std::string buildReadFolderDestination(const std::string& srcPath) {
  const size_t lastSlash = srcPath.rfind('/');
  const std::string filename = (lastSlash != std::string::npos) ? srcPath.substr(lastSlash + 1) : srcPath;

  Storage.mkdir(READ_FOLDER);
  std::string dstPath = std::string(READ_FOLDER) + "/" + filename;
  if (!Storage.exists(dstPath.c_str())) {
    return dstPath;
  }

  const size_t dotPos = filename.rfind('.');
  const std::string base = (dotPos != std::string::npos) ? filename.substr(0, dotPos) : filename;
  const std::string ext = (dotPos != std::string::npos) ? filename.substr(dotPos) : "";
  int suffix = 2;
  do {
    dstPath = std::string(READ_FOLDER) + "/" + base + " (" + std::to_string(suffix) + ")" + ext;
    suffix++;
  } while (Storage.exists(dstPath.c_str()) && suffix < 100);
  return dstPath;
}

namespace {

std::string fileStem(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  const size_t dot = name.rfind('.');
  return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

// "/.inkopt/epub_123" -> "/.inkopt/epub_": a cache folder only moves between books of the same kind.
std::string cacheKind(const std::string& cachePath) { return cachePath.substr(0, cachePath.find_last_of('_') + 1); }

void moveBookState(const std::string& from, const std::string& to, const bool keepInRecents,
                   const std::string& knownTitle = {}, const std::string& knownAuthor = {}) {
  const std::string oldCache = bookCachePath(from);
  const std::string newCache = bookCachePath(to);
  if (oldCache.empty() && !library::isBookFileName(from)) return;

  if (!oldCache.empty() && cacheKind(oldCache) == cacheKind(newCache) && oldCache != newCache &&
      Storage.exists(oldCache.c_str())) {
    // A folder left at the new name belongs to a book that is no longer there.
    if (Storage.exists(newCache.c_str())) Storage.removeDir(newCache.c_str());
    if (Storage.rename(oldCache.c_str(), newCache.c_str())) {
      // Laid-out chapters refer to their pictures by the old folder name: lay them out again.
      const std::string sections = newCache + "/sections";
      if (Storage.exists(sections.c_str())) Storage.removeDir(sections.c_str());
    } else {
      LOG_ERR("BookMove", "Failed to move cache %s -> %s", oldCache.c_str(), newCache.c_str());
    }
  }

  const RecentBook recent = RECENT_BOOKS.getDataFromBook(from);
  const std::string title = !knownTitle.empty() ? knownTitle : recent.title.empty() ? fileStem(to) : recent.title;
  const std::string& author = knownAuthor.empty() ? recent.author : knownAuthor;
  const char* bookmarkType = FsHelpers::hasXtcExtension(from)                                               ? "xtc"
                             : FsHelpers::hasTxtExtension(from) || FsHelpers::hasMarkdownExtension(from) ? "txt"
                                                                                                         : "epub";
  if (!BookmarkStore::migrateForFilePath(from, to, title, author, bookmarkType)) {
    LOG_ERR("BookMove", "Failed to move bookmarks of %s", from.c_str());
  }
  if (!ClippingStore::migrateForFilePath(from, to)) LOG_ERR("BookMove", "Failed to move highlights of %s", from.c_str());

  if (keepInRecents) {
    RECENT_BOOKS.updatePath(from, to, oldCache, newCache);
  } else {
    RECENT_BOOKS.removeByPath(from);
    RECENT_BOOKS.removeByPath(to);
  }

  if (APP_STATE.openEpubPath == from) {
    APP_STATE.openEpubPath = RecycleBin::isInTrash(to) ? std::string{} : to;
    APP_STATE.saveToFile();
  }
}

// The folder already has its new name; `from` is the name its files had before.
void moveFolderState(const std::string& from, const std::string& to, const bool keepInRecents, const int depth) {
  if (depth > 8) return;
  HalFile dir = Storage.open(to.c_str());
  if (!dir || !dir.isDirectory()) return;
  char name[256];
  for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    entry.getName(name, sizeof(name));
    const bool isDirectory = entry.isDirectory();
    entry.close();
    if (name[0] == '.') continue;
    if (isDirectory) {
      moveFolderState(from + "/" + name, to + "/" + name, keepInRecents, depth + 1);
    } else {
      moveBookState(from + "/" + name, to + "/" + name, keepInRecents);
    }
  }
  dir.close();
}

std::string withoutSlash(std::string path) {
  while (path.size() > 1 && path.back() == '/') path.pop_back();
  return path;
}

}  // namespace

std::string existingName(const std::string& folder, const std::string& name) {
  HalFile dir = Storage.open(folder.empty() ? "/" : folder.c_str());
  if (!dir || !dir.isDirectory()) return name;
  std::string found = name;
  char current[256];
  for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    entry.getName(current, sizeof(current));
    const bool isDirectory = entry.isDirectory();
    entry.close();
    if (!isDirectory && strcasecmp(current, name.c_str()) == 0) {
      found = current;
      break;
    }
  }
  dir.close();
  return found;
}

void onPathMoved(const std::string& from, const std::string& to, const bool isDirectory, const bool keepInRecents,
                 const std::string& title, const std::string& author) {
  const std::string source = withoutSlash(from);
  const std::string target = withoutSlash(to);
  if (source.empty() || target.empty() || source == target) return;
  if (isDirectory) {
    ShelfFile::onPathRenamed((source + "/").c_str(), (target + "/").c_str());
    moveFolderState(source, target, keepInRecents, 0);
  } else {
    ShelfFile::onPathRenamed(source.c_str(), target.c_str());
    moveBookState(source, target, keepInRecents, title, author);
  }
  // Out of the recycle bin by any road (the restore command, a move in the web interface): back on the shelves.
  if (RecycleBin::isInTrash(source) && !RecycleBin::isInTrash(target)) {
    ShelfFile::restoreFromBin(source, target, isDirectory);
  }
  LibraryIndex::markDirty();
}

}  // namespace BookMoveUtils
