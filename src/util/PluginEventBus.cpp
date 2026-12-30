#include "PluginEventBus.h"

#include <ArduinoJson.h>
#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <PluginEvents.h>
#include <PluginItems.h>
#include <PluginRequest.h>
#include <ProtectedPaths.h>
#include <SafeWrite.h>
#include <WiFi.h>
#include <esp_random.h>

#include <ctime>
#include <vector>

#include "InkOptimumSettings.h"
#include "WifiCredentialStore.h"
#include "util/BookCacheUtils.h"
#include "util/PluginHttp.h"
#include "util/PluginLocations.h"

namespace {

using pluginevents::Delivery;

struct Subscription {
  std::string name;
  std::string dir;
  std::string outbox;  // events.jsonl
  std::vector<pluginevents::Handler> handlers;
  plugincat::DeviceManifest manifest;
};

std::vector<Subscription> subscriptions;
uint32_t eventCounter = 0;
uint32_t bootNonce = 0;
bool draining = false;
PluginEventBus::ToastSink toastSink = nullptr;

constexpr size_t SMALL_FILE = 2048;

bool readSmall(const std::string& path, std::string& out) {
  if (path.empty() || !Storage.exists(path.c_str())) return false;
  const String s = Storage.readFile(path.c_str());
  if (s.length() > 8192) return false;
  out.assign(s.c_str(), s.length());
  return true;
}

// Does `sub` want this event? A handler with require_meta wants it only for a book whose sidecar has the key.
bool wantsEvent(const Subscription& sub, const pluginevents::Event& event) {
  for (const auto& h : sub.handlers) {
    if (h.event != event.name) continue;
    if (h.requireMeta.empty()) return true;
    std::string book;
    for (const auto& v : event.vars) {
      if (v.first == "book" || v.first == "path") book = v.second;
    }
    std::string text;
    if (book.empty() || !readSmall(book + ".meta.json", text) || text.size() > SMALL_FILE) return false;
    return pluginevents::sidecarHasKey(text, h.requireMeta);
  }
  return false;
}

plugincat::Vars secretVars(const Subscription& sub) {
  plugincat::Vars vars;
  std::string text;
  JsonDocument doc;
  if (readSmall(sub.manifest.tokenFile, text) && deserializeJson(doc, text) == DeserializationError::Ok) {
    vars.emplace_back("token", plugincat::variantToString(plugincat::resolvePath(doc.as<JsonVariantConst>(),
                                                                                   sub.manifest.tokenPath)));
  } else {
    vars.emplace_back("token", "");
  }
  JsonDocument cfg;
  if (readSmall(sub.manifest.configFile, text) && deserializeJson(cfg, text) == DeserializationError::Ok &&
      cfg.is<JsonObject>()) {
    for (JsonPairConst kv : cfg.as<JsonObjectConst>()) {
      vars.emplace_back(std::string("cfg.") + kv.key().c_str(), plugincat::variantToString(kv.value()));
    }
  }
  vars.emplace_back("firmware_family", plugincat::identity::FAMILY);
  vars.emplace_back("plugin_api", std::to_string(plugincat::identity::PLUGIN_API));
  return vars;
}

// {meta.KEY}: the sidecar of the event's book, flat values only.
void addMeta(const pluginevents::Event& event, plugincat::Vars& item) {
  std::string book;
  for (const auto& v : event.vars) {
    if (v.first == "book" || v.first == "path") book = v.second;
  }
  std::string text;
  if (book.empty() || !readSmall(book + ".meta.json", text) || text.size() > SMALL_FILE) return;
  JsonDocument doc;
  if (deserializeJson(doc, text) != DeserializationError::Ok || !doc.is<JsonObject>()) return;
  for (JsonPairConst kv : doc.as<JsonObjectConst>()) {
    if (kv.value().isNull() || kv.value().is<JsonObjectConst>() || kv.value().is<JsonArrayConst>()) continue;
    item.emplace_back(std::string("meta.") + kv.key().c_str(), plugincat::variantToString(kv.value()));
  }
}

Delivery deliverOne(PluginHttp& http, const Subscription& sub, const pluginevents::Handler& handler,
                    const pluginevents::Event& event, const PluginHttp::Cancel& expired) {
  if (expired && expired()) return Delivery::Failed;  // stays queued
  const plugincat::Vars raw = secretVars(sub);
  plugincat::Vars item = pluginevents::eventVars(event, {});
  addMeta(event, item);
  const plugincat::Request req = plugincat::substituteRequest(handler.request, raw, item);

  if (!handler.isDownload) {
    std::string ignored;
    const auto r = http.fetchString(req, ignored, pluginevents::MAX_ACK_BODY, expired);
    // Any 2xx is an acknowledgement; a body past the cap is discarded, not an error.
    if (r.status < 200 || r.status >= 300) return Delivery::Failed;
    if (!handler.toast.empty() && toastSink) {
      // The toast may use the same variables as the request; it is shown only after the request succeeded.
      plugincat::Vars all = raw;
      all.insert(all.end(), item.begin(), item.end());
      const std::string text = plugincat::substitute(handler.toast, all);
      if (!text.empty()) toastSink(text.substr(0, 120).c_str());
    }
    return Delivery::Delivered;
  }

  plugincat::Vars all = raw;
  all.insert(all.end(), item.begin(), item.end());
  const std::string dest = plugincat::substitute(handler.dest, all);
  if (!protectedpaths::isPluginPath(dest) || dest.back() == '/') return Delivery::Delivered;  // unusable: drop
  const std::string part = dest + ".part";
  for (size_t i = 1; i < dest.size(); i++) {
    if (dest[i] == '/') Storage.mkdir(dest.substr(0, i).c_str(), true);
  }
  const auto r = http.fetchToFile(req, part, expired, nullptr, pluginevents::MAX_DOWNLOAD);
  if (!r.ok()) return Delivery::Failed;
  Storage.remove(dest.c_str());
  if (!Storage.rename(part.c_str(), dest.c_str())) {
    Storage.remove(part.c_str());
    return Delivery::Failed;
  }
  clearBookCache(dest);
  return Delivery::Delivered;
}

}  // namespace

