#pragma once
// Parameters of the Optimum theme's home menu grid that an SD-card skin may change.
// Pure logic (no Arduino/ArduinoJson) so the limits are unit-tested on the host.
// A skin can never change the colours, fonts or the code that draws the screen: only these numbers, each clamped
// to a range in which the grid stays usable and touch targets stay hittable.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace optimum_skin {

enum LabelSize : uint8_t { LABEL_SMALL = 0, LABEL_NORMAL = 1, LABEL_LARGE = 2 };

struct Params {
  int columns = 2;         // 1..3
  int columnGap = 10;      // 4..24 px
  int rowSpacing = 10;     // 0..24 px
  int maxCellHeight = 80;  // 40..120 px
  int cornerRadius = 10;   // 0..20 px
  int innerPadding = 14;   // 6..24 px
  int selectedBorder = 2;  // 1..3 px
  int iconSize = 32;       // 0 (no icons), 24 or 32
  uint8_t labelSize = LABEL_NORMAL;
};

constexpr size_t kMaxNameLength = 31;  // fits Settings::optimumSkin[32]

constexpr int clampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Snap to the icon sizes the firmware actually ships.
constexpr int snapIconSize(int v) { return v < 12 ? 0 : (v < 28 ? 24 : 32); }

constexpr Params sanitize(Params p) {
  p.columns = clampInt(p.columns, 1, 3);
  p.columnGap = clampInt(p.columnGap, 4, 24);
  p.rowSpacing = clampInt(p.rowSpacing, 0, 24);
  p.maxCellHeight = clampInt(p.maxCellHeight, 40, 120);
  p.cornerRadius = clampInt(p.cornerRadius, 0, 20);
  p.innerPadding = clampInt(p.innerPadding, 6, 24);
  p.selectedBorder = clampInt(p.selectedBorder, 1, 3);
  p.iconSize = snapIconSize(p.iconSize);
  if (p.labelSize > LABEL_LARGE) p.labelSize = LABEL_NORMAL;
  return p;
}

// "small" / "normal" / "large"; anything else keeps `fallback`.
inline uint8_t parseLabelSize(const char* text, uint8_t fallback) {
  if (!text) return fallback;
  if (strcmp(text, "small") == 0) return LABEL_SMALL;
  if (strcmp(text, "normal") == 0) return LABEL_NORMAL;
  if (strcmp(text, "large") == 0) return LABEL_LARGE;
  return fallback;
}

// File stem of a skin: letters, digits, space, '_', '-', '.', 1..31 chars, no leading dot, no path separators.
inline bool validName(const char* name) {
  if (!name || !*name || name[0] == '.') return false;
  size_t n = 0;
  for (const char* p = name; *p; ++p, ++n) {
    const char c = *p;
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' ||
                    c == '_' || c == '-' || c == '.';
    if (!ok) return false;
  }
  return n <= kMaxNameLength;
}

// Cell rectangle geometry for item `index` of `count` in a grid `width` px wide starting at x = 0.
// Mirrors OptimumTheme::cellRect: the items of a partly filled last row share the full row width.
struct Cell {
  int x, y, w, h;
};
inline Cell cell(const Params& p, int sidePadding, int width, int height, int count, int index) {
  const int cols = p.columns < 1 ? 1 : p.columns;
  const int rows = count <= 0 ? 1 : (count + cols - 1) / cols;
  const int usable = width - 2 * sidePadding;
  const int row = index / cols;
  const int col = index % cols;
  const int inRow = (count - row * cols) < cols ? (count - row * cols) : cols;
  const int cellW = (usable - p.columnGap * (inRow - 1)) / (inRow < 1 ? 1 : inRow);
  const int fitted = (height - p.rowSpacing * (rows - 1)) / rows;
  const int cellH = clampInt(fitted, 40, p.maxCellHeight);
  return {sidePadding + col * (cellW + p.columnGap), row * (cellH + p.rowSpacing), cellW, cellH};
}

}  // namespace optimum_skin
