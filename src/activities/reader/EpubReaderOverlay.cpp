// Toolbar reader menu for the EPUB reader (crosspoint #4410 chrome + #4584 double-paint fix).
// Settings -> Reader -> Reader menu style -> Toolbar. A bottom sheet is painted over the page that is already on
// screen: scrub row (chapter back / progress / chapter forward) and a Contents / Text / More tool row. Contents opens
// a paged chapter list; Text a short list of live text settings (a tap steps the value); More lists the reader menu entries and runs the chosen one
// (option screens and per-book profiles still hand over to the full-screen menu).
#include <Epub/PrintedPages.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

#include "SdCardFontSystem.h"

#include "util/ButtonNavigator.h"
#include "EpubReaderActivity.h"
#include "InkOptimumSettings.h"
#include "MappedInputManager.h"
#include "ReaderToolbarUi.h"
#include "activities/RenderLock.h"

namespace {
constexpr unsigned long PANEL_HOLD_MS = 600;
constexpr int PANEL_HOLD_STEP = 10;
constexpr int TEXT_ROW_COUNT = 3;  // font size, line spacing, alignment
int clampPct(int v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }
}  // namespace

void EpubReaderActivity::releaseToolbarUi() {
  RenderLock lock;  // the render task may be painting through it
  delete toolbarUi;
  toolbarUi = nullptr;
}

// Same entries, in the same order, as the full-screen reader menu would show for this page.
void EpubReaderActivity::buildMoreItems() {
  bool bookmarked = false;
  bool completed = false;
  {
    RenderLock lock;
    const uint16_t bmSpine = static_cast<uint16_t>(currentSpineIndex);
    const float bmProgress =
        (section && section->pageCount > 0) ? static_cast<float>(section->currentPage) / section->pageCount : 0.0f;
    const int bmPageCount = (section && section->pageCount > 0) ? section->pageCount : 1;
    bookmarked = BOOKMARKS.hasBookmarkForPage(bmSpine, bmProgress, bmPageCount);
    completed = stats.isCompleted;
  }
  const bool hasPrintedPages = epub && PrintedPages::ensureBuilt(*epub) && PrintedPages::hasNumeric(epub->getCachePath());
  moreItems = EpubReaderMenuActivity::buildMenuItems(
      !currentPageFootnotes.empty(), !BOOKMARKS.getBookmarks().empty(), !clippings.empty(), bookmarked, completed,
      SETTINGS.statusBarTimeLeft != InkOptimumSettings::STATUS_BAR_TIME_LEFT::TIME_LEFT_HIDE, hasPrintedPages);
}

std::string EpubReaderActivity::moreRowValue(const int row) const {
  if (row < 0 || row >= static_cast<int>(moreItems.size())) return "";
  switch (moreItems[row].action) {
    case EpubReaderMenuActivity::MenuAction::ROTATE_SCREEN: {
      static constexpr StrId kOrient[] = {StrId::STR_PORTRAIT, StrId::STR_LANDSCAPE_CW, StrId::STR_INVERTED,
                                          StrId::STR_LANDSCAPE_CCW};
      return I18N.get(kOrient[SETTINGS.orientation % 4]);
    }
    case EpubReaderMenuActivity::MenuAction::AUTO_PAGE_TURN:
      return automaticPageTurnActive ? std::to_string(getAutoPageTurnIntervalSeconds()) : "";
    default:
      return "";
  }
}

std::string EpubReaderActivity::textRowName(const int row) const {
  switch (row) {
    case 0: return tr(STR_FONT_SIZE);
    case 1: return tr(STR_LINE_SPACING);
    case 2: return tr(STR_PARA_ALIGNMENT);
    default: return "";
  }
}

std::string EpubReaderActivity::textRowValue(const int row) const {
  static constexpr StrId kAlign[] = {StrId::STR_JUSTIFY, StrId::STR_ALIGN_LEFT, StrId::STR_CENTER, StrId::STR_ALIGN_RIGHT,
                                     StrId::STR_BOOK_S_STYLE};
  switch (row) {
    case 0:
      if (SETTINGS.sdFontFamilyName[0] != '\0') return SETTINGS.sdFontFamilyName;
      return std::to_string(InkOptimumSettings::getReaderFontPointSize(static_cast<InkOptimumSettings::FONT_SIZE>(SETTINGS.fontSize))) + " pt";
    case 1: return std::to_string(SETTINGS.lineHeightPercent) + "%";
    case 2: return I18N.get(kAlign[SETTINGS.paragraphAlignment % (sizeof(kAlign) / sizeof(kAlign[0]))]);
    default: return "";
  }
}

