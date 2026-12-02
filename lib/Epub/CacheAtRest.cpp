#include "CacheAtRest.h"

#include <CacheKeys.h>
#include <DeviceSecret.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <wolfssl/wolfcrypt/hash.h>

#include <cstring>
#include <memory>

namespace book_protection {

static_assert(cache_cipher::kSaltBytes == cachekeys::kSaltBytes, "one salt for the marker and the derivation");
static_assert(cache_cipher::kKeyBytes == cachekeys::kBookKeyBytes, "one key size for the derivation and the cipher");

bool cacheFolderKey(const uint8_t (&salt)[cache_cipher::kSaltBytes], uint8_t (&key)[cache_cipher::kKeyBytes]) {
  uint8_t secret[32];
  if (!deviceSecret(secret)) return false;
  // Its own label: no other key made from the secret (the book keys' wrap, the plugins' device IDs) is this one.
  static constexpr char LABEL[] = "cache-key:";
  uint8_t input[sizeof(LABEL) - 1 + sizeof(secret)];
  memcpy(input, LABEL, sizeof(LABEL) - 1);
  memcpy(input + sizeof(LABEL) - 1, secret, sizeof(secret));
  uint8_t deviceKey[cachekeys::kDeviceKeyBytes];
  const bool ok = wc_Sha256Hash(input, sizeof(input), deviceKey) == 0;
  memset(secret, 0, sizeof(secret));
  memset(input, 0, sizeof(input));
  if (ok) cachekeys::deriveBookKey(deviceKey, salt, key);
  memset(deviceKey, 0, sizeof(deviceKey));
  return ok;
}

namespace {

// What survives emptying a folder: the reading state, which nothing else can give back. All small; a file that does
// not fit in memory is left to be made again.
constexpr size_t kMaxKeptBytes = 64 * 1024;
constexpr size_t kMaxKeptFiles = 4;
constexpr const char* kKeptNames[kMaxKeptFiles] = {"progress.bin", "progress.bin.bak", "stats.bin",
                                                   "reader_settings.bin"};

struct KeptFile {
  const char* name = nullptr;
  std::unique_ptr<uint8_t[]> bytes;
  size_t length = 0;
};

// The kept files of a folder not yet enciphered: their bytes are as they are on the card.
size_t readKept(const std::string& cacheDir, KeptFile (&out)[kMaxKeptFiles]) {
  size_t count = 0;
  for (const char* name : kKeptNames) {
    const std::string path = cacheDir + "/" + name;
    HalFile file;
    if (!Storage.openFileForRead("EBC", path, file) || file.isDirectory()) continue;
    const size_t length = file.fileSize();
    if (length == 0) continue;
    if (length > kMaxKeptBytes) {
      LOG_ERR("EBC", "%s is too large to keep (%u B): made again", name, static_cast<unsigned>(length));
      continue;
    }
    auto bytes = makeUniqueNoThrow<uint8_t[]>(length);
    if (!bytes || file.read(bytes.get(), length) != static_cast<int>(length)) {
      LOG_ERR("EBC", "Could not keep %s: made again", name);
      continue;
    }
    out[count].name = name;
    out[count].bytes = std::move(bytes);
    out[count].length = length;
    ++count;
  }
  return count;
}

}  // namespace

bool encipherCache(const std::string& cacheDir) {
  if (Storage.cacheFolderEnciphered(cacheDir.c_str())) return true;

  KeptFile kept[kMaxKeptFiles];
  size_t keptCount = 0;
  if (Storage.exists(cacheDir.c_str())) {
    keptCount = readKept(cacheDir, kept);
    // Everything derived goes: the whole folder, which comes back empty and marked.
    if (!Storage.removeDir(cacheDir.c_str())) {
      LOG_ERR("EBC", "Could not empty %s to encipher it", cacheDir.c_str());
      return false;
    }
  }
  if (!Storage.mkdir(cacheDir.c_str()) || !Storage.markCacheFolderEnciphered(cacheDir.c_str())) {
    LOG_ERR("EBC", "Could not mark %s enciphered", cacheDir.c_str());
    return false;
  }
  // A mark this device has no key for (no device secret) would make every open in the folder fail.
  if (!Storage.cacheFolderEnciphered(cacheDir.c_str())) {
    LOG_ERR("EBC", "No key for %s: cache not enciphered", cacheDir.c_str());
    Storage.removeDir(cacheDir.c_str());
    return false;
  }
  for (size_t i = 0; i < keptCount; ++i) {
    const std::string path = cacheDir + "/" + kept[i].name;
    HalFile file;
    const bool written = Storage.openFileForWrite("EBC", path, file) &&
                         file.write(kept[i].bytes.get(), kept[i].length) == kept[i].length;
    if (!(file.close() && written)) {
      LOG_ERR("EBC", "Could not keep %s: made again", path.c_str());
      Storage.remove(path.c_str());
    }
    memset(kept[i].bytes.get(), 0, kept[i].length);
  }
  LOG_INF("EBC", "Enciphered the cache %s (%u files kept)", cacheDir.c_str(), static_cast<unsigned>(keptCount));
  return true;
}

}  // namespace book_protection
