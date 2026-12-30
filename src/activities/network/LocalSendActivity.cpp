#include "LocalSendActivity.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_random.h>

#include <algorithm>
#include <new>

#include "LibraryIndex.h"
#include "MappedInputManager.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "WifiSelectionActivity.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr char ALIAS[] = "InkOptimum";
constexpr uint16_t PORT = 53317;
constexpr char FOLDER[] = "/Received";
constexpr char PART_PATH[] = "/Received/.localsend.part";
constexpr uint64_t JSON_LIMIT = 64 * 1024;
constexpr uint64_t KEEP_FREE_BYTES = 8ULL * 1024 * 1024;
constexpr uint32_t STALL_MS = 5000;
constexpr uint32_t REQUEST_MS = 20000;
// Shorter than the session's idle timeout (60 s), so an accepted session is still alive.
constexpr uint32_t CONFIRM_MS = 45000;
constexpr uint32_t ANNOUNCE_MS = 3000;
constexpr size_t CHUNK = 4096;

uint32_t hardwareRandom() { return esp_random(); }

// Feeds ArduinoJson from the request body without holding the body in memory.
struct BodyReader {
  NetworkClient& client;
  uint64_t left;
  uint32_t deadline;

  int read() {
    const uint32_t start = millis();
    while (left > 0) {
      if (client.available() > 0) {
        --left;
        return client.read();
      }
      if (!client.connected() || millis() - start > STALL_MS || static_cast<int32_t>(millis() - deadline) > 0) break;
      delay(2);
    }
    return -1;
  }
  size_t readBytes(char* out, const size_t length) {
    size_t n = 0;
    for (int c; n < length && (c = read()) >= 0; ++n) out[n] = static_cast<char>(c);
    return n;
  }
};

std::string printable(const char* text, const size_t limit) {
  std::string out;
  for (const char* p = text; *p && out.size() < limit; ++p) {
    if (static_cast<unsigned char>(*p) >= 0x20) out += *p;
  }
  // Do not end in the middle of a UTF-8 character.
  if (*text && out.size() == limit) {
    while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) out.pop_back();
    if (!out.empty() && static_cast<unsigned char>(out.back()) >= 0xC0) out.pop_back();
  }
  return out;
}

Rect buttonRect(const GfxRenderer& renderer, const bool accept) {
  const int width = renderer.getScreenWidth();
  const int buttonW = (width - 52) / 2;
  return Rect{accept ? 32 + buttonW : 20, renderer.getScreenHeight() - 130, buttonW, 56};
}
}  // namespace

void LocalSendActivity::onEnter() {
  Activity::onEnter();
  {
    // The render task may be drawing with the SD font that is about to be freed.
    RenderLock lock(RenderLock::Mode::IfNotHeld);
    sdFontSystem.releaseLoadedFont(renderer);
  }
  state = State::Connecting;
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput, true),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) {
                             onGoHome();
                             return;
                           }
                           const auto& wifi = std::get<WifiResult>(result.data);
                           ssid = wifi.ssid;
                           ip = wifi.ip;
                           startServices();
                         });
}

void LocalSendActivity::onExit() {
  Activity::onExit();
  stopServices();
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    // The same as after the web file transfer: X3/X4 restart to get their memory back.
    if (!BoardConfig::isX4Pro()) silentRestart();
  }
}

void LocalSendActivity::startServices() {
  const uint64_t mac = ESP.getEfuseMac();
  snprintf(fingerprint, sizeof(fingerprint), "%04x%08x", static_cast<unsigned>(mac >> 32),
           static_cast<unsigned>(mac & 0xFFFFFFFF));
  service.begin(ALIAS, fingerprint, PORT, &hardwareRandom);
  Storage.mkdir(FOLDER);
  Storage.remove(PART_PATH);
  server.reset(new (std::nothrow) NetworkServer(PORT));
  if (server) server->begin();
  if (!server || !*server || !udp.beginMulticast(IPAddress(224, 0, 0, 167), PORT)) {
    LOG_ERR("LSEND", "Cannot start the receiver");
    stopServices();
    state = State::Failed;
  } else {
    server->setNoDelay(true);
    // Modem sleep loses multicast discovery packets and slows the transfer.
    WiFi.setSleep(false);
    sendAnnounce(true);
    announcesLeft = 2;
    lastAnnounceMs = millis();
    state = State::Waiting;
  }
  requestUpdate();
}

