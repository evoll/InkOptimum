#include "PluginHubInstallActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>

#include <algorithm>

#include "MappedInputManager.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/PluginLocations.h"

namespace {
constexpr char DEFAULT_HUB_URL[] = "https://pluginhub.crosspointreader.com/";
constexpr char CUSTOM_HUB_FILE[] = "/.inkopt/pluginhub.url";
constexpr char HUB_NAME[] = "pluginhub";
constexpr size_t MAX_HUB_FILE_BYTES = 512 * 1024;
struct HubFile {
  const char* name;
  bool required;
};
constexpr HubFile HUB_FILES[] = {{"manifest.json", true}, {"device.json", true}, {"plugin.js", false},
                                 {"README.md", false}};

bool wifiReady() { return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0); }

std::string hubDir() { return std::string(PluginLocations::ROOTS[0]) + "/" + HUB_NAME; }
std::string hubPath(const char* file, const char* suffix = "") { return hubDir() + "/" + file + suffix; }

void removeStaged() {
  for (const auto& f : HUB_FILES) Storage.remove(hubPath(f.name, ".new").c_str());
}

std::string trim(std::string s) {
  const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
  s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
  return s;
}
}  // namespace

bool PluginHubInstallActivity::isInstalled() {
  const std::string dir = PluginLocations::findPluginDirOnDisk(HUB_NAME);
  return !dir.empty() && !PluginLocations::isPluginQuarantined(dir) && Storage.exists((dir + "/device.json").c_str());
}

std::vector<std::string> PluginHubInstallActivity::sources() {
  std::vector<std::string> out;
  if (Storage.exists(CUSTOM_HUB_FILE)) {
    char buf[200] = {0};
    const size_t n = Storage.readFileToBuffer(CUSTOM_HUB_FILE, buf, sizeof(buf), sizeof(buf) - 1);
    if (n > 0) {
      std::string url = trim(std::string(buf, n));
      const size_t eol = url.find_first_of("\r\n");
      if (eol != std::string::npos) url.resize(eol);
      if (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0) {
        if (url.back() != '/') url += '/';
        out.push_back(url);
      }
    }
  }
  if (std::find(out.begin(), out.end(), DEFAULT_HUB_URL) == out.end()) out.emplace_back(DEFAULT_HUB_URL);
  return out;
}

void PluginHubInstallActivity::onEnter() {
  Activity::onEnter();
  state_ = State::WIFI;
  if (wifiReady()) {
    onWifiResult(true);
    return;
  }
  requestUpdate();
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& r) { onWifiResult(!r.isCancelled); });
}

void PluginHubInstallActivity::onExit() {
  Activity::onExit();
  http_.reset();
}

void PluginHubInstallActivity::finishWith(State state, const std::string& message) {
  state_ = state;
  message_ = message;
  requestUpdate();
}

void PluginHubInstallActivity::onWifiResult(bool connected) {
  if (!connected) {
    finishWith(State::ERROR, tr(STR_WIFI_CONN_FAILED));
    return;
  }
  state_ = State::WORKING;
  message_ = tr(STR_PLUGIN_HUB_INSTALLING);
  requestUpdateAndWait();  // paint the notice before the blocking download
  install();
}

bool PluginHubInstallActivity::pollCancel() {
  if (cancelled_) return true;
  mappedInput.update();
  if (mappedInput.isPressed(MappedInputManager::Button::Back) ||
      mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    cancelled_ = true;
  }
  return cancelled_;
}

