#pragma once
#include <BlePageTurner.h>
#include <HalStorage.h>

#include <cstddef>
#include <cstdint>
#include <iosfwd>

class InkOptimumSettings {
 private:
  // Private constructor for singleton
  InkOptimumSettings() = default;

  // Static instance
  static InkOptimumSettings instance;

 public:
  // Delete copy constructor and assignment
  InkOptimumSettings(const InkOptimumSettings&) = delete;
  InkOptimumSettings& operator=(const InkOptimumSettings&) = delete;

  enum SLEEP_SCREEN_MODE {
    DARK = 0,
    LIGHT = 1,
    CUSTOM = 2,
    COVER = 3,
    BLANK = 4,
    COVER_CUSTOM = 5,
    OVERLAY = 6,
    READING_STATS_SLEEP = 7,
    MINIMAL_SLEEP = 8,
    QUICK_RESUME = 9,
    MINIMAL_STATS_SLEEP = 10,
    DASHBOARD_SLEEP = 11,
    CALENDAR_SLEEP = 12,
    CALENDAR_SLEEP_INVERTED = 13,
    CALENDAR_SLEEP_LANDSCAPE = 14,
    CALENDAR_SLEEP_LANDSCAPE_INVERTED = 15,
    COVER_OVERLAY = 16,  // the book cover with the transparent overlay picture on top
    QUOTE_SLEEP = 17,    // a random saved highlight (clipping), Paperio-Reader idea
    SLEEP_SCREEN_MODE_COUNT
  };
  enum SLEEP_SCREEN_COVER_MODE { FIT = 0, CROP = 1, BLACK_BACKGROUND = 2, SLEEP_SCREEN_COVER_MODE_COUNT };
  enum SLEEP_SCREEN_COVER_FILTER {
    NO_FILTER = 0,
    BLACK_AND_WHITE = 1,
    INVERTED_BLACK_AND_WHITE = 2,
    ADAPTIVE_TONE = 3,  // levels stretched per image (custom sleep images only)
    SLEEP_SCREEN_COVER_FILTER_COUNT
  };

  // Status bar enum - legacy
  enum STATUS_BAR_MODE {
    NONE = 0,
    NO_PROGRESS = 1,
    FULL = 2,
    BOOK_PROGRESS_BAR = 3,
    ONLY_BOOK_PROGRESS_BAR = 4,
    CHAPTER_PROGRESS_BAR = 5,
    STATUS_BAR_MODE_COUNT
  };
  enum STATUS_BAR_PROGRESS_BAR {
    BOOK_PROGRESS = 0,
    CHAPTER_PROGRESS = 1,
    HIDE_PROGRESS = 2,
    STATUS_BAR_PROGRESS_BAR_COUNT
  };
  enum STATUS_BAR_PROGRESS_BAR_THICKNESS {
    PROGRESS_BAR_THIN = 0,
    PROGRESS_BAR_NORMAL = 1,
    PROGRESS_BAR_THICK = 2,
    STATUS_BAR_PROGRESS_BAR_THICKNESS_COUNT
  };
  // SECTION_TITLE (3) is the parent heading of the current chapter (Paperio 2.3.4); appended so saved values keep meaning.
  enum STATUS_BAR_TITLE { BOOK_TITLE = 0, CHAPTER_TITLE = 1, HIDE_TITLE = 2, SECTION_TITLE = 3, STATUS_BAR_TITLE_COUNT };
  enum STATUS_BAR_TIME_LEFT {
    TIME_LEFT_HIDE = 0,
    TIME_LEFT_CHAPTER = 1,
    TIME_LEFT_BOOK = 2,
    STATUS_BAR_TIME_LEFT_COUNT
  };
  enum XTC_STATUS_BAR_MODE {
    XTC_STATUS_BAR_HIDE = 0,
    XTC_STATUS_BAR_BOTTOM = 1,
    XTC_STATUS_BAR_TOP = 2,
    XTC_STATUS_BAR_MODE_COUNT
  };
  enum HIDE_CLOCK_MODE { HIDE_CLOCK_NEVER = 0, HIDE_CLOCK_IN_READER = 1, HIDE_CLOCK_ALWAYS = 2, HIDE_CLOCK_MODE_COUNT };

  enum ORIENTATION {
    PORTRAIT = 0,       // 480x800 logical coordinates (current default)
    LANDSCAPE_CW = 1,   // 800x480 logical coordinates, rotated 180° (swap top/bottom)
    INVERTED = 2,       // 480x800 logical coordinates, inverted
    LANDSCAPE_CCW = 3,  // 800x480 logical coordinates, native panel orientation
    ORIENTATION_COUNT
  };

  // Front button layout options (legacy)
  // Default: Back, Confirm, Left, Right
  // Swapped: Left, Right, Back, Confirm
  enum FRONT_BUTTON_LAYOUT {
    BACK_CONFIRM_LEFT_RIGHT = 0,
    LEFT_RIGHT_BACK_CONFIRM = 1,
    LEFT_BACK_CONFIRM_RIGHT = 2,
    BACK_CONFIRM_RIGHT_LEFT = 3,
    FRONT_BUTTON_LAYOUT_COUNT
  };

  // Front button hardware identifiers (for remapping)
  enum FRONT_BUTTON_HARDWARE {
    FRONT_HW_BACK = 0,
    FRONT_HW_CONFIRM = 1,
    FRONT_HW_LEFT = 2,
    FRONT_HW_RIGHT = 3,
    FRONT_BUTTON_HARDWARE_COUNT
  };

  // Side button layout options
  // Default: Up = Previous, Down = Next
  enum SIDE_BUTTON_LAYOUT {
    PREV_NEXT = 0,
    NEXT_PREV = 1,
    SIDE_BUTTONS_DISABLED = 2,
    NEXT_NEXT = 3,
    SIDE_BUTTON_LAYOUT_COUNT
  };


