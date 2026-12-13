#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Per-page reading events for BookOrbit (POST /api/v1/koreader/plugin/page-stats, then /plugin/sweeps).
// BookOrbit's KOReader plugin sends one event per page read and the server clusters them into reading sessions.
// The device keeps them in a small queue file per book; this library is the pure part: the file format, the limits
// the server enforces and the request bodies. The wire fields (page, startTime, durationSeconds, totalPages and the
// device fields) are the plugin API of the BookOrbit server; nothing of the server's code is used here.
namespace bookorbitstats {

// Positions are whole-book progress in basis points (page N of totalPages = 10000), so page / totalPages is the exact
// reading fraction on any device regardless of layout.
inline constexpr uint16_t kScale = 10000;
inline constexpr size_t kMaxQueued = 2000;  // oldest events are dropped beyond this (24 KB per book)
inline constexpr size_t kBatch = 100;       // events per request, small enough for the C3's TLS memory
inline constexpr uint32_t kMinSeconds = 2;  // shorter page views are skipped like in the reader's own statistics
inline constexpr uint32_t kMaxSeconds = 1800;
inline constexpr int64_t kMinStart = 946684800;  // 2000-01-01
inline constexpr int64_t kMaxFutureSeconds = 300;
inline constexpr size_t kMaxPluginVersion = 20;  // the server rejects a longer pluginVersion with HTTP 400
inline constexpr char kPluginVersion[] = "inkoptimum-bo-1";

struct Event {
  uint32_t start = 0;  // UTC epoch seconds when the page was shown
  uint32_t secs = 0;   // dwell time on the page
  uint16_t bp = 0;     // whole-book progress 0..10000 of the page that was read
};

// `now` = 0: the clock is not trusted, the future check is skipped.
bool valid(const Event& e, int64_t now);

// Queue file: "BOS1" followed by 10-byte little-endian records (start u32, secs u32, bp u16).
inline constexpr size_t kRecordSize = 10;
inline constexpr size_t kHeaderSize = 4;

// Appends the valid events to a queue blob (an empty blob starts a new queue), dropping the oldest records when the
// cap would be exceeded. Returns false and leaves `blob` untouched when it holds a foreign header or a torn record.
bool append(std::string& blob, const std::vector<Event>& events, int64_t now);

size_t count(const std::string& blob);

// Up to `max` events starting at record `first`; an unreadable blob yields none.
std::vector<Event> read(const std::string& blob, size_t first, size_t max);

// Removes the first `n` records (an upload that was accepted). An emptied queue becomes "".
void dropFirst(std::string& blob, size_t n);

// "YYYY-MM-DD HH:MM:SS" in UTC, the deviceTime format of the plugin API.
std::string formatDateTime(int64_t epoch);

// JSON string value with the required escapes (no surrounding quotes).
std::string jsonEscape(const std::string& s);

// {"deviceId","deviceModel","pluginVersion","deviceTime","books":[{"hash","events":[{page,startTime,durationSeconds,
// totalPages}]}]}. "" when there is nothing to send or the hash is not 32 hex characters.
std::string buildPageStatsBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                               const std::string& documentHash, const std::vector<Event>& events);

// {"deviceId","deviceModel","pluginVersion","deviceTime","booksMatched","pageStatsUploaded","annotationsUpserted"}.
// Recording a sweep declares that this device uploads measured page timings, which stops the server from estimating
// reading sessions out of progress pushes.
std::string buildSweepBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                           uint32_t booksMatched, uint32_t pageStatsUploaded, uint32_t annotationsUpserted);

bool isDocumentHash(const std::string& s);

}  // namespace bookorbitstats
