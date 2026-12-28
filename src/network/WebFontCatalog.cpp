// Catalogue fonts fetched by the reader itself for the web page. A browser cannot read GitHub release assets
// (no CORS header), so when the reader has internet (joined a network, not its own hotspot) the page asks it
// to download. The browser never supplies a URL: only the two built-in sources and the base URL of the
// manifest the reader fetched are used.
#include <FileReplace.h>
#include <ArduinoJson.h>
#include <FontManifest.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>

#include <string>

#include "FontInstaller.h"
#include "HttpDownloader.h"
#include "InkOptimumWebServer.h"
#include "SdCardFontSystem.h"
#include "activities/settings/FontDownloadActivity.h"
#include "util/TaskWatchdog.h"

namespace {

constexpr const char* MANIFEST_PATH = "/fonts_manifest_web.tmp";
constexpr uint32_t MIN_HEAP_FOR_FONT_TLS = 45 * 1024;

struct ManifestSource {
  FsFile& file;
  int read() { return file.read(); }
  bool seek(const size_t pos) { return file.seekSet(pos); }
  size_t position() { return file.position(); }
};

bool canDownload(WebServer& server) {
  if ((WiFi.getMode() & WIFI_MODE_STA) == 0 || WiFi.status() != WL_CONNECTED) {
    server.send(503, "text/plain", "The reader has no internet connection");
    return false;
  }
  if (ESP.getMaxAllocHeap() < MIN_HEAP_FOR_FONT_TLS) {
    server.send(503, "text/plain", "Low memory");
    return false;
  }
  return true;
}

}  // namespace

void InkOptimumWebServer::handleFontManifest() {
  if (!canDownload(*server)) return;
  fontCatalogBaseUrl.clear();
  for (const char* url : {FONT_MANIFEST_URL, FONT_MANIFEST_URL_FALLBACK}) {
    Storage.remove(MANIFEST_PATH);
    if (HttpDownloader::downloadToFile(url, MANIFEST_PATH) != HttpDownloader::OK) continue;

    FsFile file;
    if (!Storage.openFileForRead("WEB", MANIFEST_PATH, file)) continue;
    ManifestSource source{file};
    fontmanifest::Reader<ManifestSource> reader(source);
    JsonDocument header;
    if (reader.readHeader(header) || (header["version"] | 0) != FONTS_MANIFEST_VERSION) continue;
    fontCatalogBaseUrl = header["baseUrl"] | "";
    if (fontCatalogBaseUrl.empty() || !file.seekSet(0)) continue;

    server->setContentLength(file.fileSize());
    server->send(200, "application/json", "");
    uint8_t buffer[512];
    for (int n = file.read(buffer, sizeof(buffer)); n > 0; n = file.read(buffer, sizeof(buffer))) {
      server->sendContent(reinterpret_cast<const char*>(buffer), n);
      resetTaskWatchdogIfSubscribed();
    }
    file.close();
    Storage.remove(MANIFEST_PATH);
    return;
  }
  Storage.remove(MANIFEST_PATH);
  server->send(502, "text/plain", "Font catalogue is unreachable");
}

void InkOptimumWebServer::handleFontFetch() {
  JsonDocument in;
  if (deserializeJson(in, server->arg("plain")) != DeserializationError::Ok) {
    server->send(400, "text/plain", "Bad request");
    return;
  }
  const std::string family = in["family"] | "";
  const std::string name = in["file"] | "";
  const size_t size = in["size"] | 0u;
  std::string checkedName = name;
  for (char& c : checkedName) {
    if (c == ' ') c = '_';
  }
  if (!FontInstaller::isValidFamilyName(family.c_str()) ||
      !FontInstaller::isValidCpfontFilename(checkedName.c_str()) || size == 0 || !in["crc32"].is<uint32_t>()) {
    server->send(400, "text/plain", "Bad font entry");
    return;
  }
  if (fontCatalogBaseUrl.empty()) {
    server->send(409, "text/plain", "Load the catalogue first");
    return;
  }
  if (!canDownload(*server)) return;

  FontInstaller installer(sdFontSystem.registry());
  if (!installer.ensureFamilyDir(family.c_str())) {
    server->send(500, "text/plain", "Cannot create the font folder");
    return;
  }
  char path[192];
  FontInstaller::buildFontPath(family.c_str(), name.c_str(), path, sizeof(path));
  const std::string part = std::string(path) + ".part";

  Storage.remove(part.c_str());
  const auto result =
      HttpDownloader::downloadToFile(fontmanifest::assetUrl(fontCatalogBaseUrl, name).c_str(), part.c_str());
  uint32_t crc = 0;
  size_t written = 0;
  if (result == HttpDownloader::OK) {
    FsFile f;
    if (Storage.openFileForRead("WEB", part.c_str(), f)) written = f.fileSize();
  }
  if (written != size || !FontInstaller::computeFileCrc32(part.c_str(), crc) || crc != in["crc32"].as<uint32_t>() ||
      !installer.validateCpfontFile(part.c_str())) {
    LOG_ERR("WEB", "Font fetch failed: %s (error=%d, %zu of %zu bytes)", name.c_str(), static_cast<int>(result),
            written, size);
    Storage.remove(part.c_str());
    server->send(502, "text/plain", "Download failed or file is damaged");
    return;
  }
  // The old font stays until the new one has its name.
  if (!FileReplace::replace(Storage, part.c_str(), path)) {
    Storage.remove(part.c_str());
    server->send(500, "text/plain", "Cannot save the file");
    return;
  }
  sdFontSystem.markRegistryDirty();
  server->send(200, "text/plain", "OK");
}
