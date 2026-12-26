#include <FileReplace.h>
#include <SafeWrite.h>
#include <gtest/gtest.h>

#include <map>
#include <string>

namespace {
struct FakeFs {
  std::map<std::string, std::string> files;
  std::string failRenameTo;  // a rename whose target is this path fails
  bool exists(const char* p) { return files.count(p) != 0; }
  bool remove(const char* p) { return files.erase(p) != 0; }
  bool rename(const char* a, const char* b) {
    if (failRenameTo == b || !files.count(a)) return false;
    files[b] = files[a];
    files.erase(a);
    return true;
  }
};
}  // namespace

TEST(FileReplace, NoExistingFileJustRenames) {
  FakeFs fs;
  fs.files["/a.tmp"] = "new";
  EXPECT_TRUE(FileReplace::replace(fs, "/a.tmp", "/a"));
  EXPECT_EQ(fs.files["/a"], "new");
  EXPECT_FALSE(fs.exists("/a.tmp"));
}

TEST(FileReplace, ReplacesAndDropsBackup) {
  FakeFs fs;
  fs.files["/a"] = "old";
  fs.files["/a.tmp"] = "new";
  EXPECT_TRUE(FileReplace::replace(fs, "/a.tmp", "/a"));
  EXPECT_EQ(fs.files["/a"], "new");
  EXPECT_FALSE(fs.exists("/a.old"));
  EXPECT_FALSE(fs.exists("/a.tmp"));
}

TEST(FileReplace, FailedInstallKeepsOldContent) {
  struct OneShot : FakeFs {
    int calls = 0;
    bool rename(const char* a, const char* b) {
      if (++calls == 2) return false;  // tmp -> dest fails, the restore (call 3) works
      return FakeFs::rename(a, b);
    }
  } fs;
  fs.files["/a"] = "old";
  fs.files["/a.tmp"] = "new";
  EXPECT_FALSE(FileReplace::replace(fs, "/a.tmp", "/a"));
  EXPECT_EQ(fs.files["/a"], "old");
  EXPECT_EQ(fs.files["/a.tmp"], "new");
}

TEST(FileReplace, BackupRenameFailureLeavesEverythingAsIs) {
  FakeFs fs;
  fs.files["/a"] = "old";
  fs.files["/a.tmp"] = "new";
  fs.failRenameTo = "/a.old";
  EXPECT_FALSE(FileReplace::replace(fs, "/a.tmp", "/a"));
  EXPECT_EQ(fs.files["/a"], "old");
}

TEST(FileReplace, MissingTempFails) {
  FakeFs fs;
  fs.files["/a"] = "old";
  EXPECT_FALSE(FileReplace::replace(fs, "/a.tmp", "/a"));
  EXPECT_EQ(fs.files["/a"], "old");
}

namespace {
struct FakeFile {
  FakeFs* fs = nullptr;
  std::string path;
  size_t write(const uint8_t* data, size_t len) {
    fs->files[path].append(reinterpret_cast<const char*>(data), len);
    return len;
  }
  bool close() { return true; }
};
struct WritableFs : FakeFs {
  bool openFileForWrite(const char*, const std::string& path, FakeFile& file) {
    files[path].clear();
    file.fs = this;
    file.path = path;
    return true;
  }
};
}  // namespace

TEST(SafeWrite, ReplacesTheContent) {
  WritableFs fs;
  fs.files["/p"] = "old";
  const uint8_t data[] = {'n', 'e', 'w'};
  EXPECT_TRUE(safewrite::write<FakeFile>(fs, "T", "/p", data, sizeof(data)));
  EXPECT_EQ(fs.files["/p"], "new");
  EXPECT_EQ(fs.files.size(), 1u);
}

TEST(SafeWrite, IncompleteWriteKeepsTheOldFile) {
  WritableFs fs;
  fs.files["/p"] = "old";
  EXPECT_FALSE(safewrite::writeWith<FakeFile>(fs, "T", "/p", [](FakeFile&) { return false; }));
  EXPECT_EQ(fs.files["/p"], "old");
  EXPECT_EQ(fs.files.size(), 1u);
}

TEST(SafeWrite, RecoversTheBackupLeftByAPowerCut) {
  WritableFs fs;
  fs.files["/p.old"] = "old";
  safewrite::recover(fs, "/p");
  EXPECT_EQ(fs.files["/p"], "old");
  EXPECT_FALSE(fs.exists("/p.old"));
}