// A tap steps the value forward, the left third of a touch row or Page back steps it backwards; both wrap at the ends.
// The book is re-laid out under the open sheet.
void EpubReaderActivity::applyTextRow(const int row, const int direction) {
  const bool forward = direction >= 0;
  bool changed = false;
  switch (row) {
    case 0:
      if (sdFontSystem.changeReaderFontSize(/*larger=*/forward)) {
        changed = true;
      } else {
        // End of the size range: wrap to the other end.
        for (int i = 0; i < 24 && sdFontSystem.changeReaderFontSize(/*larger=*/!forward); ++i) changed = true;
      }
      break;
    case 1: {
      int v = SETTINGS.lineHeightPercent + (forward ? 10 : -10);
      if (v > InkOptimumSettings::MAX_LINE_HEIGHT_PERCENT) v = InkOptimumSettings::MIN_LINE_HEIGHT_PERCENT;
      if (v < InkOptimumSettings::MIN_LINE_HEIGHT_PERCENT) v = InkOptimumSettings::MAX_LINE_HEIGHT_PERCENT;
      SETTINGS.lineHeightPercent = static_cast<uint8_t>(v);
      changed = true;
      break;
    }
    case 2:
      SETTINGS.paragraphAlignment = static_cast<uint8_t>((SETTINGS.paragraphAlignment + (forward ? 1 : 4)) % 5);
      changed = true;
      break;
    default:
      break;
  }
  if (!changed) return;
  {
    RenderLock lock;
    discardOverlayPage();  // the snapshot is laid out with the old settings
  }
  reindexCurrentSection();  // saves, re-paginates; renderBook puts the open sheet back on top
}

// A More row: orientation steps in place; entries the full-screen menu handles itself (option screens, profiles,
// Bluetooth) hand over to that menu; everything else closes the sheet and runs the same action the menu would forward.
void EpubReaderActivity::activateMoreRow(const int row) {
  if (row < 0 || row >= static_cast<int>(moreItems.size())) return;
  using Action = EpubReaderMenuActivity::MenuAction;
  const Action action = moreItems[row].action;
  switch (action) {
    case Action::ROTATE_SCREEN: {
      {
        RenderLock lock;
        discardOverlayPage();  // the snapshot belongs to the old orientation
      }
      applyOrientation(static_cast<uint8_t>((SETTINGS.orientation + 1) % 4));  // re-lays out; the sheet is put back
      return;
    }
    case Action::READER_OPTIONS:
    case Action::CONTROLS_OPTIONS:
    case Action::BLUETOOTH:
    case Action::READING_PROFILES:
      forceFullReaderMenu = true;
      readerMenuRequested = true;
      closeOverlayToPage();
      return;
    default:
      break;
  }
  closeOverlayToPage();
  returnToReaderMenuOnBack = true;  // Back from the action's screen brings the toolbar back
  onReaderMenuConfirm(action);
}

void EpubReaderActivity::discardToolbarUiOnExit() {
  delete toolbarUi;
  toolbarUi = nullptr;
}

bool EpubReaderActivity::usesToolbarMenu() const {
  return SETTINGS.readerMenuStyle == InkOptimumSettings::READER_MENU_TOOLBAR;
}

void EpubReaderActivity::discardOverlayPage() {
  if (!overlayPageStored) return;
  renderer.restoreBwBuffer();  // restores and frees the copy; the caller redraws the page afterwards anyway
  overlayPageStored = false;
}

