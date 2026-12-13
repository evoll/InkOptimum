#include <gtest/gtest.h>

#include <map>
#include <set>

#include "Organizer.h"

using namespace organizer;

namespace {
// In-memory card. Directories are implicit; "makeDir" only records them.
class MemIo : public FileIo {
 public:
  std::map<std::string, std::string> files;
  bool failWrites = false;

  bool exists(const std::string& p) override { return files.count(p) != 0; }
  bool readAll(const std::string& p, std::string& out, size_t maxBytes) override {
    auto it = files.find(p);
    if (it == files.end() || it->second.size() > maxBytes) return false;
    out = it->second;
    return true;
  }
  bool writeAtomic(const std::string& p, const std::string& d) override {
    if (failWrites) return false;
    files[p] = d;
    return true;
  }
  bool remove(const std::string& p) override { return files.erase(p) != 0; }
  bool rename(const std::string& a, const std::string& b) override {
    auto it = files.find(a);
    if (it == files.end()) return false;
    files[b] = it->second;
    files.erase(a);
    return true;
  }
  bool makeDir(const std::string&) override { return true; }
  bool listDir(const std::string& dir, std::vector<std::string>& names) override {
    const std::string prefix = dir + "/";
    for (const auto& kv : files) {
      if (kv.first.compare(0, prefix.size(), prefix) == 0 && kv.first.find('/', prefix.size()) == std::string::npos) {
        names.push_back(kv.first.substr(prefix.size()));
      }
    }
    return true;
  }
};

Object note(const std::string& title, const std::string& text = "") {
  Object o;
  o.title = title;
  o.text = text;
  return o;
}

Object list(const std::string& name, std::initializer_list<const char*> items) {
  Object o;
  o.title = name;
  o.kind = "todo";
  for (const char* t : items) {
    Item it;
    it.text = t;
    o.items.push_back(it);
  }
  return o;
}

Object event(const std::string& date, const std::string& text) {
  Object o;
  o.date = date;
  o.text = text;
  return o;
}
}  // namespace

TEST(OrganizerValidation, Dates) {
  EXPECT_TRUE(validDate("2026-12-10"));
  EXPECT_TRUE(validDate("2024-02-29"));
  EXPECT_FALSE(validDate("2026-02-29"));
  EXPECT_FALSE(validDate("1900-02-29"));
  EXPECT_TRUE(validDate("2000-02-29"));
  EXPECT_FALSE(validDate("2026-13-01"));
  EXPECT_FALSE(validDate("2026-00-10"));
  EXPECT_FALSE(validDate("2026-04-31"));
  EXPECT_FALSE(validDate("2026-1-1"));
  EXPECT_FALSE(validDate("2026/12/10"));
  EXPECT_FALSE(validDate("20261210"));
  EXPECT_FALSE(validDate(""));
}

TEST(OrganizerValidation, IdsAndUtf8) {
  uint32_t id = 0;
  EXPECT_TRUE(hexToId("0000002a", id));
  EXPECT_EQ(id, 42u);
  EXPECT_EQ(idToHex(42), "0000002a");
  EXPECT_FALSE(hexToId("2a", id));
  EXPECT_FALSE(hexToId("0000000g", id));
  EXPECT_FALSE(hexToId("00000000", id));
  EXPECT_TRUE(validUtf8("Привет 🙂\n"));
  EXPECT_FALSE(validUtf8(std::string("ab\xC3", 3)));
  EXPECT_FALSE(validUtf8("\xC0\xAF"));
  EXPECT_FALSE(validUtf8(std::string("a\0b", 3)));
}