void LocalSendActivity::stopServices() {
  if (pending) pending.stop();
  udp.stop();
  if (server) server->end();
  server.reset();
  service.endSession();
}

void LocalSendActivity::sendAnnounce(const bool announce) {
  char body[384];
  const size_t n = service.buildAnnounce(body, sizeof(body), announce);
  if (n == 0 || !udp.beginPacket(IPAddress(224, 0, 0, 167), PORT)) return;
  udp.write(reinterpret_cast<const uint8_t*>(body), n);
  udp.endPacket();
}

void LocalSendActivity::pollDiscovery() {
  if (udp.parsePacket() > 0) {
    char packet[512];
    const int n = udp.read(packet, sizeof(packet) - 1);
    udp.clear();
    if (n > 0) {
      packet[n] = 0;
      if (strstr(packet, "\"announce\":true") && !strstr(packet, fingerprint)) sendAnnounce(false);
    }
  }
  // Repeated a few times for a sender that was opened just after us.
  if (announcesLeft > 0 && millis() - lastAnnounceMs >= ANNOUNCE_MS) {
    sendAnnounce(true);
    --announcesLeft;
    lastAnnounceMs = millis();
  }
}

// Waits for the next bytes of a body or header. Back on the reader stops the request.
bool LocalSendActivity::waitForData(NetworkClient& client, const uint32_t stallStart) {
  mappedInput.update();
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) abortRequested = true;
  if (abortRequested) return false;
  if (deadline != 0 && static_cast<int32_t>(millis() - deadline) > 0) return false;
  if (client.available() > 0) return true;
  if (!client.connected() || millis() - stallStart > STALL_MS) return false;
  delay(2);
  return true;
}

bool LocalSendActivity::readLine(NetworkClient& client, char* out, const size_t cap) {
  size_t n = 0;
  uint32_t stallStart = millis();
  while (n + 1 < cap) {
    if (client.available() > 0) {
      const int c = client.read();
      if (c < 0) return false;
      if (c == '\n') {
        if (n > 0 && out[n - 1] == '\r') --n;
        out[n] = 0;
        return true;
      }
      out[n++] = static_cast<char>(c);
      continue;
    }
    if (!waitForData(client, stallStart)) return false;
  }
  return false;
}

bool LocalSendActivity::drain(NetworkClient& client, uint64_t length) {
  if (length > JSON_LIMIT) return false;
  BodyReader body{client, length, deadline};
  while (body.left > 0) {
    if (body.read() < 0) return false;
  }
  return true;
}

void LocalSendActivity::reply(NetworkClient& client, const int code, const char* body, const size_t length) {
  char head[160];
  const int n = snprintf(head, sizeof(head),
                         "HTTP/1.1 %d %s\r\nContent-Type: application/json\r\nContent-Length: %u\r\n"
                         "Connection: close\r\n\r\n",
                         code, reasonPhrase(code), static_cast<unsigned>(length));
  if (n <= 0) return;
  client.write(reinterpret_cast<const uint8_t*>(head), n);
  if (body && length > 0) client.write(reinterpret_cast<const uint8_t*>(body), length);
}

