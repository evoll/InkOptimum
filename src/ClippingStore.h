#pragma once

#include <ClippingNotes.h>

#include <cstdint>
#include <string>
#include <vector>

struct Clipping {
  uint16_t spineIndex = 0;
  uint16_t pageNumber = 0;
  uint16_t endPageNumber = 0;
  uint16_t pageCount = 1;
  uint16_t startWordIndex = 0;
  uint16_t endWordIndex = 0;
  uint32_t timestamp = 0;
  char chapterTitle[48] = {};
  char text[513] = {};

  // A highlight that came from a server has no word positions: it is found on the page by its text. pageNumber out of
  // pageCount then only says roughly where in the chapter it is.
  static constexpr uint16_t kUnplaced = UINT16_MAX;
  bool unplaced() const { return startWordIndex == kUnplaced && endWordIndex == kUnplaced; }
};

struct ClippingQuote {
  std::string text;
  std::string title;
  std::string author;
};

struct ClippedBookEntry {
  std::string title;
  std::string author;
  std::string path;
  std::string bookType;
  uint16_t count = 0;
};

class ClippingStore {
 public:
  static constexpr size_t MAX_CLIPPINGS = 256;
  enum class AddResult : uint8_t { Added, RemovedExisting, LimitReached, SaveFailed };

  bool loadForBook(const std::string& filePath, const std::string& title, const std::string& author,
                   const std::string& bookType);
  AddResult add(const Clipping& clipping);
  bool removeAt(size_t index);
  // Merge an item received from remote sync without treating the matching
  // range as a user toggle and without appending it to the Kindle export.
  bool upsertFromSync(const Clipping& clipping);
  bool replaceAt(size_t index, const Clipping& clipping);
  void clearAll();

  // Moves the highlights and notes of a renamed book to its new path.
  static bool migrateForFilePath(const std::string& oldPath, const std::string& newPath);

  // Colour and note of this book's highlights (from a sync server), in a file of their own. They are read on demand:
  // together they can be too large to keep in memory while reading.
  std::vector<clippingnotes::Note> readNotes() const;
  bool writeNotes(const std::vector<clippingnotes::Note>& notes) const;

  // Scans /.inkopt/clippings/ and lists every book that has clippings (header only, no record parsing).
  static bool getAllClippedBooks(std::vector<ClippedBookEntry>& out);

  // Picks one saved highlight at random, weighted by how many highlights each book has
  // (the idea of the quote sleep screen comes from Paperio-Reader). randomBelow(n)
  // must return a value in [0, n).
  static bool randomQuote(ClippingQuote& quote, uint32_t (*randomBelow)(uint32_t));

  const std::vector<Clipping>& getClippings() const { return clippings_; }
  bool empty() const { return clippings_.empty(); }

 private:
  std::vector<Clipping> clippings_;
  std::string filePath_;
  std::string title_;
  std::string author_;
  std::string bookType_;
  std::string storePath_;

  bool save() const;
  void dropNote(const Clipping& clipping) const;
  bool load();
  bool appendKindleExport(const Clipping& clipping) const;
  static std::string makeStorePath(const std::string& filePath, const std::string& bookType);
};
