#include <ArduinoJson.h>
#include "BookOrbitSync.h"

#include <HalStorage.h>
#include <Logging.h>
#include <SecureHttpClient.h>
#include <TlsTrust.h>
#include <esp_mac.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <vector>

#include <BookOrbitStats.h>
#include "../../src/InkOptimumSettings.h"
#include "../../src/util/BookOrbitStatsStore.h"
#include "KOReaderCredentialStore.h"
#include "OpdsProfile.h"

namespace BookOrbitSync {
namespace {
constexpr char TAG[] = "BOSYNC";
constexpr int kMaxBatchesPerBook = 10;  // 1000 events; a longer backlog continues on the next sync
constexpr int kMaxOtherBooks = 6;

}  // namespace

std::string deviceId() {
  uint8_t mac[6] = {};
  if (esp_efuse_mac_get_default(mac) != ESP_OK) return "inkopt-device";
  char buf[24];
  snprintf(buf, sizeof(buf), "inkopt-%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return buf;
}

int64_t trustedNow() {
  const time_t t = time(nullptr);
  return t > 1600000000 ? static_cast<int64_t>(t) : 0;
}

Session::Session() {
  TlsTrust::apply(http);
  http.setReuse(true);
  http.setTimeout(12000);
  http.setUserAgent("InkOptimum-BookOrbit/1");
}

Session::~Session() { http.end(); }

void Session::headers() {
  http.addHeader("Accept", "application/json");
  http.addHeader("x-auth-user", KOREADER_STORE.getUsername());
  http.addHeader("x-auth-key", KOREADER_STORE.getMd5Password());
  opds_profile::Header extra;
  if (opds_profile::parseHeaderLine(KOREADER_STORE.getCustomHeader(), extra) && !extra.empty()) {
    http.addHeader(extra.name, extra.value);
  }
}

bool Session::post(const std::string& path, const std::string& body, std::string& reply, int& code) {
  code = 0;
  reply.clear();
  if (!http.begin(KOREADER_STORE.getBaseUrl() + path)) return false;
  headers();
  http.addHeader("Content-Type", "application/json");
  code = http.sendRequest("POST", body);
  reply = http.getString();
  return code >= 200 && code < 300;
}

bool Session::get(const std::string& path, std::string& reply, int& code) {
  code = 0;
  reply.clear();
  if (!http.begin(KOREADER_STORE.getBaseUrl() + path)) return false;
  headers();
  code = http.GET();
  reply = http.getString();
  return code >= 200 && code < 300;
}

bool Session::postStreamed(const std::string& path, const std::string& body,
                           const std::function<void(const uint8_t*, size_t)>& onData, int& code) {
  code = 0;
  if (!http.begin(KOREADER_STORE.getBaseUrl() + path)) return false;
  headers();
  http.addHeader("Content-Type", "application/json");
  code = http.sendRequest("POST", reinterpret_cast<const uint8_t*>(body.data()), body.size(),
                          [&onData](const uint8_t* data, size_t size) {
                            onData(data, size);
                            return true;
                          });
  return code >= 200 && code < 300;
}

std::string sidecarPath(const std::string& documentHash, const char* extension) {
  return "/.inkopt/bookorbit/" + documentHash + extension;
}

bool readSidecar(const std::string& path, std::string& blob, bool& existed) {
  blob.clear();
  existed = Storage.exists(path.c_str());
  if (!existed) return true;
  HalFile f;
  if (!Storage.openFileForRead(TAG, path, f)) return false;
  const size_t size = f.size();
  if (size > 64 * 1024) {
    f.close();
    return false;
  }
  blob.resize(size);
  const int got = size ? f.read(&blob[0], size) : 0;
  f.close();
  if (got < 0 || static_cast<size_t>(got) != size) {
    blob.clear();
    return false;
  }
  return true;
}

bool writeSidecar(const std::string& path, const std::string& blob) {
  if (!Storage.ensureDirectoryExists("/.inkopt") || !Storage.ensureDirectoryExists("/.inkopt/bookorbit")) return false;
  const std::string tmp = path + ".tmp";
  HalFile f;
  if (!Storage.openFileForWrite(TAG, tmp, f)) return false;
  const size_t wrote = f.write(blob.data(), blob.size());
  f.close();
  if (wrote != blob.size()) {
    Storage.remove(tmp.c_str());
    return false;
  }
  if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
  return Storage.rename(tmp.c_str(), path.c_str());
}

bool supportsSidecarState(Session& session) {
  static int known = 0;  // 0 = not asked yet, 1 = listed, 2 = not listed
  if (known != 0) return known == 1;
  std::string reply;
  int code = 0;
  if (!session.get("/plugin/version", reply, code)) {
    if (code == 404) known = 2;  // answered: no capabilities listed
    return false;                // a transport error is not an answer; ask again next time
  }
  JsonDocument filter;
  filter["capabilities"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, reply, DeserializationOption::Filter(filter)) != DeserializationError::Ok) return false;
  bool yes = false;
  for (JsonVariantConst name : doc["capabilities"].as<JsonArrayConst>()) {
    if (std::string(name | "") == "sidecarState") yes = true;
  }
  known = yes ? 1 : 2;
  return yes;
}

namespace {
bool post(Session& session, const std::string& path, const std::string& body, int& code) {
  std::string reply;
  return session.post(path, body, reply, code);
}

// Sends the queue of one book. Returns false on the first failed request.
bool uploadBook(Session& http, const std::string& hash, const std::string& model, StatsResult& r) {
  for (int batch = 0; batch < kMaxBatchesPerBook; ++batch) {
    const auto events = BookOrbitStatsStore::readFront(hash, bookorbitstats::kBatch);
    if (events.empty()) return true;
    const std::string body = bookorbitstats::buildPageStatsBody(deviceId(), model, trustedNow(), hash, events);
    if (body.empty()) {
      // Cannot happen for a queue this firmware wrote; drop it rather than retry forever.
      BookOrbitStatsStore::dropFront(hash, events.size());
      continue;
    }
    int code = 0;
    if (!post(http, "/plugin/page-stats", body, code)) {
      LOG_ERR(TAG, "page-stats failed: HTTP %d", code);
      // A rejected batch (4xx other than auth/rate limits) would block the queue for ever; discard it.
      if (code == 400 || code == 413 || code == 422) BookOrbitStatsStore::dropFront(hash, events.size());
      return false;
    }
    BookOrbitStatsStore::dropFront(hash, events.size());
    r.uploaded += static_cast<uint32_t>(events.size());
  }
  return true;
}
}  // namespace

bool statsEnabled() { return KOREADER_STORE.usesBookOrbitServer() && KOREADER_STORE.getSyncStats(); }

StatsResult syncStats(const std::string& documentHash, bool others) {
  if (!statsEnabled() || !KOREADER_STORE.hasCredentials()) return StatsResult{};
  Session session;
  return syncStats(session, documentHash, others);
}

StatsResult syncStats(Session& http, const std::string& documentHash, bool others) {
  StatsResult r;
  if (!statsEnabled() || !KOREADER_STORE.hasCredentials()) return r;

  std::vector<std::string> hashes;
  if (bookorbitstats::isDocumentHash(documentHash)) hashes.push_back(documentHash);
  if (others) {
    int added = 0;
    for (const auto& name : Storage.listFiles("/.inkopt/bookorbit", 64)) {
      const std::string n = name.c_str();
      if (n.size() != 36 || n.compare(32, 4, ".bos") != 0) continue;
      const std::string h = n.substr(0, 32);
      if (!bookorbitstats::isDocumentHash(h) || std::find(hashes.begin(), hashes.end(), h) != hashes.end()) continue;
      if (added++ >= kMaxOtherBooks) break;
      hashes.push_back(h);
    }
  }
  bool anyQueued = false;
  for (const auto& h : hashes) {
    if (BookOrbitStatsStore::queued(h) > 0) anyQueued = true;
  }
  r.attempted = true;

  const std::string model = SETTINGS.getEffectiveDeviceName();
  if (anyQueued) {
    for (const auto& h : hashes) {
      if (!uploadBook(http, h, model, r)) {
        r.ok = false;
        break;
      }
    }
  }
  if (bookorbitstats::isDocumentHash(documentHash)) r.remaining = static_cast<uint32_t>(BookOrbitStatsStore::queued(documentHash));

  // The sweep tells the server that this device reports measured page timings. Sent once per sync, also when there was
  // nothing to upload, so that the server does not estimate sessions from the progress pushes.
  if (r.ok) {
    const std::string body = bookorbitstats::buildSweepBody(deviceId(), model, trustedNow(),
                                                            bookorbitstats::isDocumentHash(documentHash) ? 1u : 0u,
                                                            r.uploaded, 0);
    int code = 0;
    if (!body.empty() && !post(http, "/plugin/sweeps", body, code)) {
      LOG_ERR(TAG, "sweeps failed: HTTP %d", code);
      r.ok = false;
    }
  }
  LOG_INF(TAG, "stats synced: ok=%d uploaded=%u remaining=%u", r.ok ? 1 : 0, static_cast<unsigned>(r.uploaded),
          static_cast<unsigned>(r.remaining));
  return r;
}

}  // namespace BookOrbitSync
