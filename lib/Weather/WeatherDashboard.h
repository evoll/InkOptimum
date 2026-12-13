#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <vector>

#include "WeatherData.h"

// Pure helpers behind the weather dashboard page (compass, 3-hour forecast slots, chart axes); natively tested.
namespace weather {

// Indices into `hourly` for the forecast strip: the first hour after `now` whose local clock hour is a multiple of
// `stepHours` (so the strip reads 18:00, 21:00, 00:00 ...), then every `stepHours` hours, at most `count` slots.
inline std::vector<size_t> forecastSlots(const std::vector<Hourly>& hourly, const time_t now, const int utcOffset,
                                         const size_t count, const int stepHours = 3) {
  std::vector<size_t> out;
  size_t i = 0;
  while (i < hourly.size() && hourly[i].time <= now) ++i;
  while (i < hourly.size()) {
    const long localHour = static_cast<long>((hourly[i].time + utcOffset) / 3600);
    if (((localHour % stepHours) + stepHours) % stepHours == 0) break;
    ++i;
  }
  for (; i < hourly.size() && out.size() < count; i += static_cast<size_t>(stepHours)) out.push_back(i);
  return out;
}

struct FloatAxis {
  float min = 0;
  float max = 1;
};

// Axis that covers [lo, hi], snapped to multiples of `step` and never narrower than `minSpan`.
inline FloatAxis snapAxis(const float lo, const float hi, const float step, const float minSpan) {
  float a = std::floor(lo / step) * step;
  float b = std::ceil(hi / step) * step;
  while (b - a < minSpan) {
    a -= step;
    if (b - a < minSpan) b += step;
  }
  return {a, b};
}

inline int scaleYf(const float value, const FloatAxis& axis, const int top, const int bottom) {
  const float span = std::max(1e-3f, axis.max - axis.min);
  const float t = std::clamp((value - axis.min) / span, 0.0f, 1.0f);
  return bottom - static_cast<int>(std::lround(t * static_cast<float>(bottom - top)));
}

// Point on a circle for a compass bearing (0 = north/up, 90 = east/right).
inline void compassPoint(const int cx, const int cy, const float radius, const float degrees, int& x, int& y) {
  const float rad = degrees * 3.14159265358979f / 180.0f;
  x = cx + static_cast<int>(std::lround(radius * std::sin(rad)));
  y = cy - static_cast<int>(std::lround(radius * std::cos(rad)));
}

// Visibility in whole units for display: km, or miles when `miles`. Negative input means "not available".
inline int visibilityUnits(const float metres, const bool miles) {
  if (metres < 0) return -1;
  const float v = miles ? metres / 1609.344f : metres / 1000.0f;
  return static_cast<int>(std::lround(v));
}

// 0..2 for the "0d 1d 2d" style labels: the day offset of a point inside a series that spans `count` hours.
inline int dayOffset(const size_t index) { return static_cast<int>(index / 24); }

}  // namespace weather