  // X4 Pro touch page-turn modes (same values as CrossPoint 1.6.0).
  enum TOUCH_READER_CONTROLS {
    TOUCH_READER_OFF = 0,
    TOUCH_READER_ON = 1,
    TOUCH_READER_SWIPE = 2,
    TOUCH_READER_INVERTED_TAP = 3,
    TOUCH_READER_FULL_TAP = 4,
    TOUCH_READER_CONTROLS_COUNT
  };

  enum FRONT_BUTTON_ORIENTATION_AWARE {
    FRONT_ORIENTATION_AWARE_OFF = 0,
    FRONT_ORIENTATION_AWARE_NAV_BUTTONS = 1,
    FRONT_ORIENTATION_AWARE_ALL_BUTTONS = 2,
    FRONT_ORIENTATION_AWARE_COUNT
  };

  // Side button long-press action options
  enum SIDE_LONG_PRESS {
    SIDE_LONG_CHAPTER_SKIP = 0,
    SIDE_LONG_FONT_SIZE = 1,
    SIDE_LONG_OFF = 2,
    SIDE_LONG_ORIENTATION_CHANGE = 3,
    SIDE_LONG_PAGE_SKIP_10 = 4,
    SIDE_LONG_CREATE_CLIPPING = 5,
    SIDE_LONG_PREVIOUS_PAGE = 6,
    SIDE_LONG_PRESS_COUNT
  };

  // Legacy built-in font values are retained only to read old settings files.
  // Reader fonts are loaded from the SD card via sdFontFamilyName.
  enum FONT_FAMILY { LEXENDDECA = 0, BITTER = 1, CHAREINK = 2, TEST_FONTS = 3, FONT_FAMILY_COUNT };
  static constexpr uint8_t BUILTIN_FONT_COUNT = FONT_FAMILY_COUNT;

  // Built-in reader family compiled into the firmware: Bitter (12 pt, one size). TEST_FONTS (DejaVu Sans) is a retired
  // value kept only so old settings files stay readable; migrateRetiredBuiltinFont() maps it to Bitter.
  static constexpr uint8_t BUILTIN_READER_FAMILY_COUNT = 1;
  static constexpr bool isBuiltinReaderFamily(const uint8_t family) { return family == BITTER; }
  static constexpr uint8_t builtinPickerIndex(const uint8_t) { return 0; }
  static constexpr uint8_t builtinFamilyForPickerIndex(const uint8_t) { return BITTER; }
  static constexpr const char* builtinFamilyName(const uint8_t) { return "Bitter"; }
  bool migrateRetiredBuiltinFont() {
    if (fontFamily != TEST_FONTS) return false;
    fontFamily = BITTER;
    return true;
  }
  bool builtinReaderFamilySelected() const { return sdFontFamilyName[0] == '\0' && isBuiltinReaderFamily(fontFamily); }
  // Font size options
  enum FONT_SIZE {
    TINY = 0,
    SMALL = 1,
    MEDIUM = 2,
    LARGE = 3,
    EXTRA_LARGE = 4,
    TEENSY = 5,
    HUGE_SIZE = 6,
    ITTY_BITTY = 7,
    FONT_SIZE_COUNT
  };
  enum SD_FONT_SIZE_RANGE {
    SD_FONT_RANGE_TEENSY = 0,
    SD_FONT_RANGE_TINY = 1,
    SD_FONT_RANGE_XLARGE = 2,
    SD_FONT_RANGE_NO_EMOJI = 3,
    SD_FONT_RANGE_ALL = 4,
    SD_FONT_SIZE_RANGE_COUNT
  };
  // Legacy persisted values for the old Tight / Normal / Wide line-spacing setting.
  enum LINE_COMPRESSION { TIGHT = 0, NORMAL = 1, WIDE = 2, LINE_COMPRESSION_COUNT };
  enum PARAGRAPH_ALIGNMENT {
    JUSTIFIED = 0,
    LEFT_ALIGN = 1,
    CENTER_ALIGN = 2,
    RIGHT_ALIGN = 3,
    BOOK_STYLE = 4,
    PARAGRAPH_ALIGNMENT_COUNT
  };

  // Auto-sleep timeout options (in minutes)
  enum SLEEP_TIMEOUT {
    SLEEP_1_MIN = 0,
    SLEEP_5_MIN = 1,
    SLEEP_10_MIN = 2,
    SLEEP_15_MIN = 3,
    SLEEP_30_MIN = 4,
    SLEEP_TIMEOUT_COUNT
  };

  // E-ink refresh frequency (pages between full refreshes)
  enum REFRESH_FREQUENCY {
    REFRESH_1 = 0,
    REFRESH_5 = 1,
    REFRESH_10 = 2,
    REFRESH_15 = 3,
    REFRESH_30 = 4,
    REFRESH_NEVER = 5,
    REFRESH_FREQUENCY_COUNT
  };

  // What happens when the configured reader refresh interval is reached and
  // when the user explicitly invokes "Refresh screen".
  enum REFRESH_ACTION {
    REFRESH_ACTION_FULL = 0,
    REFRESH_ACTION_BW_REINFORCEMENT = 1,
    REFRESH_ACTION_ECO = 2,
    REFRESH_ACTION_MAXIMUM = 3,
    REFRESH_ACTION_COUNT
  };

  enum FILE_BROWSER_DISPLAY {
    FILE_BROWSER_DISPLAY_1_LINE = 0,
    FILE_BROWSER_DISPLAY_2_LINES = 1,
    FILE_BROWSER_DISPLAY_COUNT
  };

