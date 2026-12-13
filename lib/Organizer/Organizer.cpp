#include "Organizer.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace organizer {

namespace {
const char* const kRoot = "/.organizer";
const char* const kMeta = "/.organizer/meta.json";
}  // namespace

const char* collName(const Coll c) {
  switch (c) {
    case Coll::Notes: return "notes";
    case Coll::Lists: return "lists";
    default: return "events";
  }
}

bool collFromName(const char* name, Coll& out) {
  if (!name) return false;
  for (int i = 0; i < kCollCount; ++i) {
    if (strcmp(name, collName(static_cast<Coll>(i))) == 0) {
      out = static_cast<Coll>(i);
      return true;
    }
  }
  return false;
}

size_t collLimit(const Coll c) {
  switch (c) {
    case Coll::Notes: return kMaxNotes;
    case Coll::Lists: return kMaxLists;
    default: return kMaxEvents;
  }
}

std::string idToHex(const uint32_t id) {
  char buf[9];
  snprintf(buf, sizeof(buf), "%08x", static_cast<unsigned>(id));
  return buf;
}

bool hexToId(const std::string& hex, uint32_t& id) {
  if (hex.size() != 8) return false;
  uint32_t v = 0;
  for (const char ch : hex) {
    v <<= 4;
    if (ch >= '0' && ch <= '9') v |= static_cast<uint32_t>(ch - '0');
    else if (ch >= 'a' && ch <= 'f') v |= static_cast<uint32_t>(ch - 'a' + 10);
    else if (ch >= 'A' && ch <= 'F') v |= static_cast<uint32_t>(ch - 'A' + 10);
    else return false;
  }
  if (v == 0) return false;
  id = v;
  return true;
}

bool validDate(const std::string& s) {
  if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
  for (size_t i = 0; i < s.size(); ++i) {
    if (i == 4 || i == 7) continue;
    if (s[i] < '0' || s[i] > '9') return false;
  }
  const int y = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
  const int m = (s[5] - '0') * 10 + (s[6] - '0');
  const int d = (s[8] - '0') * 10 + (s[9] - '0');
  if (y < 1 || m < 1 || m > 12 || d < 1) return false;
  static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int maxDay = days[m - 1];
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) maxDay = 29;
  return d <= maxDay;
}

bool validUtf8(const std::string& s) {
  const size_t n = s.size();
  size_t i = 0;
  while (i < n) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c == 0) return false;
    if (c < 0x80) {
      ++i;
      continue;
    }
    size_t len;
    uint32_t cp;
    if (c >= 0xC2 && c <= 0xDF) {
      len = 2;
      cp = c & 0x1F;
    } else if (c >= 0xE0 && c <= 0xEF) {
      len = 3;
      cp = c & 0x0F;
    } else if (c >= 0xF0 && c <= 0xF4) {
      len = 4;
      cp = c & 0x07;
    } else {
      return false;
    }
    if (i + len > n) return false;
    for (size_t k = 1; k < len; ++k) {
      const unsigned char cc = static_cast<unsigned char>(s[i + k]);
      if ((cc & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (cc & 0x3F);
    }
    if ((len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp <= 0xDFFF)) {
      return false;
    }
    i += len;
  }
  return true;
}

// ---- JSON ------------------------------------------------------------------------------------------------------------
void toJson(const Coll c, const Object& o, JsonObject out, const bool internal) {
  out["id"] = idToHex(o.id);
  out["rev"] = o.rev;
  switch (c) {
    case Coll::Notes:
      out["title"] = o.title;
      out["text"] = o.text;
      break;
    case Coll::Lists: {
      out["name"] = o.title;
      out["kind"] = o.kind;
      JsonArray items = out["items"].to<JsonArray>();
      for (const auto& it : o.items) {
        JsonObject j = items.add<JsonObject>();
        j["id"] = idToHex(it.id);
        j["text"] = it.text;
        j["done"] = it.done;
      }
      if (internal) out["nx"] = o.nextItem;
      break;
    }
    default:
      out["date"] = o.date;
      out["text"] = o.text;
      out["done"] = o.done;
      break;
  }
}

