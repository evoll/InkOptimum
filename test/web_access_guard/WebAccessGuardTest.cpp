#include <gtest/gtest.h>

#include "WebAccessGuard/WebAccessGuard.h"

using web_access::isSecretPath;

TEST(WebAccessGuard, BlocksCredentialFiles) {
  for (const char* p : {"/.inkopt/wifi.json", "/.inkopt/wifi.bin", "/.inkopt/wifi.bin.bak", "/.inkopt/koreader.json",
                        "/.inkopt/koreader.bin", "/.inkopt/kosync_ext", "/.inkopt/opds.json", "/.inkopt/companion-pairs.txt", "/.inkopt/opds/x.json",
                        "/.inkopt/settings.json", "/.inkopt/inkopt-settings.json", "/.inkopt/lcp_device.json",
                        "/.inkopt/lcp_passphrases.json"}) {
    EXPECT_TRUE(isSecretPath(p)) << p;
  }
}

TEST(WebAccessGuard, CaseAndSeparatorVariantsAreBlocked) {
  EXPECT_TRUE(isSecretPath("/.INKOPT/WIFI.JSON"));
  EXPECT_TRUE(isSecretPath("\\.inkopt\\wifi.json"));
  EXPECT_TRUE(isSecretPath("//.inkopt//wifi.json"));
  EXPECT_TRUE(isSecretPath("/./.inkopt/./wifi.json"));
}

TEST(WebAccessGuard, TraversalIsResolved) {
  EXPECT_TRUE(isSecretPath("/books/../.inkopt/wifi.json"));
  EXPECT_TRUE(isSecretPath("/a/b/../../.inkopt/koreader.json"));
}

TEST(WebAccessGuard, TrailingDotsAndShortNamesAreBlocked) {
  EXPECT_TRUE(isSecretPath("/.inkopt./wifi.json"));
  EXPECT_TRUE(isSecretPath("/.inkopt/wifi.json."));
  EXPECT_TRUE(isSecretPath("/.inkopt/wifi.json "));
  EXPECT_TRUE(isSecretPath("/.inkopt/WIFI~1.JSO"));
}

TEST(WebAccessGuard, OrdinaryPathsAreNotSecret) {
  for (const char* p : {"/", "/books/wifi.epub", "/books/.inkopt/readme.txt/../x", "/.inkopt", "/.inkopt/bookmarks/a.bin",
                        "/.inkopt/recent.json", "/.dictionaries/x.ifo", "/Wifi guide.pdf", "/.inkoptx/wifi.json"}) {
    EXPECT_FALSE(isSecretPath(p)) << p;
  }
}
