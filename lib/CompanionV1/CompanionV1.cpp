#include "CompanionV1.h"

#include <XtAppUtil.h>
#include <monocypher.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace inkv1 {

// ---- Encodings ---------------------------------------------------------------------------------------------------
std::string toHex(const std::string& raw) {
  static const char* d = "0123456789abcdef";
  std::string out;
  out.reserve(raw.size() * 2);
  for (const unsigned char c : raw) {
    out.push_back(d[c >> 4]);
    out.push_back(d[c & 15]);
  }
  return out;
}

static int hexVal(const char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool fromHex(const std::string& hex, std::string& raw) {
  if (hex.size() % 2 != 0) return false;
  std::string out;
  out.reserve(hex.size() / 2);
  for (size_t i = 0; i < hex.size(); i += 2) {
    const int a = hexVal(hex[i]);
    const int b = hexVal(hex[i + 1]);
    if (a < 0 || b < 0) return false;
    out.push_back(static_cast<char>((a << 4) | b));
  }
  raw = std::move(out);
  return true;
}

static std::string b64Encode(const std::string& raw, const char* alphabet, bool pad) {
  std::string out;
  out.reserve((raw.size() + 2) / 3 * 4);
  size_t i = 0;
  while (i + 3 <= raw.size()) {
    const uint32_t v = (static_cast<uint8_t>(raw[i]) << 16) | (static_cast<uint8_t>(raw[i + 1]) << 8) |
                       static_cast<uint8_t>(raw[i + 2]);
    out.push_back(alphabet[v >> 18]);
    out.push_back(alphabet[(v >> 12) & 63]);
    out.push_back(alphabet[(v >> 6) & 63]);
    out.push_back(alphabet[v & 63]);
    i += 3;
  }
  const size_t rest = raw.size() - i;
  if (rest == 1) {
    const uint32_t v = static_cast<uint8_t>(raw[i]) << 16;
    out.push_back(alphabet[v >> 18]);
    out.push_back(alphabet[(v >> 12) & 63]);
    if (pad) out += "==";
  } else if (rest == 2) {
    const uint32_t v = (static_cast<uint8_t>(raw[i]) << 16) | (static_cast<uint8_t>(raw[i + 1]) << 8);
    out.push_back(alphabet[v >> 18]);
    out.push_back(alphabet[(v >> 12) & 63]);
    out.push_back(alphabet[(v >> 6) & 63]);
    if (pad) out += "=";
  }
  return out;
}

static bool b64Decode(const std::string& text, const char* alphabet, bool padded, std::string& raw) {
  int8_t rev[256];
  std::memset(rev, -1, sizeof(rev));
  for (int i = 0; i < 64; ++i) rev[static_cast<uint8_t>(alphabet[i])] = static_cast<int8_t>(i);
  size_t n = text.size();
  if (padded) {
    if (n % 4 != 0) return false;
    size_t pads = 0;
    while (n > 0 && text[n - 1] == '=') {
      --n;
      ++pads;
    }
    if (pads > 2) return false;
  } else if (n % 4 == 1) {
    return false;
  }
  std::string out;
  out.reserve(n * 3 / 4);
  uint32_t acc = 0;
  int bits = 0;
  for (size_t i = 0; i < n; ++i) {
    const int v = rev[static_cast<uint8_t>(text[i])];
    if (v < 0) return false;
    acc = (acc << 6) | static_cast<uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<char>((acc >> bits) & 0xFF));
    }
  }
  // Leftover bits must be zero (canonical encoding).
  if (bits > 0 && (acc & ((1u << bits) - 1)) != 0) return false;
  raw = std::move(out);
  return true;
}

static const char* kStd = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char* kUrl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string b64(const std::string& raw) { return b64Encode(raw, kStd, true); }
bool unb64(const std::string& text, std::string& raw) { return b64Decode(text, kStd, true, raw); }
std::string b64u(const std::string& raw) { return b64Encode(raw, kUrl, false); }
bool unb64u(const std::string& text, std::string& raw) { return b64Decode(text, kUrl, false, raw); }

// ---- Primitives ----------------------------------------------------------------------------------------------------
std::string sha256(const std::string& data) { return xtapp::sha256(data); }