  // Short power button press actions
  enum SHORT_PWRBTN {
    IGNORE = 0,
    SLEEP = 1,
    PAGE_TURN = 2,
    FORCE_REFRESH = 3,
    TOGGLE_FONT = 4,
    TOGGLE_GUIDE_DOTS = 5,
    TOGGLE_BIONIC_READING = 6,
    TOGGLE_BOOKMARK = 7,
    SYNC_PROGRESS = 8,
    MARK_FINISHED = 9,
    READING_STATS = 10,
    SCREENSHOT = 11,
    CYCLE_PAGE_TURN = 12,
    FILE_TRANSFER = 13,
    TOGGLE_TILT_PAGE_TURN = 14,
    TOGGLE_DARK_MODE = 15,
    FOOTNOTES = 16,
    FILE_BROWSER = 17,
    CALIBRE_WIRELESS = 18,
    JOIN_NETWORK = 19,
    CREATE_HOTSPOT = 20,
    DICTIONARY_LOOKUP = 21,
    QUICK_RESUME_SLEEP = 22,
    CREATE_CLIPPING = 23,
    TOGGLE_FRONTLIGHT = 24,
    OPEN_READER_MENU = 25,
    REINFORCE_SCREEN = 26,
    SHORT_PWRBTN_COUNT
  };

  // Hide battery percentage
  enum HIDE_BATTERY_PERCENTAGE { HIDE_NEVER = 0, HIDE_READER = 1, HIDE_ALWAYS = 2, HIDE_BATTERY_PERCENTAGE_COUNT };

  // Page turn button long press behavior
  enum LONG_PRESS_BUTTON_BEHAVIOR {
    OFF = 0,
    CHAPTER_SKIP = 1,
    ORIENTATION_CHANGE = 2,
    FONT_SIZE_CHANGE = 3,
    PAGE_SKIP_10 = 4,
    LONG_PRESS_CREATE_CLIPPING = 5,
    LONG_PRESS_BUTTON_BEHAVIOR_COUNT
  };

  // UI Theme. Raw values are persisted in settings; keep existing values stable.
  enum UI_THEME {
    CLASSIC = 0,
    LYRA = 1,
    LYRA_3_COVERS = 2,
    ROUNDEDRAFF = 3,
    LYRA_CAROUSEL = 4,
    MINIMAL = 5,
    DASHBOARD = 6,
    OPTIMUM = 7,
    UI_THEME_COUNT = 8
  };

  // System-wide interface text size (home screen, menus, settings - NOT the
  // reader font, which has its own separate size control). OFF keeps the
  // firmware's normal built-in sizes; LARGE reuses the next-larger built-in
  // Inter size for each UI font role, so no extra font assets are needed.
  // Raw values are persisted in settings; keep existing values stable.
  // Persisted values: 1 stays "large" (Inter 12); 2 = medium (Inter 11, a small step up from the standard Inter 10).
  enum UI_TEXT_SIZE { UI_TEXT_SIZE_OFF = 0, UI_TEXT_SIZE_LARGE = 1, UI_TEXT_SIZE_MEDIUM = 2, UI_TEXT_SIZE_COUNT = 3 };
  enum RECENT_BOOKS_VIEW { RECENT_BOOKS_LIST = 0, RECENT_BOOKS_GRID = 1, RECENT_BOOKS_VIEW_COUNT };

  // Image rendering in EPUB reader
  enum IMAGE_RENDERING { IMAGES_DISPLAY = 0, IMAGES_PLACEHOLDER = 1, IMAGES_SUPPRESS = 2, IMAGE_RENDERING_COUNT };

  enum TILT_PAGE_TURN { TILT_OFF = 0, TILT_ON = 1, TILT_PAGE_TURN_COUNT };
  enum TILT_PAGE_TURN_DIRECTION {
    TILT_LEFT_RIGHT = 0,
    TILT_LEFT_RIGHT_INVERTED = 1,
    TILT_FORWARD_BACK = 2,
    TILT_FORWARD_BACK_INVERTED = 3,
    TILT_PAGE_TURN_DIRECTION_COUNT
  };

  // Long-press Confirm (menu button) quick action in reader
  enum LONG_PRESS_MENU_ACTION {
    LONG_MENU_OFF = 0,
    LONG_MENU_SLEEP = 1,
    LONG_MENU_CHANGE_FONT = 2,
    LONG_MENU_TOGGLE_GUIDE_DOTS = 3,
    LONG_MENU_TOGGLE_BIONIC = 4,
    LONG_MENU_TOGGLE_BOOKMARK = 5,
    LONG_MENU_REFRESH_SCREEN = 6,
    LONG_MENU_SYNC_PROGRESS = 7,
    LONG_MENU_MARK_FINISHED = 8,
    LONG_MENU_READING_STATS = 9,
    LONG_MENU_SCREENSHOT = 10,
    LONG_MENU_CYCLE_PAGE_TURN = 11,
    LONG_MENU_FILE_TRANSFER = 12,
    LONG_MENU_TOGGLE_TILT_PAGE_TURN = 13,
    LONG_MENU_TOGGLE_DARK_MODE = 14,
    LONG_MENU_FOOTNOTES = 15,
    LONG_MENU_FILE_BROWSER = 16,
    LONG_MENU_CALIBRE_WIRELESS = 17,
    LONG_MENU_JOIN_NETWORK = 18,
    LONG_MENU_CREATE_HOTSPOT = 19,
    LONG_MENU_DICTIONARY_LOOKUP = 20,
    LONG_MENU_CREATE_CLIPPING = 21,
    LONG_MENU_QUICK_SYNC = 22,
    LONG_MENU_QUICK_SYNC_LEGACY_ALT = 23,
    LONG_MENU_ROTATE_FLIP = 24,  // rotate the reader screen by 180 degrees
    LONG_PRESS_MENU_ACTION_COUNT
  };

