#include "DateNotesActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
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

namespace {
constexpr int kMinYear = 2000;
constexpr int kMaxYear = 2099;

int daysInMonth(const int y, const int m) {
  static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
  return d[m - 1];
}

// Monday = 0 (Sakamoto's algorithm).
int weekdayMondayFirst(int y, const int m, const int d) {
  static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) --y;
  const int sundayFirst = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
  return (sundayFirst + 6) % 7;
}

const char* monthName(const int month) {
  switch (month) {
    case 1: return tr(STR_CAL_MONTH_1);
    case 2: return tr(STR_CAL_MONTH_2);
    case 3: return tr(STR_CAL_MONTH_3);
    case 4: return tr(STR_CAL_MONTH_4);
    case 5: return tr(STR_CAL_MONTH_5);
    case 6: return tr(STR_CAL_MONTH_6);
    case 7: return tr(STR_CAL_MONTH_7);
    case 8: return tr(STR_CAL_MONTH_8);
    case 9: return tr(STR_CAL_MONTH_9);
    case 10: return tr(STR_CAL_MONTH_10);
    case 11: return tr(STR_CAL_MONTH_11);
    default: return tr(STR_CAL_MONTH_12);
  }
}

const char* weekdayShort(const int index) {
  switch (index) {
    case 0: return tr(STR_CAL_DOW_1);
    case 1: return tr(STR_CAL_DOW_2);
    case 2: return tr(STR_CAL_DOW_3);
    case 3: return tr(STR_CAL_DOW_4);
    case 4: return tr(STR_CAL_DOW_5);
    case 5: return tr(STR_CAL_DOW_6);
    default: return tr(STR_CAL_DOW_7);
  }
}
}  // namespace

void DateNotesActivity::onEnter() {
  Activity::onEnter();
  cardOk_ = organizerEnsureLoaded();
  dayView_ = false;
  selected_ = 0;

  ReadingStatsDateTime now;
  today_.clear();
  if (getCurrentLocalReadingStatsDateTime(now) && now.date.isValid()) today_ = now.date;
  if (today_.isValid()) {
    year_ = today_.year;
    month_ = today_.month;
    day_ = today_.day;
  } else {
    // No clock: start on the latest dated note, otherwise on a fixed day the arrows can move from.
    year_ = 2026;
    month_ = 1;
    day_ = 1;
    if (cardOk_ && !organizerStore().entries(Coll::Events).empty()) {
      const std::string& last = organizerStore().entries(Coll::Events).back().date;
      year_ = atoi(last.substr(0, 4).c_str());
      month_ = atoi(last.substr(5, 2).c_str());
      day_ = atoi(last.substr(8, 2).c_str());
    }
  }
  year_ = std::clamp(year_, kMinYear, kMaxYear);
  computeMarks();
  requestUpdate();
}

std::string DateNotesActivity::dateString() const {
  char buf[16];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year_, month_, day_);
  return buf;
}

void DateNotesActivity::computeMarks() {
  std::fill(std::begin(marks_), std::end(marks_), false);
  if (!cardOk_) return;
  char prefix[12];
  snprintf(prefix, sizeof(prefix), "%04d-%02d-", year_, month_);
  for (const auto& e : organizerStore().entries(Coll::Events)) {
    if (e.date.compare(0, 8, prefix) != 0) continue;
    const int d = atoi(e.date.c_str() + 8);
    if (d >= 1 && d <= 31) marks_[d] = true;
  }
}

void DateNotesActivity::moveDays(const int delta) {
  const int step = delta < 0 ? -1 : 1;
  for (int i = 0; i < std::abs(delta); ++i) {
    day_ += step;
    if (day_ < 1) {
      if (--month_ < 1) {
        month_ = 12;
        --year_;
      }
      day_ = daysInMonth(year_, month_);
    } else if (day_ > daysInMonth(year_, month_)) {
      day_ = 1;
      if (++month_ > 12) {
        month_ = 1;
        ++year_;
      }
    }
  }
  if (year_ < kMinYear) {
    year_ = kMinYear;
    month_ = 1;
    day_ = 1;
  } else if (year_ > kMaxYear) {
    year_ = kMaxYear;
    month_ = 12;
    day_ = 31;
  }
  computeMarks();
  requestUpdate();
}

