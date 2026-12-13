#pragma once

#include <Organizer.h>

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "util/ButtonNavigator.h"

// Apps > Date notes: a month grid where days that have notes are marked (docs/API_V1.md 4.5, shared with the companion
// app). Left/Right move one day, Up/Down one week; Confirm opens the day: its notes with a checkbox (Confirm ticks,
// holding Confirm edits or deletes, the last row adds a note). The dates are plain YYYY-MM-DD strings; a real clock is
// only used to highlight today, so the app works on a reader whose clock was never set.
class DateNotesActivity final : public Activity {
 public:
  explicit DateNotesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("DateNotes", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void moveDays(int delta);
  void computeMarks();
  void loadDay();
  std::string dateString() const;
  void activateDay();
  void showMenu();
  void addNote();
  void editNote(uint32_t id);
  void deleteNote(uint32_t id);
  void renderGrid(int top, int height);

  ButtonNavigator nav_;
  bool cardOk_ = false;
  bool dayView_ = false;
  int year_ = 2026;
  int month_ = 1;
  int day_ = 1;
  ReadingStatsDate today_;
  bool marks_[32] = {};
  std::vector<organizer::Object> dayNotes_;
  size_t selected_ = 0;
  bool longPressFired_ = false;
};
