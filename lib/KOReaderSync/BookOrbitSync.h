#pragma once

#include <SecureHttpClient.h>

#include <cstdint>
#include <string>

// BookOrbit extras on top of the KOReader-compatible progress sync: the per-page reading events queued on the SD card are
// uploaded to POST <server>/plugin/page-stats and the sync is recorded with POST <server>/plugin/sweeps (which tells the
// server this device sends measured page timings, so it stops estimating sessions from progress pushes).
// Active only for a BookOrbit server (KOREADER_STORE.usesBookOrbitServer()) with "Reading Stats" switched on.
// Setup and the wire facts: docs/BOOKORBIT_SYNC.md.
namespace BookOrbitSync {

// "inkopt-" + the MAC: unique per physical device. BookOrbit keys per-device sync state by it, so two readers must never
// share one.
std::string deviceId();

// UTC epoch seconds, or 0 while the clock has not been set or synced.
int64_t trustedNow();

// One TLS connection to the BookOrbit server, shared by the requests of a sync (a handshake costs seconds and ~40 KB on
// the ESP32-C3). Adds the credentials and the profile's extra header (Cloudflare Access) to every request.
class Session {
 public:
  Session();
  ~Session();
  // `path` is relative to the KOReader API root (e.g. "/plugin/page-stats"). The reply body is read in full.
  bool post(const std::string& path, const std::string& body, std::string& reply, int& code);
  bool get(const std::string& path, std::string& reply, int& code);

 private:
  freeink::SecureHttpClient http;
  void headers();
};

struct StatsResult {
  bool attempted = false;  // BookOrbit with statistics on, and something to do
  bool ok = true;          // every request that was made succeeded
  uint32_t uploaded = 0;   // events the server accepted in this call
  uint32_t remaining = 0;  // events left queued for the open book
};

// Uploads the queue of `documentHash` and, when `others` is set, of every other book with a queue, then records a sweep.
// Needs a Wi-Fi connection. Best effort: failures leave the queue untouched for the next sync.
StatsResult syncStats(const std::string& documentHash, bool others);
StatsResult syncStats(Session& session, const std::string& documentHash, bool others);

// True when per-page events should be recorded and uploaded for the current server and settings.
bool statsEnabled();

}  // namespace BookOrbitSync
