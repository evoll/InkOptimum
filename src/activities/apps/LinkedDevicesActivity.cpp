#include "LinkedDevicesActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <memory>

#include "MappedInputManager.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/CompanionV1Server.h"

void LinkedDevicesActivity::load() {
  companionv1::reloadPairs();
  rows_.clear();
  for (const auto& r : companionv1::pairs().all()) {
    inkv1::PairRecord row;
    row.pairId = r.pairId;
    row.name = r.name;  // K is deliberately not copied
    rows_.push_back(std::move(row));
  }
}

void LinkedDevicesActivity::onEnter() {
  Activity::onEnter();
  load();
  selected_ = 0;
  requestUpdate();
}

void LinkedDevicesActivity::onExit() {
  Activity::onExit();
  rows_.clear();
}

void LinkedDevicesActivity::revokeSelected() {
  if (selected_ >= rows_.size()) return;
  const std::string id = rows_[selected_].pairId;
  const std::string name = rows_[selected_].name;
  startActivityForResult(std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_UNPAIR_DEVICE), name),
                         [this, id](const ActivityResult& r) {
                           if (r.isCancelled) return;
                           companionv1::forgetPair(id);
                           load();
                           const size_t n = rows_.size();
                           selected_ = n == 0 ? 0 : (selected_ >= n ? n - 1 : selected_);
                         });
}

void LinkedDevicesActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    ActivityResult cancelled;
    cancelled.isCancelled = true;
    setResult(std::move(cancelled));
    finish();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    revokeSelected();
    return;
  }
  const int n = static_cast<int>(rows_.size());
  if (n == 0) return;
  nav_.onNextRelease([this, n] {
    selected_ = ButtonNavigator::nextIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
  nav_.onPreviousRelease([this, n] {
    selected_ = ButtonNavigator::previousIndex(static_cast<int>(selected_), n);
    requestUpdate();
  });
}

void LinkedDevicesActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  GUI.drawHeader(renderer, Rect{safeArea.x, metrics.topPadding, safeArea.width, metrics.headerHeight},
                 tr(STR_LINKED_DEVICES));
  const int contentTop = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int contentHeight = safeArea.y + safeArea.height - contentTop - metrics.verticalSpacing;
  const size_t rows = rows_.size();
  if (rows == 0) {
    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, contentTop + 20, tr(STR_NO_LINKED_DEVICES));
  } else {
    GUI.drawList(
        renderer, Rect{safeArea.x, contentTop, safeArea.width, contentHeight}, rows, selected_,
        [this](int i) { return rows_[static_cast<size_t>(i)].name; }, nullptr, nullptr,
        [this](int i) { return rows_[static_cast<size_t>(i)].pairId; });
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), rows ? tr(STR_UNPAIR_DEVICE) : "", tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
