#pragma once
// SD-card book index for the Library screen. Scans folders without opening books;
// titles/authors come from the file name, upgraded by the recent-books store.
// The index is cached in /.inkopt/library.idx so the screen opens instantly.
#include <Library.h>

#include <string>
#include <unordered_map>
#include <vector>

class LibraryIndex {
 public:
  static LibraryIndex& getInstance() { return instance; }

  // Loads the cache (if valid for the current root listing) or rescans. Returns false when empty.
  bool ensureLoaded(bool forceRescan = false);
  const std::vector<library::Entry>& books() const { return entries; }
  void removePath(const std::string& path);
  // A book was added, replaced or moved: the next ensureLoaded() scans again (the root signature alone misses
  // changes inside folders).
  static void markDirty();

 private:
  static LibraryIndex instance;
  std::vector<library::Entry> entries;
  bool loaded = false;
  uint8_t loadedMode = 0;
  std::unordered_map<std::string, library::Entry> previous;  // metadata already read in an earlier scan
  unsigned long scanStartMs = 0;

  uint32_t rootSignature() const;
  void applyMetadata(library::Entry& e);
  void scanDir(const std::string& dir, int depth);
  void overlayRecents();
  void save(uint32_t signature) const;
  bool loadCache(uint32_t signature, bool ignoreSignature = false);
};

#define LIBRARY_INDEX LibraryIndex::getInstance()