void PluginHubInstallActivity::install() {
  http_ = std::make_unique<PluginHttp>();
  http_->setFollowRedirects(3);
  int lastStatus = -1;
  for (const auto& base : sources()) {
    int status = -1;
    bool cancelled = false;
    if (installFrom(base, status, cancelled)) {
      finishWith(State::DONE, tr(STR_PLUGIN_HUB_INSTALLED));
      return;
    }
    if (cancelled) {
      finishWith(State::ERROR, tr(STR_PLUGIN_CANCELLED));
      return;
    }
    lastStatus = status;
    LOG_ERR("PHUB", "Source failed (%d): %s", status, base.c_str());
  }
  const std::string rejected = PluginHttp::takeRejectedHost();
  std::string text = tr(STR_PLUGIN_HUB_FAILED);
  if (!rejected.empty()) {
    text += std::string(". ") + tr(STR_TLS_CHANGED) + ": " + rejected;
  } else if (lastStatus > 0) {
    text += ". HTTP " + std::to_string(lastStatus);
  } else {
    text += std::string(". ") + tr(STR_PLUGIN_NO_CONNECTION);
  }
  finishWith(State::ERROR, text);
}

// Downloads every file next to its final name as ".new", then swaps them in under the ".installing" marker, so a
// card pulled out half way leaves a folder that the plugin scanner ignores instead of a broken hub.
bool PluginHubInstallActivity::installFrom(const std::string& baseUrl, int& httpStatus, bool& cancelled) {
  const std::string dir = hubDir();
  if (!Storage.mkdir(PluginLocations::ROOTS[0]) && !Storage.exists(PluginLocations::ROOTS[0])) return false;
  const bool dirExisted = Storage.exists(dir.c_str());
  if (!dirExisted && !Storage.mkdir(dir.c_str())) return false;
  removeStaged();

  bool have[sizeof(HUB_FILES) / sizeof(HUB_FILES[0])] = {};
  for (size_t i = 0; i < sizeof(HUB_FILES) / sizeof(HUB_FILES[0]); ++i) {
    plugincat::Request req;
    req.method = "GET";
    req.url = baseUrl + HUB_FILES[i].name;
    const auto r = http_->fetchToFile(req, hubPath(HUB_FILES[i].name, ".new"), [this] { return pollCancel(); }, nullptr,
                                      MAX_HUB_FILE_BYTES);
    httpStatus = r.status;
    if (r.cancelled) {
      cancelled = true;
    }
    if (r.ok()) {
      have[i] = true;
      continue;
    }
    if (!cancelled && !HUB_FILES[i].required && r.status == 404) continue;  // optional file the server does not have
    removeStaged();
    if (!dirExisted) Storage.rmdir(dir.c_str());
    return false;
  }

  const std::string marker = dir + "/" + PluginLocations::INSTALL_MARKER;
  if (!Storage.writeFile(marker.c_str(), String("installing"))) {
    removeStaged();
    return false;
  }
  for (size_t i = 0; i < sizeof(HUB_FILES) / sizeof(HUB_FILES[0]); ++i) {
    if (!have[i]) continue;
    const std::string dest = hubPath(HUB_FILES[i].name);
    Storage.remove(dest.c_str());
    if (!Storage.rename(hubPath(HUB_FILES[i].name, ".new").c_str(), dest.c_str())) {
      LOG_ERR("PHUB", "Swap failed: %s", dest.c_str());
      removeStaged();
      return false;  // marker stays: the folder is ignored until a retry completes
    }
  }
  Storage.remove(marker.c_str());
  return true;
}

void PluginHubInstallActivity::loop() {
  if (state_ == State::WORKING || state_ == State::WIFI) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    finish();
  }
}

void PluginHubInstallActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, tr(STR_PLUGIN_HUB));
  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing + 20;
  const auto lines = renderer.wrappedText(UI_10_FONT_ID, message_.c_str(), width - 2 * metrics.contentSidePadding, 6);
  int y = top;
  for (const auto& line : lines) {
    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, y, line.c_str());
    y += renderer.getLineHeight(UI_10_FONT_ID) + 4;
  }
  const auto labels = mappedInput.mapLabels(state_ == State::WORKING ? tr(STR_CANCEL) : tr(STR_BACK),
                                            state_ == State::WORKING ? "" : tr(STR_DONE), "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
