#pragma once

#include <Epub/Page.h>
#include <GfxRenderer.h>

#include <algorithm>

// Notebook rules under every text row (port of CrossInk's ReaderRuling, draw side only). Drawn into the monochrome
// page after the text: a dotted line (Light every 4th pixel, Medium every 2nd, Dark solid) at the bottom of each
// row, broken around existing ink (descenders, accents) so the dot pattern stays aligned. Unlike CrossInk the layout
// is untouched (no row grid, no section format change): the rule sits where the row's line height ends.
struct ReaderRuling {
  static constexpr int padding = 1;  // clear pixels kept around ink

  uint8_t level = 0;  // 0 off, 1 light, 2 medium, 3 dark
  int left = 0;
  int width = 0;
  int bottom = 0;  // exclusive: keeps the footer clear
  float lineCompression = 1.0f;

  bool enabled(const GfxRenderer& renderer) const {
    return level >= 1 && level <= 3 && width > 0 && renderer.getRenderMode() == GfxRenderer::BW &&
           !renderer.isFontCacheScanning();
  }

  void draw(const GfxRenderer& renderer, const int rowBottom) const {
    if (rowBottom <= 0 || rowBottom > bottom) return;
    const int y = rowBottom - 1;
    const int step = 1 << (3 - level);
    const int right = left + width;
    int nextDot = left;
    const auto fillUntil = [&](const int end) {
      for (; nextDot < end; nextDot += step) renderer.drawPixel(nextDot, y);
    };
    for (int x = left; x < right; ++x) {
      bool ink = false;
      for (int dy = -padding; dy <= padding && !ink; ++dy) ink = renderer.isPixelBlack(x, y + dy);
      if (!ink) continue;
      fillUntil(x - padding);
      const int firstClear = x + padding + 1;
      nextDot = left + ((firstClear - left + step - 1) / step) * step;
    }
    fillUntil(right);
  }

  void drawPage(const GfxRenderer& renderer, const Page& page, const int fontId, const int top) const {
    if (!enabled(renderer)) return;
    const int rowHeight = std::max(1, static_cast<int>(renderer.getLineHeight(fontId) * lineCompression + 0.5f));
    for (const auto& element : page.elements) {
      if (!element || element->getTag() != TAG_PageLine) continue;
      const auto& line = static_cast<const PageLine&>(*element);
      if (line.getBlock() && line.getBlock()->wordCount()) draw(renderer, top + line.yPos + rowHeight);
    }
  }
};
