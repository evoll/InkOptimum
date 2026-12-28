#include <gtest/gtest.h>

#include "util/RecycleBinPaths.h"

using namespace RecycleBin;

TEST(RecycleBinPaths, KnowsItsOwnFolderWhateverTheCase) {
  EXPECT_TRUE(isInTrash("/trash"));
  EXPECT_TRUE(isInTrash("/Trash/Books/a.epub"));
  EXPECT_FALSE(isInTrash("/trashed.epub"));
  EXPECT_FALSE(isInTrash("/Books/trash/a.epub"));
  EXPECT_FALSE(isRestorable("/trash"));
  EXPECT_FALSE(isRestorable("/trash/"));
  EXPECT_TRUE(isRestorable("/trash/a"));
}

TEST(RecycleBinPaths, GoesThereAndBack) {
  EXPECT_EQ(trashPathFor("/Books/a.epub"), "/trash/Books/a.epub");
  EXPECT_EQ(originalPathFor(trashPathFor("/Books/a.epub")), "/Books/a.epub");
  EXPECT_EQ(originalPathFor("/trash/a.epub"), "/a.epub");
  EXPECT_EQ(originalPathFor("/Books/a.epub"), "");
}

TEST(RecycleBinPaths, NumbersATakenNameBeforeTheExtension) {
  EXPECT_EQ(numbered("/x/a.epub", 2, false), "/x/a (2).epub");
  EXPECT_EQ(numbered("/x/a.fb2.zip", 3, false), "/x/a.fb2 (3).zip");
  EXPECT_EQ(numbered("/x.y/noext", 2, false), "/x.y/noext (2)");
  EXPECT_EQ(numbered("/x/.hidden", 2, false), "/x/.hidden (2)");
  EXPECT_EQ(numbered("/x/vol.1", 2, true), "/x/vol.1 (2)");
}
