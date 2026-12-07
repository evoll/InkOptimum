#pragma once
// Companion API v1, stage 0 (docs/API_V1.md in inkoptimum-app, FIRMWARE_STAGE0.md): pairing by comparing a short code
// on two screens (X25519 + SAS), sessions, and HMAC request signing. Pure logic with no Arduino dependencies: the
// caller supplies entropy and the clock (a millis()-style uint32), so it runs the same on the device and in native
// tests. All "raw" strings are byte strings.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace inkv1 {

using Rng = std::function<void(uint8_t* out, size_t len)>;

// ---- Encodings (API_V1 §3.7) ----------------------------------------------------------------------------------
std::string toHex(const std::string& raw);                   // lower case
bool fromHex(const std::string& hex, std::string& raw);      // accepts upper/lower case, even length
std::string b64(const std::string& raw);                     // standard alphabet, with padding (JSON fields)
bool unb64(const std::string& text, std::string& raw);       // strict: padding required, no stray characters
std::string b64u(const std::string& raw);                    // URL alphabet, no padding (Authorization header)
bool unb64u(const std::string& text, std::string& raw);

// ---- Primitives -----------------------------------------------------------------------------------------------
std::string sha256(const std::string& data);  // 32 raw bytes
std::string hmacSha256(const std::string& key, const std::string& msg);
std::string hkdfSha256(const std::string& ikm, const std::string& salt, const std::string& info, size_t len);
bool constantTimeEqual(const std::string& a, const std::string& b);
void wipe(std::string& secret);

// SHA-256(mac || "inkoptimum")[0:8]; `mac6` is the 6 raw station-MAC bytes.
std::string deviceIdFromMac(const std::string& mac6);

// X25519 (RFC 7748). Public key for a private key; shared secret (false when the result is all zero, i.e. the peer sent
// a low-order point).
std::string x25519PublicKey(const std::string& priv32);
bool x25519Shared(const std::string& priv32, const std::string& peerPub32, std::string& shared32);

// ---- Pairing math ---------------------------------------------------------------------------------------------
struct PairKeys {
  std::string transcript;  // 32 raw
  std::string K;           // 32 raw, the long-term pairing secret
  std::string sas;         // "ddd ddd"
  std::string proof;       // 32 raw: HMAC(K, "ink-pair-ok" || transcript)
};
// Both sides compute the same values. Returns false for a rejected (all-zero) shared secret.
bool derivePairKeys(const std::string& priv32, const std::string& peerPub32, const std::string& appPub,
                    const std::string& devPub, const std::string& deviceId, PairKeys& out);
std::string sasText(const std::string& sasRaw4);  // 4 raw bytes -> "ddd ddd"

// ---- Sessions / signing ---------------------------------------------------------------------------------------
std::string sessionRequestMac(const std::string& K, const std::string& cnonce);                           // "ink-sess"
std::string sessionResponseMac(const std::string& K, const std::string& cnonce, const std::string& snonce);  // "ink-sess-r"
std::string sessionKey(const std::string& K, const std::string& cnonce, const std::string& snonce);       // "ink-req"
std::string canonicalRequest(uint64_t ctr, const std::string& method, const std::string& pathAndQuery,
                             const std::string& bodySha256Hex);
std::string signRequest(const std::string& SK, uint64_t ctr, const std::string& method,
                        const std::string& pathAndQuery, const std::string& bodySha256Hex);

// The Arduino WebServer keeps only the decoded query arguments, not the request line, so the signed "path and query" is
// rebuilt from them: "key=value" joined by '&' in the order received, keys and values percent-encoded with everything
// outside A-Z a-z 0-9 - . _ ~ as upper-case %XX and a space as '+' (what Dart's Uri(queryParameters:) produces).
// Clients must sign this form. Empty when there are no arguments.
std::string canonicalQuery(const std::vector<std::pair<std::string, std::string>>& decodedArgs);

struct AuthHeader {
  std::string sid;  // raw 4 bytes
  uint64_t ctr = 0;
  std::string sig;  // raw 32 bytes
};
// "InkSig sid=<b64u>,ctr=<n>,sig=<b64u>"; false for any malformed value.
bool parseAuthorization(const std::string& value, AuthHeader& out);

// ---- Pair store (up to 4 apps, kept in a hidden SD file) ----------------------------------------------------------
struct PairRecord {
  std::string pairId;  // 8 hex chars (4 random bytes)
  std::string name;    // printable, <= 40 bytes, no tab/newline
  std::string K;       // 32 raw
  uint32_t createdAt = 0;  // informational only (devices may not know the time)
};