  // Clipping storage mode
  enum CLIPPING_STORAGE : uint8_t { SINGLE_FILE = 0, PER_BOOK = 1, CLIPPING_STORAGE_COUNT };
  // Clip selector navigation scheme
  enum CLIP_NAV_MODE : uint8_t { LINE_AWARE = 0, WORD_BY_WORD = 1, CLIP_NAV_MODE_COUNT };
  // Annotation underline visibility
  enum ANNOTATION_VISIBILITY : uint8_t { ANNOT_VISIBLE = 0, ANNOT_HIDDEN = 1, ANNOTATION_VISIBILITY_COUNT };

  enum QUICK_RESUME_SLEEP_SCREEN {
    QUICK_RESUME_NEVER = 0,
    QUICK_RESUME_AFTER_TIMEOUT = 1,
    TIMEOUT_SLEEP_OVERLAY = 2,
    TIMEOUT_SLEEP_CUSTOM = 3,
    TIMEOUT_SLEEP_COVER = 4,
    QUICK_RESUME_SLEEP_SCREEN_COUNT
  };

  // Sleep screen settings
  uint8_t sleepScreen = DARK;
  // Sleep screen cover mode settings
  uint8_t sleepScreenCoverMode = FIT;
  // Sleep screen cover filter
  uint8_t sleepScreenCoverFilter = NO_FILTER;
  // Status bar settings (statusBar retained for migration only)
  uint8_t statusBar = FULL;
  uint8_t statusBarChapterPageCount = 1;
  uint8_t statusBarBookProgressPercentage = 1;
  uint8_t statusBarProgressBar = HIDE_PROGRESS;
  uint8_t statusBarProgressBarThickness = PROGRESS_BAR_NORMAL;
  uint8_t statusBarTitle = CHAPTER_TITLE;
  uint8_t statusBarTimeLeft = TIME_LEFT_HIDE;
  uint8_t statusBarBattery = 1;
  uint8_t statusBarTextSize = 0;   // 0 small, 1 medium (UI 10), 2 large (UI 12)
  uint8_t statusBarCentered = 0;   // 1 = text items merged into one centered line
  uint8_t statusBarSeparator = 0;  // StatusBarSeparator::Value
  uint8_t xtcStatusBarMode = XTC_STATUS_BAR_HIDE;
  // Clock visibility mode (X3 only, requires DS3231 RTC)
  uint8_t hideClock = HIDE_CLOCK_ALWAYS;
  // X4-only: fully disables the clock - no display anywhere, no silent boot-time
  // WiFi/NTP sync, and the Calendar sleep screen is removed from the picker.
  // X3 has a battery-backed RTC and is unaffected regardless of this value;
  // callers should gate showing this setting on !gpio.deviceIsX3().
  uint8_t clockDisabled = 0;
  // Clock UTC offset in quarter-hour steps, biased by 48 so it fits in uint8_t.
  // Value 48 = UTC+0, 0 = UTC-12:00, 104 = UTC+14:00.
  // Quarter-hour granularity supports oddball zones like Nepal (+5:45) and Chatham (+12:45).
  uint8_t clockUtcOffsetQ = 48;
  // Clock display format: 0 = 24-hour, 1 = 12-hour
  uint8_t clockFormat = 0;
  // Clock app power saving: after 15 s without input the device sleeps and wakes once a minute to redraw the face.
  uint8_t clockPowerSaving = 0;
  // Face shown by the Clock app (0 big digits, 1 digits with date, 2 analog, 3 word grid); remembered across restarts.
  uint8_t clockFace = 0;
  // When set, a manual clock sync also looks the UTC offset up by IP address (see lib/TimezoneDetect).
  uint8_t clockAutoOffset = 0;
  // Show the Weather entry on the home screen (the screen itself is also reachable from Settings).
  uint8_t weatherOnHome = 0;
  // Library screen (tabs Books/Recent/New/Authors): home entry (opt-in) and last used view (0 names, 1 details, 2 covers).
  uint8_t libraryOnHome = 0;
  uint8_t libraryView = 1;
  // Library: read title/author from inside the books (EPUB, FB2) instead of the file name only.
  uint8_t libraryUseMetadata = 1;
  // SD-card plugins (see util/PluginLocations.h): global gate for discovery and the Home > Plugins entry.
  // pluginsMigrated: the one-time check that keeps plugins on for a card that already holds some.
  uint8_t pluginsEnabled = 0;
  uint8_t pluginsMigrated = 0;
  // How HTTPS servers are trusted (tlspolicy::Mode): 0 pin the certificate on first use, 1 strict (CA file
  // /.inkopt/ca.pem), 2 off.
  uint8_t tlsMode = 0;
  // Wi-Fi transmit power: 0 = the radio default (maximum), 1 = 15 dBm, 2 = 11 dBm, 3 = 8.5 dBm, 4 = 5 dBm. A lower
  // value saves battery next to the access point and drops the current spike on the X3/X4 supply.
  uint8_t wifiTxPower = 0;
  // Reader word spacing (Epub/WordSpacing.h): 0 = as the font sets it, 1..4 = +10 px per step, 5..8 = -1..-4
  // (each step removes 20 % of the space).
  uint8_t wordSpacing = 0;
  // Reader letter spacing (Epub/LetterSpacing.h): 0..3 extra pixels after every glyph of the book text.
  uint8_t letterSpacing = 0;
  // Where the reader's own clock (see shouldShowClockInReader()) is drawn:
  // 0 = top of the screen (its own row, alongside chapter/book progress
  // if that's shown there too), 1 = bottom, folded into the same left
  // cluster as the battery/time-left indicators. Reader-specific - the
  // clock outside the reader (home screen, settings, etc.) always stays
  // at the top regardless of this.
  uint8_t readerClockAtBottom = 0;
  // Set once an NTP sync succeeds. Used to skip re-syncing on every WiFi connect.
  // Resetting to 0 (e.g. via the web UI) forces a re-sync on next WiFi connect.
  uint8_t clockHasBeenSynced = 0;
  // Set once an NTP sync writes both date and time. Kept separate so older
  // time-only syncs do not unlock date display with stale RTC date registers.
  uint8_t clockDateHasBeenSynced = 0;
  // X4 only: UTC epoch seconds from the last successful NTP sync. Persisted so that on a
  // boot where no WiFi network is reachable, the software clock can be seeded with this
  // last-known value (see HalClock::seedFallbackTime()) instead of showing no time at all -
  // e.g. so the Calendar sleep screen still has a date to show. 0 = never synced.
  uint32_t clockLastSyncedEpoch = 0;
  // Text rendering settings
  // 0=off, 1=small (legacy ON / current default), 2=medium, 3=large
  uint8_t extraParagraphSpacing = 1;
  uint8_t forceParagraphIndents = 1;
  uint8_t textAntiAliasing = 1;
  // How saved highlights are drawn on the page (idea: Paperio-Reader highlight styles).
  enum HIGHLIGHT_STYLE : uint8_t { HIGHLIGHT_INVERSE = 0, HIGHLIGHT_MARKER = 1, HIGHLIGHT_UNDERLINE = 2, HIGHLIGHT_STYLE_COUNT };
  uint8_t savedHighlightStyle = HIGHLIGHT_INVERSE;
  // Put the text of footnotes right after their reference (needs the footnote cache; see Section).
  uint8_t inlineFootnotePreviews = 0;
  uint8_t readerDarkMode = 0;
  // Global display polarity / night mode used by the X4 Pro control center.
  uint8_t screenInverted = 0;
  // X4 Pro Night Mode on a schedule: whole hours of the day (night hours may cross midnight).
  uint8_t nightSchedule = 0;
  uint8_t nightFromHour = 22;
  uint8_t nightUntilHour = 7;
  // Short power button action behaviour
  uint8_t shortPwrBtn = IGNORE;
  // Long power button action behaviour
  uint8_t longPwrBtn = SLEEP;
  // Two quick power taps in the reader (IGNORE = off; then the short press has no delay)
  uint8_t doublePwrBtn = IGNORE;
  // Reader menu: 0 = full-screen list (default), 1 = bottom-sheet toolbar over the page (crosspoint)
  enum READER_MENU_STYLE { READER_MENU_LIST = 0, READER_MENU_TOOLBAR = 1, READER_MENU_STYLE_COUNT };
  uint8_t readerMenuStyle = READER_MENU_LIST;
  // Cold chapter open at its start: draw page 0 as soon as it is laid out, before the rest of the chapter is (off by default).
  uint8_t earlyFirstPage = 0;
  // Notebook rules under every text row: 0 off, 1 light, 2 medium, 3 dark (dotted; drawn after the text, layout untouched).
  uint8_t ruledLines = 0;
  // How the power button wakes the device from deep sleep, independent of what a press does while awake.
  // AUTO keeps the old rule: a short tap wakes only when the short-press action is Sleep.
  enum POWER_WAKE_MODE : uint8_t { POWER_WAKE_AUTO = 0, POWER_WAKE_SHORT = 1, POWER_WAKE_LONG = 2, POWER_WAKE_MODE_COUNT };
  uint8_t powerWakeMode = POWER_WAKE_AUTO;
  // X4 Pro capacitive Home key shortcuts. A normal single tap always keeps
  // its original Home navigation behaviour. These two actions are additional
  // shortcuts for double-tap and hold. Ignored on boards without a Home key.
  uint8_t homeDoublePressAction = IGNORE;
  uint8_t homeLongPressAction = IGNORE;
  // EPUB reading orientation settings
  // 0 = portrait (default), 1 = landscape clockwise, 2 = inverted, 3 = landscape counter-clockwise
  uint8_t orientation = PORTRAIT;
  // Button layouts (front layout retained for migration only)
  uint8_t frontButtonLayout = BACK_CONFIRM_LEFT_RIGHT;
  uint8_t sideButtonLayout = PREV_NEXT;
  uint8_t frontButtonOrientationAware = FRONT_ORIENTATION_AWARE_OFF;
  uint8_t sideButtonOrientationAware = 0;
  // X4 Pro touch/frontlight state. These fields are ignored on X3/X4.
  uint8_t touchReaderControls = TOUCH_READER_SWIPE;
  // Last non-off reader touch mode. The X4 Pro quick-toggle uses this to
  // restore Tap/Swipe/Inverted/Full Tap even after the control center is
  // closed, reopened, or the device is rebooted while touch controls are off.
  uint8_t touchReaderControlsRestore = TOUCH_READER_SWIPE;
  uint8_t frontlightBrightness = 60;
  uint8_t frontlightWarmth = 50;
  uint8_t frontlightOn = 0;
  uint8_t frontlightRestoreOnWake = 1;
  // Action performed when side buttons are long-pressed in reader
  uint8_t sideButtonLongPress = SIDE_LONG_CHAPTER_SKIP;
  // Front button remap (logical -> hardware)
  // Used by MappedInputManager to translate logical buttons into physical front buttons.
  uint8_t frontButtonBack = FRONT_HW_BACK;
  uint8_t frontButtonConfirm = FRONT_HW_CONFIRM;
  uint8_t frontButtonLeft = FRONT_HW_LEFT;
  uint8_t frontButtonRight = FRONT_HW_RIGHT;
  // Reader-specific front button remap (overrides system mapping while in reader activities).
  // readerFrontButtonsEnabled = 0 means the reader uses the system mapping above.
  uint8_t readerFrontButtonsEnabled = 0;
  uint8_t readerFrontButtonBack = FRONT_HW_BACK;
  uint8_t readerFrontButtonConfirm = FRONT_HW_CONFIRM;
  uint8_t readerFrontButtonLeft = FRONT_HW_LEFT;
  uint8_t readerFrontButtonRight = FRONT_HW_RIGHT;
  // Reader font settings
  uint8_t fontFamily = LEXENDDECA;
  uint8_t fontSize = MEDIUM;
#if defined(OMIT_EMOJI_FONTS)
  uint8_t sdFontSizeRange = SD_FONT_RANGE_NO_EMOJI;
#elif defined(OMIT_TINY_FONT) && defined(OMIT_SMALL_FONT)
  uint8_t sdFontSizeRange = SD_FONT_RANGE_XLARGE;
#elif defined(OMIT_MEDIUM_FONT) && defined(OMIT_LARGE_FONT) && defined(OMIT_XLARGE_FONT) && defined(OMIT_HUGE_FONT)
  uint8_t sdFontSizeRange = SD_FONT_RANGE_TEENSY;
#else
  uint8_t sdFontSizeRange = SD_FONT_RANGE_TINY;
#endif
  uint8_t lineSpacing = NORMAL;  // migration only; new saves use lineHeightPercent
  uint8_t lineHeightPercent = 100;
  uint8_t paragraphAlignment = JUSTIFIED;
  // Auto-sleep timeout setting (default 10 minutes). Legacy sleepTimeout enum values are migration-only.
  uint8_t sleepTimeoutMinutes = 10;
  // E-ink refresh frequency (default 15 pages)
  uint8_t refreshFrequency = REFRESH_15;
  // X3 can use the OEM differential B/W reinforcement waveform instead of a
  // flashing full cleanup. Default stays full for upgrade compatibility.
  uint8_t refreshAction = REFRESH_ACTION_FULL;
  uint8_t hyphenationEnabled = 0;
  // Headings (h1-h3) in a larger size of the SD reading font, when the family has one and memory allows.
  uint8_t largeHeadings = 1;
  // X4 Pro / X4 Classic: text anti-aliasing in one panel pass (crosspoint #4362); off = the earlier two-step path.
  uint8_t fastTextAa = 1;
  uint8_t vocabularyLog = 0;  // append every found dictionary word to /.crosspoint/vocab.jsonl