namespace {
Status bad(std::string& err, const char* msg) {
  err = msg;
  return Status::BadRequest;
}

// A string field: absent -> `def` when optional, wrong type or too long -> error.
Status readString(JsonObjectConst in, const char* key, const size_t maxBytes, const bool required, const bool nonEmpty,
                  std::string& out, std::string& err) {
  JsonVariantConst v = in[key];
  if (v.isNull()) {
    if (required) return bad(err, "missing field");
    out.clear();
    return Status::Ok;
  }
  if (!v.is<const char*>()) return bad(err, "field must be a string");
  out = v.as<const char*>();
  if (out.size() > maxBytes) return bad(err, "text too long");
  if (nonEmpty && out.empty()) return bad(err, "field is empty");
  if (!validUtf8(out)) return bad(err, "invalid UTF-8");
  return Status::Ok;
}
}  // namespace

Status fromJson(const Coll c, JsonObjectConst in, Object& out, std::string& err) {
  Object o;
  Status st = Status::Ok;
  switch (c) {
    case Coll::Notes:
      if ((st = readString(in, "title", kTitleMax, true, true, o.title, err)) != Status::Ok) return st;
      if ((st = readString(in, "text", kNoteTextMax, false, false, o.text, err)) != Status::Ok) return st;
      break;
    case Coll::Lists: {
      if ((st = readString(in, "name", kTitleMax, true, true, o.title, err)) != Status::Ok) return st;
      if (!in["kind"].isNull()) {
        if (!in["kind"].is<const char*>()) return bad(err, "kind must be a string");
        o.kind = in["kind"].as<const char*>();
        if (o.kind != "todo" && o.kind != "shopping") return bad(err, "kind must be todo or shopping");
      } else {
        o.kind = "todo";
      }
      if (!in["items"].isNull()) {
        if (!in["items"].is<JsonArrayConst>()) return bad(err, "items must be an array");
        JsonArrayConst items = in["items"].as<JsonArrayConst>();
        if (items.size() > kMaxItems) return bad(err, "too many items");
        for (JsonVariantConst jv : items) {
          if (!jv.is<JsonObjectConst>()) return bad(err, "item must be an object");
          JsonObjectConst ji = jv.as<JsonObjectConst>();
          Item it;
          if ((st = readString(ji, "text", kItemTextMax, true, true, it.text, err)) != Status::Ok) return st;
          if (!ji["done"].isNull()) {
            if (!ji["done"].is<bool>()) return bad(err, "done must be a boolean");
            it.done = ji["done"].as<bool>();
          }
          if (!ji["id"].isNull()) {
            if (!ji["id"].is<const char*>() || !hexToId(ji["id"].as<const char*>(), it.id)) {
              return bad(err, "bad item id");
            }
            for (const auto& other : o.items) {
              if (other.id == it.id) return bad(err, "duplicate item id");
            }
          }
          o.items.push_back(std::move(it));
        }
      }
      break;
    }
    default: {
      if ((st = readString(in, "date", 10, true, true, o.date, err)) != Status::Ok) return st;
      if (!validDate(o.date)) return bad(err, "date must be a real YYYY-MM-DD date");
      if ((st = readString(in, "text", kEventTextMax, true, true, o.text, err)) != Status::Ok) return st;
      if (!in["done"].isNull()) {
        if (!in["done"].is<bool>()) return bad(err, "done must be a boolean");
        o.done = in["done"].as<bool>();
      }
      break;
    }
  }
  out = std::move(o);
  return Status::Ok;
}

// ---- Store ---------------------------------------------------------------------------------------------------------
std::string Store::dir(const Coll c) const { return std::string(kRoot) + "/" + collName(c); }

std::string Store::pathFor(const Coll c, const uint32_t id, const std::string& date) const {
  if (c == Coll::Events) return dir(c) + "/" + date + "_" + idToHex(id) + ".json";
  return dir(c) + "/" + idToHex(id) + ".json";
}

