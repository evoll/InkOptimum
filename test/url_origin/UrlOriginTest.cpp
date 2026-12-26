#include <gtest/gtest.h>

#include "util/UrlUtils.h"

using UrlUtils::isCrossSiteOrigin;

TEST(UrlOrigin, SameSiteAndNonBrowsersPass) {
  EXPECT_FALSE(isCrossSiteOrigin("", "192.168.4.1"));
  EXPECT_FALSE(isCrossSiteOrigin("http://192.168.4.1", "192.168.4.1"));
  EXPECT_FALSE(isCrossSiteOrigin("http://InkOptimum.local:80", "inkoptimum.local:80"));
}

TEST(UrlOrigin, OtherSitesAreRefused) {
  EXPECT_TRUE(isCrossSiteOrigin("https://example.com", "192.168.4.1"));
  EXPECT_TRUE(isCrossSiteOrigin("null", "192.168.4.1"));
  EXPECT_TRUE(isCrossSiteOrigin("http://192.168.4.1.example.com", "192.168.4.1"));
}

TEST(UrlOrigin, WithoutHostOnlyPublicNamesAreRefused) {
  EXPECT_FALSE(isCrossSiteOrigin("http://192.168.0.7", nullptr));
  EXPECT_FALSE(isCrossSiteOrigin("http://inkoptimum.local", nullptr));
  EXPECT_TRUE(isCrossSiteOrigin("https://example.com", nullptr));
}
