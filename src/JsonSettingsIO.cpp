#include "JsonSettingsIO.h"

#include <ArduinoJson.h>
#include <BlePageTurnerJson.h>
#ifdef SIMULATOR
#include <ArduinoJsonStringCompat.h>
#endif
#include <HalStorage.h>
#include <Logging.h>
#include <SafeWrite.h>
#include <ObfuscationUtils.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "InkOptimumSettings.h"
#include "InkOptimumState.h"
#include "OpdsProfile.h"
#include "OpdsServerStore.h"
#include "RecentBooksStore.h"
#include "SettingsList.h"
#include "WifiCredentialStore.h"

// Convert legacy settings.
void applyLegacyStatusBarSettings(InkOptimumSettings& settings) {
  switch (static_cast<InkOptimumSettings::STATUS_BAR_MODE>(settings.statusBar)) {
    case InkOptimumSettings::NONE:
      settings.statusBarChapterPageCount = 0;
      settings.statusBarBookProgressPercentage = 0;
      settings.statusBarProgressBar = InkOptimumSettings::HIDE_PROGRESS;
      settings.statusBarTitle = InkOptimumSettings::HIDE_TITLE;
      settings.statusBarBattery = 0;
      break;
    case InkOptimumSettings::NO_PROGRESS:
      settings.statusBarChapterPageCount = 0;
      settings.statusBarBookProgressPercentage = 0;
      settings.statusBarProgressBar = InkOptimumSettings::HIDE_PROGRESS;
      settings.statusBarTitle = InkOptimumSettings::CHAPTER_TITLE;
      settings.statusBarBattery = 1;
      break;
    case InkOptimumSettings::BOOK_PROGRESS_BAR:
      settings.statusBarChapterPageCount = 1;
      settings.statusBarBookProgressPercentage = 0;
      settings.statusBarProgressBar = InkOptimumSettings::BOOK_PROGRESS;
      settings.statusBarTitle = InkOptimumSettings::CHAPTER_TITLE;
      settings.statusBarBattery = 1;
      break;
    case InkOptimumSettings::ONLY_BOOK_PROGRESS_BAR:
      settings.statusBarChapterPageCount = 1;
      settings.statusBarBookProgressPercentage = 0;
      settings.statusBarProgressBar = InkOptimumSettings::BOOK_PROGRESS;
      settings.statusBarTitle = InkOptimumSettings::HIDE_TITLE;
      settings.statusBarBattery = 0;
      break;
    case InkOptimumSettings::CHAPTER_PROGRESS_BAR:
      settings.statusBarChapterPageCount = 0;
      settings.statusBarBookProgressPercentage = 1;
      settings.statusBarProgressBar = InkOptimumSettings::CHAPTER_PROGRESS;
      settings.statusBarTitle = InkOptimumSettings::CHAPTER_TITLE;
      settings.statusBarBattery = 1;
      break;
    case InkOptimumSettings::FULL:
    default:
      settings.statusBarChapterPageCount = 1;
      settings.statusBarBookProgressPercentage = 1;
      settings.statusBarProgressBar = InkOptimumSettings::HIDE_PROGRESS;
      settings.statusBarTitle = InkOptimumSettings::CHAPTER_TITLE;
      settings.statusBarBattery = 1;
      break;
  }
}

bool isEnumRawValueAllowed(const SettingInfo& info, uint8_t value) {
  if (info.enumRawValues.empty()) {
    return value < settingEnumOptionCount(info);
  }
  return std::find(info.enumRawValues.begin(), info.enumRawValues.end(), value) != info.enumRawValues.end();
}

uint8_t defaultEnumRawValue(const SettingInfo& info, uint8_t fieldDefault) {
  if (isEnumRawValueAllowed(info, fieldDefault)) {
    return fieldDefault;
  }
  if (!info.enumRawValues.empty()) {
    return info.enumRawValues.front();
  }
  return 0;
}

bool isSleepScreenSetting(const SettingInfo& info) { return info.key && strcmp(info.key, "sleepScreen") == 0; }

// ---- InkOptimumState ----

namespace {
// A power cut during a save must leave the old or the new content, never an empty file. Readers call
// safewrite::recover() first.
bool writeStateFile(const char* path, const String& json) {
  return safewrite::writeWith<FsFile>(Storage, "JSN", path, [&](FsFile& file) {
    return file.write(json.c_str(), json.length()) == json.length();
  });
}
}  // namespace

