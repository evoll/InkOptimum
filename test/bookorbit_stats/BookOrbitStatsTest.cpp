#include <gtest/gtest.h>

#include "BookOrbitStats.h"

using namespace bookorbitstats;

namespace {
constexpr int64_t kNow = 1800000000;
Event ev(uint32_t start, uint32_t secs, uint16_t bp) { return {start, secs, bp}; }
}  // namespace

TEST(BookOrbitStats, ValidityRules) {
  EXPECT_TRUE(valid(ev(1799999000, 30, 5000), kNow));
  EXPECT_FALSE(valid(ev(100, 30, 5000), kNow));            // clock not set when it was recorded
  EXPECT_FALSE(valid(ev(1799999000, 1, 5000), kNow));      // too short
  EXPECT_FALSE(valid(ev(1799999000, 1801, 5000), kNow));   // idle
  EXPECT_FALSE(valid(ev(1799999000, 30, 10001), kNow));    // outside the scale
  EXPECT_FALSE(valid(ev(1800001000, 30, 5000), kNow));     // from the future
  EXPECT_TRUE(valid(ev(1800001000, 30, 5000), 0));         // future check skipped without a trusted clock
}

TEST(BookOrbitStats, QueueRoundTrip) {
  std::string blob;
  ASSERT_TRUE(append(blob, {ev(1799990000, 12, 100), ev(1799990012, 20, 150), ev(5, 20, 150)}, kNow));
  EXPECT_EQ(count(blob), 2u);  // the invalid one was left out
  ASSERT_TRUE(append(blob, {ev(1799990100, 31, 9999)}, kNow));
  const auto all = read(blob, 0, 10);
  ASSERT_EQ(all.size(), 3u);
  EXPECT_EQ(all[0].start, 1799990000u);
  EXPECT_EQ(all[1].secs, 20u);
  EXPECT_EQ(all[2].bp, 9999u);
  const auto tail = read(blob, 1, 1);
  ASSERT_EQ(tail.size(), 1u);
  EXPECT_EQ(tail[0].bp, 150u);
  EXPECT_TRUE(read(blob, 3, 5).empty());
}

TEST(BookOrbitStats, DropFirstAndEmpty) {
  std::string blob;
  ASSERT_TRUE(append(blob, {ev(1799990000, 5, 1), ev(1799990010, 5, 2), ev(1799990020, 5, 3)}, kNow));
  dropFirst(blob, 2);
  ASSERT_EQ(count(blob), 1u);
  EXPECT_EQ(read(blob, 0, 1)[0].bp, 3u);
  dropFirst(blob, 5);
  EXPECT_TRUE(blob.empty());
  ASSERT_TRUE(append(blob, {}, kNow));
  EXPECT_TRUE(blob.empty());
}

TEST(BookOrbitStats, CapDropsTheOldest) {
  std::string blob;
  std::vector<Event> batch;
  for (size_t i = 0; i < kMaxQueued + 25; ++i) batch.push_back(ev(1799000000 + static_cast<uint32_t>(i) * 3, 5, 1));
  ASSERT_TRUE(append(blob, batch, kNow));
  EXPECT_EQ(count(blob), kMaxQueued);
  EXPECT_EQ(read(blob, 0, 1)[0].start, 1799000000u + 25u * 3u);  // the first 25 were dropped
}

TEST(BookOrbitStats, ForeignOrTornBlobIsRejected) {
  std::string foreign = "JUNKJUNKJUNK";
  EXPECT_FALSE(append(foreign, {ev(1799990000, 5, 1)}, kNow));
  EXPECT_EQ(foreign, "JUNKJUNKJUNK");
  EXPECT_EQ(count(foreign), 0u);
  std::string torn;
  ASSERT_TRUE(append(torn, {ev(1799990000, 5, 1)}, kNow));
  torn.pop_back();
  EXPECT_FALSE(append(torn, {ev(1799990010, 5, 1)}, kNow));
  EXPECT_EQ(count(torn), 0u);
}

TEST(BookOrbitStats, DateTimeFormat) {
  EXPECT_EQ(formatDateTime(0), "1970-01-01 00:00:00");
  EXPECT_EQ(formatDateTime(951782400), "2000-02-29 00:00:00");
  EXPECT_EQ(formatDateTime(1800000000), "2027-01-15 08:00:00");
  EXPECT_EQ(formatDateTime(1735689599), "2024-12-31 23:59:59");
}

TEST(BookOrbitStats, PageStatsBody) {
  const std::string hash = "0123456789abcdef0123456789abcdef";
  const std::string body = buildPageStatsBody("inkopt-aabbccddeeff", "Xteink \"X4\"", kNow, hash,
                                              {ev(1799990000, 12, 100), ev(1799990012, 20, 150)});
  EXPECT_EQ(body,
            "{\"deviceId\":\"inkopt-aabbccddeeff\",\"deviceModel\":\"Xteink \\\"X4\\\"\","
            "\"pluginVersion\":\"inkoptimum-bo-1\",\"deviceTime\":\"2027-01-15 08:00:00\","
            "\"books\":[{\"hash\":\"0123456789abcdef0123456789abcdef\",\"events\":["
            "{\"page\":100,\"startTime\":1799990000,\"durationSeconds\":12,\"totalPages\":10000},"
            "{\"page\":150,\"startTime\":1799990012,\"durationSeconds\":20,\"totalPages\":10000}]}]}");
  EXPECT_LE(std::string(kPluginVersion).size(), kMaxPluginVersion);
  EXPECT_EQ(buildPageStatsBody("d", "m", kNow, "nothex", {ev(1799990000, 12, 1)}), "");
  EXPECT_EQ(buildPageStatsBody("d", "m", kNow, hash, {}), "");
  EXPECT_EQ(buildPageStatsBody("", "m", kNow, hash, {ev(1799990000, 12, 1)}), "");
}

TEST(BookOrbitStats, SweepBody) {
  EXPECT_EQ(buildSweepBody("dev", "X3", kNow, 1, 42, 0),
            "{\"deviceId\":\"dev\",\"deviceModel\":\"X3\",\"pluginVersion\":\"inkoptimum-bo-1\","
            "\"deviceTime\":\"2027-01-15 08:00:00\",\"booksMatched\":1,\"pageStatsUploaded\":42,"
            "\"annotationsUpserted\":0}");
  EXPECT_EQ(buildSweepBody("dev", "X3", 0, 0, 0, 0).find("deviceTime"), std::string::npos);
}

TEST(BookOrbitStats, JsonEscape) {
  EXPECT_EQ(jsonEscape("a\"b\\c\n"), "a\\\"b\\\\c\\u000a");
}
