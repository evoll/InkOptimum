#pragma once
// Loads/saves the user shelves (lib/Shelves) at /.crosspoint/shelves.txt. Nothing stays resident: callers load on
// entry and drop the store on exit.

#include <Shelves.h>

#include <string>

namespace ShelfFile {
constexpr const char* PATH = "/.crosspoint/shelves.txt";
void load(shelves::ShelfStore& store);
bool save(const shelves::ShelfStore& store);
// For code that renames, moves or deletes books/folders (a folder path ends with '/').
void onPathRenamed(const char* from, const char* to);
void onPathDeleted(const char* path);
// The recycle bin (paths without a trailing '/'): take a binned item off the shelves and remember where it was,
// put it back when it leaves the bin, and forget everything when the bin is emptied.
void moveToBin(const std::string& binPath, bool isFolder);
void restoreFromBin(const std::string& binPath, const std::string& to, bool isFolder);
void forgetBin();
}  // namespace ShelfFile