bool JsonSettingsIO::saveState(const InkOptimumState& s, const char* path) {
  JsonDocument doc;
  doc["openEpubPath"] = s.openEpubPath;
  doc["favoriteSleepImagePath"] = s.favoriteSleepImagePath;
  doc["timeoutSleepImagePath"] = s.timeoutSleepImagePath;
  doc["preferredSleepFolderPath"] = s.preferredSleepFolderPath;
  JsonArray recentArr = doc["recentSleepImages"].to<JsonArray>();
  for (int i = 0; i < InkOptimumState::SLEEP_RECENT_COUNT; i++) recentArr.add(s.recentSleepImages[i]);
  doc["recentSleepPos"] = s.recentSleepPos;
  doc["recentSleepFill"] = s.recentSleepFill;
  doc["readerActivityLoadCount"] = s.readerActivityLoadCount;
  doc["lastSleepFromReader"] = s.lastSleepFromReader;
  doc["pendingBookmarkSpine"] = s.pendingBookmarkSpine;
  doc["pendingBookmarkProgress"] = s.pendingBookmarkProgress;
  doc["pendingBookmarkParagraphIndex"] = s.pendingBookmarkParagraphIndex;
  doc["showBootScreen"] = s.showBootScreen;
  doc["lastChargeEpochSeconds"] = s.lastChargeEpochSeconds;

  String json;
  serializeJson(doc, json);
  return writeStateFile(path, json);
}

bool JsonSettingsIO::loadState(InkOptimumState& s, const char* json) {
  JsonDocument doc;
  auto error = deserializeJson(doc, json);
  if (error) {
    LOG_ERR("CPS", "JSON parse error: %s", error.c_str());
    return false;
  }

  s.openEpubPath = doc["openEpubPath"] | std::string("");
  s.favoriteSleepImagePath = doc["favoriteSleepImagePath"] | std::string("");
  s.timeoutSleepImagePath = doc["timeoutSleepImagePath"] | std::string("");
  s.preferredSleepFolderPath = doc["preferredSleepFolderPath"] | std::string("");
  memset(s.recentSleepImages, 0, sizeof(s.recentSleepImages));
  JsonArrayConst recentArr = doc["recentSleepImages"];
  const int actualCount = recentArr.isNull() ? 0
                                             : std::min(static_cast<int>(recentArr.size()),
                                                        static_cast<int>(InkOptimumState::SLEEP_RECENT_COUNT));
  for (int i = 0; i < actualCount; i++) s.recentSleepImages[i] = recentArr[i] | static_cast<uint16_t>(0);
  s.recentSleepPos = doc["recentSleepPos"] | static_cast<uint8_t>(0);
  if (s.recentSleepPos >= InkOptimumState::SLEEP_RECENT_COUNT)
    s.recentSleepPos = actualCount > 0 ? s.recentSleepPos % InkOptimumState::SLEEP_RECENT_COUNT : 0;
  s.recentSleepFill = doc["recentSleepFill"] | static_cast<uint8_t>(0);
  s.recentSleepFill = static_cast<uint8_t>(std::min(static_cast<int>(s.recentSleepFill), actualCount));
  // Migrate legacy single-image field from old state.json (pre-recency-buffer).
  // Only seeds the buffer if the new buffer is empty (fresh migration, not a resave).
  if (s.recentSleepFill == 0 && !doc["lastSleepImage"].isNull()) {
    const uint8_t legacy = doc["lastSleepImage"] | static_cast<uint8_t>(UINT8_MAX);
    if (legacy != UINT8_MAX) s.pushRecentSleep(static_cast<uint16_t>(legacy));
  }
  s.readerActivityLoadCount = doc["readerActivityLoadCount"] | static_cast<uint8_t>(0);
  s.lastSleepFromReader = doc["lastSleepFromReader"] | false;
  s.pendingBookmarkSpine = doc["pendingBookmarkSpine"] | static_cast<uint16_t>(UINT16_MAX);
  s.pendingBookmarkProgress = doc["pendingBookmarkProgress"] | static_cast<float>(-1.0f);
  s.pendingBookmarkParagraphIndex = doc["pendingBookmarkParagraphIndex"] | static_cast<uint16_t>(UINT16_MAX);
  s.showBootScreen = doc["showBootScreen"] | true;
  s.lastChargeEpochSeconds = doc["lastChargeEpochSeconds"] | 0ULL;
  return true;
}

