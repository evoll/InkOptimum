#include "ClippingNoteActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr int kMargin = 18;
constexpr int kMaxLines = 120;
}  // namespace

void ClippingNoteActivity::onEnter() {
  Activity::onEnter();
  layout();
  requestUpdate(true);
}

// The quote, an empty line, then the note with its own paragraphs.
void ClippingNoteActivity::layout() {
  const int width = renderer.getScreenWidth() - 2 * kMargin;
  lines_.clear();
  auto addParagraphs = [this, width](const std::string& text) {
    size_t at = 0;
    while (at <= text.size() && lines_.size() < static_cast<size_t>(kMaxLines)) {
      size_t end = text.find('\n', at);
      if (end == std::string::npos) end = text.size();
      std::string paragraph = text.substr(at, end - at);
      paragraph.erase(std::remove(paragraph.begin(), paragraph.end(), '\r'), paragraph.end());
      if (paragraph.empty()) {
        lines_.emplace_back();
      } else {
        for (auto& line : renderer.wrappedText(UI_10_FONT_ID, paragraph.c_str(), width,
                                               kMaxLines - static_cast<int>(lines_.size()))) {
          lines_.push_back(std::move(line));
        }
      }
      at = end + 1;
    }
  };
  addParagraphs("«" + text_ + "»");
  lines_.emplace_back();
  addParagraphs(note_);
  firstLine_ = 0;
}

void ClippingNoteActivity::finishWith(const bool cancelled) {
  ActivityResult result;
  result.isCancelled = cancelled;
  setResult(std::move(result));
  finish();
}

void ClippingNoteActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finishWith(true);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    finishWith(false);
    return;
  }
  auto page = [this](const bool forward) {
    const size_t next = forward ? firstLine_ + perPage_ : (firstLine_ > perPage_ ? firstLine_ - perPage_ : 0);
    if (next < lines_.size() && next != firstLine_) {
      firstLine_ = next;
      requestUpdate();
    }
  };
  if (mappedInput.hasTouch()) {
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Up) return page(true);
    if (swipe == MappedInputManager::SwipeDir::Down) return page(false);
    int tx = 0;
    int ty = 0;
    if (mappedInput.wasScreenTapped(tx, ty)) {
      finishWith(false);
      return;
    }
  }
  navigator_.onNextRelease([&page] { page(true); });
  navigator_.onPreviousRelease([&page] { page(false); });
}

void ClippingNoteActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 color_.empty() ? tr(STR_CLIPPINGS) : color_.c_str(), nullptr, true);
  const int top = metrics.topPadding + metrics.headerHeight + 8;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  perPage_ = static_cast<size_t>(
      std::max(1, (renderer.getScreenHeight() - top - metrics.buttonHintsHeight - 8) / lineHeight));
  for (size_t i = 0; i < perPage_ && firstLine_ + i < lines_.size(); ++i) {
    renderer.drawText(UI_10_FONT_ID, kMargin, top + static_cast<int>(i) * lineHeight, lines_[firstLine_ + i].c_str());
  }
  const bool paged = lines_.size() > perPage_;
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_OPEN), paged ? tr(STR_DIR_UP) : "",
                                            paged ? tr(STR_DIR_DOWN) : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  renderer.displayBuffer();
}