std::string hmacSha256(const std::string& key, const std::string& msg) {
  std::string k = key.size() > 64 ? sha256(key) : key;
  k.resize(64, '\0');
  std::string inner(64, '\0');
  std::string outer(64, '\0');
  for (size_t i = 0; i < 64; ++i) {
    inner[i] = static_cast<char>(k[i] ^ 0x36);
    outer[i] = static_cast<char>(k[i] ^ 0x5c);
  }
  const std::string ih = sha256(inner + msg);
  const std::string out = sha256(outer + ih);
  wipe(k);
  wipe(inner);
  wipe(outer);
  return out;
}

std::string hkdfSha256(const std::string& ikm, const std::string& salt, const std::string& info, size_t len) {
  std::string prk = hmacSha256(salt.empty() ? std::string(32, '\0') : salt, ikm);
  std::string out;
  std::string t;
  for (uint8_t i = 1; out.size() < len; ++i) {
    t = hmacSha256(prk, t + info + std::string(1, static_cast<char>(i)));
    out += t;
  }
  out.resize(len);
  wipe(prk);
  wipe(t);
  return out;
}

bool constantTimeEqual(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  unsigned char diff = 0;
  for (size_t i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
  return diff == 0;
}

void wipe(std::string& secret) {
  volatile char* p = secret.empty() ? nullptr : &secret[0];
  for (size_t i = 0; p && i < secret.size(); ++i) p[i] = 0;
  secret.clear();
}

std::string deviceIdFromMac(const std::string& mac6) { return sha256(mac6 + "inkoptimum").substr(0, 8); }

std::string x25519PublicKey(const std::string& priv32) {
  if (priv32.size() != 32) return {};
  uint8_t pub[32];
  crypto_x25519_public_key(pub, reinterpret_cast<const uint8_t*>(priv32.data()));
  return std::string(reinterpret_cast<const char*>(pub), 32);
}

bool x25519Shared(const std::string& priv32, const std::string& peerPub32, std::string& shared32) {
  if (priv32.size() != 32 || peerPub32.size() != 32) return false;
  uint8_t out[32];
  crypto_x25519(out, reinterpret_cast<const uint8_t*>(priv32.data()), reinterpret_cast<const uint8_t*>(peerPub32.data()));
  uint8_t acc = 0;
  for (const uint8_t b : out) acc |= b;
  if (acc == 0) {  // low-order peer point: no contribution from our key, refuse
    crypto_wipe(out, sizeof(out));
    return false;
  }
  shared32.assign(reinterpret_cast<const char*>(out), 32);
  crypto_wipe(out, sizeof(out));
  return true;
}

// ---- Pairing math -----------------------------------------------------------------------------------------------------
std::string sasText(const std::string& raw4) {
  if (raw4.size() < 4) return {};
  const uint32_t v = (static_cast<uint32_t>(static_cast<uint8_t>(raw4[0])) << 24) |
                     (static_cast<uint32_t>(static_cast<uint8_t>(raw4[1])) << 16) |
                     (static_cast<uint32_t>(static_cast<uint8_t>(raw4[2])) << 8) |
                     static_cast<uint32_t>(static_cast<uint8_t>(raw4[3]));
  const uint32_t n = v % 1000000u;
  char buf[16];
  snprintf(buf, sizeof(buf), "%03u %03u", static_cast<unsigned>(n / 1000), static_cast<unsigned>(n % 1000));
  return buf;
}

bool derivePairKeys(const std::string& priv32, const std::string& peerPub32, const std::string& appPub,
                    const std::string& devPub, const std::string& deviceId, PairKeys& out) {
  std::string shared;
  if (!x25519Shared(priv32, peerPub32, shared)) return false;
  out.transcript = sha256("ink-pair-v1" + appPub + devPub + deviceId);
  out.K = hkdfSha256(shared, out.transcript, "ink-key", 32);
  std::string sasRaw = hkdfSha256(shared, out.transcript, "ink-sas", 4);
  out.sas = sasText(sasRaw);
  out.proof = hmacSha256(out.K, "ink-pair-ok" + out.transcript);
  wipe(shared);
  return true;
}

// ---- Sessions / signing --------------------------------------------------------------------------------------------------
std::string sessionRequestMac(const std::string& K, const std::string& cnonce) {
  return hmacSha256(K, "ink-sess" + cnonce);
}
std::string sessionResponseMac(const std::string& K, const std::string& cnonce, const std::string& snonce) {
  return hmacSha256(K, "ink-sess-r" + cnonce + snonce);
}
std::string sessionKey(const std::string& K, const std::string& cnonce, const std::string& snonce) {
  return hmacSha256(K, "ink-req" + cnonce + snonce);
}

std::string canonicalRequest(uint64_t ctr, const std::string& method, const std::string& pathAndQuery,
                             const std::string& bodySha256Hex) {
  return std::to_string(ctr) + "\n" + method + "\n" + pathAndQuery + "\n" + bodySha256Hex;
}

std::string signRequest(const std::string& SK, uint64_t ctr, const std::string& method, const std::string& pathAndQuery,
                        const std::string& bodySha256Hex) {
  return hmacSha256(SK, canonicalRequest(ctr, method, pathAndQuery, bodySha256Hex));
}

static void appendEncoded(std::string& out, const std::string& in) {
  static const char* d = "0123456789ABCDEF";
  for (const unsigned char c : in) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
        c == '_' || c == '~') {
      out.push_back(static_cast<char>(c));
    } else if (c == ' ') {
      out.push_back('+');
    } else {
      out.push_back('%');
      out.push_back(d[c >> 4]);
      out.push_back(d[c & 15]);
    }
  }
}

