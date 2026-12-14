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

// Sidecar blob: "BOB2", u16 count, then per record spine u16, progressQ u16, epoch u32, flags u8, posLen u16, pos.
// An empty blob is a valid empty sidecar. `ok` is false for a foreign or torn blob, which must not be mistaken for
// "this book never synced".
std::vector<Record> parseSidecar(const std::string& blob, bool& ok);
std::string serializeSidecar(const std::vector<Record>& records);

int findRecord(const std::vector<Record>& records, uint16_t spine, uint16_t progressQ);
int findByKey(const std::vector<Record>& records, const std::string& key);

// Adds or replaces the record of (spine, progressQ). False when full or the position is unusable.
bool putRecord(std::vector<Record>& records, const Record& record);

// Drops records whose bookmark is gone (`keep` lists the (spine, progressQ) pairs that still exist locally).
struct Ref {
  uint16_t spine;
  uint16_t progressQ;
};
size_t retain(std::vector<Record>& records, const std::vector<Ref>& keep);

struct Change {
  std::string datetime;
  std::string pos;
  std::string chapter;
};

// The first request for a book. `sidecar` is "new", "known" or "" (leave the field out: a server older than BookOrbit
// 3.5 rejects it). This firmware never sends its key list and always says keysComplete=false: the server then skips
// deletion processing, so a bookmark deleted here is never deleted there by accident.
std::string buildExchangeBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                              const std::string& documentHash, const std::string& sidecar,
                              const std::vector<Change>& changes);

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
