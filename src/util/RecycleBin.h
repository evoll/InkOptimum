#pragma once

#include <string>

#include "RecycleBinPaths.h"

// Deleted books and files go to /trash, keeping their folders, and can be restored from the file browser.
// The reading position, bookmarks and highlights travel with them (BookMoveUtils); shelf and recent-list
// entries are dropped (restoring puts a book back on its shelves). Idea: papyrix (MIT snapshot 28f6600); written anew for this firmware.
namespace RecycleBin {

// True when deleting `path` should move it to the bin: the setting is on and it is not already in there.
bool shouldTrash(const std::string& path);

// Moves a file or folder into the bin. False when the card refused; nothing has been deleted then.
bool moveToTrash(const std::string& path, bool isDirectory);

// Puts an item of the bin back where it was (or next to whatever has taken its name).
bool restore(const std::string& path, bool isDirectory);

bool isEmpty();

// Deletes the whole bin for good, with the caches and bookmarks of its books (highlights are kept, as after an
// ordinary delete).
bool empty();

}  // namespace RecycleBin
