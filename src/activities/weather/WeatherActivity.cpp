#include "WeatherActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "InkOptimumSettings.h"
#include "MappedInputManager.h"
#include "SdCardFontSystem.h"
#include "MoonPhase.h"
#include "WeatherIcons.h"
#include "WeatherSettingsActivity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "weather/WeatherText.h"
#include "WeatherGraph.h"
#include "WeatherDashboard.h"

namespace {
constexpr int MARGIN = 16;
constexpr int CONTROL_HEIGHT = 44;
constexpr int CONTROL_GAP = 8;

struct Controls {
  Rect refresh;
  Rect settings;
  Rect page;
};

Controls touchControls(const GfxRenderer& renderer) {
  const int w = (renderer.getScreenWidth() - MARGIN * 2 - CONTROL_GAP * 2) / 3;
  const int y = renderer.getScreenHeight() - CONTROL_HEIGHT - 12;
  return {Rect{MARGIN, y, w, CONTROL_HEIGHT}, Rect{MARGIN + w + CONTROL_GAP, y, w, CONTROL_HEIGHT},
          Rect{MARGIN + (w + CONTROL_GAP) * 2, y, w, CONTROL_HEIGHT}};
}

void drawControl(const GfxRenderer& renderer, const Rect& r, const char* label) {
  renderer.fillRect(r.x, r.y, r.width, r.height, false);
  renderer.drawRect(r.x, r.y, r.width, r.height, 2, true);
  const std::string text = renderer.truncatedText(UI_10_FONT_ID, label, r.width - 10);
  const int tw = renderer.getTextWidth(UI_10_FONT_ID, text.c_str());
  renderer.drawText(UI_10_FONT_ID, r.x + (r.width - tw) / 2, r.y + (r.height - renderer.getLineHeight(UI_10_FONT_ID)) / 2,
                    text.c_str());
}

void drawIcon(const GfxRenderer& renderer, const weather::IconType type, const int x, const int y) {
  const uint8_t* bmp = weather::iconBitmap(type);
  for (int py = 0; py < WEATHER_ICON_SIZE; ++py) {
    for (int px = 0; px < WEATHER_ICON_SIZE; ++px) {
      if (weather::iconPixelSet(bmp, px, py)) renderer.drawPixel(x + px, y + py);
    }
  }
}

// Half-size (32 px) icon for list rows: every other pixel of the large one, kept if any of the 2x2 block is set.
void drawIconSmall(const GfxRenderer& renderer, const weather::IconType type, const int x, const int y) {
  const uint8_t* bmp = weather::iconBitmap(type);
  for (int py = 0; py < WEATHER_ICON_SIZE; py += 2) {
    for (int px = 0; px < WEATHER_ICON_SIZE; px += 2) {
      if (weather::iconPixelSet(bmp, px, py) || weather::iconPixelSet(bmp, px + 1, py) ||
          weather::iconPixelSet(bmp, px, py + 1) || weather::iconPixelSet(bmp, px + 1, py + 1)) {
        renderer.drawPixel(x + px / 2, y + py / 2);
      }
    }
  }
}

std::string moonText(const time_t t) {
  const float c = weather::moonCycle(t);
  char buf[64];
  snprintf(buf, sizeof(buf), "%s %d%%", I18N.get(weather_text::moonPhaseId(weather::moonPhaseFromCycle(c))),
           static_cast<int>(std::lround(weather::moonIllumination(c) * 100.0f)));
  return buf;
}

std::string fmtTemp(const float value) {
  char buf[16];
  snprintf(buf, sizeof(buf), "%d\xC2\xB0", static_cast<int>(std::lround(value)));
  return buf;
}

std::string fmtClock(const time_t t, const int offset) {
  char buf[12];
  weather_text::formatClock(t, offset, SETTINGS.clockFormat == 1, buf, sizeof(buf));
  return buf;
}

// Label of the page the "page" control switches to (Now -> Graph -> Days -> Now).
const char* nextPageLabel(const uint8_t page) {
  switch (page) {
    case 0: return tr(STR_WEATHER_NEXT_HOURS);
    case 1: return tr(STR_WEATHER_GRAPH);
    case 2: return tr(STR_WEATHER_DAILY);
    default: return tr(STR_WEATHER_OVERVIEW);
  }
}
}  // namespace

void WeatherActivity::onEnter() {
  Activity::onEnter();
  data = WEATHER.loadCached();
  page = Page::Dashboard;
  lastFetchFailed = false;
  requestUpdate();
  // Nothing saved yet: go online right away (a configured city is required).
  if (WEATHER.settings().hasLocation && data.status == WeatherService::Status::NoCache) {
    beginRefresh();
  }
}

void WeatherActivity::onExit() {
  Activity::onExit();
  if (shouldTearDownWifiOnExit && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    WiFi.mode(WIFI_OFF);
  }
}

void WeatherActivity::openSettings() {
  startActivityForResult(std::make_unique<WeatherSettingsActivity>(renderer, mappedInput),
                         [this](const ActivityResult&) {
                           data = WEATHER.loadCached();
                           lastFetchFailed = false;
                           requestUpdate();
                           if (WEATHER.settings().hasLocation && data.status == WeatherService::Status::NoCache) {
                             beginRefresh();
                           }
                         });
}

void WeatherActivity::togglePage() {
  page = page == Page::Dashboard ? Page::Now
         : page == Page::Now     ? Page::Graph
         : page == Page::Graph   ? Page::Days
                                 : Page::Dashboard;
  requestUpdate();
}

void WeatherActivity::beginRefresh() {
  if (!WEATHER.settings().hasLocation) return;
  if (WiFi.status() == WL_CONNECTED) {
    fetchPending = true;
    requestUpdate();
    return;
  }
  shouldTearDownWifiOnExit = true;
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           if (!result.isCancelled && WiFi.status() == WL_CONNECTED) {
                             fetchPending = true;
                           }
                           requestUpdate();
                         });
}

