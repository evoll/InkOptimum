#pragma once

#include <cmath>
#include <cstdint>
#include <ctime>

// Moon phase from the clock alone (mean synodic month; accurate to about a day, plenty for a weather screen).
// Pure functions without Arduino dependencies so they can be tested natively.
namespace weather {

enum class MoonPhase : uint8_t {
  New,
  WaxingCrescent,
  FirstQuarter,
  WaxingGibbous,
  Full,
  WaningGibbous,
  LastQuarter,
  WaningCrescent,
};

constexpr double MOON_KNOWN_NEW = 947182440.0;  // 2000-01-06 18:14 UTC
constexpr double MOON_SYNODIC_SECONDS = 2551442.8;

// 0 = new moon, 0.5 = full moon, back to 1.0 = next new moon.
inline float moonCycle(const time_t t) {
  double phase = (static_cast<double>(t) - MOON_KNOWN_NEW) / MOON_SYNODIC_SECONDS;
  phase -= std::floor(phase);
  if (phase < 0.0) phase += 1.0;
  return static_cast<float>(phase);
}

inline MoonPhase moonPhaseFromCycle(const float c) {
  if (c < 0.03f || c > 0.97f) return MoonPhase::New;
  if (c < 0.22f) return MoonPhase::WaxingCrescent;
  if (c < 0.28f) return MoonPhase::FirstQuarter;
  if (c < 0.47f) return MoonPhase::WaxingGibbous;
  if (c < 0.53f) return MoonPhase::Full;
  if (c < 0.72f) return MoonPhase::WaningGibbous;
  if (c < 0.78f) return MoonPhase::LastQuarter;
  return MoonPhase::WaningCrescent;
}

// Illuminated fraction of the disc, 0..1.
inline float moonIllumination(const float c) {
  return 0.5f * (1.0f - std::cos(2.0f * 3.14159265358979f * c));
}

// Next full moon strictly in the future (if "now" is exactly full, the next one a cycle later).
inline time_t nextFullMoon(const time_t now) {
  const double c = moonCycle(now);
  double until = 0.5 - c;
  if (until <= 0.0) until += 1.0;
  return now + static_cast<time_t>(until * MOON_SYNODIC_SECONDS + 0.5);
}

}  // namespace weather
