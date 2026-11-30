#include <EpdFont.h>
#include <EpdFontData.h>
#include <EpdFontFamily.h>
#include <gtest/gtest.h>

#include <cstring>

namespace {
// Two glyphs: 'A' 5x7 1-bit (35 px -> 5 bytes) and 'B' 3x3 2-bit (9 px -> 3 bytes).
const uint8_t kBitmap[16] = {};
const EpdUnicodeInterval kIntervals[] = {{'A', 'B', 0}};
const EpdBuiltinGlyph kCompact[] = {{5, 7, 96, -1, 7, 0}, {3, 3, 40, 0, 3, 5}};
const EpdGlyph kFull[] = {{5, 7, 96, -1, 7, 5, 0}, {3, 3, 40, 0, 3, 3, 5}};

EpdFontData makeData(bool compact, bool twoBit) {
  EpdFontData data{};
  data.bitmap = kBitmap;
  data.glyph = compact ? nullptr : kFull;
  data.builtinGlyphs = compact ? kCompact : nullptr;
  data.intervals = kIntervals;
  data.intervalCount = 1;
  data.advanceY = 10;
  data.is2Bit = twoBit;
  return data;
}
}  // namespace

TEST(BuiltinGlyphs, DecodeMatchesFullRecordFor1Bit) {
  const auto compact = makeData(true, false);
  EpdGlyph scratch{};
  const EpdGlyph& g = compact.glyphAt(0, scratch);
  EXPECT_EQ(&g, &scratch);
  EXPECT_EQ(g.width, 5);
  EXPECT_EQ(g.height, 7);
  EXPECT_EQ(g.advanceX, 96);
  EXPECT_EQ(g.left, -1);
  EXPECT_EQ(g.top, 7);
  EXPECT_EQ(g.dataLength, 5);  // ceil(35 / 8)
  EXPECT_EQ(g.dataOffset, 0u);
  EXPECT_EQ(compact.glyphAt(1, scratch).dataOffset, 5u);
}

TEST(BuiltinGlyphs, TwoBitLengthUsesFourPixelsPerByte) {
  const auto compact = makeData(true, true);
  EpdGlyph scratch{};
  EXPECT_EQ(compact.glyphAt(1, scratch).dataLength, 3);  // ceil(9 / 4)
}

TEST(BuiltinGlyphs, UnpackedFontReturnsTableEntryItself) {
  const auto full = makeData(false, false);
  EpdGlyph scratch{};
  EXPECT_EQ(&full.glyphAt(1, scratch), &kFull[1]);
}

TEST(BuiltinGlyphs, FontLookupReportsIndex) {
  const auto compact = makeData(true, false);
  EpdFont font(&compact);
  EpdGlyph scratch{};
  uint32_t index = 99;
  const EpdGlyph* g = font.getGlyph('B', scratch, &index);
  ASSERT_NE(g, nullptr);
  EXPECT_EQ(index, 1u);
  EXPECT_EQ(g->advanceX, 40);
  EXPECT_EQ(font.getGlyph('Z', scratch, &index), nullptr);
}

TEST(BuiltinGlyphs, GlyphDataCopyRepointsAtItsOwnRecord) {
  const auto compact = makeData(true, false);
  EpdFont font(&compact);
  EpdFontFamily family(&font);
  auto first = family.getGlyphData('A', EpdFontFamily::REGULAR);
  ASSERT_NE(first.glyph, nullptr);
  EXPECT_EQ(first.glyph, &first.decoded);
  EpdFontFamily::GlyphData copy = first;
  EXPECT_EQ(copy.glyph, &copy.decoded);
  EXPECT_NE(copy.glyph, first.glyph);
  EXPECT_EQ(copy.glyph->width, 5);
  EXPECT_EQ(copy.index, 0u);
  auto second = family.getGlyphData('B', EpdFontFamily::REGULAR);
  copy = second;
  EXPECT_EQ(copy.glyph->width, 3);
  EXPECT_EQ(copy.index, 1u);
  EXPECT_EQ(first.glyph->width, 5);  // the original is untouched
}

TEST(BuiltinGlyphs, GlyphDataOfUnpackedFontKeepsStablePointer) {
  const auto full = makeData(false, false);
  EpdFont font(&full);
  EpdFontFamily family(&font);
  const auto data = family.getGlyphData('B', EpdFontFamily::REGULAR);
  EXPECT_EQ(data.glyph, &kFull[1]);
  const auto copy = data;
  EXPECT_EQ(copy.glyph, &kFull[1]);
  EXPECT_EQ(family.getGlyph('B')->advanceX, 40);
  EXPECT_FALSE(family.getGlyph('Z').has_value());
}
