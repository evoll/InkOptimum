#pragma once

#include <LocalsendHttp.h>
#include <LocalsendService.h>
#include <NetworkClient.h>
#include <NetworkServer.h>
#include <NetworkUdp.h>

#include <cstdint>
#include <memory>
#include <string>

#include "activities/Activity.h"

// Receives files from the LocalSend app on a phone or computer of the same Wi-Fi network, into /Received.
// Every transfer is confirmed on the reader. Plain HTTP: "Encryption" must be off in the sender.
// Protocol core: lib/Localsend. https://github.com/localsend/protocol
class LocalSendActivity final : public Activity {
 public:
  explicit LocalSendActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("LocalSend", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }
  bool skipLoopDelay() override { return state == State::Waiting; }

 private:
  enum class State : uint8_t { Connecting, Waiting, Confirm, Receiving, Failed };

  State state = State::Connecting;
  LocalsendService service;
  std::unique_ptr<NetworkServer> server;
  NetworkUDP udp;
  NetworkClient pending;  // the sender waiting for our yes or no
  char fingerprint[17] = {};
  std::string ssid;
  std::string ip;
  std::string sender;
  std::string currentFile;
  std::string lastError;
  int offeredCount = 0;
  int skippedCount = 0;
  uint64_t offeredBytes = 0;
  unsigned received = 0;
  uint32_t pendingSince = 0;
  uint32_t lastAnnounceMs = 0;
  int announcesLeft = 0;
  uint32_t deadline = 0;  // for the headers and JSON bodies of one request; 0 while a file streams
  bool abortRequested = false;

  void startServices();
  void stopServices();
  void sendAnnounce(bool announce);
  void pollDiscovery();
  void serveClient(NetworkClient& client);
  void handlePrepare(NetworkClient& client, uint64_t length);
  void handleUpload(NetworkClient& client, const char* target, uint64_t length, bool chunked, const char* clientIp);
  void answerPending(bool accept);

  bool waitForData(NetworkClient& client, uint32_t stallStart);
  bool readLine(NetworkClient& client, char* out, size_t cap);
  bool drain(NetworkClient& client, uint64_t length);
  static void reply(NetworkClient& client, int code, const char* body = nullptr, size_t length = 0);
};