TEST(OrganizerJson, RejectsBadFields) {
  Object o;
  std::string err;
  auto parse = [&](Coll c, const char* json) {
    JsonDocument d;
    EXPECT_EQ(deserializeJson(d, json), DeserializationError::Ok);
    return fromJson(c, d.as<JsonObjectConst>(), o, err);
  };
  EXPECT_EQ(parse(Coll::Notes, R"({"title":"a","text":"b"})"), Status::Ok);
  EXPECT_EQ(parse(Coll::Notes, R"({"text":"b"})"), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Notes, R"({"title":"","text":"b"})"), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Notes, R"({"title":5})"), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Notes, std::string("{\"title\":\"" + std::string(49, 'a') + "\"}").c_str()), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Notes, std::string("{\"title\":\"" + std::string(48, 'a') + "\"}").c_str()), Status::Ok);
  // Limits are bytes, not characters: 25 Cyrillic letters are 50 bytes.
  EXPECT_EQ(parse(Coll::Notes, std::string("{\"title\":\"" + std::string(25 * 2 / 2, 'x') + "\"}").c_str()), Status::Ok);
  std::string cyr = "{\"title\":\"";
  for (int i = 0; i < 25; ++i) cyr += "Ж";
  cyr += "\"}";
  EXPECT_EQ(parse(Coll::Notes, cyr.c_str()), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Lists, R"({"name":"x","kind":"weird"})"), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Lists, R"({"name":"x","items":[{"text":""}]})"), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Lists, R"({"name":"x","items":[{"text":"a","id":"zz"}]})"), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Lists, R"({"name":"x","items":[{"text":"a","id":"00000001"},{"text":"b","id":"00000001"}]})"),
            Status::BadRequest);
  EXPECT_EQ(parse(Coll::Events, R"({"date":"2026-02-30","text":"x"})"), Status::BadRequest);
  EXPECT_EQ(parse(Coll::Events, R"({"date":"2026-02-28","text":"x"})"), Status::Ok);
  EXPECT_FALSE(o.done);
  EXPECT_EQ(parse(Coll::Events, R"({"date":"2026-02-28","text":"x","done":"yes"})"), Status::BadRequest);
}

TEST(OrganizerStore, CreateReadAndRevs) {
  MemIo io;
  Store s(io);
  ASSERT_TRUE(s.load());
  EXPECT_EQ(s.collectionRev(Coll::Notes), 0u);
  Object n = note("Идея 🙂", "строка 1\nстрока 2\t\"кавычки\" \\");
  ASSERT_EQ(s.create(Coll::Notes, n), Status::Ok);
  EXPECT_EQ(n.id, 1u);
  EXPECT_EQ(n.rev, 1u);
  EXPECT_EQ(s.collectionRev(Coll::Notes), 1u);
  Object back;
  ASSERT_EQ(s.read(Coll::Notes, n.id, back), Status::Ok);
  EXPECT_EQ(back.title, "Идея 🙂");
  EXPECT_EQ(back.text, "строка 1\nстрока 2\t\"кавычки\" \\");

  back.text = "new";
  ASSERT_EQ(s.update(Coll::Notes, back, 1), Status::Ok);
  EXPECT_EQ(back.rev, 2u);
  EXPECT_EQ(s.collectionRev(Coll::Notes), 2u);
  EXPECT_EQ(s.entries(Coll::Notes)[0].label, "Идея 🙂");
}

TEST(OrganizerStore, ConflictReturnsCurrent) {
  MemIo io;
  Store s(io);
  Object n = note("a", "one");
  ASSERT_EQ(s.create(Coll::Notes, n), Status::Ok);
  Object mine = n;
  mine.text = "from app";
  Object reader = n;
  reader.text = "from reader";
  ASSERT_EQ(s.update(Coll::Notes, reader, 0), Status::Ok);  // reader edit, rev 2

  Object current;
  EXPECT_EQ(s.update(Coll::Notes, mine, 1, &current), Status::Conflict);
  EXPECT_EQ(current.rev, 2u);
  EXPECT_EQ(current.text, "from reader");
  Object stored;
  s.read(Coll::Notes, n.id, stored);
  EXPECT_EQ(stored.text, "from reader");  // the conflicting write changed nothing
  EXPECT_EQ(stored.rev, 2u);
}

TEST(OrganizerStore, UnknownIdAndDelete) {
  MemIo io;
  Store s(io);
  Object ghost = note("x");
  ghost.id = 77;
  EXPECT_EQ(s.update(Coll::Notes, ghost, 1), Status::NotFound);

  Object a = note("a");
  ASSERT_EQ(s.create(Coll::Notes, a), Status::Ok);
  const uint32_t revBefore = s.collectionRev(Coll::Notes);
  bool existed = true;
  ASSERT_EQ(s.remove(Coll::Notes, 999, existed), Status::Ok);
  EXPECT_FALSE(existed);
  EXPECT_EQ(s.collectionRev(Coll::Notes), revBefore);  // nothing deleted, nothing bumped
  ASSERT_EQ(s.remove(Coll::Notes, a.id, existed), Status::Ok);
  EXPECT_TRUE(existed);
  EXPECT_EQ(s.collectionRev(Coll::Notes), revBefore + 1);
  EXPECT_EQ(s.count(Coll::Notes), 0u);
  EXPECT_EQ(s.update(Coll::Notes, a, 1), Status::NotFound);
}

