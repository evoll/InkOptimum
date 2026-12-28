#pragma once

#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalTiltSensor.h>
#include <BoardConfig.h>
#include <I18n.h>
#include <SdCardFontRegistry.h>
#include <ctime>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <atomic>
#include <vector>

#include "InkOptimumSettings.h"
#include "KOReaderCredentialStore.h"
#include "activities/settings/SettingsActivity.h"
#include "util/OptimumSkinStore.h"

inline std::string fontSizePointLabel(const uint8_t pointSize) { return std::to_string(pointSize) + " pt"; }

inline void appendBuiltinFontSizeOption(SettingInfo& setting, const InkOptimumSettings::FONT_SIZE size) {
  const uint8_t stored = InkOptimumSettings::getStoredReaderFontSize(size);
  if (stored == UINT8_MAX) return;

  setting.enumStringValues.push_back(fontSizePointLabel(InkOptimumSettings::getReaderFontPointSize(size)));
  setting.enumRawValues.push_back(stored);
}

inline SettingInfo buildBuiltinFontSizeSetting() {
  SettingInfo s;
  s.nameId = StrId::STR_FONT_SIZE;
  s.type = SettingType::ENUM;
  s.valuePtr = &InkOptimumSettings::fontSize;
  s.key = "fontSize";
  s.category = StrId::STR_CAT_READER;
  s.enumStringValues.reserve(InkOptimumSettings::FONT_SIZE_COUNT);
  s.enumRawValues.reserve(InkOptimumSettings::FONT_SIZE_COUNT);

  appendBuiltinFontSizeOption(s, InkOptimumSettings::TEENSY);
  appendBuiltinFontSizeOption(s, InkOptimumSettings::ITTY_BITTY);
  appendBuiltinFontSizeOption(s, InkOptimumSettings::TINY);
  appendBuiltinFontSizeOption(s, InkOptimumSettings::SMALL);
  appendBuiltinFontSizeOption(s, InkOptimumSettings::MEDIUM);
  appendBuiltinFontSizeOption(s, InkOptimumSettings::LARGE);
  appendBuiltinFontSizeOption(s, InkOptimumSettings::EXTRA_LARGE);
  appendBuiltinFontSizeOption(s, InkOptimumSettings::HUGE_SIZE);

  return s;
}

inline SettingInfo buildSdFontSizeSetting(const SdCardFontFamilyInfo& family) {
  SettingInfo s;
  s.nameId = StrId::STR_FONT_SIZE;
  s.type = SettingType::ENUM;
  s.valuePtr = &InkOptimumSettings::fontSize;
  s.key = "fontSize";
  s.category = StrId::STR_CAT_READER;

  const std::vector<uint8_t> sizes = family.availableSizes();
  s.enumStringValues.reserve(sizes.size());
  s.enumRawValues.reserve(sizes.size());
  for (size_t i = 0; i < sizes.size(); i++) {
    s.enumStringValues.push_back(fontSizePointLabel(sizes[i]));
    s.enumRawValues.push_back(static_cast<uint8_t>(i));
  }
  return s;
}

inline void insertEnumOptionAfter(SettingInfo& setting, const StrId after, const StrId option, const uint8_t rawValue) {
  const auto it = std::find(setting.enumValues.begin(), setting.enumValues.end(), after);
  if (it == setting.enumValues.end()) {
    setting.enumValues.push_back(option);
    if (!setting.enumRawValues.empty()) setting.enumRawValues.push_back(rawValue);
    return;
  }

  const auto insertIndex = static_cast<size_t>(std::distance(setting.enumValues.begin(), it) + 1);
  setting.enumValues.insert(it + 1, option);
  if (!setting.enumRawValues.empty()) {
    setting.enumRawValues.insert(setting.enumRawValues.begin() + insertIndex, rawValue);
  }
}

inline void removeEnumRawValue(SettingInfo& setting, const uint8_t rawValue) {
  const auto it = std::find(setting.enumRawValues.begin(), setting.enumRawValues.end(), rawValue);
  if (it == setting.enumRawValues.end()) {
    return;
  }

  const size_t index = static_cast<size_t>(std::distance(setting.enumRawValues.begin(), it));
  setting.enumRawValues.erase(it);
  if (index < setting.enumValues.size()) {
    setting.enumValues.erase(setting.enumValues.begin() + index);
  }
}

inline SettingInfo buildFontSizeSetting(const SdCardFontRegistry* registry) {
  if (SETTINGS.builtinReaderFamilySelected()) {
    SettingInfo s;
    s.nameId = StrId::STR_FONT_SIZE;
    s.type = SettingType::ENUM;
    s.valuePtr = &InkOptimumSettings::fontSize;
    s.key = "fontSize";
    s.category = StrId::STR_CAT_READER;
    s.enumStringValues.push_back("12 pt");
    const uint8_t stored = InkOptimumSettings::getStoredReaderFontSize(InkOptimumSettings::SMALL);
    s.enumRawValues.push_back(stored == UINT8_MAX ? 0 : stored);
    return s;
  }

  if (registry && SETTINGS.sdFontFamilyName[0] != '\0') {
    const SdCardFontFamilyInfo* family = registry->findFamily(SETTINGS.sdFontFamilyName);
    if (family && !family->files.empty()) {
      SettingInfo sdSizeSetting = buildSdFontSizeSetting(*family);
      // Normally this always has entries (one per installed file), but if the
      // point size couldn't be parsed from any filename in this family, the
      // list stays empty. Rendering that as-is shows a blank line the user
      // can't act on, so fall back to the built-in size list instead — this
      // is also what previously made the row look "stuck" until the family
      // was re-picked in FontSelectionActivity (which rewrites
      // sdFontFamilyName from the registry and recomputes fontSize).
      if (!sdSizeSetting.enumStringValues.empty()) {
        return sdSizeSetting;
      }
    }
  }
  return buildBuiltinFontSizeSetting();
}

inline uint8_t closestPointSizeIndex(const std::vector<uint8_t>& sizes, const uint8_t targetPointSize) {
  if (sizes.empty()) return 0;

  uint8_t bestIndex = 0;
  uint8_t bestDiff = UINT8_MAX;
  for (size_t i = 0; i < sizes.size(); i++) {
    const uint8_t size = sizes[i];
    const uint8_t diff = size > targetPointSize ? size - targetPointSize : targetPointSize - size;
    if (diff < bestDiff || (diff == bestDiff && size < sizes[bestIndex])) {
      bestIndex = static_cast<uint8_t>(i);
      bestDiff = diff;
    }
  }
  return bestIndex;
}

inline uint8_t closestBuiltinFontSizeIndex(const uint8_t targetPointSize) {
  uint8_t bestStored = 0;
  uint8_t bestPointSize = 0;
  uint8_t bestDiff = UINT8_MAX;

  for (uint8_t i = 0; i < InkOptimumSettings::FONT_SIZE_COUNT; i++) {
    const auto size = static_cast<InkOptimumSettings::FONT_SIZE>(i);
    const uint8_t stored = InkOptimumSettings::getStoredReaderFontSize(size);
    if (stored == UINT8_MAX) continue;

    const uint8_t pointSize = InkOptimumSettings::getReaderFontPointSize(size);
    const uint8_t diff = pointSize > targetPointSize ? pointSize - targetPointSize : targetPointSize - pointSize;
    if (diff < bestDiff || (diff == bestDiff && pointSize < bestPointSize)) {
      bestStored = stored;
      bestPointSize = pointSize;
      bestDiff = diff;
    }
  }
  return bestStored;
}

// Build the font family setting dynamically. When registry is non-null, SD card fonts
// are appended after the built-in fonts. Otherwise only built-in fonts are listed.
inline SettingInfo buildFontFamilySetting(const SdCardFontRegistry* registry) {
  // Built-in font labels (StrId)
  std::vector<StrId> enumValues;
  // Runtime string labels for SD card fonts
  std::vector<std::string> enumStringValues;

  // Reserve: first InkOptimumSettings::BUILTIN_FONT_COUNT entries use StrId, rest use strings
  enumStringValues.push_back("Bitter");
  if (registry) {
    const auto& families = registry->getFamilies();
    enumStringValues.reserve(families.size() + InkOptimumSettings::BUILTIN_READER_FAMILY_COUNT);
    std::transform(families.begin(), families.end(), std::back_inserter(enumStringValues),
                   [](const SdCardFontFamilyInfo& f) { return f.name; });
  }


  // Total option count = built-in + SD card families
  // For the combined enumStringValues: we need all entries as strings (built-in names + SD names)
  // The render code checks enumStringValues first, then enumValues. So we build enumStringValues
  // with all options when SD fonts are present.
  SettingInfo s;
  s.nameId = StrId::STR_FONT_FAMILY;
  s.type = SettingType::ENUM;
  s.enumValues = std::move(enumValues);
  s.enumStringValues = std::move(enumStringValues);
  s.key = "fontFamily";
  s.category = StrId::STR_CAT_READER;

  // Capture registry families by copy for the lambdas
  std::vector<std::string> sdFamilyNames;
  std::vector<std::vector<uint8_t>> sdFamilySizes;
  if (registry) {
    const auto& families = registry->getFamilies();
    sdFamilyNames.reserve(families.size());
    sdFamilySizes.reserve(families.size());
    std::transform(families.begin(), families.end(), std::back_inserter(sdFamilyNames),
                   [](const SdCardFontFamilyInfo& f) { return f.name; });
    std::transform(families.begin(), families.end(), std::back_inserter(sdFamilySizes),
                   [](const SdCardFontFamilyInfo& f) { return f.availableSizes(); });
  }

  s.valueGetter = [sdFamilyNames]() -> uint8_t {
    if (SETTINGS.builtinReaderFamilySelected()) return InkOptimumSettings::builtinPickerIndex(SETTINGS.fontFamily);
    if (SETTINGS.sdFontFamilyName[0] != '\0') {
      for (int i = 0; i < static_cast<int>(sdFamilyNames.size()); i++) {
        if (sdFamilyNames[i] == SETTINGS.sdFontFamilyName) {
          return static_cast<uint8_t>(i + InkOptimumSettings::BUILTIN_READER_FAMILY_COUNT);
        }
      }
    }
    return 0;
  };

  s.valueSetter = [sdFamilyNames, sdFamilySizes](uint8_t v) {
    uint8_t targetPointSize =
        SETTINGS.builtinReaderFamilySelected()
            ? 12
            : InkOptimumSettings::getReaderFontPointSize(SETTINGS.getEffectiveReaderFontSize());
    if (SETTINGS.sdFontFamilyName[0] != '\0') {
      for (size_t i = 0; i < sdFamilyNames.size(); i++) {
        if (sdFamilyNames[i] == SETTINGS.sdFontFamilyName && SETTINGS.fontSize < sdFamilySizes[i].size()) {
          targetPointSize = sdFamilySizes[i][SETTINGS.fontSize];
          break;
        }
      }
    }

    if (v < InkOptimumSettings::BUILTIN_READER_FAMILY_COUNT) {
      SETTINGS.fontFamily = InkOptimumSettings::builtinFamilyForPickerIndex(v);
      const uint8_t stored = InkOptimumSettings::getStoredReaderFontSize(InkOptimumSettings::SMALL);
      SETTINGS.fontSize = stored == UINT8_MAX ? 0 : stored;
      SETTINGS.sdFontFamilyName[0] = '\0';
      return;
    }

    const size_t sdIndex = static_cast<size_t>(v - InkOptimumSettings::BUILTIN_READER_FAMILY_COUNT);
    if (sdIndex < sdFamilyNames.size()) {
      SETTINGS.fontSize = closestPointSizeIndex(sdFamilySizes[sdIndex], targetPointSize);
      strncpy(SETTINGS.sdFontFamilyName, sdFamilyNames[sdIndex].c_str(), sizeof(SETTINGS.sdFontFamilyName) - 1);
      SETTINGS.sdFontFamilyName[sizeof(SETTINGS.sdFontFamilyName) - 1] = '\0';
    }
  };

  return s;
}

// Optimum grid skin picker: "Default" plus the skins found in /.inkoptimum/themes/. Built only when at least one
// skin exists, so users without skins never see the row.
inline SettingInfo buildOptimumSkinSetting(const std::vector<std::string>& skinNames) {
  SettingInfo s;
  s.nameId = StrId::STR_OPTIMUM_SKIN;
  s.type = SettingType::ENUM;
  s.key = "optimumSkin";
  s.category = StrId::STR_CAT_DISPLAY;
  s.enumStringValues.push_back(I18N.get(StrId::STR_DEFAULT_VALUE));
  for (const auto& name : skinNames) s.enumStringValues.push_back(name);

  s.valueGetter = [skinNames]() -> uint8_t {
    if (SETTINGS.optimumSkin[0] == '\0') return 0;
    for (size_t i = 0; i < skinNames.size(); ++i) {
      if (skinNames[i] == SETTINGS.optimumSkin) return static_cast<uint8_t>(i + 1);
    }
    return 0;
  };
  s.valueSetter = [skinNames](uint8_t v) {
    if (v == 0 || v > skinNames.size()) {
      SETTINGS.optimumSkin[0] = '\0';
      return;
    }
    strncpy(SETTINGS.optimumSkin, skinNames[v - 1].c_str(), sizeof(SETTINGS.optimumSkin) - 1);
    SETTINGS.optimumSkin[sizeof(SETTINGS.optimumSkin) - 1] = '\0';
  };
  return s;
}

