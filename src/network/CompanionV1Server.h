#pragma once
// Companion API v1 server ("Phone link" mode): docs/API_V1.md and docs/FIRMWARE_STAGE0.md. A separate HTTP server on
// port 80 that registers only /api/v1/* routes, so the unauthenticated /api/* routes and WebDAV of the file-transfer
// server are never reachable while a phone is linked. Everything except the pairing/info routes needs an HMAC
// signature (middleware). The protocol logic itself lives in lib/CompanionV1 (native-tested).

#include <CompanionV1.h>

#include <memory>
#include <string>

class WebServer;

namespace companionv1 {

class Server {
 public:
  Server();
  ~Server();

  // False when there is no network. Starts the HTTP server and announces _inkoptimum._tcp over mDNS.
  bool begin();
  void stop();
  bool running() const { return server_ != nullptr; }
  // Call from the activity loop: serves one request and advances timers.
  void loop();

  // Pairing window control (reader screen).
  bool openPairing();
  void closePairing();
  inkv1::PairWindow& window();
  void confirmPairing();
  void rejectPairing();

 private:
  void publishPairFlag();
  std::unique_ptr<WebServer> server_;
  bool announcedPair_ = false;
};

// Paired apps (hidden file under /.inkopt, refused by web_access::isSecretPath). The Linked devices screen edits it
// without a running server.
const inkv1::PairStore& pairs();
void reloadPairs();
bool forgetPair(const std::string& pairId);  // also ends that app's live sessions

}  // namespace companionv1
