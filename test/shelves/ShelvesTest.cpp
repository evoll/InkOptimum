#include <gtest/gtest.h>

#include "Shelves.h"

using namespace shelves;

TEST(Shelves, CreateRejectsEmptyDuplicateAndOverflow) {
  ShelfStore s;
  EXPECT_EQ(s.create("  \t "), -1);
  EXPECT_EQ(s.create("Sci-Fi"), 0);
  EXPECT_EQ(s.create("sci-fi"), -1);
  for (size_t i = 1; i < ShelfStore::kMaxShelves; i++) EXPECT_GE(s.create("s" + std::to_string(i)), 0);
  EXPECT_EQ(s.create("one more"), -1);
}

TEST(Shelves, NameIsCleanedAndCutOnACharacterBoundary) {
  EXPECT_EQ(ShelfStore::cleanName("  a\tb\n "), "ab");
  const std::string cyr(60, 'x');
  EXPECT_EQ(ShelfStore::cleanName(cyr).size(), ShelfStore::kMaxNameBytes);
  std::string ru;
  for (int i = 0; i < 30; i++) ru += "\xD0\x96";  // 2-byte letters, 60 bytes
  const std::string cut = ShelfStore::cleanName(ru);
  EXPECT_LE(cut.size(), ShelfStore::kMaxNameBytes);
  EXPECT_EQ(cut.size() % 2, 0u);
}

TEST(Shelves, BooksAddRemoveContains) {
  ShelfStore s;
  s.create("A");
  EXPECT_TRUE(s.addBook(0, "/Books/x.epub"));
  EXPECT_FALSE(s.addBook(0, "/Books/x.epub"));
  EXPECT_TRUE(s.contains(0, "/Books/x.epub"));
  EXPECT_FALSE(s.addBook(3, "/y"));
  EXPECT_FALSE(s.addBook(0, "bad\npath"));
  EXPECT_TRUE(s.removeBook(0, "/Books/x.epub"));
  EXPECT_FALSE(s.removeBook(0, "/Books/x.epub"));
}

TEST(Shelves, ShelfSizeLimit) {
  ShelfStore s;
  s.create("A");
  for (size_t i = 0; i < ShelfStore::kMaxBooksPerShelf; i++) EXPECT_TRUE(s.addBook(0, "/b" + std::to_string(i)));
  EXPECT_FALSE(s.addBook(0, "/overflow"));
}

TEST(Shelves, RenameAndRemoveShelf) {
  ShelfStore s;
  s.create("A");
  s.create("B");
  EXPECT_FALSE(s.rename(1, "a"));
  EXPECT_TRUE(s.rename(1, "C"));
  EXPECT_EQ(s.shelves()[1].name, "C");
  EXPECT_TRUE(s.removeShelf(0));
  EXPECT_EQ(s.shelves().size(), 1u);
  EXPECT_FALSE(s.removeShelf(5));
}

TEST(Shelves, SerializeLoadRoundTripAndTolerance) {
  ShelfStore s;
  s.create("Читать потом");
  s.addBook(0, "/Books/Война и мир.epub");
  s.create("Work");
  s.addBook(1, "/Books/a.epub");
  s.addBook(1, "/Books/b.epub");
  ShelfStore t;
  t.load("B\torphan before any shelf\n" + s.serialize() + "junk\nX\tzzz\n");
  ASSERT_EQ(t.shelves().size(), 2u);
  EXPECT_EQ(t.shelves()[0].name, "Читать потом");
  EXPECT_EQ(t.shelves()[1].books.size(), 2u);
  EXPECT_EQ(t.serialize(), s.serialize());
}

TEST(Shelves, PathRenameAndForgetForFilesAndFolders) {
  ShelfStore s;
  s.create("A");
  s.addBook(0, "/Books/x.epub");
  s.addBook(0, "/Old/y.epub");
  s.renamePath("/Books/x.epub", "/Books/z.epub");
  s.renamePath("/Old/", "/New/");
  EXPECT_TRUE(s.contains(0, "/Books/z.epub"));
  EXPECT_TRUE(s.contains(0, "/New/y.epub"));
  s.forgetPath("/New/");
  EXPECT_FALSE(s.contains(0, "/New/y.epub"));
  s.forgetPath("/Books/z.epub");
  EXPECT_TRUE(s.shelves()[0].books.empty());
}

namespace {
uint32_t g_seq = 0x1000;
uint32_t fakeRandom() { return g_seq++; }
}  // namespace

TEST(ShelvesApi, IdsAreEightHexUniqueAndRevBumpsOnlyOnChange) {
  ShelfStore::setRandomSource(fakeRandom);
  ShelfStore s;
  EXPECT_EQ(s.rev(), 0u);
  s.create("A");
  s.create("B");
  EXPECT_EQ(s.rev(), 2u);
  EXPECT_EQ(s.shelves()[0].id.size(), 8u);
  EXPECT_NE(s.shelves()[0].id, s.shelves()[1].id);
  s.addBook(0, "/a.epub");
  EXPECT_EQ(s.rev(), 3u);
  s.addBook(0, "/a.epub");  // duplicate: no change
  s.rename(0, "A");         // same name: no change
  s.removeBook(0, "/zzz");
  s.renamePath("/nothing", "/x");
  s.forgetPath("/nothing");
  EXPECT_EQ(s.rev(), 3u);
  s.renamePath("/a.epub", "/b.epub");
  s.forgetPath("/b.epub");
  s.removeShelf(1);
  EXPECT_EQ(s.rev(), 6u);
}