std::string Store::pathFor(const Coll c, const Entry& e) const { return pathFor(c, e.id, e.date); }

bool Store::lessEvent(const Entry& a, const Entry& b) {
  if (a.date != b.date) return a.date < b.date;
  return a.id < b.id;
}

Entry Store::makeEntry(const Coll c, const Object& o) const {
  Entry e;
  e.id = o.id;
  e.rev = o.rev;
  if (c == Coll::Events) {
    e.date = o.date;
  } else {
    e.label = o.title;
  }
  if (c == Coll::Lists) {
    e.kind = o.kind;
    e.total = static_cast<uint16_t>(o.items.size());
    for (const auto& it : o.items) {
      if (it.done) ++e.done;
    }
  }
  return e;
}

Entry* Store::find(const Coll c, const uint32_t id) {
  for (auto& e : index_[static_cast<int>(c)]) {
    if (e.id == id) return &e;
  }
  return nullptr;
}

void Store::insertEntry(const Coll c, const Entry& e) {
  auto& v = index_[static_cast<int>(c)];
  if (c == Coll::Events) {
    v.insert(std::upper_bound(v.begin(), v.end(), e, lessEvent), e);
  } else {
    v.insert(std::upper_bound(v.begin(), v.end(), e, [](const Entry& a, const Entry& b) { return a.id < b.id; }), e);
  }
}

bool Store::saveMeta() {
  JsonDocument doc;
  doc["nextId"] = nextId_;
  doc["revs"]["notes"] = revs_[0];
  doc["revs"]["lists"] = revs_[1];
  doc["revs"]["events"] = revs_[2];
  std::string out;
  serializeJson(doc, out);
  return io_.writeAtomic(kMeta, out);
}

bool Store::writeObject(const Coll c, const Object& o, const std::string& path) {
  (void)c;
  JsonDocument doc;
  toJson(c, o, doc.to<JsonObject>(), true);
  std::string out;
  serializeJson(doc, out);
  return io_.writeAtomic(path, out);
}

bool Store::scanDir(const Coll c) {
  const std::string d = dir(c);
  io_.makeDir(d);
  std::vector<std::string> names;
  if (!io_.listDir(d, names)) return false;

  // Recover from an interrupted atomic replace: a "<file>.old" without its "<file>" is the last good copy.
  for (const auto& n : names) {
    if (n.size() > 9 && n.compare(n.size() - 9, 9, ".json.old") == 0) {
      const std::string base = d + "/" + n.substr(0, n.size() - 4);
      if (!io_.exists(base)) io_.rename(d + "/" + n, base);
      else io_.remove(d + "/" + n);
    } else if (n.size() > 4 && n.compare(n.size() - 4, 4, ".tmp") == 0) {
      io_.remove(d + "/" + n);
    }
  }
  names.clear();
  if (!io_.listDir(d, names)) return false;

  auto& v = index_[static_cast<int>(c)];
  v.clear();
  for (const auto& n : names) {
    if (n.size() < 5 || n.compare(n.size() - 5, 5, ".json") != 0) continue;
    std::string stem = n.substr(0, n.size() - 5);
    std::string date;
    if (c == Coll::Events) {
      if (stem.size() != 19 || stem[10] != '_') continue;
      date = stem.substr(0, 10);
      if (!validDate(date)) continue;
      stem = stem.substr(11);
    }
    uint32_t id = 0;
    if (!hexToId(stem, id)) continue;

    std::string raw;
    if (!io_.readAll(d + "/" + n, raw, kMaxObjectFile)) continue;
    JsonDocument filter;
    filter["rev"] = true;
    filter["title"] = true;
    filter["name"] = true;
    filter["kind"] = true;
    filter["items"][0]["done"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, raw, DeserializationOption::Filter(filter)) != DeserializationError::Ok) continue;

    Entry e;
    e.id = id;
    e.date = date;
    e.rev = doc["rev"] | 1u;
    if (c == Coll::Notes) e.label = doc["title"] | "";
    if (c == Coll::Lists) {
      e.label = doc["name"] | "";
      e.kind = doc["kind"] | "todo";
      for (JsonVariant it : doc["items"].as<JsonArray>()) {
        ++e.total;
        if (it["done"] | false) ++e.done;
      }
    }
    // A leftover from an interrupted date change leaves two files for one id: keep the newer revision.
    bool dup = false;
    for (auto& other : v) {
      if (other.id != id) continue;
      dup = true;
      if (e.rev > other.rev) {
        io_.remove(pathFor(c, other));
        other = e;
      } else {
        io_.remove(d + "/" + n);
      }
      break;
    }
    if (!dup) v.push_back(e);
  }
  if (c == Coll::Events) {
    std::sort(v.begin(), v.end(), lessEvent);
  } else {
    std::sort(v.begin(), v.end(), [](const Entry& a, const Entry& b) { return a.id < b.id; });
  }
  return true;
}

