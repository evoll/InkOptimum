#pragma once

#include <Organizer.h>

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Apps > Notes: the reader's notes (docs/API_V1.md 4.5, shared with the companion app). Level 1 lists the notes by
// title; Confirm opens one for reading (Up/Down page through long text), Confirm there or a long press on the list opens
// a menu: edit title, edit text, delete. Edits go through the on-screen keyboard and are saved straight to the card.
class NotesActivity final : public Activity {
 public:
  explicit NotesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Notes", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  size_t rowCount() const;
  void activate();
  void showMenu(uint32_t id);
  void openNote(uint32_t id);
  void layoutText();
  void createNote();
  void editField(uint32_t id, bool editTitle);
  void deleteNote(uint32_t id);
  int linesPerPage() const;

  ButtonNavigator nav_;
  bool cardOk_ = false;
  bool viewing_ = false;
  size_t selected_ = 0;
  organizer::Object note_;
  std::vector<std::string> lines_;
  size_t page_ = 0;
  bool longPressFired_ = false;
};
