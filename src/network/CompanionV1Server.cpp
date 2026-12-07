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

#include "diagnostics/DiagnosticManager.h"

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
bool needsSignature(const String& uri) {
  return uri == "/api/v1/status" || uri == "/api/v1/diagnostics" || uri == "/api/v1/pair/revoke";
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
  doc["features"].to<JsonArray>();  // stage 0: only info/status/diagnostics/revoke, nothing else is advertised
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
