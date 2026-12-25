#include "BookOrbitHighlights.h"

#include <ArduinoJson.h>
#include <BookOrbitBookmarks.h>

#include <algorithm>
#include <cstring>

#include "HighlightResolver.h"

namespace bookorbithighlights {
namespace {
constexpr size_t kMinOverlap = 16;  // stripped bytes a partial match needs before it counts

void put16(std::string& s, uint16_t v) {
  s.push_back(static_cast<char>(v & 0xFF));
  s.push_back(static_cast<char>(v >> 8));
}
void put32(std::string& s, uint32_t v) {
  put16(s, static_cast<uint16_t>(v & 0xFFFF));
  put16(s, static_cast<uint16_t>(v >> 16));
}
uint16_t get16(const std::string& s, size_t at) {
  return static_cast<uint16_t>(static_cast<uint8_t>(s[at]) | (static_cast<uint8_t>(s[at + 1]) << 8));
}
uint32_t get32(const std::string& s, size_t at) {
  return get16(s, at) | (static_cast<uint32_t>(get16(s, at + 2)) << 16);
}

void deviceFields(JsonDocument& doc, const std::string& deviceId, const std::string& deviceModel, int64_t now) {
  doc["deviceId"] = deviceId;
  doc["deviceModel"] = deviceModel.substr(0, 100);
  doc["pluginVersion"] = "inkoptimum-bo-1";
  if (now > 0) doc["deviceTime"] = bookorbitbookmarks::formatDateTime(now);
}
}  // namespace

uint32_t textHash(const std::string& text) {
  uint32_t h = 2166136261u;
  for (const char c : text) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
  return h;
}

std::string clipText(const std::string& text, size_t maxBytes) {
  if (text.size() <= maxBytes) return text;
  size_t n = maxBytes;
  while (n > 0 && (static_cast<uint8_t>(text[n]) & 0xC0) == 0x80) --n;
  return text.substr(0, n);
}

std::vector<Record> parseSidecar(const std::string& blob, bool& ok) {
  std::vector<Record> out;
  ok = true;
  if (blob.empty()) return out;
  ok = false;
  if (blob.size() < 6 || std::memcmp(blob.data(), "BOH1", 4) != 0) return out;
  const size_t count = get16(blob, 4);
  if (count > kMaxRecords) return out;
  size_t at = 6;
  for (size_t i = 0; i < count; ++i) {
    if (at + 17 > blob.size()) return {};
    Record r;
    r.spine = get16(blob, at);
    r.stamp = get32(blob, at + 2);
    r.textHash = get32(blob, at + 6);
    r.epoch = get32(blob, at + 10);
    r.sent = (blob[at + 14] & 1) != 0;
    const size_t len = get16(blob, at + 15);
    at += 17;
    if (len > kMaxPos || at + len > blob.size()) return {};
    r.pos0 = blob.substr(at, len);
    at += len;
    out.push_back(std::move(r));
  }
  ok = true;
  return out;
}

std::string serializeSidecar(const std::vector<Record>& records) {
  std::string s = "BOH1";
  const size_t count = std::min(records.size(), kMaxRecords);
  put16(s, static_cast<uint16_t>(count));
  for (size_t i = 0; i < count; ++i) {
    const Record& r = records[i];
    put16(s, r.spine);
    put32(s, r.stamp);
    put32(s, r.textHash);
    put32(s, r.epoch);
    s.push_back(static_cast<char>(r.sent ? 1 : 0));
    const size_t len = std::min(r.pos0.size(), kMaxPos);
    put16(s, static_cast<uint16_t>(len));
    s.append(r.pos0, 0, len);
  }
  return s;
}

int findRecord(const std::vector<Record>& records, uint16_t spine, uint32_t stamp, uint32_t hash) {
  for (size_t i = 0; i < records.size(); ++i) {
    if (records[i].spine == spine && records[i].stamp == stamp && records[i].textHash == hash) return static_cast<int>(i);
  }
  return -1;
}

std::string recordKey(const Record& record) {
  return bookorbitbookmarks::identityKey(bookorbitbookmarks::formatDateTime(record.epoch), record.pos0);
}

int findByKey(const std::vector<Record>& records, const std::string& key) {
  if (key.empty()) return -1;
  for (size_t i = 0; i < records.size(); ++i) {
    if (recordKey(records[i]) == key) return static_cast<int>(i);
  }
  return -1;
}

std::string buildExchangeBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                              const std::string& documentHash, const std::string& sidecarState,
                              const std::vector<Change>& changes) {
  JsonDocument doc;
  deviceFields(doc, deviceId, deviceModel, now);
  JsonObject book = doc["books"].add<JsonObject>();
  book["hash"] = documentHash;
  book["keysComplete"] = false;
  book["keys"].to<JsonArray>();
  if (!sidecarState.empty()) book["sidecarState"] = sidecarState;
  JsonArray list = book["changes"].to<JsonArray>();
  for (const Change& c : changes) {
    JsonObject e = list.add<JsonObject>();
    e["datetime"] = c.datetime;
    // Without a drawer the server takes the entry for a bookmark. Clippings have no style of their own.
    e["drawer"] = "lighten";
    e["posFormat"] = "xpointer";
    e["pos0"] = c.pos0;
    e["pos1"] = c.pos1;
    e["text"] = c.text;
    if (!c.chapter.empty()) e["chapter"] = c.chapter;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

ReplyReader::ReplyReader(std::string documentHash) : hash(std::move(documentHash)) {}

void ReplyReader::feed(const uint8_t* data, size_t size) {
  for (size_t i = 0; i < size; ++i) step(static_cast<char>(data[i]));
}

Reply ReplyReader::take() {
  reply.complete = closedRoot && (sawResult || reply.unmatched);
  return std::move(reply);
}

// root object > "results" array > object
bool ReplyReader::atResult() const { return stack.size() == 3 && stack[1].key == "results" && stack[2].object; }

void ReplyReader::stringValue(const std::string& value) {
  if (stack.size() == 2 && !stack[1].object && (stack[1].key == "unmatched" || stack[1].key == "positionIncompatible") &&
      value == hash) {
    reply.unmatched = true;
  }
}

void ReplyReader::endScalar() {
  if (!token.empty() && atResult()) {
    if (memberName == "more" && token == "true") reply.more = true;
    if (memberName == "skippedNoPosition" && token != "0") reply.more = true;
  }
  token.clear();
}

void ReplyReader::takeEntry(const std::string& list) {
  if (entry.empty()) {  // too large
    reply.more = true;
    return;
  }
  JsonDocument filter;
  for (const char* f : {"serverId", "version", "datetime", "datetimeUpdated", "key", "pos0", "text", "color", "note"}) filter[f] = true;
  JsonDocument doc;
  if (deserializeJson(doc, entry, DeserializationOption::Filter(filter)) != DeserializationError::Ok) return;
  Incoming in;
  in.serverId = doc["serverId"] | 0U;
  in.version = doc["version"] | 0U;
  in.datetime = doc["datetime"] | "";
  in.datetimeUpdated = doc["datetimeUpdated"] | "";
  in.key = doc["key"] | "";
  in.pos0 = doc["pos0"] | "";
  in.text = clipText(doc["text"] | "", kMaxText);
  in.color = clipText(doc["color"] | "", 16);
  in.note = clipText(doc["note"] | "", 1024);
  if (in.serverId == 0) return;
  std::vector<Incoming>* into = nullptr;
  size_t limit = 0;
  if (list == "add" && !in.text.empty() && !in.pos0.empty() && in.pos0.size() <= kMaxPos) {
    into = &reply.adds;
    limit = kMaxAdds;
  } else if (list == "edit" && !in.key.empty()) {
    into = &reply.edits;
    limit = kMaxEdits;
  } else if (list == "delete" && !in.key.empty()) {
    into = &reply.deletes;
    limit = kMaxDeletes;
  }
  if (!into) return;
  if (into->size() >= limit) {
    reply.more = true;
    return;
  }
  into->push_back(std::move(in));
}

void ReplyReader::step(char c) {
  const bool capturing = entryDepth != 0;
  if (capturing && !entry.empty()) {
    if (entry.size() < kMaxEntry) {
      entry.push_back(c);
    } else {
      entry.clear();  // oversized: give up on this entry but keep following the structure
    }
  }

  if (inString) {
    if (escaped) {
      escaped = false;
    } else if (c == '\\') {
      escaped = true;
    } else if (c == '"') {
      inString = false;
      haveString = true;
      lastString = token;
      token.clear();
      return;
    }
    if (!capturing && token.size() < 128) token.push_back(c);
    return;
  }

  switch (c) {
    case '"':
      inString = true;
      token.clear();
      return;
    case ':':
      if (haveString) memberName = lastString;
      haveString = false;
      return;
    case '{':
    case '[': {
      const bool object = c == '{';
      const std::string name = (!stack.empty() && stack.back().object) ? memberName : std::string();
      // results[0] > "toApply" > "add"|"edit"|"delete" > entry
      if (!capturing && object && stack.size() == 5 && stack[3].key == "toApply" && !stack[4].object) {
        entryDepth = stack.size() + 1;
        entry.assign(1, c);
      }
      stack.push_back({object, name});
      if (stack.size() == 1) sawRoot = object;
      if (atResult()) sawResult = true;
      memberName.clear();
      haveString = false;
      return;
    }
    case '}':
    case ']':
    case ',':
      if (haveString) {
        if (!capturing) stringValue(lastString);
        haveString = false;
      } else {
        endScalar();
      }
      if (c == ',' || stack.empty()) return;
      if (capturing && stack.size() == entryDepth) {
        takeEntry(stack[entryDepth - 2].key);
        entry.clear();
        entryDepth = 0;
      }
      stack.pop_back();
      if (stack.empty() && sawRoot) closedRoot = true;
      return;
    case ' ':
    case '\t':
    case '\r':
    case '\n':
      return;
    default:
      if (!capturing && token.size() < 32) token.push_back(c);
      return;
  }
}

std::string buildAckBody(const std::string& deviceId, const std::string& deviceModel, int64_t now,
                         const std::string& documentHash, const std::vector<AckApplied>& applied,
                         const std::vector<uint32_t>& deletedServerIds) {
  if (applied.empty() && deletedServerIds.empty()) return "";
  JsonDocument doc;
  deviceFields(doc, deviceId, deviceModel, now);
  JsonObject book = doc["books"].add<JsonObject>();
  book["hash"] = documentHash;
  JsonArray a = book["applied"].to<JsonArray>();
  for (const AckApplied& x : applied) {
    JsonObject e = a.add<JsonObject>();
    e["serverId"] = x.serverId;
    e["version"] = x.version;
    e["status"] = "applied";
    if (!x.datetimeUpdated.empty()) e["datetimeUpdated"] = x.datetimeUpdated;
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

bool findOnPage(const std::string& text, const std::vector<std::string>& words, size_t& first, size_t& last) {
  const std::string needle = strippedText(text);
  if (needle.empty() || words.empty()) return false;
  std::string page;
  std::vector<size_t> ends;  // page offset after each word
  ends.reserve(words.size());
  for (const std::string& w : words) {
    page += strippedText(w);
    ends.push_back(page.size());
  }
  if (page.empty()) return false;
  const auto wordAt = [&ends](size_t offset) {
    return static_cast<size_t>(std::upper_bound(ends.begin(), ends.end(), offset) - ends.begin());
  };
  const auto set = [&](size_t from, size_t to) {  // [from, to) of the page text
    first = wordAt(from);
    last = wordAt(to - 1);
    return true;
  };

  const size_t whole = page.find(needle);
  if (whole != std::string::npos) return set(whole, whole + needle.size());
  // The highlight starts on this page and continues.
  for (size_t n = std::min(needle.size() - 1, page.size()); n >= kMinOverlap; --n) {
    if (page.compare(page.size() - n, n, needle, 0, n) == 0) return set(page.size() - n, page.size());
  }
  // It started earlier and ends here.
  for (size_t n = std::min(needle.size() - 1, page.size()); n >= kMinOverlap; --n) {
    if (page.compare(0, n, needle, needle.size() - n, n) == 0) return set(0, n);
  }
  if (page.size() >= kMinOverlap && needle.find(page) != std::string::npos) return set(0, page.size());
  return false;
}

}  // namespace bookorbithighlights
