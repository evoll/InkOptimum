#include "ListsActivity.h"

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

void ListsActivity::onEnter() {
  Activity::onEnter();
  cardOk_ = organizerEnsureLoaded();
  inList_ = false;
  selected_ = 0;
  requestUpdate();
}

size_t ListsActivity::rowCount() const {
  return inList_ ? list_.items.size() + 1 : organizerStore().count(Coll::Lists) + 1;
}

void ListsActivity::openList(const uint32_t id) {
  organizer::Object o;
  if (organizerStore().read(Coll::Lists, id, o) != Status::Ok) return;
  list_ = std::move(o);
  inList_ = true;
  selected_ = 0;
  requestUpdate();
}

// Reads the open list again, applies `change` to that fresh copy and saves it (no revision check: the reader is the
// source of truth and the change is applied to what is on the card right now).
bool ListsActivity::modify(const std::function<bool(organizer::Object&)>& change) {
  organizer::Object cur;
  if (organizerStore().read(Coll::Lists, list_.id, cur) != Status::Ok) {
    inList_ = false;  // deleted through the API in the meantime
    return false;
  }
  if (!change(cur)) {
    list_ = std::move(cur);
    return false;
  }
  const Status st = organizerStore().update(Coll::Lists, cur, 0);
  if (st != Status::Ok) {
    orgui::toastFor(*this, renderer, st);
    return false;
  }
  list_ = std::move(cur);
  return true;
}

void ListsActivity::createList() {
  if (organizerStore().count(Coll::Lists) >= organizer::kMaxLists) {
    orgui::toastFor(*this, renderer, Status::LimitReached);
    return;
  }
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ORG_LIST_NAME), "", organizer::kTitleMax,
                                              InputType::Text, 1),
      [this](const ActivityResult& r) {
        if (r.isCancelled) return;
        const std::string name = std::get<KeyboardResult>(r.data).text;
        std::vector<std::string> options = {tr(STR_ORG_KIND_TODO), tr(STR_ORG_KIND_SHOPPING)};
        startActivityForResult(
            std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "ListKind", StrId::STR_ORG_LISTS, options,
                                                      0, false, false),
            [this, name](const ActivityResult& r2) {
              if (r2.isCancelled) return;
              organizer::Object o;
              o.title = name;
              o.kind = std::get<OptionSelectionResult>(r2.data).index == 1 ? "shopping" : "todo";
              const Status st = organizerStore().create(Coll::Lists, o);
              if (st != Status::Ok) {
                orgui::toastFor(*this, renderer, st);
                return;
              }
              const auto& entries = organizerStore().entries(Coll::Lists);
              for (size_t i = 0; i < entries.size(); ++i) {
                if (entries[i].id == o.id) selected_ = i;
              }
            });
      });
}

void ListsActivity::addItem() {
  if (list_.items.size() >= organizer::kMaxItems) {
    orgui::toastFor(*this, renderer, Status::LimitReached);
    return;
  }
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ORG_ITEM_TEXT), "",
                                              organizer::kItemTextMax, InputType::Text, 1),
      [this](const ActivityResult& r) {
        if (r.isCancelled) return;
        const std::string text = std::get<KeyboardResult>(r.data).text;
        modify([&text](organizer::Object& o) {
          if (o.items.size() >= organizer::kMaxItems) return false;
          organizer::Item it;
          it.text = text;
          o.items.push_back(std::move(it));
          return true;
        });
        selected_ = list_.items.empty() ? 0 : list_.items.size() - 1;
      });
}

void ListsActivity::editItem(const uint32_t itemId) {
  std::string current;
  for (const auto& it : list_.items) {
    if (it.id == itemId) current = it.text;
  }
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ORG_ITEM_TEXT), current,
                                              organizer::kItemTextMax, InputType::Text, 1),
      [this, itemId](const ActivityResult& r) {
        if (r.isCancelled) return;
        const std::string text = std::get<KeyboardResult>(r.data).text;
        modify([&](organizer::Object& o) {
          for (auto& it : o.items) {
            if (it.id == itemId) {
              it.text = text;
              return true;
            }
          }
          return false;  // the item was removed in the meantime
        });
      });
}

void ListsActivity::moveItem(const uint32_t itemId, const int delta) {
  modify([&](organizer::Object& o) {
    for (size_t i = 0; i < o.items.size(); ++i) {
      if (o.items[i].id != itemId) continue;
      const long target = static_cast<long>(i) + delta;
      if (target < 0 || target >= static_cast<long>(o.items.size())) return false;
      std::swap(o.items[i], o.items[static_cast<size_t>(target)]);
      selected_ = static_cast<size_t>(target);
      return true;
    }
    return false;
  });
}

void ListsActivity::deleteItem(const uint32_t itemId) {
  modify([&](organizer::Object& o) {
    const auto it = std::remove_if(o.items.begin(), o.items.end(),
                                   [itemId](const organizer::Item& i) { return i.id == itemId; });
    if (it == o.items.end()) return false;
    o.items.erase(it, o.items.end());
    return true;
  });
  const size_t n = list_.items.size();
  selected_ = std::min(selected_, n);  // n = the "Add item" row
}

void ListsActivity::renameList() {
  const uint32_t id = list_.id;
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ORG_LIST_NAME), list_.title,
                                              organizer::kTitleMax, InputType::Text, 1),
      [this, id](const ActivityResult& r) {
        if (r.isCancelled) return;
        organizer::Object cur;
        if (organizerStore().read(Coll::Lists, id, cur) != Status::Ok) return;
        cur.title = std::get<KeyboardResult>(r.data).text;
        orgui::toastFor(*this, renderer, organizerStore().update(Coll::Lists, cur, 0));
      });
}