inline SettingInfo buildSleepScreenSetting() {
  SettingInfo s =
      SettingInfo::Enum(StrId::STR_SLEEP_SCREEN, &InkOptimumSettings::sleepScreen,
                        {StrId::STR_NONE_OPT, StrId::STR_DARK, StrId::STR_LIGHT, StrId::STR_CUSTOM, StrId::STR_COVER,
                         StrId::STR_COVER_CUSTOM, StrId::STR_PAGE_OVERLAY, StrId::STR_READING_STATS,
                         StrId::STR_THEME_MINIMAL, StrId::STR_THEME_MINIMAL_STATS, StrId::STR_QUICK_RESUME,
                         StrId::STR_THEME_DASHBOARD, StrId::STR_THEME_CALENDAR, StrId::STR_THEME_CALENDAR_INVERTED,
                         StrId::STR_THEME_CALENDAR_LANDSCAPE, StrId::STR_THEME_CALENDAR_LANDSCAPE_INVERTED,
                         StrId::STR_COVER_OVERLAY, StrId::STR_SLEEP_QUOTE},
                        "sleepScreen", StrId::STR_CAT_DISPLAY);
  s.withEnumRawValues({
      static_cast<uint8_t>(InkOptimumSettings::BLANK),
      static_cast<uint8_t>(InkOptimumSettings::DARK),
      static_cast<uint8_t>(InkOptimumSettings::LIGHT),
      static_cast<uint8_t>(InkOptimumSettings::CUSTOM),
      static_cast<uint8_t>(InkOptimumSettings::COVER),
      static_cast<uint8_t>(InkOptimumSettings::COVER_CUSTOM),
      static_cast<uint8_t>(InkOptimumSettings::OVERLAY),
      static_cast<uint8_t>(InkOptimumSettings::READING_STATS_SLEEP),
      static_cast<uint8_t>(InkOptimumSettings::MINIMAL_SLEEP),
      static_cast<uint8_t>(InkOptimumSettings::MINIMAL_STATS_SLEEP),
      static_cast<uint8_t>(InkOptimumSettings::QUICK_RESUME),
      static_cast<uint8_t>(InkOptimumSettings::DASHBOARD_SLEEP),
      static_cast<uint8_t>(InkOptimumSettings::CALENDAR_SLEEP),
      static_cast<uint8_t>(InkOptimumSettings::CALENDAR_SLEEP_INVERTED),
      static_cast<uint8_t>(InkOptimumSettings::CALENDAR_SLEEP_LANDSCAPE),
      static_cast<uint8_t>(InkOptimumSettings::CALENDAR_SLEEP_LANDSCAPE_INVERTED),
      static_cast<uint8_t>(InkOptimumSettings::COVER_OVERLAY),
      static_cast<uint8_t>(InkOptimumSettings::QUOTE_SLEEP),
  });
  return s;
}