void LocalSendActivity::serveClient(NetworkClient& client) {
  client.setNoDelay(true);
  abortRequested = false;
  deadline = millis() + REQUEST_MS;
  const std::string clientIp = client.remoteIP().toString().c_str();

  // 0x16 opens a TLS handshake: the sender has encryption on, which would otherwise only time out here.
  const uint32_t opened = millis();
  while (client.available() <= 0) {
    if (!waitForData(client, opened)) return;
  }
  if (client.peek() == 0x16) {
    lastError = tr(STR_LOCALSEND_SENDER_ENCRYPTED);
    requestUpdate();
    return;
  }

  char line[384];
  char method[8];
  char target[MAX_TARGET_LEN + 1];
  if (!readLine(client, line, sizeof(line)) ||
      !localsendParseRequestLine(line, method, sizeof(method), target, sizeof(target))) {
    return;
  }
  LocalsendHeaderParser headers;
  for (;;) {
    if (!readLine(client, line, sizeof(line))) return;
    const HeaderFeed fed = headers.feed(line);
    if (fed == HeaderFeed::Done) break;
    if (fed == HeaderFeed::Overflow) return reply(client, 400);
  }
  const LocalsendRoute route = matchLocalsendRoute(method, target);
  if (headers.invalid || (headers.chunked && route != LocalsendRoute::Upload)) return reply(client, 400);

  char info[384];
  switch (route) {
    case LocalsendRoute::Register:
    case LocalsendRoute::Info: {
      if (!drain(client, headers.contentLength)) return;
      const size_t n = service.buildInfo(info, sizeof(info));
      return reply(client, n ? 200 : 500, info, n);
    }
    case LocalsendRoute::PrepareUpload:
      return handlePrepare(client, headers.contentLength);
    case LocalsendRoute::Upload:
      return handleUpload(client, target, headers.contentLength, headers.chunked, clientIp.c_str());
    case LocalsendRoute::Cancel: {
      char sid[17];
      if (queryParam(target, "sessionId", sid, sizeof(sid))) service.cancel(sid, clientIp.c_str());
      return reply(client, 200);
    }
    case LocalsendRoute::Unknown:
      return reply(client, 404);
  }
}

void LocalSendActivity::handlePrepare(NetworkClient& client, const uint64_t length) {
  if (length == 0 || length > JSON_LIMIT) return reply(client, 400);
  // Only the fields used here are kept: previews and metadata stay off the heap.
  JsonDocument filter;
  filter["info"]["alias"] = true;
  filter["files"]["*"]["id"] = true;
  filter["files"]["*"]["fileName"] = true;
  filter["files"]["*"]["size"] = true;
  JsonDocument doc;
  BodyReader body{client, length, deadline};
  if (deserializeJson(doc, body, DeserializationOption::Filter(filter)) != DeserializationError::Ok ||
      !doc["files"].is<JsonObject>()) {
    return reply(client, 400);
  }
  while (body.left > 0 && body.read() >= 0) {
  }

  LocalsendIncomingFile incoming[LocalsendService::MAX_FILES];
  int count = 0;
  int totalFiles = 0;
  uint64_t bytes = 0;
  for (JsonPair item : doc["files"].as<JsonObject>()) {
    ++totalFiles;
    if (count >= LocalsendService::MAX_FILES) continue;
    JsonObject file = item.value().as<JsonObject>();
    if (file.isNull()) continue;
    const uint64_t size = file["size"].as<uint64_t>();
    incoming[count++] = {file["id"] | item.key().c_str(), file["fileName"] | "", size};
    bytes += std::min(size, LocalsendService::MAX_FILE_BYTES);
  }
  const uint64_t total = Storage.getCardTotalBytes();
  const uint64_t used = Storage.getCardUsedBytes();
  if (total > 0 && used > 0 && used <= total && total - used < bytes + KEEP_FREE_BYTES) {
    lastError = tr(STR_SD_CARD_FULL);
    requestUpdate();
    return reply(client, 500);
  }

  const std::string clientIp = client.remoteIP().toString().c_str();
  switch (service.prepareUpload(incoming, count, millis(), clientIp.c_str())) {
    case LocalsendPrepareStatus::NoFiles:
      return reply(client, 204);
    case LocalsendPrepareStatus::Invalid:
      return reply(client, 400);
    case LocalsendPrepareStatus::Busy:
      return reply(client, 409);
    case LocalsendPrepareStatus::Ok:
      break;
  }
  offeredCount = count;
  // Files past the limit are not accepted: the question says how many of the offered ones are.
  skippedCount = totalFiles - count;
  offeredBytes = bytes;
  sender = printable(doc["info"]["alias"] | "?", 40);
  currentFile = printable(incoming[0].fileName, 120);
  lastError.clear();
  pending = client;  // answered from loop(), after the user has decided
  pendingSince = millis();
  state = State::Confirm;
  requestUpdate();
}

