#include "CompanionV1Server.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <InkOptimumSettings.h>
#include <Logging.h>
#include <PluginItems.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_random.h>

#include <BoardConfig.h>
#include <AppVersion.h>

#include <BookProgress.h>
#include <Fb2.h>
#include <Shelves.h>
#include <Organizer.h>
#include <Vocab.h>

#include <algorithm>
#include <cstdlib>

#include "RecentBooksStore.h"
#include "diagnostics/DiagnosticManager.h"
#include "util/BookPosition.h"
#include "util/OrganizerStorage.h"
#include "util/ShelfFile.h"
#include "util/VocabLog.h"

namespace companionv1 {
namespace {

constexpr const char* PAIRS_DIR = "/.inkopt";
constexpr const char* PAIRS_PATH = "/.inkopt/companion-pairs.txt";
constexpr const char* HOSTNAME = "inkopt";

inkv1::PairStore g_store;
bool g_storeLoaded = false;
inkv1::Sessions g_sessions;
std::unique_ptr<inkv1::PairWindow> g_window;
std::string g_deviceId;  // 8 raw bytes

void esp32Random(uint8_t* out, size_t len) { esp_fill_random(out, len); }
const inkv1::Rng kRng = esp32Random;

void ensureStore() {
  if (g_storeLoaded) return;
  g_storeLoaded = true;
  const String text = Storage.readFile(PAIRS_PATH);
  if (text.length()) g_store.load(std::string(text.c_str(), text.length()));
}

void saveStore() {
  Storage.mkdir(PAIRS_DIR);
  if (!Storage.writeFile(PAIRS_PATH, g_store.serialize().c_str())) LOG_ERR("CV1", "pair file not saved");
}

void ensureIdentity() {
  if (!g_deviceId.empty()) return;
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  g_deviceId = inkv1::deviceIdFromMac(std::string(reinterpret_cast<const char*>(mac), 6));
  g_window = std::make_unique<inkv1::PairWindow>(g_deviceId);
}

const char* deviceKind() {
  if (BoardConfig::isX4Pro()) return "X4Pro";
  return gpio.deviceIsX3() ? "X3" : "X4";
}

// ---- Responses ---------------------------------------------------------------------------------------------------
void sendJson(WebServer& s, int code, const JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  s.sendHeader("Cache-Control", "no-store");
  s.send(code, "application/json", out);
}

void sendError(WebServer& s, int httpCode, const char* code, const char* message) {
  JsonDocument doc;
  doc["error"]["code"] = code;
  doc["error"]["message"] = message;
  sendJson(s, httpCode, doc);
}

bool parseBody(WebServer& s, JsonDocument& doc) {
  if (!s.hasArg("plain")) return false;
  return deserializeJson(doc, s.arg("plain")) == DeserializationError::Ok && doc.is<JsonObject>();
}

std::string b64Field(JsonVariantConst v, bool& ok) {
  std::string raw;
  const char* text = v.is<const char*>() ? v.as<const char*>() : nullptr;
  ok = text && inkv1::unb64(text, raw);
  return raw;
}

// ---- Signature middleware --------------------------------------------------------------------------------------
// Everything under /api/v1/ is signed except the pairing handshake and the info page (docs/API_V1.md 3.5).
bool needsSignature(const String& uri) {
  if (!uri.startsWith("/api/v1/")) return false;
  return !(uri == "/api/v1/info" || uri == "/api/v1/pair/start" || uri == "/api/v1/pair/reveal" ||
           uri == "/api/v1/pair/status" || uri == "/api/v1/session");
}

const char* methodName(HTTPMethod m) {
  switch (m) {
    case HTTP_GET: return "GET";
    case HTTP_POST: return "POST";
    case HTTP_PUT: return "PUT";
    case HTTP_DELETE: return "DELETE";
    case HTTP_PATCH: return "PATCH";
    case HTTP_HEAD: return "HEAD";
    default: return "OTHER";
  }
}

// The request line is not kept by WebServer, so the query is rebuilt from the decoded arguments (see canonicalQuery).
std::string pathAndQuery(WebServer& s) {
  std::vector<std::pair<std::string, std::string>> args;
  const bool hasBody = s.method() != HTTP_GET && s.method() != HTTP_HEAD;
  for (int i = 0; i < s.args(); ++i) {
    const String key = s.argName(i);
    if (hasBody && key == "plain") continue;  // the JSON body, not a query argument
    const String val = s.arg(i);
    args.emplace_back(std::string(key.c_str(), key.length()), std::string(val.c_str(), val.length()));
  }
  std::string out(s.uri().c_str(), s.uri().length());
  const std::string q = inkv1::canonicalQuery(args);
  if (!q.empty()) out += "?" + q;
  return out;
}

bool checkSignature(WebServer& s) {
  const String header = s.header("Authorization");
  const bool hasBody = s.method() != HTTP_GET && s.method() != HTTP_HEAD;
  const String body = hasBody && s.hasArg("plain") ? s.arg("plain") : String();
  const std::string bodyHash = inkv1::toHex(inkv1::sha256(std::string(body.c_str(), body.length())));
  const auto verdict =
      g_sessions.verify(std::string(header.c_str(), header.length()), methodName(s.method()), pathAndQuery(s), bodyHash,
                        millis());
  switch (verdict) {
    case inkv1::Sessions::Verdict::Ok: return true;
    case inkv1::Sessions::Verdict::SessionExpired:
      sendError(s, 401, "session_expired", "Session expired; open a new one");
      return false;
    default: sendError(s, 401, "unauthorized", "Missing or invalid signature"); return false;
  }
}

// ---- Handlers -----------------------------------------------------------------------------------------------------
void handleInfo(WebServer& s) {
  ensureStore();
  JsonDocument doc;
  doc["apiVersion"] = 1;
  doc["deviceId"] = inkv1::toHex(g_deviceId);
  doc["name"] = SETTINGS.getEffectiveDeviceName();
  doc["device"] = deviceKind();
  doc["version"] = INKOPTIMUM_VERSION;
  doc["family"] = plugincat::identity::FAMILY;
  doc["pairing"] = g_window->isOpen(millis());
  doc["paired"] = static_cast<int>(g_store.all().size());
  JsonArray features = doc["features"].to<JsonArray>();
  features.add("shelves");
  features.add("vocab");
  features.add("progress");
  features.add("organizer");
  sendJson(s, 200, doc);
}

void sendPairError(WebServer& s, inkv1::PairWindow::Error e) {
  using E = inkv1::PairWindow::Error;
  switch (e) {
    case E::Locked: sendError(s, 423, "locked", "Pairing is locked after failed attempts"); break;
    case E::Closed: sendError(s, 403, "forbidden", "Pairing window is closed"); break;
    case E::Busy: sendError(s, 409, "conflict", "Another pairing is in progress"); break;
    case E::UnknownSid: sendError(s, 404, "not_found", "No such pairing session"); break;
    default: sendError(s, 400, "bad_request", "Invalid pairing request"); break;
  }
}

void handlePairStart(WebServer& s) {
  JsonDocument in;
  if (!parseBody(s, in)) return sendError(s, 400, "bad_request", "JSON body required");
  bool ok = false;
  const std::string commit = b64Field(in["commit"], ok);
  if (!ok) return sendError(s, 400, "bad_request", "commit must be base64");
  const std::string name = in["deviceName"].is<const char*>() ? in["deviceName"].as<const char*>() : "";
  inkv1::PairWindow::StartReply reply;
  const uint32_t now = millis();
  const auto err = g_window->start(name, commit, now, kRng, reply);
  if (err != inkv1::PairWindow::Error::None) return sendPairError(s, err);
  JsonDocument doc;
  doc["sid"] = inkv1::b64(reply.sid);
  doc["devPub"] = inkv1::b64(reply.devPub);
  doc["expiresIn"] = static_cast<int>(inkv1::PairWindow::kWindowMs / 1000);
  sendJson(s, 200, doc);
}

void handlePairReveal(WebServer& s) {
  JsonDocument in;
  if (!parseBody(s, in)) return sendError(s, 400, "bad_request", "JSON body required");
  bool okSid = false, okPub = false;
  const std::string sid = b64Field(in["sid"], okSid);
  const std::string appPub = b64Field(in["appPub"], okPub);
  if (!okSid || !okPub) return sendError(s, 400, "bad_request", "sid and appPub must be base64");
  const auto err = g_window->reveal(sid, appPub, millis());
  if (err != inkv1::PairWindow::Error::None) return sendPairError(s, err);
  JsonDocument doc;
  sendJson(s, 200, doc);
}

void handlePairStatus(WebServer& s) {
  String sidArg = s.arg("sid");
  sidArg.replace(' ', '+');  // a '+' in base64 arrives as a space after query decoding
  std::string sid;
  if (!inkv1::unb64(std::string(sidArg.c_str(), sidArg.length()), sid)) {
    return sendError(s, 400, "bad_request", "sid must be base64");
  }
  inkv1::PairWindow::StatusReply rep;
  const auto err = g_window->status(sid, millis(), rep);
  if (err != inkv1::PairWindow::Error::None) return sendPairError(s, err);
  JsonDocument doc;
  doc["state"] = inkv1::stateName(rep.state);
  if (rep.state == inkv1::PairWindow::State::Confirmed) {
    doc["pairId"] = rep.pairId;
    doc["proof"] = inkv1::b64(rep.proof);
  }
  sendJson(s, 200, doc);
}

void handleSession(WebServer& s) {
  ensureStore();
  JsonDocument in;
  if (!parseBody(s, in)) return sendError(s, 400, "bad_request", "JSON body required");
  bool okC = false, okM = false;
  const std::string cnonce = b64Field(in["cnonce"], okC);
  const std::string mac = b64Field(in["mac"], okM);
  const std::string pairId = in["pairId"].is<const char*>() ? in["pairId"].as<const char*>() : "";
  if (!okC || !okM || pairId.empty()) return sendError(s, 400, "bad_request", "pairId, cnonce and mac required");
  inkv1::Sessions::OpenReply rep;
  if (!g_sessions.open(g_store, pairId, cnonce, mac, millis(), kRng, rep)) {
    return sendError(s, 401, "unauthorized", "Unknown pairing or wrong mac");  // no hint which of the two
  }
  JsonDocument doc;
  doc["sid"] = inkv1::toHex(rep.sid);
  doc["snonce"] = inkv1::b64(rep.snonce);
  doc["mac"] = inkv1::b64(rep.mac);
  doc["ttl"] = static_cast<int>(inkv1::Sessions::kTtlSeconds);
  sendJson(s, 200, doc);
}

void handleStatus(WebServer& s) {
  JsonDocument doc;
  doc["version"] = INKOPTIMUM_VERSION;
  doc["device"] = deviceKind();
  doc["family"] = plugincat::identity::FAMILY;
  doc["ip"] = WiFi.localIP().toString();
  doc["rssi"] = WiFi.RSSI();
  doc["freeHeap"] = ESP.getFreeHeap();
  doc["uptime"] = millis() / 1000;
  sendJson(s, 200, doc);
}

void handleDiagnostics(WebServer& s) {
  const String report = DIAGNOSTICS.buildReport();
  s.sendHeader("Cache-Control", "no-store");
  s.send(200, "text/plain; charset=utf-8", report);
}

void handleRevoke(WebServer& s) {
  JsonDocument in;
  if (!parseBody(s, in)) return sendError(s, 400, "bad_request", "JSON body required");
  const std::string pairId = in["pairId"].is<const char*>() ? in["pairId"].as<const char*>() : "";
  if (pairId.empty()) return sendError(s, 400, "bad_request", "pairId required");
  if (!forgetPair(pairId)) return sendError(s, 404, "not_found", "No such pairing");
  JsonDocument doc;
  sendJson(s, 200, doc);
}

// ---- Streaming JSON output (no whole-document buffer) --------------------------------------------------------------
class JsonStream {
 public:
  explicit JsonStream(WebServer& s) : s_(s) {
    s_.sendHeader("Cache-Control", "no-store");
    s_.setContentLength(CONTENT_LENGTH_UNKNOWN);
    s_.send(200, "application/json", "");
  }
  void raw(const char* t) {
    buf_ += t;
    maybeFlush();
  }
  void str(const std::string& v) {
    buf_ += '"';
    for (const unsigned char c : v) {
      switch (c) {
        case '"': buf_ += "\\\""; break;
        case '\\': buf_ += "\\\\"; break;
        case '\n': buf_ += "\\n"; break;
        case '\r': buf_ += "\\r"; break;
        case '\t': buf_ += "\\t"; break;
        default:
          if (c < 0x20) {
            char u[8];
            snprintf(u, sizeof(u), "\\u%04x", c);
            buf_ += u;
          } else {
            buf_ += static_cast<char>(c);
          }
      }
    }
    buf_ += '"';
    maybeFlush();
  }
  void num(long v) {
    buf_ += String(v);
    maybeFlush();
  }
  void dec1(float v) {  // one decimal place
    char t[24];
    snprintf(t, sizeof(t), "%.1f", static_cast<double>(v));
    buf_ += t;
  }
  void dec4(float v) {
    char t[24];
    snprintf(t, sizeof(t), "%.4f", static_cast<double>(v));
    buf_ += t;
  }
  void strList(const std::vector<std::string>& list) {
    raw("[");
    for (size_t i = 0; i < list.size(); ++i) {
      if (i) raw(",");
      str(list[i]);
    }
    raw("]");
  }
  void end() {
    flush();
    s_.sendContent("");
  }