// Shared settings list used by both the device settings UI and the web settings API.
// Each entry has a key (for JSON API) and category (for grouping).
// ACTION-type entries and entries without a key are device-only.
//
// The static list is constructed exactly once (master's optimization, #1086 +
// #1636) so the per-entry SettingInfo cost is paid once. When an
// SdCardFontRegistry is supplied AND has SD card fonts installed, the
// font-family entry is replaced in a per-call copy with a registry-aware
// version. Callers without SD fonts pay only a vector copy.
inline std::vector<SettingInfo> getSettingsList(const SdCardFontRegistry* registry = nullptr) {
  static const std::vector<SettingInfo> baseList = [] {
    std::vector<SettingInfo> v;
    v.reserve(66);
    auto add = [&v](SettingInfo setting) { v.push_back(std::move(setting)); };

    // --- Display ---
    add(buildSleepScreenSetting());
    add(SettingInfo::Enum(StrId::STR_SLEEP_COVER_MODE, &InkOptimumSettings::sleepScreenCoverMode,
                          {StrId::STR_FIT, StrId::STR_CROP, StrId::STR_BLACK_BACKGROUND}, "sleepScreenCoverMode",
                          StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Toggle(StrId::STR_CALENDAR_SLEEP_WEATHER, &InkOptimumSettings::calendarSleepWeather,
                            "calendarSleepWeather", StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Enum(StrId::STR_SLEEP_COVER_FILTER, &InkOptimumSettings::sleepScreenCoverFilter,
                          {StrId::STR_NONE_OPT, StrId::STR_FILTER_CONTRAST, StrId::STR_INVERTED, StrId::STR_FILTER_ADAPTIVE},
                          "sleepScreenCoverFilter", StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Enum(StrId::STR_TIMEOUT_SLEEP_SCREEN, &InkOptimumSettings::quickResumeSleepScreen,
                          {StrId::STR_TIMEOUT_SAME_AS_MAIN, StrId::STR_TIMEOUT_QUICK_RESUME,
                           StrId::STR_TIMEOUT_OVERLAY, StrId::STR_TIMEOUT_CUSTOM, StrId::STR_COVER},
                          "quickResumeSleepScreen", StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Enum(StrId::STR_HIDE_BATTERY, &InkOptimumSettings::hideBatteryPercentage,
                          {StrId::STR_NEVER, StrId::STR_IN_READER, StrId::STR_ALWAYS}, "hideBatteryPercentage",
                          StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Enum(StrId::STR_HIDE_CLOCK, &InkOptimumSettings::hideClock,
                          {StrId::STR_NEVER, StrId::STR_IN_READER, StrId::STR_ALWAYS}, "hideClock",
                          StrId::STR_CAT_DISPLAY)
            .withEnumRawValues({InkOptimumSettings::HIDE_CLOCK_NEVER, InkOptimumSettings::HIDE_CLOCK_IN_READER,
                                InkOptimumSettings::HIDE_CLOCK_ALWAYS}));
    if (!gpio.deviceIsX3()) {
      // X4 has no battery-backed RTC, so it re-syncs time from WiFi/NTP on
      // every boot (see checkSilentBootTimeSyncCandidate() in main.cpp) and on
      // every WiFi connection. This lets X4 users opt out of the clock
      // entirely - no display, no boot-time WiFi join, no Calendar sleep
      // screen. X3 has a real RTC and doesn't need this, so it's not shown there.
      add(SettingInfo::Toggle(StrId::STR_CLOCK_DISABLED, &InkOptimumSettings::clockDisabled, "clockDisabled",
                              StrId::STR_CAT_DISPLAY, /*invertedToggleDisplay=*/true));
    }
    // Keep this entry in the shared list for JSON save/load regardless of the
    // active X3 cleanup mode. Only the visible display submenu filters it.
    add(SettingInfo::Enum(
        StrId::STR_REFRESH_FREQ, &InkOptimumSettings::refreshFrequency,
        {StrId::STR_PAGES_1, StrId::STR_PAGES_5, StrId::STR_PAGES_10, StrId::STR_PAGES_15,
         StrId::STR_PAGES_30, StrId::STR_NEVER},
        "refreshFrequency", StrId::STR_CAT_DISPLAY));
    if (gpio.deviceIsX3()) {
      add(SettingInfo::Enum(
              StrId::STR_REFRESH_ACTION, &InkOptimumSettings::refreshAction,
              {StrId::STR_REFRESH_ACTION_ECO, StrId::STR_REFRESH_ACTION_BW_REINFORCEMENT,
               StrId::STR_REFRESH_ACTION_MAXIMUM, StrId::STR_REFRESH_ACTION_FULL},
              "refreshAction", StrId::STR_CAT_DISPLAY)
              .withEnumRawValues({InkOptimumSettings::REFRESH_ACTION_ECO,
                                  InkOptimumSettings::REFRESH_ACTION_BW_REINFORCEMENT,
                                  InkOptimumSettings::REFRESH_ACTION_MAXIMUM,
                                  InkOptimumSettings::REFRESH_ACTION_FULL}));
    }
    add(SettingInfo::Enum(
            StrId::STR_UI_THEME, &InkOptimumSettings::uiTheme,
            {StrId::STR_THEME_OPTIMUM, StrId::STR_THEME_MINIMAL, StrId::STR_THEME_LYRA, StrId::STR_THEME_LYRA_CAROUSEL},
            "uiTheme", StrId::STR_CAT_DISPLAY)
            .withEnumRawValues({InkOptimumSettings::UI_THEME::OPTIMUM, InkOptimumSettings::UI_THEME::MINIMAL,
                                InkOptimumSettings::UI_THEME::LYRA, InkOptimumSettings::UI_THEME::LYRA_CAROUSEL}));
    // Applies to the Lyra theme only (the former "Lyra 3 Covers" theme).
    add(SettingInfo::Toggle(StrId::STR_LYRA_THREE_COVERS, &InkOptimumSettings::lyraThreeCovers, "lyraThreeCovers",
                            StrId::STR_CAT_DISPLAY));
    // Accessibility: bumps SMALL/UI_10's font IDs up to the next built-in Inter
    // size (UI_12 is already the largest built-in size, so it doesn't change).
    // Applied live - see UiTextSize.h / SettingsActivity::toggleCurrentSetting().
    add(SettingInfo::Enum(StrId::STR_UI_TEXT_SIZE, &InkOptimumSettings::uiTextSize,
                          {StrId::STR_NORMAL, StrId::STR_MEDIUM, StrId::STR_LARGE}, "uiTextSize", StrId::STR_CAT_DISPLAY)
            .withEnumRawValues({InkOptimumSettings::UI_TEXT_SIZE_OFF, InkOptimumSettings::UI_TEXT_SIZE_MEDIUM,
                                InkOptimumSettings::UI_TEXT_SIZE_LARGE}));
    add(SettingInfo::Enum(StrId::STR_UI_FONT_STYLE, &InkOptimumSettings::uiFontStyle,
                          {StrId::STR_NORMAL, StrId::STR_UI_FONT_BOLD}, "uiFontStyle", StrId::STR_CAT_DISPLAY)
            .withEnumRawValues({InkOptimumSettings::UI_FONT_REGULAR, InkOptimumSettings::UI_FONT_BOLD}));
    add(SettingInfo::Enum(StrId::STR_RECENT_BOOKS_VIEW, &InkOptimumSettings::recentBooksView,
                          {StrId::STR_LIST_VIEW, StrId::STR_GRID_VIEW}, "recentBooksView", StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Toggle(StrId::STR_SHOW_HOME_SEARCH, &InkOptimumSettings::showHomeSearch, "showHomeSearch",
                            StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Toggle(StrId::STR_SUNLIGHT_FADING_FIX, &InkOptimumSettings::fadingFix, "fadingFix",
                            StrId::STR_CAT_DISPLAY));

    add(SettingInfo::Toggle(StrId::STR_NIGHT_MODE, &InkOptimumSettings::screenInverted, "screenInverted"));
    add(SettingInfo::Toggle(StrId::STR_NIGHT_MODE_SCHEDULE, &InkOptimumSettings::nightSchedule, "nightSchedule",
                            StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Value(StrId::STR_NIGHT_FROM_HOUR, &InkOptimumSettings::nightFromHour, {0, 23, 1}, "nightFromHour",
                           StrId::STR_CAT_DISPLAY));
    add(SettingInfo::Value(StrId::STR_NIGHT_UNTIL_HOUR, &InkOptimumSettings::nightUntilHour, {0, 23, 1}, "nightUntilHour",
                           StrId::STR_CAT_DISPLAY));
    // X4 Pro control-center state. Category-less entries are persisted but
    // not added to the normal settings menu, matching CrossPoint's panel-owned values.
    add(SettingInfo::Value(StrId::STR_BRIGHTNESS, &InkOptimumSettings::frontlightBrightness, {1, 100, 1},
                           "frontlightBrightness"));
    add(SettingInfo::Value(StrId::STR_WARMTH, &InkOptimumSettings::frontlightWarmth, {0, 100, 1},
                           "frontlightWarmth"));
    add(SettingInfo::Toggle(StrId::STR_FRONTLIGHT, &InkOptimumSettings::frontlightOn, "frontlightOn"));
    add(SettingInfo::Toggle(StrId::STR_RESTORE_LIGHT_ON_WAKE, &InkOptimumSettings::frontlightRestoreOnWake,
                            "frontlightRestoreOnWake"));
    add(SettingInfo::Enum(StrId::STR_TOUCH_READER_CONTROLS, &InkOptimumSettings::touchReaderControls,
                          {StrId::STR_STATE_OFF, StrId::STR_TOUCH_MODE_TAP, StrId::STR_TOUCH_MODE_SWIPE,
                           StrId::STR_TOUCH_MODE_INVERTED_TAP, StrId::STR_TOUCH_MODE_FULL_TAP},
                          "touchReaderControls", StrId::STR_CAT_CONTROLS));
    // Panel-owned persistence helper: stored in JSON/web settings but hidden
    // from the normal on-device settings menu.
    add(SettingInfo::Value(StrId::STR_TOUCH_READER_CONTROLS, &InkOptimumSettings::touchReaderControlsRestore,
                           {InkOptimumSettings::TOUCH_READER_ON, InkOptimumSettings::TOUCH_READER_FULL_TAP, 1},
                           "touchReaderControlsRestore"));

    // --- Reader ---
    // Built-in font-family entry. Replaced per-call with a registry-aware
    // version when SD fonts are installed.
    add(SettingInfo::Enum(StrId::STR_FONT_FAMILY, &InkOptimumSettings::fontFamily, {}, "fontFamily",
                          StrId::STR_CAT_READER));
    add(buildBuiltinFontSizeSetting());
    add(SettingInfo::Value(StrId::STR_LINE_SPACING, &InkOptimumSettings::lineHeightPercent,
                           {InkOptimumSettings::MIN_LINE_HEIGHT_PERCENT, InkOptimumSettings::MAX_LINE_HEIGHT_PERCENT,
                            InkOptimumSettings::LINE_HEIGHT_PERCENT_STEP},
                           "lineHeightPercent", StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_ORIENTATION, &InkOptimumSettings::orientation,
                          {StrId::STR_PORTRAIT, StrId::STR_LANDSCAPE_CW, StrId::STR_LANDSCAPE_CCW, StrId::STR_INVERTED},
                          "orientation", StrId::STR_CAT_READER)
            .withEnumRawValues({InkOptimumSettings::PORTRAIT, InkOptimumSettings::LANDSCAPE_CW,
                                InkOptimumSettings::LANDSCAPE_CCW, InkOptimumSettings::INVERTED}));
    add(SettingInfo::Value(StrId::STR_SCREEN_MARGIN, &InkOptimumSettings::screenMargin, {5, 40, 5}, "screenMargin",
                           StrId::STR_CAT_READER));
    add(SettingInfo::Value(StrId::STR_SCREEN_MARGIN_TOP, &InkOptimumSettings::screenMarginTop, {0, 40, 5},
                           "screenMarginTop", StrId::STR_CAT_READER));
    add(SettingInfo::Value(StrId::STR_SCREEN_MARGIN_BOTTOM, &InkOptimumSettings::screenMarginBottom, {0, 40, 5},
                           "screenMarginBottom", StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_PUBLISHER_PAGE_NUMBERS, &InkOptimumSettings::publisherPageNumbers,
                            "publisherPageNumbers", StrId::STR_CAT_READER));
    add(SettingInfo::Enum(
        StrId::STR_PARA_ALIGNMENT, &InkOptimumSettings::paragraphAlignment,
        {StrId::STR_JUSTIFY, StrId::STR_ALIGN_LEFT, StrId::STR_CENTER, StrId::STR_ALIGN_RIGHT, StrId::STR_BOOK_S_STYLE},
        "paragraphAlignment", StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_EMBEDDED_STYLE, &InkOptimumSettings::embeddedStyle, "embeddedStyle",
                            StrId::STR_CAT_READER));
    if (BoardConfig::isX4Pro() || BoardConfig::isX4Classic()) {
      add(SettingInfo::Toggle(StrId::STR_PUBLISHER_FONTS, &InkOptimumSettings::publisherFonts, "publisherFonts",
                              StrId::STR_CAT_READER));
    }
    add(SettingInfo::Toggle(StrId::STR_BOOK_SPARE_FONT, &InkOptimumSettings::bookSpareFont, "bookSpareFont",
                            StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_HYPHENATION, &InkOptimumSettings::hyphenationEnabled, "hyphenationEnabled",
                            StrId::STR_CAT_READER));
    if (BoardConfig::isX4Pro() || BoardConfig::isX4Classic()) {
      add(SettingInfo::Toggle(StrId::STR_FAST_TEXT_AA, &InkOptimumSettings::fastTextAa, "fastTextAa",
                              StrId::STR_CAT_READER));
    }
    add(SettingInfo::Toggle(StrId::STR_VOCABULARY_LOG, &InkOptimumSettings::vocabularyLog, "vocabularyLog",
                            StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_LARGE_HEADINGS, &InkOptimumSettings::largeHeadings, "largeHeadings",
                            StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_TEXT_AA, &InkOptimumSettings::textAntiAliasing, "textAntiAliasing",
                            StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_HIGHLIGHT_STYLE, &InkOptimumSettings::savedHighlightStyle,
                          {StrId::STR_HIGHLIGHT_INVERSE, StrId::STR_HIGHLIGHT_MARKER, StrId::STR_HIGHLIGHT_UNDERLINE},
                          "savedHighlightStyle", StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_INLINE_FOOTNOTE_PREVIEWS, &InkOptimumSettings::inlineFootnotePreviews,
                            "inlineFootnotePreviews", StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_READER_DARK_MODE, &InkOptimumSettings::readerDarkMode, "readerDarkMode",
                            StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_IMAGES, &InkOptimumSettings::imageRendering,
                          {StrId::STR_IMAGES_DISPLAY, StrId::STR_IMAGES_PLACEHOLDER, StrId::STR_IMAGES_SUPPRESS},
                          "imageRendering", StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_ORNAMENT_MODE, &InkOptimumSettings::ornamentMode,
                          {StrId::STR_ORNAMENT_STANDARD, StrId::STR_ORNAMENT_COMPACT, StrId::STR_ORNAMENT_ALIGNED},
                          "ornamentMode", StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_EXTRA_SPACING, &InkOptimumSettings::extraParagraphSpacing,
                          {StrId::STR_NONE_OPT, StrId::STR_SMALL, StrId::STR_MEDIUM, StrId::STR_LARGE},
                          "extraParagraphSpacing", StrId::STR_CAT_READER)
            .withEnumRawValues({0, 1, 2, 3}));
    add(SettingInfo::Enum(StrId::STR_READER_CLOCK_POSITION, &InkOptimumSettings::readerClockAtBottom,
                          {StrId::STR_TOP, StrId::STR_BOTTOM}, "readerClockAtBottom", StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_FORCE_PARAGRAPH_INDENTS, &InkOptimumSettings::forceParagraphIndents,
                            "forceParagraphIndents", StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_WORD_SPACING, &InkOptimumSettings::wordSpacing,
                          {StrId::STR_WSP_M4, StrId::STR_WSP_M3, StrId::STR_WSP_M2, StrId::STR_WSP_M1,
                           StrId::STR_WSP_0, StrId::STR_WSP_P1, StrId::STR_WSP_P2, StrId::STR_WSP_P3,
                           StrId::STR_WSP_P4},
                          "wordSpacing", StrId::STR_CAT_READER)
            .withEnumRawValues({8, 7, 6, 5, 0, 1, 2, 3, 4}));
    add(SettingInfo::Enum(StrId::STR_LETTER_SPACING, &InkOptimumSettings::letterSpacing,
                          {StrId::STR_LSP_0, StrId::STR_LSP_1, StrId::STR_LSP_2, StrId::STR_LSP_3}, "letterSpacing",
                          StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_VERTICAL_TEXT, &InkOptimumSettings::verticalText,
                          {StrId::STR_VERTICAL_AUTO, StrId::STR_VERTICAL_ON, StrId::STR_VERTICAL_OFF}, "verticalText",
                          StrId::STR_CAT_READER)
            .withEnumRawValues({InkOptimumSettings::VERTICAL_AUTO, InkOptimumSettings::VERTICAL_ON, InkOptimumSettings::VERTICAL_OFF}));
    add(SettingInfo::Toggle(StrId::STR_BIONIC_READING, &InkOptimumSettings::bionicReadingEnabled,
                            "bionicReadingEnabled", StrId::STR_CAT_READER));
    add(SettingInfo::Toggle(StrId::STR_GUIDE_READING, &InkOptimumSettings::guideReadingEnabled, "guideReadingEnabled",
                            StrId::STR_CAT_READER));

    // --- Controls ---
    add(SettingInfo::Enum(StrId::STR_SIDE_BTN_LAYOUT, &InkOptimumSettings::sideButtonLayout,
                          {StrId::STR_DISABLED, StrId::STR_PREV_NEXT, StrId::STR_NEXT_PREV, StrId::STR_NEXT_NEXT},
                          "sideButtonLayout", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues({InkOptimumSettings::SIDE_BUTTONS_DISABLED, InkOptimumSettings::PREV_NEXT,
                                InkOptimumSettings::NEXT_PREV, InkOptimumSettings::NEXT_NEXT}));
    add(SettingInfo::Enum(StrId::STR_ORIENTATION_AWARE, &InkOptimumSettings::sideButtonOrientationAware,
                          {StrId::STR_NO, StrId::STR_YES}, "sideButtonOrientationAware", StrId::STR_CAT_CONTROLS));
    auto sideLongPressSetting =
        SettingInfo::Enum(StrId::STR_SIDE_BTN_LONG_PRESS, &InkOptimumSettings::sideButtonLongPress,
                          {StrId::STR_IGNORE, StrId::STR_CHAPTER_SKIP_OPT, StrId::STR_PAGES_10,
                           StrId::STR_CHANGE_FONT_SIZE, StrId::STR_LONG_PRESS_BEHAVIOR_ORIENTATION,
                           StrId::STR_CREATE_CLIPPING},
                          "sideButtonLongPress", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues({InkOptimumSettings::SIDE_LONG_OFF, InkOptimumSettings::SIDE_LONG_CHAPTER_SKIP,
                                InkOptimumSettings::SIDE_LONG_PAGE_SKIP_10, InkOptimumSettings::SIDE_LONG_FONT_SIZE,
                                InkOptimumSettings::SIDE_LONG_ORIENTATION_CHANGE, InkOptimumSettings::SIDE_LONG_CREATE_CLIPPING});
    // X3 and X4 Pro have one physical page button on each side. "Previous Page"
    // is intended for the NEXT_NEXT layout from the sketch: a short press on
    // either side advances, while holding either side goes back one page.
    if (gpio.deviceIsX3() || BoardConfig::isX4Pro()) {
      sideLongPressSetting.enumValues.push_back(StrId::STR_PREVIOUS_PAGE);
      sideLongPressSetting.enumRawValues.push_back(InkOptimumSettings::SIDE_LONG_PREVIOUS_PAGE);
    }
    add(std::move(sideLongPressSetting));
    add(SettingInfo::Enum(StrId::STR_ORIENTATION_AWARE, &InkOptimumSettings::frontButtonOrientationAware,
                          {StrId::STR_NO, StrId::STR_NAV_BUTTONS, StrId::STR_ALL_BUTTONS},
                          "frontButtonOrientationAware", StrId::STR_CAT_CONTROLS));
    add(SettingInfo::Enum(StrId::STR_LONG_PRESS_BEHAVIOR, &InkOptimumSettings::longPressButtonBehavior,
                          {StrId::STR_LONG_PRESS_BEHAVIOR_OFF, StrId::STR_LONG_PRESS_BEHAVIOR_SKIP,
                           StrId::STR_PAGES_10, StrId::STR_CHANGE_FONT_SIZE,
                           StrId::STR_LONG_PRESS_BEHAVIOR_ORIENTATION, StrId::STR_CREATE_CLIPPING},
                          "longPressButtonBehavior", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues({InkOptimumSettings::OFF, InkOptimumSettings::CHAPTER_SKIP, InkOptimumSettings::PAGE_SKIP_10,
                                InkOptimumSettings::FONT_SIZE_CHANGE, InkOptimumSettings::ORIENTATION_CHANGE,
                                InkOptimumSettings::LONG_PRESS_CREATE_CLIPPING}));
    add(SettingInfo::Enum(StrId::STR_POWER_WAKE, &InkOptimumSettings::powerWakeMode,
                          {StrId::STR_POWER_WAKE_AUTO, StrId::STR_POWER_WAKE_SHORT, StrId::STR_POWER_WAKE_LONG},
                          "powerWakeMode", StrId::STR_CAT_CONTROLS));
    add(SettingInfo::Enum(StrId::STR_SHORT_PWR_BTN, &InkOptimumSettings::shortPwrBtn,
                          {StrId::STR_IGNORE,
                           StrId::STR_SLEEP,
                           StrId::STR_QUICK_RESUME_TIMEOUT,
                           StrId::STR_PAGE_TURN,
                           StrId::STR_TOGGLE_BOOKMARK,
                           StrId::STR_READING_STATS,
                           StrId::STR_MARK_FINISHED,
                           StrId::STR_FORCE_REFRESH,
                           StrId::STR_REINFORCE_SCREEN,
                           StrId::STR_CHANGE_FONT,
                           StrId::STR_TOGGLE_GUIDE_DOTS,
                           StrId::STR_TOGGLE_BIONIC_READING,
                           StrId::STR_CYCLE_PAGE_TURN,
                           StrId::STR_FILE_TRANSFER,
                           StrId::STR_CALIBRE_WIRELESS,
                           StrId::STR_JOIN_NETWORK,
                           StrId::STR_CREATE_HOTSPOT,
                           StrId::STR_SCREENSHOT_BUTTON,
                           StrId::STR_READER_DARK_MODE,
                           StrId::STR_FOOTNOTES,
                           StrId::STR_BROWSE_FILES,
                           StrId::STR_DICTIONARY,
                           StrId::STR_CREATE_CLIPPING,
                           StrId::STR_MENU,
                           StrId::STR_FRONTLIGHT},
                          "shortPwrBtn", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues({InkOptimumSettings::IGNORE,
                                InkOptimumSettings::SLEEP,
                                InkOptimumSettings::QUICK_RESUME_SLEEP,
                                InkOptimumSettings::PAGE_TURN,
                                InkOptimumSettings::TOGGLE_BOOKMARK,
                                InkOptimumSettings::READING_STATS,
                                InkOptimumSettings::MARK_FINISHED,
                                InkOptimumSettings::FORCE_REFRESH,
                                InkOptimumSettings::REINFORCE_SCREEN,
                                InkOptimumSettings::TOGGLE_FONT,
                                InkOptimumSettings::TOGGLE_GUIDE_DOTS,
                                InkOptimumSettings::TOGGLE_BIONIC_READING,
                                InkOptimumSettings::CYCLE_PAGE_TURN,
                                InkOptimumSettings::FILE_TRANSFER,
                                InkOptimumSettings::CALIBRE_WIRELESS,
                                InkOptimumSettings::JOIN_NETWORK,
                                InkOptimumSettings::CREATE_HOTSPOT,
                                InkOptimumSettings::SCREENSHOT,
                                InkOptimumSettings::TOGGLE_DARK_MODE,
                                InkOptimumSettings::FOOTNOTES,
                                InkOptimumSettings::FILE_BROWSER,
                                InkOptimumSettings::DICTIONARY_LOOKUP,
                                InkOptimumSettings::CREATE_CLIPPING,
                                InkOptimumSettings::OPEN_READER_MENU,
                                InkOptimumSettings::TOGGLE_FRONTLIGHT}));
    add(SettingInfo::Enum(StrId::STR_LONG_PRESS_ACTION, &InkOptimumSettings::longPwrBtn,
                          {StrId::STR_IGNORE,
                           StrId::STR_SLEEP,
                           StrId::STR_QUICK_RESUME_TIMEOUT,
                           StrId::STR_PAGE_TURN,
                           StrId::STR_TOGGLE_BOOKMARK,
                           StrId::STR_READING_STATS,
                           StrId::STR_MARK_FINISHED,
                           StrId::STR_FORCE_REFRESH,
                           StrId::STR_REINFORCE_SCREEN,
                           StrId::STR_CHANGE_FONT,
                           StrId::STR_TOGGLE_GUIDE_DOTS,
                           StrId::STR_TOGGLE_BIONIC_READING,
                           StrId::STR_CYCLE_PAGE_TURN,
                           StrId::STR_FILE_TRANSFER,
                           StrId::STR_CALIBRE_WIRELESS,
                           StrId::STR_JOIN_NETWORK,
                           StrId::STR_CREATE_HOTSPOT,
                           StrId::STR_SCREENSHOT_BUTTON,
                           StrId::STR_READER_DARK_MODE,
                           StrId::STR_FOOTNOTES,
                           StrId::STR_BROWSE_FILES,
                           StrId::STR_DICTIONARY,
                           StrId::STR_CREATE_CLIPPING},
                          "longPwrBtn", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues({InkOptimumSettings::IGNORE,
                                InkOptimumSettings::SLEEP,
                                InkOptimumSettings::QUICK_RESUME_SLEEP,
                                InkOptimumSettings::PAGE_TURN,
                                InkOptimumSettings::TOGGLE_BOOKMARK,
                                InkOptimumSettings::READING_STATS,
                                InkOptimumSettings::MARK_FINISHED,
                                InkOptimumSettings::FORCE_REFRESH,
                                InkOptimumSettings::REINFORCE_SCREEN,
                                InkOptimumSettings::TOGGLE_FONT,
                                InkOptimumSettings::TOGGLE_GUIDE_DOTS,
                                InkOptimumSettings::TOGGLE_BIONIC_READING,
                                InkOptimumSettings::CYCLE_PAGE_TURN,
                                InkOptimumSettings::FILE_TRANSFER,
                                InkOptimumSettings::CALIBRE_WIRELESS,
                                InkOptimumSettings::JOIN_NETWORK,
                                InkOptimumSettings::CREATE_HOTSPOT,
                                InkOptimumSettings::SCREENSHOT,
                                InkOptimumSettings::TOGGLE_DARK_MODE,
                                InkOptimumSettings::FOOTNOTES,
                                InkOptimumSettings::FILE_BROWSER,
                                InkOptimumSettings::DICTIONARY_LOOKUP,
                                InkOptimumSettings::CREATE_CLIPPING}));
    add(SettingInfo::Toggle(StrId::STR_EARLY_FIRST_PAGE, &InkOptimumSettings::earlyFirstPage, "earlyFirstPage",
                            StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_RULED_LINES, &InkOptimumSettings::ruledLines,
                          {StrId::STR_NONE_OPT, StrId::STR_LIGHT, StrId::STR_MEDIUM, StrId::STR_DARK}, "ruledLines",
                          StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_READER_MENU_STYLE, &InkOptimumSettings::readerMenuStyle,
                          {StrId::STR_MENU_STYLE_LIST, StrId::STR_MENU_STYLE_TOOLBAR}, "readerMenuStyle",
                          StrId::STR_CAT_READER));
    add(SettingInfo::Enum(StrId::STR_DOUBLE_PWR_BTN, &InkOptimumSettings::doublePwrBtn,
                          {StrId::STR_IGNORE,
                           StrId::STR_SLEEP,
                           StrId::STR_QUICK_RESUME_TIMEOUT,
                           StrId::STR_PAGE_TURN,
                           StrId::STR_TOGGLE_BOOKMARK,
                           StrId::STR_READING_STATS,
                           StrId::STR_MARK_FINISHED,
                           StrId::STR_FORCE_REFRESH,
                           StrId::STR_REINFORCE_SCREEN,
                           StrId::STR_CHANGE_FONT,
                           StrId::STR_TOGGLE_GUIDE_DOTS,
                           StrId::STR_TOGGLE_BIONIC_READING,
                           StrId::STR_CYCLE_PAGE_TURN,
                           StrId::STR_FILE_TRANSFER,
                           StrId::STR_CALIBRE_WIRELESS,
                           StrId::STR_JOIN_NETWORK,
                           StrId::STR_CREATE_HOTSPOT,
                           StrId::STR_SCREENSHOT_BUTTON,
                           StrId::STR_READER_DARK_MODE,
                           StrId::STR_FOOTNOTES,
                           StrId::STR_BROWSE_FILES,
                           StrId::STR_DICTIONARY,
                           StrId::STR_CREATE_CLIPPING,
                           StrId::STR_MENU,
                           StrId::STR_FRONTLIGHT},
                          "doublePwrBtn", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues({InkOptimumSettings::IGNORE,
                                InkOptimumSettings::SLEEP,
                                InkOptimumSettings::QUICK_RESUME_SLEEP,
                                InkOptimumSettings::PAGE_TURN,
                                InkOptimumSettings::TOGGLE_BOOKMARK,
                                InkOptimumSettings::READING_STATS,
                                InkOptimumSettings::MARK_FINISHED,
                                InkOptimumSettings::FORCE_REFRESH,
                                InkOptimumSettings::REINFORCE_SCREEN,
                                InkOptimumSettings::TOGGLE_FONT,
                                InkOptimumSettings::TOGGLE_GUIDE_DOTS,
                                InkOptimumSettings::TOGGLE_BIONIC_READING,
                                InkOptimumSettings::CYCLE_PAGE_TURN,
                                InkOptimumSettings::FILE_TRANSFER,
                                InkOptimumSettings::CALIBRE_WIRELESS,
                                InkOptimumSettings::JOIN_NETWORK,
                                InkOptimumSettings::CREATE_HOTSPOT,
                                InkOptimumSettings::SCREENSHOT,
                                InkOptimumSettings::TOGGLE_DARK_MODE,
                                InkOptimumSettings::FOOTNOTES,
                                InkOptimumSettings::FILE_BROWSER,
                                InkOptimumSettings::DICTIONARY_LOOKUP,
                                InkOptimumSettings::CREATE_CLIPPING,
                                InkOptimumSettings::OPEN_READER_MENU,
                                InkOptimumSettings::TOGGLE_FRONTLIGHT}));
    add(SettingInfo::Enum(
            StrId::STR_LONG_PRESS_MENU_ACTION, &InkOptimumSettings::longPressMenuAction,
            {StrId::STR_IGNORE, StrId::STR_SLEEP, StrId::STR_TOGGLE_BOOKMARK, StrId::STR_READING_STATS,
             StrId::STR_MARK_FINISHED, StrId::STR_FORCE_REFRESH, StrId::STR_CHANGE_FONT, StrId::STR_TOGGLE_GUIDE_DOTS,
             StrId::STR_TOGGLE_BIONIC_READING, StrId::STR_CYCLE_PAGE_TURN,
             StrId::STR_FILE_TRANSFER, StrId::STR_CALIBRE_WIRELESS, StrId::STR_JOIN_NETWORK, StrId::STR_CREATE_HOTSPOT,
             StrId::STR_SCREENSHOT_BUTTON, StrId::STR_READER_DARK_MODE, StrId::STR_FOOTNOTES, StrId::STR_BROWSE_FILES,
             StrId::STR_SYNC_PROGRESS, StrId::STR_QUICK_SYNC,
             StrId::STR_DICTIONARY, StrId::STR_CREATE_CLIPPING, StrId::STR_ROTATE_FLIP},
            "longPressMenuAction", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues(
                {InkOptimumSettings::LONG_MENU_OFF, InkOptimumSettings::LONG_MENU_SLEEP,
                 InkOptimumSettings::LONG_MENU_TOGGLE_BOOKMARK, InkOptimumSettings::LONG_MENU_READING_STATS,
                 InkOptimumSettings::LONG_MENU_MARK_FINISHED, InkOptimumSettings::LONG_MENU_REFRESH_SCREEN,
                 InkOptimumSettings::LONG_MENU_CHANGE_FONT, InkOptimumSettings::LONG_MENU_TOGGLE_GUIDE_DOTS,
                 InkOptimumSettings::LONG_MENU_TOGGLE_BIONIC, InkOptimumSettings::LONG_MENU_CYCLE_PAGE_TURN,
                 InkOptimumSettings::LONG_MENU_FILE_TRANSFER,
                 InkOptimumSettings::LONG_MENU_CALIBRE_WIRELESS, InkOptimumSettings::LONG_MENU_JOIN_NETWORK,
                 InkOptimumSettings::LONG_MENU_CREATE_HOTSPOT, InkOptimumSettings::LONG_MENU_SCREENSHOT,
                 InkOptimumSettings::LONG_MENU_TOGGLE_DARK_MODE, InkOptimumSettings::LONG_MENU_FOOTNOTES,
                 InkOptimumSettings::LONG_MENU_FILE_BROWSER, InkOptimumSettings::LONG_MENU_SYNC_PROGRESS,
                 InkOptimumSettings::LONG_MENU_QUICK_SYNC,
                 InkOptimumSettings::LONG_MENU_DICTIONARY_LOOKUP, InkOptimumSettings::LONG_MENU_CREATE_CLIPPING,
                 InkOptimumSettings::LONG_MENU_ROTATE_FLIP}));
    add(SettingInfo::Enum(
            StrId::STR_LONG_PRESS_BACK_ACTION, &InkOptimumSettings::longPressBackAction,
            {StrId::STR_IGNORE, StrId::STR_SLEEP, StrId::STR_TOGGLE_BOOKMARK, StrId::STR_READING_STATS,
             StrId::STR_MARK_FINISHED, StrId::STR_FORCE_REFRESH, StrId::STR_CHANGE_FONT, StrId::STR_TOGGLE_GUIDE_DOTS,
             StrId::STR_TOGGLE_BIONIC_READING, StrId::STR_CYCLE_PAGE_TURN,
             StrId::STR_FILE_TRANSFER, StrId::STR_CALIBRE_WIRELESS, StrId::STR_JOIN_NETWORK, StrId::STR_CREATE_HOTSPOT,
             StrId::STR_SCREENSHOT_BUTTON, StrId::STR_READER_DARK_MODE, StrId::STR_FOOTNOTES, StrId::STR_BROWSE_FILES,
             StrId::STR_SYNC_PROGRESS, StrId::STR_QUICK_SYNC,
             StrId::STR_DICTIONARY, StrId::STR_CREATE_CLIPPING, StrId::STR_ROTATE_FLIP},
            "longPressBackAction", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues(
                {InkOptimumSettings::LONG_MENU_OFF, InkOptimumSettings::LONG_MENU_SLEEP,
                 InkOptimumSettings::LONG_MENU_TOGGLE_BOOKMARK, InkOptimumSettings::LONG_MENU_READING_STATS,
                 InkOptimumSettings::LONG_MENU_MARK_FINISHED, InkOptimumSettings::LONG_MENU_REFRESH_SCREEN,
                 InkOptimumSettings::LONG_MENU_CHANGE_FONT, InkOptimumSettings::LONG_MENU_TOGGLE_GUIDE_DOTS,
                 InkOptimumSettings::LONG_MENU_TOGGLE_BIONIC, InkOptimumSettings::LONG_MENU_CYCLE_PAGE_TURN,
                 InkOptimumSettings::LONG_MENU_FILE_TRANSFER,
                 InkOptimumSettings::LONG_MENU_CALIBRE_WIRELESS, InkOptimumSettings::LONG_MENU_JOIN_NETWORK,
                 InkOptimumSettings::LONG_MENU_CREATE_HOTSPOT, InkOptimumSettings::LONG_MENU_SCREENSHOT,
                 InkOptimumSettings::LONG_MENU_TOGGLE_DARK_MODE, InkOptimumSettings::LONG_MENU_FOOTNOTES,
                 InkOptimumSettings::LONG_MENU_FILE_BROWSER, InkOptimumSettings::LONG_MENU_SYNC_PROGRESS,
                 InkOptimumSettings::LONG_MENU_QUICK_SYNC,
                 InkOptimumSettings::LONG_MENU_DICTIONARY_LOOKUP, InkOptimumSettings::LONG_MENU_CREATE_CLIPPING,
                 InkOptimumSettings::LONG_MENU_ROTATE_FLIP}));
    add(SettingInfo::Enum(StrId::STR_HOME_DOUBLE_PRESS_ACTION, &InkOptimumSettings::homeDoublePressAction,
                          {StrId::STR_IGNORE,
                           StrId::STR_SLEEP,
                           StrId::STR_QUICK_RESUME_TIMEOUT,
                           StrId::STR_PAGE_TURN,
                           StrId::STR_TOGGLE_BOOKMARK,
                           StrId::STR_READING_STATS,
                           StrId::STR_MARK_FINISHED,
                           StrId::STR_FORCE_REFRESH,
                           StrId::STR_REINFORCE_SCREEN,
                           StrId::STR_CHANGE_FONT,
                           StrId::STR_TOGGLE_GUIDE_DOTS,
                           StrId::STR_TOGGLE_BIONIC_READING,
                           StrId::STR_CYCLE_PAGE_TURN,
                           StrId::STR_FILE_TRANSFER,
                           StrId::STR_CALIBRE_WIRELESS,
                           StrId::STR_JOIN_NETWORK,
                           StrId::STR_CREATE_HOTSPOT,
                           StrId::STR_SCREENSHOT_BUTTON,
                           StrId::STR_READER_DARK_MODE,
                           StrId::STR_FOOTNOTES,
                           StrId::STR_BROWSE_FILES,
                           StrId::STR_DICTIONARY,
                           StrId::STR_CREATE_CLIPPING,
                           StrId::STR_MENU,
                           StrId::STR_FRONTLIGHT},
                          "homeDoublePressAction", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues({InkOptimumSettings::IGNORE,
                                InkOptimumSettings::SLEEP,
                                InkOptimumSettings::QUICK_RESUME_SLEEP,
                                InkOptimumSettings::PAGE_TURN,
                                InkOptimumSettings::TOGGLE_BOOKMARK,
                                InkOptimumSettings::READING_STATS,
                                InkOptimumSettings::MARK_FINISHED,
                                InkOptimumSettings::FORCE_REFRESH,
                                InkOptimumSettings::REINFORCE_SCREEN,
                                InkOptimumSettings::TOGGLE_FONT,
                                InkOptimumSettings::TOGGLE_GUIDE_DOTS,
                                InkOptimumSettings::TOGGLE_BIONIC_READING,
                                InkOptimumSettings::CYCLE_PAGE_TURN,
                                InkOptimumSettings::FILE_TRANSFER,
                                InkOptimumSettings::CALIBRE_WIRELESS,
                                InkOptimumSettings::JOIN_NETWORK,
                                InkOptimumSettings::CREATE_HOTSPOT,
                                InkOptimumSettings::SCREENSHOT,
                                InkOptimumSettings::TOGGLE_DARK_MODE,
                                InkOptimumSettings::FOOTNOTES,
                                InkOptimumSettings::FILE_BROWSER,
                                InkOptimumSettings::DICTIONARY_LOOKUP,
                                InkOptimumSettings::CREATE_CLIPPING,
                                InkOptimumSettings::OPEN_READER_MENU,
                                InkOptimumSettings::TOGGLE_FRONTLIGHT}));
    add(SettingInfo::Enum(StrId::STR_HOME_LONG_PRESS_ACTION, &InkOptimumSettings::homeLongPressAction,
                          {StrId::STR_IGNORE,
                           StrId::STR_SLEEP,
                           StrId::STR_QUICK_RESUME_TIMEOUT,
                           StrId::STR_PAGE_TURN,
                           StrId::STR_TOGGLE_BOOKMARK,
                           StrId::STR_READING_STATS,
                           StrId::STR_MARK_FINISHED,
                           StrId::STR_FORCE_REFRESH,
                           StrId::STR_REINFORCE_SCREEN,
                           StrId::STR_CHANGE_FONT,
                           StrId::STR_TOGGLE_GUIDE_DOTS,
                           StrId::STR_TOGGLE_BIONIC_READING,
                           StrId::STR_CYCLE_PAGE_TURN,
                           StrId::STR_FILE_TRANSFER,
                           StrId::STR_CALIBRE_WIRELESS,
                           StrId::STR_JOIN_NETWORK,
                           StrId::STR_CREATE_HOTSPOT,
                           StrId::STR_SCREENSHOT_BUTTON,
                           StrId::STR_READER_DARK_MODE,
                           StrId::STR_FOOTNOTES,
                           StrId::STR_BROWSE_FILES,
                           StrId::STR_DICTIONARY,
                           StrId::STR_CREATE_CLIPPING,
                           StrId::STR_MENU,
                           StrId::STR_FRONTLIGHT},
                          "homeLongPressAction", StrId::STR_CAT_CONTROLS)
            .withEnumRawValues({InkOptimumSettings::IGNORE,
                                InkOptimumSettings::SLEEP,
                                InkOptimumSettings::QUICK_RESUME_SLEEP,
                                InkOptimumSettings::PAGE_TURN,
                                InkOptimumSettings::TOGGLE_BOOKMARK,
                                InkOptimumSettings::READING_STATS,
                                InkOptimumSettings::MARK_FINISHED,
                                InkOptimumSettings::FORCE_REFRESH,
                                InkOptimumSettings::REINFORCE_SCREEN,
                                InkOptimumSettings::TOGGLE_FONT,
                                InkOptimumSettings::TOGGLE_GUIDE_DOTS,
                                InkOptimumSettings::TOGGLE_BIONIC_READING,
                                InkOptimumSettings::CYCLE_PAGE_TURN,
                                InkOptimumSettings::FILE_TRANSFER,
                                InkOptimumSettings::CALIBRE_WIRELESS,
                                InkOptimumSettings::JOIN_NETWORK,
                                InkOptimumSettings::CREATE_HOTSPOT,
                                InkOptimumSettings::SCREENSHOT,
                                InkOptimumSettings::TOGGLE_DARK_MODE,
                                InkOptimumSettings::FOOTNOTES,
                                InkOptimumSettings::FILE_BROWSER,
                                InkOptimumSettings::DICTIONARY_LOOKUP,
                                InkOptimumSettings::CREATE_CLIPPING,
                                InkOptimumSettings::OPEN_READER_MENU,
                                InkOptimumSettings::TOGGLE_FRONTLIGHT}));
    add(SettingInfo::Toggle(StrId::STR_PWR_BTN_FOOTNOTE_BACK, &InkOptimumSettings::pwrBtnFootnoteBack,
                            "pwrBtnFootnoteBack", StrId::STR_CAT_CONTROLS));

    // --- System ---
    add(SettingInfo::String(StrId::STR_DEVICE_NAME, SETTINGS.deviceName, sizeof(SETTINGS.deviceName), "deviceName",
                            StrId::STR_CAT_SYSTEM));
    add(SettingInfo::String(StrId::STR_WEB_PASSWORD, SETTINGS.webPassword, sizeof(SETTINGS.webPassword), "webPassword",
                            StrId::STR_CAT_SYSTEM)
            .withObfuscated());
    add(SettingInfo::Value(
        StrId::STR_TIME_TO_SLEEP, &InkOptimumSettings::sleepTimeoutMinutes,
        {InkOptimumSettings::MIN_SLEEP_TIMEOUT_MINUTES, InkOptimumSettings::MAX_SLEEP_TIMEOUT_MINUTES, 1},
        "sleepTimeoutMinutes", StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_AP_PASSWORD, &InkOptimumSettings::apPasswordEnabled, "apPasswordEnabled",
                            StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_SHOW_HIDDEN_FILES, &InkOptimumSettings::showHiddenFiles, "showHiddenFiles",
                            StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_RECYCLE_BIN, &InkOptimumSettings::recycleBin, "recycleBin",
                            StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_HIDE_FILE_EXTENSION, &InkOptimumSettings::hideFileExtension, "hideFileExtension",
                            StrId::STR_CAT_SYSTEM, /*invertedToggleDisplay=*/true));
    add(SettingInfo::Enum(StrId::STR_FILE_BROWSER_DISPLAY, &InkOptimumSettings::fileBrowserDisplay,
                          {StrId::STR_FILE_BROWSER_DISPLAY_1_LINE, StrId::STR_FILE_BROWSER_DISPLAY_2_LINES},
                          "fileBrowserDisplay", StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_REMOVE_READ_FROM_RECENTS, &InkOptimumSettings::removeReadBooksFromRecents,
                            "removeReadBooksFromRecents", StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_MOVE_FINISHED_TO_READ, &InkOptimumSettings::moveFinishedToReadFolder,
                            "moveFinishedToReadFolder", StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_AUTO_BACKUP_STATS, &InkOptimumSettings::autoBackupStats, "autoBackupStats",
                            StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Value(StrId::STR_IDLE_TIME_THRESHOLD, &InkOptimumSettings::readingIdleTimeThresholdUnits,
                           {InkOptimumSettings::MIN_READING_IDLE_TIME_THRESHOLD_UNITS,
                            InkOptimumSettings::MAX_READING_IDLE_TIME_THRESHOLD_UNITS, 1},
                           "readingIdleTimeThresholdUnits", StrId::STR_CAT_SYSTEM));
#ifdef INKOPTIMUM_ENABLE_READING_STATS_TOGGLE
    add(SettingInfo::Toggle(StrId::STR_TRACK_READING_STATS, &InkOptimumSettings::trackReadingStats, "trackReadingStats",
                            StrId::STR_CAT_SYSTEM));
#endif

    // --- KOReader Sync (web-only, uses KOReaderCredentialStore) ---
    add(SettingInfo::DynamicString(
        StrId::STR_KOREADER_USERNAME, [] { return KOREADER_STORE.getUsername(); },
        [](const std::string& v) {
          KOREADER_STORE.setCredentials(v, KOREADER_STORE.getPassword());
          KOREADER_STORE.saveToFile();
        },
        "koUsername", StrId::STR_KOREADER_SYNC));
    add(SettingInfo::DynamicString(
        StrId::STR_KOREADER_PASSWORD, [] { return KOREADER_STORE.getPassword(); },
        [](const std::string& v) {
          KOREADER_STORE.setCredentials(KOREADER_STORE.getUsername(), v);
          KOREADER_STORE.saveToFile();
        },
        "koPassword", StrId::STR_KOREADER_SYNC)
            .withObfuscated());
    add(SettingInfo::DynamicString(
        StrId::STR_SYNC_SERVER_URL, [] { return KOREADER_STORE.getServerUrl(); },
        [](const std::string& v) {
          KOREADER_STORE.setServerUrl(v);
          KOREADER_STORE.saveToFile();
        },
        "koServerUrl", StrId::STR_KOREADER_SYNC));
    add(SettingInfo::DynamicEnum(
        StrId::STR_DOCUMENT_MATCHING, {StrId::STR_FILENAME, StrId::STR_BINARY},
        [] { return static_cast<uint8_t>(KOREADER_STORE.getMatchMethod()); },
        [](uint8_t v) {
          KOREADER_STORE.setMatchMethod(static_cast<DocumentMatchMethod>(v));
          KOREADER_STORE.saveToFile();
        },
        "koMatchMethod", StrId::STR_KOREADER_SYNC));

    // --- Status Bar Settings (web-only, uses StatusBarSettingsActivity) ---
    // Three values: hidden, chapter-relative, and whole-book.  This must be
    // an enum (not a binary toggle), otherwise JSON loading clamps "By book"
    // (raw value 2) back to "By chapter" after a deep-sleep reboot.
    add(SettingInfo::Enum(StrId::STR_CHAPTER_PAGE_COUNT, &InkOptimumSettings::statusBarChapterPageCount,
                          {StrId::STR_HIDE, StrId::STR_PAGE_COUNT_MODE_CHAPTER, StrId::STR_PAGE_COUNT_MODE_BOOK},
                          "statusBarChapterPageCount", StrId::STR_CUSTOMISE_STATUS_BAR));
    add(SettingInfo::Toggle(StrId::STR_BOOK_PROGRESS_PERCENTAGE, &InkOptimumSettings::statusBarBookProgressPercentage,
                            "statusBarBookProgressPercentage", StrId::STR_CUSTOMISE_STATUS_BAR));
    add(SettingInfo::Enum(StrId::STR_PROGRESS_BAR, &InkOptimumSettings::statusBarProgressBar,
                          {StrId::STR_HIDE, StrId::STR_BOOK, StrId::STR_CHAPTER}, "statusBarProgressBar",
                          StrId::STR_CUSTOMISE_STATUS_BAR)
            .withEnumRawValues({InkOptimumSettings::HIDE_PROGRESS, InkOptimumSettings::BOOK_PROGRESS,
                                InkOptimumSettings::CHAPTER_PROGRESS}));
    add(SettingInfo::Enum(StrId::STR_PROGRESS_BAR_THICKNESS, &InkOptimumSettings::statusBarProgressBarThickness,
                          {StrId::STR_PROGRESS_BAR_THIN, StrId::STR_PROGRESS_BAR_MEDIUM, StrId::STR_PROGRESS_BAR_THICK},
                          "statusBarProgressBarThickness", StrId::STR_CUSTOMISE_STATUS_BAR));
    add(SettingInfo::Enum(StrId::STR_STATUS_BAR_TEXT_SIZE, &InkOptimumSettings::statusBarTextSize,
                          {StrId::STR_SMALL, StrId::STR_MEDIUM, StrId::STR_LARGE}, "statusBarTextSize",
                          StrId::STR_CUSTOMISE_STATUS_BAR));
    add(SettingInfo::Enum(StrId::STR_TITLE, &InkOptimumSettings::statusBarTitle,
                          {StrId::STR_HIDE, StrId::STR_BOOK, StrId::STR_CHAPTER, StrId::STR_SECTION_TITLE}, "statusBarTitle",
                          StrId::STR_CUSTOMISE_STATUS_BAR)
            .withEnumRawValues(
                {InkOptimumSettings::HIDE_TITLE, InkOptimumSettings::BOOK_TITLE, InkOptimumSettings::CHAPTER_TITLE,
                 InkOptimumSettings::SECTION_TITLE}));
    add(SettingInfo::Enum(StrId::STR_TIME_LEFT, &InkOptimumSettings::statusBarTimeLeft,
                          {StrId::STR_HIDE, StrId::STR_CHAPTER, StrId::STR_BOOK}, "statusBarTimeLeft",
                          StrId::STR_CUSTOMISE_STATUS_BAR));
    add(SettingInfo::Toggle(StrId::STR_BATTERY, &InkOptimumSettings::statusBarBattery, "statusBarBattery",
                            StrId::STR_CUSTOMISE_STATUS_BAR));
    add(SettingInfo::Toggle(StrId::STR_STATUS_BAR_CENTERED, &InkOptimumSettings::statusBarCentered,
                            "statusBarCentered", StrId::STR_CUSTOMISE_STATUS_BAR));
    add(SettingInfo::Enum(StrId::STR_STATUS_BAR_SEPARATOR, &InkOptimumSettings::statusBarSeparator,
                          {StrId::STR_SEP_BULLET, StrId::STR_SEP_DASH, StrId::STR_SEP_PIPE, StrId::STR_SEP_MIDDLE_DOT},
                          "statusBarSeparator", StrId::STR_CUSTOMISE_STATUS_BAR));
    add(SettingInfo::Enum(StrId::STR_XTC_STATUS_BAR, &InkOptimumSettings::xtcStatusBarMode,
                          {StrId::STR_HIDE, StrId::STR_BOTTOM, StrId::STR_TOP}, "xtcStatusBarMode",
                          StrId::STR_CUSTOMISE_STATUS_BAR));
    // Clock detail entries live under System > Device in the device UI.
    // Range 0..104 = quarter-hour steps from UTC-12:00 to UTC+14:00, biased by 48.
    add(SettingInfo::Value(StrId::STR_CLOCK_UTC_OFFSET, &InkOptimumSettings::clockUtcOffsetQ, {0, 104, 1},
                           "clockUtcOffsetQ", StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_CLOCK_AUTO_OFFSET, &InkOptimumSettings::clockAutoOffset, "clockAutoOffset",
                            StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_USE_BOOK_METADATA, &InkOptimumSettings::libraryUseMetadata,
                            "libraryUseMetadata", StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_PLUGINS, &InkOptimumSettings::pluginsEnabled, "pluginsEnabled",
                            StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Enum(StrId::STR_TLS_MODE, &InkOptimumSettings::tlsMode,
                          {StrId::STR_TLS_TOFU, StrId::STR_TLS_STRICT, StrId::STR_TLS_OFF}, "tlsMode",
                          StrId::STR_CAT_SYSTEM));
    // Persistence helper (hidden from the menu): the one-time plugin-folder check already ran.
    add(SettingInfo::Value(StrId::STR_PLUGINS, &InkOptimumSettings::pluginsMigrated, {0, 1, 1}, "pluginsMigrated"));
    add(SettingInfo::Enum(StrId::STR_LIB_VIEW, &InkOptimumSettings::libraryView,
                          {StrId::STR_LIB_VIEW_NAMES, StrId::STR_LIB_VIEW_DETAILS, StrId::STR_LIB_VIEW_COVERS},
                          "libraryView", StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Enum(StrId::STR_WIFI_TX_POWER, &InkOptimumSettings::wifiTxPower,
                          {StrId::STR_WIFI_POWER_MAX, StrId::STR_WIFI_POWER_15, StrId::STR_WIFI_POWER_11,
                           StrId::STR_WIFI_POWER_8, StrId::STR_WIFI_POWER_5},
                          "wifiTxPower", StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Enum(StrId::STR_CLOCK_FORMAT, &InkOptimumSettings::clockFormat,
                          {StrId::STR_CLOCK_FORMAT_24H, StrId::STR_CLOCK_FORMAT_12H}, "clockFormat",
                          StrId::STR_CAT_SYSTEM));
    add(SettingInfo::Toggle(StrId::STR_CLOCK_POWER_SAVING, &InkOptimumSettings::clockPowerSaving, "clockPowerSaving",
                            StrId::STR_CAT_SYSTEM));
    // Persistence helper (hidden from the menu): the face the Clock app shows.
    add(SettingInfo::Value(StrId::STR_CLOCK_FACE, &InkOptimumSettings::clockFace, {0, 3, 1}, "clockFace"));
    // Persistence flag for NTP debounce. Resetting from the web UI forces a re-sync
    // on next WiFi connect, which is useful when crossing time zones.
    add(SettingInfo::Toggle(StrId::STR_CLOCK_SYNCED, &InkOptimumSettings::clockHasBeenSynced, "clockHasBeenSynced",
                            StrId::STR_CAT_SYSTEM));
    // X3 and X4 Classic both have a QMI8658. Keep tilt controls visible
    // even after a transient boot-time I2C probe failure; sensor activity
    // remains guarded by HalTiltSensor::isAvailable().
    if (gpio.deviceIsX3() || BoardConfig::isX4Classic()) {
      for (auto& setting : v) {
        if (setting.nameId == StrId::STR_SHORT_PWR_BTN || setting.nameId == StrId::STR_LONG_PRESS_ACTION ||
            setting.nameId == StrId::STR_DOUBLE_PWR_BTN || setting.nameId == StrId::STR_LONG_PRESS_MENU_ACTION ||
            setting.nameId == StrId::STR_LONG_PRESS_BACK_ACTION) {
          const uint8_t rawValue =
              setting.nameId == StrId::STR_LONG_PRESS_MENU_ACTION || setting.nameId == StrId::STR_LONG_PRESS_BACK_ACTION
                  ? static_cast<uint8_t>(InkOptimumSettings::LONG_MENU_TOGGLE_TILT_PAGE_TURN)
                  : static_cast<uint8_t>(InkOptimumSettings::TOGGLE_TILT_PAGE_TURN);
          insertEnumOptionAfter(setting, StrId::STR_CYCLE_PAGE_TURN, StrId::STR_TILT_PAGE_TURN, rawValue);
        }
      }
      auto shortPowerButtonIt = std::find_if(
          v.begin(), v.end(), [](const SettingInfo& setting) { return setting.nameId == StrId::STR_SHORT_PWR_BTN; });
      if (shortPowerButtonIt != v.end()) {
        auto insertPos = v.insert(shortPowerButtonIt + 1,
                                  SettingInfo::Toggle(StrId::STR_TILT_PAGE_TURN, &InkOptimumSettings::tiltPageTurn,
                                                      "tiltPageTurn", StrId::STR_CAT_CONTROLS));
        v.insert(
            insertPos + 1,
            SettingInfo::Enum(StrId::STR_TILT_PAGE_TURN_DIRECTION, &InkOptimumSettings::tiltPageTurnDirection,
                              {StrId::STR_TILT_DIRECTION_LEFT_RIGHT, StrId::STR_TILT_DIRECTION_LEFT_RIGHT_INVERTED,
                               StrId::STR_TILT_DIRECTION_FORWARD_BACK, StrId::STR_TILT_DIRECTION_FORWARD_BACK_INVERTED},
                              "tiltPageTurnDirection", StrId::STR_CAT_CONTROLS));
      }
    }
    return v;
  }();

  std::vector<SettingInfo> v = baseList;
  if (registry && registry->getFamilyCount() > 0) {
    auto it = std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_FONT_FAMILY; });
    if (it != v.end()) {
      *it = buildFontFamilySetting(registry);
    }
    auto fontSizeIt =
        std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_FONT_SIZE; });
    if (fontSizeIt != v.end()) {
      *fontSizeIt = buildFontSizeSetting(registry);
    }
  }
  // X4 Pro has a single full-screen Night Mode. Its book renderer uses the
  // same global inversion, so the legacy reader-only Dark Mode setting would
  // expose a second, conflicting switch in on-device Settings.
  if (BoardConfig::isX4Pro()) {
    v.erase(std::remove_if(v.begin(), v.end(), [](const SettingInfo& s) {
              return s.nameId == StrId::STR_READER_DARK_MODE;
            }),
            v.end());
  } else {
    // The schedule drives the X4 Pro's global inversion; elsewhere there is nothing for it to switch.
    v.erase(std::remove_if(v.begin(), v.end(), [](const SettingInfo& s) {
              return s.nameId == StrId::STR_NIGHT_MODE_SCHEDULE || s.nameId == StrId::STR_NIGHT_FROM_HOUR ||
                     s.nameId == StrId::STR_NIGHT_UNTIL_HOUR;
            }),
            v.end());
  }

  // X4 Pro-only capacitive Home key shortcuts. Remove the settings entirely
  // from X3/X4 (including web settings) where no such key exists.
  if (!BoardConfig::isX4Pro()) {
    v.erase(std::remove_if(v.begin(), v.end(), [](const SettingInfo& s) {
              return s.nameId == StrId::STR_HOME_DOUBLE_PRESS_ACTION ||
                     s.nameId == StrId::STR_HOME_LONG_PRESS_ACTION;
            }),
            v.end());
  }

  // The UC8253 no-flash reinforcement waveform is exclusive to X3.
  // Never advertise its button action on X4, X4 Classic or X4 Pro, including
  // the Power and capacitive Home button assignment menus.
  if (!gpio.deviceIsX3()) {
    for (auto& setting : v) {
      if (setting.nameId == StrId::STR_SHORT_PWR_BTN ||
          setting.nameId == StrId::STR_LONG_PRESS_ACTION ||
          setting.nameId == StrId::STR_DOUBLE_PWR_BTN ||
          setting.nameId == StrId::STR_HOME_DOUBLE_PRESS_ACTION ||
          setting.nameId == StrId::STR_HOME_LONG_PRESS_ACTION) {
        removeEnumRawValue(setting, static_cast<uint8_t>(InkOptimumSettings::REINFORCE_SCREEN));
      }
    }
  }

  // Frontlight hardware is an X4 Pro feature. Keep the power-button action
  // out of X3/X4 menus where it would be a no-op.
  if (!BoardConfig::isX4Pro()) {
    auto shortPowerIt =
        std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_SHORT_PWR_BTN; });
    if (shortPowerIt != v.end()) {
      removeEnumRawValue(*shortPowerIt, static_cast<uint8_t>(InkOptimumSettings::TOGGLE_FRONTLIGHT));
    }
    for (auto& setting : v) {
      if (setting.nameId == StrId::STR_DOUBLE_PWR_BTN) {
        removeEnumRawValue(setting, static_cast<uint8_t>(InkOptimumSettings::TOGGLE_FRONTLIGHT));
      }
    }
  }

  if (!gpio.deviceIsX3()) {
    auto sleepScreenIt =
        std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_SLEEP_SCREEN; });
    if (sleepScreenIt != v.end()) {
      removeEnumRawValue(*sleepScreenIt, static_cast<uint8_t>(InkOptimumSettings::MINIMAL_STATS_SLEEP));
    }
  }
  if (SETTINGS.clockDisabled) {
    // Calendar needs a real clock to be meaningful - hide it from the picker
    // once the user has turned the clock off (X4-only setting).
    auto sleepScreenIt =
        std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_SLEEP_SCREEN; });
    if (sleepScreenIt != v.end()) {
      removeEnumRawValue(*sleepScreenIt, static_cast<uint8_t>(InkOptimumSettings::CALENDAR_SLEEP));
      removeEnumRawValue(*sleepScreenIt, static_cast<uint8_t>(InkOptimumSettings::CALENDAR_SLEEP_INVERTED));
      removeEnumRawValue(*sleepScreenIt, static_cast<uint8_t>(InkOptimumSettings::CALENDAR_SLEEP_LANDSCAPE));
      removeEnumRawValue(*sleepScreenIt, static_cast<uint8_t>(InkOptimumSettings::CALENDAR_SLEEP_LANDSCAPE_INVERTED));
    }
  }
  return v;
}

inline std::vector<SettingInfo> buildGroupedReaderSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> readerSettings;
  readerSettings.reserve(22);

  auto addReaderSetting = [&](StrId nameId) {
    const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                                 [nameId](const auto& setting) { return setting.nameId == nameId; });
    if (it != allSettings.end()) {
      readerSettings.push_back(*it);
    }
  };

  readerSettings.push_back(SettingInfo::SectionHeader(StrId::STR_READER_FONT_OPTIONS));
  addReaderSetting(StrId::STR_FONT_FAMILY);
  addReaderSetting(StrId::STR_FONT_SIZE);

  readerSettings.push_back(SettingInfo::SectionHeader(StrId::STR_READER_PAGE_LAYOUT));
  addReaderSetting(StrId::STR_LINE_SPACING);
  addReaderSetting(StrId::STR_SCREEN_MARGIN);
  addReaderSetting(StrId::STR_PARA_ALIGNMENT);
  addReaderSetting(StrId::STR_EXTRA_SPACING);
  addReaderSetting(StrId::STR_FORCE_PARAGRAPH_INDENTS);
  addReaderSetting(StrId::STR_WORD_SPACING);
  addReaderSetting(StrId::STR_LETTER_SPACING);

  readerSettings.push_back(SettingInfo::SectionHeader(StrId::STR_READER_BOOK_STYLING));
  addReaderSetting(StrId::STR_EMBEDDED_STYLE);
  addReaderSetting(StrId::STR_HYPHENATION);
  addReaderSetting(StrId::STR_TEXT_AA);
  addReaderSetting(StrId::STR_IMAGES);

  readerSettings.push_back(SettingInfo::SectionHeader(StrId::STR_READER_READING_AIDS));
  addReaderSetting(StrId::STR_BIONIC_READING);
  addReaderSetting(StrId::STR_VERTICAL_TEXT);
  addReaderSetting(StrId::STR_GUIDE_READING);

  readerSettings.push_back(SettingInfo::SectionHeader(StrId::STR_READER_UI));
  addReaderSetting(StrId::STR_ORIENTATION);
  addReaderSetting(StrId::STR_PUBLISHER_PAGE_NUMBERS);
  readerSettings.push_back(SettingInfo::Action(StrId::STR_CUSTOMISE_STATUS_BAR, SettingAction::CustomiseStatusBar));

  return readerSettings;
}

inline void addSettingByName(std::vector<SettingInfo>& target, const std::vector<SettingInfo>& allSettings,
                             StrId nameId) {
  const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                               [nameId](const auto& setting) { return setting.nameId == nameId; });
  if (it != allSettings.end()) {
    target.push_back(*it);
  }
}

inline std::vector<SettingInfo> buildReaderSettingsParentList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> readerSettings;
  readerSettings.reserve(9);
  readerSettings.push_back(SettingInfo::Submenu(StrId::STR_READER_FONT_OPTIONS, SettingAction::ReaderFontOptions));
  readerSettings.push_back(SettingInfo::Submenu(StrId::STR_READER_PAGE_LAYOUT, SettingAction::ReaderPageLayout));
  readerSettings.push_back(SettingInfo::Action(StrId::STR_CUSTOMISE_STATUS_BAR, SettingAction::CustomiseStatusBar));
  addSettingByName(readerSettings, allSettings, StrId::STR_PUBLISHER_PAGE_NUMBERS);
  addSettingByName(readerSettings, allSettings, StrId::STR_READER_DARK_MODE);
  addSettingByName(readerSettings, allSettings, StrId::STR_EMBEDDED_STYLE);
  addSettingByName(readerSettings, allSettings, StrId::STR_IMAGES);
  addSettingByName(readerSettings, allSettings, StrId::STR_BIONIC_READING);
  addSettingByName(readerSettings, allSettings, StrId::STR_GUIDE_READING);
  if (!SETTINGS.clockDisabled && halClock.isAvailable()) {
    addSettingByName(readerSettings, allSettings, StrId::STR_READER_CLOCK_POSITION);
  }
  return readerSettings;
}

inline std::vector<SettingInfo> buildReaderFontSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(5);
  addSettingByName(settings, allSettings, StrId::STR_FONT_FAMILY);
  addSettingByName(settings, allSettings, StrId::STR_FONT_SIZE);
  addSettingByName(settings, allSettings, StrId::STR_TEXT_AA);
  return settings;
}

inline std::vector<SettingInfo> buildReaderPageLayoutSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(6);
  addSettingByName(settings, allSettings, StrId::STR_ORIENTATION);
  addSettingByName(settings, allSettings, StrId::STR_LINE_SPACING);
  addSettingByName(settings, allSettings, StrId::STR_SCREEN_MARGIN);
  addSettingByName(settings, allSettings, StrId::STR_PARA_ALIGNMENT);
  addSettingByName(settings, allSettings, StrId::STR_HYPHENATION);
  addSettingByName(settings, allSettings, StrId::STR_EXTRA_SPACING);
  addSettingByName(settings, allSettings, StrId::STR_FORCE_PARAGRAPH_INDENTS);
  return settings;
}

inline void addSettingByKey(std::vector<SettingInfo>& target, const std::vector<SettingInfo>& allSettings,
                            const char* key) {
  const auto it = std::find_if(allSettings.begin(), allSettings.end(), [key](const auto& setting) {
    return setting.key && std::strcmp(setting.key, key) == 0;
  });
  if (it != allSettings.end()) {
    target.push_back(*it);
  }
}

inline bool hasSettingByName(const std::vector<SettingInfo>& allSettings, StrId nameId) {
  return std::any_of(allSettings.begin(), allSettings.end(),
                     [nameId](const auto& setting) { return setting.nameId == nameId; });
}

inline std::vector<SettingInfo> buildControlsSettingsParentList(const std::vector<SettingInfo>& allSettings) {
  const bool hasTiltPageTurnSetting = hasSettingByName(allSettings, StrId::STR_TILT_PAGE_TURN);
  const bool hasTiltPageTurnDirectionSetting = hasSettingByName(allSettings, StrId::STR_TILT_PAGE_TURN_DIRECTION);

  std::vector<SettingInfo> settings;
  settings.reserve(6 + (BoardConfig::isX4Pro() ? 1u : 0u) + (hasTiltPageTurnSetting ? 1u : 0u) +
                   (hasTiltPageTurnDirectionSetting ? 1u : 0u));
  // Touch reader controls only make sense on the touchscreen X4 Pro.
  // X3/X4 are buttons-only devices, so do not expose a dead setting there.
  if (BoardConfig::isX4Pro()) {
    addSettingByName(settings, allSettings, StrId::STR_TOUCH_READER_CONTROLS);
  }
  settings.push_back(SettingInfo::Submenu(StrId::STR_POWER_BUTTON, SettingAction::ControlsPowerButton));
  if (BoardConfig::isX4Pro()) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_HOME_BUTTON, SettingAction::ControlsHomeButton));
  }
  // X4 Pro has no physical front buttons; do not expose a dead remapping submenu.
  if (!BoardConfig::isX4Pro()) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_FRONT_BUTTONS, SettingAction::ControlsFrontButtons));
  }
  settings.push_back(SettingInfo::Submenu(StrId::STR_SIDE_BUTTONS, SettingAction::ControlsSideButtons));
  if (hasTiltPageTurnSetting) addSettingByName(settings, allSettings, StrId::STR_TILT_PAGE_TURN);
  if (hasTiltPageTurnDirectionSetting) addSettingByName(settings, allSettings, StrId::STR_TILT_PAGE_TURN_DIRECTION);
  settings.push_back(SettingInfo::Action(StrId::STR_BUTTON_SETTINGS_SAVE, SettingAction::BackupButtons));
  settings.push_back(SettingInfo::Action(StrId::STR_BUTTON_SETTINGS_RESTORE, SettingAction::RestoreButtons));
  return settings;
}

