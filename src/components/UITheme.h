#pragma once

#include <EpdFontFamily.h>

#include <functional>
#include <memory>

#include "InkOptimumSettings.h"
#include "components/themes/BaseTheme.h"

class UITheme {
  // Static instance
  static UITheme instance;

 public:
  UITheme();
  static UITheme& getInstance() { return instance; }

  const ThemeMetrics& getMetrics() const { return *currentMetrics; }
  const BaseTheme& getTheme() const { return *currentTheme; }
  Rect getScreenSafeArea(const GfxRenderer& renderer, bool hasFrontButtonHints = false,
                         bool hasSideButtonHints = false);
  static void drawCenteredText(const GfxRenderer& renderer, Rect screen, int fontId, int y, const char* text,
                               bool black = true, EpdFontFamily::Style style = EpdFontFamily::REGULAR);
  void reload();
  void setTheme(InkOptimumSettings::UI_THEME type);
  static int getNumberOfItemsPerPage(const GfxRenderer& renderer, bool hasHeader, bool hasTabBar, bool hasButtonHints,
                                     bool hasSubtitle, int extraReservedHeight = 0);
  static std::string getCoverThumbPath(const std::string& coverBmpPath, int coverHeight);
  static std::string getCoverThumbPath(const std::string& coverBmpPath, int width, int height);
  static UIIcon getFileIcon(const std::string& filename);
  static int getStatusBarHeight();
  // The font the reader status bar draws in (small, UI 10 or UI 12 by the "status bar text size" setting).
  static int getStatusBarFontId();
  static int getProgressBarHeight();

 private:
  const ThemeMetrics* currentMetrics = nullptr;
  ThemeMetrics effectiveMetrics{};
  std::unique_ptr<BaseTheme> currentTheme;
  InkOptimumSettings::UI_THEME currentType = static_cast<InkOptimumSettings::UI_THEME>(0xFF);
};

#define GUI UITheme::getInstance().getTheme()
