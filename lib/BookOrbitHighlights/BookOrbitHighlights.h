#pragma once

// Two-way highlight exchange with BookOrbit (POST /api/v1/koreader/plugin/annotations/exchange and .../exchange-ack):
// the pure part. A highlight is identified by md5("<datetime>|<pos0>") like a bookmark (BookOrbitBookmarks.h), and that
// identity is kept in a small sidecar file per book. Wire fields are the plugin API of the server; no server code is used.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bookorbithighlights {

inline constexpr size_t kMaxRecords = 128;   // highlights synced per book
inline constexpr size_t kBatch = 8;          // highlights uploaded per sync
inline constexpr size_t kMaxAdds = 16;       // web highlights taken per sync; the rest are offered again next time
inline constexpr size_t kMaxDeletes = 32;
inline constexpr size_t kMaxEdits = 8;
inline constexpr size_t kMaxText = 512;      // what a clipping holds
inline constexpr size_t kMaxPos = 400;
inline constexpr size_t kMaxEntry = 8192;    // one reply entry larger than this is left for later

uint32_t textHash(const std::string& text);
// Cuts at a character boundary.
std::string clipText(const std::string& text, size_t maxBytes);

// (spine, stamp, textHash) joins a record to the local clipping.
struct Record {
  uint16_t spine = 0;
  uint32_t stamp = 0;     // Clipping::timestamp
  uint32_t textHash = 0;
  uint32_t epoch = 0;     // identity datetime, UTC epoch seconds
  bool sent = false;      // the server has it (uploaded and accepted, or received from it)
  std::string pos0;       // never recomputed
};

// Sidecar: "BOH1", u16 count, then per record spine u16, stamp u32, textHash u32, epoch u32, flags u8, posLen u16, pos0.
std::vector<Record> parseSidecar(const std::string& blob, bool& ok);
std::string serializeSidecar(const std::vector<Record>& records);
int findRecord(const std::vector<Record>& records, uint16_t spine, uint32_t stamp, uint32_t hash);
int findByKey(const std::vector<Record>& records, const std::string& key);
std::string recordKey(const Record& record);

struct Change {
  std::string datetime;
  std::string pos0;
  std::string pos1;
  std::string text;
  std::string chapter;
};
// keysComplete is always false and no key list is sent, so the server deletes nothing because of this device.
std::string buildExchangeBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                              const std::string& documentHash, const std::string& sidecarState,
                              const std::vector<Change>& changes);

struct Incoming {
  uint32_t serverId = 0;
  uint32_t version = 0;
  std::string datetime;
  std::string datetimeUpdated;
  std::string key;  // edits and deletions
  std::string pos0;
  std::string text;
  std::string color;
  std::string note;  // "" when there is none
};

struct Reply {
  bool complete = false;  // the whole document was read and has a result or a refusal
  bool unmatched = false;
  bool more = false;
  std::vector<Incoming> adds;
  std::vector<Incoming> edits;
  std::vector<Incoming> deletes;
};

// Reads the reply as it arrives, so that its size does not matter: only one entry at a time is held.
class ReplyReader {
 public:
  explicit ReplyReader(std::string documentHash);
  void feed(const uint8_t* data, size_t size);
  Reply take();

 private:
  struct Level {
    bool object;
    std::string key;  // the member name this container was opened under
  };
  std::string hash;
  std::vector<Level> stack;
  Reply reply;
  std::string token;       // current string or scalar
  std::string lastString;  // a string waiting to be told whether it is a member name
  std::string memberName;
  std::string entry;
  size_t entryDepth = 0;  // stack size at which the captured entry closes; 0 = not capturing
  bool inString = false;
  bool escaped = false;
  bool haveString = false;
  bool sawRoot = false;
  bool closedRoot = false;
  bool sawResult = false;

  void step(char c);
  void endScalar();
  void stringValue(const std::string& value);
  void takeEntry(const std::string& list);
  bool atResult() const;
};

struct AckApplied {
  uint32_t serverId = 0;
  uint32_t version = 0;
  std::string datetimeUpdated;  // edits only
};
std::string buildAckBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                         const std::string& documentHash, const std::vector<AckApplied>& applied,
                         const std::vector<uint32_t>& deletedServerIds);

// Finds which words of a rendered page belong to a highlight given only by its text: the whole text on the page, its
// beginning at the foot of the page, its end at the top, or a page lying entirely inside it. False when none.
bool findOnPage(const std::string& text, const std::vector<std::string>& words, size_t& first, size_t& last);

}  // namespace bookorbithighlights
