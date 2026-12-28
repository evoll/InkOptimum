#pragma once

#include <string>

namespace BookMoveUtils {

std::string buildReadFolderDestination(const std::string& srcPath);

// Call after a book or a folder was renamed or moved on the card: reading position, statistics, bookmarks,
// highlights, shelves, recent books and the resume path are all found by path and have to follow. Every place
// that renames goes through here (file browser, finished-book move, web, WebDAV).
// `title` and `author` are for a single book whose caller knows them; otherwise recent books or the file name do.
void onPathMoved(const std::string& from, const std::string& to, bool isDirectory, bool keepInRecents = true,
                 const std::string& title = {}, const std::string& author = {});

// FAT ignores case: a file sent as "dune.epub" replaces "Dune.epub". The state of a book is found by its path
// as spelled, so a replacement keeps the spelling that is on the card. Returns `name` when no file matches.
std::string existingName(const std::string& folder, const std::string& name);

}  // namespace BookMoveUtils