void LocalSendActivity::answerPending(const bool accept) {
  if (accept) {
    char body[3 * 1024];
    const size_t n = service.buildPrepareResponse(body, sizeof(body));
    reply(pending, n ? 200 : 500, body, n);
  } else {
    reply(pending, 403);
    service.endSession();
  }
  pending.stop();
  state = State::Waiting;
  requestUpdate();
}

void LocalSendActivity::handleUpload(NetworkClient& client, const char* target, const uint64_t length,
                                     const bool chunked, const char* clientIp) {
  char sid[17], fileId[65], token[17];
  if (!queryParam(target, "sessionId", sid, sizeof(sid)) || !queryParam(target, "fileId", fileId, sizeof(fileId)) ||
      !queryParam(target, "token", token, sizeof(token))) {
    return reply(client, 400);
  }
  const LocalsendFileEntry* entry = service.validateUpload(sid, fileId, token, millis(), clientIp);
  if (!entry) return reply(client, 403);
  if (!chunked && length != entry->size) return reply(client, 400);

  std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[CHUNK]);
  HalFile out;
  if (!buffer || !Storage.openFileForWrite("LSEND", PART_PATH, out)) return reply(client, 500);

  state = State::Receiving;
  currentFile = entry->fileName;
  requestUpdateAndWait();

  // A file has no overall time limit, only the stall timeout.
  deadline = 0;
  uint64_t written = 0;
  bool ok = true;
  bool complete = !chunked && length == 0;
  LocalsendChunkDecoder decoder(entry->size);
  uint32_t stallStart = millis();
  for (unsigned round = 0; ok && !complete; ++round) {
    if (!waitForData(client, stallStart)) {
      ok = false;
      break;
    }
    if (client.available() <= 0) continue;
    const size_t want = chunked ? CHUNK : static_cast<size_t>(std::min<uint64_t>(CHUNK, length - written));
    const int n = client.read(buffer.get(), want);
    if (n <= 0) {
      ok = false;
      break;
    }
    stallStart = millis();
    size_t produced = static_cast<size_t>(n);
    ChunkFeed fed = ChunkFeed::NeedInput;
    if (chunked) {
      size_t consumed = 0;
      fed = decoder.feed(buffer.get(), produced, &consumed, buffer.get(), CHUNK, &produced);
      ok = fed != ChunkFeed::Invalid && (fed == ChunkFeed::Complete || consumed == static_cast<size_t>(n));
    }
    if (ok && produced > 0) {
      ok = out.write(buffer.get(), produced) == produced;
      written += produced;
    }
    complete = chunked ? fed == ChunkFeed::Complete : written == length;
    if ((round & 15) == 15) delay(1);  // let the idle task run during a long file
  }
  ok = out.close() && ok && complete && written == entry->size;

  std::string path;
  for (int index = 0; ok && index < 100; ++index) {
    char name[160];
    if (!LocalsendService::makeCollisionName(entry->fileName, name, sizeof(name), index)) break;
    const std::string candidate = std::string(FOLDER) + "/" + name;
    if (Storage.exists(candidate.c_str())) continue;
    if (Storage.rename(PART_PATH, candidate.c_str())) path = candidate;
    break;
  }
  if (path.empty()) {
    Storage.remove(PART_PATH);
    service.endSession();
    lastError = tr(STR_LOCALSEND_FAILED);
    reply(client, 500);
  } else {
    service.markReceived(entry->id, millis());
    ++received;
    LibraryIndex::markDirty();
    reply(client, 200);
    LOG_INF("LSEND", "Received %s (%u bytes)", path.c_str(), static_cast<unsigned>(written));
  }
  state = State::Waiting;
  requestUpdate();
}

