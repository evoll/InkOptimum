#pragma once

#include <Organizer.h>

#include <functional>
#include <string>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Apps > Lists: to-do and shopping lists (docs/API_V1.md 4.5, shared with the companion app). Level 1 lists the lists
// with a done/total counter; level 2 shows the items with a checkbox: Confirm ticks the item, holding Confirm opens a
// menu (edit text, move up/down, delete). Holding Confirm on level 1 renames, switches the kind or deletes the list.
// Every change is read-modify-write by id, so edits made through the companion API are not lost.
class ListsActivity final : public Activity {
 public:
  explicit ListsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Lists", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  size_t rowCount() const;
  void activate();
  void showMenu();
  void createList();
  void openList(uint32_t id);
  bool modify(const std::function<bool(organizer::Object&)>& change);
  void addItem();
  void editItem(uint32_t itemId);
  void moveItem(uint32_t itemId, int delta);
  void deleteItem(uint32_t itemId);
  void renameList();
  void deleteList();

  ButtonNavigator nav_;
  bool cardOk_ = false;
  bool inList_ = false;
  size_t selected_ = 0;
  organizer::Object list_;  // the open list (level 2)
  bool longPressFired_ = false;
};
