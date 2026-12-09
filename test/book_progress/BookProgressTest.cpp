#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "BookProgress.h"

using namespace bookprogress;

TEST(BookProgress, SizePrefixIsBigEndian) {
  uint8_t p[8];
  sizePrefix(0x0102030405060708ULL, p);
  const uint8_t want[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  for (int i = 0; i < 8; ++i) EXPECT_EQ(p[i], want[i]);
  sizePrefix(70000, p);
  EXPECT_EQ(p[5], 0x01);
  EXPECT_EQ(p[6], 0x11);
  EXPECT_EQ(p[7], 0x70);
}

// Digests were produced with Python: hashlib.sha256(size.to_bytes(8,"big") + data[:65536]) for
// data[i] = (i*7+3) & 255; the book id is the first 16 bytes in hex.
TEST(BookProgress, BookIdFromDigestMatchesPythonVectors) {
  struct V {
    size_t size;
    uint8_t digest[32];
    const char* id;
  };
  const V vectors[] = {
      {0, {0xaf, 0x55, 0x70, 0xf5, 0xa1, 0x81, 0x0b, 0x7a, 0xf7, 0x8c, 0xaf, 0x4b, 0xc7, 0x0a, 0x66, 0x0f, 0x0d, 0xf5, 0x1e, 0x42, 0xba, 0xf9, 0x1d, 0x4d, 0xe5, 0xb2, 0x32, 0x8d, 0xe0, 0xe8, 0x3d, 0xfc}, "af5570f5a1810b7af78caf4bc70a660f"},
      {1000, {0x16, 0x37, 0x91, 0x6c, 0x0e, 0x5d, 0xa4, 0x3b, 0x5b, 0x3f, 0xc1, 0x8f, 0x1d, 0x18, 0x8e, 0x97, 0xcc, 0x53, 0xcd, 0x9e, 0xb9, 0x6e, 0xf1, 0xa1, 0xfb, 0x05, 0x71, 0x6e, 0xbe, 0x1c, 0xed, 0x1d}, "1637916c0e5da43b5b3fc18f1d188e97"},
      {65536, {0xec, 0xd1, 0x8b, 0xa6, 0x87, 0xb6, 0x43, 0x00, 0xd9, 0xd0, 0xd0, 0x7d, 0x86, 0x12, 0x08, 0xff, 0x42, 0x36, 0xa0, 0xe1, 0x72, 0xdf, 0x84, 0xbc, 0xf2, 0x0e, 0x0a, 0x9a, 0xd7, 0x53, 0xf4, 0xe0}, "ecd18ba687b64300d9d0d07d861208ff"},
      {70000, {0x10, 0xce, 0xa9, 0xc1, 0x72, 0xe4, 0xfd, 0xda, 0xe9, 0xb9, 0xd6, 0x15, 0x61, 0xb8, 0xc0, 0x87, 0xdd, 0x66, 0x77, 0xfc, 0x7f, 0x62, 0xdf, 0x82, 0x8c, 0x24, 0x61, 0x4f, 0x98, 0xfe, 0x98, 0x5e}, "10cea9c172e4fddae9b9d61561b8c087"},
  };
  for (const auto& v : vectors) EXPECT_EQ(bookIdFromDigest(v.digest), v.id) << v.size;
}

TEST(BookProgress, ValidBookId) {
  EXPECT_TRUE(validBookId("af5570f5a1810b7af78caf4bc70a660f"));
  EXPECT_TRUE(validBookId("AF5570F5A1810B7AF78CAF4BC70A660F"));
  EXPECT_FALSE(validBookId(""));
  EXPECT_FALSE(validBookId("af55"));
  EXPECT_FALSE(validBookId("zf5570f5a1810b7af78caf4bc70a660f"));
}

TEST(BookProgress, Round1) {
  EXPECT_FLOAT_EQ(round1(40.04f), 40.0f);
  EXPECT_FLOAT_EQ(round1(40.06f), 40.1f);
  EXPECT_FLOAT_EQ(round1(0.0f), 0.0f);
}

namespace {
// Three spine items: 100, 300 (empty-looking gap handled below), 600 bytes.
const std::vector<size_t> kCum = {100, 400, 1000};
size_t cum(int i) { return kCum[static_cast<size_t>(i)]; }
}  // namespace

TEST(BookProgress, LocatePicksSpineAndShare) {
  Spot s = locate(3, 1000, 0.0f, cum);
  EXPECT_EQ(s.spine, 0);
  EXPECT_NEAR(s.inSpine, 0.0f, 1e-6);
  s = locate(3, 1000, 25.0f, cum);  // 250 bytes: inside item 1 (100..400)
  EXPECT_EQ(s.spine, 1);
  EXPECT_NEAR(s.inSpine, 0.5f, 1e-4);
  s = locate(3, 1000, 40.0f, cum);  // exactly on the boundary: start of item 2
  EXPECT_EQ(s.spine, 2);
  EXPECT_NEAR(s.inSpine, 0.0f, 1e-4);
  s = locate(3, 1000, 100.0f, cum);
  EXPECT_EQ(s.spine, 2);
  EXPECT_NEAR(s.inSpine, 1.0f, 1e-6);
  s = locate(3, 1000, 250.0f, cum);  // clamped
  EXPECT_EQ(s.spine, 2);
  EXPECT_NEAR(s.inSpine, 1.0f, 1e-6);
}

TEST(BookProgress, LocateSkipsEmptySpineItems) {
  const std::vector<size_t> c = {0, 0, 500, 500, 1000};  // items 0,1,3 are empty
  auto f = [&](int i) { return c[static_cast<size_t>(i)]; };
  Spot s = locate(5, 1000, 0.0f, f);
  EXPECT_EQ(s.spine, 2);
  s = locate(5, 1000, 75.0f, f);
  EXPECT_EQ(s.spine, 4);
  EXPECT_NEAR(s.inSpine, 0.5f, 1e-4);
  EXPECT_EQ(locate(0, 1000, 10.0f, f).spine, 0);
  EXPECT_EQ(locate(5, 0, 10.0f, f).spine, 0);
}

TEST(BookProgress, PercentAtIsInverseOfLocate) {
  for (float pct : {0.0f, 3.3f, 10.0f, 25.0f, 40.0f, 77.7f, 99.9f}) {
    const Spot s = locate(3, 1000, pct, cum);
    EXPECT_NEAR(percentAt(s.spine, s.inSpine, 1000, cum), pct, 0.01f) << pct;
  }
  // Same formula as Epub::calculateProgress: (prev + inSpine*cur) / total.
  EXPECT_NEAR(percentAt(1, 0.2f, 1000, cum), (100 + 0.2f * 300) / 1000.0f * 100.0f, 1e-4);
}

TEST(BookProgress, PendingRecordRoundTripAndValidation) {
  uint8_t b[kPendingBytes];
  encodePending(7, 0.25f, b);
  int spine = 0;
  float in = 0;
  ASSERT_TRUE(decodePending(b, sizeof(b), spine, in));
  EXPECT_EQ(spine, 7);
  EXPECT_NEAR(in, 0.25f, 1e-4);
  encodePending(2, 5.0f, b);  // clamped
  ASSERT_TRUE(decodePending(b, sizeof(b), spine, in));
  EXPECT_NEAR(in, 1.0f, 1e-6);
  EXPECT_FALSE(decodePending(b, 3, spine, in));
  const uint8_t bad[4] = {0, 0, 0xFF, 0xFF};
  EXPECT_FALSE(decodePending(bad, 4, spine, in));
  // Same input twice gives the same bytes (idempotent POST).
  uint8_t c[kPendingBytes], d[kPendingBytes];
  encodePending(3, 0.4f, c);
  encodePending(3, 0.4f, d);
  EXPECT_EQ(memcmp(c, d, 4), 0);
}
