#pragma once

#include <string>
#include <vector>

#include "FontInstaller.h"
#include "SdCardFont.h"
#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

struct Rect;

// JSON schema version of the fonts.json manifest. The canonical version for
// the build tooling lives in lib/EpdFont/scripts/cpfont_version.py. This
// firmware-side copy must be bumped manually when the firmware is updated to
// support a new manifest schema.
#define FONTS_MANIFEST_VERSION 1

// Catalogue sources. The versioned part must stay in sync with .github/workflows/release-fonts.yml and
// cpfont_version.py. Downloaded .cpfont files are validated by size and CRC32 before install.
#define FONT_MANIFEST_URL_STRINGIFY_INNER(x) #x
#define FONT_MANIFEST_URL_STRINGIFY(x) FONT_MANIFEST_URL_STRINGIFY_INNER(x)
#define FONT_MANIFEST_TAG \
  "sd-fonts-m" FONT_MANIFEST_URL_STRINGIFY(FONTS_MANIFEST_VERSION) "-b" FONT_MANIFEST_URL_STRINGIFY(CPFONT_VERSION)
// The device tries these in order:
// 1. InkOptimum's own GitHub release (see docs/FONTS_HOSTING.md);
#ifndef FONT_MANIFEST_URL
#define FONT_MANIFEST_URL \
  "https://github.com/evoll/InkOptimum/releases/download/" FONT_MANIFEST_TAG "/fonts.json"
#endif
// 2. the public CrossPoint catalogue (same manifest and .cpfont versions);
#ifndef FONT_MANIFEST_URL_FALLBACK
#define FONT_MANIFEST_URL_FALLBACK \
  "https://github.com/crosspoint-reader/crosspoint-fonts/releases/download/" FONT_MANIFEST_TAG "/fonts.json"
#endif
// 3. plain-HTTP buckets. The web page uses only these: GitHub sends no CORS header, so a browser cannot read
//    a release asset from the reader's page.
#ifndef FONT_MANIFEST_WEB_URL
#define FONT_MANIFEST_WEB_URL "http://inkoptimum-fonts.s3.us-east-1.amazonaws.com/" FONT_MANIFEST_TAG "/fonts.json"
#endif
#ifndef FONT_MANIFEST_WEB_URL_FALLBACK
#define FONT_MANIFEST_WEB_URL_FALLBACK "http://inkmod-fonts.s3.us-east-1.amazonaws.com/" FONT_MANIFEST_TAG "/fonts.json"
#endif

class FontDownloadActivity : public Activity {
 public:
  explicit FontDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override {
    return state_ == LOADING_MANIFEST || state_ == DOWNLOADING ||
           // The download is synchronous and blocks the main loop until it
           // completes, so activityManager.preventAutoSleep() is never polled
           // during downloading.
           state_ == COMPLETE || state_ == ERROR;
  }
  bool skipLoopDelay() override { return true; }

 private:
  enum State {
    WIFI_SELECTION,
    LOADING_MANIFEST,
    FAMILY_LIST,
    DOWNLOADING,
    COMPLETE,
    ERROR,
  };

  struct ManifestFile {
    std::string name;
    size_t size = 0;
    uint32_t crc32 = 0;
    uint8_t pointSize = 0;
  };

  struct ManifestFamily {
    std::string name;
    std::string installName;
    std::string description;
    std::string languages;
    std::vector<std::string> styles;
    std::vector<ManifestFile> files;
    size_t totalSize = 0;
    bool installed = false;
    bool hasUpdate = false;
  };

  State state_ = WIFI_SELECTION;
  FontInstaller fontInstaller_;
  ButtonNavigator buttonNavigator_;

  // Manifest data
  std::string baseUrl_;
  std::vector<ManifestFamily> families_;
  int selectedIndex_ = 0;
  ManifestFamily retryFamily_;
  bool hasRetryFamily_ = false;
  bool manifestReloadNeeded_ = false;
  std::string activeDownloadFamilyName_;

  // Download progress
  size_t currentFileIndex_ = 0;
  size_t currentFileTotal_ = 0;
  size_t fileProgress_ = 0;
  size_t fileTotal_ = 0;
  int downloadAttempt_ = 0;
  int downloadAttemptTotal_ = 0;
  int downloadingFamilyIndex_ = 0;
  std::string errorMessage_;
  std::string errorHint_;
  bool cancelRequested_ = false;

  void onWifiSelectionComplete(bool success);
  bool fetchAndParseManifest();
  const SdCardFontFamilyInfo* findInstalledFamilyCandidate(const char* familyName) const;
  bool installedFilesMatch(const char* familyName, const std::vector<ManifestFile>& files, bool& hasUpdate,
                           std::string* resolvedFamilyName = nullptr) const;
  void resolveInstalledFamilyName(ManifestFamily& family) const;
  void clearManifestFamilies();
  void downloadFamily(ManifestFamily& family);
  void downloadSelectedFamily(int familyIndex);
  void downloadBatch(bool updatesOnly);
  void returnToFamilyList();
  void downloadAll();
  void updateAll();
  static bool computeFileCrc32(const char* path, uint32_t& outCrc);
  bool showDownloadAllRow() const;
  bool showUpdateAllRow() const;
  int specialRowCount() const;
  bool isDownloadAllRow(int index) const;
  bool isUpdateAllRow(int index) const;
  bool isSelectedFamilyDeletable() const;
  void promptDeleteSelectedFamily();
  void activateSelectedItem();
  void onDeleteConfirmationResult(const ActivityResult& result);
  int familyIndexFromList(int listIndex) const { return listIndex - specialRowCount(); }
  int listItemCount() const;
  size_t totalDownloadSize() const;
  size_t totalUpdateSize() const;
  static std::string formatSize(size_t bytes);
  int fontListPageItems() const;
  void drawFontList(Rect rect);
};