void ListsActivity::deleteList() {
  const uint32_t id = list_.id;
  startActivityForResult(std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE), list_.title),
                         [this, id](const ActivityResult& r) {
                           if (r.isCancelled) return;
                           bool existed = false;
                           const Status st = organizerStore().remove(Coll::Lists, id, existed);
                           if (st != Status::Ok) {
                             orgui::toastFor(*this, renderer, st);
                             return;
                           }
                           inList_ = false;
                           selected_ = std::min(selected_, organizerStore().count(Coll::Lists));
                         });
}

void ListsActivity::showMenu() {
  if (!inList_) {
    const auto& entries = organizerStore().entries(Coll::Lists);
    if (selected_ >= entries.size()) return;
    organizer::Object o;
    if (organizerStore().read(Coll::Lists, entries[selected_].id, o) != Status::Ok) return;
    list_ = std::move(o);
    std::vector<std::string> options = {tr(STR_RENAME), tr(STR_ORG_CHANGE_KIND), tr(STR_DELETE)};
    startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "ListMenu",
                                                                     StrId::STR_ORG_LISTS, options, 0, false, false),
                           [this](const ActivityResult& r) {
                             if (r.isCancelled) return;
                             switch (std::get<OptionSelectionResult>(r.data).index) {
                               case 0: renameList(); break;
                               case 1: {
                                 organizer::Object cur;
                                 if (organizerStore().read(Coll::Lists, list_.id, cur) != Status::Ok) break;
                                 cur.kind = cur.kind == "shopping" ? "todo" : "shopping";
                                 orgui::toastFor(*this, renderer, organizerStore().update(Coll::Lists, cur, 0));
                                 break;
                               }
                               default: deleteList(); break;
                             }
                           });
    return;
  }
  if (selected_ >= list_.items.size()) return;
  const uint32_t itemId = list_.items[selected_].id;
  std::vector<std::string> options = {tr(STR_ORG_EDIT_TEXT), tr(STR_ORG_MOVE_UP), tr(STR_ORG_MOVE_DOWN),
                                      tr(STR_DELETE)};
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "ItemMenu",
                                                                   StrId::STR_ORG_LISTS, options, 0, false, false),
                         [this, itemId](const ActivityResult& r) {
                           if (r.isCancelled) return;
                           switch (std::get<OptionSelectionResult>(r.data).index) {
                             case 0: editItem(itemId); break;
                             case 1: moveItem(itemId, -1); break;
                             case 2: moveItem(itemId, 1); break;
                             default: deleteItem(itemId); break;
                           }
                         });
}

void ListsActivity::activate() {
  if (!inList_) {
    const auto& entries = organizerStore().entries(Coll::Lists);
    if (selected_ >= entries.size()) createList();
    else openList(entries[selected_].id);
    return;
  }
  if (selected_ >= list_.items.size()) {
    addItem();
    return;
  }
  const uint32_t itemId = list_.items[selected_].id;
  modify([itemId](organizer::Object& o) {
    for (auto& it : o.items) {
      if (it.id == itemId) {
        it.done = !it.done;
        return true;
      }
    }
    return false;
  });
  requestUpdate();
}

void ListsActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (inList_) {
      const auto& entries = organizerStore().entries(Coll::Lists);
      for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].id == list_.id) selected_ = i;
      }
      inList_ = false;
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
  if (mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
      mappedInput.getHeldTime() >= orgui::kLongPressMs) {
    longPressFired_ = true;
    showMenu();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activate();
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

void ListsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const std::string heading = inList_ ? list_.title : std::string(tr(STR_ORG_LISTS));
  GUI.drawHeader(renderer, Rect{safeArea.x, metrics.topPadding, safeArea.width, metrics.headerHeight},
                 heading.c_str());
  const int contentTop = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int contentHeight = safeArea.y + safeArea.height - contentTop - metrics.verticalSpacing;
  const Rect area{safeArea.x, contentTop, safeArea.width, contentHeight};

  if (!cardOk_) {
    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, contentTop + 20, tr(STR_ORG_NO_CARD));
  } else if (inList_) {
    GUI.drawList(
        renderer, area, rowCount(), selected_,
        [this](int i) -> std::string {
          if (static_cast<size_t>(i) >= list_.items.size()) return tr(STR_ORG_NEW_ITEM);
          const auto& it = list_.items[static_cast<size_t>(i)];
          return orgui::checkbox(it.done, it.text);
        },
        nullptr);
  } else {
    const auto& entries = organizerStore().entries(Coll::Lists);
    GUI.drawList(
        renderer, area, rowCount(), selected_,
        [&entries](int i) -> std::string {
          return static_cast<size_t>(i) < entries.size() ? entries[static_cast<size_t>(i)].label
                                                         : std::string(tr(STR_ORG_NEW_LIST));
        },
        [&entries](int i) -> std::string {
          if (static_cast<size_t>(i) >= entries.size()) return {};
          const auto& e = entries[static_cast<size_t>(i)];
          return std::string(e.kind == "shopping" ? tr(STR_ORG_KIND_SHOPPING) : tr(STR_ORG_KIND_TODO)) + "  " +
                 std::to_string(e.done) + "/" + std::to_string(e.total);
        });
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), inList_ ? tr(STR_TOGGLE) : tr(STR_OPEN), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
