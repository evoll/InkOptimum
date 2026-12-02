#include <ReaderTimings.h>
#include "DiagnosticManager.h"

#include <ArduinoJson.h>
#include <BoardConfig.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <MemoryBudget.h>
#include <esp_system.h>
#include <stdarg.h>

#include <string>
#include <vector>

#include "AppVersion.h"

DiagnosticManager& DiagnosticManager::instance() {
  static DiagnosticManager mgr;
  return mgr;
}

void DiagnosticManager::begin() {
  if (loaded_) return;
  loaded_ = true;
  if (!Storage.ready()) return;
  char buf[16] = {};
  if (Storage.readFileToBuffer(CFG_PATH, buf, sizeof(buf)) > 0) {
    flags_ = static_cast<uint8_t>(strtoul(buf, nullptr, 10));
  }
}

void DiagnosticManager::save() {
  if (!Storage.ready()) return;
  Storage.ensureDirectoryExists("/.inkopt");
  Storage.writeFile(CFG_PATH, String(flags_));
}

void DiagnosticManager::setFlag(Flag f, bool on) {
  begin();
  const uint8_t bit = static_cast<uint8_t>(f);
  if (f != Developer && on) flags_ |= static_cast<uint8_t>(Developer);
  if (on) flags_ |= bit; else flags_ &= static_cast<uint8_t>(~bit);
  if (f == Developer && !on) flags_ = 0;
  save();
}

void DiagnosticManager::rotateIfNeeded() {
  if (!Storage.exists(LOG_PATH)) return;
  HalFile f;
  if (!Storage.openFileForRead("DIAG", LOG_PATH, f)) return;
  const uint64_t size = f.fileSize64();
  f.close();
  if (size < MAX_LOG_BYTES) return;
  Storage.remove(OLD_LOG_PATH);
  Storage.rename(LOG_PATH, OLD_LOG_PATH);
}

void DiagnosticManager::append(const String& line) {
  if (!developerMode() || !Storage.ready()) return;
  Storage.ensureDirectoryExists("/diagnostics");
  rotateIfNeeded();
  String existing;
  if (Storage.exists(LOG_PATH)) existing = Storage.readFile(LOG_PATH);
  existing += line;
  existing += '\n';
  Storage.writeFile(LOG_PATH, existing);
}

void DiagnosticManager::log(const char* category, const char* message) {
  begin();
  if (!developerMode()) return;
  char prefix[64];
  snprintf(prefix, sizeof(prefix), "[%lu] [%s] ", millis(), category ? category : "DIAG");
  append(String(prefix) + (message ? message : ""));
}

void DiagnosticManager::logf(const char* category, const char* format, ...) {
  begin();
  if (!developerMode()) return;
  char msg[224];
  va_list ap;
  va_start(ap, format);
  vsnprintf(msg, sizeof(msg), format, ap);
  va_end(ap);
  log(category, msg);
}

bool DiagnosticManager::snapshot(const char* activity, const char* book) {
  begin();
  if (!developerMode()) return false;
  const auto mem = MemoryBudget::snapshot();
  logf("SNAP", "fw=%s activity=%s heap=%u largest=%u battery=%u%% reset=%d book=%s",
       INKOPTIMUM_VERSION, activity ? activity : "-", static_cast<unsigned>(mem.freeHeap),
       static_cast<unsigned>(mem.maxAllocHeap), static_cast<unsigned>(powerManager.getBatteryPercentage()),
       static_cast<int>(esp_reset_reason()), book ? book : "-");
  return true;
}

bool DiagnosticManager::createReport() {
  begin();
  if (!Storage.ready()) return false;
  const String report = buildReport();
  Storage.ensureDirectoryExists("/diagnostics");
  return Storage.writeFile(REPORT_PATH, report);
}

bool DiagnosticManager::isSecretKey(const char* key) {
  if (!key) return false;
  const std::string k(key);
  for (const char* part : {"pass", "Pass", "token", "Token", "secret", "Secret", "hash", "Hash", "salt", "Salt", "Pin",
                           "credential", "Credential", "apiKey", "ApiKey"}) {
    if (k.find(part) != std::string::npos) return true;
  }
  return k == "pin" || (k.rfind("pin", 0) == 0 && k.size() > 3 && k[3] >= 'A' && k[3] <= 'Z');
}

