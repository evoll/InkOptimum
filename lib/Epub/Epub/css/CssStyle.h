#pragma once

#include <cstddef>
#include <cstdint>

// Matches order of PARAGRAPH_ALIGNMENT in InkOptimumSettings
enum class CssTextAlign : uint8_t { Justify = 0, Left = 1, Center = 2, Right = 3, None = 4 };
enum class CssUnit : uint8_t { Pixels = 0, Em = 1, Rem = 2, Points = 3, Percent = 4 };
enum class CssTextDirection : uint8_t { Ltr = 0, Rtl = 1 };
// Only vertical-rl has a turned frame; vertical-lr is read as horizontal (the section stays horizontal-tb).
enum class CssWritingMode : uint8_t { Unset = 0, HorizontalTb = 1, VerticalRl = 2, VerticalLr = 3 };

// Represents a CSS length value with its unit, allowing deferred resolution to pixels
struct CssLength {
  float value = 0.0f;
  CssUnit unit = CssUnit::Pixels;

  CssLength() = default;
  CssLength(const float v, const CssUnit u) : value(v), unit(u) {}

  explicit CssLength(const float pixels) : value(pixels) {}

  [[nodiscard]] bool isResolvable(const float containerWidth = 0) const {
    return unit != CssUnit::Percent || containerWidth > 0;
  }

  [[nodiscard]] float toPixels(const float emSize, const float containerWidth = 0) const {
    switch (unit) {
      case CssUnit::Em:
      case CssUnit::Rem:
        return value * emSize;
      case CssUnit::Points:
        return value * 1.33f;
      case CssUnit::Percent:
        return value * containerWidth / 100.0f;
      default:
        return value;
    }
  }

  [[nodiscard]] int16_t toPixelsInt16(const float emSize, const float containerWidth = 0) const {
    return static_cast<int16_t>(toPixels(emSize, containerWidth));
  }
};

enum class CssFontStyle : uint8_t { Normal = 0, Italic = 1 };
enum class CssFontWeight : uint8_t { Normal = 0, Bold = 1 };
enum class CssTextDecoration : uint8_t { None = 0, Underline = 1, LineThrough = 2 };
enum class CssDisplay : uint8_t { Block = 0, None = 1, Inline = 2 };
enum class CssVerticalAlign : uint8_t { Baseline = 0, Super = 1, Sub = 2 };

struct CssPropertyFlags {
  uint32_t textAlign : 1;
  uint32_t fontStyle : 1;
  uint32_t fontWeight : 1;
  uint32_t textDecoration : 1;
  uint32_t textIndent : 1;
  uint32_t marginTop : 1;
  uint32_t marginBottom : 1;
  uint32_t marginLeft : 1;
  uint32_t marginRight : 1;
  uint32_t paddingTop : 1;
  uint32_t paddingBottom : 1;
  uint32_t paddingLeft : 1;
  uint32_t paddingRight : 1;
  uint32_t imageHeight : 1;
  uint32_t imageWidth : 1;
  uint32_t imageMaxWidth : 1;
  uint32_t display : 1;
  uint32_t backgroundBlack : 1;
  uint32_t verticalAlign : 1;
  uint32_t direction : 1;
  uint32_t smallCaps : 1;
  uint32_t hiddenText : 1;
  uint32_t writingMode : 1;

  CssPropertyFlags()
      : textAlign(0),
        fontStyle(0),
        fontWeight(0),
        textDecoration(0),
        textIndent(0),
        marginTop(0),
        marginBottom(0),
        marginLeft(0),
        marginRight(0),
        paddingTop(0),
        paddingBottom(0),
        paddingLeft(0),
        paddingRight(0),
        imageHeight(0),
        imageWidth(0),
        imageMaxWidth(0),
        display(0),
        backgroundBlack(0),
        verticalAlign(0),
        direction(0),
        smallCaps(0),
        hiddenText(0),
        writingMode(0) {}

  [[nodiscard]] bool anySet() const {
    return textAlign || fontStyle || fontWeight || textDecoration || textIndent || marginTop || marginBottom ||
           marginLeft || marginRight || paddingTop || paddingBottom || paddingLeft || paddingRight || imageHeight ||
           imageWidth || imageMaxWidth || display || backgroundBlack || verticalAlign || direction || smallCaps ||
           hiddenText || writingMode;
  }

  void clearAll() {
    textAlign = fontStyle = fontWeight = textDecoration = textIndent = 0;
    marginTop = marginBottom = marginLeft = marginRight = 0;
    paddingTop = paddingBottom = paddingLeft = paddingRight = 0;
    imageHeight = imageWidth = imageMaxWidth = display = backgroundBlack = verticalAlign = direction = smallCaps = hiddenText = writingMode = 0;
  }
};

