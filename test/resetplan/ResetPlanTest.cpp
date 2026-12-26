#include <gtest/gtest.h>

#include <set>
#include <string>

#include "ResetPlan.h"

using namespace resetplan;

namespace {
class MemFs : public Fs {
 public:
  std::set<std::string> files;
  std::set<std::string> dirs;
  std::set<std::string> stuck;  // removal fails

  bool exists(const char* p) override { return files.count(p) || dirs.count(p); }
  bool removeFile(const char* p) override {
    if (stuck.count(p)) return false;
    return files.erase(p) > 0;
  }
  bool removeDirRecursive(const char* p) override {
    if (stuck.count(p)) return false;
    const std::string prefix = std::string(p) + "/";
    for (auto it = files.begin(); it != files.end();) {
      it = it->rfind(prefix, 0) == 0 ? files.erase(it) : std::next(it);
    }
    return dirs.erase(p) > 0;
  }
};

MemFs makeCard() {
  MemFs fs;
  fs.dirs = {"/.inkopt", "/.crosspoint", "/.organizer", "/.inkoptimum", "/Books"};
  fs.files = {"/.inkopt/inkopt-settings.json", "/.inkopt/wifi.json",   "/.inkopt/recent.json",
              "/.inkopt/epub_123/cache.bin",   "/.inkopt/hyphenation/hyph-de.trie", "/.crosspoint/shelves.txt",
              "/.organizer/meta.json",         "/Books/novel.epub",     "/.inkoptimum/themes/a.json"};
  return fs;
}
}  // namespace

TEST(ResetPlan, SettingsLevelKeepsAccountsAndData) {
  MemFs fs = makeCard();
  const Result r = execute(fs, Level::Settings);
  EXPECT_EQ(r.failed, 0);
  EXPECT_FALSE(fs.files.count("/.inkopt/inkopt-settings.json"));
  EXPECT_TRUE(fs.files.count("/.inkopt/wifi.json"));
  EXPECT_TRUE(fs.files.count("/.inkopt/recent.json"));
  EXPECT_TRUE(fs.files.count("/.crosspoint/shelves.txt"));
}

TEST(ResetPlan, AccountsLevelIncludesSettings) {
  MemFs fs = makeCard();
  execute(fs, Level::Accounts);
  EXPECT_FALSE(fs.files.count("/.inkopt/inkopt-settings.json"));
  EXPECT_FALSE(fs.files.count("/.inkopt/wifi.json"));
  EXPECT_TRUE(fs.files.count("/.inkopt/recent.json"));
  EXPECT_TRUE(fs.files.count("/.inkopt/hyphenation/hyph-de.trie"));
}

TEST(ResetPlan, ReadingLevelKeepsDownloadedPacksAndSkins) {
  MemFs fs = makeCard();
  execute(fs, Level::Reading);
  EXPECT_FALSE(fs.files.count("/.inkopt/recent.json"));
  EXPECT_FALSE(fs.files.count("/.crosspoint/shelves.txt"));
  EXPECT_FALSE(fs.dirs.count("/.organizer"));
  EXPECT_TRUE(fs.files.count("/.inkopt/hyphenation/hyph-de.trie"));
  EXPECT_TRUE(fs.files.count("/.inkoptimum/themes/a.json"));
  EXPECT_TRUE(fs.files.count("/.inkopt/epub_123/cache.bin"));  // generic caches belong to the Full level
}

TEST(ResetPlan, FullLevelRemovesAppFoldersButNeverBooks) {
  MemFs fs = makeCard();
  const Result r = execute(fs, Level::Full);
  EXPECT_EQ(r.failed, 0);
  EXPECT_FALSE(fs.dirs.count("/.inkopt"));
  EXPECT_FALSE(fs.dirs.count("/.inkoptimum"));
  EXPECT_FALSE(fs.files.count("/.inkopt/epub_123/cache.bin"));
  EXPECT_TRUE(fs.dirs.count("/Books"));
  EXPECT_TRUE(fs.files.count("/Books/novel.epub"));
}

TEST(ResetPlan, MissingPathsAreNotFailuresAndFailuresAreCounted) {
  MemFs empty;
  EXPECT_EQ(execute(empty, Level::Full).failed, 0);
  EXPECT_EQ(execute(empty, Level::Full).removed, 0);

  MemFs fs = makeCard();
  fs.stuck.insert("/.inkopt/wifi.json");
  const Result r = execute(fs, Level::Accounts);
  EXPECT_EQ(r.failed, 1);
  EXPECT_TRUE(fs.files.count("/.inkopt/wifi.json"));
}

TEST(ResetPlan, SideFilesOfSafeWritesGoWithTheFile) {
  MemFs fs;
  fs.files = {"/.inkopt/wifi.json.old", "/.inkopt/wifi.json.tmp", "/.inkopt/state.json.old"};
  execute(fs, Level::Accounts);
  EXPECT_EQ(fs.files, std::set<std::string>{"/.inkopt/state.json.old"});  // state belongs to a higher level
}

TEST(ResetPlan, TargetsNeverTouchUserContent) {
  size_t n = 0;
  const Target* t = targets(n);
  for (size_t i = 0; i < n; ++i) {
    EXPECT_EQ(std::string(t[i].path).rfind("/.", 0), 0u) << t[i].path;  // only dot folders of the firmware
  }
}
