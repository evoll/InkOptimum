#pragma once

#include "ClippingStore.h"
#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

class ClippingListActivity final : public Activity {
 public:
  ClippingListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, ClippingStore& store)
      : Activity("ClippingList", renderer, mappedInput), store_(store) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool allowPowerAsConfirmInReaderMode() const override { return true; }

 private:
  ClippingStore& store_;
  int selectedIndex_ = 0;
  bool longPressHandled_ = false;
  ButtonNavigator navigator_;

  std::vector<clippingnotes::Note> notes_;  // colour and note from a sync server

  const clippingnotes::Note* noteOf(const Clipping& clip) const;
  // Jumps to the highlight, showing its note first when it has one.
  void open(const Clipping& clip);
  int pageItems() const;
  void openDeleteMenu(bool ignoreInitialConfirmRelease);
};