bool Store::load() {
  io_.makeDir(kRoot);
  uint32_t metaNext = 1;
  uint32_t metaRevs[kCollCount] = {0, 0, 0};
  bool haveMeta = false;
  std::string raw;
  if (io_.readAll(kMeta, raw, 4096)) {
    JsonDocument doc;
    if (deserializeJson(doc, raw) == DeserializationError::Ok) {
      haveMeta = true;
      metaNext = doc["nextId"] | 1u;
      metaRevs[0] = doc["revs"]["notes"] | 0u;
      metaRevs[1] = doc["revs"]["lists"] | 0u;
      metaRevs[2] = doc["revs"]["events"] | 0u;
    }
  }

  uint32_t maxId = 0;
  for (int i = 0; i < kCollCount; ++i) {
    if (!scanDir(static_cast<Coll>(i))) {
      loaded_ = false;
      return false;
    }
    uint32_t sumRev = 0;
    for (const auto& e : index_[i]) {
      maxId = std::max(maxId, e.id);
      sumRev += e.rev;
    }
    // Without a readable meta file the best lower bound is the number of changes the surviving objects have seen.
    revs_[i] = haveMeta ? metaRevs[i] : sumRev;
  }
  nextId_ = std::max(metaNext, maxId + 1);
  if (nextId_ == 0) nextId_ = 1;
  loaded_ = true;
  if (!haveMeta) saveMeta();
  return true;
}

Store::Page Store::page(const Coll c, const size_t offset, const size_t limit, const std::string& from,
                        const std::string& to) const {
  Page p;
  const auto& v = index_[static_cast<int>(c)];
  size_t seen = 0;
  size_t taken = 0;
  p.nextOffset = offset;
  for (const auto& e : v) {
    if (c == Coll::Events) {
      if (!from.empty() && e.date < from) continue;
      if (!to.empty() && e.date > to) continue;
    }
    if (seen++ < offset) continue;
    if (taken == limit) {
      p.more = true;
      break;
    }
    p.ids.push_back(e.id);
    ++taken;
    p.nextOffset = offset + taken;
  }
  return p;
}

Status Store::read(const Coll c, const uint32_t id, Object& out) {
  const Entry* e = find(c, id);
  if (!e) return Status::NotFound;
  std::string raw;
  if (!io_.readAll(pathFor(c, *e), raw, kMaxObjectFile)) return Status::IoError;
  JsonDocument doc;
  if (deserializeJson(doc, raw) != DeserializationError::Ok) return Status::IoError;

  Object o;
  o.id = id;
  o.rev = doc["rev"] | 1u;
  switch (c) {
    case Coll::Notes:
      o.title = doc["title"] | "";
      o.text = doc["text"] | "";
      break;
    case Coll::Lists:
      o.title = doc["name"] | "";
      o.kind = doc["kind"] | "todo";
      o.nextItem = doc["nx"] | 1u;
      for (JsonVariant it : doc["items"].as<JsonArray>()) {
        Item item;
        uint32_t iid = 0;
        if (!hexToId(it["id"] | "", iid)) continue;
        item.id = iid;
        item.text = it["text"] | "";
        item.done = it["done"] | false;
        o.items.push_back(std::move(item));
        if (iid >= o.nextItem) o.nextItem = iid + 1;
      }
      break;
    default:
      o.date = doc["date"] | e->date.c_str();
      o.text = doc["text"] | "";
      o.done = doc["done"] | false;
      break;
  }
  out = std::move(o);
  return Status::Ok;
}