 private:
  void maybeFlush() {
    if (buf_.length() > 700) flush();
  }
  void flush() {
    if (buf_.length()) s_.sendContent(buf_);
    buf_ = "";
  }
  WebServer& s_;
  String buf_;
};

constexpr size_t kShelvesBodyMax = 16 * 1024;
constexpr size_t kProgressBodyMax = 1024;
constexpr size_t kAutoListCandidates = 100;

std::string argStd(WebServer& s, const char* name) {
  const String v = s.arg(name);
  return std::string(v.c_str(), v.length());
}

// A path from the app: absolute, no control characters, no ".." segment.
bool validUserPath(const std::string& p) {
  if (!shelves::ShelfStore::validPath(p) || p[0] != '/') return false;
  size_t pos = 0;
  while ((pos = p.find("..", pos)) != std::string::npos) {
    const bool startOk = pos == 0 || p[pos - 1] == '/';
    const bool endOk = pos + 2 == p.size() || p[pos + 2] == '/';
    if (startOk && endOk) return false;
    pos += 2;
  }
  return true;
}

bool parseUint(const std::string& text, uint32_t& out) {
  if (text.empty() || text.size() > 10) return false;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
  }
  const unsigned long long v = strtoull(text.c_str(), nullptr, 10);
  if (v > 0xFFFFFFFFull) return false;
  out = static_cast<uint32_t>(v);
  return true;
}

bool bodyWithin(WebServer& s, const size_t maxBytes) { return s.hasArg("plain") && s.arg("plain").length() <= maxBytes; }

// ---- Shelves (docs/API_V1.md 4.3) ----------------------------------------------------------------------------------
void handleShelvesGet(WebServer& s) {
  shelves::ShelfStore store;
  ShelfFile::load(store);

  // Automatic lists: books known to the reader (recent, then those on shelves), started and not finished = reading,
  // finished = marked as finished. Bounded so a big shelf collection cannot stall the request.
  std::vector<std::string> candidates;
  const auto addCandidate = [&candidates](const std::string& path) {
    if (candidates.size() >= kAutoListCandidates || path.empty()) return;
    if (std::find(candidates.begin(), candidates.end(), path) == candidates.end()) candidates.push_back(path);
  };
  for (const auto& rb : RecentBooksStore::getInstance().getBooks()) addCandidate(Fb2::resolveOriginalPath(rb.path));
  for (const auto& sh : store.shelves()) {
    for (const auto& b : sh.books) addCandidate(b);
  }
  std::vector<std::string> reading, finished;
  for (const auto& path : candidates) {
    if (!Storage.exists(path.c_str())) continue;
    switch (BookPosition::state(path)) {
      case BookPosition::State::Reading: reading.push_back(path); break;
      case BookPosition::State::Finished: finished.push_back(path); break;
      default: break;
    }
  }

  JsonStream j(s);
  j.raw("{\"rev\":");
  j.num(static_cast<long>(store.rev()));
  j.raw(",\"shelves\":[");
  bool first = true;
  for (const auto& sh : store.shelves()) {
    if (!first) j.raw(",");
    first = false;
    j.raw("{\"id\":");
    j.str(sh.id);
    j.raw(",\"name\":");
    j.str(sh.name);
    j.raw(",\"books\":");
    j.strList(sh.books);
    j.raw("}");
  }
  j.raw("],\"reading\":");
  j.strList(reading);
  j.raw(",\"finished\":");
  j.strList(finished);
  j.raw("}");
  j.end();
}

void handleShelvesPost(WebServer& s) {
  if (!s.hasArg("plain")) return sendError(s, 400, "bad_request", "JSON body required");
  if (!bodyWithin(s, kShelvesBodyMax)) return sendError(s, 400, "bad_request", "Body larger than 16 KiB");
  JsonDocument in;
  if (!parseBody(s, in)) return sendError(s, 400, "bad_request", "JSON body required");
  if (!in["rev"].is<uint32_t>()) return sendError(s, 400, "bad_request", "rev (integer) required");
  if (!in["shelves"].is<JsonArray>()) return sendError(s, 400, "bad_request", "shelves (array) required");

  std::vector<shelves::ShelfStore::Incoming> incoming;
  for (JsonVariant v : in["shelves"].as<JsonArray>()) {
    if (!v.is<JsonObject>() || !v["name"].is<const char*>()) return sendError(s, 400, "bad_request", "Bad shelf");
    shelves::ShelfStore::Incoming sh;
    sh.name = v["name"].as<const char*>();
    if (!v["id"].isNull()) {
      if (!v["id"].is<const char*>()) return sendError(s, 400, "bad_request", "Bad shelf id");
      sh.id = v["id"].as<const char*>();
    }
    if (!v["books"].isNull()) {
      if (!v["books"].is<JsonArray>()) return sendError(s, 400, "bad_request", "books must be an array");
      for (JsonVariant b : v["books"].as<JsonArray>()) {
        if (!b.is<const char*>()) return sendError(s, 400, "bad_request", "Book paths must be strings");
        sh.books.emplace_back(b.as<const char*>());
      }
    }
    incoming.push_back(std::move(sh));
  }

  shelves::ShelfStore store;
  ShelfFile::load(store);
  std::vector<std::string> ids;
  switch (store.replaceAll(incoming, in["rev"].as<uint32_t>(), ids)) {
    case shelves::ShelfStore::ReplaceResult::Conflict:
      return sendError(s, 409, "conflict", "Shelves changed on the reader; reload them");
    case shelves::ShelfStore::ReplaceResult::Invalid:
      return sendError(s, 400, "bad_request", "Shelf limits exceeded or invalid name/path/id");
    default: break;
  }
  if (!ShelfFile::save(store)) return sendError(s, 500, "internal", "Shelves could not be saved");

  JsonDocument doc;
  doc["rev"] = store.rev();
  JsonArray idList = doc["ids"].to<JsonArray>();
  for (const auto& id : ids) idList.add(id);
  sendJson(s, 200, doc);
}

// ---- Personal vocabulary (docs/API_V1.md 4.3) ------------------------------------------------------------------------
void handleVocabGet(WebServer& s) {
  uint32_t since = 0, offset = 0, limit = vocab::kMaxLimit;
  if (s.hasArg("since") && !parseUint(argStd(s, "since"), since)) return sendError(s, 400, "bad_request", "since");
  if (s.hasArg("offset") && !parseUint(argStd(s, "offset"), offset)) return sendError(s, 400, "bad_request", "offset");
  if (s.hasArg("limit")) {
    if (!parseUint(argStd(s, "limit"), limit) || limit < 1) return sendError(s, 400, "bad_request", "limit 1..24");
    if (limit > vocab::kMaxLimit) limit = vocab::kMaxLimit;
  }
  vocab::Page page;
  if (!VocabLog::readPage(since, offset, limit, page)) return sendError(s, 500, "internal", "Vocabulary unreadable");
  JsonStream j(s);
  j.raw("{\"items\":[");
  for (size_t i = 0; i < page.items.size(); ++i) {
    const auto& e = page.items[i];
    if (i) j.raw(",");
    j.raw("{\"id\":");
    j.num(static_cast<long>(e.id));
    j.raw(",\"word\":");
    j.str(e.word);
    j.raw(",\"context\":");
    j.str(e.context);
    j.raw(",\"bookPath\":");
    j.str(e.bookPath);
    j.raw(",\"time\":");
    j.num(static_cast<long>(e.time));
    j.raw("}");
  }
  j.raw(page.more ? "],\"more\":true,\"nextOffset\":" : "],\"more\":false,\"nextOffset\":");
  j.num(static_cast<long>(page.nextOffset));
  j.raw("}");
  j.end();
}

void handleVocabDelete(WebServer& s) {
  JsonDocument in;
  if (!bodyWithin(s, 2048) || !parseBody(s, in) || !in["ids"].is<JsonArray>()) {
    return sendError(s, 400, "bad_request", "{\"ids\":[...]} required");
  }
  std::vector<uint32_t> ids;
  for (JsonVariant v : in["ids"].as<JsonArray>()) {
    if (!v.is<uint32_t>()) return sendError(s, 400, "bad_request", "ids must be non-negative integers");
    ids.push_back(v.as<uint32_t>());
  }
  if (ids.size() > vocab::kMaxDeleteIds) return sendError(s, 400, "bad_request", "At most 50 ids");
  const int n = VocabLog::deleteIds(ids);
  if (n < 0) return sendError(s, 500, "internal", "Vocabulary could not be rewritten");
  JsonDocument doc;
  doc["deleted"] = n;
  sendJson(s, 200, doc);
}

// ---- Organizer (docs/API_V1.md 4.5) -----------------------------------------------------------------------------------
constexpr size_t kOrganizerBodyMax = 8 * 1024;

std::string organizerObjectJson(const organizer::Coll c, const organizer::Object& o) {
  JsonDocument d;
  organizer::toJson(c, o, d.to<JsonObject>());
  std::string out;
  serializeJson(d, out);
  return out;
}

bool organizerReady(WebServer& s) {
  if (organizerEnsureLoaded()) return true;
  sendError(s, 500, "internal", "Organizer storage unavailable");
  return false;
}

void handleOrganizerRevs(WebServer& s) {
  if (!organizerReady(s)) return;
  const auto& store = organizerStore();
  JsonDocument doc;
  for (int i = 0; i < organizer::kCollCount; ++i) {
    const auto c = static_cast<organizer::Coll>(i);
    doc["revs"][organizer::collName(c)] = store.collectionRev(c);
  }
  sendJson(s, 200, doc);
}

void handleOrganizerGet(WebServer& s, const organizer::Coll c) {
  uint32_t offset = 0, limit = 24;
  if (s.hasArg("offset") && !parseUint(argStd(s, "offset"), offset)) return sendError(s, 400, "bad_request", "offset");
  if (s.hasArg("limit")) {
    if (!parseUint(argStd(s, "limit"), limit) || limit < 1) return sendError(s, 400, "bad_request", "limit 1..24");
    if (limit > 24) limit = 24;
  }
  std::string from, to;
  if (c == organizer::Coll::Events) {
    from = argStd(s, "from");
    to = argStd(s, "to");
    if ((!from.empty() && !organizer::validDate(from)) || (!to.empty() && !organizer::validDate(to))) {
      return sendError(s, 400, "bad_request", "from/to must be YYYY-MM-DD");
    }
  }
  if (!organizerReady(s)) return;
  auto& store = organizerStore();
  const auto page = store.page(c, offset, limit, from, to);

  JsonStream j(s);
  j.raw("{\"items\":[");
  bool first = true;
  for (const uint32_t id : page.ids) {
    organizer::Object o;
    if (store.read(c, id, o) != organizer::Status::Ok) continue;  // vanished or unreadable: skip, the app re-reads
    if (!first) j.raw(",");
    first = false;
    j.raw(organizerObjectJson(c, o).c_str());
  }
  j.raw(page.more ? "],\"more\":true,\"nextOffset\":" : "],\"more\":false,\"nextOffset\":");
  j.num(static_cast<long>(page.nextOffset));
  j.raw("}");
  j.end();
}

void handleOrganizerPut(WebServer& s, const organizer::Coll c) {
  using organizer::Status;
  // Content-Length is checked before the body is looked at at all.
  if (static_cast<size_t>(s.clientContentLength()) > kOrganizerBodyMax || !bodyWithin(s, kOrganizerBodyMax)) {
    return sendError(s, 400, "bad_request", "Body larger than 8 KiB");
  }
  JsonDocument in;
  if (!parseBody(s, in) || !in["object"].is<JsonObject>()) {
    return sendError(s, 400, "bad_request", "{\"baseRev\":n,\"object\":{...}} required");
  }
  JsonObjectConst obj = in["object"].as<JsonObjectConst>();

  uint32_t id = 0;
  const bool hasId = !obj["id"].isNull();
  if (hasId && (!obj["id"].is<const char*>() || !organizer::hexToId(obj["id"].as<const char*>(), id))) {
    return sendError(s, 400, "bad_request", "bad id");
  }
  uint32_t baseRev = 0;
  const bool hasBase = !in["baseRev"].isNull();
  if (hasBase) {
    if (!in["baseRev"].is<uint32_t>() || (baseRev = in["baseRev"].as<uint32_t>()) == 0) {
      return sendError(s, 400, "bad_request", "baseRev must be an integer >= 1");
    }
  }
  if (hasId != hasBase) {
    return sendError(s, 400, "bad_request", hasId ? "baseRev required when replacing" : "baseRev without id");
  }

  organizer::Object parsed;
  std::string err;
  if (organizer::fromJson(c, obj, parsed, err) != Status::Ok) return sendError(s, 400, "bad_request", err.c_str());
  if (!organizerReady(s)) return;
  auto& store = organizerStore();

  organizer::Object current;
  Status st;
  if (hasId) {
    parsed.id = id;
    st = store.update(c, parsed, baseRev, &current);
  } else {
    st = store.create(c, parsed);
  }
  switch (st) {
    case Status::Ok: {
      JsonDocument doc;
      organizer::toJson(c, parsed, doc["object"].to<JsonObject>());
      doc["rev"] = store.collectionRev(c);
      return sendJson(s, 200, doc);
    }
    case Status::BadRequest: return sendError(s, 400, "bad_request", "Item id was never issued for this list");
    case Status::LimitReached: return sendError(s, 400, "bad_request", "Collection limit reached");
    case Status::NotFound: return sendError(s, 404, "not_found", "No such object");
    case Status::Conflict: {
      JsonDocument doc;
      doc["error"]["code"] = "conflict";
      doc["error"]["message"] = "Object changed on the reader";
      organizer::toJson(c, current, doc["current"].to<JsonObject>());
      return sendJson(s, 409, doc);
    }
    default: return sendError(s, 500, "internal", "Organizer storage write failed");
  }
}

void handleOrganizerDelete(WebServer& s, const organizer::Coll c) {
  if (static_cast<size_t>(s.clientContentLength()) > kOrganizerBodyMax || !bodyWithin(s, kOrganizerBodyMax)) {
    return sendError(s, 400, "bad_request", "Body larger than 8 KiB");
  }
  JsonDocument in;
  uint32_t id = 0;
  if (!parseBody(s, in) || !in["id"].is<const char*>() || !organizer::hexToId(in["id"].as<const char*>(), id)) {
    return sendError(s, 400, "bad_request", "{\"id\":\"xxxxxxxx\"} required");
  }
  if (!organizerReady(s)) return;
  auto& store = organizerStore();
  bool existed = false;
  if (store.remove(c, id, existed) != organizer::Status::Ok) {
    return sendError(s, 500, "internal", "Organizer storage write failed");
  }
  JsonDocument doc;
  doc["deleted"] = existed ? 1 : 0;
  doc["rev"] = store.collectionRev(c);
  sendJson(s, 200, doc);
}

// ---- Reading position (docs/API_V1.md 4.4) ----------------------------------------------------------------------------
void writeProgressItem(JsonStream& j, const std::string& path, const std::string& id, const BookPosition::Info& info,
                       const bool withExists) {
  j.raw("{\"path\":");
  j.str(path);
  j.raw(",\"bookId\":");
  j.str(id);
  if (withExists) j.raw(info.hasPosition ? ",\"exists\":true" : ",\"exists\":false");
  else j.raw(",\"exists\":true");
  j.raw(",\"title\":");
  j.str(info.title);
  j.raw(",\"author\":");
  j.str(info.author);
  if (info.hasPosition) {
    j.raw(",\"percent\":");
    j.dec1(bookprogress::round1(info.percent));
    if (info.hasSpine) {
      j.raw(",\"spine\":");
      j.num(info.spine);
      j.raw(",\"spineCount\":");
      j.num(info.spineCount);
      j.raw(",\"inSpine\":");
      j.dec4(info.inSpine);
    }
  }
  j.raw("}");
}

void handleProgressBook(WebServer& s) {
  const std::string path = argStd(s, "path");
  if (!validUserPath(path)) return sendError(s, 400, "bad_request", "path required");
  BookPosition::Info info;
  if (!BookPosition::read(path, info)) return sendError(s, 404, "not_found", "No such book");
  std::string id;
  if (!BookPosition::bookId(path, id)) id.clear();
  JsonStream j(s);
  writeProgressItem(j, path, id, info, true);
  j.end();
}

void handleProgressRecent(WebServer& s) {
  // Collect first (a failed book must not leave a half-written array), then stream.
  struct Item {
    std::string path, id;
    BookPosition::Info info;
  };
  std::vector<Item> items;
  const unsigned long started = millis();
  for (const auto& rb : RecentBooksStore::getInstance().getBooks()) {
    if (items.size() >= 20) break;
    Item it;
    it.path = Fb2::resolveOriginalPath(rb.path);
    if (!BookPosition::read(it.path, it.info) || !it.info.hasPosition) continue;
    if (it.info.title.empty()) it.info.title = rb.title;
    if (it.info.author.empty()) it.info.author = rb.author;
    // Hashing reads 64 KiB per book; when it takes too long the remaining ids are left empty (allowed by the spec).
    if (millis() - started < 4000 && !BookPosition::bookId(it.path, it.id)) it.id.clear();
    items.push_back(std::move(it));
  }
  JsonStream j(s);
  j.raw("{\"items\":[");
  for (size_t i = 0; i < items.size(); ++i) {
    if (i) j.raw(",");
    writeProgressItem(j, items[i].path, items[i].id, items[i].info, false);
  }
  j.raw("]}");
  j.end();
}

void handleProgressPost(WebServer& s) {
  JsonDocument in;
  if (!bodyWithin(s, kProgressBodyMax) || !parseBody(s, in)) {
    return sendError(s, 400, "bad_request", "JSON body up to 1 KiB required");
  }
  const std::string path = in["path"].is<const char*>() ? in["path"].as<const char*>() : "";
  if (!validUserPath(path)) return sendError(s, 400, "bad_request", "path required");
  if (!in["percent"].is<float>()) return sendError(s, 400, "bad_request", "percent (number) required");
  const float percent = in["percent"].as<float>();
  if (!(percent >= 0.0f && percent <= 100.0f)) return sendError(s, 400, "bad_request", "percent must be 0..100");
  bool hasSpine = false;
  int spine = 0;
  float inSpine = 0.0f;
  if (!in["spine"].isNull()) {
    if (!in["spine"].is<int>() || in["spine"].as<int>() < 0) return sendError(s, 400, "bad_request", "spine");
    hasSpine = true;
    spine = in["spine"].as<int>();
    if (!in["inSpine"].isNull()) {
      if (!in["inSpine"].is<float>()) return sendError(s, 400, "bad_request", "inSpine");
      inSpine = in["inSpine"].as<float>();
      if (!(inSpine >= 0.0f && inSpine <= 1.0f)) return sendError(s, 400, "bad_request", "inSpine must be 0..1");
    }
  }
  const std::string wantId = in["bookId"].is<const char*>() ? in["bookId"].as<const char*>() : "";
  if (!wantId.empty() && !bookprogress::validBookId(wantId)) return sendError(s, 400, "bad_request", "bookId");

  if (!Storage.exists(path.c_str())) return sendError(s, 404, "not_found", "No such book");
  if (!wantId.empty()) {
    std::string have;
    if (!BookPosition::bookId(path, have)) return sendError(s, 500, "internal", "Book unreadable");
    std::string a = wantId;
    for (auto& c : a) c = static_cast<char>(c >= 'A' && c <= 'F' ? c - 'A' + 'a' : c);
    if (a != have) return sendError(s, 409, "book_mismatch", "The file at this path is a different book");
  }
  float shown = 0.0f;
  bool exact = false;
  switch (BookPosition::apply(path, percent, hasSpine, spine, inSpine, shown, exact)) {
    case BookPosition::ApplyResult::NotFound: return sendError(s, 404, "not_found", "No such book");
    case BookPosition::ApplyResult::Unsupported:
      return sendError(s, 400, "bad_request", "Position cannot be set for this book (format or never opened)");
    case BookPosition::ApplyResult::Failed: return sendError(s, 500, "internal", "Position could not be saved");
    default: break;
  }
  JsonDocument doc;
  doc["applied"] = exact ? "exact" : "approximate";
  doc["percent"] = serialized(String(bookprogress::round1(shown), 1));
  sendJson(s, 200, doc);
}

}  // namespace