TEST(OrganizerStore, IdsNeverReusedEvenAcrossReboot) {
  MemIo io;
  uint32_t first = 0;
  {
    Store s(io);
    Object a = note("a");
    s.create(Coll::Notes, a);
    first = a.id;
    bool e;
    s.remove(Coll::Notes, a.id, e);
  }
  Store s2(io);
  ASSERT_TRUE(s2.load());
  Object b = note("b");
  ASSERT_EQ(s2.create(Coll::Notes, b), Status::Ok);
  EXPECT_GT(b.id, first);
  Object c = event("2026-01-01", "x");
  ASSERT_EQ(s2.create(Coll::Events, c), Status::Ok);
  EXPECT_GT(c.id, b.id);  // one counter for all collections
}

TEST(OrganizerStore, RevsNeverDecreaseAfterReload) {
  MemIo io;
  uint32_t objRev = 0, collRev = 0;
  {
    Store s(io);
    Object a = list("L", {"x"});
    s.create(Coll::Lists, a);
    Object b = list("M", {});
    s.create(Coll::Lists, b);
    bool e;
    s.remove(Coll::Lists, b.id, e);  // collection rev goes up on delete too
    a.items[0].done = true;
    s.update(Coll::Lists, a, 0);
    objRev = a.rev;
    collRev = s.collectionRev(Coll::Lists);
  }
  Store s2(io);
  ASSERT_TRUE(s2.load());
  EXPECT_EQ(s2.collectionRev(Coll::Lists), collRev);
  Object back;
  ASSERT_EQ(s2.read(Coll::Lists, s2.entries(Coll::Lists)[0].id, back), Status::Ok);
  EXPECT_EQ(back.rev, objRev);
  EXPECT_EQ(s2.entries(Coll::Lists)[0].done, 1);
  EXPECT_EQ(s2.entries(Coll::Lists)[0].total, 1);
}

TEST(OrganizerStore, CrashBetweenMetaAndObjectOnlyMovesRevsForward) {
  // The object file cannot be written (power loss right after meta.json): the counters moved forward, nothing else.
  class ObjectsFail : public MemIo {
   public:
    bool writeAtomic(const std::string& p, const std::string& d) override {
      if (p.find("/notes/") != std::string::npos) return false;
      return MemIo::writeAtomic(p, d);
    }
  } io;
  Store s(io);
  Object b = note("b");
  EXPECT_EQ(s.create(Coll::Notes, b), Status::IoError);
  EXPECT_EQ(s.count(Coll::Notes), 0u);
  EXPECT_EQ(s.collectionRev(Coll::Notes), 1u);

  Store s2(io);
  ASSERT_TRUE(s2.load());
  EXPECT_EQ(s2.collectionRev(Coll::Notes), 1u);  // not back to 0
  Object c = note("c");
  io.files.clear();
  EXPECT_EQ(s2.create(Coll::Notes, c), Status::IoError);
  EXPECT_EQ(s2.collectionRev(Coll::Notes), 2u);
}

TEST(OrganizerStore, Limits) {
  MemIo io;
  Store s(io);
  for (size_t i = 0; i < kMaxNotes; ++i) {
    Object n = note("n" + std::to_string(i));
    ASSERT_EQ(s.create(Coll::Notes, n), Status::Ok) << i;
  }
  Object extra = note("one too many");
  EXPECT_EQ(s.create(Coll::Notes, extra), Status::LimitReached);
  EXPECT_EQ(s.count(Coll::Notes), kMaxNotes);
  for (size_t i = 0; i < kMaxLists; ++i) {
    Object l = list("l", {});
    ASSERT_EQ(s.create(Coll::Lists, l), Status::Ok);
  }
  Object l = list("l", {});
  EXPECT_EQ(s.create(Coll::Lists, l), Status::LimitReached);
}