namespace {
// Gives every item without an id a fresh one; ids that came from the client must have been issued before
// (below the list's counter), because the counter is what guarantees an id is never handed out twice.
Status assignItemIds(Object& o) {
  for (auto& it : o.items) {
    if (it.id != 0 && it.id >= o.nextItem) return Status::BadRequest;
  }
  for (auto& it : o.items) {
    if (it.id == 0) {
      if (o.nextItem == 0xFFFFFFFFu) return Status::BadRequest;
      it.id = o.nextItem++;
    }
  }
  return Status::Ok;
}
}  // namespace

Status Store::create(const Coll c, Object& obj) {
  if (!loaded_ && !load()) return Status::IoError;
  auto& v = index_[static_cast<int>(c)];
  if (v.size() >= collLimit(c)) return Status::LimitReached;
  if (nextId_ == 0xFFFFFFFFu) return Status::LimitReached;

  Object o = obj;
  o.nextItem = 1;
  if (c == Coll::Lists && assignItemIds(o) != Status::Ok) return Status::BadRequest;
  o.id = nextId_;
  o.rev = 1;

  ++nextId_;
  ++revs_[static_cast<int>(c)];
  if (!saveMeta()) return Status::IoError;
  io_.makeDir(dir(c));
  if (!writeObject(c, o, pathFor(c, o.id, o.date))) return Status::IoError;
  insertEntry(c, makeEntry(c, o));
  obj = std::move(o);
  return Status::Ok;
}

Status Store::update(const Coll c, Object& obj, const uint32_t baseRev, Object* current) {
  if (!loaded_ && !load()) return Status::IoError;
  Object cur;
  Status st = read(c, obj.id, cur);
  if (st != Status::Ok) return st;
  if (baseRev != 0 && cur.rev != baseRev) {
    if (current) *current = std::move(cur);
    return Status::Conflict;
  }

  Object o = obj;
  o.rev = cur.rev + 1;
  o.nextItem = cur.nextItem;
  if (c == Coll::Lists && assignItemIds(o) != Status::Ok) return Status::BadRequest;

  ++revs_[static_cast<int>(c)];
  if (!saveMeta()) return Status::IoError;

  Entry* e = find(c, o.id);
  const std::string oldPath = pathFor(c, *e);
  const std::string newPath = pathFor(c, o.id, o.date);
  if (!writeObject(c, o, newPath)) return Status::IoError;
  if (newPath != oldPath) io_.remove(oldPath);  // event moved to another day

  auto& v = index_[static_cast<int>(c)];
  const Entry fresh = makeEntry(c, o);
  if (c == Coll::Events && fresh.date != e->date) {
    v.erase(v.begin() + (e - v.data()));
    insertEntry(c, fresh);
  } else {
    *e = fresh;
  }
  obj = std::move(o);
  return Status::Ok;
}

Status Store::remove(const Coll c, const uint32_t id, bool& existed) {
  existed = false;
  if (!loaded_ && !load()) return Status::IoError;
  Entry* e = find(c, id);
  if (!e) return Status::Ok;
  existed = true;
  ++revs_[static_cast<int>(c)];
  if (!saveMeta()) return Status::IoError;
  if (!io_.remove(pathFor(c, *e))) return Status::IoError;
  auto& v = index_[static_cast<int>(c)];
  v.erase(v.begin() + (e - v.data()));
  return Status::Ok;
}

}  // namespace organizer
