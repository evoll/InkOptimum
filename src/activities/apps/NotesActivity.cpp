#include "NotesActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <memory>

#include "MappedInputManager.h"
#include "OrganizerUi.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "activities/util/OptionSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/OrganizerStorage.h"

using organizer::Coll;
using organizer::Status;

void NotesActivity::onEnter() {
  Activity::onEnter();
  cardOk_ = organizerEnsureLoaded();
  viewing_ = false;
  selected_ = 0;
  requestUpdate();
}

size_t NotesActivity::rowCount() const { return organizerStore().count(Coll::Notes) + 1; }  // + "New note"

int NotesActivity::linesPerPage() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int contentTop = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const auto safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int avail = safeArea.y + safeArea.height - contentTop - metrics.verticalSpacing;
  return std::max(1, avail / renderer.getLineHeight(UI_10_FONT_ID));
}

// The text is wrapped paragraph by paragraph so line breaks the user typed are kept.
void NotesActivity::layoutText() {
  lines_.clear();
  const auto safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int width = safeArea.width - UITheme::getInstance().getMetrics().contentSidePadding * 2;
  const std::string& text = note_.text;
  size_t start = 0;
  while (start <= text.size() && lines_.size() < 800) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string para = text.substr(start, end - start);
    if (para.empty()) {
      lines_.emplace_back();
    } else {
      for (auto& l : renderer.wrappedText(UI_10_FONT_ID, para.c_str(), width, 800)) lines_.push_back(std::move(l));
    }
    start = end + 1;
  }
}

void NotesActivity::openNote(const uint32_t id) {
  organizer::Object o;
  if (organizerStore().read(Coll::Notes, id, o) != Status::Ok) return;
  note_ = std::move(o);
  layoutText();
  page_ = 0;
  viewing_ = true;
  requestUpdate();
}

void NotesActivity::activate() {
  const auto& entries = organizerStore().entries(Coll::Notes);
  if (selected_ >= entries.size()) {
    createNote();
    return;
  }
  openNote(entries[selected_].id);
}

void NotesActivity::createNote() {
  if (organizerStore().count(Coll::Notes) >= organizer::kMaxNotes) {
    orgui::toastFor(*this, renderer, Status::LimitReached);
    return;
  }
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ORG_NOTE_TITLE), "", organizer::kTitleMax,
                                              InputType::Text, 1),
      [this](const ActivityResult& r) {
        if (r.isCancelled) return;
        const std::string title = std::get<KeyboardResult>(r.data).text;
        startActivityForResult(
            std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ORG_NOTE_TEXT), "",
                                                    organizer::kNoteTextMax),
            [this, title](const ActivityResult& r2) {
              organizer::Object o;
              o.title = title;
              if (!r2.isCancelled) o.text = std::get<KeyboardResult>(r2.data).text;
              const Status st = organizerStore().create(Coll::Notes, o);
              if (st != Status::Ok) {
                orgui::toastFor(*this, renderer, st);
                return;
              }
              const auto& entries = organizerStore().entries(Coll::Notes);
              for (size_t i = 0; i < entries.size(); ++i) {
                if (entries[i].id == o.id) selected_ = i;
              }
            });
      });
}

// Read-modify-write by id: the note is read again after the keyboard closes, so a change made through the companion
// API in the meantime is not overwritten except for the one field that was edited.
void NotesActivity::editField(const uint32_t id, const bool editTitle) {
  organizer::Object cur;
  if (organizerStore().read(Coll::Notes, id, cur) != Status::Ok) return;
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput,
                                              editTitle ? tr(STR_ORG_NOTE_TITLE) : tr(STR_ORG_NOTE_TEXT),
                                              editTitle ? cur.title : cur.text,
                                              editTitle ? organizer::kTitleMax : organizer::kNoteTextMax,
                                              InputType::Text, editTitle ? 1 : 0),
      [this, id, editTitle](const ActivityResult& r) {
        if (r.isCancelled) return;
        organizer::Object fresh;
        if (organizerStore().read(Coll::Notes, id, fresh) != Status::Ok) {
          viewing_ = false;
          return;
        }
        const std::string text = std::get<KeyboardResult>(r.data).text;
        (editTitle ? fresh.title : fresh.text) = text;
        const Status st = organizerStore().update(Coll::Notes, fresh, 0);
        if (st != Status::Ok) {
          orgui::toastFor(*this, renderer, st);
          return;
        }
        if (viewing_) {
          note_ = std::move(fresh);
          layoutText();
          page_ = 0;
        }
      });
}