// Paints the chrome onto the framebuffer. Caller holds the RenderLock (or is the render task).
void EpubReaderActivity::renderOverlay() {
  if (!epub || !section || !toolbarUi) return;
  ReaderToolbarUi::Model model;
  const Overlay current = overlay.load();
  model.activeTool = (current == Overlay::Toolbar && !panelCursorShown) ? -1 : focusedTool;
  std::string chapterTitle, pageInfo;
  if (current == Overlay::Toolbar) {
    const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
    chapterTitle = tocIndex >= 0 ? epub->getTocItem(tocIndex).title : std::string(tr(STR_UNNAMED));
    const int pageCount = section->pageCount;
    const float percent = getCurrentBookProgressPercent();
    pageInfo = std::to_string(section->currentPage + 1) + "/" + std::to_string(pageCount) + "   " +
               std::to_string(clampPct(static_cast<int>(percent + 0.5f))) + "%";
    model.chapterTitle = chapterTitle.c_str();
    model.pageInfo = pageInfo.c_str();
    model.progressPermille = static_cast<int>(percent * 10.0f + 0.5f);
    toolbarUi->setModel(model);
    toolbarUi->render();
    return;
  }
  model.panel = true;
  model.denseRows = !mappedInput.hasTouch();
  model.selectedIndex = panelCursorShown ? panelIndex : -1;
  if (current == Overlay::Text) {
    model.panelTitle = tr(STR_TOOL_TEXT);
    model.activeTool = 1;
    model.itemCount = TEXT_ROW_COUNT;
    model.rowText = [this](int i) { return textRowName(i); };
    model.rowValue = [this](int i) { return textRowValue(i); };
    toolbarUi->setModel(model);
    toolbarUi->render();
    return;
  }
  if (current == Overlay::More) {
    model.panelTitle = tr(STR_MORE);
    model.activeTool = 2;
    model.itemCount = static_cast<int>(moreItems.size());
    model.rowText = [this](int i) { return std::string(I18N.get(moreItems[i].labelId)); };
    model.rowValue = [this](int i) { return moreRowValue(i); };
    toolbarUi->setModel(model);
    toolbarUi->render();
    return;
  }
  model.activeTool = 0;
  model.panelTitle = tr(STR_SELECT_CHAPTER);
  model.itemCount = epub->getTocItemsCount();
  model.rowText = [this](int i) {
    const auto item = epub->getTocItem(i);
    const int depth = item.level > 1 ? (item.level - 1) * 2 : 0;
    return std::string(depth, ' ') + item.title;
  };
  toolbarUi->setModel(model);
  toolbarUi->render();
}

