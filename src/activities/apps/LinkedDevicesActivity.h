#pragma once

#include <CompanionV1.h>

#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Apps > Linked devices: the companion apps paired with this reader (docs/API_V1.md, "Forget app"). Confirm on an app
// asks to forget it; its sessions end at once and it has to pair again.
class LinkedDevicesActivity final : public Activity {
 public:
  explicit LinkedDevicesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("LinkedDevices", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void load();
  void revokeSelected();

  ButtonNavigator nav_;
  std::vector<inkv1::PairRecord> rows_;  // copy of the paired apps (secrets stripped)
  size_t selected_ = 0;
};