inline std::vector<SettingInfo> buildControlsPowerSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(5);
  addSettingByName(settings, allSettings, StrId::STR_POWER_WAKE);
  addSettingByName(settings, allSettings, StrId::STR_SHORT_PWR_BTN);
  addSettingByName(settings, allSettings, StrId::STR_LONG_PRESS_ACTION);
  addSettingByName(settings, allSettings, StrId::STR_DOUBLE_PWR_BTN);
  if (SETTINGS.shortPwrBtn == InkOptimumSettings::SHORT_PWRBTN::FOOTNOTES ||
      SETTINGS.longPwrBtn == InkOptimumSettings::SHORT_PWRBTN::FOOTNOTES ||
      SETTINGS.longPressMenuAction == InkOptimumSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_FOOTNOTES ||
      SETTINGS.longPressBackAction == InkOptimumSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_FOOTNOTES) {
    addSettingByName(settings, allSettings, StrId::STR_PWR_BTN_FOOTNOTE_BACK);
  }
  return settings;
}

inline std::vector<SettingInfo> buildControlsHomeButtonSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(2);
  addSettingByName(settings, allSettings, StrId::STR_HOME_DOUBLE_PRESS_ACTION);
  addSettingByName(settings, allSettings, StrId::STR_HOME_LONG_PRESS_ACTION);
  return settings;
}