// ---- InkOptimumSettings ----

bool JsonSettingsIO::saveSettings(const InkOptimumSettings& s, const char* path) {
  JsonDocument doc;
  doc["readerParagraphDefaultsV1"] = 1;

  for (const auto& info : getSettingsList()) {
    if (!info.key) continue;
    // Dynamic entries (KOReader etc.) are stored in their own files — skip.
    if (!info.valuePtr && !info.stringOffset) continue;

    if (info.stringOffset) {
      const char* strPtr = (const char*)&s + info.stringOffset;
      if (info.obfuscated) {
        doc[std::string(info.key) + "_obf"] = obfuscation::obfuscateToBase64(strPtr);
      } else {
        doc[info.key] = strPtr;
      }
    } else {
      uint8_t value = s.*(info.valuePtr);
      if (isSleepScreenSetting(info)) {
        value = InkOptimumSettings::sleepScreenModeToStorage(value);
      }
      doc[info.key] = value;
    }
  }

  // Front button remap — managed by RemapFrontButtons sub-activity, not in SettingsList.
  doc["frontButtonBack"] = s.frontButtonBack;
  doc["frontButtonConfirm"] = s.frontButtonConfirm;
  doc["frontButtonLeft"] = s.frontButtonLeft;
  doc["frontButtonRight"] = s.frontButtonRight;
  // Reader-specific front button remap.
  doc["readerFrontButtonsEnabled"] = s.readerFrontButtonsEnabled;
  doc["readerFrontButtonBack"] = s.readerFrontButtonBack;
  doc["readerFrontButtonConfirm"] = s.readerFrontButtonConfirm;
  doc["readerFrontButtonLeft"] = s.readerFrontButtonLeft;
  doc["readerFrontButtonRight"] = s.readerFrontButtonRight;
  // Font family — uses dynamic getter/setter in SettingsList so the generic loop skips it.
  doc["fontFamily"] = s.fontFamily;
  // SD card font family name — not in SettingsList, save manually
  if (s.uiFontFamily[0] != '\0') doc["uiFontFamily"] = s.uiFontFamily;
  if (s.lockscreenApp[0] != '\0') doc["lockscreenApp"] = s.lockscreenApp;
  if (s.sdFontFamilyName[0] != '\0') {
    doc["sdFontFamilyName"] = s.sdFontFamilyName;
  }

  doc["bookMenuLayout"] = s.bookMenuLayout;
  if (s.optimumSkin[0] != '\0') doc["optimumSkin"] = s.optimumSkin;

  // Language -- managed by LanguageSelectActivity, not in SettingsList.
  // Stored as ISO code string ("EN", "DE", ...) for stability across enum reorders.
  doc["language"] = (s.language < getLanguageCount()) ? LANGUAGE_CODES[s.language] : "EN";
  doc["languagePack"] = s.languagePack;
  // Separate from the legacy clock sync flag because older builds synced time
  // only, leaving the RTC date registers at their placeholder/default value.
  doc["clockDateHasBeenSynced"] = s.clockDateHasBeenSynced;
  // X4 software-clock fallback seed - see the field comment in InkOptimumSettings.h.
  if (s.clockLastSyncedEpoch != 0) {
    doc["clockLastSyncedEpoch"] = s.clockLastSyncedEpoch;
  }

  bleturner::writeJson(s.ble, doc);

  String json;
  serializeJson(doc, json);
  return writeStateFile(path, json);
}