class PairStore {
 public:
  static constexpr size_t kMax = 4;
  // Adds a record; the oldest is dropped when full. False when K is not 32 bytes or the id is not 8 hex chars.
  bool add(const PairRecord& rec);
  const PairRecord* find(const std::string& pairId) const;
  bool revoke(const std::string& pairId);
  const std::vector<PairRecord>& all() const { return records_; }
  // "pairId\tname\tKhex\tcreatedAt\n" per line; load() skips malformed lines and returns how many were kept.
  std::string serialize() const;
  size_t load(const std::string& text);

 private:
  std::vector<PairRecord> records_;
};

std::string sanitizeAppName(const std::string& name);

// ---- Pairing window -----------------------------------------------------------------------------------------------
// Opened by the user on the reader (120 s). One pairing session at a time. Three failures in a row (rejected, expired,
// wrong commit) lock pairing for 5 minutes.
class PairWindow {
 public:
  static constexpr uint32_t kWindowMs = 120000;
  static constexpr uint32_t kLockoutMs = 300000;
  static constexpr int kMaxFailures = 3;

  enum class State : uint8_t { Closed, AwaitingReveal, AwaitingConfirm, Confirmed, Rejected, Expired, Locked };
  enum class Error : uint8_t { None, Closed, Locked, Busy, BadRequest, UnknownSid };

  explicit PairWindow(std::string deviceId) : deviceId_(std::move(deviceId)) {}

  // User action on the reader. False while locked out.
  bool open(uint32_t now);
  void close();
  bool isOpen(uint32_t now) const;
  bool locked(uint32_t now) const;
  uint32_t lockedRemainingMs(uint32_t now) const;

  struct StartReply {
    std::string sid;     // raw 8 bytes
    std::string devPub;  // raw 32 bytes
  };
  Error start(const std::string& appName, const std::string& commit32, uint32_t now, const Rng& rng, StartReply& out);
  Error reveal(const std::string& sid, const std::string& appPub, uint32_t now);

  struct StatusReply {
    State state = State::Closed;
    std::string pairId;  // when Confirmed
    std::string proof;   // raw 32 bytes, when Confirmed
  };
  Error status(const std::string& sid, uint32_t now, StatusReply& out);

  // Reader-side UI. `pending()` is true while the SAS must be shown (state AwaitingConfirm).
  bool pending(uint32_t now);
  const std::string& sas() const { return sas_; }
  const std::string& appName() const { return appName_; }
  // Confirm: stores the record into `store` and returns true. Reject: counts a failure.
  bool confirm(PairStore& store, uint32_t now, const Rng& rng, uint32_t createdAt = 0);
  void reject(uint32_t now);

  // What the on-screen state is: advances expiry, so call it from the UI loop. Returns true when something visible changed.
  bool tick(uint32_t now);
  State state() const { return state_; }
  // Counter of changes of the visible state, so a screen knows when to repaint.
  uint32_t revision() const { return revision_; }

 private:
  void burn(uint32_t now, State terminal, bool countFailure);
  void clearSecrets();
  void noteFailure(uint32_t now);
  bool windowOver(uint32_t now) const;

  std::string deviceId_;
  State state_ = State::Closed;
  uint32_t windowEnd_ = 0;
  bool hasWindow_ = false;
  uint32_t lockedUntil_ = 0;
  bool hasLock_ = false;
  int failures_ = 0;
  uint32_t revision_ = 0;

  std::string sid_, commit_, appName_, devPriv_, devPub_, appPub_, sas_;
  PairKeys keys_;
  std::string pairId_, proof_;
};

// ---- Sessions ---------------------------------------------------------------------------------------------------------
class Sessions {
 public:
  static constexpr size_t kMax = 2;
  static constexpr uint32_t kTtlSeconds = 600;

  enum class Verdict : uint8_t { Ok, Unauthorized, SessionExpired };

  struct OpenReply {
    std::string sid;     // raw 4 bytes
    std::string snonce;  // raw 16 bytes
    std::string mac;     // raw 32 bytes (server proof)
  };
  // POST /session. Unknown pairId and a wrong mac are indistinguishable (false).
  bool open(const PairStore& store, const std::string& pairId, const std::string& cnonce, const std::string& mac,
            uint32_t now, const Rng& rng, OpenReply& out);

  // Checks a signed request in the order: header -> session -> ctr -> HMAC (constant time). The counter only advances on success.
  Verdict verify(const std::string& authorizationHeader, const std::string& method, const std::string& pathAndQuery,
                 const std::string& bodySha256Hex, uint32_t now, std::string* pairIdOut = nullptr);

  void dropPair(const std::string& pairId);
  void clear();
  size_t count() const { return sessions_.size(); }

 private:
  struct Session {
    std::string sid, SK, pairId;
    uint64_t lastCtr = 0;
    uint32_t lastUsed = 0;
  };
  void purgeExpired(uint32_t now);
  std::vector<Session> sessions_;
};

const char* stateName(PairWindow::State s);

}  // namespace inkv1