TEST(OrganizerStore, ListItemIds) {
  MemIo io;
  Store s(io);
  Object l = list("Покупки", {"Молоко", "Хлеб"});
  ASSERT_EQ(s.create(Coll::Lists, l), Status::Ok);
  ASSERT_EQ(l.items.size(), 2u);
  EXPECT_NE(l.items[0].id, 0u);
  EXPECT_NE(l.items[0].id, l.items[1].id);

  // Existing ids are kept, a new item gets a new id, a deleted item's id is not reused.
  Object edit = l;
  const uint32_t gone = edit.items[1].id;
  edit.items.pop_back();
  Item fresh;
  fresh.text = "Сыр";
  edit.items.push_back(fresh);
  ASSERT_EQ(s.update(Coll::Lists, edit, l.rev), Status::Ok);
  EXPECT_EQ(edit.items[0].id, l.items[0].id);
  EXPECT_NE(edit.items[1].id, gone);
  EXPECT_NE(edit.items[1].id, edit.items[0].id);

  // A deleted item sent back by an app that still has it keeps its (issued) id.
  Object revive = edit;
  Item old;
  old.id = gone;
  old.text = "Хлеб";
  revive.items.push_back(old);
  ASSERT_EQ(s.update(Coll::Lists, revive, edit.rev), Status::Ok);
  EXPECT_EQ(revive.items.back().id, gone);

  // An id that was never issued is refused.
  Object bogus = revive;
  bogus.items[0].id = 0x7fffffff;
  EXPECT_EQ(s.update(Coll::Lists, bogus, revive.rev), Status::BadRequest);

  // The counter survives a reload.
  Store s2(io);
  ASSERT_TRUE(s2.load());
  Object back;
  ASSERT_EQ(s2.read(Coll::Lists, l.id, back), Status::Ok);
  Item another;
  another.text = "Яблоки";
  back.items.push_back(another);
  ASSERT_EQ(s2.update(Coll::Lists, back, 0), Status::Ok);
  std::set<uint32_t> ids;
  for (const auto& it : back.items) ids.insert(it.id);
  EXPECT_EQ(ids.size(), back.items.size());
  for (uint32_t before : {gone}) {
    int hits = 0;
    for (const auto& it : back.items) hits += it.id == before;
    EXPECT_EQ(hits, 1);
  }
}

TEST(OrganizerStore, ToggleOnReaderBumpsRevAndStaleBaseConflicts) {
  MemIo io;
  Store s(io);
  Object l = list("To do", {"a", "b"});
  ASSERT_EQ(s.create(Coll::Lists, l), Status::Ok);
  Object reader;
  ASSERT_EQ(s.read(Coll::Lists, l.id, reader), Status::Ok);
  reader.items[0].done = true;
  ASSERT_EQ(s.update(Coll::Lists, reader, 0), Status::Ok);
  EXPECT_EQ(reader.rev, l.rev + 1);

  Object app = l;
  app.items[1].text = "b!";
  Object current;
  EXPECT_EQ(s.update(Coll::Lists, app, l.rev, &current), Status::Conflict);
  EXPECT_TRUE(current.items[0].done);
}

TEST(OrganizerStore, EventsOrderedByDateThenCreation) {
  MemIo io;
  Store s(io);
  Object e1 = event("2026-12-24", "ёлка");
  Object e2 = event("2026-01-05", "первое");
  Object e3 = event("2026-12-24", "подарки");
  Object e4 = event("2027-01-01", "ny");
  for (Object* e : {&e1, &e2, &e3, &e4}) ASSERT_EQ(s.create(Coll::Events, *e), Status::Ok);

  auto texts = [&](const Store::Page& p) {
    std::string out;
    for (uint32_t id : p.ids) {
      Object o;
      s.read(Coll::Events, id, o);
      out += o.text + ",";
    }
    return out;
  };
  EXPECT_EQ(texts(s.page(Coll::Events, 0, 10)), "первое,ёлка,подарки,ny,");
  EXPECT_EQ(texts(s.page(Coll::Events, 0, 10, "2026-12-24", "2026-12-24")), "ёлка,подарки,");
  EXPECT_EQ(texts(s.page(Coll::Events, 0, 10, "2026-12-25", "")), "ny,");
  EXPECT_EQ(texts(s.page(Coll::Events, 0, 10, "", "2026-01-05")), "первое,");

  // Paging: limit 3 -> more, then the rest.
  auto p1 = s.page(Coll::Events, 0, 3);
  EXPECT_TRUE(p1.more);
  EXPECT_EQ(p1.nextOffset, 3u);
  auto p2 = s.page(Coll::Events, p1.nextOffset, 3);
  EXPECT_FALSE(p2.more);
  EXPECT_EQ(p2.ids.size(), 1u);
  // Filtered paging counts offsets inside the filtered set.
  auto f1 = s.page(Coll::Events, 0, 1, "2026-12-24", "2026-12-24");
  EXPECT_TRUE(f1.more);
  auto f2 = s.page(Coll::Events, f1.nextOffset, 1, "2026-12-24", "2026-12-24");
  EXPECT_FALSE(f2.more);
  EXPECT_EQ(f2.ids.size(), 1u);
}

