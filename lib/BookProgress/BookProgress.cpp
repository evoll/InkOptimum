#include "BookProgress.h"

#include <cmath>

namespace bookprogress {

void sizePrefix(const uint64_t fileSize, uint8_t out[8]) {
  for (int i = 0; i < 8; ++i) out[i] = static_cast<uint8_t>(fileSize >> (8 * (7 - i)));
}

std::string bookIdFromDigest(const uint8_t digest[32]) {
  static const char* hex = "0123456789abcdef";
  std::string s;
  for (int i = 0; i < 16; ++i) {
    s.push_back(hex[digest[i] >> 4]);
    s.push_back(hex[digest[i] & 15]);
  }
  return s;
}

bool validBookId(const std::string& id) {
  if (id.size() != kBookIdHexChars) return false;
  for (const char c : id) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}

float round1(const float v) { return std::round(v * 10.0f) / 10.0f; }

Spot locate(const int spineCount, const size_t bookSize, float percent, const std::function<size_t(int)>& cumulative) {
  Spot s;
  if (spineCount <= 0 || bookSize == 0) return s;
  if (percent < 0.0f) percent = 0.0f;
  if (percent > 100.0f) percent = 100.0f;
  const double target = static_cast<double>(percent) / 100.0 * static_cast<double>(bookSize);
  size_t prev = 0;
  for (int i = 0; i < spineCount; ++i) {
    const size_t cum = cumulative(i);
    const size_t size = cum > prev ? cum - prev : 0;
    const bool last = i == spineCount - 1;
    if (size > 0 && (target < static_cast<double>(cum) || last)) {
      double in = (target - static_cast<double>(prev)) / static_cast<double>(size);
      if (in < 0.0) in = 0.0;
      if (in > 1.0) in = 1.0;
      s.spine = i;
      s.inSpine = static_cast<float>(in);
      return s;
    }
    if (size > 0) s.spine = i;  // remember the last non-empty item for a trailing run of empty ones
    prev = cum > prev ? cum : prev;
  }
  s.inSpine = 1.0f;
  return s;
}

float percentAt(const int spine, const float inSpine, const size_t bookSize, const std::function<size_t(int)>& cumulative) {
  if (bookSize == 0 || spine < 0) return 0.0f;
  const size_t prev = spine >= 1 ? cumulative(spine - 1) : 0;
  const size_t cur = cumulative(spine) - prev;
  const float read = static_cast<float>(prev) + inSpine * static_cast<float>(cur);
  return read / static_cast<float>(bookSize) * 100.0f;
}

void encodePending(const int spine, float inSpine, uint8_t out[kPendingBytes]) {
  if (inSpine < 0.0f) inSpine = 0.0f;
  if (inSpine > 1.0f) inSpine = 1.0f;
  const uint16_t s = static_cast<uint16_t>(spine < 0 ? 0 : (spine > 0xFFFF ? 0xFFFF : spine));
  const uint16_t p = static_cast<uint16_t>(std::lround(inSpine * 10000.0f));
  out[0] = static_cast<uint8_t>(s & 0xFF);
  out[1] = static_cast<uint8_t>(s >> 8);
  out[2] = static_cast<uint8_t>(p & 0xFF);
  out[3] = static_cast<uint8_t>(p >> 8);
}

bool decodePending(const uint8_t* data, const size_t len, int& spine, float& inSpine) {
  if (!data || len != kPendingBytes) return false;
  const uint16_t s = static_cast<uint16_t>(data[0] | (data[1] << 8));
  const uint16_t p = static_cast<uint16_t>(data[2] | (data[3] << 8));
  if (p > 10000) return false;
  spine = s;
  inSpine = static_cast<float>(p) / 10000.0f;
  return true;
}

}  // namespace bookprogress
