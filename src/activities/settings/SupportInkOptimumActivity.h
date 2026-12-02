#pragma once

#include "activities/Activity.h"

class SupportInkOptimumActivity final : public Activity {
 public:
  SupportInkOptimumActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("SupportInkOptimum", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
};
