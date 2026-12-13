#include "HyphenationPackActivity.h"

#include <ArduinoJson.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Epub/hyphenation/HyphenationPackFormat.h>
#include <I18n.h>
#include <Logging.h>
#include <Epub/hyphenation/SdHyphenationPack.h>
#include <WiFi.h>
#include <esp_rom_crc.h>

#include <algorithm>
#include <memory>

#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"

namespace {
constexpr char kDir[] = "/.inkopt/hyphenation";
constexpr char kManifestTmp[] = "/.inkopt/hyph-manifest.tmp";
constexpr int kAttempts = 3;
constexpr int kManifestVersion = 1;

bool validTag(const std::string& t) {
  if (t.size() < 2 || t.size() > 3) return false;
  for (const char c : t) {
    if (c < 'a' || c > 'z') return false;
  }
  return true;
}
}  // namespace

std::string HyphenationPackActivity::packPath(const std::string& tag) { return std::string(kDir) + "/hyph-" + tag + ".trie"; }

bool HyphenationPackActivity::fileCrc(const std::string& path, uint32_t& crc) {
  HalFile f;
  if (!Storage.openFileForRead("HYPH", path, f)) return false;
  uint8_t buf[256];
  uint32_t c = 0;
  int n;
  while ((n = f.read(buf, sizeof(buf))) > 0) c = esp_rom_crc32_le(c, buf, static_cast<uint32_t>(n));
  crc = c;
  return true;
}

void HyphenationPackActivity::onEnter() {
  Activity::onEnter();
  usedWifi_ = true;
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& r) { onWifiResult(!r.isCancelled); });
}