bool DiagnosticManager::createSupportFile() {
  begin();
  if (!Storage.ready()) return false;
  const auto mem = MemoryBudget::snapshot();
  JsonDocument doc;
  doc["firmware"] = INKOPTIMUM_VERSION;
  doc["variant"] = INKOPTIMUM_FIRMWARE_VARIANT;
  doc["device"] = BoardConfig::isX4Pro() ? "X4 Pro" : BoardConfig::isX4Classic() ? "X4 Classic" : gpio.deviceIsX3() ? "X3" : "X4";
  doc["uptimeMs"] = millis();
  doc["resetReason"] = static_cast<int>(esp_reset_reason());
  doc["batteryPercent"] = powerManager.getBatteryPercentage();
  doc["freeHeap"] = mem.freeHeap;
  doc["largestFreeBlock"] = mem.maxAllocHeap;
  doc["sdTotalBytes"] = static_cast<uint64_t>(Storage.getCardTotalBytes());
  doc["crashReport"] = Storage.exists("/crash_report.txt");
  {
    // Reading-path timings of this session (ms unless noted): where a chapter open spends its time.
    auto& st = reader_timings::stats();
    JsonObject timings = doc["timings"].to<JsonObject>();
    const auto put = [&timings](const char* name, const reader_timings::Stat& stat) {
      if (stat.count == 0) return;
      JsonObject o = timings[name].to<JsonObject>();
      o["count"] = stat.count;
      o["last"] = stat.last;
      o["avg"] = stat.average();
      o["max"] = stat.max;
    };
    put("sectionBuild", st.sectionBuild);
    put("sectionPagesBuilt", st.sectionPages);  // pages per built section, not ms
    put("zipEntryLookup", st.zipEntryLookup);
    put("chapterOpenCold", st.chapterOpenCold);
    put("earlyFirstPage", st.earlyFirstPage);
    put("chapterOpenWarm", st.chapterOpenWarm);
  }
  JsonDocument settings;
  const String raw = Storage.readFile("/.inkopt/inkopt-settings.json");
  if (raw.length() > 0 && !deserializeJson(settings, raw.c_str())) {
    JsonObject root = settings.as<JsonObject>();
    std::vector<std::string> drop;
    for (JsonPair kv : root) {
      if (isSecretKey(kv.key().c_str())) drop.emplace_back(kv.key().c_str());
    }
    for (const auto& k : drop) root.remove(k.c_str());
    doc["settings"] = root;
  }
  String out;
  serializeJsonPretty(doc, out);
  Storage.ensureDirectoryExists("/diagnostics");
  return Storage.writeFile(SUPPORT_PATH, out);
}

String DiagnosticManager::buildReport() {
  begin();
  const auto mem = MemoryBudget::snapshot();
  String report;
  report.reserve(1400);
  report += "InkOptimum diagnostic report\n";
  report += "Firmware: "; report += INKOPTIMUM_VERSION; report += "\n";
  report += "Variant: "; report += INKOPTIMUM_FIRMWARE_VARIANT; report += "\n";
  report += "Uptime ms: "; report += String(millis()); report += "\n";
  report += "Reset reason: "; report += String(static_cast<int>(esp_reset_reason())); report += "\n";
  report += "Battery: "; report += String(powerManager.getBatteryPercentage()); report += "%\n";
  report += "Free heap: "; report += String(mem.freeHeap); report += "\n";
  report += "Largest free block: "; report += String(mem.maxAllocHeap); report += "\n";
  report += "SD total: "; report += String(static_cast<unsigned long long>(Storage.getCardTotalBytes())); report += "\n";
  report += "Developer flags: "; report += String(flags_); report += "\n";
  report += "Crash report: "; report += Storage.exists("/crash_report.txt") ? "yes\n" : "no\n";
  if (Storage.exists("/crash_report.txt")) {
    report += "\n--- crash_report.txt ---\n";
    report += Storage.readFile("/crash_report.txt");
  }
  return report;
}

void DiagnosticManager::clearFiles() {
  Storage.remove(LOG_PATH);
  Storage.remove(OLD_LOG_PATH);
  Storage.remove(REPORT_PATH);
  Storage.remove("/crash_report.txt");
}