inline std::vector<SettingInfo> buildControlsFrontButtonSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(6);
  settings.push_back(SettingInfo::Action(StrId::STR_REMAP_FRONT_BUTTONS, SettingAction::RemapFrontButtons));
  settings.push_back(
      SettingInfo::Action(StrId::STR_REMAP_FRONT_BUTTONS_READER, SettingAction::RemapFrontButtonsReader));
  addSettingByKey(settings, allSettings, "frontButtonOrientationAware");
  addSettingByName(settings, allSettings, StrId::STR_LONG_PRESS_BEHAVIOR);
  addSettingByName(settings, allSettings, StrId::STR_LONG_PRESS_BACK_ACTION);
  addSettingByName(settings, allSettings, StrId::STR_LONG_PRESS_MENU_ACTION);
  return settings;
}

inline std::vector<SettingInfo> buildControlsSideButtonSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(3);
  addSettingByName(settings, allSettings, StrId::STR_SIDE_BTN_LAYOUT);
  addSettingByKey(settings, allSettings, "sideButtonOrientationAware");
  addSettingByName(settings, allSettings, StrId::STR_SIDE_BTN_LONG_PRESS);
  return settings;
}

inline std::vector<SettingInfo> buildGroupedDisplaySettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> displaySettings;
  displaySettings.reserve(8);

  auto addDisplaySetting = [&](StrId nameId) {
    const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                                 [nameId](const auto& setting) { return setting.nameId == nameId; });
    if (it != allSettings.end()) {
      displaySettings.push_back(*it);
    }
  };

  displaySettings.push_back(SettingInfo::Submenu(StrId::STR_DISPLAY_SLEEP_SCREEN, SettingAction::DisplaySleepScreen));
  addDisplaySetting(StrId::STR_HIDE_BATTERY);

  // Keep the master X4 clock switch visible so the clock can be enabled again,
  // but hide all subordinate clock-display options while it is disabled.
  if (halClock.isAvailable() && !SETTINGS.clockDisabled) {
    addDisplaySetting(StrId::STR_HIDE_CLOCK);
  }
  if (!gpio.deviceIsX3()) {
    addDisplaySetting(StrId::STR_CLOCK_DISABLED);
  }

  if (gpio.deviceIsX3()) {
    displaySettings.push_back(SettingInfo::Submenu(StrId::STR_REFRESH_ACTION, SettingAction::DisplayScreenCleanup));
  } else {
    addDisplaySetting(StrId::STR_REFRESH_FREQ);
  }
  addDisplaySetting(StrId::STR_UI_THEME);
  addDisplaySetting(StrId::STR_LYRA_THREE_COVERS);
  if (SETTINGS.uiTheme == InkOptimumSettings::OPTIMUM) {
    const auto skinNames = OptimumSkinStore::scan();
    if (!skinNames.empty()) displaySettings.push_back(buildOptimumSkinSetting(skinNames));
  }
  addDisplaySetting(StrId::STR_UI_TEXT_SIZE);
  addDisplaySetting(StrId::STR_RECENT_BOOKS_VIEW);
  addDisplaySetting(StrId::STR_SHOW_HOME_SEARCH);
  addDisplaySetting(StrId::STR_SUNLIGHT_FADING_FIX);

  return displaySettings;
}

