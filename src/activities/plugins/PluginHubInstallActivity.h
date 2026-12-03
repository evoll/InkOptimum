#pragma once

#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/PluginHttp.h"

// Installs the "Plugin Hub" plugin (the on-device plugin catalog) into /.inkopt/plugins/pluginhub, the way CrossPoint
// offers it on first use of Plugins. Sources are tried in order: the address in /.inkopt/pluginhub.url (one line,
// e.g. your own server from tools/plugin-hub) and then CrossPoint's public hub, whose files InkOptimum reads as they
// are (same plugin format). Files: manifest.json and device.json are required, plugin.js and README.md optional.
class PluginHubInstallActivity final : public Activity {
 public:
  PluginHubInstallActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("PluginHubInstall", renderer, mappedInput) {}

  // A usable Plugin Hub folder (device.json present, not half-installed) exists on the card.
  static bool isInstalled();
  // Base URLs in the order they are tried (each ends with '/').
  static std::vector<std::string> sources();

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state_ == State::WORKING; }

 private:
  enum class State { WIFI, WORKING, DONE, ERROR };

  void onWifiResult(bool connected);
  void install();
  bool installFrom(const std::string& baseUrl, int& httpStatus, bool& cancelled);
  bool pollCancel();
  void finishWith(State state, const std::string& message);

  State state_ = State::WIFI;
  std::string message_;
  std::unique_ptr<PluginHttp> http_;
  bool cancelled_ = false;
};
