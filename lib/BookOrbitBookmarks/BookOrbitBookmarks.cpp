#include "BookOrbitBookmarks.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace bookorbitbookmarks {

namespace {
// ---- MD5 (RFC 1321) ----
struct Md5 {
  uint32_t a = 0x67452301, b = 0xefcdab89, c = 0x98badcfe, d = 0x10325476;
  uint64_t length = 0;
  uint8_t buf[64];
  size_t used = 0;

  static uint32_t rol(uint32_t x, int s) { return (x << s) | (x >> (32 - s)); }

  void block(const uint8_t* p) {
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
    static const int S[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9,  14, 20, 5, 9,
                              14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                              4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
    uint32_t m[16];
    for (int i = 0; i < 16; ++i) {
      m[i] = static_cast<uint32_t>(p[i * 4]) | (static_cast<uint32_t>(p[i * 4 + 1]) << 8) |
             (static_cast<uint32_t>(p[i * 4 + 2]) << 16) | (static_cast<uint32_t>(p[i * 4 + 3]) << 24);
    }
    uint32_t A = a, B = b, C = c, D = d;
    for (int i = 0; i < 64; ++i) {
      uint32_t f;
      int g;
      if (i < 16) {
        f = (B & C) | (~B & D);
        g = i;
      } else if (i < 32) {
        f = (D & B) | (~D & C);
        g = (5 * i + 1) % 16;
      } else if (i < 48) {
        f = B ^ C ^ D;
        g = (3 * i + 5) % 16;
      } else {
        f = C ^ (B | ~D);
        g = (7 * i) % 16;
      }
      const uint32_t tmp = D;
      D = C;
      C = B;
      B = B + rol(A + f + K[i] + m[g], S[i]);
      A = tmp;
    }
    a += A;
    b += B;
    c += C;
    d += D;
  }

  void add(const uint8_t* p, size_t n) {
    length += n;
    while (n > 0) {
      const size_t take = std::min(n, sizeof(buf) - used);
      std::memcpy(buf + used, p, take);
      used += take;
      p += take;
      n -= take;
      if (used == sizeof(buf)) {
        block(buf);
        used = 0;
      }
    }
  }

  std::string hex() {
    const uint64_t bits = length * 8;
    const uint8_t pad = 0x80;
    add(&pad, 1);
    const uint8_t zero = 0;
    while (used != 56) add(&zero, 1);
    uint8_t lenBytes[8];
    for (int i = 0; i < 8; ++i) lenBytes[i] = static_cast<uint8_t>((bits >> (8 * i)) & 0xFF);
    add(lenBytes, 8);
    char out[33];
    const uint32_t words[4] = {a, b, c, d};
    for (int w = 0; w < 4; ++w) {
      for (int i = 0; i < 4; ++i) {
        std::snprintf(out + w * 8 + i * 2, 3, "%02x", static_cast<unsigned>((words[w] >> (8 * i)) & 0xFF));
      }
    }
    return std::string(out, 32);
  }
};

void put16(std::string& s, uint16_t v) {
  s.push_back(static_cast<char>(v & 0xFF));
  s.push_back(static_cast<char>((v >> 8) & 0xFF));
}
void put32(std::string& s, uint32_t v) {
  for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
}
uint16_t get16(const char* p) {
  return static_cast<uint16_t>(static_cast<uint8_t>(p[0]) | (static_cast<uint8_t>(p[1]) << 8));
}
uint32_t get32(const char* p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(static_cast<uint8_t>(p[i])) << (8 * i);
  return v;
}

void deviceFields(JsonDocument& doc, const std::string& deviceId, const std::string& deviceModel, int64_t now) {
  doc["deviceId"] = deviceId;
  doc["deviceModel"] = deviceModel.substr(0, 100);
  doc["pluginVersion"] = "inkoptimum-bo-1";
  if (now > 0) doc["deviceTime"] = formatDateTime(now);
}
}  // namespace

std::string md5Hex(const std::string& data) {
  Md5 m;
  m.add(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  return m.hex();
}

std::string identityKey(const std::string& datetime, const std::string& pos) {
  if (datetime.empty() || pos.empty()) return "";
  return md5Hex(datetime + "|" + pos);
}

std::string formatDateTime(int64_t epoch) {
  if (epoch < 0) epoch = 0;
  const int64_t days = epoch / 86400;
  const int64_t rem = epoch % 86400;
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

bool parseDateTime(const std::string& t, int64_t& epoch) {
  if (t.size() != 19) return false;
  for (size_t i = 0; i < t.size(); ++i) {
    const char c = t[i];
    if (i == 4 || i == 7) {
      if (c != '-') return false;
    } else if (i == 10) {
      if (c != ' ') return false;
    } else if (i == 13 || i == 16) {
      if (c != ':') return false;
    } else if (c < '0' || c > '9') {
      return false;
    }
  }
  const int y = std::stoi(t.substr(0, 4)), mo = std::stoi(t.substr(5, 2)), d = std::stoi(t.substr(8, 2));
  const int h = std::stoi(t.substr(11, 2)), mi = std::stoi(t.substr(14, 2)), s = std::stoi(t.substr(17, 2));
  if (y < 2000 || y > 2100 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 59) return false;
  // days-from-civil
  const int yy = y - (mo <= 2 ? 1 : 0);
  const int era = (yy >= 0 ? yy : yy - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(yy - era * 400);
  const unsigned doy = static_cast<unsigned>((153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1);
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
  epoch = days * 86400 + h * 3600 + mi * 60 + s;
  return true;
}

uint16_t quantize(float progress) {
  if (!(progress > 0.0f)) return 0;
  const float q = std::floor(progress * 10000.0f + 0.5f);
  return q >= 10000.0f ? 10000 : static_cast<uint16_t>(q);
}

std::vector<Record> parseSidecar(const std::string& blob, bool& ok, bool* complete) {
  std::vector<Record> out;
  ok = true;
  if (complete) *complete = false;
  if (blob.empty()) return out;
  const bool v3 = blob.size() >= 7 && std::memcmp(blob.data(), "BOB3", 4) == 0;
  if (!v3 && (blob.size() < 6 || std::memcmp(blob.data(), "BOB2", 4) != 0)) {
    ok = false;
    return out;
  }
  size_t off = v3 ? 7 : 6;
  const size_t count = get16(blob.data() + off - 2);
  if (count > kMaxRecords) {
    ok = false;
    return out;
  }
  for (size_t i = 0; i < count; ++i) {
    if (off + 11 > blob.size()) {
      ok = false;
      return {};
    }
    Record r;
    r.spine = get16(blob.data() + off);
    r.progressQ = get16(blob.data() + off + 2);
    r.epoch = get32(blob.data() + off + 4);
    r.sent = (static_cast<uint8_t>(blob[off + 8]) & 1) != 0;
    const size_t len = get16(blob.data() + off + 9);
    off += 11;
    if (len > kMaxPos || off + len > blob.size()) {
      ok = false;
      return {};
    }
    r.pos.assign(blob, off, len);
    off += len;
    out.push_back(std::move(r));
  }
  if (off != blob.size()) {
    ok = false;
    return {};
  }
  if (complete && v3) *complete = (static_cast<uint8_t>(blob[4]) & 1) != 0;
  return out;
}

std::string serializeSidecar(const std::vector<Record>& records, bool complete) {
  std::string s = "BOB3";
  s.push_back(static_cast<char>(complete ? 1 : 0));
  put16(s, static_cast<uint16_t>(std::min(records.size(), kMaxRecords)));
  for (size_t i = 0; i < records.size() && i < kMaxRecords; ++i) {
    const Record& r = records[i];
    put16(s, r.spine);
    put16(s, r.progressQ);
    put32(s, r.epoch);
    s.push_back(static_cast<char>(r.sent ? 1 : 0));
    put16(s, static_cast<uint16_t>(r.pos.size()));
    s += r.pos;
  }
  return s;
}

int findRecord(const std::vector<Record>& records, uint16_t spine, uint16_t progressQ) {
  for (size_t i = 0; i < records.size(); ++i) {
    if (records[i].spine == spine && records[i].progressQ == progressQ) return static_cast<int>(i);
  }
  return -1;
}

int findByKey(const std::vector<Record>& records, const std::string& key) {
  if (key.empty()) return -1;
  for (size_t i = 0; i < records.size(); ++i) {
    if (identityKey(formatDateTime(records[i].epoch), records[i].pos) == key) return static_cast<int>(i);
  }
  return -1;
}

bool putRecord(std::vector<Record>& records, const Record& record) {
  if (record.pos.empty() || record.pos.size() > kMaxPos || record.epoch < kMinEpoch) return false;
  const int i = findRecord(records, record.spine, record.progressQ);
  if (i >= 0) {
    records[static_cast<size_t>(i)] = record;
    return true;
  }
  if (records.size() >= kMaxRecords) return false;
  records.push_back(record);
  return true;
}

bool contains(const std::vector<Ref>& refs, uint16_t spine, uint16_t progressQ) {
  return std::any_of(refs.begin(), refs.end(),
                     [&](const Ref& r) { return r.spine == spine && r.progressQ == progressQ; });
}

std::vector<Ref> parseDeletionLog(const std::string& text) {
  std::vector<Ref> out;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) break;  // a torn last line is ignored
    unsigned spine = 0;
    unsigned q = 0;
    const std::string line = text.substr(at, end - at);
    if (std::sscanf(line.c_str(), "%u %u", &spine, &q) == 2 && spine <= 0xFFFF && q <= 0xFFFF &&
        !contains(out, static_cast<uint16_t>(spine), static_cast<uint16_t>(q))) {
      out.push_back({static_cast<uint16_t>(spine), static_cast<uint16_t>(q)});
    }
    at = end + 1;
  }
  return out;
}

std::string serializeDeletionLog(const std::vector<Ref>& refs) {
  std::string s;
  for (const Ref& r : refs) s += std::to_string(r.spine) + " " + std::to_string(r.progressQ) + "\n";
  return s;
}

void dropUnsentGone(std::vector<Record>& records, const std::vector<Ref>& local) {
  records.erase(std::remove_if(records.begin(), records.end(),
                               [&](const Record& r) { return !r.sent && !contains(local, r.spine, r.progressQ); }),
                records.end());
}

bool evictGone(std::vector<Record>& records, const std::vector<Ref>& local) {
  if (records.size() < kMaxRecords) return false;
  const size_t before = records.size();
  records.erase(std::remove_if(records.begin(), records.end(),
                               [&](const Record& r) { return !contains(local, r.spine, r.progressQ); }),
                records.end());
  return records.size() != before;
}

std::vector<Key> keysWithout(const std::vector<Record>& records, const std::vector<Ref>& deleted) {
  std::vector<Key> out;
  out.reserve(records.size());
  for (const Record& r : records) {
    if (contains(deleted, r.spine, r.progressQ)) continue;
    const std::string datetime = formatDateTime(r.epoch);
    out.push_back({identityKey(datetime, r.pos), datetime});
  }
  return out;
}

std::string buildExchangeBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                              const std::string& documentHash, const std::string& sidecar,
                              const std::vector<Change>& changes, const std::vector<Key>* keys) {
  JsonDocument doc;
  deviceFields(doc, deviceId, deviceModel, now);
  JsonObject book = doc["books"].add<JsonObject>();
  book["hash"] = documentHash;
  book["keysComplete"] = keys != nullptr;
  JsonArray keyList = book["keys"].to<JsonArray>();
  if (keys) {
    for (const Key& k : *keys) {
      JsonObject e = keyList.add<JsonObject>();
      e["k"] = k.key;
      e["dt"] = k.datetime;
    }
  }
  if (!sidecar.empty()) book["sidecarState"] = sidecar;
  JsonArray list = book["changes"].to<JsonArray>();
  for (const Change& c : changes) {
    JsonObject e = list.add<JsonObject>();
    e["datetime"] = c.datetime;
    e["pos"] = c.pos;
    if (!c.chapter.empty()) e["chapter"] = c.chapter.substr(0, 500);
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

ExchangeReply parseExchangeReply(const std::string& body, const std::string& documentHash) {
  ExchangeReply r;
  JsonDocument doc;
  if (deserializeJson(doc, body) != DeserializationError::Ok) return r;
  r.parsed = true;
  for (const char* list : {"unmatched", "positionIncompatible"}) {
    for (JsonVariantConst h : doc[list].as<JsonArrayConst>()) {
      const char* s = h.as<const char*>();
      if (s && documentHash == s) r.unmatched = true;
    }
  }
  if (r.unmatched) return r;
  JsonVariantConst res = doc["results"][0];
  r.more = (res["more"] | false) || (res["skippedNoPosition"] | 0) > 0;
  for (JsonObjectConst e : res["toApply"]["add"].as<JsonArrayConst>()) {
    const uint32_t id = e["serverId"] | 0U;
    const char* pos = e["pos"] | "";
    if (id == 0 || !*pos || r.adds.size() >= kBatch) continue;
    r.adds.push_back({id, pos, e["title"] | ""});
  }
  for (JsonObjectConst e : res["toApply"]["delete"].as<JsonArrayConst>()) {
    const uint32_t id = e["serverId"] | 0U;
    const char* key = e["key"] | "";
    if (id == 0 || !*key || r.deletes.size() >= kBatch) continue;
    r.deletes.push_back({id, key});
  }
  return r;
}

std::string buildAckBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                         const std::string& documentHash, const std::vector<Applied>& applied,
                         const std::vector<uint32_t>& deletedServerIds) {
  if (applied.empty() && deletedServerIds.empty()) return "";
  JsonDocument doc;
  deviceFields(doc, deviceId, deviceModel, now);
  JsonObject book = doc["books"].add<JsonObject>();
  book["hash"] = documentHash;
  JsonArray a = book["applied"].to<JsonArray>();
  for (const Applied& x : applied) {
    JsonObject e = a.add<JsonObject>();
    e["serverId"] = x.serverId;
    e["status"] = x.failed ? "failed" : "applied";
    if (!x.failed) {
      e["key"] = x.key;
      e["datetime"] = x.datetime;
      e["pos"] = x.pos;
    }
  }
  JsonArray d = book["deleted"].to<JsonArray>();
  for (const uint32_t id : deletedServerIds) {
    JsonObject e = d.add<JsonObject>();
    e["serverId"] = id;
    e["status"] = "applied";
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

}  // namespace bookorbitbookmarks