// Loop task: chrome onto the page that is already in the framebuffer + one FAST refresh.
void EpubReaderActivity::paintOverlayNow() {
  RenderLock lock;
  renderOverlay();
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

// Render task, right after a page finished: the overlay was open while the page was rendering.
void EpubReaderActivity::overlayPageDrawn() {
  if (overlay.load() == Overlay::None || !toolbarUi) return;
  // Snapshot of the clean page: stepping back from the panel to the toolbar restores it without a re-render.
  discardOverlayPage();
  overlayPageStored = renderer.storeBwBuffer();
  // openOverlay() compares this counter after it gets the lock: if it moved, the chrome is already painted.
  ++overlayPaintsAfterRender;
  renderOverlay();
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void EpubReaderActivity::openOverlay(Overlay target) {
  const Overlay previous = overlay.load();
  const uint32_t paintsBefore = overlayPaintsAfterRender.load();
  if (!toolbarUi) toolbarUi = new ReaderToolbarUi(renderer);
  if (previous == Overlay::None) toolbarUi->begin();
  panelCursorShown = !mappedInput.hasTouch();
  if (target == Overlay::Toolbar) {
    focusedTool = 0;
  } else if (target == Overlay::Text) {
    panelIndex = 0;
    toolbarUi->nav().reset();
  } else if (target == Overlay::More) {
    buildMoreItems();
    panelIndex = 0;
    toolbarUi->nav().reset();
  } else if (target == Overlay::Contents) {
    RenderLock lock;
    const int toc = epub ? epub->getTocIndexForSpineIndex(currentSpineIndex) : -1;
    panelIndex = std::max(0, toc);
    toolbarUi->nav().reset(panelIndex);
    toolbarUi->nav().top = panelIndex;
  }
  panelHoldJumped = false;
  // Publish only now that the state is set up: the render task paints the overlay as soon as it sees it open.
  overlay.store(target);

  if (!section || !pageRendered.load(std::memory_order_acquire)) {
    requestUpdate();  // no page on screen yet: the render task draws the overlay after it
    return;
  }
  RenderLock lock;  // the render task shares the framebuffer
  if (previous == Overlay::None && overlayPaintsAfterRender.load() != paintsBefore) {
    // A page render was in flight: it finished while this waited for the lock, saw the overlay open, snapshotted the
    // clean page and painted the chrome. Painting again would snapshot the page with the chrome on it and push a
    // second refresh (crosspoint #4584).
    return;
  }
  if (previous == Overlay::None) {
    overlayPageStored = renderer.storeBwBuffer();
  } else if (overlayPageStored) {
    renderer.restoreBwBuffer();  // wipe the previous chrome back to the clean page
    overlayPageStored = renderer.storeBwBuffer();
  }
  renderOverlay();
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void EpubReaderActivity::closeOverlayToPage() {
  overlay.store(Overlay::None);
  releaseToolbarUi();
  {
    RenderLock lock;
    discardOverlayPage();
  }
  requestUpdate();  // redraw the clean page (with its grayscale pass)
}

void EpubReaderActivity::overlayJumpToSpine(const int spine, const std::string& anchor) {
  {
    RenderLock lock(*this);
    clearLogicalPageCarry();
    currentSpineIndex = spine;
    pendingAnchor = anchor;
    nextPageNumber = 0;
    pendingPageJump = 0;
    section.reset();
    logicalStatusCacheSpineIndex = -1;
    logicalStatusCacheLocalPageCount = -1;
    invalidateEpubTocPageWindow();
    discardOverlayPage();  // the stored page belongs to the old chapter
  }
  requestUpdate();  // renderBook redraws the page and puts the open overlay back on top (overlayPageDrawn)
}

void EpubReaderActivity::handleOverlayInput() {
  if (!toolbarUi || !epub) return;
  const auto routed = toolbarUi->route(mappedInput);
  const Overlay current = overlay.load();
  const auto gotoSpine = [this](int target) {
    target = std::clamp(target, 0, epub->getSpineItemsCount() - 1);
    if (target != currentSpineIndex) overlayJumpToSpine(target, std::string());
  };
  const auto runTool = [&](int tool) {
    focusedTool = tool;
    if (tool == 0) {
      openOverlay(Overlay::Contents);
    } else if (tool == 1) {
      openOverlay(Overlay::Text);
    } else {
      openOverlay(Overlay::More);
    }
  };

  if (current == Overlay::Toolbar) {
    switch (routed.event) {
      case ReaderToolbarUi::Event::Dismiss:
        closeOverlayToPage();
        return;
      case ReaderToolbarUi::Event::Tool:
        runTool(routed.value);
        return;
      case ReaderToolbarUi::Event::PrevChapter:
        gotoSpine(currentSpineIndex - 1);
        return;
      case ReaderToolbarUi::Event::NextChapter:
        gotoSpine(currentSpineIndex + 1);
        return;
      case ReaderToolbarUi::Event::Scrub:
        gotoSpine(static_cast<int>((static_cast<float>(routed.permille) / 1000.0f) *
                                       static_cast<float>(epub->getSpineItemsCount() - 1) +
                                   0.5f));
        return;
      default:
        break;
    }
    if (routed.routed) return;
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      closeOverlayToPage();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
      focusedTool = (focusedTool + 2) % 3;
      panelCursorShown = true;
      paintOverlayNow();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
      focusedTool = (focusedTool + 1) % 3;
      panelCursorShown = true;
      paintOverlayNow();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      runTool(focusedTool);
      return;
    }
    const bool prev = mappedInput.wasReleased(MappedInputManager::Button::Up);
    const bool next = mappedInput.wasReleased(MappedInputManager::Button::Down);
    if (prev || next) gotoSpine(currentSpineIndex + (next ? 1 : -1));
    return;
  }

  // Contents / Text panels.
  const int count = current == Overlay::Text   ? TEXT_ROW_COUNT
                    : current == Overlay::More ? static_cast<int>(moreItems.size())
                                               : epub->getTocItemsCount();
  const int pageRows = std::max(1, toolbarUi->visibleRows());
  const auto activateRow = [this, count](int direction = 1) {
    if (panelIndex < 0 || panelIndex >= count) return;
    if (overlay.load() == Overlay::Text) {
      applyTextRow(panelIndex, direction);
      return;
    }
    if (overlay.load() == Overlay::More) {
      activateMoreRow(panelIndex);
      return;
    }
    const auto item = epub->getTocItem(panelIndex);
    overlay.store(Overlay::None);
    releaseToolbarUi();
    if (item.spineIndex != -1) {
      overlayJumpToSpine(item.spineIndex, item.anchor);
    } else {
      closeOverlayToPage();
    }
  };
  const auto dismissPanel = [this] {
    overlay.store(Overlay::Toolbar);
    focusedTool = 0;
    if (overlayPageStored) {
      {
        RenderLock lock;
        renderer.restoreBwBuffer();
        overlayPageStored = renderer.storeBwBuffer();
      }
      paintOverlayNow();
      return;
    }
    requestUpdate();
  };
  const auto pageList = [this, count, pageRows](int direction) {
    if (count <= 0) return;
    const bool moved = toolbarUi->nav().scrollBy(direction * pageRows, count);
    if (panelCursorShown) {
      panelIndex = std::clamp(panelIndex + direction * pageRows, 0, count - 1);
      paintOverlayNow();
      return;
    }
    if (moved) paintOverlayNow();
  };

  switch (routed.event) {
    case ReaderToolbarUi::Event::Dismiss:
      dismissPanel();
      return;
    case ReaderToolbarUi::Event::Tool:
      if ((routed.value == 0 && current == Overlay::Contents) || (routed.value == 1 && current == Overlay::Text) ||
          (routed.value == 2 && current == Overlay::More)) {
        return;
      }
      runTool(routed.value);
      return;
    case ReaderToolbarUi::Event::Row:
      // The right-edge strip pages the sheet (upper half = previous, lower half = next).
      if (routed.x >= renderer.getScreenWidth() - 44) {
        pageList(routed.y >= renderer.getScreenHeight() - (renderer.getScreenHeight() * 62) / 200 ? 1 : -1);
        return;
      }
      panelIndex = routed.value;
      panelCursorShown = false;
      // Text rows: the left third steps backwards, the rest forwards.
      activateRow(current == Overlay::Text && routed.x < renderer.getScreenWidth() / 3 ? -1 : 1);
      return;
    default:
      break;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    pageList(swipe == MappedInputManager::SwipeDir::Up ? 1 : -1);
    return;
  }
  if (routed.routed) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    dismissPanel();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateRow();
    return;
  }
  if (current == Overlay::Text) {
    // Page buttons step the highlighted setting down / up (Confirm steps up, as before).
    const bool back = mappedInput.wasReleased(MappedInputManager::Button::PageBack);
    if (back || mappedInput.wasReleased(MappedInputManager::Button::PageForward)) {
      activateRow(back ? -1 : 1);
      return;
    }
  }
  if (count > 0) {
    const bool up = mappedInput.isPressed(MappedInputManager::Button::Up) ||
                    mappedInput.isPressed(MappedInputManager::Button::Left);
    const bool down = mappedInput.isPressed(MappedInputManager::Button::Down) ||
                      mappedInput.isPressed(MappedInputManager::Button::Right);
    if (!panelHoldJumped && (up || down) && mappedInput.getHeldTime() >= PANEL_HOLD_MS) {
      panelIndex = std::clamp(panelIndex + (down ? PANEL_HOLD_STEP : -PANEL_HOLD_STEP), 0, count - 1);
      panelHoldJumped = true;
      panelCursorShown = true;
      paintOverlayNow();
      return;
    }
    const bool releasedUp = mappedInput.wasReleased(MappedInputManager::Button::Up) ||
                            mappedInput.wasReleased(MappedInputManager::Button::Left);
    const bool releasedDown = mappedInput.wasReleased(MappedInputManager::Button::Down) ||
                              mappedInput.wasReleased(MappedInputManager::Button::Right);
    if (releasedUp || releasedDown) {
      if (!panelHoldJumped) {
        panelIndex = releasedUp ? ButtonNavigator::previousIndex(panelIndex, count)
                                : ButtonNavigator::nextIndex(panelIndex, count);
        panelCursorShown = true;
        paintOverlayNow();
      }
      panelHoldJumped = false;
    }
  }
}
