#pragma once

// Path arithmetic of the recycle bin; no card access, so it is tested on a computer.
#include <strings.h>

#include <string>

namespace RecycleBin {

inline constexpr char FOLDER[] = "/trash";
inline constexpr size_t FOLDER_LENGTH = sizeof(FOLDER) - 1;

// The bin itself or anything in it. FAT ignores case.
inline bool isInTrash(const std::string& path) {
  return strncasecmp(path.c_str(), FOLDER, FOLDER_LENGTH) == 0 &&
         (path.size() == FOLDER_LENGTH || path[FOLDER_LENGTH] == '/');
}

// An item inside the bin, which can be restored.
inline bool isRestorable(const std::string& path) { return isInTrash(path) && path.size() > FOLDER_LENGTH + 1; }

// "/Books/a.epub" -> "/trash/Books/a.epub"
inline std::string trashPathFor(const std::string& path) { return FOLDER + path; }

// "/trash/Books/a.epub" -> "/Books/a.epub"
inline std::string originalPathFor(const std::string& path) {
  return isRestorable(path) ? path.substr(FOLDER_LENGTH) : std::string{};
}

// "/x/a.epub", 2 -> "/x/a (2).epub"; a folder keeps its dots.
inline std::string numbered(const std::string& path, const unsigned number, const bool isDirectory) {
  const size_t slash = path.find_last_of('/');
  size_t dot = path.rfind('.');
  if (isDirectory || dot == std::string::npos || dot <= slash + 1) dot = path.size();
  return path.substr(0, dot) + " (" + std::to_string(number) + ")" + path.substr(dot);
}

}  // namespace RecycleBin