void WeatherActivity::runFetch() {
  fetchPending = false;
  fetching = true;
  requestUpdateAndWait();
  // TLS needs the heap the SD font cache would otherwise hold.
  {
    // The render task may be drawing with the SD font that is about to be freed.
    RenderLock lock(RenderLock::Mode::IfNotHeld);
    sdFontSystem.releaseLoadedFont(renderer);
  }

  auto fresh = WEATHER.fetch();
  fetching = false;
  if (fresh.status == WeatherService::Status::Ok) {
    data = std::move(fresh);
    lastFetchFailed = false;
  } else {
    LOG_ERR("WEA", "Refresh failed (status %d); keeping previous data", static_cast<int>(fresh.status));
    lastFetchFailed = true;
  }
  requestUpdate();
}

void WeatherActivity::loop() {
  if (fetchPending) {
    runFetch();
    return;
  }

  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }

  if (mappedInput.hasTouch()) {
    const auto c = touchControls(renderer);
    if (mappedInput.wasTapInRect(c.refresh.x, c.refresh.y, c.refresh.width, c.refresh.height)) {
      beginRefresh();
      return;
    }
    if (mappedInput.wasTapInRect(c.settings.x, c.settings.y, c.settings.width, c.settings.height)) {
      openSettings();
      return;
    }
    if (mappedInput.wasTapInRect(c.page.x, c.page.y, c.page.width, c.page.height)) {
      togglePage();
      return;
    }
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Right) {
      togglePage();
      return;
    }
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (WEATHER.settings().hasLocation) {
      beginRefresh();
    } else {
      openSettings();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left) ||
      mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    openSettings();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Right) ||
      mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    togglePage();
    return;
  }
}

void WeatherActivity::drawNow(const int top, const int bottom, const int width) const {
  const auto& fc = data.forecast;
  const auto& cfg = WEATHER.settings();
  const auto& cur = fc.current;
  const int offset = fc.utcOffsetSeconds;
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);

  int y = top;
  drawIcon(renderer, weather::iconForCode(cur.weatherCode, cur.isDay), MARGIN, y);

  const int textX = MARGIN + WEATHER_ICON_SIZE + 16;
  const std::string temp = fmtTemp(cur.temperature) + (cfg.tempUnit == weather::TempUnit::Celsius ? "C" : "F");
  renderer.drawText(UI_12_FONT_ID, textX, y, temp.c_str(), true, EpdFontFamily::BOLD);
  const int tempH = renderer.getLineHeight(UI_12_FONT_ID);
  const std::string desc =
      renderer.truncatedText(UI_10_FONT_ID, I18N.get(weather_text::descriptionId(cur.weatherCode)), width - textX - MARGIN);
  renderer.drawText(UI_10_FONT_ID, textX, y + tempH, desc.c_str());
  char feels[48];
  snprintf(feels, sizeof(feels), "%s %s", tr(STR_WEATHER_FEELS_LIKE), fmtTemp(cur.apparentTemperature).c_str());
  renderer.drawText(SMALL_FONT_ID, textX, y + tempH + lineH, feels);
  y += WEATHER_ICON_SIZE + 14;

  // Details, two per row to keep the hourly list on the same page.
  char left[48];
  char right[48];
  snprintf(left, sizeof(left), "%s %d%%", tr(STR_WEATHER_HUMIDITY), cur.humidity);
  snprintf(right, sizeof(right), "%s %.0f %s %s", tr(STR_WEATHER_WIND), static_cast<double>(cur.windSpeed),
           weather::windUnitSymbol(cfg.windUnit), weather::windDirectionLabel(cur.windDirection));
  renderer.drawText(UI_10_FONT_ID, MARGIN, y, left);
  renderer.drawText(UI_10_FONT_ID, width / 2, y, right);
  y += lineH + 4;

  snprintf(left, sizeof(left), "%s %.1f %s", tr(STR_WEATHER_PRECIP), static_cast<double>(cur.precipitation),
           weather::precipUnitSymbol(cfg.precipUnit));
  snprintf(right, sizeof(right), "%s %.0f", tr(STR_WEATHER_UV), static_cast<double>(cur.uvIndex));
  renderer.drawText(UI_10_FONT_ID, MARGIN, y, left);
  renderer.drawText(UI_10_FONT_ID, width / 2, y, right);
  y += lineH + 4;

  if (!fc.daily.empty() && fc.daily[0].sunrise != 0) {
    snprintf(left, sizeof(left), "%s %s", tr(STR_WEATHER_SUNRISE), fmtClock(fc.daily[0].sunrise, offset).c_str());
    snprintf(right, sizeof(right), "%s %s", tr(STR_WEATHER_SUNSET), fmtClock(fc.daily[0].sunset, offset).c_str());
    renderer.drawText(UI_10_FONT_ID, MARGIN, y, left);
    renderer.drawText(UI_10_FONT_ID, width / 2, y, right);
    y += lineH + 4;
  }

  {
    const time_t nowT = time(nullptr);
    const std::string moon = renderer.truncatedText(UI_10_FONT_ID, moonText(nowT).c_str(), width - MARGIN * 2);
    renderer.drawText(UI_10_FONT_ID, MARGIN, y, moon.c_str());
    y += lineH + 4;
    tm full{};
    if (weather_text::localTime(weather::nextFullMoon(nowT), offset, full)) {
      char buf[64];
      snprintf(buf, sizeof(buf), "%s: %d %s", tr(STR_WEATHER_NEXT_FULL_MOON), full.tm_mday,
               weather_text::monthName(full.tm_mon));
      renderer.drawText(SMALL_FONT_ID, MARGIN, y, buf);
      y += smallH + 4;
    }
  }

  // Hourly list: every second hour from the next full hour on, as many rows as fit.
  y += 6;
  renderer.drawLine(MARGIN, y, width - MARGIN, y);
  y += 6;
  renderer.drawText(UI_10_FONT_ID, MARGIN, y, tr(STR_WEATHER_NEXT_HOURS), true, EpdFontFamily::BOLD);
  y += lineH + 4;

  const time_t now = time(nullptr);
  const int rowH = std::max(smallH, lineH) + 6;
  const int colTemp = MARGIN + 90;
  const int colDesc = colTemp + 70;
  size_t i = 0;
  while (i < fc.hourly.size() && fc.hourly[i].time + 3600 <= now) ++i;  // skip hours already past
  for (; i < fc.hourly.size() && y + rowH <= bottom; i += 2) {
    const auto& h = fc.hourly[i];
    renderer.drawText(UI_10_FONT_ID, MARGIN, y, fmtClock(h.time, offset).c_str());
    renderer.drawText(UI_10_FONT_ID, colTemp, y, fmtTemp(h.temperature).c_str(), true, EpdFontFamily::BOLD);
    char tail[40];
    if (h.precipitationProbability > 0) {
      snprintf(tail, sizeof(tail), "%d%%", h.precipitationProbability);
    } else {
      tail[0] = '\0';
    }
    const int tailW = renderer.getTextWidth(UI_10_FONT_ID, tail);
    const std::string hdesc = renderer.truncatedText(UI_10_FONT_ID, I18N.get(weather_text::descriptionId(h.weatherCode)),
                                                     width - colDesc - MARGIN - tailW - 8);
    renderer.drawText(UI_10_FONT_ID, colDesc, y, hdesc.c_str());
    if (tail[0] != '\0') renderer.drawText(UI_10_FONT_ID, width - MARGIN - tailW, y, tail);
    y += rowH;
  }
}

