#include "PhoneLinkActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>

#include <memory>

#include "MappedInputManager.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

void PhoneLinkActivity::onEnter() {
  Activity::onEnter();
  if (WiFi.status() == WL_CONNECTED) {
    startServer();
    return;
  }
  teardownWifi_ = true;
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           if (!result.isCancelled && WiFi.status() == WL_CONNECTED) {
                             startServer();
                           } else {
                             leave();
                           }
                         });
}

void PhoneLinkActivity::startServer() {
  if (!server_.begin()) {
    LOG_ERR("PHL", "server did not start");
    leave();
    return;
  }
  {
    RenderLock lock(*this);
    ip_ = WiFi.localIP().toString().c_str();
    pairedCount_ = companionv1::pairs().all().size();
    view_ = View::Ready;
  }
  requestUpdate();
}

void PhoneLinkActivity::onExit() {
  Activity::onExit();
  server_.stop();  // closes the pairing window and every session
  if (teardownWifi_ && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    WiFi.mode(WIFI_OFF);
  }
}

void PhoneLinkActivity::leave() {
  ActivityResult cancelled;
  cancelled.isCancelled = true;
  setResult(std::move(cancelled));
  finish();
}

// Derives what to show from the pairing state; copies the strings under the render lock.
void PhoneLinkActivity::syncView() {
  auto& w = server_.window();
  const uint32_t now = millis();
  View next = view_;
  if (w.locked(now)) {
    next = View::Locked;
  } else if (w.state() == inkv1::PairWindow::State::AwaitingConfirm) {
    next = View::Confirm;
  } else if (w.state() == inkv1::PairWindow::State::Confirmed && view_ == View::Confirm) {
    next = View::Done;
  } else if (view_ == View::Done) {
    next = View::Done;  // stays until a key press
  } else {
    next = w.isOpen(now) ? View::Waiting : View::Ready;
  }
  if (next == view_) return;
  {
    RenderLock lock(*this);
    if (next == View::Confirm) {
      sas_ = w.sas();
      appName_ = w.appName();
    }
    if (next == View::Done || next == View::Ready) pairedCount_ = companionv1::pairs().all().size();
    view_ = next;
  }
  requestUpdate();
}

void PhoneLinkActivity::loop() {
  if (view_ == View::Connecting) return;  // the Wi-Fi screen is on top

  server_.loop();
  syncView();

  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    switch (view_) {
      case View::Confirm: server_.rejectPairing(); break;
      case View::Waiting: server_.closePairing(); break;
      case View::Done: {
        RenderLock lock(*this);
        view_ = View::Ready;
        requestUpdate();
        break;
      }
      default: leave(); return;
    }
    syncView();
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    switch (view_) {
      case View::Ready:
      case View::Locked:
        if (server_.openPairing()) syncView();
        break;
      case View::Confirm: server_.confirmPairing(); break;
      case View::Done: {
        RenderLock lock(*this);
        view_ = View::Ready;
        requestUpdate();
        break;
      }
      default: break;
    }
    syncView();
  }
}

void PhoneLinkActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  GUI.drawHeader(renderer, Rect{safeArea.x, metrics.topPadding, safeArea.width, metrics.headerHeight},
                 tr(STR_PHONE_LINK));
  const int left = metrics.contentSidePadding;
  const int width = renderer.getScreenWidth() - 2 * left;
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
  const int line10 = renderer.getLineHeight(UI_10_FONT_ID);

  auto paragraph = [&](const char* text) {
    for (const auto& l : renderer.wrappedText(UI_10_FONT_ID, text, width, 6)) {
      renderer.drawText(UI_10_FONT_ID, left, y, l.c_str());
      y += line10 + 2;
    }
  };

  const char* btnConfirm = "";
  const char* btnBack = tr(STR_EXIT);
  switch (view_) {
    case View::Ready: {
      paragraph(tr(STR_PHONE_LINK_HINT));
      y += line10;
      const std::string ip = std::string(tr(STR_IP_ADDRESS_PREFIX)) + ip_;
      renderer.drawText(UI_10_FONT_ID, left, y, ip.c_str());
      y += line10 + 4;
      const std::string paired = std::string(tr(STR_PHONE_LINK_PAIRED_COUNT)) + std::to_string(pairedCount_);
      renderer.drawText(SMALL_FONT_ID, left, y, paired.c_str());
      btnConfirm = tr(STR_PHONE_LINK_PAIR_NEW);
      break;
    }
    case View::Waiting:
      paragraph(tr(STR_PHONE_LINK_WAITING));
      btnBack = tr(STR_CANCEL);
      break;
    case View::Confirm: {
      const std::string name = renderer.truncatedText(UI_12_FONT_ID, appName_.c_str(), width, EpdFontFamily::BOLD);
      renderer.drawCenteredText(UI_12_FONT_ID, y, name.c_str(), true, EpdFontFamily::BOLD);
      y += renderer.getLineHeight(UI_12_FONT_ID) + line10;
      paragraph(tr(STR_PHONE_LINK_COMPARE));
      y += line10;
      renderer.drawCenteredText(UI_12_FONT_ID, y, sas_.c_str(), true, EpdFontFamily::BOLD);
      btnBack = tr(STR_CANCEL);
      btnConfirm = tr(STR_CONFIRM);
      break;
    }
    case View::Done:
      paragraph(tr(STR_PHONE_LINK_DONE));
      y += line10;
      renderer.drawText(UI_10_FONT_ID, left, y, appName_.c_str());
      btnBack = tr(STR_BACK);
      btnConfirm = tr(STR_OK_BUTTON);
      break;
    case View::Locked:
      paragraph(tr(STR_PHONE_LINK_LOCKED));
      break;
    default: break;
  }
  const auto labels = mappedInput.mapLabels(btnBack, btnConfirm, "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
