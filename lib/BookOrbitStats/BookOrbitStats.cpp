#include "BookOrbitStats.h"

#include <cstdio>
#include <cstring>

namespace bookorbitstats {

namespace {
constexpr char kMagic[kHeaderSize + 1] = "BOS1";

void put32(std::string& s, uint32_t v) {
  for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
}
void put16(std::string& s, uint16_t v) {
  s.push_back(static_cast<char>(v & 0xFF));
  s.push_back(static_cast<char>((v >> 8) & 0xFF));
}
uint32_t get32(const char* p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(static_cast<uint8_t>(p[i])) << (8 * i);
  return v;
}
uint16_t get16(const char* p) {
  return static_cast<uint16_t>(static_cast<uint8_t>(p[0]) | (static_cast<uint8_t>(p[1]) << 8));
}

bool wellFormed(const std::string& blob) {
  if (blob.empty()) return true;
  if (blob.size() < kHeaderSize || std::memcmp(blob.data(), kMagic, kHeaderSize) != 0) return false;
  return (blob.size() - kHeaderSize) % kRecordSize == 0;
}

std::string deviceHead(const std::string& deviceId, const std::string& deviceModel, int64_t now) {
  std::string s = "{\"deviceId\":\"" + jsonEscape(deviceId) + "\",\"deviceModel\":\"" + jsonEscape(deviceModel) +
                  "\",\"pluginVersion\":\"" + kPluginVersion + "\"";
  if (now > 0) s += ",\"deviceTime\":\"" + formatDateTime(now) + "\"";
  return s;
}
}  // namespace

bool valid(const Event& e, int64_t now) {
  if (e.start < kMinStart) return false;
  if (now > 0 && static_cast<int64_t>(e.start) > now + kMaxFutureSeconds) return false;
  if (e.secs < kMinSeconds || e.secs > kMaxSeconds) return false;
  return e.bp <= kScale;
}

bool append(std::string& blob, const std::vector<Event>& events, int64_t now) {
  if (!wellFormed(blob)) return false;
  std::string out = blob.empty() ? std::string(kMagic, kHeaderSize) : blob;
  for (const Event& e : events) {
    if (!valid(e, now)) continue;
    put32(out, e.start);
    put32(out, e.secs);
    put16(out, e.bp);
  }
  const size_t records = (out.size() - kHeaderSize) / kRecordSize;
  if (records > kMaxQueued) out.erase(kHeaderSize, (records - kMaxQueued) * kRecordSize);
  if (out.size() == kHeaderSize) out.clear();
  blob = std::move(out);
  return true;
}

size_t count(const std::string& blob) {
  if (blob.empty() || !wellFormed(blob)) return 0;
  return (blob.size() - kHeaderSize) / kRecordSize;
}

std::vector<Event> read(const std::string& blob, size_t first, size_t max) {
  std::vector<Event> out;
  const size_t n = count(blob);
  for (size_t i = first; i < n && out.size() < max; ++i) {
    const char* p = blob.data() + kHeaderSize + i * kRecordSize;
    Event e;
    e.start = get32(p);
    e.secs = get32(p + 4);
    e.bp = get16(p + 8);
    out.push_back(e);
  }
  return out;
}

void dropFirst(std::string& blob, size_t n) {
  const size_t total = count(blob);
  if (total == 0) return;
  if (n >= total) {
    blob.clear();
    return;
  }
  blob.erase(kHeaderSize, n * kRecordSize);
}

std::string formatDateTime(int64_t epoch) {
  if (epoch < 0) epoch = 0;
  const int64_t days = epoch / 86400;
  const int64_t rem = epoch % 86400;
  // Civil-from-days (Howard Hinnant), proleptic Gregorian.
  const int64_t z = days + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int64_t d = doy - (153 * mp + 2) / 5 + 1;
  const int64_t m = mp < 10 ? mp + 3 : mp - 9;
  const int64_t y = yoe + era * 400 + (m <= 2 ? 1 : 0);
  char buf[24];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d", static_cast<int>(y), static_cast<int>(m),
                static_cast<int>(d), static_cast<int>(rem / 3600), static_cast<int>(rem % 3600 / 60),
                static_cast<int>(rem % 60));
  return buf;
}

std::string jsonEscape(const std::string& s) {
  std::string out;
  for (const char c : s) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (c == '"' || c == '\\') {
      out.push_back('\\');
      out.push_back(c);
    } else if (u < 0x20) {
      char buf[8];
      std::snprintf(buf, sizeof(buf), "\\u%04x", u);
      out += buf;
    } else {
      out.push_back(c);
    }
  }
  return out;
}

bool isDocumentHash(const std::string& s) {
  if (s.size() != 32) return false;
  for (const char c : s) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

std::string buildPageStatsBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                               const std::string& documentHash, const std::vector<Event>& events) {
  if (events.empty() || !isDocumentHash(documentHash) || deviceId.empty()) return "";
  std::string s = deviceHead(deviceId, deviceModel.substr(0, 100), now);
  s += ",\"books\":[{\"hash\":\"" + documentHash + "\",\"events\":[";
  bool first = true;
  for (const Event& e : events) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s{\"page\":%u,\"startTime\":%u,\"durationSeconds\":%u,\"totalPages\":%u}",
                  first ? "" : ",", static_cast<unsigned>(e.bp), static_cast<unsigned>(e.start),
                  static_cast<unsigned>(e.secs), static_cast<unsigned>(kScale));
    s += buf;
    first = false;
  }
  s += "]}]}";
  return s;
}

std::string buildSweepBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                           uint32_t booksMatched, uint32_t pageStatsUploaded, uint32_t annotationsUpserted) {
  if (deviceId.empty()) return "";
  std::string s = deviceHead(deviceId, deviceModel.substr(0, 100), now);
  char buf[96];
  std::snprintf(buf, sizeof(buf), ",\"booksMatched\":%u,\"pageStatsUploaded\":%u,\"annotationsUpserted\":%u}",
                static_cast<unsigned>(booksMatched), static_cast<unsigned>(pageStatsUploaded),
                static_cast<unsigned>(annotationsUpserted));
  s += buf;
  return s;
}

}  // namespace bookorbitstats