TEST(ShelvesApi, RevAndIdsSurviveSerializeLoad) {
  ShelfStore::setRandomSource(fakeRandom);
  ShelfStore s;
  s.create("Научпоп");
  s.addBook(0, "/a.epub");
  ShelfStore t;
  t.load(s.serialize());
  EXPECT_EQ(t.rev(), s.rev());
  EXPECT_EQ(t.shelves()[0].id, s.shelves()[0].id);
  EXPECT_EQ(t.serialize(), s.serialize());
}

TEST(ShelvesApi, LegacyFileGetsStableDerivedIds) {
  ShelfStore a, b;
  const std::string legacy = "S\tFirst\nB\t/x.epub\nS\tSecond\n";
  a.load(legacy);
  b.load(legacy);
  ASSERT_EQ(a.shelves().size(), 2u);
  EXPECT_EQ(a.shelves()[0].id, b.shelves()[0].id);
  EXPECT_NE(a.shelves()[0].id, a.shelves()[1].id);
  EXPECT_EQ(a.rev(), b.rev());
  EXPECT_GT(a.rev(), 0u);  // ids were assigned: counts as a change
}

TEST(ShelvesApi, ReplaceAllConflictAndInvalidChangeNothing) {
  ShelfStore::setRandomSource(fakeRandom);
  ShelfStore s;
  s.create("A");
  const std::string before = s.serialize();
  std::vector<std::string> ids;
  EXPECT_EQ(s.replaceAll({{"", "X", {}}}, s.rev() + 1, ids), ShelfStore::ReplaceResult::Conflict);
  EXPECT_EQ(s.replaceAll({{"", "", {}}}, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);
  EXPECT_EQ(s.replaceAll({{"", "X", {"bad\npath"}}}, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);
  EXPECT_EQ(s.replaceAll({{"", "Dup", {}}, {"", "dup", {}}}, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);
  EXPECT_EQ(s.replaceAll({{"zzzz", "X", {}}}, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);  // not 8 hex
  EXPECT_EQ(s.replaceAll({{"", std::string(49, 'n'), {}}}, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);
  EXPECT_EQ(s.replaceAll({{"", " padded", {}}}, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);
  EXPECT_EQ(s.replaceAll({{"aaaaaaaa", "X", {}}, {"aaaaaaaa", "Y", {}}}, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);
  std::vector<ShelfStore::Incoming> many(17);
  for (size_t i = 0; i < many.size(); i++) many[i].name = "n" + std::to_string(i);
  EXPECT_EQ(s.replaceAll(many, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);
  std::vector<std::string> longList(201, "/p.epub");
  for (size_t i = 0; i < longList.size(); i++) longList[i] = "/p" + std::to_string(i) + ".epub";
  EXPECT_EQ(s.replaceAll({{"", "Big", longList}}, s.rev(), ids), ShelfStore::ReplaceResult::Invalid);
  EXPECT_EQ(s.serialize(), before);
}

TEST(ShelvesApi, ReplaceAllKeepsKnownIdsGeneratesNewOnesAndBumpsRevOnce) {
  ShelfStore::setRandomSource(fakeRandom);
  ShelfStore s;
  s.create("Old");
  const std::string oldId = s.shelves()[0].id;
  const uint32_t rev = s.rev();
  std::vector<std::string> ids;
  ASSERT_EQ(s.replaceAll({{oldId, "Renamed", {"/a.epub", "/a.epub", "/b.epub"}}, {"", "Новая", {}}}, rev, ids),
            ShelfStore::ReplaceResult::Ok);
  ASSERT_EQ(ids.size(), 2u);
  EXPECT_EQ(ids[0], oldId);
  EXPECT_EQ(ids[1].size(), 8u);
  EXPECT_NE(ids[1], oldId);
  EXPECT_EQ(s.rev(), rev + 1);
  EXPECT_EQ(s.shelves()[0].books.size(), 2u);  // duplicate path collapsed
  // Idempotent: the same body again with the new rev changes nothing, rev stays.
  std::vector<std::string> ids2;
  ASSERT_EQ(s.replaceAll({{ids[0], "Renamed", {"/a.epub", "/b.epub"}}, {ids[1], "Новая", {}}}, s.rev(), ids2),
            ShelfStore::ReplaceResult::Ok);
  EXPECT_EQ(ids2, ids);
  EXPECT_EQ(s.rev(), rev + 1);
}

TEST(ShelvesApi, ValidPath) {
  EXPECT_TRUE(ShelfStore::validPath("/Books/a.epub"));
  EXPECT_FALSE(ShelfStore::validPath(""));
  EXPECT_FALSE(ShelfStore::validPath("/a\tb"));
  EXPECT_FALSE(ShelfStore::validPath(std::string(256, 'x')));
  EXPECT_TRUE(ShelfStore::validPath(std::string(255, 'x')));
}

TEST(ShelvesApi, LineByLineLoadEqualsWholeTextLoad) {
  ShelfStore::setRandomSource(fakeRandom);
  ShelfStore a;
  a.create("One");
  a.create("Две");
  a.addBook(0, "/a.epub");
  a.addBook(1, "/б.epub");
  const std::string text = a.serialize();
  ShelfStore whole, lines;
  whole.load(text);
  lines.beginLoad();
  size_t pos = 0;
  while (pos < text.size()) {
    size_t e = text.find('\n', pos);
    if (e == std::string::npos) e = text.size();
    lines.loadLine(text.substr(pos, e - pos));
    pos = e + 1;
  }
  lines.endLoad();
  EXPECT_EQ(lines.serialize(), whole.serialize());
  EXPECT_EQ(lines.rev(), a.rev());
}
