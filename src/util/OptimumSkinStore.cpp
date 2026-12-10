#include "OptimumSkinStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

#include "InkOptimumSettings.h"
#include "components/themes/optimum/OptimumTheme.h"

namespace {
constexpr size_t kMaxSkins = 16;
constexpr size_t kMaxFileBytes = 2048;  // a skin is a handful of numbers

std::string pathFor(const char* name) { return std::string(OptimumSkinStore::kDir) + "/" + name + ".json"; }

// Name the active skin was loaded for; "\x01" means "never applied yet".
std::string appliedName = "\x01";
}  // namespace

namespace OptimumSkinStore {

std::vector<std::string> scan() {
  std::vector<std::string> names;
  if (!Storage.ready()) return names;
  HalFile dir = Storage.open(kDir);
  if (!dir || !dir.isDirectory()) return names;
  for (HalFile entry = dir.openNextFile(); entry && names.size() < kMaxSkins; entry = dir.openNextFile()) {
    if (entry.isDirectory()) continue;
    char fileName[48];
    if (entry.getName(fileName, sizeof(fileName)) == 0) continue;
    const size_t len = strlen(fileName);
    if (len < 6 || strcmp(fileName + len - 5, ".json") != 0) continue;
    const std::string stem(fileName, len - 5);
    if (!optimum_skin::validName(stem.c_str())) continue;
    names.push_back(stem);
  }
  std::sort(names.begin(), names.end());
  return names;
}

bool load(const char* name, optimum_skin::Params& out) {
  if (!optimum_skin::validName(name) || !Storage.ready()) return false;
  const std::string path = pathFor(name);
  if (!Storage.exists(path.c_str())) return false;
  char buffer[kMaxFileBytes + 1];
  const size_t got = Storage.readFileToBuffer(path.c_str(), buffer, sizeof(buffer), kMaxFileBytes);
  if (got == 0) return false;
  buffer[got] = '\0';

  JsonDocument doc;
  if (deserializeJson(doc, buffer)) {
    LOG_ERR("SKIN", "Invalid JSON in %s", path.c_str());
    return false;
  }
  optimum_skin::Params p;  // start from the built-in look: missing keys keep their defaults
  p.columns = doc["columns"] | p.columns;
  p.columnGap = doc["columnGap"] | p.columnGap;
  p.rowSpacing = doc["rowSpacing"] | p.rowSpacing;
  p.maxCellHeight = doc["maxCellHeight"] | p.maxCellHeight;
  p.cornerRadius = doc["cornerRadius"] | p.cornerRadius;
  p.innerPadding = doc["innerPadding"] | p.innerPadding;
  p.selectedBorder = doc["selectedBorder"] | p.selectedBorder;
  p.iconSize = doc["iconSize"] | p.iconSize;
  p.labelSize = optimum_skin::parseLabelSize(doc["labelSize"] | static_cast<const char*>(nullptr), p.labelSize);
  out = optimum_skin::sanitize(p);
  return true;
}

void applyFromSettings() {
  const char* wanted = SETTINGS.optimumSkin;
  if (appliedName == wanted) return;
  optimum_skin::Params p;  // defaults = the built-in Optimum look
  if (wanted[0] != '\0' && !load(wanted, p)) {
    LOG_ERR("SKIN", "Skin '%s' not available, using the built-in look", wanted);
    p = optimum_skin::Params();
  }
  OptimumMetrics::skin() = p;
  appliedName = wanted;
}

}  // namespace OptimumSkinStore
