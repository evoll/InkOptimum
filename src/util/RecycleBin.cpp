#include "RecycleBin.h"

#include <HalStorage.h>
#include <Logging.h>

#include "BookMoveUtils.h"
#include "InkOptimumSettings.h"
#include "ShelfFile.h"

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
  // A shelf lists books one can read: a deleted one leaves it.
  ShelfFile::onPathDeleted(isDirectory ? (target + "/").c_str() : target.c_str());
  return true;
}

bool restore(const std::string& path, const bool isDirectory) {
  const std::string source = withoutSlash(path);
  if (!isRestorable(source)) return false;
  const std::string target = moveAway(source, originalPathFor(source), isDirectory);
  if (target.empty()) {
    LOG_ERR("TRASH", "Cannot restore %s", source.c_str());
    return false;
  }
  BookMoveUtils::onPathMoved(source, target, isDirectory, /*keepInRecents=*/false);
  return true;
}

}  // namespace RecycleBin