void WeatherActivity::drawGraph(const int top, const int bottom, const int width) const {
  const auto& fc = data.forecast;
  const auto& cfg = WEATHER.settings();
  const auto& cur = fc.current;
  const int offset = fc.utcOffsetSeconds;
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);

  // Header: icon, big current temperature, description.
  int y = top;
  drawIcon(renderer, weather::iconForCode(cur.weatherCode, cur.isDay), MARGIN, y);
  const int textX = MARGIN + WEATHER_ICON_SIZE + 16;
  const std::string temp = fmtTemp(cur.temperature) + (cfg.tempUnit == weather::TempUnit::Celsius ? "C" : "F");
  renderer.drawText(UI_12_FONT_ID, textX, y, temp.c_str(), true, EpdFontFamily::BOLD);
  const int tempH = renderer.getLineHeight(UI_12_FONT_ID);
  const std::string desc =
      renderer.truncatedText(UI_10_FONT_ID, I18N.get(weather_text::descriptionId(cur.weatherCode)), width - textX - MARGIN);
  renderer.drawText(UI_10_FONT_ID, textX, y + tempH, desc.c_str());
  y += WEATHER_ICON_SIZE + 14;

  const size_t first = weather::firstCurrentHour(fc.hourly, time(nullptr));
  const size_t count = std::min<size_t>(48, fc.hourly.size() > first ? fc.hourly.size() - first : 0);
  if (count < 2) {
    renderer.drawCenteredText(UI_10_FONT_ID, (y + bottom) / 2, tr(STR_WEATHER_FETCH_FAILED));
    return;
  }

  float lo = fc.hourly[first].temperature;
  float hi = lo;
  size_t loIdx = 0;
  size_t hiIdx = 0;
  float precipTotal = 0;
  for (size_t i = 0; i < count; ++i) {
    const auto& h = fc.hourly[first + i];
    if (h.temperature < lo) { lo = h.temperature; loIdx = i; }
    if (h.temperature > hi) { hi = h.temperature; hiIdx = i; }
    precipTotal += h.precipitation;
  }
  const auto axis = weather::niceAxis(lo, hi);

  // Layout: chart, precipitation-probability strip, hour labels, summary line.
  const int labelW = renderer.getTextWidth(SMALL_FONT_ID, "-88\xC2\xB0") + 6;
  const int chartL = MARGIN + labelW;
  const int chartR = width - MARGIN;
  const int summaryH = lineH + 4;
  const int hoursY = bottom - summaryH - smallH;
  const int barsH = 34;
  const int barsBottom = hoursY - 4;
  const int chartTop = y + smallH / 2 + 4;
  const int chartBottom = barsBottom - barsH - 10;
  if (chartBottom - chartTop < 40) return;  // not enough room (tiny/odd layout): skip rather than overlap

  // Axis labels and light grid at the top, middle and bottom of the range.
  const int mid = (axis.min + axis.max) / 2;
  const int ticks[3] = {axis.max, mid, axis.min};
  for (const int t : ticks) {
    const int ty = weather::scaleY(static_cast<float>(t), axis, chartTop, chartBottom);
    char lbl[12];
    snprintf(lbl, sizeof(lbl), "%d\xC2\xB0", t);
    renderer.drawText(SMALL_FONT_ID, chartL - 4 - renderer.getTextWidth(SMALL_FONT_ID, lbl), ty - smallH / 2, lbl);
    for (int gx = chartL; gx < chartR; gx += 8) renderer.drawPixel(gx, ty);
  }
  renderer.drawLine(chartL, chartTop, chartL, chartBottom);

  const float step = static_cast<float>(chartR - chartL) / static_cast<float>(count - 1);
  auto px = [&](const size_t i) { return chartL + static_cast<int>(std::lround(static_cast<float>(i) * step)); };

  // Temperature curve (2 px thick).
  for (size_t i = 0; i + 1 < count; ++i) {
    const int x0 = px(i);
    const int x1 = px(i + 1);
    const int y0 = weather::scaleY(fc.hourly[first + i].temperature, axis, chartTop, chartBottom);
    const int y1 = weather::scaleY(fc.hourly[first + i + 1].temperature, axis, chartTop, chartBottom);
    renderer.drawLine(x0, y0, x1, y1);
    renderer.drawLine(x0, y0 + 1, x1, y1 + 1);
  }
  // Mark "now" and the extremes.
  auto dot = [&](const size_t i) {
    const int cx = px(i);
    const int cy = weather::scaleY(fc.hourly[first + i].temperature, axis, chartTop, chartBottom);
    renderer.fillRect(cx - 3, cy - 3, 7, 7, true);
  };
  dot(0);
  if (hiIdx != 0) dot(hiIdx);
  if (loIdx != 0 && loIdx != hiIdx) dot(loIdx);

  // Precipitation probability bars.
  renderer.drawLine(chartL, barsBottom, chartR, barsBottom);
  const int barW = std::max(2, static_cast<int>(step) - 3);
  for (size_t i = 0; i < count; ++i) {
    const int prob = std::clamp(fc.hourly[first + i].precipitationProbability, 0, 100);
    const int bh = prob * barsH / 100;
    if (bh > 0) renderer.fillRect(px(i) - barW / 2, barsBottom - bh, barW, bh, true);
  }
  renderer.drawText(SMALL_FONT_ID, MARGIN, barsBottom - smallH, "%");

  // Labels every 12 hours with the weekday, so the 48 h span reads at a glance; dotted line at each local midnight.
  for (size_t i = 0; i < count; i += 12) {
    const auto& h = fc.hourly[first + i];
    std::string hl = fmtClock(h.time, offset);
    tm lt{};
    if (weather_text::localTime(h.time, offset, lt)) hl = std::string(weather_text::weekdayName(lt.tm_wday)) + " " + hl;
    int lx = px(i) - renderer.getTextWidth(SMALL_FONT_ID, hl.c_str()) / 2;
    lx = std::clamp(lx, MARGIN, width - MARGIN - renderer.getTextWidth(SMALL_FONT_ID, hl.c_str()));
    renderer.drawText(SMALL_FONT_ID, lx, hoursY, hl.c_str());
  }
  for (size_t i = 1; i < count; ++i) {
    tm lt{};
    if (weather_text::localTime(fc.hourly[first + i].time, offset, lt) && lt.tm_hour == 0) {
      for (int gy = chartTop; gy < barsBottom; gy += 6) renderer.drawPixel(px(i), gy);
    }
  }

  // Summary: range and expected precipitation.
  char sum[96];
  snprintf(sum, sizeof(sum), "%s / %s    %s %.1f %s", fmtTemp(hi).c_str(), fmtTemp(lo).c_str(), tr(STR_WEATHER_PRECIP),
           static_cast<double>(precipTotal), weather::precipUnitSymbol(cfg.precipUnit));
  renderer.drawText(UI_10_FONT_ID, MARGIN, bottom - lineH, sum);
}