TEST(OrganizerStore, MovingAnEventToAnotherDayRenamesItsFile) {
  MemIo io;
  Store s(io);
  Object e = event("2026-03-01", "x");
  ASSERT_EQ(s.create(Coll::Events, e), Status::Ok);
  const size_t filesBefore = io.files.size();
  Object moved = e;
  moved.date = "2026-03-09";
  moved.done = true;
  ASSERT_EQ(s.update(Coll::Events, moved, e.rev), Status::Ok);
  EXPECT_EQ(io.files.size(), filesBefore);  // old file removed, new written
  EXPECT_EQ(s.entries(Coll::Events)[0].date, "2026-03-09");

  Store s2(io);
  ASSERT_TRUE(s2.load());
  ASSERT_EQ(s2.count(Coll::Events), 1u);
  Object back;
  ASSERT_EQ(s2.read(Coll::Events, e.id, back), Status::Ok);
  EXPECT_EQ(back.date, "2026-03-09");
  EXPECT_TRUE(back.done);
}

TEST(OrganizerStore, DuplicateFilesFromInterruptedDateChangeKeepNewest) {
  MemIo io;
  Store s(io);
  Object e = event("2026-03-01", "x");
  ASSERT_EQ(s.create(Coll::Events, e), Status::Ok);
  const std::string oldPath = "/.organizer/events/2026-03-01_" + idToHex(e.id) + ".json";
  const std::string oldCopy = io.files[oldPath];
  Object moved = e;
  moved.date = "2026-03-09";
  ASSERT_EQ(s.update(Coll::Events, moved, 0), Status::Ok);
  io.files[oldPath] = oldCopy;  // crash left the old day's file behind

  Store s2(io);
  ASSERT_TRUE(s2.load());
  ASSERT_EQ(s2.count(Coll::Events), 1u);
  EXPECT_EQ(s2.entries(Coll::Events)[0].date, "2026-03-09");
  EXPECT_FALSE(io.exists(oldPath));
}

TEST(OrganizerStore, RecoversOldFileAfterInterruptedReplace) {
  MemIo io;
  uint32_t id;
  {
    Store s(io);
    Object n = note("keep me", "body");
    ASSERT_EQ(s.create(Coll::Notes, n), Status::Ok);
    id = n.id;
  }
  const std::string path = "/.organizer/notes/" + idToHex(id) + ".json";
  io.files[path + ".old"] = io.files[path];
  io.files.erase(path);
  Store s2(io);
  ASSERT_TRUE(s2.load());
  Object back;
  ASSERT_EQ(s2.read(Coll::Notes, id, back), Status::Ok);
  EXPECT_EQ(back.title, "keep me");
}

TEST(OrganizerStore, WriteFailureLeavesStoreConsistent) {
  MemIo io;
  Store s(io);
  Object a = note("a");
  ASSERT_EQ(s.create(Coll::Notes, a), Status::Ok);
  io.failWrites = true;
  Object b = note("b");
  EXPECT_EQ(s.create(Coll::Notes, b), Status::IoError);
  Object edit = a;
  edit.text = "changed";
  EXPECT_EQ(s.update(Coll::Notes, edit, 0), Status::IoError);
  io.failWrites = false;
  Object back;
  ASSERT_EQ(s.read(Coll::Notes, a.id, back), Status::Ok);
  EXPECT_EQ(back.text, "");
  EXPECT_EQ(s.count(Coll::Notes), 1u);
}

TEST(OrganizerJson, RoundTripKeepsNextItemOutOfApiOutput) {
  Object l = list("X", {"a"});
  l.id = 5;
  l.rev = 3;
  l.items[0].id = 1;
  l.nextItem = 9;
  JsonDocument api, file;
  toJson(Coll::Lists, l, api.to<JsonObject>(), false);
  toJson(Coll::Lists, l, file.to<JsonObject>(), true);
  EXPECT_TRUE(api["nx"].isNull());
  EXPECT_EQ(file["nx"].as<int>(), 9);
  EXPECT_STREQ(api["id"], "00000005");
  EXPECT_EQ(api["rev"].as<int>(), 3);
  EXPECT_STREQ(api["items"][0]["id"], "00000001");
}
