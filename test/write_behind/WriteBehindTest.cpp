#include <gtest/gtest.h>

#include <functional>
#include <string>

#include "WriteBehind.h"

namespace {
struct Disk {
  std::string bytes;
  int calls = 0;
  size_t failAfter = SIZE_MAX;  // total bytes accepted before a short write
  size_t operator()(const uint8_t* p, size_t n) {
    ++calls;
    if (bytes.size() + n > failAfter) {
      const size_t room = failAfter > bytes.size() ? failAfter - bytes.size() : 0;
      bytes.append(reinterpret_cast<const char*>(p), room);
      return room;
    }
    bytes.append(reinterpret_cast<const char*>(p), n);
    return n;
  }
};
}  // namespace

TEST(WriteBehind, CoalescesSmallWritesIntoBlocks) {
  Disk d;
  WriteBehind w;
  ASSERT_TRUE(w.begin(16));
  for (int i = 0; i < 40; ++i) {
    const uint8_t b = static_cast<uint8_t>('a' + i % 26);
    ASSERT_EQ(w.write(&b, 1, std::ref(d)), 1u);
  }
  EXPECT_TRUE(w.drain(std::ref(d)));
  EXPECT_EQ(d.bytes.size(), 40u);
  EXPECT_LE(d.calls, 3);  // 16 + 16 + 8
  EXPECT_EQ(d.bytes[0], 'a');
  EXPECT_EQ(d.bytes[39], static_cast<char>('a' + 39 % 26));
}

TEST(WriteBehind, LargeWriteKeepsOrderBehindPending) {
  Disk d;
  WriteBehind w;
  ASSERT_TRUE(w.begin(8));
  w.write(reinterpret_cast<const uint8_t*>("ab"), 2, std::ref(d));
  const std::string big(20, 'X');
  EXPECT_EQ(w.write(reinterpret_cast<const uint8_t*>(big.data()), big.size(), std::ref(d)), big.size());
  w.write(reinterpret_cast<const uint8_t*>("cd"), 2, std::ref(d));
  EXPECT_TRUE(w.drain(std::ref(d)));
  EXPECT_EQ(d.bytes, "ab" + big + "cd");
  EXPECT_EQ(w.pending(), 0u);
}

TEST(WriteBehind, PendingCountsTowardPosition) {
  Disk d;
  WriteBehind w;
  ASSERT_TRUE(w.begin(32));
  w.write(reinterpret_cast<const uint8_t*>("hello"), 5, std::ref(d));
  EXPECT_EQ(d.bytes.size(), 0u);
  EXPECT_EQ(w.pending(), 5u);  // HalFile::position() = card position + pending()
}

TEST(WriteBehind, ShortWriteFailsForGood) {
  Disk d;
  d.failAfter = 10;
  WriteBehind w;
  ASSERT_TRUE(w.begin(8));
  const std::string s(6, 'z');
  EXPECT_EQ(w.write(reinterpret_cast<const uint8_t*>(s.data()), 6, std::ref(d)), 6u);
  EXPECT_EQ(w.write(reinterpret_cast<const uint8_t*>(s.data()), 6, std::ref(d)), 6u);  // drains 6, buffers 6
  EXPECT_EQ(w.write(reinterpret_cast<const uint8_t*>(s.data()), 6, std::ref(d)), 0u);  // drain of 6 overruns the card
  EXPECT_TRUE(w.failed());
  EXPECT_EQ(w.write(reinterpret_cast<const uint8_t*>(s.data()), 1, std::ref(d)), 0u);
  EXPECT_FALSE(w.drain(std::ref(d)));
  EXPECT_FALSE(w.end());
}

TEST(WriteBehind, EndReportsCleanOnlyWhenDrained) {
  Disk d;
  WriteBehind w;
  ASSERT_TRUE(w.begin(8));
  w.write(reinterpret_cast<const uint8_t*>("x"), 1, std::ref(d));
  EXPECT_TRUE(w.drain(std::ref(d)));
  EXPECT_TRUE(w.end());
  EXPECT_FALSE(w.active());
}