// The X3 frequency belongs to Screen Cleanup and is meaningful only when
// automatic full flashing is selected. Non-X3 devices retain their direct
// frequency setting in the Display category.
inline std::vector<SettingInfo> buildDisplayScreenCleanupSettingsList(
    const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  // Keep the row order stable while a selection is being changed. The parent
  // activity rebuilds this list after the modal option picker returns.
  const auto addByName = [&](const StrId name) {
    for (const auto& setting : allSettings) {
      if (setting.nameId == name) {
        settings.push_back(setting);
        break;
      }
    }
  };
  addByName(StrId::STR_REFRESH_ACTION);
  if (SETTINGS.refreshAction == InkOptimumSettings::REFRESH_ACTION_FULL) {
    addByName(StrId::STR_REFRESH_FREQ);
  }
  return settings;
}

inline std::vector<SettingInfo> buildDisplaySleepSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> sleepSettings;
  sleepSettings.reserve(4);

  auto addSleepSetting = [&](StrId nameId, StrId displayNameId) {
    const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                                 [nameId](const auto& setting) { return setting.nameId == nameId; });
    if (it != allSettings.end()) {
      sleepSettings.push_back(*it);
      sleepSettings.back().nameId = displayNameId;
    }
  };

  addSleepSetting(StrId::STR_SLEEP_SCREEN, StrId::STR_SLEEP_SCREEN_WALLPAPER);
  addSleepSetting(StrId::STR_SLEEP_COVER_MODE, StrId::STR_SLEEP_COVER_MODE_SHORT);
  addSleepSetting(StrId::STR_SLEEP_COVER_FILTER, StrId::STR_SLEEP_COVER_FILTER_SHORT);
  if (SETTINGS.sleepScreen == InkOptimumSettings::SLEEP_SCREEN_MODE::CALENDAR_SLEEP ||
      SETTINGS.sleepScreen == InkOptimumSettings::SLEEP_SCREEN_MODE::CALENDAR_SLEEP_INVERTED) {
    addSleepSetting(StrId::STR_CALENDAR_SLEEP_WEATHER, StrId::STR_CALENDAR_SLEEP_WEATHER);
  }
  addSleepSetting(StrId::STR_TIMEOUT_SLEEP_SCREEN, StrId::STR_TIMEOUT_SLEEP_SCREEN);

  return sleepSettings;
}