namespace PluginEventBus {

void init() {
  subscriptions.clear();
  bootNonce = esp_random();
  if (!SETTINGS.pluginsEnabled) return;
  for (const auto& entry : PluginLocations::scanPlugins()) {
    if (!entry.hasDevice) continue;
    if (entry.name.size() > pluginevents::MAX_PLUGIN_NAME || entry.dir.size() > pluginevents::MAX_PLUGIN_PATH) {
      LOG_INF("PEV", "Plugin %s not subscribed: name or path too long", entry.name.c_str());
      continue;
    }
    if (static_cast<int>(subscriptions.size()) >= pluginevents::MAX_SUBSCRIBED) break;
    std::string json;
    if (!readSmall(entry.dir + "/device.json", json)) continue;
    Subscription sub;
    sub.name = entry.name;
    sub.dir = entry.dir;
    sub.outbox = entry.dir + "/events.jsonl";
    sub.handlers = pluginevents::parseHandlers(json);
    if (sub.handlers.empty() || !plugincat::parseDeviceManifest(json, entry.dir, sub.manifest)) continue;
    subscriptions.push_back(std::move(sub));
  }
  LOG_INF("PEV", "%u plugin(s) subscribed to events", static_cast<unsigned>(subscriptions.size()));
}

namespace {
// False when the queue exists but could not be read (card error): it must then be left alone, because
// anything written back would replace the events that are still waiting. A file longer than a queue can
// ever be is damaged and reads as empty, so that the next write replaces it.
bool readOutbox(const std::string& path, std::string& box) {
  box.clear();
  safewrite::recover(Storage, path);
  if (!Storage.exists(path.c_str())) return true;
  HalFile file;
  if (!Storage.openFileForRead("PEV", path, file)) return false;
  const uint64_t size = file.fileSize64();
  if (size == 0 || size > pluginevents::MAX_OUTBOX) return true;
  box.resize(static_cast<size_t>(size));
  if (file.read(&box[0], box.size()) != static_cast<int>(box.size())) {
    box.clear();
    return false;
  }
  return true;
}

// Writes the bytes as they are (no String copy that could come out empty) and keeps the old queue on failure.
bool writeOutbox(const std::string& path, const std::string& box) {
  return safewrite::write<HalFile>(Storage, "PEV", path, reinterpret_cast<const uint8_t*>(box.data()), box.size());
}
}  // namespace

void emit(const char* name, const plugincat::Vars& vars) {
  if (subscriptions.empty() || !SETTINGS.pluginsEnabled || !pluginevents::isKnownEvent(name)) return;
  pluginevents::Event event;
  char id[24];
  snprintf(id, sizeof(id), "%08lx-%lu", static_cast<unsigned long>(bootNonce), static_cast<unsigned long>(++eventCounter));
  event.id = id;
  event.name = name;
  const time_t now = time(nullptr);
  event.ts = now > 1600000000 ? static_cast<long>(now) : 0;
  event.vars = vars;
  const std::string line = pluginevents::encodeLine(event);
  if (line.empty()) return;

  for (const auto& sub : subscriptions) {
    if (!wantsEvent(sub, event)) continue;
    std::string box;
    if (!readOutbox(sub.outbox, box)) {
      LOG_ERR("PEV", "queue of %s unreadable, event dropped", sub.name.c_str());
      continue;
    }
    pluginevents::appendToOutbox(box, line);
    if (!writeOutbox(sub.outbox, box)) LOG_ERR("PEV", "queue of %s not saved", sub.name.c_str());
  }
}

void setToastSink(ToastSink sink) { toastSink = sink; }


namespace {
// Sleep entry may not be held up by a long queue: all plugins together get this many requests and this long.
constexpr int SLEEP_MAX_REQUESTS = 4;
constexpr uint32_t SLEEP_MAX_MS = 15000;

void drainQueues(int attempts, const PluginHttp::Cancel& expired) {
  if (subscriptions.empty() || draining || !SETTINGS.pluginsEnabled) return;
  if (WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) return;
  draining = true;
  std::unique_ptr<PluginHttp> http;
  for (auto& sub : subscriptions) {
    std::string box;
    if (!readOutbox(sub.outbox, box) || box.empty()) continue;
    if (!http) http = std::make_unique<PluginHttp>();
    const std::string before = box;
    pluginevents::drain(box, sub.handlers, [&](const pluginevents::Handler& h, const pluginevents::Event& e) {
      if (attempts == 0) return Delivery::Failed;
      if (attempts > 0) attempts--;
      return deliverOne(*http, sub, h, e, expired);
    });
    if (box == before) continue;
    if (box.empty()) {
      Storage.remove(sub.outbox.c_str());
    } else {
      writeOutbox(sub.outbox, box);
    }
  }
  draining = false;
}

void drainAtSleepBounded() {
  const uint32_t started = millis();
  drainQueues(SLEEP_MAX_REQUESTS, [started] { return millis() - started >= SLEEP_MAX_MS; });
}

// True when some outbox holds an event whose handler asked for `connect`.
bool connectWanted() {
  for (const auto& sub : subscriptions) {
    std::string box;
    if (!readOutbox(sub.outbox, box)) continue;
    size_t pos = 0;
    while (pos < box.size()) {
      size_t nl = box.find('\n', pos);
      if (nl == std::string::npos) nl = box.size();
      pluginevents::Event event;
      if (pluginevents::decodeLine(box.substr(pos, nl - pos), event)) {
        for (const auto& h : sub.handlers) {
          if (h.connect && h.event == event.name) return true;
        }
      }
      pos = nl + 1;
    }
  }
  return false;
}
}  // namespace

void drainIfOnline() { drainQueues(-1, nullptr); }

namespace {
// The saved network to send events on, or nullptr.
const WifiCredential* sleepNetwork() {
  WIFI_STORE.loadFromFile();
  const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
  return lastSsid.empty() ? nullptr : WIFI_STORE.findCredential(lastSsid);
}
}  // namespace

bool wantsCleanBootSend(const uint16_t batteryPercent) {
  if (subscriptions.empty() || draining || !SETTINGS.pluginsEnabled) return false;
  if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) return false;  // drained in place
  if (batteryPercent < 20 || !connectWanted()) return false;
  return sleepNetwork() != nullptr;
}