void WeatherActivity::drawDays(const int top, const int bottom, const int width) const {
  const auto& fc = data.forecast;
  const auto& cfg = WEATHER.settings();
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int iconPx = WEATHER_ICON_SIZE / 2;
  const int rowH = std::max(iconPx, lineH + smallH * 2 + 4) + 14;
  const int textX = MARGIN + iconPx + 10;
  int y = top;
  const size_t maxDays = std::min<size_t>(fc.daily.size(), cfg.forecastDays);
  for (size_t i = 0; i < maxDays && y + rowH <= bottom; ++i) {
    const auto& d = fc.daily[i];
    drawIconSmall(renderer, weather::iconForCode(d.weatherCode, true), MARGIN, y + 2);

    tm t{};
    char date[24] = "";
    if (weather_text::localTime(d.date, fc.utcOffsetSeconds, t)) {
      snprintf(date, sizeof(date), "%s %d %s", weather_text::weekdayName(t.tm_wday), t.tm_mday,
               weather_text::monthName(t.tm_mon));
    }
    renderer.drawText(UI_10_FONT_ID, textX, y, date, true, EpdFontFamily::BOLD);
    const std::string range = fmtTemp(d.tempMax) + " / " + fmtTemp(d.tempMin);
    const int rw = renderer.getTextWidth(UI_10_FONT_ID, range.c_str(), EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, width - MARGIN - rw, y, range.c_str(), true, EpdFontFamily::BOLD);

    // Line 2: description, precipitation and peak UV.
    char sub[112];
    snprintf(sub, sizeof(sub), "%s  %.1f %s  %s %.0f", I18N.get(weather_text::descriptionId(d.weatherCode)),
             static_cast<double>(d.precipSum), weather::precipUnitSymbol(cfg.precipUnit), tr(STR_WEATHER_UV),
             static_cast<double>(d.uvIndexMax));
    const std::string subText = renderer.truncatedText(SMALL_FONT_ID, sub, width - textX - MARGIN);
    renderer.drawText(SMALL_FONT_ID, textX, y + lineH + 2, subText.c_str());

    // Line 3: sunrise/sunset and the moon at local noon of that day.
    char sun[112];
    int n = 0;
    if (d.sunrise != 0) {
      n = snprintf(sun, sizeof(sun), "%s %s  %s %s  ", tr(STR_WEATHER_SUNRISE),
                   fmtClock(d.sunrise, fc.utcOffsetSeconds).c_str(), tr(STR_WEATHER_SUNSET),
                   fmtClock(d.sunset, fc.utcOffsetSeconds).c_str());
    }
    snprintf(sun + n, sizeof(sun) - static_cast<size_t>(n), "%s", moonText(d.date + 12 * 3600).c_str());
    const std::string sunText = renderer.truncatedText(SMALL_FONT_ID, sun, width - textX - MARGIN);
    renderer.drawText(SMALL_FONT_ID, textX, y + lineH + smallH + 4, sunText.c_str());

    y += rowH;
    if (i + 1 < maxDays) renderer.drawLine(MARGIN, y - 6, width - MARGIN, y - 6);
  }
}

void WeatherActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const auto& cfg = WEATHER.settings();

  const char* title = cfg.hasLocation && !cfg.locationName.empty() ? cfg.locationName.c_str() : tr(STR_WEATHER);
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, title);

  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing + 4;
  const int bottom = height - (mappedInput.hasTouch() ? CONTROL_HEIGHT + 24 : metrics.buttonHintsHeight + 8);

  if (!cfg.hasLocation) {
    renderer.drawCenteredText(UI_10_FONT_ID, height / 2 - 12, tr(STR_WEATHER_NO_LOCATION));
  } else if (fetching) {
    renderer.drawCenteredText(UI_10_FONT_ID, height / 2, tr(STR_WEATHER_LOADING));
  } else if (!hasData()) {
    renderer.drawCenteredText(UI_10_FONT_ID, height / 2 - 12, tr(STR_WEATHER_FETCH_FAILED));
  } else {
    int contentBottom = bottom;
    // Footer line: age of the data / offline marker / last failure.
    char status[64] = "";
    if (lastFetchFailed) {
      snprintf(status, sizeof(status), "%s", tr(STR_WEATHER_FETCH_FAILED));
    } else if (data.status == WeatherService::Status::Stale) {
      snprintf(status, sizeof(status), "%s", tr(STR_WEATHER_CACHED));
    }
    char stamp[64];
    snprintf(stamp, sizeof(stamp), "%s %s", tr(STR_WEATHER_UPDATED),
             fmtClock(data.fetchedAt, data.forecast.utcOffsetSeconds).c_str());
    const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
    contentBottom -= smallH + 4;
    renderer.drawText(SMALL_FONT_ID, MARGIN, contentBottom + 2, stamp);
    if (status[0] != '\0') {
      const int sw = renderer.getTextWidth(SMALL_FONT_ID, status);
      renderer.drawText(SMALL_FONT_ID, width - MARGIN - sw, contentBottom + 2, status);
    }

    if (page == Page::Dashboard) {
      drawDashboard(top, contentBottom, width);
    } else if (page == Page::Now) {
      drawNow(top, contentBottom, width);
    } else if (page == Page::Graph) {
      drawGraph(top, contentBottom, width);
    } else {
      drawDays(top, contentBottom, width);
    }
  }

  if (mappedInput.hasTouch()) {
    drawTouchControls();
  } else {
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_WEATHER_REFRESH), tr(STR_WEATHER_SETTINGS_SHORT),
                                              nextPageLabel(static_cast<uint8_t>(page)));
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  renderer.displayBuffer();
}

void WeatherActivity::drawTouchControls() const {
  const auto c = touchControls(renderer);
  drawControl(renderer, c.refresh, tr(STR_WEATHER_REFRESH));
  drawControl(renderer, c.settings, tr(STR_WEATHER_SETTINGS_SHORT));
  drawControl(renderer, c.page, nextPageLabel(static_cast<uint8_t>(page)));
}

// ---- Dashboard page -----------------------------------------------------------------------------------------------
namespace {

// The 64 px icon scaled up by an integer factor (2 gives the large cloud of the dashboard).
void drawIconScaled(const GfxRenderer& renderer, const weather::IconType type, const int x, const int y,
                    const int scale) {
  const uint8_t* bmp = weather::iconBitmap(type);
  for (int py = 0; py < WEATHER_ICON_SIZE; ++py) {
    for (int px = 0; px < WEATHER_ICON_SIZE; ++px) {
      if (weather::iconPixelSet(bmp, px, py)) renderer.fillRect(x + px * scale, y + py * scale, scale, scale, true);
    }
  }
}

void drawCircle(const GfxRenderer& renderer, const int cx, const int cy, const int radius, const int lineWidth) {
  constexpr int kSegments = 72;
  int px = 0, py = 0;
  weather::compassPoint(cx, cy, static_cast<float>(radius), 0, px, py);
  for (int i = 1; i <= kSegments; ++i) {
    int x = 0, y = 0;
    weather::compassPoint(cx, cy, static_cast<float>(radius), 360.0f * static_cast<float>(i) / kSegments, x, y);
    renderer.drawLine(px, py, x, y, lineWidth, true);
    px = x;
    py = y;
  }
}

int textW(const GfxRenderer& renderer, const int font, const char* s, const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  return renderer.getTextWidth(font, s, style);
}

void drawCentered(const GfxRenderer& renderer, const int font, const int cx, const int y, const char* s,
                  const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  renderer.drawText(font, cx - textW(renderer, font, s, style) / 2, y, s, true, style);
}

// Wind compass: ring with N/E/S/W, a marker on the ring where the wind comes FROM, speed and bearing in the middle.
void drawCompass(const GfxRenderer& renderer, const int cx, const int cy, const int radius, const int fromDeg,
                 const float speed, const char* unit) {
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  drawCircle(renderer, cx, cy, radius, 2);
  const int inner = radius * 62 / 100;
  drawCircle(renderer, cx, cy, inner, 1);
  for (int deg = 0; deg < 360; deg += 30) {  // ticks between the two rings
    int x0, y0, x1, y1;
    weather::compassPoint(cx, cy, static_cast<float>(inner), static_cast<float>(deg), x0, y0);
    weather::compassPoint(cx, cy, static_cast<float>(inner + 5), static_cast<float>(deg), x1, y1);
    renderer.drawLine(x0, y0, x1, y1);
  }
  const char* names[4] = {"N", "E", "S", "W"};
  const int labelR = (radius + inner) / 2;
  for (int i = 0; i < 4; ++i) {
    int x, y;
    weather::compassPoint(cx, cy, static_cast<float>(labelR), static_cast<float>(i * 90), x, y);
    drawCentered(renderer, SMALL_FONT_ID, x, y - smallH / 2, names[i]);
  }
  // Arrow head on the ring, tip towards the centre.
  int tx, ty, lx, ly, rx, ry;
  weather::compassPoint(cx, cy, static_cast<float>(inner + 2), static_cast<float>(fromDeg), tx, ty);
  weather::compassPoint(cx, cy, static_cast<float>(radius - 2), static_cast<float>(fromDeg - 7), lx, ly);
  weather::compassPoint(cx, cy, static_cast<float>(radius - 2), static_cast<float>(fromDeg + 7), rx, ry);
  const int xs[3] = {tx, lx, rx};
  const int ys[3] = {ty, ly, ry};
  renderer.fillPolygon(xs, ys, 3, true);

  char buf[24];
  const int bigH = renderer.getLineHeight(UI_12_FONT_ID);
  int y = cy - (smallH * 3 + bigH) / 2;
  drawCentered(renderer, SMALL_FONT_ID, cx, y, weather::windDirectionLabel(fromDeg));
  y += smallH;
  snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(speed));
  drawCentered(renderer, UI_12_FONT_ID, cx, y, buf, EpdFontFamily::BOLD);
  y += bigH;
  drawCentered(renderer, SMALL_FONT_ID, cx, y, unit);
  y += smallH;
  snprintf(buf, sizeof(buf), "%d\xC2\xB0", ((fromDeg % 360) + 360) % 360);
  drawCentered(renderer, SMALL_FONT_ID, cx, y, buf);
}

