#include <gtest/gtest.h>

#include "ReaderTimings.h"

using reader_timings::Stat;

TEST(ReaderTimings, StatTracksCountLastMaxAverage) {
  Stat s;
  EXPECT_EQ(s.average(), 0u);
  s.add(10);
  s.add(30);
  s.add(20);
  EXPECT_EQ(s.count, 3u);
  EXPECT_EQ(s.last, 20u);
  EXPECT_EQ(s.max, 30u);
  EXPECT_EQ(s.average(), 20u);
}

TEST(ReaderTimings, ScopedRecordsOnePerScope) {
  Stat s;
  {
    reader_timings::Scoped t(s);
  }
  {
    reader_timings::Scoped t(s);
  }
  EXPECT_EQ(s.count, 2u);
  EXPECT_LT(s.max, 1000u);
}

TEST(ReaderTimings, AverageDoesNotOverflowOn32Bits) {
  Stat s;
  for (int i = 0; i < 3; ++i) s.add(3000000000u);
  EXPECT_EQ(s.average(), 3000000000u);
}
