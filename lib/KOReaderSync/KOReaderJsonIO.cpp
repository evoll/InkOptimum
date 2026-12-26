#include "KOReaderJsonIO.h"

#include <SafeWrite.h>
#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <ObfuscationUtils.h>

#include "KOReaderCredentialStore.h"

namespace KOReaderJsonIO {

bool save(const KOReaderCredentialStore& store, const char* path) {
  JsonDocument doc;
  doc["username"] = store.getUsername();
  doc["password_obf"] = obfuscation::obfuscateToBase64(store.getPassword());
  doc["serverUrl"] = store.getServerUrl();
  doc["customHeader"] = store.getCustomHeader();
  doc["matchMethod"] = static_cast<uint8_t>(store.getMatchMethod());
  doc["sendMetadata"] = store.getSendMetadata();
  doc["syncBookmarks"] = store.getSyncBookmarks();
  doc["deleteRemoteBookmarks"] = store.getDeleteRemoteBookmarks();
  doc["syncClippings"] = store.getSyncClippings();
  doc["syncStats"] = store.getSyncStats();
  doc["syncOnSleep"] = store.getSyncOnSleep();
  doc["syncBehavior"] = static_cast<uint8_t>(store.getSyncBehavior());

  // Serialize straight into the SD file instead of building a second complete
  // Arduino String first (heap on ESP32-C3), beside the old file so a power cut keeps one of them.
  const size_t expected = measureJson(doc);
  return safewrite::writeWith<FsFile>(Storage, "KRS", path,
                                      [&](FsFile& file) { return serializeJson(doc, file) == expected; });
}

bool load(KOReaderCredentialStore& store, const char* json, bool* needsResave) {
  if (needsResave) *needsResave = false;
  JsonDocument doc;
  auto error = deserializeJson(doc, json);
  if (error) {
    LOG_ERR("KRS", "JSON parse error: %s", error.c_str());
    return false;
  }

  std::string user = doc["username"] | std::string("");

  obfuscation::DecodeStatus status = obfuscation::DecodeStatus::INVALID;
  std::string pass = obfuscation::deobfuscateFromBase64(doc["password_obf"] | "", &status);
  if (status == obfuscation::DecodeStatus::LEGACY && !pass.empty() && needsResave) {
    *needsResave = true;
  }
  if (status == obfuscation::DecodeStatus::INVALID || status == obfuscation::DecodeStatus::EMPTY || pass.empty()) {
    pass = doc["password"] | std::string("");
    if (!pass.empty() && needsResave) *needsResave = true;
  }
  if (status == obfuscation::DecodeStatus::INVALID && pass.empty()) {
    LOG_ERR("KRS", "Ignoring unreadable KOReader password");
  }

  store.setCredentials(user, pass);

  // CrossPoint now uses sync.crosspointreader.com as the default server.
  // Old InkOptimum files used an empty URL to mean sync.koreader.rocks, so pin
  // those legacy files explicitly instead of silently moving an existing
  // account to another server.
  const bool hasSyncBehavior = !doc["syncBehavior"].isNull();
  const bool hasSendMetadata = !doc["sendMetadata"].isNull();
  const bool legacyInkOptimumFile = !hasSyncBehavior && !hasSendMetadata;
  std::string server = doc["serverUrl"] | std::string("");
  if (legacyInkOptimumFile && server.empty() && !user.empty()) {
    server = "https://sync.koreader.rocks";
    if (needsResave) *needsResave = true;
  }
  store.setServerUrl(server);
  store.setCustomHeader(doc["customHeader"] | std::string(""));

  uint8_t method = doc["matchMethod"] | (uint8_t)0;
  store.setMatchMethod(static_cast<DocumentMatchMethod>(method));
  store.setSendMetadata(doc["sendMetadata"] | false);
  // Extended CrossPoint sync is opt-in for migrated installations. This keeps
  // the already-stable progress sync path byte-for-byte unchanged until the
  // user explicitly enables bookmarks/clippings/stats.
  store.setSyncBookmarks(doc["syncBookmarks"] | false);
  store.setDeleteRemoteBookmarks(doc["deleteRemoteBookmarks"] | false);
  store.setSyncClippings(doc["syncClippings"] | false);
  store.setSyncStats(doc["syncStats"] | false);
  store.setSyncOnSleep(doc["syncOnSleep"] | false);

  if (hasSyncBehavior) {
    const uint8_t behavior = doc["syncBehavior"] | static_cast<uint8_t>(KOReaderSyncBehavior::SMART);
    store.setSyncBehavior(behavior == static_cast<uint8_t>(KOReaderSyncBehavior::ASK_EVERY_TIME)
                              ? KOReaderSyncBehavior::ASK_EVERY_TIME
                              : KOReaderSyncBehavior::SMART);
  } else {
    // Preserve the old interactive flow for migrated users.
    store.setSyncBehavior(KOReaderSyncBehavior::ASK_EVERY_TIME);
    if (needsResave) *needsResave = true;
  }

  return true;
}

}  // namespace KOReaderJsonIO