  // Reader screen margin settings
  uint8_t screenMargin = 5;
  // Independent top / bottom reader margins; 0 = use screenMargin (default, previous behaviour).
  // Portrait Calendar sleep screen: show the cached weather forecast for today instead of the logo.
  uint8_t calendarSleepWeather = 0;
  uint8_t screenMarginTop = 0;
  uint8_t screenMarginBottom = 0;
  uint8_t effectiveMarginTop() const { return screenMarginTop ? screenMarginTop : screenMargin; }
  uint8_t effectiveMarginBottom() const { return screenMarginBottom ? screenMarginBottom : screenMargin; }
  // Show EPUB publisher pagebreak labels in the reader margin when present.
  uint8_t publisherPageNumbers = 0;
  // OPDS browser settings
  char opdsServerUrl[128] = "";
  char opdsUsername[64] = "";
  char opdsPassword[64] = "";
  // Hide battery percentage
  uint8_t hideBatteryPercentage = HIDE_NEVER;
  // Long-press page turn button behavior
  uint8_t longPressButtonBehavior = OFF;
  // UI Theme
  uint8_t uiTheme = OPTIMUM;  // default theme (existing installs keep their saved choice)
  // Lyra layout with three recent covers on Home (replaces the retired "Lyra 3 Covers" theme entry).
  uint8_t lyraThreeCovers = 0;
  // Optimum home grid skin: file stem in /.inkoptimum/themes/ (empty = built-in look). See OptimumSkinStore.
  char optimumSkin[32] = "";

