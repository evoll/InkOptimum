#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Two-way bookmark exchange with BookOrbit (POST /api/v1/koreader/plugin/bookmarks/exchange and .../exchange-ack).
// A bookmark is a position and a label. The server identifies one by md5("<datetime>|<pos>"), so the datetime and the
// KOReader xpointer sent for a bookmark must stay byte-identical for ever. InkOptimum bookmarks carry no creation time
// (Bookmark::timestamp is reserved and 0), therefore the identity is minted once, the first time a bookmark is synced,
// and kept in a small sidecar file per book. This library is the pure part: md5, the sidecar format, and the request
// bodies and response parsing. The wire fields are the plugin API of the BookOrbit server; no server code is used.
namespace bookorbitbookmarks {

inline constexpr size_t kMaxRecords = 128;   // bookmarks synced per book (the rest stay local); keeps the sidecar small
inline constexpr size_t kMaxPos = 400;       // longer xpointers are not synced
inline constexpr size_t kBatch = 16;         // changes / incoming entries per request
inline constexpr size_t kMaxChapter = 100;   // the server accepts 500; titles are short on this device anyway
inline constexpr int64_t kMinEpoch = 946684800;

std::string md5Hex(const std::string& data);

// md5 of "<datetime>|<pos>" as 32 lowercase hex characters; "" when either part is empty.
std::string identityKey(const std::string& datetime, const std::string& pos);

// "YYYY-MM-DD HH:MM:SS" (UTC) of an epoch, and the way back; false when the text is not that format.
std::string formatDateTime(int64_t epoch);
bool parseDateTime(const std::string& text, int64_t& epoch);

// One synced bookmark. (spine, progressQ) joins the record to the local bookmark: the spine item and the position
// inside it in 1/10000.
struct Record {
  uint16_t spine = 0;
  uint16_t progressQ = 0;
  uint32_t epoch = 0;  // the identity datetime, UTC epoch seconds
  bool sent = false;   // the server has this bookmark (uploaded and accepted, or received and acknowledged)
  std::string pos;     // KOReader xpointer, never recomputed
};

uint16_t quantize(float progress);

// Sidecar blob: "BOB3", u8 flags, u16 count, then per record spine u16, progressQ u16, epoch u32, flags u8,
// posLen u16, pos. `complete` (header flag) means every link the server holds for this device has a record here; only
// then may a key list be called complete. The older "BOB2" layout (no header flags) is read as not complete.
// An empty blob is a valid empty sidecar. `ok` is false for a foreign or torn blob, which must not be mistaken for
// "this book never synced".
std::vector<Record> parseSidecar(const std::string& blob, bool& ok, bool* complete = nullptr);
std::string serializeSidecar(const std::vector<Record>& records, bool complete = false);

int findRecord(const std::vector<Record>& records, uint16_t spine, uint16_t progressQ);
int findByKey(const std::vector<Record>& records, const std::string& key);

// Adds or replaces the record of (spine, progressQ). False when full or the position is unusable.
bool putRecord(std::vector<Record>& records, const Record& record);

// A bookmark place: spine item and position inside it.
struct Ref {
  uint16_t spine;
  uint16_t progressQ;
};
bool contains(const std::vector<Ref>& refs, uint16_t spine, uint16_t progressQ);

// The log of bookmarks the user deleted on the device, one "spine progressQ" pair per line.
std::vector<Ref> parseDeletionLog(const std::string& text);
std::string serializeDeletionLog(const std::vector<Ref>& refs);

// Drops the records that were never uploaded and whose bookmark is gone. Records the server knows are kept even when
// the bookmark is missing: absence alone is not a deletion (a lost bookmark file must not empty the server).
void dropUnsentGone(std::vector<Record>& records, const std::vector<Ref>& local);

// When the sidecar is full, makes room by forgetting sent records without a bookmark. True when anything was forgotten,
// after which the sidecar is no longer complete.
bool evictGone(std::vector<Record>& records, const std::vector<Ref>& local);

struct Key {
  std::string key;
  std::string datetime;
};
// The keys of every record except those in `deleted`.
std::vector<Key> keysWithout(const std::vector<Record>& records, const std::vector<Ref>& deleted);

struct Change {
  std::string datetime;
  std::string pos;
  std::string chapter;
};

// The first request for a book. `sidecar` is "new", "known" or "" (leave the field out: a server older than BookOrbit
// 3.5 rejects it). With `keys` == nullptr the request says keysComplete=false and the server skips deletion processing.
// With a list it says the list is complete: the server deletes every bookmark linked to this device that is not in it.
std::string buildExchangeBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                              const std::string& documentHash, const std::string& sidecar,
                              const std::vector<Change>& changes, const std::vector<Key>* keys = nullptr);

struct IncomingAdd {
  uint32_t serverId = 0;
  std::string pos;
  std::string title;
};
struct IncomingDelete {
  uint32_t serverId = 0;
  std::string key;
};
struct ExchangeReply {
  bool parsed = false;
  bool unmatched = false;  // the server does not know this file, or takes no bookmarks for this copy
  bool more = false;       // more server-side changes wait for the next sync
  std::vector<IncomingAdd> adds;
  std::vector<IncomingDelete> deletes;
};
ExchangeReply parseExchangeReply(const std::string& body, const std::string& documentHash);

struct Applied {
  uint32_t serverId = 0;
  bool failed = false;
  std::string key;       // md5(datetime|pos) the device gave the bookmark
  std::string datetime;  // the minted identity datetime
  std::string pos;
};
std::string buildAckBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                         const std::string& documentHash, const std::vector<Applied>& applied,
                         const std::vector<uint32_t>& deletedServerIds);

}  // namespace bookorbitbookmarks
