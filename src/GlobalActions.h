#pragma once

#include "InkOptimumSettings.h"

inline bool isPowerButtonActionAvailableOutsideReader(const InkOptimumSettings::SHORT_PWRBTN action) {
  switch (action) {
    case InkOptimumSettings::SHORT_PWRBTN::SLEEP:
    case InkOptimumSettings::SHORT_PWRBTN::QUICK_RESUME_SLEEP:
    case InkOptimumSettings::SHORT_PWRBTN::FORCE_REFRESH:
    case InkOptimumSettings::SHORT_PWRBTN::REINFORCE_SCREEN:
    case InkOptimumSettings::SHORT_PWRBTN::SYNC_PROGRESS:
    case InkOptimumSettings::SHORT_PWRBTN::SCREENSHOT:
    case InkOptimumSettings::SHORT_PWRBTN::FILE_TRANSFER:
    case InkOptimumSettings::SHORT_PWRBTN::CALIBRE_WIRELESS:
    case InkOptimumSettings::SHORT_PWRBTN::JOIN_NETWORK:
    case InkOptimumSettings::SHORT_PWRBTN::CREATE_HOTSPOT:
    case InkOptimumSettings::SHORT_PWRBTN::TOGGLE_FRONTLIGHT:
      return true;
    case InkOptimumSettings::SHORT_PWRBTN::IGNORE:
    case InkOptimumSettings::SHORT_PWRBTN::PAGE_TURN:
    case InkOptimumSettings::SHORT_PWRBTN::TOGGLE_FONT:
    case InkOptimumSettings::SHORT_PWRBTN::TOGGLE_GUIDE_DOTS:
    case InkOptimumSettings::SHORT_PWRBTN::TOGGLE_BIONIC_READING:
    case InkOptimumSettings::SHORT_PWRBTN::TOGGLE_BOOKMARK:
    case InkOptimumSettings::SHORT_PWRBTN::MARK_FINISHED:
    case InkOptimumSettings::SHORT_PWRBTN::READING_STATS:
    case InkOptimumSettings::SHORT_PWRBTN::CYCLE_PAGE_TURN:
    case InkOptimumSettings::SHORT_PWRBTN::TOGGLE_TILT_PAGE_TURN:
    case InkOptimumSettings::SHORT_PWRBTN::TOGGLE_DARK_MODE:
    case InkOptimumSettings::SHORT_PWRBTN::FOOTNOTES:
    case InkOptimumSettings::SHORT_PWRBTN::FILE_BROWSER:
    case InkOptimumSettings::SHORT_PWRBTN::DICTIONARY_LOOKUP:
    case InkOptimumSettings::SHORT_PWRBTN::CREATE_CLIPPING:
    case InkOptimumSettings::SHORT_PWRBTN::SHORT_PWRBTN_COUNT:
    default:
      return false;
  }
}

void enterDeepSleep(bool fromTimeout = false);
// Home-key sleep is deferred until ActivityManager::loop() fully unwinds.
void requestDeferredHomeSleep(bool quickResume);
bool consumeDeferredHomeSleep(bool& quickResume);

// Execute an action that is valid outside a reader. Used by both Power and
// X4 Pro Home-key shortcuts. Reader-specific actions are offered to the
// current Activity first.
bool handleGlobalShortcutAction(InkOptimumSettings::SHORT_PWRBTN action);