// Moon disc: outline plus the dark part filled, from the cycle position (0 new .. 0.5 full .. 1 new).
void drawMoon(const GfxRenderer& renderer, const int cx, const int cy, const int r, const float cycle) {
  const float t = std::cos(2.0f * 3.14159265358979f * cycle);  // +1 new, -1 full
  const bool waxing = cycle < 0.5f;
  for (int dy = -r; dy <= r; ++dy) {
    const float hw = std::sqrt(static_cast<float>(r * r - dy * dy));
    const int term = static_cast<int>(std::lround(t * hw));
    const int hwi = static_cast<int>(std::lround(hw));
    // Dark part: left of the terminator while waxing, right of its mirror while waning.
    const int x0 = waxing ? -hwi : -term;
    const int x1 = waxing ? term : hwi;
    if (x1 > x0) renderer.fillRect(cx + x0, cy + dy, x1 - x0, 1, true);
  }
  drawCircle(renderer, cx, cy, r, 1);
}

struct Series {
  std::vector<float> values;
  bool ok = false;
};

// One chart of the 2x2 / 1x4 grid: title, axis labels, grid, polyline or bars, "0d 1d 2d" along the bottom.
void drawChart(const GfxRenderer& renderer, const Rect box, const char* title, const Series& s, const bool bars,
               const weather::FloatAxis& axis, const int decimals, const char* dayLabel) {
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  drawCentered(renderer, SMALL_FONT_ID, box.x + box.width / 2, box.y, title, EpdFontFamily::BOLD);
  const int plotTop = box.y + smallH + 6;
  const int plotBottom = box.y + box.height - smallH - 4;
  if (plotBottom - plotTop < 24) return;

  char lbl[16];
  snprintf(lbl, sizeof(lbl), "%.*f", decimals, static_cast<double>(axis.max));
  int labelW = textW(renderer, SMALL_FONT_ID, lbl);
  snprintf(lbl, sizeof(lbl), "%.*f", decimals, static_cast<double>(axis.min));
  labelW = std::max(labelW, textW(renderer, SMALL_FONT_ID, lbl)) + 6;
  const int plotL = box.x + labelW;
  const int plotR = box.x + box.width - 4;

  constexpr int kTicks = 5;
  for (int i = 0; i < kTicks; ++i) {
    const float v = axis.min + (axis.max - axis.min) * static_cast<float>(i) / (kTicks - 1);
    const int y = weather::scaleYf(v, axis, plotTop, plotBottom);
    snprintf(lbl, sizeof(lbl), "%.*f", decimals, static_cast<double>(v));
    renderer.drawText(SMALL_FONT_ID, plotL - 4 - textW(renderer, SMALL_FONT_ID, lbl), y - smallH / 2, lbl);
    if (i > 0 && i < kTicks - 1) {
      for (int gx = plotL + 2; gx < plotR; gx += 6) renderer.drawPixel(gx, y);
    }
  }
  renderer.drawLine(plotL, plotTop, plotL, plotBottom);
  renderer.drawLine(plotL, plotBottom, plotR, plotBottom);

  if (!s.ok || s.values.size() < 2) {
    drawCentered(renderer, SMALL_FONT_ID, (plotL + plotR) / 2, (plotTop + plotBottom) / 2 - smallH / 2, "--");
    return;
  }
  const size_t n = s.values.size();
  const float step = static_cast<float>(plotR - plotL - 4) / static_cast<float>(n - 1);
  auto px = [&](const size_t i) { return plotL + 2 + static_cast<int>(std::lround(static_cast<float>(i) * step)); };
  if (bars) {
    const int bw = std::max(2, static_cast<int>(step) - 1);
    for (size_t i = 0; i < n; ++i) {
      const int y = weather::scaleYf(s.values[i], axis, plotTop, plotBottom);
      if (plotBottom - y > 0) renderer.fillRect(px(i) - bw / 2, y, bw, plotBottom - y, true);
    }
  } else {
    for (size_t i = 0; i + 1 < n; ++i) {
      const int y0 = weather::scaleYf(s.values[i], axis, plotTop, plotBottom);
      const int y1 = weather::scaleYf(s.values[i + 1], axis, plotTop, plotBottom);
      renderer.drawLine(px(i), y0, px(i + 1), y1);
      renderer.drawLine(px(i), y0 + 1, px(i + 1), y1 + 1);
    }
  }
  // Day marks: 0d at the left edge, then every 24 h.
  for (size_t i = 0; i < n; i += 24) {
    char d[12];
    snprintf(d, sizeof(d), "%d%s", weather::dayOffset(i), dayLabel);
    const int x = px(i);
    renderer.drawLine(x, plotBottom, x, plotBottom + 3);
    renderer.drawText(SMALL_FONT_ID, x - (i == 0 ? 0 : textW(renderer, SMALL_FONT_ID, d) / 2), plotBottom + 4, d);
  }
}

Series series(const std::vector<weather::Hourly>& hourly, const size_t first, const size_t count,
              float weather::Hourly::*field, const float missingBelow) {
  Series s;
  for (size_t i = 0; i < count; ++i) s.values.push_back(hourly[first + i].*field);
  s.ok = !s.values.empty() && std::all_of(s.values.begin(), s.values.end(), [&](const float v) { return v > missingBelow; });
  return s;
}

}  // namespace