void sendFromCleanBoot() {
  if (subscriptions.empty() || draining || !SETTINGS.pluginsEnabled) return;
  const WifiCredential* cred = sleepNetwork();
  if (!cred) return;
  const std::string ssid = cred->ssid;
  const std::string password = cred->password;
  LOG_INF("PEVT", "clean boot: joining %s (heap %u, largest %u)", ssid.c_str(),
          static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()));
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), password.c_str());
  const uint32_t started = millis();
  while (millis() - started < 10000) {
    if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) break;
    delay(100);
  }
  const bool online = WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0);
  if (online) {
    const ToastSink saved = toastSink;
    toastSink = nullptr;  // no screen yet
    drainAtSleepBounded();
    toastSink = saved;
  } else {
    LOG_INF("PEVT", "clean boot: join timed out, the events wait for the next connection");
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

void drainAtSleep(uint16_t batteryPercent, const char* connectingText) {
  if (subscriptions.empty() || draining || !SETTINGS.pluginsEnabled) return;
  if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
    drainAtSleepBounded();
    return;
  }
  if (batteryPercent < 20 || !connectWanted()) return;

  WIFI_STORE.loadFromFile();
  const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
  const auto* cred = lastSsid.empty() ? nullptr : WIFI_STORE.findCredential(lastSsid);
  if (!cred) return;
  const std::string ssid = cred->ssid;
  const std::string password = cred->password;

  if (toastSink && connectingText) toastSink(connectingText);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), password.c_str());
  const uint32_t started = millis();
  while (millis() - started < 10000) {  // sleep must never be held up longer than this
    if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) break;
    delay(100);
  }
  const bool online = WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0);
  if (online) drainAtSleepBounded();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

}  // namespace PluginEventBus