static_assert(sizeof(CssPropertyFlags) <= sizeof(uint32_t),
              "CssPropertyFlags exceeds 32 bits; update cache read/write in CssParser.cpp");

// Hash of a font-family name as written in CSS: quotes and surrounding blanks dropped, ASCII case folded.
// Shared by font-family declarations and @font-face rules so the two match. Never returns 0.
inline uint32_t cssFamilyHash(const char* name, size_t len) {
  while (len > 0 && (*name == ' ' || *name == '\t' || *name == '\'' || *name == '"')) {
    ++name;
    --len;
  }
  while (len > 0 && (name[len - 1] == ' ' || name[len - 1] == '\t' || name[len - 1] == '\'' || name[len - 1] == '"')) --len;
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < len; ++i) {
    char c = name[i];
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    hash ^= static_cast<uint8_t>(c);
    hash *= 16777619u;
  }
  return len == 0 ? 0 : (hash != 0 ? hash : 1);
}

struct CssStyle {
  CssTextAlign textAlign = CssTextAlign::Left;
  CssFontStyle fontStyle = CssFontStyle::Normal;
  CssFontWeight fontWeight = CssFontWeight::Normal;
  CssTextDecoration textDecoration = CssTextDecoration::None;
  CssTextDirection direction = CssTextDirection::Ltr;
  CssWritingMode writingMode = CssWritingMode::Unset;
  // unicode-bidi: 0 not set, 1 embed, 2 isolate, 3 bidi-override, 4 isolate-override, 5 plaintext, 7 normal.
  uint8_t unicodeBidi = 0;

  CssLength textIndent;
  CssLength marginTop;
  CssLength marginBottom;
  CssLength marginLeft;
  CssLength marginRight;
  CssLength paddingTop;
  CssLength paddingBottom;
  CssLength paddingLeft;
  CssLength paddingRight;
  CssLength imageHeight;
  CssLength imageWidth;
  CssLength imageMaxWidth;
  CssDisplay display = CssDisplay::Block;
  bool backgroundBlack = false;
  CssVerticalAlign verticalAlign = CssVerticalAlign::Baseline;
  bool smallCaps = false;
  // Text declared at a font size too small to read (font-size:1px watermark spans). Only the text
  // is dropped; structure, spacing and images of the element stay.
  bool hiddenText = false;
  // font-family: case-insensitive FNV-1a hash of the first family name (cssFamilyHash), 0 = not set. Matched
  // against the book's @font-face families; a name the book does not embed simply resolves to the reader font.
  uint32_t fontFamily = 0;

  // Runtime-only reader override. It is intentionally not serialized in the
  // CSS cache. When set for a <p>, publisher vertical margins/padding (including
  // inline style="...") cannot be re-applied on top of Paragraph spacing.
  bool lockVerticalSpacing = false;

  CssPropertyFlags defined;

  void lockVerticalSpacingToZero() {
    marginTop = CssLength{};
    marginBottom = CssLength{};
    paddingTop = CssLength{};
    paddingBottom = CssLength{};
    defined.marginTop = 0;
    defined.marginBottom = 0;
    defined.paddingTop = 0;
    defined.paddingBottom = 0;
    lockVerticalSpacing = true;
  }