  // Theme the UI actually draws: Lyra + "3 covers" maps to the Lyra 3 Covers implementation.
  UI_THEME effectiveUiTheme() const {
    if (uiTheme == LYRA && lyraThreeCovers) return LYRA_3_COVERS;
    return static_cast<UI_THEME>(uiTheme);
  }
  // Classic, Dashboard, RoundedRaff and Lyra 3 Covers are no longer selectable themes: move them to Lyra
  // (3 Covers becomes Lyra + lyraThreeCovers). Returns true when something changed.
  bool migrateRetiredUiTheme();
  // System-wide interface text size (accessibility) - see UI_TEXT_SIZE.
  uint8_t uiTextSize = UI_TEXT_SIZE_OFF;
  // Interface font weight, independent of the size above: regular, or bold faces for every interface text.
  // Vertical-rl text for Chinese and Japanese books (FlowContext.h's VerticalText, by number).
  enum VERTICAL_TEXT : uint8_t { VERTICAL_AUTO = 0, VERTICAL_ON = 1, VERTICAL_OFF = 2, VERTICAL_TEXT_COUNT };
  uint8_t verticalText = VERTICAL_AUTO;
  enum UI_FONT_STYLE : uint8_t { UI_FONT_REGULAR = 0, UI_FONT_BOLD = 1, UI_FONT_STYLE_COUNT };
  uint8_t uiFontStyle = UI_FONT_REGULAR;
  // Recent Books screen layout
  uint8_t recentBooksView = RECENT_BOOKS_GRID;  // cover grid by default (Optimum look); saved choices stay
  // Controls only the Search shortcut/icon on Home; search functionality
  // itself remains available and no book data is affected.
  uint8_t showHomeSearch = 1;
  // Sunlight fading compensation. Keep the panel's analogue power rails off
  // between updates so the displayed image remains stable in bright sunlight.
  uint8_t fadingFix = 0;
  // Quick-return from footnotes when a footnote shortcut is active.
  uint8_t pwrBtnFootnoteBack = 1;
  // Use book's embedded CSS styles for EPUB rendering (1 = enabled, 0 = disabled)
  uint8_t embeddedStyle = 1;
  // Set the book's own @font-face fonts (TTF/OTF) where its CSS names them; PSRAM boards only (1 = on).
  uint8_t publisherFonts = 0;
  // Book text borrows glyphs the reading font lacks from the SD UI font family (Settings > UI font), loaded at the
  // reading size (1 = on). Bitmap (.cpfont) families only.
  uint8_t bookSpareFont = 0;
  // Focus Reading - emphasizes the first part of words with bold
  uint8_t bionicReadingEnabled = 0;
  // Guide Dots - places a middle dot between words to guide the eye
  uint8_t guideReadingEnabled = 0;
  // Bookerly is the factory default; the supplied font pack installs it at
  // /.fonts/Bookerly on the SD card.
  char sdFontFamilyName[64] = "Bookerly";
  // SD font family that supplies interface glyphs (CJK) at the UI size; empty = borrow the reading font.
  char uiFontFamily[64] = "";
  // Mini app (XTApps manifest app_id) that draws the sleep screen through its lockscreen entry; empty = normal sleep screen.
  char lockscreenApp[48] = "";
  // Optional HTTP Basic password (user "inkoptimum") for the Wi-Fi web interface and WebDAV; empty = open as before.
  // /api/v1/* keeps its own bearer-token auth. Stored obfuscated like other credentials.
  char webPassword[33] = "";
  // Show hidden files/directories (starting with '.') in the file browser (0 = hidden, 1 = show)
  uint8_t showHiddenFiles = 0;
  // Deleted books and files move to /trash instead of being removed (util/RecycleBin).
  uint8_t recycleBin = 1;
  // The file transfer hotspot asks for a password (shown on screen and in its QR code). 0 = open network.
  uint8_t apPasswordEnabled = 1;
  // Hide file extensions in the file browser right-side value column (0 = show, 1 = hide)
  uint8_t hideFileExtension = 0;
  // File browser display row style (0 = one-line theme list, 1 = two-line compact display)
  uint8_t fileBrowserDisplay = FILE_BROWSER_DISPLAY_1_LINE;
  // Remove a book from the Recent Books list when its End-of-Book screen is reached (0 = off, 1 = on)
  uint8_t removeReadBooksFromRecents = 0;
  // Move epub to /Read/ folder on SD card when marked as finished (0 = disabled, 1 = enabled)
  uint8_t moveFinishedToReadFolder = 0;
  // Automatically write a dated global reading-stats backup on X3 sleep (0 = off, 1 = on).
  uint8_t autoBackupStats = 1;
  // Idle threshold for reading stats, stored in 10-second units to fit uint8_t.
  uint8_t readingIdleTimeThresholdUnits = 30;
  // Image rendering mode in EPUB reader
  uint8_t imageRendering = IMAGES_DISPLAY;
  uint8_t ornamentMode = 1;  // epub_layout::OrnamentMode: 0 standard, 1 compact, 2 compact + book alignment
  // Long-press Confirm (menu button) quick action in reader (0 = off)
  uint8_t longPressMenuAction = LONG_MENU_OFF;
  // Long-press Back quick action in reader (defaults to the historical file browser shortcut)
  uint8_t longPressBackAction = LONG_MENU_FILE_BROWSER;
  // Tilt-based page turning (X3 only — requires QMI8658 IMU)
  uint8_t tiltPageTurn = TILT_OFF;
  uint8_t tiltPageTurnDirection = TILT_LEFT_RIGHT;
  // Language setting (Language enum index, default 0 = EN)
  uint8_t language = 0;
  // Code of the SD UI language pack in use (/.inkopt/languages/<code>.lang); empty = built-in language.
  char languagePack[12] = "";
  // Custom KOReader sync device display name. Empty means use the hardware default.
  char deviceName[21] = "";
  // Compact persisted reader-menu order. Prefix an id with ! to hide it.
  char bookMenuLayout[128] = "";
  // Quick Resume: keep current content visible with moon icon instead of showing a static sleep screen.
  uint8_t quickResumeSleepScreen = QUICK_RESUME_NEVER;
  // Bluetooth page turner, saved under the keys lib/BlePageTurner reads and writes (BlePageTurnerJson.h).
  bleturner::Config ble;
#ifdef INKOPTIMUM_ENABLE_READING_STATS_TOGGLE
  // Debug/test builds can disable stat writes so navigation tests do not affect personal reading stats.
  uint8_t trackReadingStats = 1;
#endif

