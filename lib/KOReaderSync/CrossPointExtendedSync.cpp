#include "CrossPointExtendedSync.h"

#include <BookOrbitBookmarks.h>

#include <cstdlib>

#include "BookmarkPlaces.h"

#include <ArduinoJson.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <SecureHttpClient.h>
#include <TlsTrust.h>
#include <base64.h>
#include <esp_mac.h>
#include <mbedtls/sha256.h>
#include <mbedtls/base64.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/BookmarkStore.h"
#include "../../src/ClippingStore.h"
#include "../../src/util/ReadingSessionLog.h"
#include "Fb2.h"
#include "../../src/InkOptimumSettings.h"
#include "KOReaderCredentialStore.h"
#include "ProgressMapper.h"
#include "../../src/activities/reader/GlobalReadingStats.h"

namespace {
constexpr char TAG[] = "KOSX";
constexpr char STATE_DIR[] = "/.inkopt/kosync_ext";
constexpr char SYNCED_STATS_DIR[] = "/.inkopt/synced_stats";
constexpr char SERVER_SUMMARY_FILE[] = "server_summary.bin";
constexpr int MAX_DELTA_PAGES = 40;  // hard stop: far beyond normal device use (legacy 100/page, delta 10/page)
constexpr size_t DELTA_PAGE_ITEMS = 10;  // crosspoint #4531: ten of the largest items fit its buffers

struct BookmarkWire {
  std::string id;
  std::string xpath;
  float percentage = 0.0f;
  std::string summary;
  int si = -1;
  int pc = -1;
  int pp = -1;
  std::string name;      // user label ("favourite page"); sent with the delta protocol only
  bool hasName = false;  // a fetched item carried a name
  bool deleted = false;
};

struct ClippingWire {
  std::string id;
  uint16_t spine = 0;
  uint16_t startPage = 0;
  uint16_t endPage = 0;
  uint16_t pages = 1;
  uint16_t startWord = 0;
  uint16_t endWord = 0;
  std::string chapter;
  std::string text;
  uint32_t createdAt = 0;
  bool deleted = false;
};

std::string sha256Id16(const std::string& value) {
  uint8_t digest[32] = {};
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts(&ctx, 0);
  mbedtls_sha256_update(&ctx, reinterpret_cast<const unsigned char*>(value.data()), value.size());
  mbedtls_sha256_finish(&ctx, digest);
  mbedtls_sha256_free(&ctx);

  static constexpr char hex[] = "0123456789abcdef";
  std::string out;
  out.resize(16);
  for (size_t i = 0; i < 8; ++i) {
    out[i * 2] = hex[digest[i] >> 4];
    out[i * 2 + 1] = hex[digest[i] & 0x0f];
  }
  return out;
}

std::string deviceId() {
  uint8_t mac[6] = {};
  if (esp_efuse_mac_get_default(mac) != ESP_OK) return "inkopt-device";
  char buf[20];
  snprintf(buf, sizeof(buf), "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return std::string(buf);
}

std::string safeDeviceFileToken(const std::string& id) {
  std::string out;
  out.reserve(id.size());
  for (char c : id) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    out.push_back(ok ? c : '_');
  }
  if (out.empty()) out = "remote";
  if (out.size() > 48) out.resize(48);
  return out;
}

void addAuthHeaders(freeink::SecureHttpClient& http) {
  http.addHeader("Accept", "application/json");
  http.addHeader("x-auth-user", KOREADER_STORE.getUsername());
  http.addHeader("x-auth-key", KOREADER_STORE.getMd5Password());
}

bool httpGet(freeink::SecureHttpClient& http, const std::string& url, std::string& body, int& code) {
  if (!http.begin(url)) return false;
  addAuthHeaders(http);
  code = http.GET();
  body = http.getString();
  return code >= 200 && code < 300;
}

bool httpPut(freeink::SecureHttpClient& http, const std::string& url, const std::string& payload,
             std::string& body, int& code) {
  if (!http.begin(url)) return false;
  addAuthHeaders(http);
  http.addHeader("Content-Type", "application/json");
  code = http.sendRequest("PUT", payload);
  body = http.getString();
  return code >= 200 && code < 300;
}

std::string statePath(const std::string& documentHash) {
  return std::string(STATE_DIR) + "/" + documentHash + ".json";
}

bool containsId(const std::vector<std::string>& ids, const std::string& id) {
  return std::find(ids.begin(), ids.end(), id) != ids.end();
}

using bookmarkplaces::Place;

void loadKnownIds(const std::string& documentHash, std::vector<std::string>& bookmarks,
                  std::vector<std::string>& clippings, std::vector<Place>& places) {
  bookmarks.clear();
  clippings.clear();
  places.clear();
  const String json = Storage.readFile(statePath(documentHash).c_str());
  if (json.isEmpty()) return;
  JsonDocument doc;
  if (deserializeJson(doc, json)) return;
  for (JsonVariantConst v : doc["bookmark_ids"].as<JsonArrayConst>()) {
    const char* s = v.as<const char*>();
    if (s && *s) bookmarks.emplace_back(s);
  }
  for (JsonVariantConst v : doc["clipping_ids"].as<JsonArrayConst>()) {
    const char* s = v.as<const char*>();
    if (s && *s) clippings.emplace_back(s);
  }
  for (JsonObjectConst v : doc["bookmark_places"].as<JsonArrayConst>()) {
    const char* id = v["id"] | "";
    const char* x = v["x"] | "";
    if (*id && *x) bookmarkplaces::put(places, {v["s"] | 0, v["q"] | 0, id, x});
  }
}

bool saveKnownIds(const std::string& documentHash, const std::vector<std::string>& bookmarks,
                  const std::vector<std::string>& clippings, const std::vector<Place>& places) {
  if (!Storage.ensureDirectoryExists("/.inkopt") || !Storage.ensureDirectoryExists(STATE_DIR)) return false;
  JsonDocument doc;
  JsonArray b = doc["bookmark_ids"].to<JsonArray>();
  for (const auto& id : bookmarks) b.add(id);
  JsonArray c = doc["clipping_ids"].to<JsonArray>();
  for (const auto& id : clippings) c.add(id);
  JsonArray p = doc["bookmark_places"].to<JsonArray>();
  for (const Place& place : places) {
    JsonObject o = p.add<JsonObject>();
    o["s"] = place.spine;
    o["q"] = place.q;
    o["id"] = place.id;
    o["x"] = place.xpath;
  }

  const std::string path = statePath(documentHash);
  const std::string tmp = path + ".tmp";
  if (Storage.exists(tmp.c_str())) Storage.remove(tmp.c_str());
  FsFile f;
  if (!Storage.openFileForWrite(TAG, tmp, f)) return false;
  const size_t expected = measureJson(doc);
  const size_t written = serializeJson(doc, f);
  const bool closed = f.close();
  if (written != expected || !closed) {
    Storage.remove(tmp.c_str());
    return false;
  }
  if (Storage.exists(path.c_str()) && !Storage.remove(path.c_str())) {
    Storage.remove(tmp.c_str());
    return false;
  }
  if (!Storage.rename(tmp.c_str(), path.c_str())) {
    Storage.remove(tmp.c_str());
    return false;
  }
  return true;
}

std::string chapterTitleForSpine(const std::shared_ptr<Epub>& epub, int spine) {
  const int toc = epub->getTocIndexForSpineIndex(spine);
  return toc >= 0 ? epub->getTocItem(toc).title : std::string();
}

bool isFb2Backed(const std::string& epubPath) { return Fb2::resolveOriginalPath(epubPath) != epubPath; }

// Positions are mapped as a fraction of the chapter, not as a page: outside the reader no section is laid out, so there
// is no page count to use (an unloaded Section reports 0 pages, which put every bookmark at the chapter start).
BookmarkWire encodeBookmark(const Bookmark& bm, const std::shared_ptr<Epub>& epub, const std::string& epubPath,
                            std::vector<Place>& places) {
  BookmarkWire out;
  if (!epub || bm.spineIndex >= epub->getSpineItemsCount()) return out;
  const uint16_t q = bookorbitbookmarks::quantize(bm.progress);

  int at = bookmarkplaces::find(places, bm.spineIndex, q);
  Place place;
  if (at >= 0) {
    place = places[static_cast<size_t>(at)];
  } else {
    InkOptimumPosition pos{};
    pos.spineIndex = bm.spineIndex;
    pos.pageNumber = q;
    pos.totalPages = bookmarkplaces::kScale + 1;  // the mapper reads pageNumber / (totalPages - 1)
    if (bm.paragraphIndex != UINT16_MAX && bm.paragraphIndex > 0) {
      pos.paragraphIndex = bm.paragraphIndex;
      pos.hasParagraphIndex = true;
    }
    if (isFb2Backed(epubPath)) {
      int sourceOrdinal = bm.spineIndex + 1;
      Fb2::getOriginalSectionOrdinal(epub->getCachePath(), bm.spineIndex, sourceOrdinal);
      place.xpath = ProgressMapper::generateFb2SourceXPath(epub, epub->getCachePath(), pos, sourceOrdinal);
    } else {
      place.xpath = ProgressMapper::toKOReader(epub, pos).xpath;
    }
    if (place.xpath.empty()) return out;
    place.spine = bm.spineIndex;
    place.q = q;
    place.id = sha256Id16(place.xpath);
    bookmarkplaces::put(places, place);
  }

  out.id = place.id;
  out.xpath = place.xpath;
  out.percentage = epub->calculateProgress(bm.spineIndex, static_cast<float>(q) / bookmarkplaces::kScale);
  out.summary = bm.snippet;
  out.name = bm.name;
  out.si = bm.spineIndex;
  out.pc = bookmarkplaces::kScale + 1;
  out.pp = q;
  return out;
}

bool removeBookmarkById(BookmarkStore& store, const std::string& targetId, const std::shared_ptr<Epub>& epub,
                        const std::string& epubPath, std::vector<Place>& places) {
  const auto& items = store.getBookmarks();
  for (size_t i = 0; i < items.size(); ++i) {
    const BookmarkWire wire = encodeBookmark(items[i], epub, epubPath, places);
    if (!wire.id.empty() && wire.id == targetId) return store.removeBookmarkAt(i, false);
  }
  return true;
}

// Adds a server bookmark, or joins its identity to the local one at the same place. True when a bookmark was added.
bool upsertRemoteBookmark(BookmarkStore& store, const BookmarkWire& remote, const std::shared_ptr<Epub>& epub,
                          const std::string& epubPath, std::vector<Place>& places,
                          const std::vector<std::string>& serverIds) {
  if (remote.xpath.empty()) return false;
  const KOReaderPosition ko{remote.xpath, remote.percentage};
  int hintSpine = 0;
  const size_t frag = remote.xpath.find("/body/DocFragment[");
  if (frag != std::string::npos) hintSpine = std::max(0, atoi(remote.xpath.c_str() + frag + 18) - 1);
  // The mapper needs a page count to place a position inside its chapter; give it the fraction scale.
  const InkOptimumPosition pos =
      isFb2Backed(epubPath)
          ? ProgressMapper::toInkOptimumFb2(epub, ko, epub->getCachePath(), 0, bookmarkplaces::kScale)
          : ProgressMapper::toInkOptimum(epub, ko, hintSpine, bookmarkplaces::kScale);
  if (pos.spineIndex < 0 || pos.spineIndex >= epub->getSpineItemsCount() || pos.totalPages <= 0) return false;
  const float progress =
      std::clamp(static_cast<float>(pos.pageNumber) / static_cast<float>(pos.totalPages), 0.0f, 0.9999f);
  const uint16_t spine = static_cast<uint16_t>(pos.spineIndex);
  const uint16_t q = bookorbitbookmarks::quantize(progress);

  for (const Bookmark& bm : store.getBookmarks()) {
    const uint16_t localQ = bookorbitbookmarks::quantize(bm.progress);
    if (bm.spineIndex != spine || !bookmarkplaces::isNear(localQ, q)) continue;
    // Already bookmarked here. Take the server's identity unless the server also knows the local one.
    const BookmarkWire mine = encodeBookmark(bm, epub, epubPath, places);
    if (std::find(serverIds.begin(), serverIds.end(), mine.id) == serverIds.end()) {
      bookmarkplaces::put(places, {spine, localQ, remote.id, remote.xpath});
    }
    return false;
  }

  const std::string chapter = chapterTitleForSpine(epub, pos.spineIndex);
  const uint16_t para = pos.hasParagraphIndex ? pos.paragraphIndex : UINT16_MAX;
  const auto result = store.addBookmark(spine, progress, bookmarkplaces::kScale, chapter.c_str(), para,
                                        remote.summary.c_str());
  if (result != BookmarkStore::AddResult::Added) return false;
  bookmarkplaces::put(places, {spine, q, remote.id, remote.xpath});
  // The new bookmark is the last one. A server label fills an empty name only; a local name is never overwritten.
  if (remote.hasName && !remote.name.empty() && store.getBookmarks().back().name[0] == '\0') {
    store.renameBookmarkAt(store.getBookmarks().size() - 1, remote.name);
  }
  return true;
}

std::string clippingId(const Clipping& clip) {
  return sha256Id16(std::to_string(clip.timestamp) + std::string(clip.text));
}

// crosspoint #4531: a server that offers the extensions answers the bookmark list with sync_version 2. Reading
// sessions and the cursor/acknowledgement protocol are only used then; an older server keeps the legacy
// since/until exchange for bookmarks and never receives sessions.
bool probeDeltaSync(freeink::SecureHttpClient& http, const std::string& documentHash) {
  if (documentHash.empty()) return false;
  std::string body;
  int code = 0;
  if (!httpGet(http, KOREADER_STORE.getBaseUrl() + "/api/v1/bookmarks/" + documentHash + "?cursor=0&limit=1", body,
               code)) {
    LOG_INF(TAG, "Delta probe: HTTP %d, legacy protocol", code);
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  const bool v2 = (doc["sync_version"] | 0) == 2;
  LOG_INF(TAG, "Delta probe: sync_version=%d", doc["sync_version"] | 0);
  return v2;
}

bool fetchBookmarks(freeink::SecureHttpClient& http, const std::string& documentHash,
                    std::vector<BookmarkWire>& out, const bool delta) {
  out.clear();
  uint64_t since = 0;
  for (int page = 0; page < MAX_DELTA_PAGES; ++page) {
    // Both cursors are sent: a delta server reads `cursor`, a legacy one `since`.
    const std::string url = KOREADER_STORE.getBaseUrl() + "/api/v1/bookmarks/" + documentHash +
                            "?since=" + std::to_string(since) + "&cursor=" + std::to_string(since) +
                            "&limit=" + std::to_string(delta ? DELTA_PAGE_ITEMS : 100);
    std::string body;
    int code = 0;
    if (!httpGet(http, url, body, code)) {
      LOG_ERR(TAG, "Bookmark GET failed: HTTP %d", code);
      return false;
    }
    JsonDocument doc;
    if (deserializeJson(doc, body)) return false;
    for (JsonObjectConst item : doc["items"].as<JsonArrayConst>()) {
      BookmarkWire b;
      b.id = item["id"].as<const char*>() ? item["id"].as<const char*>() : "";
      b.xpath = item["xpath"].as<const char*>() ? item["xpath"].as<const char*>() : "";
      b.percentage = item["percentage"] | 0.0f;
      b.summary = item["summary"].as<const char*>() ? item["summary"].as<const char*>() : "";
      b.si = item["si"].isNull() ? -1 : item["si"].as<int>();
      b.pc = item["pc"].isNull() ? -1 : item["pc"].as<int>();
      b.pp = item["pp"].isNull() ? -1 : item["pp"].as<int>();
      b.deleted = (item["deleted"] | 0) != 0;
      if (item["name"].is<const char*>()) {
        b.name = item["name"].as<const char*>();
        b.hasName = b.name.size() < BOOKMARK_NAME_MAX;  // longer than we can store: ignore
      }
      if (!b.id.empty()) out.push_back(std::move(b));
    }
    const bool more = doc["more"] | false;
    const uint64_t until = doc["cursor"].is<uint64_t>() ? doc["cursor"].as<uint64_t>() : (doc["until"] | since);
    if (!more || until <= since) break;
    since = until;
  }
  return true;
}

bool putBookmarks(freeink::SecureHttpClient& http, const std::string& documentHash,
                  const std::vector<BookmarkWire>& items, const bool delta) {
  const std::string url = KOREADER_STORE.getBaseUrl() + "/api/v1/bookmarks/" + documentHash;
  const size_t batch = delta ? DELTA_PAGE_ITEMS : 50;
  for (size_t offset = 0; offset < items.size(); offset += batch) {
    JsonDocument doc;
    JsonArray arr = doc["items"].to<JsonArray>();
    const size_t end = std::min(items.size(), offset + batch);
    for (size_t i = offset; i < end; ++i) {
      const auto& b = items[i];
      JsonObject o = arr.add<JsonObject>();
      o["id"] = b.id;
      if (b.deleted) {
        o["deleted"] = 1;
        continue;
      }
      o["xpath"] = b.xpath;
      o["percentage"] = b.percentage;
      if (!b.summary.empty()) o["summary"] = b.summary;
      if (b.si >= 0) o["si"] = b.si;
      if (b.pc >= 0) o["pc"] = b.pc;
      if (b.pp >= 0) o["pp"] = b.pp;
      if (delta) o["name"] = b.name;  // an empty name clears the server's label
    }
    std::string payload;
    serializeJson(doc, payload);
    std::string body;
    int code = 0;
    if (!httpPut(http, url, payload, body, code)) {
      LOG_ERR(TAG, "Bookmark PUT failed: HTTP %d", code);
      return false;
    }
    if (delta) {
      // A delta server states how many items it stored; anything else means they were not (all) accepted.
      JsonDocument reply;
      if (deserializeJson(reply, body) || (reply["accepted"] | static_cast<size_t>(0)) != end - offset) {
        LOG_ERR(TAG, "Server did not acknowledge the bookmarks");
        return false;
      }
    }
  }
  return true;
}

bool fetchClippings(freeink::SecureHttpClient& http, const std::string& documentHash,
                    std::vector<ClippingWire>& out) {
  out.clear();
  uint64_t since = 0;
  for (int page = 0; page < MAX_DELTA_PAGES; ++page) {
    const std::string url = KOREADER_STORE.getBaseUrl() + "/api/v1/clippings/" + documentHash +
                            "?since=" + std::to_string(since) + "&limit=100";
    std::string body;
    int code = 0;
    if (!httpGet(http, url, body, code)) {
      LOG_ERR(TAG, "Clipping GET failed: HTTP %d", code);
      return false;
    }
    JsonDocument doc;
    if (deserializeJson(doc, body)) return false;
    for (JsonObjectConst item : doc["items"].as<JsonArrayConst>()) {
      ClippingWire c;
      c.id = item["id"].as<const char*>() ? item["id"].as<const char*>() : "";
      c.spine = item["spine"] | 0;
      c.startPage = item["start_page"] | 0;
      c.endPage = item["end_page"] | c.startPage;
      c.pages = item["pages"] | 1;
      c.startWord = item["start_word"] | 0;
      c.endWord = item["end_word"] | 0;
      c.chapter = item["chapter"].as<const char*>() ? item["chapter"].as<const char*>() : "";
      c.text = item["text"].as<const char*>() ? item["text"].as<const char*>() : "";
      c.createdAt = item["created_at"] | 0;
      c.deleted = (item["deleted"] | 0) != 0;
      if (!c.id.empty()) out.push_back(std::move(c));
    }
    const bool more = doc["more"] | false;
    const uint64_t until = doc["until"] | since;
    if (!more || until <= since) break;
    since = until;
  }
  return true;
}

bool putClippings(freeink::SecureHttpClient& http, const std::string& documentHash,
                  const std::vector<ClippingWire>& items) {
  const std::string url = KOREADER_STORE.getBaseUrl() + "/api/v1/clippings/" + documentHash;
  for (size_t offset = 0; offset < items.size(); offset += 50) {
    JsonDocument doc;
    JsonArray arr = doc["items"].to<JsonArray>();
    const size_t end = std::min(items.size(), offset + 50);
    for (size_t i = offset; i < end; ++i) {
      const auto& c = items[i];
      JsonObject o = arr.add<JsonObject>();
      o["id"] = c.id;
      if (c.deleted) {
        o["deleted"] = 1;
        continue;
      }
      o["spine"] = c.spine;
      o["start_page"] = c.startPage;
      o["end_page"] = c.endPage;
      o["pages"] = c.pages;
      o["start_word"] = c.startWord;
      o["end_word"] = c.endWord;
      if (!c.chapter.empty()) o["chapter"] = c.chapter;
      o["text"] = c.text;
      o["created_at"] = c.createdAt;
    }
    std::string payload;
    serializeJson(doc, payload);
    std::string body;
    int code = 0;
    if (!httpPut(http, url, payload, body, code)) {
      LOG_ERR(TAG, "Clipping PUT failed: HTTP %d", code);
      return false;
    }
  }
  return true;
}

void writeLe16(uint8_t* p, uint16_t v) { p[0] = v & 0xff; p[1] = (v >> 8) & 0xff; }
void writeLe32(uint8_t* p, uint32_t v) {
  p[0] = v & 0xff; p[1] = (v >> 8) & 0xff; p[2] = (v >> 16) & 0xff; p[3] = (v >> 24) & 0xff;
}

bool decodeHistory(const char* encoded, GlobalReadingStats& stats);

bool saveStatsSnapshotFile(const std::string& fileName, const GlobalReadingStats& s) {
  if (!Storage.ensureDirectoryExists("/.inkopt") || !Storage.ensureDirectoryExists(SYNCED_STATS_DIR)) return false;
  std::array<uint8_t, GlobalReadingStats::CURRENT_FILE_SIZE> data{};
  data[0] = GlobalReadingStats::CURRENT_FILE_VERSION;
  writeLe32(data.data() + 1, s.totalSessions);
  writeLe32(data.data() + 5, s.totalReadingSeconds);
  writeLe32(data.data() + 9, s.totalPagesTurned);
  writeLe32(data.data() + 13, s.completedBooks);
  for (size_t i = 0; i < s.timeOfDaySeconds.size(); ++i) writeLe32(data.data() + 17 + i * 4, s.timeOfDaySeconds[i]);
  for (size_t i = 0; i < s.dayOfWeekSeconds.size(); ++i) writeLe32(data.data() + 33 + i * 4, s.dayOfWeekSeconds[i]);
  writeLe32(data.data() + 61, s.readingHistoryAnchorDay);
  memcpy(data.data() + 65, s.readingHistoryBits.data(), s.readingHistoryBits.size());
  writeLe16(data.data() + 157, s.longestReadingStreak);

  const std::string path = std::string(SYNCED_STATS_DIR) + "/" + fileName;
  const std::string tmp = path + ".tmp";
  if (Storage.exists(tmp.c_str())) Storage.remove(tmp.c_str());
  FsFile f;
  if (!Storage.openFileForWrite(TAG, tmp, f)) return false;
  const size_t n = f.write(data.data(), data.size());
  f.flush();
  const bool closed = f.close();
  if (n != data.size() || !closed) {
    Storage.remove(tmp.c_str());
    return false;
  }
  if (Storage.exists(path.c_str()) && !Storage.remove(path.c_str())) {
    Storage.remove(tmp.c_str());
    return false;
  }
  if (!Storage.rename(tmp.c_str(), path.c_str())) {
    Storage.remove(tmp.c_str());
    return false;
  }
  return true;
}

bool saveRemoteStatsSnapshot(const std::string& remoteDeviceId, const GlobalReadingStats& s) {
  return saveStatsSnapshotFile("server_" + safeDeviceFileToken(remoteDeviceId) + ".bin", s);
}

bool parseStatsObject(JsonObjectConst s, GlobalReadingStats& out) {
  if (s.isNull()) return false;
  out = GlobalReadingStats{};
  out.totalSessions = s["sessions"] | 0u;
  out.totalReadingSeconds = s["seconds"] | 0u;
  out.totalPagesTurned = s["pages"] | 0u;
  out.completedBooks = s["completed"] | 0u;
  size_t i = 0;
  for (JsonVariantConst v : s["tod"].as<JsonArrayConst>()) {
    if (i >= out.timeOfDaySeconds.size()) break;
    out.timeOfDaySeconds[i++] = v.as<uint32_t>();
  }
  i = 0;
  for (JsonVariantConst v : s["dow"].as<JsonArrayConst>()) {
    if (i >= out.dayOfWeekSeconds.size()) break;
    out.dayOfWeekSeconds[i++] = v.as<uint32_t>();
  }
  out.readingHistoryAnchorDay = s["anchor_day"] | 0u;
  decodeHistory(s["history_b64"] | "", out);
  out.longestReadingStreak = s["streak"] | 0u;
  return true;
}

bool decodeHistory(const char* encoded, GlobalReadingStats& stats) {
  if (!encoded || !*encoded) return true;
  size_t outLen = 0;
  const int rc = mbedtls_base64_decode(stats.readingHistoryBits.data(), stats.readingHistoryBits.size(), &outLen,
                                       reinterpret_cast<const unsigned char*>(encoded), strlen(encoded));
  return rc == 0 && outLen == stats.readingHistoryBits.size();
}

// Uploads the reading-session log (crosspoint #4531): batches of 20, the offset advances only over batches the server
// acknowledged by id. A server without the endpoint (404/405) or one that answers without accepted ids is treated as
// "not supported" and costs nothing but one request.
bool syncReadingSessions(freeink::SecureHttpClient& http) {
  uint8_t mac[6] = {};
  if (esp_efuse_mac_get_default(mac) != ESP_OK) return true;
  const std::string base = KOREADER_STORE.getBaseUrl();
  const int64_t now = static_cast<int64_t>(time(nullptr));
  for (int batch = 0; batch < 10; ++batch) {
    const auto pending = ReadingSessionLog::readPending(now > 1600000000 ? now : 0);
    std::vector<std::string> ids;
    if (pending.sessions.empty()) {
      // Only unsendable lines were skipped: still move past them.
      if (pending.endOffset > 0) ReadingSessionLog::markUploaded(pending.endOffset);
      return true;
    }
    const std::string payload =
        readingsessions::buildBatch(deviceId(), pending.sessions, mac, now > 1600000000 ? now : 0, ids);
    if (ids.empty()) {
      ReadingSessionLog::markUploaded(pending.endOffset);
      return true;
    }
    std::string body;
    int code = 0;
    if (!http.begin(base + "/api/v1/stats/sessions")) return false;
    addAuthHeaders(http);
    http.addHeader("Content-Type", "application/json");
    code = http.sendRequest("POST", payload);
    body = http.getString();
    if (code < 200 || code >= 300) {
      LOG_ERR(TAG, "Sessions POST failed: HTTP %d", code);
      return false;
    }
    if (!readingsessions::allAccepted(body, ids)) {
      LOG_ERR(TAG, "Sessions POST not acknowledged (old server?)");
      return false;
    }
    ReadingSessionLog::markUploaded(pending.endOffset);
    LOG_INF(TAG, "Uploaded %u reading sessions", static_cast<unsigned>(ids.size()));
    if (!pending.more) return true;
  }
  return true;
}

bool syncStats(freeink::SecureHttpClient& http) {
  const GlobalReadingStats local = GlobalReadingStats::load();
  JsonDocument up;
  up["device_id"] = deviceId();
  up["device"] = SETTINGS.getEffectiveDeviceName();
  up["v"] = GlobalReadingStats::CURRENT_FILE_VERSION;
  up["sessions"] = local.totalSessions;
  up["seconds"] = local.totalReadingSeconds;
  up["pages"] = local.totalPagesTurned;
  up["completed"] = local.completedBooks;
  JsonArray tod = up["tod"].to<JsonArray>();
  for (uint32_t v : local.timeOfDaySeconds) tod.add(v);
  JsonArray dow = up["dow"].to<JsonArray>();
  for (uint32_t v : local.dayOfWeekSeconds) dow.add(v);
  up["anchor_day"] = local.readingHistoryAnchorDay;
  const String history = base64::encode(local.readingHistoryBits.data(), local.readingHistoryBits.size());
  up["history_b64"] = history.c_str();
  up["streak"] = local.longestReadingStreak;
  std::string payload;
  serializeJson(up, payload);
  std::string body;
  int code = 0;
  const std::string base = KOREADER_STORE.getBaseUrl();
  if (!httpPut(http, base + "/api/v1/stats/global", payload, body, code)) {
    LOG_ERR(TAG, "Stats PUT failed: HTTP %d", code);
    return false;
  }

  // Fetch the server-side combined snapshot for authoritative additive totals.
  // InkOptimum still keeps the raw peer snapshots below because its richer
  // time-of-day/day-of-week/history fields are not guaranteed to be present in
  // every CrossPoint summary response.
  std::string summaryBody;
  int summaryCode = 0;
  if (httpGet(http, base + "/api/v1/stats/summary", summaryBody, summaryCode)) {
    JsonDocument summaryDoc;
    if (!deserializeJson(summaryDoc, summaryBody)) {
      GlobalReadingStats summary;
      if (parseStatsObject(summaryDoc.as<JsonObjectConst>(), summary) &&
          saveStatsSnapshotFile(SERVER_SUMMARY_FILE, summary)) {
        LOG_INF(TAG, "Stats summary saved: sessions=%u seconds=%u pages=%u completed=%u",
                static_cast<unsigned>(summary.totalSessions),
                static_cast<unsigned>(summary.totalReadingSeconds),
                static_cast<unsigned>(summary.totalPagesTurned),
                static_cast<unsigned>(summary.completedBooks));
      }
    }
  } else {
    LOG_ERR(TAG, "Stats summary GET failed: HTTP %d; falling back to per-device snapshots", summaryCode);
  }

  // Keep raw peer snapshots as a compatibility fallback and for older servers.
  if (!httpGet(http, base + "/api/v1/stats/global", body, code)) {
    LOG_ERR(TAG, "Stats GET failed: HTTP %d", code);
    return Storage.exists((std::string(SYNCED_STATS_DIR) + "/" + SERVER_SUMMARY_FILE).c_str());
  }
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  const std::string localId = deviceId();
  unsigned peers = 0;
  for (JsonObjectConst row : doc["devices"].as<JsonArrayConst>()) {
    const char* rid = row["device_id"] | "";
    if (!rid || !*rid || localId == rid) continue;
    GlobalReadingStats remote;
    if (!parseStatsObject(row["stats"].as<JsonObjectConst>(), remote)) continue;
    if (saveRemoteStatsSnapshot(rid, remote)) {
      ++peers;
      LOG_INF(TAG, "Peer stats saved: device=%s sessions=%u seconds=%u pages=%u", rid,
              static_cast<unsigned>(remote.totalSessions),
              static_cast<unsigned>(remote.totalReadingSeconds),
              static_cast<unsigned>(remote.totalPagesTurned));
    }
  }
  LOG_INF(TAG, "Reading stats synced: peers=%u", peers);
  return true;
}

}  // namespace

bool CrossPointExtendedSync::syncWithoutBook(const std::string& documentHash) {
  if (!KOREADER_STORE.usesCrossPointSyncServer() || !KOREADER_STORE.getSyncStats()) return true;
  freeink::SecureHttpClient http;
  TlsTrust::apply(http);
  http.setReuse(true);
  http.setTimeout(12000);
  http.setUserAgent("InkOptimum-KOSync/1.1-ext");
  bool ok = syncStats(http);
  if (probeDeltaSync(http, documentHash) && !syncReadingSessions(http)) ok = false;
  http.end();
  return ok;
}

CrossPointExtendedSync::Result CrossPointExtendedSync::sync(const std::string& documentHash,
                                                             const std::shared_ptr<Epub>& epub,
                                                             const std::string& epubPath,
                                                             GfxRenderer& renderer) {
  Result result;
  (void)renderer;  // bookmarks are mapped without a page layout
  if (!KOREADER_STORE.usesCrossPointSyncServer() || documentHash.empty() || !epub) return result;

  freeink::SecureHttpClient http;
  TlsTrust::apply(http);
  http.setReuse(true);
  http.setTimeout(12000);
  http.setUserAgent("InkOptimum-KOSync/1.1-ext");

  // Probe once: only a server that offers the extensions gets the cursor protocol and the session log.
  const bool delta = (KOREADER_STORE.getSyncBookmarks() || KOREADER_STORE.getSyncStats()) &&
                     probeDeltaSync(http, documentHash);

  std::vector<std::string> knownBookmarks;
  std::vector<std::string> knownClippings;
  std::vector<Place> places;
  loadKnownIds(documentHash, knownBookmarks, knownClippings, places);

  std::vector<std::string> finalBookmarkIds;
  std::vector<std::string> finalClippingIds;

  if (KOREADER_STORE.getSyncBookmarks()) {
    BookmarkStore localStore;
    if (!localStore.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), "epub")) {
      result.bookmarksOk = false;
    } else {
      std::vector<BookmarkWire> local;
      for (const auto& bm : localStore.getBookmarks()) {
        BookmarkWire w = encodeBookmark(bm, epub, epubPath, places);
        if (!w.id.empty()) local.push_back(std::move(w));
      }
      std::vector<std::string> currentIds;
      for (const auto& b : local) currentIds.push_back(b.id);
      std::vector<std::string> locallyDeleted;
      for (const auto& id : knownBookmarks) if (!containsId(currentIds, id)) locallyDeleted.push_back(id);

      std::vector<BookmarkWire> remote;
      if (!fetchBookmarks(http, documentHash, remote, delta)) {
        result.bookmarksOk = false;
      } else {
        std::vector<std::string> serverIds;
        for (const auto& r : remote) {
          if (!r.deleted) serverIds.push_back(r.id);
        }
        for (const auto& r : remote) {
          if (containsId(locallyDeleted, r.id)) continue;  // local delete wins this round
          if (r.deleted) {
            removeBookmarkById(localStore, r.id, epub, epubPath, places);
          } else if (!containsId(currentIds, r.id)) {
            if (upsertRemoteBookmark(localStore, r, epub, epubPath, places, serverIds)) currentIds.push_back(r.id);
          } else if (r.hasName && !r.name.empty()) {
            // Known bookmark: take the server's label only where the local one is empty.
            const auto& items = localStore.getBookmarks();
            for (size_t i = 0; i < items.size(); ++i) {
              if (items[i].name[0] != '\0') continue;
              if (encodeBookmark(items[i], epub, epubPath, places).id == r.id) {
                localStore.renameBookmarkAt(i, r.name);
                break;
              }
            }
          }
        }

        local.clear();
        currentIds.clear();
        for (const auto& bm : localStore.getBookmarks()) {
          BookmarkWire w = encodeBookmark(bm, epub, epubPath, places);
          if (!w.id.empty()) {
            currentIds.push_back(w.id);
            local.push_back(std::move(w));
          }
        }
        for (const auto& id : locallyDeleted) {
          BookmarkWire tomb;
          tomb.id = id;
          tomb.deleted = true;
          local.push_back(std::move(tomb));
        }
        // Places of bookmarks that are gone are dropped: a new bookmark there gets a fresh identity.
        bookmarkplaces::retain(places, [&](const uint16_t spine, const uint16_t q) {
          return std::any_of(localStore.getBookmarks().begin(), localStore.getBookmarks().end(), [&](const Bookmark& b) {
            return b.spineIndex == spine && bookorbitbookmarks::quantize(b.progress) == q;
          });
        });
        if (!putBookmarks(http, documentHash, local, delta)) result.bookmarksOk = false;
        if (result.bookmarksOk) {
          finalBookmarkIds = currentIds;
          LOG_INF(TAG, "Bookmarks synced: %u local", static_cast<unsigned>(currentIds.size()));
        }
      }
    }
  } else {
    finalBookmarkIds = knownBookmarks;
  }

  if (KOREADER_STORE.getSyncClippings()) {
    ClippingStore localStore;
    const bool fb2 = isFb2Backed(epubPath);
    if (!localStore.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), fb2 ? "fb2" : "epub")) {
      result.clippingsOk = false;
    } else {
      std::vector<ClippingWire> local;
      std::vector<std::string> currentIds;
      for (const auto& c : localStore.getClippings()) {
        ClippingWire w;
        w.id = clippingId(c);
        w.spine = c.spineIndex;
        w.startPage = c.pageNumber;
        w.endPage = c.endPageNumber;
        w.pages = c.pageCount;
        w.startWord = c.startWordIndex;
        w.endWord = c.endWordIndex;
        w.chapter = c.chapterTitle;
        w.text = c.text;
        w.createdAt = c.timestamp;
        currentIds.push_back(w.id);
        local.push_back(std::move(w));
      }
      std::vector<std::string> locallyDeleted;
      for (const auto& id : knownClippings) if (!containsId(currentIds, id)) locallyDeleted.push_back(id);

      std::vector<ClippingWire> remote;
      if (!fetchClippings(http, documentHash, remote)) {
        result.clippingsOk = false;
      } else {
        // Apply tombstones first, from the back so vector indices remain valid.
        for (const auto& r : remote) {
          if (!r.deleted || containsId(locallyDeleted, r.id)) continue;
          const auto& clips = localStore.getClippings();
          for (size_t i = 0; i < clips.size(); ++i) {
            if (clippingId(clips[i]) == r.id) {
              localStore.removeAt(i);
              break;
            }
          }
        }
        for (const auto& r : remote) {
          if (r.deleted || containsId(locallyDeleted, r.id)) continue;
          bool exists = false;
          for (const auto& c : localStore.getClippings()) if (clippingId(c) == r.id) { exists = true; break; }
          if (exists) continue;
          Clipping c{};
          c.spineIndex = r.spine;
          c.pageNumber = r.startPage;
          c.endPageNumber = r.endPage;
          c.pageCount = std::max<uint16_t>(1, r.pages);
          c.startWordIndex = r.startWord;
          c.endWordIndex = r.endWord;
          c.timestamp = r.createdAt;
          snprintf(c.chapterTitle, sizeof(c.chapterTitle), "%s", r.chapter.c_str());
          snprintf(c.text, sizeof(c.text), "%s", r.text.c_str());
          if (!localStore.upsertFromSync(c)) {
            LOG_ERR(TAG, "Could not merge remote clipping %s", r.id.c_str());
            result.clippingsOk = false;
          }
        }

        local.clear();
        currentIds.clear();
        for (const auto& c : localStore.getClippings()) {
          ClippingWire w;
          w.id = clippingId(c);
          w.spine = c.spineIndex;
          w.startPage = c.pageNumber;
          w.endPage = c.endPageNumber;
          w.pages = c.pageCount;
          w.startWord = c.startWordIndex;
          w.endWord = c.endWordIndex;
          w.chapter = c.chapterTitle;
          w.text = c.text;
          w.createdAt = c.timestamp;
          currentIds.push_back(w.id);
          local.push_back(std::move(w));
        }
        for (const auto& id : locallyDeleted) {
          ClippingWire tomb;
          tomb.id = id;
          tomb.deleted = true;
          local.push_back(std::move(tomb));
        }
        if (!putClippings(http, documentHash, local)) result.clippingsOk = false;
        if (result.clippingsOk) {
          finalClippingIds = currentIds;
          LOG_INF(TAG, "Clippings synced: %u local", static_cast<unsigned>(currentIds.size()));
        }
      }
    }
  } else {
    finalClippingIds = knownClippings;
  }

  if (KOREADER_STORE.getSyncStats()) {
    result.statsOk = syncStats(http);
  }
  // Session history rides on the statistics toggle: both are reading statistics.
  if (KOREADER_STORE.getSyncStats() && delta) {
    if (!syncReadingSessions(http)) result.statsOk = false;
  }

  http.end();

  // Only advance local delete-tracking state for categories that completed.
  if (!result.bookmarksOk) finalBookmarkIds = knownBookmarks;
  if (!result.clippingsOk) finalClippingIds = knownClippings;
  if (!saveKnownIds(documentHash, finalBookmarkIds, finalClippingIds, places)) {
    LOG_ERR(TAG, "Could not persist extended-sync state");
  }
  return result;
}