bool JsonSettingsIO::loadSettings(InkOptimumSettings& s, const char* json, bool* needsResave) {
  if (needsResave) *needsResave = false;
  JsonDocument doc;
  auto error = deserializeJson(doc, json);
  if (error) {
    LOG_ERR("CPS", "JSON parse error: %s", error.c_str());
    return false;
  }

  auto clamp = [](uint8_t val, uint8_t maxVal, uint8_t def) -> uint8_t { return val < maxVal ? val : def; };
  const bool migrateLegacyTiltMode = !doc["tiltPageTurn"].isNull() && doc["tiltPageTurnDirection"].isNull();
  const uint8_t legacyTiltMode = doc["tiltPageTurn"] | static_cast<uint8_t>(InkOptimumSettings::TILT_OFF);

  // Legacy migration: if statusBarChapterPageCount is absent this is a pre-refactor settings file.
  // Populate s with migrated values now so the generic loop below picks them up as defaults and clamps them.
  if (doc["statusBarChapterPageCount"].isNull()) {
    applyLegacyStatusBarSettings(s);
  }
  for (const auto& info : getSettingsList()) {
    if (!info.key) continue;
    // Dynamic entries (KOReader etc.) are stored in their own files — skip.
    if (!info.valuePtr && !info.stringOffset) continue;

    if (info.stringOffset) {
      const char* strPtr = (const char*)&s + info.stringOffset;
      const std::string fieldDefault = strPtr;  // current buffer = struct-initializer default
      std::string val;
      if (info.obfuscated) {
        obfuscation::DecodeStatus status = obfuscation::DecodeStatus::INVALID;
        val = obfuscation::deobfuscateFromBase64(doc[std::string(info.key) + "_obf"] | "", &status);
        if (status == obfuscation::DecodeStatus::LEGACY && !val.empty() && needsResave) {
          *needsResave = true;
        }
        if (status == obfuscation::DecodeStatus::INVALID || status == obfuscation::DecodeStatus::EMPTY || val.empty()) {
          val = doc[info.key] | fieldDefault;
          if (val != fieldDefault && needsResave) *needsResave = true;
        }
      } else {
        val = doc[info.key] | fieldDefault;
      }
      char* destPtr = (char*)&s + info.stringOffset;
      if (info.stringMaxLen == 0) {
        LOG_ERR("CPS", "Misconfigured SettingInfo: stringMaxLen is 0 for key '%s'", info.key);
        destPtr[0] = '\0';
        if (needsResave) *needsResave = true;
        continue;
      }
      strncpy(destPtr, val.c_str(), info.stringMaxLen - 1);
      destPtr[info.stringMaxLen - 1] = '\0';
      if (std::strcmp(info.key, "deviceName") == 0 &&
          std::strlen(destPtr) < InkOptimumSettings::MIN_DEVICE_NAME_LENGTH) {
        destPtr[0] = '\0';
        if (needsResave) *needsResave = true;
      }
    } else {
      const uint8_t fieldDefault = s.*(info.valuePtr);  // struct-initializer default, read before we overwrite it
      uint8_t v = doc[info.key] | fieldDefault;
      if (isSleepScreenSetting(info)) {
        const uint8_t storedDefault = InkOptimumSettings::sleepScreenModeToStorage(fieldDefault);
        const uint8_t storedValue = doc[info.key] | storedDefault;
        v = InkOptimumSettings::sleepScreenStorageToMode(storedValue);
        if (InkOptimumSettings::sleepScreenModeToStorage(v) != storedValue && needsResave) *needsResave = true;
        s.*(info.valuePtr) = v;
        continue;
      }
      if (info.type == SettingType::ENUM) {
        const bool isSdFontSize = info.key && strcmp(info.key, "fontSize") == 0 &&
                                  doc["sdFontFamilyName"].is<const char*>() &&
                                  doc["sdFontFamilyName"].as<const char*>()[0] != '\0';
        if (isSdFontSize && v < InkOptimumSettings::SD_FONT_MAX_SIZE_STEPS) {
          // Keep a saved SD-family size index even when this build's built-in
          // font list has fewer choices; the registry-aware settings list will
          // clamp it to the selected family once SD fonts are discovered.
        } else if (!isEnumRawValueAllowed(info, v)) {
          v = defaultEnumRawValue(info, fieldDefault);
          if (needsResave) *needsResave = true;
        }
      } else if (info.type == SettingType::TOGGLE) {
        v = clamp(v, (uint8_t)2, fieldDefault);
      } else if (info.type == SettingType::VALUE) {
        if (v < info.valueRange.min)
          v = info.valueRange.min;
        else if (v > info.valueRange.max)
          v = info.valueRange.max;
      }
      s.*(info.valuePtr) = v;
    }
  }

  // Retired themes (Classic, Dashboard, RoundedRaff, Lyra 3 Covers): the generic loop above rejected their raw
  // values, so read the stored value again and move the user to Lyra (3 Covers keeps its layout as an option).
  {
    const uint8_t storedTheme = doc["uiTheme"] | static_cast<uint8_t>(InkOptimumSettings::OPTIMUM);
    if (storedTheme == InkOptimumSettings::CLASSIC || storedTheme == InkOptimumSettings::ROUNDEDRAFF ||
        storedTheme == InkOptimumSettings::DASHBOARD || storedTheme == InkOptimumSettings::LYRA_3_COVERS) {
      s.uiTheme = storedTheme;
      s.migrateRetiredUiTheme();
      if (needsResave) *needsResave = true;
    }
  }

  // One-time migration to the new book-style paragraph defaults. Once the
  // marker is saved, subsequent user changes are never overridden on boot.
  if (doc["readerParagraphDefaultsV1"].isNull()) {
    s.extraParagraphSpacing = 1;
    s.forceParagraphIndents = 1;
    if (needsResave) *needsResave = true;
  }

  {
    const char* skin = doc["optimumSkin"] | "";
    strncpy(s.optimumSkin, skin, sizeof(s.optimumSkin) - 1);
    s.optimumSkin[sizeof(s.optimumSkin) - 1] = '\0';
  }

  {
    const char* layout = doc["bookMenuLayout"] | "";
    strncpy(s.bookMenuLayout, layout, sizeof(s.bookMenuLayout) - 1);
    s.bookMenuLayout[sizeof(s.bookMenuLayout) - 1] = '\0';
  }

  // Migration: preserve Minimal users' old two-line file browser default when the new
  // fileBrowserDisplay setting is not present yet.
  if (doc["fileBrowserDisplay"].isNull()) {
    if (!doc["fileBrowserPreview"].isNull()) {
      s.fileBrowserDisplay =
          clamp(doc["fileBrowserPreview"] | static_cast<uint8_t>(InkOptimumSettings::FILE_BROWSER_DISPLAY_1_LINE),
                static_cast<uint8_t>(InkOptimumSettings::FILE_BROWSER_DISPLAY_COUNT),
                static_cast<uint8_t>(InkOptimumSettings::FILE_BROWSER_DISPLAY_1_LINE));
      if (needsResave) *needsResave = true;
    } else if (s.uiTheme == InkOptimumSettings::MINIMAL) {
      s.fileBrowserDisplay = InkOptimumSettings::FILE_BROWSER_DISPLAY_2_LINES;
      if (needsResave) *needsResave = true;
    }
  }

  if (migrateLegacyTiltMode) {
    if (legacyTiltMode == 1 || legacyTiltMode == 2) {
      s.tiltPageTurn = InkOptimumSettings::TILT_ON;
      s.tiltPageTurnDirection =
          legacyTiltMode == 2 ? InkOptimumSettings::TILT_LEFT_RIGHT_INVERTED : InkOptimumSettings::TILT_LEFT_RIGHT;
      if (needsResave) *needsResave = true;
    } else {
      s.tiltPageTurn = InkOptimumSettings::TILT_OFF;
    }
  }

  if (doc["hideClock"].isNull() && !doc["statusBarClock"].isNull()) {
    constexpr uint8_t LEGACY_SHOW_CLOCK_NEVER = 0;
    const uint8_t legacyShowClock =
        clamp(doc["statusBarClock"] | LEGACY_SHOW_CLOCK_NEVER,
              static_cast<uint8_t>(InkOptimumSettings::HIDE_CLOCK_MODE_COUNT), LEGACY_SHOW_CLOCK_NEVER);
    s.hideClock = legacyShowClock == LEGACY_SHOW_CLOCK_NEVER ? InkOptimumSettings::HIDE_CLOCK_ALWAYS
                                                             : InkOptimumSettings::HIDE_CLOCK_NEVER;
    if (needsResave) *needsResave = true;
  }

  if (doc["sleepTimeoutMinutes"].isNull() && !doc["sleepTimeout"].isNull()) {
    const uint8_t legacyValue =
        clamp(doc["sleepTimeout"] | (uint8_t)InkOptimumSettings::SLEEP_10_MIN, InkOptimumSettings::SLEEP_TIMEOUT_COUNT,
              (uint8_t)InkOptimumSettings::SLEEP_10_MIN);
    s.sleepTimeoutMinutes = InkOptimumSettings::sleepTimeoutEnumToMinutes(legacyValue);
    if (needsResave) *needsResave = true;
  }
  // Front button remap — managed by RemapFrontButtons sub-activity, not in SettingsList.
  using S = InkOptimumSettings;
  s.frontButtonBack =
      clamp(doc["frontButtonBack"] | (uint8_t)S::FRONT_HW_BACK, S::FRONT_BUTTON_HARDWARE_COUNT, S::FRONT_HW_BACK);
  s.frontButtonConfirm = clamp(doc["frontButtonConfirm"] | (uint8_t)S::FRONT_HW_CONFIRM, S::FRONT_BUTTON_HARDWARE_COUNT,
                               S::FRONT_HW_CONFIRM);
  s.frontButtonLeft =
      clamp(doc["frontButtonLeft"] | (uint8_t)S::FRONT_HW_LEFT, S::FRONT_BUTTON_HARDWARE_COUNT, S::FRONT_HW_LEFT);
  s.frontButtonRight =
      clamp(doc["frontButtonRight"] | (uint8_t)S::FRONT_HW_RIGHT, S::FRONT_BUTTON_HARDWARE_COUNT, S::FRONT_HW_RIGHT);
  InkOptimumSettings::validateFrontButtonMapping(s);
  // Reader-specific front button remap.
  s.readerFrontButtonsEnabled = clamp(doc["readerFrontButtonsEnabled"] | (uint8_t)0, (uint8_t)2, (uint8_t)0);
  s.readerFrontButtonBack =
      clamp(doc["readerFrontButtonBack"] | (uint8_t)S::FRONT_HW_BACK, S::FRONT_BUTTON_HARDWARE_COUNT, S::FRONT_HW_BACK);
  s.readerFrontButtonConfirm = clamp(doc["readerFrontButtonConfirm"] | (uint8_t)S::FRONT_HW_CONFIRM,
                                     S::FRONT_BUTTON_HARDWARE_COUNT, S::FRONT_HW_CONFIRM);
  s.readerFrontButtonLeft =
      clamp(doc["readerFrontButtonLeft"] | (uint8_t)S::FRONT_HW_LEFT, S::FRONT_BUTTON_HARDWARE_COUNT, S::FRONT_HW_LEFT);
  s.readerFrontButtonRight = clamp(doc["readerFrontButtonRight"] | (uint8_t)S::FRONT_HW_RIGHT,
                                   S::FRONT_BUTTON_HARDWARE_COUNT, S::FRONT_HW_RIGHT);
  InkOptimumSettings::validateReaderFrontButtonMapping(s);

  // Font family — uses dynamic getter/setter in SettingsList so the generic loop skips it.
  const uint8_t storedFontFamily = doc["fontFamily"] | (uint8_t)0;
  s.fontFamily = clamp(storedFontFamily, InkOptimumSettings::BUILTIN_FONT_COUNT, 0);
  // SD card font family name — not in SettingsList, load manually
  const char* ufn = doc["uiFontFamily"] | "";
  strncpy(s.uiFontFamily, ufn, sizeof(s.uiFontFamily) - 1);
  s.uiFontFamily[sizeof(s.uiFontFamily) - 1] = '\0';
  const char* lsa = doc["lockscreenApp"] | "";
  strncpy(s.lockscreenApp, lsa, sizeof(s.lockscreenApp) - 1);
  s.lockscreenApp[sizeof(s.lockscreenApp) - 1] = '\0';
  const char* sfn = doc["sdFontFamilyName"] | "";
  strncpy(s.sdFontFamilyName, sfn, sizeof(s.sdFontFamilyName) - 1);
  s.sdFontFamilyName[sizeof(s.sdFontFamilyName) - 1] = '\0';
  if (storedFontFamily >= InkOptimumSettings::BUILTIN_FONT_COUNT) {
    if (needsResave) *needsResave = true;
  }
  // DejaVu Sans is no longer built in: files that selected it move to Bitter.
  if (s.migrateRetiredBuiltinFont() && needsResave) *needsResave = true;

  if (doc["lineHeightPercent"].isNull() && !doc["lineSpacing"].isNull()) {
    const uint8_t legacyLineSpacing = clamp(doc["lineSpacing"] | static_cast<uint8_t>(InkOptimumSettings::NORMAL),
                                            static_cast<uint8_t>(InkOptimumSettings::LINE_COMPRESSION_COUNT),
                                            static_cast<uint8_t>(InkOptimumSettings::NORMAL));
    s.lineHeightPercent =
        InkOptimumSettings::legacyLineSpacingToPercent(legacyLineSpacing, s.fontFamily, s.sdFontFamilyName[0] != '\0');
    if (needsResave) *needsResave = true;
  }

  // Language -- stored as code string for stability across enum reorders.
  if (doc["language"].is<const char*>()) {
    s.language = static_cast<uint8_t>(I18n::languageFromCode(doc["language"].as<const char*>()));
  }
  if (const char* pack = doc["languagePack"] | static_cast<const char*>(nullptr)) {
    // Letters and digits only: the code becomes a file name on the SD card.
    size_t n = 0;
    for (; pack[n] && n < sizeof(s.languagePack) - 1; ++n) {
      const char c = pack[n];
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
        n = 0;
        break;
      }
    }
    memcpy(s.languagePack, pack, n);
    s.languagePack[n] = '\0';
  }
  s.clockDateHasBeenSynced = clamp(doc["clockDateHasBeenSynced"] | (uint8_t)0, (uint8_t)2, (uint8_t)0);
  s.clockLastSyncedEpoch = doc["clockLastSyncedEpoch"] | (uint32_t)0;

  if (!bleturner::readJson(s.ble, doc) && needsResave) *needsResave = true;

  LOG_DBG("CPS", "Settings loaded from file");

  return true;
}

