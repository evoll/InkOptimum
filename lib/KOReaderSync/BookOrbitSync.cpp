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

namespace BookOrbitSync {
namespace {
constexpr char TAG[] = "BOSYNC";
constexpr int kMaxBatchesPerBook = 10;  // 1000 events; a longer backlog continues on the next sync
constexpr int kMaxOtherBooks = 6;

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

bool post(freeink::SecureHttpClient& http, const std::string& path, const std::string& body, int& code) {
  const std::string url = KOREADER_STORE.getBaseUrl() + path;
  if (!http.begin(url)) return false;
  http.addHeader("Accept", "application/json");
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-auth-user", KOREADER_STORE.getUsername());
  http.addHeader("x-auth-key", KOREADER_STORE.getMd5Password());
  code = http.sendRequest("POST", body);
  http.getString();  // drain the reply
  return code >= 200 && code < 300;
}

// Sends the queue of one book. Returns false on the first failed request.
bool uploadBook(freeink::SecureHttpClient& http, const std::string& hash, const std::string& model, StatsResult& r) {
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

  freeink::SecureHttpClient http;
  TlsTrust::apply(http);
  http.setReuse(true);
  http.setTimeout(12000);
  http.setUserAgent("InkOptimum-BookOrbit/1");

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
  http.end();
  LOG_INF(TAG, "stats synced: ok=%d uploaded=%u remaining=%u", r.ok ? 1 : 0, static_cast<unsigned>(r.uploaded),
          static_cast<unsigned>(r.remaining));
  return r;
}

}  // namespace BookOrbitSync
