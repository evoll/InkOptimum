#pragma once
// User shelves: named lists of book paths kept in /.crosspoint/shelves.txt. Pure logic (no storage access) so it is
// testable natively; the activities load the file on entry and drop the object on exit.
// File format, one record per line: "R\t<rev>" (optional, first), "S\t<name>\t<id>" starts a shelf (the id is
// optional in files written before the companion API), "B\t<path>" adds a book to the last shelf.
// Every real change bumps rev (companion API v1, docs/API_V1.md 4.3); a reload restores the stored rev.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace shelves {

struct Shelf {
  std::string id;  // 8 hex characters, stable for the lifetime of the shelf
  std::string name;
  std::vector<std::string> books;
};

class ShelfStore {
 public:
  static constexpr size_t kMaxShelves = 16;
  static constexpr size_t kMaxBooksPerShelf = 200;
  static constexpr size_t kMaxNameBytes = 48;
  static constexpr size_t kMaxPathBytes = 255;

  const std::vector<Shelf>& shelves() const { return shelves_; }
  uint32_t rev() const { return rev_; }

  // Source of random 32-bit values for new ids (esp_random on the device). Without one, ids derive from a counter.
  static void setRandomSource(uint32_t (*fn)());

  // Returns the new shelf index, or -1 (empty name after cleaning, duplicate name ignoring ASCII case, limit hit).
  int create(const std::string& name);
  bool rename(size_t index, const std::string& name);  // false on empty/duplicate/out of range; same name = no change
  bool removeShelf(size_t index);
  bool addBook(size_t index, const std::string& path);  // false when already there, full, or bad index
  bool removeBook(size_t index, const std::string& path);
  bool contains(size_t index, const std::string& path) const;
  // A book was renamed/moved (a folder rename passes the folder prefix with a trailing '/'), or deleted.
  void renamePath(const std::string& from, const std::string& to);
  void forgetPath(const std::string& path);

  // POST /api/v1/shelves: replaces everything. Shelves without an id get a new one; ids in the request that are
  // unknown are treated as new. Nothing changes unless the result is Ok.
  struct Incoming {
    std::string id;
    std::string name;
    std::vector<std::string> books;
  };
  enum class ReplaceResult { Ok, Conflict, Invalid };
  ReplaceResult replaceAll(const std::vector<Incoming>& in, uint32_t expectedRev, std::vector<std::string>& idsOut);

  std::string serialize() const;
  void load(const std::string& text);
  // The same, fed line by line (the file can be ~200 KB: it must not exist as one String on the heap).
  void beginLoad();
  void loadLine(const std::string& line);  // without the newline
  void endLoad();

  static std::string cleanName(const std::string& in);
  static bool validPath(const std::string& path);  // non-empty, <= kMaxPathBytes, no control characters

 private:
  bool nameTaken(const std::string& name, size_t ignore) const;
  bool idTaken(const std::string& id) const;
  std::string newId() const;
  std::vector<Shelf> shelves_;
  uint32_t rev_ = 0;
  uint32_t loadRev_ = 0;
  bool loadDirty_ = false;
};

}  // namespace shelves
