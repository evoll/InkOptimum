#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Settings > Language > Hyphenation packs: downloads the hyphenation patterns of the languages that are not built into
// the firmware (French, Spanish, Italian, Polish, Swedish, ...) from the GitHub release the firmware came from, into
// /.inkopt/hyphenation/hyph-<tag>.trie. The release carries hyph-manifest.json (tag, name, size, CRC32 per pack; built by
// scripts/build_hyphenation_release.py). Every file is checked for size, CRC32 and the pack header before it replaces an
// installed one. Confirm downloads / updates the selected pack, or asks before deleting one that is up to date.
#ifndef HYPH_PACKS_BASE_URL
#define HYPH_PACKS_BASE_URL "https://github.com/evoll/InkOptimum/releases/latest/download/"
#endif

class HyphenationPackActivity final : public Activity {
 public:
  explicit HyphenationPackActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("HyphenationPacks", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state_ == State::Loading || state_ == State::Downloading; }
  bool skipLoopDelay() override { return state_ == State::Downloading; }

 private:
  enum class State { Loading, List, Downloading, Error };
  enum class Installed { No, Current, Outdated };

  struct Pack {
    std::string tag;
    std::string name;
    std::string file;
    size_t size = 0;
    uint32_t crc32 = 0;
    Installed installed = Installed::No;
    // Boards without PSRAM keep a pack whole in internal RAM, next to the book being laid out: only small packs
    // (everything but German) fit there with enough margin. With PSRAM any pack up to the format limit does.
    bool fits() const {
#ifdef BOARD_HAS_PSRAM
      return true;
#else
      return size <= 64 * 1024;
#endif
    }
  };

  void onWifiResult(bool ok);
  bool fetchManifest();
  void refreshInstalled();
  void downloadSelected();
  void deleteSelected();
  static bool fileCrc(const std::string& path, uint32_t& crc);
  static std::string packPath(const std::string& tag);

  State state_ = State::Loading;
  ButtonNavigator nav_;
  std::vector<Pack> packs_;
  size_t selected_ = 0;
  size_t progress_ = 0;
  size_t total_ = 0;
  std::string busyName_;
  std::string error_;
  bool cancel_ = false;
  bool usedWifi_ = false;
};