// ---- Paired apps -------------------------------------------------------------------------------------------------------
const inkv1::PairStore& pairs() {
  ensureStore();
  return g_store;
}

void reloadPairs() {
  g_storeLoaded = false;
  g_store = inkv1::PairStore();
  ensureStore();
}

bool forgetPair(const std::string& pairId) {
  ensureStore();
  if (!g_store.revoke(pairId)) return false;
  g_sessions.dropPair(pairId);
  saveStore();
  return true;
}

// ---- Server ------------------------------------------------------------------------------------------------------------------
Server::Server() = default;
Server::~Server() { stop(); }

bool Server::begin() {
  if (server_) return true;
  if (WiFi.status() != WL_CONNECTED) return false;
  ensureIdentity();
  ensureStore();
  g_sessions.clear();
  g_window->close();

  server_.reset(new WebServer(80));
  WiFi.setSleep(false);  // same reasoning as the file-transfer server: avoids "unreachable" while idle

  // One middleware: signed routes need a valid InkSig header; everything else is open (pairing/info) or a 404.
  server_->addMiddleware([](WebServer& s, Middleware::Callback next) {
    if (needsSignature(s.uri()) && !checkSignature(s)) return true;
    return next();
  });

  server_->on("/api/v1/info", HTTP_GET, [this] { handleInfo(*server_); });
  server_->on("/api/v1/pair/start", HTTP_POST, [this] { handlePairStart(*server_); });
  server_->on("/api/v1/pair/reveal", HTTP_POST, [this] { handlePairReveal(*server_); });
  server_->on("/api/v1/pair/status", HTTP_GET, [this] { handlePairStatus(*server_); });
  server_->on("/api/v1/session", HTTP_POST, [this] { handleSession(*server_); });
  server_->on("/api/v1/status", HTTP_GET, [this] { handleStatus(*server_); });
  server_->on("/api/v1/diagnostics", HTTP_GET, [this] { handleDiagnostics(*server_); });
  server_->on("/api/v1/pair/revoke", HTTP_POST, [this] { handleRevoke(*server_); });
  server_->on("/api/v1/shelves", HTTP_GET, [this] { handleShelvesGet(*server_); });
  server_->on("/api/v1/shelves", HTTP_POST, [this] { handleShelvesPost(*server_); });
  server_->on("/api/v1/vocab", HTTP_GET, [this] { handleVocabGet(*server_); });
  server_->on("/api/v1/vocab/delete", HTTP_POST, [this] { handleVocabDelete(*server_); });
  server_->on("/api/v1/progress/book", HTTP_GET, [this] { handleProgressBook(*server_); });
  server_->on("/api/v1/progress/recent", HTTP_GET, [this] { handleProgressRecent(*server_); });
  server_->on("/api/v1/progress", HTTP_POST, [this] { handleProgressPost(*server_); });
  server_->on("/api/v1/organizer", HTTP_GET, [this] { handleOrganizerRevs(*server_); });
  server_->on("/api/v1/organizer/notes", HTTP_GET, [this] { handleOrganizerGet(*server_, organizer::Coll::Notes); });
  server_->on("/api/v1/organizer/lists", HTTP_GET, [this] { handleOrganizerGet(*server_, organizer::Coll::Lists); });
  server_->on("/api/v1/organizer/events", HTTP_GET, [this] { handleOrganizerGet(*server_, organizer::Coll::Events); });
  server_->on("/api/v1/organizer/notes/put", HTTP_POST, [this] { handleOrganizerPut(*server_, organizer::Coll::Notes); });
  server_->on("/api/v1/organizer/lists/put", HTTP_POST, [this] { handleOrganizerPut(*server_, organizer::Coll::Lists); });
  server_->on("/api/v1/organizer/events/put", HTTP_POST,
              [this] { handleOrganizerPut(*server_, organizer::Coll::Events); });
  server_->on("/api/v1/organizer/notes/delete", HTTP_POST,
              [this] { handleOrganizerDelete(*server_, organizer::Coll::Notes); });
  server_->on("/api/v1/organizer/lists/delete", HTTP_POST,
              [this] { handleOrganizerDelete(*server_, organizer::Coll::Lists); });
  server_->on("/api/v1/organizer/events/delete", HTTP_POST,
              [this] { handleOrganizerDelete(*server_, organizer::Coll::Events); });
  server_->onNotFound([this] { sendError(*server_, 404, "not_found", "No such route"); });

  const char* headers[] = {"Authorization", "X-Ink-Body-Sha256"};
  server_->collectHeaders(headers, 2);
  server_->begin();

  MDNS.end();
  if (MDNS.begin(HOSTNAME)) {
    MDNS.addService("inkoptimum", "tcp", 80);
    MDNS.addServiceTxt("inkoptimum", "tcp", "id", inkv1::toHex(g_deviceId).c_str());
    MDNS.addServiceTxt("inkoptimum", "tcp", "api", "1");
    MDNS.addServiceTxt("inkoptimum", "tcp", "dev", deviceKind());
    MDNS.addServiceTxt("inkoptimum", "tcp", "pair", "0");
    announcedPair_ = false;
  } else {
    LOG_ERR("CV1", "mDNS failed to start");
  }
  LOG_INF("CV1", "Phone link server on http://%s/", WiFi.localIP().toString().c_str());
  return true;
}

void Server::stop() {
  if (!server_) return;
  server_->stop();
  server_.reset();
  MDNS.end();
  g_sessions.clear();
  if (g_window) g_window->close();
}

void Server::publishPairFlag() {
  const bool open = g_window->isOpen(millis());
  if (open == announcedPair_) return;
  announcedPair_ = open;
  MDNS.addServiceTxt("inkoptimum", "tcp", "pair", open ? "1" : "0");  // replaces the previous value
}

void Server::loop() {
  if (!server_) return;
  server_->handleClient();
  g_window->tick(millis());
  publishPairFlag();
}

bool Server::openPairing() {
  if (!server_) return false;
  const bool ok = g_window->open(millis());
  publishPairFlag();
  return ok;
}

void Server::closePairing() {
  if (!server_) return;
  g_window->close();
  publishPairFlag();
}

inkv1::PairWindow& Server::window() { return *g_window; }

void Server::confirmPairing() {
  if (!server_) return;
  ensureStore();
  if (g_window->confirm(g_store, millis(), kRng)) saveStore();
  publishPairFlag();
}

void Server::rejectPairing() {
  if (!server_) return;
  g_window->reject(millis());
  publishPairFlag();
}

}  // namespace companionv1