// Settings root sections (CrossPoint-style): System, Display, Reader, Controls,
// Library, Connectivity. The network rows that used to live under System are in
// buildConnectivitySettingsList(), the file/library rows in buildLibrarySettingsList().
inline std::vector<SettingInfo> buildSystemSettingsParentList(const std::vector<SettingInfo>& /*allSettings*/) {
  std::vector<SettingInfo> systemSettings;
  systemSettings.reserve(8);
  systemSettings.push_back(SettingInfo::Submenu(StrId::STR_SYSTEM_DEVICE, SettingAction::SystemDevice));
  systemSettings.push_back(SettingInfo::Submenu(StrId::STR_READING_STATS, SettingAction::SystemReadingStats));
  systemSettings.push_back(SettingInfo::Action(StrId::STR_BOOK_MENU_SETTINGS, SettingAction::BookMenuSettings));
  systemSettings.push_back(SettingInfo::Action(StrId::STR_PIN_LOCK, SettingAction::PinLock));
  systemSettings.push_back(SettingInfo::Action(StrId::STR_IMPORT_OTHER_FIRMWARE, SettingAction::ImportOtherFirmware));
  systemSettings.push_back(SettingInfo::Action(StrId::STR_CHECK_UPDATES, SettingAction::CheckForUpdates));
  systemSettings.push_back(SettingInfo::Action(StrId::STR_SUPPORT_INKOPTIMUM, SettingAction::SupportInkOptimum));
  return systemSettings;
}

