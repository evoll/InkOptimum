#include "SdFormatActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <cstdio>
#include <memory>

#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
// Same threshold as SdFat's formatter: up to 32 GB (67,108,864 sectors of 512 bytes) FAT32, above that exFAT.
constexpr uint64_t kFat32MaxBytes = 67108864ull * 512ull;
}  // namespace

void SdFormatActivity::onEnter() {
  Activity::onEnter();
  stage_ = Stage::Warning;
  startFormat_ = false;
  mounted_ = Storage.ready();
  cardBytes_ = static_cast<unsigned long>(Storage.rawCardBytes() / (1024ull * 1024ull));
  requestUpdate();
}

void SdFormatActivity::leave() {
  // The card changed under every cache the firmware holds, so start clean. In boot mode nothing was loaded yet.
  silentRestart();
}

void SdFormatActivity::askConfirmation() {
  startActivityForResult(
      std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_SD_FORMAT), tr(STR_SD_FORMAT_CONFIRM)),
      [this](const ActivityResult& result) {
        if (result.isCancelled) {
          requestUpdate();
          return;
        }
        startFormat_ = true;  // run from loop(): this handler may run inside the activity manager
      });
}

void SdFormatActivity::runFormat() {
  {
    RenderLock lock(*this);
    stage_ = Stage::Formatting;
  }
  if (requestUpdateAndWait() != RequestUpdateResult::Rendered) {
    LOG_ERR("SDFMT", "Progress screen not rendered; formatting anyway");
  }
  const bool ok = Storage.formatCard(nullptr);
  LOG_INF("SDFMT", "format %s", ok ? "ok" : "FAILED");
  {
    RenderLock lock(*this);
    stage_ = ok ? Stage::Done : Stage::Failed;
  }
  requestUpdate(true);
}

void SdFormatActivity::loop() {
  if (startFormat_) {
    startFormat_ = false;
    runFormat();
    return;
  }
  switch (stage_) {
    case Stage::Warning:
      if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) && cardBytes_ > 0) {
        askConfirmation();
      } else if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
        if (bootMode_) {
          leave();
        } else {
          finish();
        }
      }
      break;
    case Stage::Done:
      if (mappedInput.wasPressed(MappedInputManager::Button::Confirm) ||
          mappedInput.wasPressed(MappedInputManager::Button::Back)) {
        leave();
      }
      break;
    case Stage::Failed:
      if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
        if (bootMode_) {
          leave();
        } else {
          finish();
        }
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        askConfirmation();  // try again
      }
      break;
    case Stage::Formatting:
      break;
  }
}

void SdFormatActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, w, metrics.headerHeight}, tr(STR_SD_FORMAT));

  const int lineH = renderer.getLineHeight(UI_10_FONT_ID) + 6;
  int y = metrics.topPadding + metrics.headerHeight + 24;
  auto line = [&](const char* text, const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, text, true, style);
    y += lineH;
  };

  switch (stage_) {
    case Stage::Warning: {
      if (cardBytes_ == 0) {
        line(tr(STR_SD_NO_CARD), EpdFontFamily::BOLD);
        line(tr(STR_SD_INSERT_CARD));
      } else {
        if (!mounted_) {
          line(tr(STR_SD_NO_FS), EpdFontFamily::BOLD);
          y += 8;
        }
        char buf[96];
        const uint64_t bytes = static_cast<uint64_t>(cardBytes_) * 1024ull * 1024ull;
        snprintf(buf, sizeof(buf), "%s: %.1f %s", tr(STR_SD_CARD_SIZE), static_cast<double>(bytes) / 1073741824.0,
                 tr(STR_UNIT_GB_SHORT));
        line(buf);
        snprintf(buf, sizeof(buf), "%s: %s", tr(STR_SD_NEW_FS), bytes <= kFat32MaxBytes ? "FAT32" : "exFAT");
        line(buf);
        y += 12;
        line(tr(STR_SD_FORMAT_WARNING), EpdFontFamily::BOLD);
        line(tr(STR_SD_FORMAT_WARNING_2));
      }
      const auto labels = mappedInput.mapLabels(tr(STR_BACK), cardBytes_ > 0 ? tr(STR_SD_FORMAT_BUTTON) : "", "", "");
      GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
      break;
    }
    case Stage::Formatting:
      renderer.drawCenteredText(UI_10_FONT_ID, h / 2 - 10, tr(STR_SD_FORMATTING), true, EpdFontFamily::BOLD);
      renderer.drawCenteredText(SMALL_FONT_ID, h / 2 + 20, tr(STR_SD_DO_NOT_REMOVE));
      break;
    case Stage::Done: {
      line(tr(STR_SD_FORMAT_OK), EpdFontFamily::BOLD);
      line(tr(STR_RESET_RESTARTING));
      const auto labels = mappedInput.mapLabels("", tr(STR_OK_BUTTON), "", "");
      GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
      break;
    }
    case Stage::Failed: {
      line(tr(STR_SD_FORMAT_FAILED), EpdFontFamily::BOLD);
      line(tr(STR_SD_FORMAT_FAILED_HINT));
      const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_RETRY), "", "");
      GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
      break;
    }
  }
  renderer.displayBuffer();
}