// ---- WifiCredentialStore ----

bool JsonSettingsIO::saveWifi(const WifiCredentialStore& store, const char* path) {
  JsonDocument doc;
  doc["lastConnectedSsid"] = store.getLastConnectedSsid();

  JsonArray arr = doc["credentials"].to<JsonArray>();
  for (const auto& cred : store.getCredentials()) {
    JsonObject obj = arr.add<JsonObject>();
    obj["ssid"] = cred.ssid;
    obj["password_obf"] = obfuscation::obfuscateToBase64(cred.password);
  }

  String json;
  serializeJson(doc, json);
  return writeStateFile(path, json);
}

bool JsonSettingsIO::loadWifi(WifiCredentialStore& store, const char* json, bool* needsResave) {
  if (needsResave) *needsResave = false;
  JsonDocument doc;
  auto error = deserializeJson(doc, json);
  if (error) {
    LOG_ERR("WCS", "JSON parse error: %s", error.c_str());
    return false;
  }

  store.lastConnectedSsid = doc["lastConnectedSsid"] | std::string("");

  store.credentials.clear();
  JsonArray arr = doc["credentials"].as<JsonArray>();
  for (JsonObject obj : arr) {
    if (store.credentials.size() >= store.MAX_NETWORKS) break;
    WifiCredential cred;
    cred.ssid = obj["ssid"] | std::string("");
    if (cred.ssid.empty()) {
      LOG_ERR("WCS", "Skipping WiFi credential with empty SSID");
      continue;
    }

    obfuscation::DecodeStatus status = obfuscation::DecodeStatus::INVALID;
    cred.password = obfuscation::deobfuscateFromBase64(obj["password_obf"] | "", &status);
    if (status == obfuscation::DecodeStatus::LEGACY && !cred.password.empty() && needsResave) {
      *needsResave = true;
    }
    if (status == obfuscation::DecodeStatus::INVALID || status == obfuscation::DecodeStatus::EMPTY ||
        cred.password.empty()) {
      cred.password = obj["password"] | std::string("");
      if (!cred.password.empty() && needsResave) *needsResave = true;
    }
    if (status == obfuscation::DecodeStatus::INVALID && cred.password.empty()) {
      LOG_ERR("WCS", "Skipping WiFi credential with unreadable password: %s", cred.ssid.c_str());
      continue;
    }
    store.credentials.push_back(cred);
  }

  LOG_DBG("WCS", "Loaded %zu WiFi credentials from file", store.credentials.size());
  return true;
}

