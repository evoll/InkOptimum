#pragma once

#include <Arduino.h>
#include <I18n.h>
#include <Organizer.h>

#include "activities/RenderLock.h"
#include "activities/Activity.h"
#include "activities/home/BookActions.h"

// Small helpers shared by the three organizer apps (Notes, Lists, Date notes).
namespace orgui {

constexpr unsigned long kLongPressMs = 1000;

// A short message for a failed store call; nothing for Ok. Result handlers run without the render lock, so the toast
// takes it (the render task may be drawing).
inline void toastFor(Activity& activity, GfxRenderer& renderer, const organizer::Status st) {
  const char* msg = nullptr;
  switch (st) {
    case organizer::Status::LimitReached: msg = tr(STR_ORG_FULL); break;
    case organizer::Status::IoError: msg = tr(STR_ORG_SAVE_FAILED); break;
    default: break;
  }
  if (!msg) return;
  {
    RenderLock lock(activity);
    BookActions::drawToast(renderer, msg);
  }
  delay(900);
}

inline std::string checkbox(const bool done, const std::string& text) { return (done ? "[x] " : "[ ] ") + text; }

}  // namespace orgui