void NotesActivity::deleteNote(const uint32_t id) {
  startActivityForResult(std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE), note_.title),
                         [this, id](const ActivityResult& r) {
                           if (r.isCancelled) return;
                           bool existed = false;
                           const Status st = organizerStore().remove(Coll::Notes, id, existed);
                           if (st != Status::Ok) {
                             orgui::toastFor(*this, renderer, st);
                             return;
                           }
                           viewing_ = false;
                           const size_t n = organizerStore().count(Coll::Notes);
                           selected_ = std::min(selected_, n);
                         });
}

void NotesActivity::showMenu(const uint32_t id) {
  if (!viewing_) {  // from the list: load the title for the delete prompt
    organizer::Object o;
    if (organizerStore().read(Coll::Notes, id, o) != Status::Ok) return;
    note_ = std::move(o);
  }
  std::vector<std::string> options = {tr(STR_ORG_EDIT_TITLE), tr(STR_ORG_EDIT_TEXT), tr(STR_DELETE)};
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "NoteMenu",
                                                                   StrId::STR_ORG_NOTES, options, 0, false, false),
                         [this, id](const ActivityResult& r) {
                           if (r.isCancelled) return;
                           switch (std::get<OptionSelectionResult>(r.data).index) {
                             case 0: editField(id, true); break;
                             case 1: editField(id, false); break;
                             default: deleteNote(id); break;
                           }
                         });
}

void NotesActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (viewing_) {
      viewing_ = false;
      requestUpdate();
    } else {
      ActivityResult cancelled;
      cancelled.isCancelled = true;
      setResult(std::move(cancelled));
      finish();
    }
    return;
  }
  if (!cardOk_) return;

  if (longPressFired_) {
    if (!mappedInput.isPressed(MappedInputManager::Button::Confirm)) longPressFired_ = false;
    return;
  }
  const auto& entries = organizerStore().entries(Coll::Notes);
  if (!viewing_ && mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
      mappedInput.getHeldTime() >= orgui::kLongPressMs && selected_ < entries.size()) {
    longPressFired_ = true;
    showMenu(entries[selected_].id);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (viewing_) showMenu(note_.id);
    else activate();
    return;
  }

  if (viewing_) {
    const size_t pages = std::max<size_t>(1, (lines_.size() + linesPerPage() - 1) / linesPerPage());
    nav_.onNextRelease([this, pages] {
      page_ = std::min(page_ + 1, pages - 1);
      requestUpdate();
    });
    nav_.onPreviousRelease([this] {
      page_ = page_ == 0 ? 0 : page_ - 1;
      requestUpdate();
    });
    return;
  }
  const int n = static_cast<int>(rowCount());
  nav_.onNextRelease([this, n] {
    selected_ = ButtonNavigator::nextIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
  nav_.onPreviousRelease([this, n] {
    selected_ = ButtonNavigator::previousIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
  nav_.onNextContinuous([this, n] {
    selected_ = ButtonNavigator::nextIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
  nav_.onPreviousContinuous([this, n] {
    selected_ = ButtonNavigator::previousIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
}

void NotesActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const std::string heading = viewing_ ? note_.title : std::string(tr(STR_ORG_NOTES));
  GUI.drawHeader(renderer, Rect{safeArea.x, metrics.topPadding, safeArea.width, metrics.headerHeight},
                 heading.c_str());
  const int contentTop = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int contentHeight = safeArea.y + safeArea.height - contentTop - metrics.verticalSpacing;

  if (!cardOk_) {
    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, contentTop + 20, tr(STR_ORG_NO_CARD));
  } else if (viewing_) {
    const int perPage = linesPerPage();
    const int lh = renderer.getLineHeight(UI_10_FONT_ID);
    int y = contentTop;
    const size_t first = page_ * static_cast<size_t>(perPage);
    for (size_t i = first; i < lines_.size() && i < first + static_cast<size_t>(perPage); ++i) {
      renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, y, lines_[i].c_str());
      y += lh;
    }
    if (lines_.empty()) renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, y, tr(STR_ORG_EMPTY));
  } else {
    const auto& entries = organizerStore().entries(Coll::Notes);
    GUI.drawList(
        renderer, Rect{safeArea.x, contentTop, safeArea.width, contentHeight}, rowCount(), selected_,
        [&entries](int i) -> std::string {
          return static_cast<size_t>(i) < entries.size() ? entries[static_cast<size_t>(i)].label
                                                         : std::string(tr(STR_ORG_NEW_NOTE));
        },
        nullptr);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), viewing_ ? tr(STR_EDIT) : tr(STR_OPEN), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
