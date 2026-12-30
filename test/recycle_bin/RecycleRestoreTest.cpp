#include <gtest/gtest.h>

#include <map>

#include "util/RecycleRestore.h"

namespace {

// Paths of a card: true for a folder.
struct FakeFs {
  std::map<std::string, bool> items;
  std::string refused;  // a source that cannot be moved

  bool isDirectory(const std::string& path) const {
    const auto found = items.find(path);
    return found != items.end() && found->second;
  }
  std::vector<std::pair<std::string, bool>> list(const std::string& folder) const {
    std::vector<std::pair<std::string, bool>> entries;
    const std::string prefix = folder + "/";
    for (const auto& [path, directory] : items) {
      if (path.rfind(prefix, 0) == 0 && path.find('/', prefix.size()) == std::string::npos) {
        entries.emplace_back(path.substr(prefix.size()), directory);
      }
    }
    return entries;
  }
  bool move(const std::string& source, std::string target, const bool directory) {
    if (source == refused) return false;
    const std::string wanted = target;
    for (unsigned n = 2; items.count(target); ++n) target = RecycleBin::numbered(wanted, n, directory);
    std::map<std::string, bool> moved;
    for (auto it = items.begin(); it != items.end();) {
      if (it->first == source || it->first.rfind(source + "/", 0) == 0) {
        moved[target + it->first.substr(source.size())] = it->second;
        it = items.erase(it);
      } else {
        ++it;
      }
    }
    items.insert(moved.begin(), moved.end());
    return true;
  }
  bool removeIfEmpty(const std::string& folder) {
    if (!isDirectory(folder) || !list(folder).empty()) return false;
    items.erase(folder);
    return true;
  }
};

}  // namespace

TEST(RecycleRestore, AFolderGoesIntoTheOneOfItsName) {
  FakeFs fs;
  fs.items = {{"/Books", true},       {"/Books/kept.epub", false},       {"/Books/a.epub", false},
              {"/trash", true},       {"/trash/Books", true},            {"/trash/Books/a.epub", false},
              {"/trash/Books/S", true}, {"/trash/Books/S/b.epub", false}};
  EXPECT_TRUE(RecycleBin::mergeFolder(fs, "/trash/Books", "/Books"));
  const std::map<std::string, bool> expected = {{"/Books", true},   {"/Books/kept.epub", false}, {"/Books/a.epub", false},
                                                {"/Books/a (2).epub", false}, {"/Books/S", true},
                                                {"/Books/S/b.epub", false},   {"/trash", true}};
  EXPECT_EQ(fs.items, expected);
}

TEST(RecycleRestore, WhatCannotBeMovedStaysInTheBin) {
  FakeFs fs;
  fs.items = {{"/Books", true}, {"/trash/Books", true}, {"/trash/Books/a.epub", false}, {"/trash/Books/b.epub", false}};
  fs.refused = "/trash/Books/a.epub";
  EXPECT_FALSE(RecycleBin::mergeFolder(fs, "/trash/Books", "/Books"));
  EXPECT_TRUE(fs.items.count("/trash/Books/a.epub"));
  EXPECT_TRUE(fs.items.count("/trash/Books"));
  EXPECT_TRUE(fs.items.count("/Books/b.epub"));
}

TEST(RecycleRestore, RemovesTheEmptiedWayButNotTheBin) {
  FakeFs fs;
  fs.items = {{"/trash", true}, {"/trash/A", true}, {"/trash/A/B", true}, {"/trash/C", true}, {"/trash/C/x", false}};
  RecycleBin::removeEmptyParents(fs, "/trash/A/B/book.epub");
  EXPECT_EQ(fs.items.count("/trash/A"), 0u);
  EXPECT_EQ(fs.items.count("/trash"), 1u);
  RecycleBin::removeEmptyParents(fs, "/trash/C/y");
  EXPECT_EQ(fs.items.count("/trash/C"), 1u);
}
