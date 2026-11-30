#pragma once
#include <optional>

#include <string>

#include "EpdFont.h"

class EpdFontFamily {
 public:
  // Bitmask of text style flags carried per-word through layout and serialized in page cache.
  // Bits 0-1 select the font variant; higher bits are render-time overlays.
  enum Style : uint8_t {
    REGULAR = 0,
    BOLD = 1,
    ITALIC = 2,
    BOLD_ITALIC = 3,
    UNDERLINE = 4,
    STRIKETHROUGH = 8,
    SUP = 16,
    SUB = 32,
    SMALL_CAPS = 64,
    RUBY_CONTINUE = 128,  // layout marker: follows the first base word of a ruby group; never drawn
  };
  // `glyph` points into the font's own table (SD, TTF, unpacked built-ins) or at `decoded` (compact built-ins), so it
  // is valid as long as this object is; copies re-point it. `index` is the table index, needed for compressed bitmaps.
  struct GlyphData {
    const EpdFontData* fontData = nullptr;
    const EpdGlyph* glyph = nullptr;
    EpdGlyph decoded{};
    uint32_t index = 0;
    GlyphData() = default;
    GlyphData(const EpdFontData* data, const EpdGlyph* g) : fontData(data), glyph(g) {}
    GlyphData(const GlyphData& o) { *this = o; }
    GlyphData& operator=(const GlyphData& o) {
      fontData = o.fontData;
      decoded = o.decoded;
      index = o.index;
      glyph = o.glyph == &o.decoded ? &decoded : o.glyph;
      return *this;
    }
  };

  explicit EpdFontFamily(const EpdFont* regular, const EpdFont* bold = nullptr, const EpdFont* italic = nullptr,
                         const EpdFont* boldItalic = nullptr)
      : regular(regular), bold(bold), italic(italic), boldItalic(boldItalic) {}
  ~EpdFontFamily() = default;
  void getTextDimensions(const char* string, int* w, int* h, Style style = REGULAR) const;
  const EpdFontData* getData(Style style = REGULAR) const;
  GlyphData findGlyphData(uint32_t cp, Style style = REGULAR) const;
  GlyphData getGlyphData(uint32_t cp, Style style = REGULAR) const;
  // A copy of the glyph record (nullopt when absent); use getGlyphData() when the bitmap is needed.
  std::optional<EpdGlyph> getGlyph(uint32_t cp, Style style = REGULAR) const;
  uint32_t getFallbackCodepoint(uint32_t cp, Style style = REGULAR) const;
  int8_t getKerning(uint32_t leftCp, uint32_t rightCp, Style style = REGULAR) const;
  uint32_t applyLigatures(uint32_t cp, const char*& text, Style style = REGULAR) const;

  /// Runs the style's font's OpenType shaper over one Indic run (see EpdFontData::shapeHandler).
  bool shapeRun(Style style, const uint32_t* cps, unsigned count, uint8_t script, const char* lang,
                std::string* out) const;

 private:
  const EpdFont* regular;
  const EpdFont* bold;
  const EpdFont* italic;
  const EpdFont* boldItalic;

  const EpdFont* getFont(Style style) const;
};
