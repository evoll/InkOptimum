#pragma once
// Reading position exchanged with the companion app (docs/API_V1.md 4.4, FIRMWARE_STAGE3). Pure helpers:
//  * bookId parts: first 16 bytes of SHA-256 over size(8 bytes, big-endian) || first 64 KiB of the file;
//  * percent -> (spine, share inside the spine) using the same cumulative spine sizes as Epub::calculateProgress;
//  * the small "pending jump" record the reader applies once at the next open.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace bookprogress {

constexpr size_t kBookIdPrefixBytes = 65536;
constexpr size_t kBookIdHexChars = 32;

// 8 bytes, big-endian, hashed before the file content.
void sizePrefix(uint64_t fileSize, uint8_t out[8]);
// Lower-case hex of the first 16 bytes of a 32-byte digest.
std::string bookIdFromDigest(const uint8_t digest[32]);
bool validBookId(const std::string& id);  // 32 lower- or upper-case hex characters (empty is checked by the caller)

// One decimal place, as the API prints percentages.
float round1(float v);

struct Spot {
  int spine = 0;
  float inSpine = 0.0f;  // 0..1
};
// cumulative(i) = sum of the sizes of spine items 0..i (same numbers as Epub::getCumulativeSpineItemSize).
// percent is 0..100. Spine items of zero size are skipped.
Spot locate(int spineCount, size_t bookSize, float percent, const std::function<size_t(int)>& cumulative);
// Inverse, identical to Epub::calculateProgress(spine, inSpine) * 100.
float percentAt(int spine, float inSpine, size_t bookSize, const std::function<size_t(int)>& cumulative);

// Pending jump: 4 bytes, little-endian: spine (u16), inSpine in 1/10000 (u16, 0..10000).
constexpr size_t kPendingBytes = 4;
void encodePending(int spine, float inSpine, uint8_t out[kPendingBytes]);
bool decodePending(const uint8_t* data, size_t len, int& spine, float& inSpine);

}  // namespace bookprogress
