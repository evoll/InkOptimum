#pragma once

// Putting a restored folder back where one of that name already is: its content is moved in, item by item, so that
// restoring "/trash/Books" does not make "/Books (2)". No card access here, so it is tested on a computer.
//
// `Fs` needs: isDirectory(path); list(path) returning (name, is folder) pairs; move(source, target, is folder), which
// takes a free name when `target` is taken; and removeIfEmpty(folder), returning false for a folder with something in it.

#include <string>
#include <utility>
#include <vector>

#include "RecycleBinPaths.h"

namespace RecycleBin {

inline constexpr int MERGE_DEPTH = 8;

// Returns false when something could not be moved; that stays in the bin.
template <class Fs>
bool mergeFolder(Fs& fs, const std::string& source, const std::string& target, const int depth = 0) {
  bool all = true;
  // Listed first: moving entries while the folder is being read would skip some.
  const std::vector<std::pair<std::string, bool>> entries = fs.list(source);
  for (const auto& [name, isDirectory] : entries) {
    const std::string from = source + "/" + name;
    const std::string to = target + "/" + name;
    if (isDirectory && depth < MERGE_DEPTH && fs.isDirectory(to)) {
      all = mergeFolder(fs, from, to, depth + 1) && all;
    } else {
      all = fs.move(from, to, isDirectory) && all;
    }
  }
  fs.removeIfEmpty(source);
  return all;
}

// The folders of the bin that only mirrored the way to a restored item are removed, so the bin does not look full.
template <class Fs>
void removeEmptyParents(Fs& fs, std::string path) {
  for (;;) {
    path.resize(path.find_last_of('/'));
    if (!isRestorable(path) || !fs.removeIfEmpty(path)) return;
  }
}

}  // namespace RecycleBin