std::string canonicalQuery(const std::vector<std::pair<std::string, std::string>>& decodedArgs) {
  std::string out;
  for (const auto& kv : decodedArgs) {
    if (!out.empty()) out.push_back('&');
    appendEncoded(out, kv.first);
    out.push_back('=');
    appendEncoded(out, kv.second);
  }
  return out;
}

bool parseAuthorization(const std::string& value, AuthHeader& out) {
  static const std::string kScheme = "InkSig ";
  if (value.compare(0, kScheme.size(), kScheme) != 0) return false;
  std::string sid, sig;
  uint64_t ctr = 0;
  bool haveSid = false, haveCtr = false, haveSig = false;
  size_t pos = kScheme.size();
  while (pos < value.size()) {
    size_t end = value.find(',', pos);
    if (end == std::string::npos) end = value.size();
    const std::string part = value.substr(pos, end - pos);
    const size_t eq = part.find('=');
    if (eq == std::string::npos) return false;
    const std::string key = part.substr(0, eq);
    const std::string val = part.substr(eq + 1);
    if (key == "sid" && !haveSid) {
      if (!unb64u(val, sid) || sid.size() != 4) return false;
      haveSid = true;
    } else if (key == "ctr" && !haveCtr) {
      if (val.empty() || val.size() > 18 || (val.size() > 1 && val[0] == '0')) return false;
      for (const char c : val) {
        if (c < '0' || c > '9') return false;
        ctr = ctr * 10 + static_cast<uint64_t>(c - '0');
      }
      haveCtr = true;
    } else if (key == "sig" && !haveSig) {
      if (!unb64u(val, sig) || sig.size() != 32) return false;
      haveSig = true;
    } else {
      return false;
    }
    pos = end + 1;
  }
  if (!haveSid || !haveCtr || !haveSig) return false;
  out.sid = sid;
  out.ctr = ctr;
  out.sig = sig;
  return true;
}

// ---- Pair store -----------------------------------------------------------------------------------------------------------
std::string sanitizeAppName(const std::string& name) {
  std::string out;
  for (const unsigned char c : name) {
    if (c < 0x20 || c == 0x7f) continue;
    out.push_back(static_cast<char>(c));
  }
  while (!out.empty() && out.front() == ' ') out.erase(out.begin());
  while (!out.empty() && out.back() == ' ') out.pop_back();
  if (out.size() > 40) {
    size_t n = 40;
    while (n > 0 && (static_cast<unsigned char>(out[n]) & 0xC0) == 0x80) --n;
    out.resize(n);
  }
  if (out.empty()) out = "App";
  return out;
}

