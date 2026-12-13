#pragma once

#include <cstddef>

// Device reset levels. Each level includes everything the previous one removes.
//
// User books and every folder that is not listed below are never touched. The NVS partition is not erased as a whole
// (the device secret there ciphers cached data and the hardware calibration is expensive to redo); only the
// boot-health counter is cleared by the firmware on the Full level.
namespace resetplan {

enum class Level : unsigned char {
  Settings = 0,  // reader/UI settings, language, PIN lock, weather setup, button map
  Accounts = 1,  // + Wi-Fi networks, OPDS, KOReader/kosync, LCP, TLS pins, companion pairings, certificates
  Reading = 2,   // + recent books, positions, bookmarks, clippings, statistics, caches, shelves, organizer
  Full = 3,      // + downloaded packs (hyphenation, languages, plugins, fonts), skins, backups: the card is as new
};

constexpr int kLevelCount = 4;

struct Target {
  const char* path;
  bool isDirectory;  // true: removed recursively
  Level level;       // the lowest level that removes it
};

const Target* targets(size_t& count);

// Minimal filesystem the executor needs, so the same code is tested on the host and runs on the SD card.
class Fs {
 public:
  virtual ~Fs() = default;
  virtual bool exists(const char* path) = 0;
  virtual bool removeFile(const char* path) = 0;
  virtual bool removeDirRecursive(const char* path) = 0;
};

struct Result {
  int removed = 0;
  int failed = 0;
};

// Removes every target of `level` and below. A missing path is not a failure.
Result execute(Fs& fs, Level level);

// True when the target would be removed at `level`.
inline bool includes(const Level level, const Level targetLevel) {
  return static_cast<int>(targetLevel) <= static_cast<int>(level);
}

}  // namespace resetplan