  void applyOver(const CssStyle& base) {
    if (base.hasTextAlign()) {
      textAlign = base.textAlign;
      defined.textAlign = 1;
    }
    if (base.hasFontStyle()) {
      fontStyle = base.fontStyle;
      defined.fontStyle = 1;
    }
    if (base.hasFontWeight()) {
      fontWeight = base.fontWeight;
      defined.fontWeight = 1;
    }
    if (base.hasTextDecoration()) {
      textDecoration = base.textDecoration;
      defined.textDecoration = 1;
    }
    if (base.hasTextIndent()) {
      textIndent = base.textIndent;
      defined.textIndent = 1;
    }
    if (!lockVerticalSpacing && base.hasMarginTop()) {
      marginTop = base.marginTop;
      defined.marginTop = 1;
    }
    if (!lockVerticalSpacing && base.hasMarginBottom()) {
      marginBottom = base.marginBottom;
      defined.marginBottom = 1;
    }
    if (base.hasMarginLeft()) {
      marginLeft = base.marginLeft;
      defined.marginLeft = 1;
    }
    if (base.hasMarginRight()) {
      marginRight = base.marginRight;
      defined.marginRight = 1;
    }
    if (!lockVerticalSpacing && base.hasPaddingTop()) {
      paddingTop = base.paddingTop;
      defined.paddingTop = 1;
    }
    if (!lockVerticalSpacing && base.hasPaddingBottom()) {
      paddingBottom = base.paddingBottom;
      defined.paddingBottom = 1;
    }
    if (base.hasPaddingLeft()) {
      paddingLeft = base.paddingLeft;
      defined.paddingLeft = 1;
    }
    if (base.hasPaddingRight()) {
      paddingRight = base.paddingRight;
      defined.paddingRight = 1;
    }
    if (base.hasImageHeight()) {
      imageHeight = base.imageHeight;
      defined.imageHeight = 1;
    }
    if (base.hasImageWidth()) {
      imageWidth = base.imageWidth;
      defined.imageWidth = 1;
    }
    if (base.hasImageMaxWidth()) {
      imageMaxWidth = base.imageMaxWidth;
      defined.imageMaxWidth = 1;
    }
    if (base.hasDisplay()) {
      display = base.display;
      defined.display = 1;
    }
    if (base.hasBackgroundBlack()) {
      backgroundBlack = base.backgroundBlack;
      defined.backgroundBlack = 1;
    }
    if (base.hasDirection()) {
      direction = base.direction;
      defined.direction = 1;
    }
    if (base.hasWritingMode()) {
      writingMode = base.writingMode;
      defined.writingMode = 1;
    }
    if (base.unicodeBidi != 0) unicodeBidi = base.unicodeBidi;
    if (base.hasVerticalAlign()) {
      verticalAlign = base.verticalAlign;
      defined.verticalAlign = 1;
    }
    if (base.hasSmallCaps()) {
      smallCaps = base.smallCaps;
      defined.smallCaps = 1;
    }
    if (base.hasHiddenText()) {
      hiddenText = base.hiddenText;
      defined.hiddenText = 1;
    }
    if (base.fontFamily != 0) fontFamily = base.fontFamily;
  }

  [[nodiscard]] bool hasTextAlign() const { return defined.textAlign; }
  [[nodiscard]] bool hasFontStyle() const { return defined.fontStyle; }
  [[nodiscard]] bool hasFontWeight() const { return defined.fontWeight; }
  [[nodiscard]] bool hasTextDecoration() const { return defined.textDecoration; }
  [[nodiscard]] bool hasTextIndent() const { return defined.textIndent; }
  [[nodiscard]] bool hasMarginTop() const { return defined.marginTop; }
  [[nodiscard]] bool hasMarginBottom() const { return defined.marginBottom; }
  [[nodiscard]] bool hasMarginLeft() const { return defined.marginLeft; }
  [[nodiscard]] bool hasMarginRight() const { return defined.marginRight; }
  [[nodiscard]] bool hasPaddingTop() const { return defined.paddingTop; }
  [[nodiscard]] bool hasPaddingBottom() const { return defined.paddingBottom; }
  [[nodiscard]] bool hasPaddingLeft() const { return defined.paddingLeft; }
  [[nodiscard]] bool hasPaddingRight() const { return defined.paddingRight; }
  [[nodiscard]] bool hasImageHeight() const { return defined.imageHeight; }
  [[nodiscard]] bool hasImageWidth() const { return defined.imageWidth; }
  [[nodiscard]] bool hasImageMaxWidth() const { return defined.imageMaxWidth; }
  [[nodiscard]] bool hasDisplay() const { return defined.display; }
  [[nodiscard]] bool hasBackgroundBlack() const { return defined.backgroundBlack; }
  [[nodiscard]] bool hasVerticalAlign() const { return defined.verticalAlign; }
  [[nodiscard]] bool hasDirection() const { return defined.direction; }
  [[nodiscard]] bool hasWritingMode() const { return defined.writingMode; }
  [[nodiscard]] bool hasSmallCaps() const { return defined.smallCaps; }
  [[nodiscard]] bool hasHiddenText() const { return defined.hiddenText; }

  void reset() {
    textAlign = CssTextAlign::Left;
    fontStyle = CssFontStyle::Normal;
    fontWeight = CssFontWeight::Normal;
    textDecoration = CssTextDecoration::None;
    direction = CssTextDirection::Ltr;
    writingMode = CssWritingMode::Unset;
    unicodeBidi = 0;
    textIndent = CssLength{};
    marginTop = marginBottom = marginLeft = marginRight = CssLength{};
    paddingTop = paddingBottom = paddingLeft = paddingRight = CssLength{};
    imageHeight = imageWidth = imageMaxWidth = CssLength{};
    display = CssDisplay::Block;
    backgroundBlack = false;
    verticalAlign = CssVerticalAlign::Baseline;
    smallCaps = false;
    hiddenText = false;
    fontFamily = 0;
    lockVerticalSpacing = false;
    defined.clearAll();
  }
};
