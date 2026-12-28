#include <gtest/gtest.h>

#include "TrashShelves.h"

using shelves::ShelfStore;
using shelves::TrashRecords;

namespace {
// Two shelves; the books are already at their paths in the bin, as after the move.
ShelfStore binned() {
  ShelfStore s;
  s.create("One");
  s.create("Two");
  s.addBook(0, "/trash/Books/a.epub");
  s.addBook(1, "/trash/Books/a.epub");
  s.addBook(1, "/trash/Books/sub/b.epub");
  s.addBook(1, "/Books/keep.epub");
  return s;
}
}  // namespace

TEST(TrashShelves, AFileComesBackToAllItsShelves) {
  ShelfStore s = binned();
  TrashRecords r;
  EXPECT_TRUE(r.take(s, "/trash/Books/a.epub", false));
  EXPECT_TRUE(s.shelves()[0].books.empty());
  EXPECT_EQ(s.shelves()[1].books.size(), 2u);
  EXPECT_TRUE(r.putBack(s, "/trash/Books/a.epub", "/Books/a (2).epub", false));
  EXPECT_TRUE(s.contains(0, "/Books/a (2).epub"));
  EXPECT_TRUE(s.contains(1, "/Books/a (2).epub"));
  EXPECT_TRUE(r.empty());
}

TEST(TrashShelves, AFolderCanBeRestoredOneBookAtATime) {
  ShelfStore s = binned();
  TrashRecords r;
  EXPECT_TRUE(r.take(s, "/trash/Books", true));
  EXPECT_EQ(s.shelves()[1].books.size(), 1u);  // the book outside the bin stays
  EXPECT_TRUE(r.putBack(s, "/trash/Books/sub/b.epub", "/Books/sub/b.epub", false));
  EXPECT_TRUE(s.contains(1, "/Books/sub/b.epub"));
  EXPECT_EQ(r.size(), 2u);
  EXPECT_TRUE(r.putBack(s, "/trash/Books", "/Books", true));
  EXPECT_TRUE(s.contains(0, "/Books/a.epub"));
  EXPECT_TRUE(r.empty());
}

TEST(TrashShelves, RecordsSurviveSavingAndADeletedShelfIsSkipped) {
  ShelfStore s = binned();
  TrashRecords r;
  r.take(s, "/trash/Books/a.epub", false);
  TrashRecords loaded;
  for (size_t i = 0; i < r.size(); ++i) loaded.loadLine(r.line(i));
  loaded.loadLine("damaged");
  EXPECT_EQ(loaded.size(), 2u);
  s.removeShelf(0);
  EXPECT_TRUE(loaded.putBack(s, "/trash/Books/a.epub", "/Books/a.epub", false));
  EXPECT_TRUE(s.contains(0, "/Books/a.epub"));
  EXPECT_EQ(s.shelves().size(), 1u);
  EXPECT_TRUE(loaded.empty());
}
