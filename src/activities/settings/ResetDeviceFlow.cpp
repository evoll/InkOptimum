#include "ResetDeviceFlow.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <ResetPlan.h>

#include <memory>
#include <string>
#include <vector>

#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/Activity.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/OptionSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace reset_flow {
namespace {

class CardFs final : public resetplan::Fs {
 public:
  bool exists(const char* path) override { return Storage.exists(path); }
  bool removeFile(const char* path) override { return Storage.remove(path); }
  bool removeDirRecursive(const char* path) override { return Storage.removeDir(path); }
};

// Cleans the card and restarts. Everything is in loop(): the first frame says "working", then the work runs, the
// result stays on screen for a moment and the device restarts, so no in-memory copy of a removed file is written back.
class ResetRunActivity final : public Activity {
 public:
  ResetRunActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const resetplan::Level level)
      : Activity("ResetRun", renderer, mappedInput), level_(level) {}

  void onEnter() override {
    Activity::onEnter();
    requestUpdate();
  }

  bool skipLoopDelay() override { return true; }

  void loop() override {
    if (stage_ == Stage::Start) {
      stage_ = Stage::Working;
      if (requestUpdateAndWait() != RequestUpdateResult::Rendered) {
        LOG_ERR("RESET", "Progress screen not rendered; continuing anyway");
      }
      CardFs fs;
      result_ = resetplan::execute(fs, level_);
      LOG_INF("RESET", "level=%d removed=%d failed=%d", static_cast<int>(level_), result_.removed, result_.failed);
      stage_ = Stage::Done;
      doneAt_ = millis();
      requestUpdate(true);
      return;
    }
    if (stage_ == Stage::Done && millis() - doneAt_ > 2500) {
      stage_ = Stage::Restarting;
      silentRestart();
    }
  }

  void render(RenderLock&&) override {
    const auto& metrics = UITheme::getInstance().getMetrics();
    const int w = renderer.getScreenWidth();
    const int h = renderer.getScreenHeight();
    renderer.clearScreen();
    GUI.drawHeader(renderer, Rect{0, metrics.topPadding, w, metrics.headerHeight}, tr(STR_RESET_DEVICE));
    if (stage_ == Stage::Done || stage_ == Stage::Restarting) {
      renderer.drawCenteredText(UI_10_FONT_ID, h / 2 - 20, tr(STR_RESET_DONE), true, EpdFontFamily::BOLD);
      std::string line = std::to_string(result_.removed) + " " + tr(STR_ITEMS_REMOVED);
      if (result_.failed > 0) line += ", " + std::to_string(result_.failed) + " " + tr(STR_FAILED_LOWER);
      renderer.drawCenteredText(UI_10_FONT_ID, h / 2 + 10, line.c_str());
      renderer.drawCenteredText(SMALL_FONT_ID, h / 2 + 44, tr(STR_RESET_RESTARTING));
    } else {
      renderer.drawCenteredText(UI_10_FONT_ID, h / 2, tr(STR_RESET_WORKING));
    }
    renderer.displayBuffer();
  }

 private:
  enum class Stage { Start, Working, Done, Restarting };
  resetplan::Level level_;
  Stage stage_ = Stage::Start;
  resetplan::Result result_;
  unsigned long doneAt_ = 0;
};

StrId confirmBodyFor(const resetplan::Level level) {
  switch (level) {
    case resetplan::Level::Settings:
      return StrId::STR_RESET_CONFIRM_SETTINGS;
    case resetplan::Level::Accounts:
      return StrId::STR_RESET_CONFIRM_ACCOUNTS;
    case resetplan::Level::Reading:
      return StrId::STR_RESET_CONFIRM_READING;
    case resetplan::Level::Full:
    default:
      return StrId::STR_RESET_CONFIRM_FULL;
  }
}

void run(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput, const resetplan::Level level) {
  host.startActivityForResult(std::make_unique<ResetRunActivity>(renderer, mappedInput, level),
                              [](const ActivityResult&) {});
}

}  // namespace

void open(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput) {
  std::vector<std::string> names = {tr(STR_RESET_LEVEL_SETTINGS), tr(STR_RESET_LEVEL_ACCOUNTS),
                                    tr(STR_RESET_LEVEL_READING), tr(STR_RESET_LEVEL_FULL)};
  std::vector<std::string> details = {tr(STR_RESET_DETAIL_SETTINGS), tr(STR_RESET_DETAIL_ACCOUNTS),
                                      tr(STR_RESET_DETAIL_READING), tr(STR_RESET_DETAIL_FULL)};
  host.startActivityForResult(
      std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "ResetLevelSelect", StrId::STR_RESET_DEVICE,
                                                std::move(names), 0, false, false, std::move(details)),
      [&host, &renderer, &mappedInput](const ActivityResult& result) {
        if (result.isCancelled) return;
        const auto* pick = std::get_if<OptionSelectionResult>(&result.data);
        if (pick == nullptr || pick->index < 0 || pick->index >= resetplan::kLevelCount) return;
        const auto level = static_cast<resetplan::Level>(pick->index);
        host.startActivityForResult(
            std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_RESET_DEVICE),
                                                   I18N.get(confirmBodyFor(level))),
            [&host, &renderer, &mappedInput, level](const ActivityResult& first) {
              if (first.isCancelled) return;
              if (level == resetplan::Level::Settings || level == resetplan::Level::Accounts) {
                run(host, renderer, mappedInput, level);
                return;
              }
              // Reading data and the full wipe cannot be undone: ask a second time.
              host.startActivityForResult(
                  std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_RESET_ARE_YOU_SURE),
                                                         tr(STR_RESET_CONFIRM_AGAIN)),
                  [&host, &renderer, &mappedInput, level](const ActivityResult& second) {
                    if (!second.isCancelled) run(host, renderer, mappedInput, level);
                  });
            });
      });
}

}  // namespace reset_flow