void LocalSendActivity::loop() {
  if (state == State::Connecting) return;

  bool back = mappedInput.wasPressed(MappedInputManager::Button::Back);
  bool accept = mappedInput.wasReleased(MappedInputManager::Button::Confirm);
  if (state == State::Confirm && mappedInput.hasTouch()) {
    const Rect yes = buttonRect(renderer, true);
    const Rect no = buttonRect(renderer, false);
    accept = accept || mappedInput.wasTapInRect(yes.x, yes.y, yes.width, yes.height);
    back = back || mappedInput.wasTapInRect(no.x, no.y, no.width, no.height);
  }

  if (state == State::Confirm) {
    pollDiscovery();
    if (accept) {
      answerPending(true);
    } else if (back || !pending.connected() || millis() - pendingSince > CONFIRM_MS) {
      answerPending(false);
    }
    return;
  }

  // Back while a request was being read has already stopped that request; it does not also leave the screen.
  if (back) {
    onGoHome();
    return;
  }
  if (state != State::Waiting) return;
  if (WiFi.status() != WL_CONNECTED) {
    stopServices();
    state = State::Failed;
    requestUpdate();
    return;
  }
  pollDiscovery();
  NetworkClient client = server->accept();
  if (client) {
    serveClient(client);
    // A client kept in `pending` shares the socket and must stay open.
    if (state != State::Confirm) client.stop();
  }
}

void LocalSendActivity::render(RenderLock&&) {
  if (state == State::Connecting) return;  // the Wi-Fi screen draws itself
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, "LocalSend");

  constexpr int side = 24;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID) + 6;
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
  const auto line = [&](const std::string& text) {
    const std::string shown = renderer.truncatedText(UI_10_FONT_ID, text.c_str(), width - side * 2);
    renderer.drawText(UI_10_FONT_ID, side, y, shown.c_str());
    y += lineHeight;
  };
  const char* confirmLabel = "";
  const char* backLabel = tr(STR_BACK);

  if (state == State::Failed) {
    line(tr(STR_LOCALSEND_FAILED));
  } else if (state == State::Confirm) {
    char summary[64];
    const auto kilobytes = static_cast<unsigned>((offeredBytes + 1023) / 1024);
    if (skippedCount > 0) {
      snprintf(summary, sizeof(summary), "%d / %d, %u KB", offeredCount, offeredCount + skippedCount, kilobytes);
    } else {
      snprintf(summary, sizeof(summary), "%d / %u KB", offeredCount, kilobytes);
    }
    line(tr(STR_LOCALSEND_INCOMING));
    y += lineHeight / 2;
    line(sender);
    line(summary);
    line(currentFile);
    if (skippedCount > 0) line(tr(STR_LOCALSEND_TOO_MANY));
    confirmLabel = tr(STR_LOCALSEND_ACCEPT);
    backLabel = tr(STR_LOCALSEND_REJECT);
    if (mappedInput.hasTouch()) {
      for (const bool yes : {false, true}) {
        const Rect r = buttonRect(renderer, yes);
        renderer.drawRect(r.x, r.y, r.width, r.height);
        const char* label = yes ? confirmLabel : backLabel;
        renderer.drawText(UI_10_FONT_ID, r.x + (r.width - renderer.getTextWidth(UI_10_FONT_ID, label)) / 2,
                          r.y + (r.height - renderer.getLineHeight(UI_10_FONT_ID)) / 2, label);
      }
    }
  } else {
    line(ssid + "  " + ip);
    line(std::string("InkOptimum  ->  ") + FOLDER);
    y += lineHeight / 2;
    line(tr(STR_LOCALSEND_ENCRYPTION));
    y += lineHeight / 2;
    if (state == State::Receiving) {
      line(tr(STR_LOCALSEND_RECEIVING));
      line(currentFile);
    } else {
      line(tr(STR_LOCALSEND_WAITING));
    }
    if (received > 0) {
      char text[64];
      snprintf(text, sizeof(text), "%s: %u", tr(STR_LOCALSEND_RECEIVED), received);
      line(text);
    }
    if (!lastError.empty()) line(lastError);
  }

  const auto labels = mappedInput.mapLabels(backLabel, confirmLabel, "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