  ~InkOptimumSettings() = default;

  // Get singleton instance
  static InkOptimumSettings& getInstance() { return instance; }

  static constexpr int REFRESH_COUNTDOWN_FORCE_BW_REINFORCEMENT = -2;
  static constexpr int REFRESH_COUNTDOWN_DISABLED = -1;
  static constexpr int REFRESH_COUNTDOWN_FORCE_FULL = 0;

  static constexpr uint16_t POWER_BUTTON_WAKE_SHORT_MS = 10;
  static constexpr uint16_t POWER_BUTTON_WAKE_LONG_MS = 200;
  static constexpr uint16_t POWER_BUTTON_LONG_PRESS_MS = 400;
  static constexpr uint8_t MIN_SLEEP_TIMEOUT_MINUTES = 1;
  static constexpr uint8_t SLEEP_TIMEOUT_NEVER_MINUTES = 31;
  static constexpr uint8_t MAX_SLEEP_TIMEOUT_MINUTES = SLEEP_TIMEOUT_NEVER_MINUTES;
  static constexpr uint8_t SD_FONT_MAX_SIZE_STEPS = 8;
  static constexpr uint8_t MIN_LINE_HEIGHT_PERCENT = 70;
  static constexpr uint8_t MAX_LINE_HEIGHT_PERCENT = 200;
  static constexpr uint8_t LINE_HEIGHT_PERCENT_STEP = 1;
  static constexpr uint16_t DEFAULT_READING_IDLE_TIME_THRESHOLD_SECONDS = 5 * 60;
  static constexpr uint16_t MIN_READING_IDLE_TIME_THRESHOLD_SECONDS = 30;
  static constexpr uint16_t MAX_READING_IDLE_TIME_THRESHOLD_SECONDS = 10 * 60;
  static constexpr uint8_t READING_IDLE_TIME_THRESHOLD_UNIT_SECONDS = 10;
  static constexpr uint8_t MIN_READING_IDLE_TIME_THRESHOLD_UNITS =
      MIN_READING_IDLE_TIME_THRESHOLD_SECONDS / READING_IDLE_TIME_THRESHOLD_UNIT_SECONDS;
  static constexpr uint8_t MAX_READING_IDLE_TIME_THRESHOLD_UNITS =
      MAX_READING_IDLE_TIME_THRESHOLD_SECONDS / READING_IDLE_TIME_THRESHOLD_UNIT_SECONDS;
  static constexpr size_t MIN_DEVICE_NAME_LENGTH = 2;
  static constexpr size_t MAX_DEVICE_NAME_LENGTH = sizeof(deviceName) - 1;