void WeatherActivity::drawDashboard(const int top, const int bottom, const int width) const {
  const auto& fc = data.forecast;
  const auto& cfg = WEATHER.settings();
  const auto& cur = fc.current;
  const int offset = fc.utcOffsetSeconds;
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int bigH = renderer.getLineHeight(UI_12_FONT_ID);
  const time_t now = time(nullptr);
  const bool wide = width > (bottom - top) + 40;
  const bool clockOk = now > 1000000000;

  const size_t first = weather::firstCurrentHour(fc.hourly, clockOk ? now : fc.hourly.empty() ? 0 : fc.hourly[0].time);
  const size_t avail = fc.hourly.size() > first ? fc.hourly.size() - first : 0;
  const size_t count = std::min<size_t>(48, avail);

  int y = top;
  // Date and time, like the header line of the reference layout.
  if (clockOk) {
    tm t{};
    if (weather_text::localTime(now, offset, t)) {
      char line[64];
      snprintf(line, sizeof(line), "%s, %d %s  %s", weather_text::weekdayName(t.tm_wday), t.tm_mday,
               weather_text::monthName(t.tm_mon), fmtClock(now, offset).c_str());
      renderer.drawText(SMALL_FONT_ID, MARGIN, y, line);
      y += smallH + 4;
    }
  }

  // ---- charts geometry first, so the top part knows how much room it has ----
  const int chartGap = 6;
  int chartsH = wide ? std::min(150, (bottom - y) / 3) : (bottom - y) * 38 / 100;
  chartsH = std::max(chartsH, 0);
  const int chartsTop = bottom - chartsH;
  const int upperBottom = chartsTop - 6;

  // ---- compass + main block ----
  const int radius = std::clamp((wide ? upperBottom - y : 164) / 2 - 2, 44, wide ? 84 : 78);
  const int cx = MARGIN + radius + 2;
  const int cy = y + radius + 2;
  drawCompass(renderer, cx, cy, radius, cur.windDirection, cur.windSpeed, weather::windUnitSymbol(cfg.windUnit));

  const int mainX = cx + radius + 16;
  const int mainR = width - MARGIN;
  char buf[64];
  snprintf(buf, sizeof(buf), "%.1f\xC2\xB0", static_cast<double>(cur.temperature));
  renderer.drawText(UI_12_FONT_ID, mainX, y, buf, true, EpdFontFamily::BOLD);
  const int tw = textW(renderer, UI_12_FONT_ID, buf, EpdFontFamily::BOLD);
  snprintf(buf, sizeof(buf), "%d%%", cur.humidity);
  renderer.drawText(UI_12_FONT_ID, mainX + tw + 16, y, buf);

  const int iconScale = wide ? 2 : 1;
  const int iconSize = WEATHER_ICON_SIZE * iconScale;
  drawIconScaled(renderer, weather::iconForCode(cur.weatherCode, cur.isDay), mainR - iconSize, y, iconScale);

  int ty = y + bigH + 2;
  if (!fc.daily.empty()) {
    snprintf(buf, sizeof(buf), "%s %d\xC2\xB0 | %d\xC2\xB0", tr(STR_WEATHER_FEELS_LIKE),
             static_cast<int>(std::lround(cur.apparentTemperature)), static_cast<int>(std::lround(fc.daily[0].tempMax)));
  } else {
    snprintf(buf, sizeof(buf), "%s %d\xC2\xB0", tr(STR_WEATHER_FEELS_LIKE),
             static_cast<int>(std::lround(cur.apparentTemperature)));
  }
  renderer.drawText(SMALL_FONT_ID, mainX, ty, renderer.truncatedText(SMALL_FONT_ID, buf, mainR - mainX).c_str());
  ty += smallH + 2;
  const std::string desc = renderer.truncatedText(UI_10_FONT_ID, I18N.get(weather_text::descriptionId(cur.weatherCode)),
                                                  std::max(40, mainR - mainX - (wide ? iconSize : WEATHER_ICON_SIZE) - 8));
  renderer.drawText(UI_10_FONT_ID, mainX, ty, desc.c_str(), true, EpdFontFamily::BOLD);
  ty = std::max(ty + lineH + 6, y + (wide ? 0 : WEATHER_ICON_SIZE) + 6);

  // ---- pressure | visibility | clouds ----
  {
    const bool miles = cfg.windUnit == weather::WindUnit::Mph;
    const float visM = avail > 0 ? fc.hourly[first].visibility : -1.0f;
    const int vis = weather::visibilityUnits(visM, miles);
    char vals[3][24];
    const char* names[3] = {tr(STR_WEATHER_PRESSURE), tr(STR_WEATHER_VISIBILITY), tr(STR_WEATHER_CLOUDS)};
    if (cur.pressure > 0) snprintf(vals[0], sizeof(vals[0]), "%.0f %s", static_cast<double>(cur.pressure), tr(STR_WEATHER_HPA));
    else snprintf(vals[0], sizeof(vals[0]), "--");
    if (vis >= 0) snprintf(vals[1], sizeof(vals[1]), "%d %s", vis, miles ? tr(STR_WEATHER_MI) : tr(STR_WEATHER_KM));
    else snprintf(vals[1], sizeof(vals[1]), "--");
    if (cur.cloudCover >= 0) snprintf(vals[2], sizeof(vals[2]), "%d%%", cur.cloudCover);
    else snprintf(vals[2], sizeof(vals[2]), "--");
    const int colW = (mainR - mainX) / 3;
    for (int i = 0; i < 3; ++i) {
      const int mx = mainX + colW * i + colW / 2;
      drawCentered(renderer, SMALL_FONT_ID, mx, ty, names[i]);
      drawCentered(renderer, UI_10_FONT_ID, mx, ty + smallH, vals[i], EpdFontFamily::BOLD);
    }
    ty += smallH + lineH + 8;
  }

  // ---- 3-hourly strip ----
  const auto slots = weather::forecastSlots(fc.hourly, clockOk ? now : 0, offset, 7, 3);
  const int stripLeft = wide ? mainX : MARGIN;
  const int stripRight = wide ? mainR : width - MARGIN;
  int stripY = wide ? ty : std::max(ty, cy + radius + 10);
  const int cellH = smallH + 32 + lineH + smallH + 8;
  if (!slots.empty() && stripY + cellH <= upperBottom + 4) {
    const int cellW = (stripRight - stripLeft) / 7;
    for (size_t k = 0; k < slots.size(); ++k) {
      const auto& h = fc.hourly[slots[k]];
      const int mx = stripLeft + cellW * static_cast<int>(k) + cellW / 2;
      drawCentered(renderer, SMALL_FONT_ID, mx, stripY, fmtClock(h.time, offset).c_str());
      drawIconSmall(renderer, weather::iconForCode(h.weatherCode, h.isDay), mx - 16, stripY + smallH + 1);
      drawCentered(renderer, UI_10_FONT_ID, mx, stripY + smallH + 34, fmtTemp(h.temperature).c_str(), EpdFontFamily::BOLD);
      if (h.precipitationProbability > 0) {
        snprintf(buf, sizeof(buf), "%d%%", h.precipitationProbability);
        drawCentered(renderer, SMALL_FONT_ID, mx, stripY + smallH + 34 + lineH, buf);
      }
    }
    stripY += cellH;
  }

  // ---- sunrise / sunset / moon ----
  {
    const int sx = wide ? MARGIN : MARGIN;
    const int sy = wide ? cy + radius + 8 : stripY + 2;
    const int moonR = 20;
    if (sy + smallH * 3 <= upperBottom + 4 || (!wide && sy + smallH * 2 <= upperBottom + 4)) {
      int ly = sy;
      if (!fc.daily.empty() && fc.daily[0].sunrise != 0) {
        snprintf(buf, sizeof(buf), "%s %s", tr(STR_WEATHER_SUNRISE), fmtClock(fc.daily[0].sunrise, offset).c_str());
        renderer.drawText(SMALL_FONT_ID, sx, ly, buf);
        ly += smallH + 1;
        snprintf(buf, sizeof(buf), "%s %s", tr(STR_WEATHER_SUNSET), fmtClock(fc.daily[0].sunset, offset).c_str());
        renderer.drawText(SMALL_FONT_ID, sx, ly, buf);
        ly += smallH + 1;
      }
      const float cycle = weather::moonCycle(clockOk ? now : (fc.hourly.empty() ? 0 : fc.hourly[0].time));
      const char* phase = I18N.get(weather_text::moonPhaseId(weather::moonPhaseFromCycle(cycle)));
      const int moonX = (wide ? MARGIN + radius * 2 - moonR : width / 2 + 24) ;
      if (!wide) {
        drawMoon(renderer, width / 2 + 24 + moonR, sy + moonR, moonR, cycle);
        renderer.drawText(SMALL_FONT_ID, width / 2 + 24 + moonR * 2 + 8, sy + moonR - smallH / 2,
                          renderer.truncatedText(SMALL_FONT_ID, phase, width - MARGIN - (width / 2 + 24 + moonR * 2 + 8)).c_str());
      } else {
        renderer.drawText(SMALL_FONT_ID, sx, ly, renderer.truncatedText(SMALL_FONT_ID, phase, radius * 2).c_str());
        (void)moonX;
      }
    }
  }

  // ---- four charts ----
  if (chartsH >= 70 && count >= 2) {
    const auto& hr = fc.hourly;
    Series pres = series(hr, first, count, &weather::Hourly::pressure, 0.0f);
    Series temp = series(hr, first, count, &weather::Hourly::temperature, -1000.0f);
    Series hum;
    for (size_t i = 0; i < count; ++i) hum.values.push_back(static_cast<float>(hr[first + i].humidity));
    hum.ok = std::all_of(hum.values.begin(), hum.values.end(), [](const float v) { return v >= 0; });
    Series rain = series(hr, first, count, &weather::Hourly::precipitation, -1.0f);

    auto rangeOf = [](const Series& s, float& lo, float& hi) {
      lo = hi = s.values.empty() ? 0 : s.values[0];
      for (const float v : s.values) {
        lo = std::min(lo, v);
        hi = std::max(hi, v);
      }
    };
    float lo, hi;
    rangeOf(pres, lo, hi);
    const auto presAxis = weather::snapAxis(lo, hi, 4.0f, 8.0f);
    rangeOf(temp, lo, hi);
    const auto tempAxis = weather::snapAxis(lo, hi, 2.0f, 8.0f);
    const weather::FloatAxis humAxis{0.0f, 100.0f};
    rangeOf(rain, lo, hi);
    const float rainMax = std::max(1.0f, std::ceil(hi));
    const weather::FloatAxis rainAxis{0.0f, rainMax};

    char tTemp[40], tRain[40];
    snprintf(tTemp, sizeof(tTemp), "%s (\xC2\xB0%s)", tr(STR_WEATHER_TEMPERATURE),
             cfg.tempUnit == weather::TempUnit::Celsius ? "C" : "F");
    snprintf(tRain, sizeof(tRain), "%s (%s)", tr(STR_WEATHER_RAINFALL), weather::precipUnitSymbol(cfg.precipUnit));
    char tPres[40];
    snprintf(tPres, sizeof(tPres), "%s (%s)", tr(STR_WEATHER_PRESSURE), tr(STR_WEATHER_HPA));
    char tHum[40];
    snprintf(tHum, sizeof(tHum), "%s (%%)", tr(STR_WEATHER_HUMIDITY));
    const char* day = tr(STR_WEATHER_DAY_SHORT);

    const int totalW = width - MARGIN * 2;
    if (wide) {
      const int cw = (totalW - chartGap * 3) / 4;
      const int xs[4] = {MARGIN, MARGIN + (cw + chartGap), MARGIN + (cw + chartGap) * 2, MARGIN + (cw + chartGap) * 3};
      drawChart(renderer, Rect{xs[0], chartsTop, cw, chartsH}, tPres, pres, false, presAxis, 0, day);
      drawChart(renderer, Rect{xs[1], chartsTop, cw, chartsH}, tTemp, temp, false, tempAxis, 0, day);
      drawChart(renderer, Rect{xs[2], chartsTop, cw, chartsH}, tHum, hum, false, humAxis, 0, day);
      drawChart(renderer, Rect{xs[3], chartsTop, cw, chartsH}, tRain, rain, true, rainAxis, rainMax < 3 ? 1 : 0, day);
    } else {
      const int cw = (totalW - chartGap) / 2;
      const int ch = (chartsH - chartGap) / 2;
      const int x2 = MARGIN + cw + chartGap;
      const int y2 = chartsTop + ch + chartGap;
      drawChart(renderer, Rect{MARGIN, chartsTop, cw, ch}, tPres, pres, false, presAxis, 0, day);
      drawChart(renderer, Rect{x2, chartsTop, cw, ch}, tTemp, temp, false, tempAxis, 0, day);
      drawChart(renderer, Rect{MARGIN, y2, cw, ch}, tHum, hum, false, humAxis, 0, day);
      drawChart(renderer, Rect{x2, y2, cw, ch}, tRain, rain, true, rainAxis, rainMax < 3 ? 1 : 0, day);
    }
  }
}
