#include "LegacyDataDir.h"

#include <HalStorage.h>
#include <Logging.h>

#include <string>
#include <vector>

namespace {

constexpr char TAG[] = "MIG";
bool g_migrated = false;

void migrateOne(const char* legacy, const char* current) {
  if (!Storage.exists(legacy)) return;
  g_migrated = true;
  if (!Storage.exists(current)) {
    if (Storage.rename(legacy, current)) {
      LOG_INF(TAG, "%s -> %s", legacy, current);
    } else {
      LOG_ERR(TAG, "could not rename %s to %s", legacy, current);
    }
    return;
  }
  // Both exist: move over what the new folder lacks (one level; names collected first, the directory is not modified
  // while it is read).
  std::vector<std::string> names;
  {
    HalFile dir = Storage.open(legacy);
    if (!dir || !dir.isDirectory()) return;
    char name[256];
    for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      entry.getName(name, sizeof(name));
      names.emplace_back(name);
    }
  }
  for (const std::string& name : names) {
    const std::string from = std::string(legacy) + "/" + name;
    const std::string to = std::string(current) + "/" + name;
    if (!Storage.exists(to.c_str()) && !Storage.rename(from.c_str(), to.c_str())) {
      LOG_ERR(TAG, "could not move %s", from.c_str());
    }
  }
  Storage.rmdir(legacy);  // only succeeds when it is empty now
}

}  // namespace

namespace LegacyDataDir {

void migrate() {
  migrateOne("/.inkmod", "/.inkopt");
  migrateOne("/.inkmod-stats-backup", "/.inkopt-stats-backup");
}

bool migratedThisBoot() { return g_migrated; }

}  // namespace LegacyDataDir
