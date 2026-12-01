#pragma once
// Running timing statistics for the reading path, written to the support file (Settings > System diagnostics). No
// device measurements existed for the section build, the ZIP entry lookup or the time to the first page; these
// counters make one run on a device enough to decide whether a persistent ZIP index or an early first page pays off.
#include <cstdint>

#ifdef ARDUINO
#include <Arduino.h>
#else
#include <chrono>
#endif

namespace reader_timings {

inline uint32_t nowMs() {
#ifdef ARDUINO
  return millis();
#else
  using namespace std::chrono;
  return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
#endif
}

struct Stat {
  uint32_t count = 0;
  uint32_t last = 0;
  uint32_t max = 0;
  uint64_t total = 0;
  void add(const uint32_t value) {
    ++count;
    last = value;
    if (value > max) max = value;
    total += value;
  }
  uint32_t average() const { return count ? static_cast<uint32_t>(total / count) : 0; }
};

// One record per metric; written from the reading task only, read by the diagnostics screen.
struct Stats {
  Stat sectionBuild;      // Section::createSectionFile, whole call (ms)
  Stat sectionPages;      // pages in each section that was built
  Stat zipEntryLookup;    // central-directory walks that were not answered from the in-RAM cache (ms)
  Stat chapterOpenCold;   // chapter request to first page drawn, when the section had to be built (ms)
  Stat earlyFirstPage;    // chapter request to the early first-page preview, cold builds only (ms)
  Stat chapterOpenWarm;   // same, when the section came from the cache (ms)
};

inline Stats& stats() {
  static Stats s;
  return s;
}

// Adds the time between construction and destruction to a Stat.
class Scoped {
 public:
  explicit Scoped(Stat& stat) : stat_(stat), start_(nowMs()) {}
  ~Scoped() { stat_.add(nowMs() - start_); }
  Scoped(const Scoped&) = delete;
  Scoped& operator=(const Scoped&) = delete;

 private:
  Stat& stat_;
  uint32_t start_;
};

}  // namespace reader_timings