void HyphenationPackActivity::onExit() {
  Activity::onExit();
  // Same as the font downloader: the TLS session leaves the heap fragmented, a quiet restart gives it back.
  if (usedWifi_ && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void HyphenationPackActivity::onWifiResult(const bool ok) {
  if (!ok) {
    usedWifi_ = false;
    finish();
    return;
  }
  {
    RenderLock lock(*this);
    state_ = State::Loading;
  }
  requestUpdateAndWait();
  const bool loaded = fetchManifest();
  RenderLock lock(*this);
  state_ = loaded ? State::List : State::Error;
  selected_ = 0;
}

bool HyphenationPackActivity::fetchManifest() {
  packs_.clear();
  Storage.ensureDirectoryExists("/.inkopt");
  Storage.remove(kManifestTmp);
  const std::string url = std::string(HYPH_PACKS_BASE_URL) + "hyph-manifest.json";
  HttpDownloader::DownloadError result = HttpDownloader::HTTP_ERROR;
  for (int attempt = 1; attempt <= kAttempts && result != HttpDownloader::OK; ++attempt) {
    if (attempt > 1) delay(500);
    result = HttpDownloader::downloadToFile(url, kManifestTmp);
  }
  if (result != HttpDownloader::OK) {
    Storage.remove(kManifestTmp);
    error_ = tr(STR_HYPH_LIST_FAILED);
    return false;
  }

  HalFile f;
  JsonDocument doc;
  DeserializationError err = DeserializationError::InvalidInput;
  if (Storage.openFileForRead("HYPH", kManifestTmp, f) && f.fileSize64() < 16 * 1024) {
    std::string raw;
    char buf[256];
    int n;
    while ((n = f.read(buf, sizeof(buf))) > 0) raw.append(buf, static_cast<size_t>(n));
    err = deserializeJson(doc, raw);
  }
  f.close();
  Storage.remove(kManifestTmp);
  if (err != DeserializationError::Ok || (doc["version"] | 0) != kManifestVersion || !doc["packs"].is<JsonArray>()) {
    error_ = tr(STR_HYPH_LIST_FAILED);
    return false;
  }
  for (JsonObject p : doc["packs"].as<JsonArray>()) {
    Pack pack;
    pack.tag = p["tag"] | "";
    pack.name = p["name"] | "";
    pack.file = p["file"] | "";
    pack.size = p["size"] | 0u;
    pack.crc32 = static_cast<uint32_t>(strtoul(p["crc32"] | "0", nullptr, 16));
    // Only the file name the tag implies is accepted: a manifest cannot point the download anywhere else.
    if (!validTag(pack.tag) || pack.file != "hyph-" + pack.tag + ".trie" || pack.size < HyphenationPack::kHeaderSize + 5 ||
        pack.size > HyphenationPack::kMaxFileSize) {
      continue;
    }
    if (pack.name.empty()) pack.name = pack.tag;
    packs_.push_back(std::move(pack));
  }
  refreshInstalled();
  return true;
}

void HyphenationPackActivity::refreshInstalled() {
  for (auto& p : packs_) {
    const std::string path = packPath(p.tag);
    uint32_t crc = 0;
    if (!Storage.exists(path.c_str()) || !fileCrc(path, crc)) p.installed = Installed::No;
    else p.installed = crc == p.crc32 ? Installed::Current : Installed::Outdated;
  }
}

void HyphenationPackActivity::downloadSelected() {
  if (selected_ >= packs_.size()) return;
  const Pack pack = packs_[selected_];
  {
    RenderLock lock(*this);
    state_ = State::Downloading;
    busyName_ = pack.name;
    progress_ = 0;
    total_ = pack.size;
    cancel_ = false;
  }
  requestUpdateAndWait();

  Storage.ensureDirectoryExists("/.inkopt");
  Storage.ensureDirectoryExists(kDir);
  const std::string tmp = packPath(pack.tag) + ".part";
  const std::string url = std::string(HYPH_PACKS_BASE_URL) + pack.file;
  bool ok = false;
  bool aborted = false;
  for (int attempt = 1; attempt <= kAttempts && !ok && !aborted; ++attempt) {
    if (attempt > 1) delay(500);
    Storage.remove(tmp.c_str());
    const auto result = HttpDownloader::downloadToFile(
        url, tmp,
        [this](const size_t done, const size_t all) {
          progress_ = done;
          if (all) total_ = all;
          mappedInput.update();
          if (mappedInput.isPressed(MappedInputManager::Button::Back)) cancel_ = true;
          requestUpdate(true);
        },
        &cancel_);
    if (result == HttpDownloader::ABORTED) {
      aborted = true;
      break;
    }
    if (result != HttpDownloader::OK) continue;

    // Size, CRC32 and the pack header (magic, script, root address inside the file) must all match before the file
    // replaces an installed pack.
    uint32_t crc = 0;
    HalFile f;
    bool valid = false;
    if (Storage.openFileForRead("HYPH", tmp, f) && f.fileSize64() == pack.size) {
      uint8_t head[HyphenationPack::kHeaderSize + 4];
      if (f.read(head, sizeof(head)) == static_cast<int>(sizeof(head)) && head[0] == 'I' && head[1] == 'H' &&
          head[2] == 'Y' && head[3] == 'P' && head[4] <= 1) {
        const size_t root = (static_cast<size_t>(head[8]) << 24) | (static_cast<size_t>(head[9]) << 16) |
                            (static_cast<size_t>(head[10]) << 8) | head[11];
        valid = root >= 4 && root < pack.size - HyphenationPack::kHeaderSize;
      }
    }
    f.close();
    valid = valid && fileCrc(tmp, crc) && crc == pack.crc32;
    if (!valid) {
      LOG_ERR("HYPH", "Pack %s failed verification", pack.tag.c_str());
      error_ = tr(STR_HYPH_BAD_FILE);
      continue;
    }
    const std::string dest = packPath(pack.tag);
    Storage.remove(dest.c_str());
    ok = Storage.rename(tmp.c_str(), dest.c_str());
  }
  Storage.remove(tmp.c_str());
  SdHyphenationPack::forgetMisses();  // a language that had no pack before may have one now

  RenderLock lock(*this);
  refreshInstalled();
  if (ok || aborted) {
    state_ = State::List;
  } else {
    if (error_.empty()) error_ = tr(STR_HYPH_DOWNLOAD_FAILED);
    state_ = State::Error;
  }
}

void HyphenationPackActivity::deleteSelected() {
  if (selected_ >= packs_.size()) return;
  const Pack pack = packs_[selected_];
  startActivityForResult(std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE), pack.name),
                         [this, pack](const ActivityResult& r) {
                           if (r.isCancelled) return;
                           Storage.remove(packPath(pack.tag).c_str());
                           SdHyphenationPack::forgetMisses();
                           refreshInstalled();
                         });
}

