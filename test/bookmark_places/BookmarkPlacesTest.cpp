#include <gtest/gtest.h>

#include "BookmarkPlaces.h"

using namespace bookmarkplaces;

TEST(BookmarkPlaces, APlaceIsReplacedNotRepeated) {
  std::vector<Place> v;
  put(v, {1, 100, "a", "/x"});
  put(v, {1, 100, "b", "/y"});
  ASSERT_EQ(v.size(), 1u);
  EXPECT_EQ(v[0].id, "b");
  EXPECT_EQ(find(v, 1, 101), -1);
}

TEST(BookmarkPlaces, NearnessAndRetain) {
  EXPECT_TRUE(isNear(100, 129));
  EXPECT_FALSE(isNear(100, 130));
  std::vector<Place> v{{1, 1, "a", "/a"}, {2, 2, "b", "/b"}};
  retain(v, [](uint16_t spine, uint16_t) { return spine == 2; });
  ASSERT_EQ(v.size(), 1u);
  EXPECT_EQ(v[0].id, "b");
}

TEST(BookmarkPlaces, TheNumberOfPlacesIsBounded) {
  std::vector<Place> v;
  for (size_t i = 0; i < kMax + 5; ++i) put(v, {static_cast<uint16_t>(i), 0, "a", "/a"});
  EXPECT_EQ(v.size(), kMax);
}
