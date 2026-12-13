#pragma once

#include "activities/Activity.h"

// Formats the SD card as FAT32 (up to 32 GB) or exFAT (larger). Used from Settings > System, and at boot when the card
// answers but has no supported file system (blank, unpartitioned, ext4, NTFS, ...). Everything on the card is lost.
class SdFormatActivity final : public Activity {
 public:
  SdFormatActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool bootMode)
      : Activity("SdFormat", renderer, mappedInput), bootMode_(bootMode) {}

  void onEnter() override;
  void loop() override;
  bool skipLoopDelay() override { return true; }
  void render(RenderLock&&) override;

 private:
  enum class Stage { Warning, Formatting, Done, Failed };

  void askConfirmation();
  void runFormat();
  void leave();

  bool bootMode_;
  Stage stage_ = Stage::Warning;
  bool startFormat_ = false;
  unsigned long cardBytes_ = 0;  // MB, enough for 4 PB
  bool mounted_ = false;
};
