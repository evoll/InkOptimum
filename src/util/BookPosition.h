#pragma once
// Reading position of a book for the companion API (docs/API_V1.md 4.4): current position, the book id and applying
// a position sent by the phone. Works on the caches the readers already keep (progress.bin per book), so it needs no
// open reader. Paths are the user's own paths (an FB2/FB3/DOCX book is found through its prepared package).

#include <string>

namespace BookPosition {

struct Info {
  bool fileExists = false;
  bool hasPosition = false;  // a saved position exists (otherwise only the book data below is filled)
  std::string title;
  std::string author;
  float percent = 0.0f;  // 0..100
  bool hasSpine = false;  // EPUB only (not for converted formats)
  int spine = 0;
  int spineCount = 0;
  float inSpine = 0.0f;
};

// 32 hex characters of the book identity (first 16 bytes of SHA-256 over size(8, big-endian) || first 64 KiB).
bool bookId(const std::string& path, std::string& out);
// True when the book (or its prepared package) is known to the readers.
bool read(const std::string& path, Info& out);

enum class ApplyResult { Ok, NotFound, Unsupported, Failed };
// Stores a position the reader applies when the book is opened next. `percentOut` is what the reader will show.
// `exact` is true when the reader will show precisely that position (page known); false when it is placed by
// text share at the next open.
ApplyResult apply(const std::string& path, float percent, bool hasSpine, int spine, float inSpine, float& percentOut,
                  bool& exact);

// For the automatic lists: has the book been started, is it marked as finished (reading statistics).
enum class State { None, Reading, Finished };
State state(const std::string& path);

}  // namespace BookPosition