  uint16_t getPowerButtonWakeDuration() const {
    if (powerWakeMode == POWER_WAKE_SHORT) return POWER_BUTTON_WAKE_SHORT_MS;
    if (powerWakeMode == POWER_WAKE_LONG) return POWER_BUTTON_WAKE_LONG_MS;
    return (shortPwrBtn == InkOptimumSettings::SHORT_PWRBTN::SLEEP) ? POWER_BUTTON_WAKE_SHORT_MS
                                                                    : POWER_BUTTON_WAKE_LONG_MS;
  }
  // May a released tap (no hold) wake the device? AUTO: X4 Pro unless the action is Ignore, or Sleep.
  bool shortPowerWakeAllowed(const bool isX4Pro) const {
    if (powerWakeMode == POWER_WAKE_SHORT) return true;
    if (powerWakeMode == POWER_WAKE_LONG) return false;
    return (isX4Pro && shortPwrBtn != InkOptimumSettings::SHORT_PWRBTN::IGNORE) ||
           shortPwrBtn == InkOptimumSettings::SHORT_PWRBTN::SLEEP;
  }

  bool shouldShowClockInReader() const { return !clockDisabled && hideClock == HIDE_CLOCK_NEVER; }
  bool shouldShowClockOutsideReader() const {
    return !clockDisabled && (hideClock == HIDE_CLOCK_NEVER || hideClock == HIDE_CLOCK_IN_READER);
  }
  bool shouldTrackReadingStats() const {
#ifdef INKOPTIMUM_ENABLE_READING_STATS_TOGGLE
    return trackReadingStats != 0;
#else
    return true;
#endif
  }
  static const char* getDefaultDeviceName();
  const char* getEffectiveDeviceName() const;
  uint16_t getReadingIdleTimeThresholdSeconds() const;

  // Callback to resolve SD card font IDs. Set by SdCardFontSystem::begin().
  // Returns font ID or 0 if not found.
  using SdFontIdResolver = int (*)(void* ctx, const char* familyName, uint8_t fontSize);
  SdFontIdResolver sdFontIdResolver = nullptr;
  void* sdFontResolverCtx = nullptr;

  uint16_t getPowerButtonDuration() const { return getPowerButtonWakeDuration(); }
  uint16_t getPowerButtonLongPressDuration() const { return POWER_BUTTON_LONG_PRESS_MS; }
  static uint8_t getActiveReaderFontSizeCount();
  static uint8_t getStoredReaderFontSize(FONT_SIZE size);
  static uint8_t getReaderFontPointSize(FONT_SIZE size);
  static uint8_t getSdFontRangePointSize(uint8_t range, uint8_t step);
  static bool isSdFontPointSizeAllowedForRange(uint8_t pointSize, uint8_t range);
  FONT_SIZE getEffectiveReaderFontSize() const;
  uint8_t getSdFontTargetPointSize() const;
  bool changeReaderFontSize(bool larger);
  int getReaderFontId() const;
  int getBuiltInReaderFontId() const;

  // If count_only is true, returns the number of settings items that would be written.
  uint8_t writeSettings(HalFile& file, bool count_only = false) const;

  bool saveToFile() const;
  bool loadFromFile();

  static void validateFrontButtonMapping(InkOptimumSettings& settings);
  static void validateReaderFrontButtonMapping(InkOptimumSettings& settings);
  static uint8_t sleepTimeoutEnumToMinutes(uint8_t legacyValue);
  static uint8_t sleepScreenStorageToMode(uint8_t storedValue);
  static uint8_t sleepScreenModeToStorage(uint8_t mode);
  static uint8_t legacyLineSpacingToPercent(uint8_t legacyValue, uint8_t fontFamily, bool sdFontSelected);
  static uint8_t clampedLineHeightPercent(uint8_t value);
  static uint8_t readingIdleTimeThresholdUnitsForSeconds(uint16_t seconds);
  static uint16_t readingIdleTimeThresholdSecondsForUnits(uint8_t units);
#ifdef SIMULATOR
  static bool verifySleepTimeoutMigrationContract();
  static bool verifySleepScreenMigrationContract();
#endif

 private:
  bool loadFromBinaryFile();
  bool migrateLanguageBinaryFile();

 public:
  float getReaderLineCompression() const;
  unsigned long getSleepTimeoutMs() const;
  int getRefreshFrequency() const;
};

// Helper macro to access settings
#define SETTINGS InkOptimumSettings::getInstance()
