#pragma once

#include "activities/Activity.h"
#include "weather/WeatherService.h"

// Weather screen: overview dashboard (compass, current conditions, 3-hourly strip, sun and moon, four 48 h charts),
// then current conditions + next hours, the 48 h graph and the daily forecast.
// Shows cached data right away; Confirm (or a tap on "Refresh") fetches fresh data over Wi-Fi.
class WeatherActivity final : public Activity {
 public:
  explicit WeatherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Weather", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool skipLoopDelay() override { return true; }
  void render(RenderLock&&) override;

 private:
  enum class Page : uint8_t { Dashboard, Now, Graph, Days };

  WeatherService::Result data;
  Page page = Page::Now;
  bool fetchPending = false;
  bool fetching = false;
  bool lastFetchFailed = false;
  bool shouldTearDownWifiOnExit = false;

  void beginRefresh();
  void runFetch();
  void openSettings();
  void togglePage();

  bool hasData() const { return data.fetchedAt != 0; }
  void drawDashboard(int top, int bottom, int width) const;
  void drawNow(int top, int bottom, int width) const;
  void drawGraph(int top, int bottom, int width) const;
  void drawDays(int top, int bottom, int width) const;
  void drawTouchControls() const;
};