void HyphenationPackActivity::loop() {
  if (state_ == State::Loading || state_ == State::Downloading) return;  // work runs inside the callbacks
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      (state_ == State::Error && mappedInput.wasReleased(MappedInputManager::Button::Confirm))) {
    if (state_ == State::Error && !packs_.empty()) {
      state_ = State::List;
      error_.clear();
      requestUpdate();
      return;
    }
    finish();
    return;
  }
  if (state_ != State::List || packs_.empty()) return;

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (packs_[selected_].installed == Installed::Current) deleteSelected();
    else if (packs_[selected_].fits()) downloadSelected();
    return;
  }
  const int n = static_cast<int>(packs_.size());
  nav_.onNextRelease([this, n] {
    selected_ = ButtonNavigator::nextIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
  nav_.onPreviousRelease([this, n] {
    selected_ = ButtonNavigator::previousIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
}

void HyphenationPackActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, tr(STR_HYPH_PACKS));
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int centerY = (height - lh) / 2;
  const int contentTop = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;

  if (state_ == State::Loading) {
    renderer.drawCenteredText(UI_10_FONT_ID, centerY, tr(STR_HYPH_LOADING));
  } else if (state_ == State::Downloading) {
    const std::string line = std::string(tr(STR_DOWNLOADING)) + " " + busyName_;
    renderer.drawCenteredText(UI_10_FONT_ID, centerY - lh, line.c_str());
    const int percent = total_ ? static_cast<int>(progress_ * 100 / total_) : 0;
    GUI.drawProgressBar(renderer, Rect{metrics.contentSidePadding, centerY + lh / 2, width - metrics.contentSidePadding * 2, 20},
                        percent, 100);
  } else if (state_ == State::Error) {
    renderer.drawCenteredText(UI_10_FONT_ID, centerY, error_.c_str());
  } else if (packs_.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, centerY, tr(STR_HYPH_NO_PACKS));
  } else {
    GUI.drawList(
        renderer, Rect{0, contentTop, width, height - contentTop - metrics.buttonHintsHeight - metrics.verticalSpacing},
        packs_.size(), selected_, [this](int i) { return packs_[static_cast<size_t>(i)].name; },
        [this](int i) -> std::string {
          const auto& p = packs_[static_cast<size_t>(i)];
          if (!p.fits() && p.installed == Installed::No) return std::string(tr(STR_HYPH_NO_MEMORY));
          const char* st = p.installed == Installed::Current    ? tr(STR_HYPH_INSTALLED)
                           : p.installed == Installed::Outdated ? tr(STR_HYPH_UPDATE)
                                                                : tr(STR_HYPH_NOT_INSTALLED);
          return std::string(st) + "  " + std::to_string((p.size + 512) / 1024) + " KB";
        });
  }

  if (state_ == State::List && !packs_.empty()) {
    const bool del = packs_[selected_].installed == Installed::Current;
    const bool blocked = !del && !packs_[selected_].fits();
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), blocked ? "" : del ? tr(STR_DELETE) : tr(STR_DOWNLOAD), tr(STR_DIR_UP),
                                              tr(STR_DIR_DOWN));
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else {
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  renderer.displayBuffer();
}