void DateNotesActivity::loadDay() {
  dayNotes_.clear();
  const std::string date = dateString();
  auto& store = organizerStore();
  const auto page = store.page(Coll::Events, 0, 50, date, date);
  for (const uint32_t id : page.ids) {
    organizer::Object o;
    if (store.read(Coll::Events, id, o) == Status::Ok) dayNotes_.push_back(std::move(o));
  }
  selected_ = std::min(selected_, dayNotes_.size());
}

void DateNotesActivity::addNote() {
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ORG_EVENT_TEXT), "",
                                              organizer::kEventTextMax, InputType::Text, 1),
      [this](const ActivityResult& r) {
        if (r.isCancelled) return;
        organizer::Object o;
        o.date = dateString();
        o.text = std::get<KeyboardResult>(r.data).text;
        const Status st = organizerStore().create(Coll::Events, o);
        orgui::toastFor(*this, renderer, st);
        computeMarks();
        loadDay();
        if (st == Status::Ok) selected_ = dayNotes_.empty() ? 0 : dayNotes_.size() - 1;
      });
}

void DateNotesActivity::editNote(const uint32_t id) {
  std::string current;
  for (const auto& n : dayNotes_) {
    if (n.id == id) current = n.text;
  }
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ORG_EVENT_TEXT), current,
                                              organizer::kEventTextMax, InputType::Text, 1),
      [this, id](const ActivityResult& r) {
        if (r.isCancelled) return;
        organizer::Object cur;
        if (organizerStore().read(Coll::Events, id, cur) == Status::Ok) {
          cur.text = std::get<KeyboardResult>(r.data).text;
          orgui::toastFor(*this, renderer, organizerStore().update(Coll::Events, cur, 0));
        }
        loadDay();
      });
}

void DateNotesActivity::deleteNote(const uint32_t id) {
  std::string text;
  for (const auto& n : dayNotes_) {
    if (n.id == id) text = n.text;
  }
  startActivityForResult(std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE), text),
                         [this, id](const ActivityResult& r) {
                           if (r.isCancelled) return;
                           bool existed = false;
                           orgui::toastFor(*this, renderer, organizerStore().remove(Coll::Events, id, existed));
                           computeMarks();
                           loadDay();
                         });
}

void DateNotesActivity::showMenu() {
  if (selected_ >= dayNotes_.size()) return;
  const uint32_t id = dayNotes_[selected_].id;
  std::vector<std::string> options = {tr(STR_ORG_EDIT_TEXT), tr(STR_DELETE)};
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "DateNoteMenu",
                                                                   StrId::STR_ORG_EVENTS, options, 0, false, false),
                         [this, id](const ActivityResult& r) {
                           if (r.isCancelled) return;
                           if (std::get<OptionSelectionResult>(r.data).index == 0) editNote(id);
                           else deleteNote(id);
                         });
}

void DateNotesActivity::activateDay() {
  if (selected_ >= dayNotes_.size()) {
    addNote();
    return;
  }
  const uint32_t id = dayNotes_[selected_].id;
  organizer::Object cur;
  if (organizerStore().read(Coll::Events, id, cur) == Status::Ok) {
    cur.done = !cur.done;
    orgui::toastFor(*this, renderer, organizerStore().update(Coll::Events, cur, 0));
  }
  loadDay();
  requestUpdate();
}

void DateNotesActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (dayView_) {
      dayView_ = false;
      computeMarks();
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

  if (!dayView_) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      dayView_ = true;
      selected_ = 0;
      loadDay();
      requestUpdate();
      return;
    }
    if (mappedInput.wasPressed(MappedInputManager::Button::Left)) return moveDays(-1);
    if (mappedInput.wasPressed(MappedInputManager::Button::Right)) return moveDays(1);
    if (mappedInput.wasPressed(MappedInputManager::Button::Up)) return moveDays(-7);
    if (mappedInput.wasPressed(MappedInputManager::Button::Down)) return moveDays(7);
    int tx = 0, ty = 0;
    if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(tx, ty)) {
      moveDays(tx < renderer.getScreenWidth() / 2 ? -1 : 1);
    }
    return;
  }

  if (longPressFired_) {
    if (!mappedInput.isPressed(MappedInputManager::Button::Confirm)) longPressFired_ = false;
    return;
  }
  if (mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
      mappedInput.getHeldTime() >= orgui::kLongPressMs) {
    longPressFired_ = true;
    showMenu();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateDay();
    return;
  }
  const int n = static_cast<int>(dayNotes_.size() + 1);
  nav_.onNextRelease([this, n] {
    selected_ = ButtonNavigator::nextIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
  nav_.onPreviousRelease([this, n] {
    selected_ = ButtonNavigator::previousIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
}

void DateNotesActivity::renderGrid(const int top, const int height) {
  const auto safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int cellW = safeArea.width / 7;
  const int dowH = renderer.getLineHeight(UI_10_FONT_ID) + 6;
  const int cellH = std::min((height - dowH) / 6, 90);
  const int left = safeArea.x + (safeArea.width - cellW * 7) / 2;

  for (int c = 0; c < 7; ++c) {
    const char* s = weekdayShort(c);
    renderer.drawText(UI_10_FONT_ID, left + c * cellW + (cellW - renderer.getTextWidth(UI_10_FONT_ID, s)) / 2, top,
                      s);
  }
  const int first = weekdayMondayFirst(year_, month_, 1);
  const int days = daysInMonth(year_, month_);
  for (int d = 1; d <= days; ++d) {
    const int slot = first + d - 1;
    const int x = left + (slot % 7) * cellW;
    const int y = top + dowH + (slot / 7) * cellH;
    const bool cursor = d == day_;
    if (cursor) renderer.fillRect(x + 2, y + 2, cellW - 4, cellH - 4, true);
    if (today_.isValid() && today_.year == year_ && today_.month == month_ && today_.day == d) {
      renderer.drawRect(x + 1, y + 1, cellW - 2, cellH - 2, 2, !cursor);
    }
    char num[4];
    snprintf(num, sizeof(num), "%d", d);
    const int tw = renderer.getTextWidth(UI_10_FONT_ID, num);
    renderer.drawText(UI_10_FONT_ID, x + (cellW - tw) / 2, y + cellH / 2 - renderer.getLineHeight(UI_10_FONT_ID) / 2,
                      num, !cursor);
    if (marks_[d]) {
      const int s = std::max(6, cellW / 7);
      renderer.fillRect(x + (cellW - s) / 2, y + cellH - s - 5, s, s, !cursor);
    }
  }
}

void DateNotesActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  char heading[48];
  if (dayView_) snprintf(heading, sizeof(heading), "%d %s %d", day_, monthName(month_), year_);
  else snprintf(heading, sizeof(heading), "%s %d", monthName(month_), year_);
  GUI.drawHeader(renderer, Rect{safeArea.x, metrics.topPadding, safeArea.width, metrics.headerHeight},
                 cardOk_ ? heading : tr(STR_ORG_EVENTS));
  const int contentTop = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int contentHeight = safeArea.y + safeArea.height - contentTop - metrics.verticalSpacing;

  if (!cardOk_) {
    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, contentTop + 20, tr(STR_ORG_NO_CARD));
  } else if (dayView_) {
    GUI.drawList(
        renderer, Rect{safeArea.x, contentTop, safeArea.width, contentHeight}, dayNotes_.size() + 1, selected_,
        [this](int i) -> std::string {
          if (static_cast<size_t>(i) >= dayNotes_.size()) return tr(STR_ORG_NEW_EVENT);
          const auto& n = dayNotes_[static_cast<size_t>(i)];
          return orgui::checkbox(n.done, n.text);
        },
        nullptr);
  } else {
    renderGrid(contentTop, contentHeight);
    if (!today_.isValid()) {
      renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding,
                        safeArea.y + safeArea.height - renderer.getLineHeight(UI_10_FONT_ID) - 4,
                        tr(STR_ORG_NO_CLOCK_HINT));
    }
  }

  const auto labels = dayView_ ? mappedInput.mapLabels(tr(STR_BACK), tr(STR_TOGGLE), tr(STR_DIR_UP), tr(STR_DIR_DOWN))
                               : mappedInput.mapLabels(tr(STR_BACK), tr(STR_OPEN), "<", ">");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
