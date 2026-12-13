#pragma once

#include <cstdint>
#include <string>

// BookOrbit extras on top of the KOReader-compatible progress sync: the per-page reading events queued on the SD card are
// uploaded to POST <server>/plugin/page-stats and the sync is recorded with POST <server>/plugin/sweeps (which tells the
// server this device sends measured page timings, so it stops estimating sessions from progress pushes).
// Active only for a BookOrbit server (KOREADER_STORE.usesBookOrbitServer()) with "Reading Stats" switched on.
// Setup and the wire facts: docs/BOOKORBIT_SYNC.md.
namespace BookOrbitSync {

struct StatsResult {
  bool attempted = false;  // BookOrbit with statistics on, and something to do
  bool ok = true;          // every request that was made succeeded
  uint32_t uploaded = 0;   // events the server accepted in this call
  uint32_t remaining = 0;  // events left queued for the open book
};

// Uploads the queue of `documentHash` and, when `others` is set, of every other book with a queue, then records a sweep.
// Needs a Wi-Fi connection. Best effort: failures leave the queue untouched for the next sync.
StatsResult syncStats(const std::string& documentHash, bool others);

// True when per-page events should be recorded and uploaded for the current server and settings.
bool statsEnabled();

}  // namespace BookOrbitSync
