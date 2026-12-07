#pragma once

#include <cstdint>
#include <string>

#include "activities/Activity.h"
#include "network/CompanionV1Server.h"

// Apps > Phone link: brings up Wi-Fi and the Companion API v1 server (only /api/v1/*, see docs/API_V1.md), and runs the
// pairing window on the reader: the app's name and a six-digit code are shown here; "Confirm" is only possible on the
// reader. Exclusive with file transfer: that server is a different activity and is never running at the same time.
class PhoneLinkActivity final : public Activity {
 public:
  explicit PhoneLinkActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("PhoneLink", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool skipLoopDelay() override { return server_.running(); }
  bool preventAutoSleep() override { return server_.running(); }

 private:
  enum class View : uint8_t { Connecting, Ready, Waiting, Confirm, Done, Locked };

  void startServer();
  void syncView();
  void leave();

  companionv1::Server server_;
  View view_ = View::Connecting;
  bool teardownWifi_ = false;
  std::string ip_;
  std::string sas_;       // "ddd ddd", copied here so the render task never touches the pairing state
  std::string appName_;
  size_t pairedCount_ = 0;
};