// ---- RecentBooksStore ----

bool JsonSettingsIO::saveRecentBooks(const RecentBooksStore& store, const char* path) {
  JsonDocument doc;
  JsonArray arr = doc["books"].to<JsonArray>();
  for (const auto& book : store.getBooks()) {
    JsonObject obj = arr.add<JsonObject>();
    obj["path"] = book.path;
    obj["title"] = book.title;
    obj["author"] = book.author;
    obj["coverBmpPath"] = book.coverBmpPath;
  }

  String json;
  serializeJson(doc, json);
  return writeStateFile(path, json);
}

bool JsonSettingsIO::loadRecentBooks(RecentBooksStore& store, const char* json) {
  JsonDocument doc;
  auto error = deserializeJson(doc, json);
  if (error) {
    LOG_ERR("RBS", "JSON parse error: %s", error.c_str());
    return false;
  }

  store.recentBooks.clear();
  JsonArray arr = doc["books"].as<JsonArray>();
  for (JsonObject obj : arr) {
    if (store.getCount() >= 10) break;
    RecentBook book;
    book.path = obj["path"] | std::string("");
    book.title = obj["title"] | std::string("");
    book.author = obj["author"] | std::string("");
    book.coverBmpPath = obj["coverBmpPath"] | std::string("");
    store.recentBooks.push_back(book);
  }

  LOG_DBG("RBS", "Recent books loaded from file (%d entries)", store.getCount());
  return true;
}

