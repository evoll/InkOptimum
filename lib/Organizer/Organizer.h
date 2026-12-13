#pragma once

#include <ArduinoJson.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Reader organizer (docs/API_V1.md 4.5): notes, lists (to-do / shopping) and notes on dates.
//
// Storage is one small JSON file per object so a note of 4000 bytes or a list of 100 items is read and written alone,
// never the whole collection (the ESP32-C3 cannot hold all of them in RAM):
//   /.organizer/meta.json                       {"nextId":n,"revs":{"notes":..,"lists":..,"events":..}}
//   /.organizer/notes/<id>.json                 id = 8 hex digits
//   /.organizer/lists/<id>.json
//   /.organizer/events/<YYYY-MM-DD>_<id>.json   the date in the name gives date order without opening any file
// The counters in meta.json are written BEFORE the object file, so after a power loss ids and revisions can only have
// jumped forward, never back. Both the reader apps and the companion API go through Store.
namespace organizer {

enum class Coll { Notes = 0, Lists = 1, Events = 2 };
constexpr int kCollCount = 3;

constexpr size_t kMaxNotes = 64;
constexpr size_t kMaxLists = 32;
constexpr size_t kMaxEvents = 500;
constexpr size_t kMaxItems = 100;
constexpr size_t kTitleMax = 48;  // note title and list name, bytes
constexpr size_t kNoteTextMax = 4000;
constexpr size_t kItemTextMax = 120;
constexpr size_t kEventTextMax = 300;
constexpr size_t kMaxObjectFile = 64 * 1024;

const char* collName(Coll c);
bool collFromName(const char* name, Coll& out);
size_t collLimit(Coll c);

enum class Status { Ok, BadRequest, NotFound, Conflict, LimitReached, IoError };

struct Item {
  uint32_t id = 0;  // 0 = not assigned yet
  std::string text;
  bool done = false;
};

// One struct for the three kinds; Coll says which fields are meaningful.
struct Object {
  uint32_t id = 0;  // 0 = new
  uint32_t rev = 0;
  std::string title;  // notes: title, lists: name
  std::string text;   // notes: text, events: text
  std::string kind;   // lists: "todo" | "shopping"
  std::string date;   // events: YYYY-MM-DD
  bool done = false;  // events
  std::vector<Item> items;  // lists
  uint32_t nextItem = 1;    // lists: item id counter, stored in the file, never sent to clients
};

// Light summary kept in RAM for every object so list screens never open the files.
struct Entry {
  uint32_t id = 0;
  uint32_t rev = 0;
  std::string label;  // notes: title, lists: name
  std::string date;   // events
  std::string kind;   // lists
  uint16_t done = 0;  // lists: done items
  uint16_t total = 0; // lists: all items
};

class FileIo {
 public:
  virtual ~FileIo() = default;
  virtual bool exists(const std::string& path) = 0;
  virtual bool readAll(const std::string& path, std::string& out, size_t maxBytes) = 0;
  virtual bool writeAtomic(const std::string& path, const std::string& data) = 0;
  virtual bool remove(const std::string& path) = 0;
  virtual bool rename(const std::string& from, const std::string& to) = 0;
  virtual bool makeDir(const std::string& path) = 0;
  virtual bool listDir(const std::string& dir, std::vector<std::string>& names) = 0;
};

std::string idToHex(uint32_t id);
bool hexToId(const std::string& hex, uint32_t& id);  // exactly 8 hex digits, non-zero
bool validDate(const std::string& s);                // real calendar date, YYYY-MM-DD
bool validUtf8(const std::string& s);

// JSON. `internal` adds the item counter (file format); API output leaves it out.
void toJson(Coll c, const Object& o, JsonObject out, bool internal = false);
// Validates fields (not id/rev) and fills `out`. Returns BadRequest with `err` set, or Ok.
Status fromJson(Coll c, JsonObjectConst in, Object& out, std::string& err);

class Store {
 public:
  explicit Store(FileIo& io) : io_(io) {}

  bool load();  // reads meta and scans the folders; safe to call again to resync with the card
  bool loaded() const { return loaded_; }

  uint32_t collectionRev(Coll c) const { return revs_[static_cast<int>(c)]; }
  size_t count(Coll c) const { return index_[static_cast<int>(c)].size(); }
  const std::vector<Entry>& entries(Coll c) const { return index_[static_cast<int>(c)]; }  // creation order; events by date

  struct Page {
    std::vector<uint32_t> ids;
    bool more = false;
    size_t nextOffset = 0;
  };
  // from/to (inclusive, "" = open) only apply to events.
  Page page(Coll c, size_t offset, size_t limit, const std::string& from = "", const std::string& to = "") const;

  Status read(Coll c, uint32_t id, Object& out);
  // New object: assigns id and rev. LimitReached when the collection is full.
  Status create(Coll c, Object& obj);
  // Replace by id. baseRev 0 skips the revision check (reader apps); otherwise a mismatch gives Conflict and `current`.
  Status update(Coll c, Object& obj, uint32_t baseRev, Object* current = nullptr);
  Status remove(Coll c, uint32_t id, bool& existed);

 private:
  std::string dir(Coll c) const;
  std::string pathFor(Coll c, const Entry& e) const;
  std::string pathFor(Coll c, uint32_t id, const std::string& date) const;
  bool saveMeta();
  bool writeObject(Coll c, const Object& o, const std::string& path);
  Entry makeEntry(Coll c, const Object& o) const;
  Entry* find(Coll c, uint32_t id);
  void insertEntry(Coll c, const Entry& e);
  bool scanDir(Coll c);
  static bool lessEvent(const Entry& a, const Entry& b);

  FileIo& io_;
  bool loaded_ = false;
  uint32_t nextId_ = 1;
  uint32_t revs_[kCollCount] = {0, 0, 0};
  std::vector<Entry> index_[kCollCount];
};

}  // namespace organizer