static bool validPairId(const std::string& id) {
  if (id.size() != 8) return false;
  for (const char c : id) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

bool PairStore::add(const PairRecord& rec) {
  if (rec.K.size() != 32 || !validPairId(rec.pairId)) return false;
  revoke(rec.pairId);
  PairRecord r = rec;
  r.name = sanitizeAppName(rec.name);
  if (records_.size() >= kMax) records_.erase(records_.begin());
  records_.push_back(std::move(r));
  return true;
}

const PairRecord* PairStore::find(const std::string& pairId) const {
  for (const auto& r : records_) {
    if (r.pairId == pairId) return &r;
  }
  return nullptr;
}

bool PairStore::revoke(const std::string& pairId) {
  for (auto it = records_.begin(); it != records_.end(); ++it) {
    if (it->pairId == pairId) {
      wipe(it->K);
      records_.erase(it);
      return true;
    }
  }
  return false;
}

std::string PairStore::serialize() const {
  std::string out;
  for (const auto& r : records_) {
    out += r.pairId + "\t" + sanitizeAppName(r.name) + "\t" + toHex(r.K) + "\t" + std::to_string(r.createdAt) + "\n";
  }
  return out;
}

size_t PairStore::load(const std::string& text) {
  records_.clear();
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(pos, end - pos);
    pos = end + 1;
    std::string f[4];
    size_t a = 0;
    int n = 0;
    for (; n < 4; ++n) {
      const size_t t = line.find('\t', a);
      if (t == std::string::npos) {
        f[n] = line.substr(a);
        ++n;
        break;
      }
      f[n] = line.substr(a, t - a);
      a = t + 1;
    }
    if (n < 3) continue;
    PairRecord r;
    r.pairId = f[0];
    r.name = f[1];
    if (!fromHex(f[2], r.K)) continue;
    r.createdAt = static_cast<uint32_t>(strtoul(f[3].c_str(), nullptr, 10));
    if (records_.size() < kMax) add(r);
  }
  return records_.size();
}

// ---- Pairing window ---------------------------------------------------------------------------------------------------------
const char* stateName(PairWindow::State s) {
  switch (s) {
    case PairWindow::State::AwaitingReveal: return "awaiting_reveal";
    case PairWindow::State::AwaitingConfirm: return "awaiting_confirm";
    case PairWindow::State::Confirmed: return "confirmed";
    case PairWindow::State::Rejected: return "rejected";
    case PairWindow::State::Expired: return "expired";
    case PairWindow::State::Locked: return "locked";
    default: return "expired";
  }
}

static bool reached(uint32_t now, uint32_t deadline) { return static_cast<int32_t>(now - deadline) >= 0; }

bool PairWindow::locked(uint32_t now) const { return hasLock_ && !reached(now, lockedUntil_); }

uint32_t PairWindow::lockedRemainingMs(uint32_t now) const { return locked(now) ? lockedUntil_ - now : 0; }

bool PairWindow::windowOver(uint32_t now) const { return !hasWindow_ || reached(now, windowEnd_); }

bool PairWindow::isOpen(uint32_t now) const { return !locked(now) && !windowOver(now); }

bool PairWindow::open(uint32_t now) {
  if (locked(now)) return false;
  hasLock_ = false;
  clearSecrets();
  sid_.clear();
  pairId_.clear();
  proof_.clear();
  state_ = State::Closed;
  hasWindow_ = true;
  windowEnd_ = now + kWindowMs;
  ++revision_;
  return true;
}

void PairWindow::close() {
  clearSecrets();
  sid_.clear();
  pairId_.clear();
  proof_.clear();
  hasWindow_ = false;
  state_ = State::Closed;
  ++revision_;
}

void PairWindow::clearSecrets() {
  wipe(devPriv_);
  wipe(appPub_);
  wipe(keys_.K);
  wipe(keys_.transcript);
  wipe(keys_.proof);
  keys_.sas.clear();
  sas_.clear();
}

void PairWindow::noteFailure(uint32_t now) {
  if (++failures_ >= kMaxFailures) {
    failures_ = 0;
    hasLock_ = true;
    lockedUntil_ = now + kLockoutMs;
    hasWindow_ = false;
  }
}

