#pragma once

#include <string>
#include <utility>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// A highlight with the note written for it on the server. Confirm (or a tap) goes to the highlight, Back returns to the
// list, Up and Down page through a long note.
class ClippingNoteActivity final : public Activity {
 public:
  ClippingNoteActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string text, std::string note,
                       std::string color)
      : Activity("ClippingNote", renderer, mappedInput),
        text_(std::move(text)),
        note_(std::move(note)),
        color_(std::move(color)) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool allowPowerAsConfirmInReaderMode() const override { return true; }

 private:
  std::string text_;
  std::string note_;
  std::string color_;
  std::vector<std::string> lines_;
  size_t firstLine_ = 0;
  size_t perPage_ = 1;
  ButtonNavigator navigator_;

  void layout();
  void finishWith(bool cancelled);
};