// Connectivity: everything that talks to a network or another device.
inline std::vector<SettingInfo> buildConnectivitySettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(8);
  settings.push_back(SettingInfo::Action(StrId::STR_WIFI_NETWORKS, SettingAction::Network));
  settings.push_back(SettingInfo::Action(StrId::STR_BT_PAGE_TURNER, SettingAction::BluetoothPageTurner));
  settings.push_back(SettingInfo::Action(StrId::STR_KOREADER_SYNC, SettingAction::KOReaderSync));
  settings.push_back(SettingInfo::Action(StrId::STR_OPDS_SERVERS, SettingAction::OPDSBrowser));
  addSettingByName(settings, allSettings, StrId::STR_PLUGINS);
  addSettingByName(settings, allSettings, StrId::STR_TLS_MODE);
  settings.push_back(SettingInfo::Action(StrId::STR_TLS_FORGET, SettingAction::ForgetTlsPins));
  return settings;
}

namespace StorageUsageCalc {
// inline functions defining function-local statics, included from both
// SettingsList.h (the display side) and SettingsActivity.cpp (the "user
// pressed Select" side) - the one-definition rule merges these across
// translation units, so both sides see the same started/ready/cachedUsed
// state without needing a dedicated .cpp file just for three variables.
inline bool& started() { static bool v = false; return v; }
inline std::atomic<bool>& ready() { static std::atomic<bool> v{false}; return v; }
inline uint64_t& cachedUsedBytes() { static uint64_t v = 0; return v; }

// Called when the user selects the "Внутренняя память" row. Idempotent -
// later presses while already running/done do nothing.
inline void start() {
  // cppcheck-suppress knownConditionTrueFalse
  if (started()) return;
  started() = true;
  xTaskCreate(
      [](void*) {
        // The scan needs HalStorage's lock for correctness (SD and the
        // e-ink display share one SPI bus - see HalSpiBus), and there's no
        // way to make that shorter without touching the scan itself. A
        // short delay first lets whatever redraw the button press itself
        // triggers (e.g. the row's own highlight/"Загрузка..." text) go
        // out before this grabs the bus for the ~12s the real scan takes.
        vTaskDelay(pdMS_TO_TICKS(500));
        cachedUsedBytes() = Storage.getCardUsedBytes();
        ready() = true;
        vTaskDelete(nullptr);
      },
      "SdUsageScan", 8192, nullptr, 1, nullptr);  // 4096 B was tight: SdFat + printf on this stack
}

inline std::string display() {
  if (!started()) return std::string(tr(STR_TAP_TO_CALCULATE));
  if (!ready()) return tr(STR_LOADING_POPUP) + std::string("...");

  const uint64_t used = cachedUsedBytes();
  const uint64_t total = Storage.getCardTotalBytes();
  if (total == 0) {
    char usedOnly[32];
    if (used < 1073741824ULL) {
      snprintf(usedOnly, sizeof(usedOnly), "%.0f %s", used / 1048576.0, tr(STR_UNIT_MB_SHORT));
    } else {
      snprintf(usedOnly, sizeof(usedOnly), "%.1f %s", used / 1073741824.0, tr(STR_UNIT_GB_SHORT));
    }
    return std::string(usedOnly);
  }
  char buf[32];
  if (used < 1073741824ULL) {
    // Under 1GB used on a card this size is worth saying in MB - "0 ГБ"
    // (the whole-GB rounding this used before) reads as "couldn't tell",
    // not "barely anything's on here yet".
    snprintf(buf, sizeof(buf), "%.0f %s / %.0f %s", used / 1048576.0, tr(STR_UNIT_MB_SHORT), total / 1073741824.0,
             tr(STR_UNIT_GB_SHORT));
  } else {
    // "%.0f" rather than an integer divide: rounds 1.98GB up to "2 ГБ"
    // instead of truncating to "1 ГБ".
    snprintf(buf, sizeof(buf), "%.0f / %.0f %s", used / 1073741824.0, total / 1073741824.0, tr(STR_UNIT_GB_SHORT));
  }
  return std::string(buf);
}
}  // namespace StorageUsageCalc

inline std::vector<SettingInfo> buildSystemDeviceSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(16);
  addSettingByName(settings, allSettings, StrId::STR_DEVICE_NAME);
  addSettingByName(settings, allSettings, StrId::STR_TIME_TO_SLEEP);
  settings.push_back(SettingInfo::Action(StrId::STR_LANGUAGE, SettingAction::Language));
  settings.push_back(SettingInfo::Action(StrId::STR_UI_FONT, SettingAction::UiFont));
  settings.push_back(SettingInfo::Action(StrId::STR_HYPH_PACKS, SettingAction::HyphenationPacks));
  settings.push_back(SettingInfo::Action(StrId::STR_SCREEN_CALIBRATION, SettingAction::ScreenCalibration));
  addSettingByName(settings, allSettings, StrId::STR_WIFI_TX_POWER);
  addSettingByName(settings, allSettings, StrId::STR_AP_PASSWORD);
  if (!SETTINGS.clockDisabled && halClock.isAvailable()) {
    addSettingByName(settings, allSettings, StrId::STR_CLOCK_FORMAT);
    addSettingByName(settings, allSettings, StrId::STR_CLOCK_UTC_OFFSET);
    settings.push_back(SettingInfo::Action(StrId::STR_CLOCK_SYNC_NOW, SettingAction::ClockSync));
  }

  // Firmware tools sit right above Diagnostics (they used to be on the Diagnostics screen).
  settings.push_back(SettingInfo::Action(StrId::STR_SD_FIRMWARE_UPDATE, SettingAction::SdFirmwareUpdate));
  settings.push_back(SettingInfo::Action(StrId::STR_BOOT_OTHER_SLOT, SettingAction::SwitchOtaSlot));
  settings.push_back(SettingInfo::Action(StrId::STR_EMPTY_TRASH, SettingAction::EmptyTrash));
  settings.push_back(SettingInfo::Action(StrId::STR_SD_FORMAT, SettingAction::FormatSd));
  settings.push_back(SettingInfo::Action(StrId::STR_RESET_DEVICE, SettingAction::ResetDevice));
  settings.push_back(SettingInfo::Action(StrId::STR_DIAGNOSTICS, SettingAction::SystemDiagnostics));
  return settings;
}

inline std::vector<SettingInfo> buildLibrarySettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(7);
  addSettingByName(settings, allSettings, StrId::STR_USE_BOOK_METADATA);
  addSettingByName(settings, allSettings, StrId::STR_SHOW_HIDDEN_FILES);
  addSettingByName(settings, allSettings, StrId::STR_HIDE_FILE_EXTENSION);
  addSettingByName(settings, allSettings, StrId::STR_FILE_BROWSER_DISPLAY);
  addSettingByName(settings, allSettings, StrId::STR_REMOVE_READ_FROM_RECENTS);
  addSettingByName(settings, allSettings, StrId::STR_MOVE_FINISHED_TO_READ);
  settings.push_back(SettingInfo::Action(StrId::STR_CLEAR_READING_CACHE, SettingAction::ClearCache));
  return settings;
}

inline std::vector<SettingInfo> buildSystemReadingStatsSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(3);
  addSettingByName(settings, allSettings, StrId::STR_TRACK_READING_STATS);
  settings.push_back(SettingInfo::Submenu(StrId::STR_ALL_TIME_STATS, SettingAction::SystemGlobalStats));
  addSettingByName(settings, allSettings, StrId::STR_IDLE_TIME_THRESHOLD);
  return settings;
}

inline std::vector<SettingInfo> buildSystemGlobalStatsSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(4);
  if (halClock.isAvailable()) {
    addSettingByName(settings, allSettings, StrId::STR_AUTO_BACKUP_STATS);
  }
  settings.push_back(SettingInfo::Action(StrId::STR_BACKUP_NOW, SettingAction::BackupStats));
  settings.push_back(SettingInfo::Action(StrId::STR_RESTORE_STATS, SettingAction::RestoreStats));
  settings.push_back(SettingInfo::Action(StrId::STR_RESET_ALL_TIME_STATS, SettingAction::ResetGlobalStats));
  return settings;
}