void PairWindow::burn(uint32_t now, State terminal, bool countFailure) {
  clearSecrets();
  state_ = terminal;
  if (countFailure) noteFailure(now);
  ++revision_;
}

bool PairWindow::tick(uint32_t now) {
  const uint32_t before = revision_;
  if ((state_ == State::AwaitingReveal || state_ == State::AwaitingConfirm) && windowOver(now)) {
    burn(now, State::Expired, true);
  }
  return revision_ != before;
}

PairWindow::Error PairWindow::start(const std::string& appName, const std::string& commit32, uint32_t now,
                                    const Rng& rng, StartReply& out) {
  tick(now);
  if (locked(now)) return Error::Locked;
  if (windowOver(now)) return Error::Closed;
  if (state_ == State::AwaitingReveal || state_ == State::AwaitingConfirm) return Error::Busy;
  if (commit32.size() != 32) return Error::BadRequest;
  std::string priv(32, '\0');
  rng(reinterpret_cast<uint8_t*>(&priv[0]), 32);
  std::string sid(8, '\0');
  rng(reinterpret_cast<uint8_t*>(&sid[0]), 8);
  clearSecrets();
  devPriv_ = priv;
  devPub_ = x25519PublicKey(priv);
  wipe(priv);
  sid_ = sid;
  commit_ = commit32;
  appName_ = sanitizeAppName(appName);
  pairId_.clear();
  proof_.clear();
  state_ = State::AwaitingReveal;
  ++revision_;
  out.sid = sid_;
  out.devPub = devPub_;
  return Error::None;
}

PairWindow::Error PairWindow::reveal(const std::string& sid, const std::string& appPub, uint32_t now) {
  tick(now);
  if (locked(now)) return Error::Locked;
  if (state_ != State::AwaitingReveal || sid.empty() || !constantTimeEqual(sid, sid_)) return Error::UnknownSid;
  if (appPub.size() != 32 || !constantTimeEqual(sha256(appPub), commit_)) {
    burn(now, State::Rejected, true);
    return Error::BadRequest;
  }
  PairKeys keys;
  if (!derivePairKeys(devPriv_, appPub, appPub, devPub_, deviceId_, keys)) {
    burn(now, State::Rejected, true);
    return Error::BadRequest;
  }
  keys_ = keys;
  appPub_ = appPub;
  sas_ = keys.sas;
  wipe(devPriv_);  // shared secret derived; the private key is no longer needed
  state_ = State::AwaitingConfirm;
  ++revision_;
  return Error::None;
}

PairWindow::Error PairWindow::status(const std::string& sid, uint32_t now, StatusReply& out) {
  tick(now);
  if (locked(now)) {
    out.state = State::Locked;
    return Error::None;
  }
  if (sid_.empty() || sid.empty() || !constantTimeEqual(sid, sid_)) return Error::UnknownSid;
  out.state = state_ == State::Closed ? State::Expired : state_;
  if (state_ == State::Confirmed) {
    out.pairId = pairId_;
    out.proof = proof_;
  }
  return Error::None;
}

bool PairWindow::pending(uint32_t now) {
  tick(now);
  return state_ == State::AwaitingConfirm;
}

bool PairWindow::confirm(PairStore& store, uint32_t now, const Rng& rng, uint32_t createdAt) {
  tick(now);
  if (state_ != State::AwaitingConfirm) return false;
  std::string id;
  for (int attempt = 0; attempt < 8; ++attempt) {
    std::string raw(4, '\0');
    rng(reinterpret_cast<uint8_t*>(&raw[0]), 4);
    id = toHex(raw);
    if (!store.find(id)) break;
  }
  PairRecord rec;
  rec.pairId = id;
  rec.name = appName_;
  rec.K = keys_.K;
  rec.createdAt = createdAt;
  if (!store.add(rec)) return false;
  pairId_ = id;
  proof_ = keys_.proof;
  clearSecrets();
  state_ = State::Confirmed;
  failures_ = 0;
  hasWindow_ = false;  // the window closes after a success
  ++revision_;
  return true;
}

