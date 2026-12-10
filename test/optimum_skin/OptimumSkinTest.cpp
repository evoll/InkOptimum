#include <gtest/gtest.h>

#include "OptimumSkin.h"

using namespace optimum_skin;

TEST(OptimumSkin, DefaultsAreAlreadyInsideTheLimits) {
  const Params d;
  const Params s = sanitize(d);
  EXPECT_EQ(s.columns, d.columns);
  EXPECT_EQ(s.columnGap, d.columnGap);
  EXPECT_EQ(s.rowSpacing, d.rowSpacing);
  EXPECT_EQ(s.maxCellHeight, d.maxCellHeight);
  EXPECT_EQ(s.cornerRadius, d.cornerRadius);
  EXPECT_EQ(s.innerPadding, d.innerPadding);
  EXPECT_EQ(s.selectedBorder, d.selectedBorder);
  EXPECT_EQ(s.iconSize, d.iconSize);
  EXPECT_EQ(s.labelSize, d.labelSize);
}

TEST(OptimumSkin, SanitizeClampsEveryField) {
  Params p;
  p.columns = 99;
  p.columnGap = -5;
  p.rowSpacing = 500;
  p.maxCellHeight = 1;
  p.cornerRadius = 1000;
  p.innerPadding = 0;
  p.selectedBorder = 9;
  p.iconSize = 31;
  p.labelSize = 7;
  const Params s = sanitize(p);
  EXPECT_EQ(s.columns, 3);
  EXPECT_EQ(s.columnGap, 4);
  EXPECT_EQ(s.rowSpacing, 24);
  EXPECT_EQ(s.maxCellHeight, 40);
  EXPECT_EQ(s.cornerRadius, 20);
  EXPECT_EQ(s.innerPadding, 6);
  EXPECT_EQ(s.selectedBorder, 3);
  EXPECT_EQ(s.iconSize, 32);
  EXPECT_EQ(s.labelSize, LABEL_NORMAL);
  p.columns = -3;
  EXPECT_EQ(sanitize(p).columns, 1);
}

TEST(OptimumSkin, IconSizesSnapToShippedSizes) {
  EXPECT_EQ(snapIconSize(0), 0);
  EXPECT_EQ(snapIconSize(11), 0);
  EXPECT_EQ(snapIconSize(12), 24);
  EXPECT_EQ(snapIconSize(24), 24);
  EXPECT_EQ(snapIconSize(27), 24);
  EXPECT_EQ(snapIconSize(28), 32);
  EXPECT_EQ(snapIconSize(500), 32);
}

TEST(OptimumSkin, LabelSizeParsing) {
  EXPECT_EQ(parseLabelSize("small", LABEL_NORMAL), LABEL_SMALL);
  EXPECT_EQ(parseLabelSize("normal", LABEL_SMALL), LABEL_NORMAL);
  EXPECT_EQ(parseLabelSize("large", LABEL_NORMAL), LABEL_LARGE);
  EXPECT_EQ(parseLabelSize("huge", LABEL_LARGE), LABEL_LARGE);
  EXPECT_EQ(parseLabelSize(nullptr, LABEL_SMALL), LABEL_SMALL);
}

TEST(OptimumSkin, NameValidation) {
  EXPECT_TRUE(validName("Compact 3-col"));
  EXPECT_TRUE(validName("a.b_c"));
  EXPECT_FALSE(validName(""));
  EXPECT_FALSE(validName(nullptr));
  EXPECT_FALSE(validName(".hidden"));
  EXPECT_FALSE(validName("../etc"));
  EXPECT_FALSE(validName("dir/skin"));
  EXPECT_FALSE(validName("скин"));
  EXPECT_TRUE(validName("1234567890123456789012345678901"));    // 31
  EXPECT_FALSE(validName("12345678901234567890123456789012"));  // 32
}

TEST(OptimumSkin, DefaultGridMatchesTheOriginalTwoColumnLayout) {
  const Params p;
  // 6 entries, 480 px wide, 14 px side padding (Lyra), 400 px tall: three rows of two.
  const Cell a = cell(p, 14, 480, 400, 6, 0);
  const Cell b = cell(p, 14, 480, 400, 6, 1);
  EXPECT_EQ(a.x, 14);
  EXPECT_EQ(a.w, (480 - 28 - 10) / 2);
  EXPECT_EQ(b.x, 14 + a.w + 10);
  EXPECT_EQ(a.h, 80);  // 400 px / 3 rows would be 126 px: capped by maxCellHeight
  const Cell c = cell(p, 14, 480, 400, 6, 4);
  EXPECT_EQ(c.y, 2 * (80 + 10));
}

TEST(OptimumSkin, OddLastEntryTakesTheWholeRow) {
  const Params p;
  const Cell last = cell(p, 14, 480, 400, 7, 6);
  EXPECT_EQ(last.x, 14);
  EXPECT_EQ(last.w, 480 - 28);
}

TEST(OptimumSkin, ThreeColumnsPartialRowsShareTheWidth) {
  Params p;
  p.columns = 3;
  p = sanitize(p);
  const Cell first = cell(p, 14, 480, 400, 5, 0);
  EXPECT_EQ(first.w, (480 - 28 - 2 * 10) / 3);
  const Cell lastRowFirst = cell(p, 14, 480, 400, 5, 3);  // two entries left: half width each
  EXPECT_EQ(lastRowFirst.w, (480 - 28 - 10) / 2);
  const Cell lastRowSecond = cell(p, 14, 480, 400, 5, 4);
  EXPECT_EQ(lastRowSecond.x, 14 + lastRowFirst.w + 10);
}

TEST(OptimumSkin, CellsNeverShrinkBelowTouchSize) {
  Params p;
  const Cell c = cell(p, 14, 480, 120, 6, 0);  // 3 rows in 120 px would be ~33 px
  EXPECT_EQ(c.h, 40);
}