// ---- OpdsServerStore ----
// Follows the same save/load pattern as WifiCredentialStore above.
// Passwords are XOR-obfuscated with the device MAC and base64-encoded ("password_obf" key).

bool JsonSettingsIO::saveOpds(const OpdsServerStore& store, const char* path) {
  JsonDocument doc;

  JsonArray arr = doc["servers"].to<JsonArray>();
  for (const auto& server : store.getServers()) {
    JsonObject obj = arr.add<JsonObject>();
    obj["name"] = server.name;
    obj["url"] = server.url;
    obj["username"] = server.username;
    obj["password_obf"] = obfuscation::obfuscateToBase64(server.password);
    obj["filenameFormat"] = opdsFilenameFormatToJson(server.filenameFormat);
    if (!server.userAgent.empty()) obj["userAgent"] = server.userAgent;
    if (!server.customHeader.empty()) obj["customHeader"] = server.customHeader;
    if (!server.downloadFolder.empty()) obj["downloadFolder"] = server.downloadFolder;
  }

  String json;
  serializeJson(doc, json);
  return writeStateFile(path, json);
}

bool JsonSettingsIO::loadOpds(OpdsServerStore& store, const char* json, bool* needsResave) {
  if (needsResave) *needsResave = false;
  JsonDocument doc;
  auto error = deserializeJson(doc, json);
  if (error) {
    LOG_ERR("OPS", "JSON parse error: %s", error.c_str());
    return false;
  }

  store.servers.clear();
  JsonArray arr = doc["servers"].as<JsonArray>();
  for (JsonObject obj : arr) {
    if (store.servers.size() >= OpdsServerStore::MAX_SERVERS) break;
    OpdsServer server;
    server.name = obj["name"] | std::string("");
    server.url = obj["url"] | std::string("");
    server.username = obj["username"] | std::string("");
    server.filenameFormat = opdsFilenameFormatFromJson(obj["filenameFormat"] | "");
    server.userAgent = opds_profile::sanitizeUserAgent(obj["userAgent"] | std::string(""));
    server.downloadFolder = opds_profile::sanitizeDownloadFolder(obj["downloadFolder"] | std::string(""));
    {
      opds_profile::Header header;
      if (opds_profile::parseHeaderLine(obj["customHeader"] | std::string(""), header)) {
        server.customHeader = opds_profile::formatHeaderLine(header);
      }
    }
    // Try the obfuscated key first; fall back to plaintext "password" for
    // files written before obfuscation was added (or hand-edited JSON).
    obfuscation::DecodeStatus status = obfuscation::DecodeStatus::INVALID;
    server.password = obfuscation::deobfuscateFromBase64(obj["password_obf"] | "", &status);
    if (status == obfuscation::DecodeStatus::LEGACY && !server.password.empty() && needsResave) {
      *needsResave = true;
    }
    if (status == obfuscation::DecodeStatus::INVALID || status == obfuscation::DecodeStatus::EMPTY ||
        server.password.empty()) {
      server.password = obj["password"] | std::string("");
      if (!server.password.empty() && needsResave) *needsResave = true;
    }
    if (status == obfuscation::DecodeStatus::INVALID && server.password.empty()) {
      LOG_ERR("OPS", "Ignoring unreadable password for OPDS server: %s", server.name.c_str());
    }
    store.servers.push_back(std::move(server));
  }

  LOG_DBG("OPS", "Loaded %zu OPDS servers from file", store.servers.size());
  return true;
}