void PairWindow::reject(uint32_t now) {
  tick(now);
  if (state_ == State::AwaitingReveal || state_ == State::AwaitingConfirm) burn(now, State::Rejected, true);
}

// ---- Sessions ----------------------------------------------------------------------------------------------------------------------
void Sessions::purgeExpired(uint32_t now) {
  for (size_t i = sessions_.size(); i-- > 0;) {
    if (static_cast<uint32_t>(now - sessions_[i].lastUsed) > kTtlSeconds * 1000u) {
      wipe(sessions_[i].SK);
      sessions_.erase(sessions_.begin() + static_cast<long>(i));
    }
  }
}

bool Sessions::open(const PairStore& store, const std::string& pairId, const std::string& cnonce, const std::string& mac,
                    uint32_t now, const Rng& rng, OpenReply& out) {
  const PairRecord* rec = store.find(pairId);
  // Compute against a dummy key when the pair is unknown so both failures cost the same.
  const std::string key = rec ? rec->K : std::string(32, '\0');
  if (cnonce.size() != 16) return false;
  const bool macOk = constantTimeEqual(sessionRequestMac(key, cnonce), mac);
  if (!rec || !macOk) return false;
  purgeExpired(now);
  while (sessions_.size() >= kMax) {
    size_t oldest = 0;
    for (size_t i = 1; i < sessions_.size(); ++i) {
      if (static_cast<int32_t>(sessions_[i].lastUsed - sessions_[oldest].lastUsed) < 0) oldest = i;
    }
    wipe(sessions_[oldest].SK);
    sessions_.erase(sessions_.begin() + static_cast<long>(oldest));
  }
  std::string snonce(16, '\0');
  rng(reinterpret_cast<uint8_t*>(&snonce[0]), 16);
  std::string sid(4, '\0');
  for (int attempt = 0; attempt < 8; ++attempt) {
    rng(reinterpret_cast<uint8_t*>(&sid[0]), 4);
    bool clash = false;
    for (const auto& s : sessions_) clash = clash || s.sid == sid;
    if (!clash) break;
  }
  Session s;
  s.sid = sid;
  s.pairId = pairId;
  s.SK = sessionKey(rec->K, cnonce, snonce);
  s.lastCtr = 0;
  s.lastUsed = now;
  sessions_.push_back(std::move(s));
  out.sid = sid;
  out.snonce = snonce;
  out.mac = sessionResponseMac(rec->K, cnonce, snonce);
  return true;
}

Sessions::Verdict Sessions::verify(const std::string& header, const std::string& method, const std::string& pathAndQuery,
                                   const std::string& bodySha256Hex, uint32_t now, std::string* pairIdOut) {
  AuthHeader h;
  if (!parseAuthorization(header, h)) return Verdict::Unauthorized;
  size_t idx = sessions_.size();
  for (size_t i = 0; i < sessions_.size(); ++i) {
    if (sessions_[i].sid == h.sid) idx = i;
  }
  if (idx == sessions_.size()) return Verdict::SessionExpired;
  Session& s = sessions_[idx];
  if (static_cast<uint32_t>(now - s.lastUsed) > kTtlSeconds * 1000u) {
    wipe(s.SK);
    sessions_.erase(sessions_.begin() + static_cast<long>(idx));
    return Verdict::SessionExpired;
  }
  if (h.ctr <= s.lastCtr) return Verdict::Unauthorized;
  const std::string expected = signRequest(s.SK, h.ctr, method, pathAndQuery, bodySha256Hex);
  if (!constantTimeEqual(expected, h.sig)) return Verdict::Unauthorized;
  s.lastCtr = h.ctr;
  s.lastUsed = now;
  if (pairIdOut) *pairIdOut = s.pairId;
  return Verdict::Ok;
}

void Sessions::dropPair(const std::string& pairId) {
  for (size_t i = sessions_.size(); i-- > 0;) {
    if (sessions_[i].pairId == pairId) {
      wipe(sessions_[i].SK);
      sessions_.erase(sessions_.begin() + static_cast<long>(i));
    }
  }
}

void Sessions::clear() {
  for (auto& s : sessions_) wipe(s.SK);
  sessions_.clear();
}

}  // namespace inkv1
