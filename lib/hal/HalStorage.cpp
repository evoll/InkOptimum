#define HAL_STORAGE_IMPL
#include "HalStorage.h"
#include "WriteBehind.h"

#include <FS.h>
#include <Logging.h>
#include <SDCardManager.h>
#if FREEINK_CAP_USB_MSC
#include <UsbMassStorage.h>
#endif

#include <esp_memory_utils.h>
#include <esp_random.h>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <new>

#include "HalSpiBus.h"

#define SDCard SDCardManager::getInstance()

namespace {
#if FREEINK_CAP_USB_MSC
freeink::UsbMassStorage usbMassStorage;
#endif
}

HalStorage HalStorage::instance;

HalStorage::HalStorage() {
  storageMutex = xSemaphoreCreateMutex();
  assert(storageMutex != nullptr);
}

bool HalStorage::begin() {
  HalSpiBus::Lock spiLock;
  return SDCard.begin();
}

bool HalStorage::ready() const { return SDCard.ready(); }

bool HalStorage::cardNeedsFormat() const { return SDCard.cardNeedsFormat(); }

uint64_t HalStorage::rawCardBytes() {
  HalSpiBus::Lock spiLock;
  return SDCard.rawCardBytes();
}

bool HalStorage::formatCard(print_t* progress) {
  HalSpiBus::Lock spiLock;
  return SDCard.formatCard(progress);
}

class HalStorage::StorageLock {
 public:
  StorageLock() : spiLock() { xSemaphoreTake(HalStorage::getInstance().storageMutex, portMAX_DELAY); }
  ~StorageLock() { xSemaphoreGive(HalStorage::getInstance().storageMutex); }

 private:
  HalSpiBus::Lock spiLock;
};


void HalStorage::prepareForDeepSleep() {
  StorageLock lock;
  SDCard.shutdown();
}

#if FREEINK_CAP_USB_MSC && !FREEINK_SD_SDMMC
#error "USB Drive requires an SDMMC-backed storage profile"
#endif

bool HalStorage::beginUsbDrive() {
#if FREEINK_CAP_USB_MSC
  StorageLock lock;
  auto* const blockDevice = SDCard.detachFilesystemForRawAccess();
  if (!blockDevice) {
    LOG_ERR("USB", "USB Drive requires a mounted SDMMC filesystem");
    return false;
  }
  if (!usbMassStorage.begin(blockDevice)) {
    LOG_ERR("USB", "USB Drive MSC initialization failed");
    if (!SDCard.begin()) {
      LOG_ERR("USB", "Unable to restore SD filesystem after failed MSC start");
    }
    return false;
  }
  return true;
#else
  return false;
#endif
}

bool HalStorage::disconnectUsbDriveHost() {
#if FREEINK_CAP_USB_MSC
  StorageLock lock;
  return usbMassStorage.disconnectHost();
#else
  return false;
#endif
}

void HalStorage::endUsbDrive() {
#if FREEINK_CAP_USB_MSC
  StorageLock lock;
  usbMassStorage.end();

  // USB Drive detaches only the filesystem; the SDMMC block device stays live
  // for raw MSC access. SDCardManager::begin() (freeink-sdk main) ends that
  // session and remounts, so the card is usable again without a reboot.
  if (!SDCard.begin()) {
    LOG_ERR("USB", "Unable to remount SD filesystem after USB Drive");
  }
#endif
}

UsbDriveState HalStorage::usbDriveState() const {
#if FREEINK_CAP_USB_MSC
  StorageLock lock;
  switch (usbMassStorage.state()) {
    case freeink::UsbMassStorageState::WaitingForHost: return UsbDriveState::WaitingForHost;
    case freeink::UsbMassStorageState::Connected:
    case freeink::UsbMassStorageState::Accessed: return UsbDriveState::Connected;
    case freeink::UsbMassStorageState::Ejected: return UsbDriveState::Ejected;
    case freeink::UsbMassStorageState::Disconnected: return UsbDriveState::Disconnected;
    case freeink::UsbMassStorageState::IoError: return UsbDriveState::IoError;
    case freeink::UsbMassStorageState::Idle: break;
  }
#endif
  return UsbDriveState::Unsupported;
}

#define HAL_STORAGE_WRAPPED_CALL(method, ...) \
  HalStorage::StorageLock lock;               \
  return SDCard.method(__VA_ARGS__);

std::vector<String> HalStorage::listFiles(const char* path, int maxFiles) {
  HAL_STORAGE_WRAPPED_CALL(listFiles, path, maxFiles);
}

// SdFat's own whole-file helpers read and write the card's bytes, so a file of an enciphered cache folder goes
// through HalFile instead, with the same limits.
String HalStorage::readFile(const char* path) {
  if (!insideEncipheredFolder(path)) {
    HAL_STORAGE_WRAPPED_CALL(readFile, path);
  }
  HalFile file;
  String content;
  if (!openFileForRead("SD", path, file)) return content;
  constexpr size_t kMaxSize = 50000;  // SDCardManager::readFile's limit
  const uint64_t size = file.fileSize64();
  if (size > kMaxSize) {
    LOG_ERR("SD", "%s is too large for readFile (%llu B)", path, static_cast<unsigned long long>(size));
    return content;
  }
  char buf[65];  // a chunk and its terminator: readFile() is for text
  size_t total = 0;
  int got = 0;
  while (total < kMaxSize && (got = file.read(buf, std::min(sizeof(buf) - 1, kMaxSize - total))) > 0) {
    buf[got] = '\0';
    content += buf;
    total += static_cast<size_t>(got);
  }
  return content;
}

bool HalStorage::readFileToStream(const char* path, Print& out, size_t chunkSize) {
  if (!insideEncipheredFolder(path)) {
    HAL_STORAGE_WRAPPED_CALL(readFileToStream, path, out, chunkSize);
  }
  HalFile file;
  if (!openFileForRead("SD", path, file)) return false;
  uint8_t buf[256];
  const size_t want = chunkSize == 0 || chunkSize > sizeof(buf) ? sizeof(buf) : chunkSize;
  size_t remaining = file.fileSize();
  while (remaining > 0) {
    const int got = file.read(buf, std::min(want, remaining));
    if (got <= 0 || out.write(buf, static_cast<size_t>(got)) != static_cast<size_t>(got)) return false;
    remaining -= static_cast<size_t>(got);
  }
  return true;
}

size_t HalStorage::readFileToBuffer(const char* path, char* buffer, size_t bufferSize, size_t maxBytes) {
  if (!insideEncipheredFolder(path)) {
    HAL_STORAGE_WRAPPED_CALL(readFileToBuffer, path, buffer, bufferSize, maxBytes);
  }
  if (buffer == nullptr || bufferSize == 0) return 0;
  buffer[0] = '\0';
  HalFile file;
  if (!openFileForRead("SD", path, file)) return 0;
  const size_t cap = maxBytes == 0 ? bufferSize - 1 : std::min(maxBytes, bufferSize - 1);
  size_t total = 0;
  int got = 0;
  while (total < cap && (got = file.read(buffer + total, cap - total)) > 0) total += static_cast<size_t>(got);
  buffer[total] = '\0';
  return total;
}

bool HalStorage::writeFile(const char* path, const String& content) {
  if (insideEncipheredFolder(path)) {
    HalFile file;
    if (!openFileForWrite("SD", path, file)) return false;
    const size_t len = content.length();
    const bool wrote = file.write(content.c_str(), len) == len;
    return file.close() && wrote;
  }
  HAL_STORAGE_WRAPPED_CALL(writeFile, path, content);
}

bool HalStorage::ensureDirectoryExists(const char* path) { HAL_STORAGE_WRAPPED_CALL(ensureDirectoryExists, path); }

class HalFile::Impl {
 public:
  Impl(FsFile&& fsFile) : file(std::move(fsFile)) {}
  FsFile file;
  WriteBehind wb;
  // Set for a file of an enciphered cache folder (HalStorage::attachCacheCipher): its bytes on the card start with
  // the cache_cipher header, which every size, position and seek leaves out.
  std::unique_ptr<cache_cipher::CipherStream> cipher;
};

HalFile::HalFile() = default;
HalFile::HalFile(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {}
HalFile::~HalFile() { close(); }
HalFile::HalFile(HalFile&&) = default;

HalFile& HalFile::operator=(HalFile&& other) {
  if (this == &other) return *this;
  close();
  impl = std::move(other.impl);
  return *this;
}

namespace {

bool opensForWriting(const oflag_t oflag) {
  return (oflag & O_ACCMODE) != O_RDONLY || (oflag & (O_CREAT | O_TRUNC | O_APPEND)) != 0;
}

// The card's bytes of an open file, for cache_cipher's templates.
struct RawFsFile {
  FsFile& file;
  uint64_t size() const { return file.fileSize(); }
  uint64_t position() const { return file.position(); }
  bool seek(const uint64_t pos) { return file.seekSet(pos); }
  int read(void* buf, const size_t count) { return file.read(buf, count); }
  size_t write(const void* buf, const size_t count) { return file.write(buf, count); }
};

void fillRandom(uint8_t* out, const size_t len) { esp_fill_random(out, len); }

// A buffer cache_cipher::write() may encipher where it is for the length of a write: in RAM, internal or PSRAM. Never
// one in flash (a constant), where a store faults.
bool writableRam(const void* buf) { return esp_ptr_in_dram(buf) || esp_ptr_external_ram(buf); }

}  // namespace

HalFile HalStorage::open(const char* path, const oflag_t oflag) {
  StorageLock lock;
  // Refused before the open: an open for writing empties the file as it opens it.
  if (cacheFolderRefuses(path)) return HalFile();
  HalFile file = openRawLocked(path, oflag);
  attachCacheCipher(file, path, opensForWriting(oflag));
  return file;
}

HalFile HalStorage::openRaw(const char* path, const oflag_t oflag) {
  StorageLock lock;
  return openRawLocked(path, oflag);
}

HalFile HalStorage::openRawLocked(const char* path, const oflag_t oflag) {
  FsFile fsFile = SDCard.open(path, oflag);
  if (!fsFile) return HalFile();
  auto fileImpl = std::unique_ptr<HalFile::Impl>(new (std::nothrow) HalFile::Impl(std::move(fsFile)));
  if (!fileImpl) {
    LOG_ERR("HAL", "OOM allocating file handle: %s", path ? path : "?");
    return HalFile();
  }
  return HalFile(std::move(fileImpl));
}

void HalStorage::setCacheKeySource(const cache_cipher::KeySource source) {
  StorageLock lock;
  cacheKeySource_ = source;
  cipherFolders_.clear();  // a folder judged Unreadable without a key may have one now
}

cache_cipher::FolderState HalStorage::cacheFolderState(const char* path, const size_t folderLen,
                                                       uint8_t (&key)[cache_cipher::kKeyBytes]) {
  const auto readMarker = [](const char* markerPath, uint8_t* bytes, const size_t cap) -> int {
    if (!SDCard.exists(markerPath)) return 0;
    FsFile marker = SDCard.open(markerPath, O_RDONLY);
    if (!marker) return -1;  // there and not readable: refuse the folder rather than take it as plain
    const int got = marker.read(bytes, cap);
    marker.close();
    return got > 0 ? got : -1;
  };
  return cache_cipher::resolve(cipherFolders_, path, folderLen, cacheKeySource_, readMarker, key);
}

void HalStorage::attachCacheCipher(HalFile& file, const char* path, const bool mayWrite) {
  if (!file.isOpen()) return;
  const size_t folderLen = cache_cipher::folderLength(path);
  if (folderLen == 0 || cache_cipher::isMarker(path, folderLen) || file.impl->file.isDirectory()) return;
  uint8_t key[cache_cipher::kKeyBytes];
  const cache_cipher::FolderState state = cacheFolderState(path, folderLen, key);
  cache_cipher::Attach attached = cache_cipher::Attach::Plain;
  if (state == cache_cipher::FolderState::Enciphered) {
    RawFsFile raw{file.impl->file};
    attached = cache_cipher::attach(raw, mayWrite, key, fillRandom, file.impl->cipher);
  }
  memset(key, 0, sizeof(key));
  if (state == cache_cipher::FolderState::Plain) return;
  switch (attached) {
    case cache_cipher::Attach::Plain:
    case cache_cipher::Attach::Enciphered:
      return;
    case cache_cipher::Attach::Failed:
      // The heap or the card refused, not the file: the open fails and the file stays for the next.
      LOG_ERR("SD", "%s: no memory for its cipher, or a card error: the open fails", path);
      file.impl->file.close();
      file.impl.reset();
      return;
    case cache_cipher::Attach::Damaged:
      break;
  }
  // Not one of the folder's own files (no header: copied in, damaged, or an older layout): damaged cache, removed so
  // that whatever wanted it makes it again, as for a missing file. Closed first: SdFat must not remove an open file.
  LOG_ERR("SD", "%s: not an enciphered cache file, removed", path);
  file.impl->file.close();
  file.impl.reset();
  SDCard.remove(path);
}

bool HalStorage::markCacheFolderEnciphered(const char* folder) {
  StorageLock lock;
  uint8_t salt[cache_cipher::kSaltBytes];
  esp_fill_random(salt, sizeof(salt));
  uint8_t bytes[cache_cipher::kMarkerBytes];
  cache_cipher::makeMarker(salt, bytes);
  memset(salt, 0, sizeof(salt));
  const std::string path = std::string(folder) + "/" + cache_cipher::kMarkerName;
  FsFile marker = SDCard.open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC);
  const bool ok = marker && marker.write(bytes, sizeof(bytes)) == sizeof(bytes) && marker.close();
  memset(bytes, 0, sizeof(bytes));
  cipherFolders_.forget(path.c_str());
  if (!ok) {
    LOG_ERR("SD", "Could not mark %s enciphered", folder);
    SDCard.remove(path.c_str());
  }
  return ok;
}

bool HalStorage::cacheFolderEnciphered(const char* folder) {
  StorageLock lock;
  // The state of a file inside it: the folder's own path is not "inside" anything.
  const std::string probe = std::string(folder) + "/" + cache_cipher::kMarkerName;
  const size_t folderLen = cache_cipher::folderLength(probe.c_str());
  if (folderLen != strlen(folder)) return false;
  uint8_t key[cache_cipher::kKeyBytes];
  const bool enciphered = cacheFolderState(probe.c_str(), folderLen, key) == cache_cipher::FolderState::Enciphered;
  memset(key, 0, sizeof(key));
  return enciphered;
}

bool HalStorage::cacheFolderRefuses(const char* path) {
  const size_t folderLen = cache_cipher::folderLength(path);
  if (folderLen == 0 || cache_cipher::isMarker(path, folderLen)) return false;
  uint8_t key[cache_cipher::kKeyBytes];
  const bool refused = cacheFolderState(path, folderLen, key) == cache_cipher::FolderState::Unreadable;
  memset(key, 0, sizeof(key));
  if (refused) LOG_ERR("SD", "%s: its folder is enciphered under a key this device does not have", path);
  return refused;
}

bool HalStorage::insideEncipheredFolder(const char* path) {
  StorageLock lock;
  const size_t folderLen = cache_cipher::folderLength(path);
  if (folderLen == 0) return false;
  uint8_t key[cache_cipher::kKeyBytes];
  const bool plain = cacheFolderState(path, folderLen, key) == cache_cipher::FolderState::Plain;
  memset(key, 0, sizeof(key));
  return !plain;
}

bool HalStorage::mkdir(const char* path, const bool pFlag) { HAL_STORAGE_WRAPPED_CALL(mkdir, path, pFlag); }
bool HalStorage::exists(const char* path) { HAL_STORAGE_WRAPPED_CALL(exists, path); }
bool HalStorage::remove(const char* path) {
  StorageLock lock;
  cipherFolders_.forget(path);
  return SDCard.remove(path);
}
bool HalStorage::rename(const char* oldPath, const char* newPath) {
  StorageLock lock;
  cipherFolders_.forget(oldPath);
  cipherFolders_.forget(newPath);
  return SDCard.rename(oldPath, newPath);
}
bool HalStorage::rmdir(const char* path) {
  StorageLock lock;
  cipherFolders_.forget(path);
  return SDCard.rmdir(path);
}

// Ported from crosspoint-reader PR #3979 (phuclee, @phucisstupid). A directory entry is known by
// where it sits: the first cluster of its folder and its index in that folder. Every spelling that
// opens it, other letter case or 8.3 alias alike, lands on the same entry.
bool HalStorage::areSameFile(const char* first, const char* second, bool& same) {
  StorageLock lock;
  same = false;
  const auto locate = [](const char* path, uint32_t& folderCluster, uint32_t& entryIndex) {
    const std::string name(path);
    const size_t slash = name.rfind('/');
    const std::string folderPath = slash == std::string::npos || slash == 0 ? "/" : name.substr(0, slash);
    FsFile folder = SDCard.open(folderPath.c_str(), O_RDONLY);
    FsFile entry = SDCard.open(path, O_RDONLY);
    if (!folder || !folder.isDirectory() || !entry) {
      LOG_ERR("SD", "Cannot tell which file %s is", path);
      return false;
    }
    folderCluster = folder.firstCluster();
    entryIndex = entry.dirIndex();
    return true;
  };
  uint32_t firstFolder = 0, firstEntry = 0, secondFolder = 0, secondEntry = 0;
  if (!locate(first, firstFolder, firstEntry) || !locate(second, secondFolder, secondEntry)) return false;
  same = firstFolder == secondFolder && firstEntry == secondEntry;
  return true;
}

bool HalStorage::openFileForRead(const char* moduleName, const char* path, HalFile& file) {
  // Built in a local handle and assigned after the lock is released: assigning over an open handle closes it, which
  // takes the (non-recursive) storage lock.
  HalFile result;
  bool ok = false;
  {
    StorageLock lock;
    if (cacheFolderRefuses(path)) {
      ok = false;
    } else {
      FsFile fsFile;
      ok = SDCard.openFileForRead(moduleName, path, fsFile);
      if (ok && fsFile) {
        auto fileImpl = std::unique_ptr<HalFile::Impl>(new (std::nothrow) HalFile::Impl(std::move(fsFile)));
        if (fileImpl) {
          result = HalFile(std::move(fileImpl));
          attachCacheCipher(result, path, false);
          ok = result.isOpen();  // not open after all when its cipher was refused
        } else {
          LOG_ERR("HAL", "OOM allocating read handle: %s", path ? path : "?");
          ok = false;
        }
      } else {
        ok = false;
      }
    }
  }
  file = std::move(result);
  return ok;
}

bool HalStorage::openFileForRead(const char* moduleName, const std::string& path, HalFile& file) {
  return openFileForRead(moduleName, path.c_str(), file);
}

bool HalStorage::openFileForRead(const char* moduleName, const String& path, HalFile& file) {
  return openFileForRead(moduleName, path.c_str(), file);
}

bool HalStorage::openFileForWrite(const char* moduleName, const char* path, HalFile& file) {
  // Through open(), with the flags SDCardManager::openFileForWrite opens with: the folder rules apply to it.
  file = open(path, O_RDWR | O_CREAT | O_TRUNC);
  if (!file) LOG_ERR(moduleName, "Failed to open %s for writing", path ? path : "?");
  return file.isOpen();
}

bool HalStorage::openFileForWrite(const char* moduleName, const std::string& path, HalFile& file) {
  return openFileForWrite(moduleName, path.c_str(), file);
}

bool HalStorage::openFileForWrite(const char* moduleName, const String& path, HalFile& file) {
  return openFileForWrite(moduleName, path.c_str(), file);
}

bool HalStorage::removeDir(const char* path) {
  StorageLock lock;
  cipherFolders_.forget(path);
  return SDCard.removeDir(path);
}
uint64_t HalStorage::getCardTotalBytes() { HAL_STORAGE_WRAPPED_CALL(sdTotalBytes); }
uint64_t HalStorage::getCardUsedBytes() { HAL_STORAGE_WRAPPED_CALL(sdUsedBytes); }

// Pending write-behind bytes go to the card before anything else touches the file. Takes the storage lock itself, so
// it must run before (not inside) HAL_FILE_WRAPPED_CALL.
#define HAL_FILE_DRAIN()                                     \
  do {                                                       \
    if (impl && impl->wb.active()) drainWriteBehind();     \
  } while (0)

#define HAL_FILE_WRAPPED_CALL(method, ...) \
  HAL_FILE_DRAIN();                        \
  HalStorage::StorageLock lock;            \
  assert(impl != nullptr);                 \
  return impl->file.method(__VA_ARGS__);

#define HAL_FILE_FORWARD_CALL(method, ...) \
  assert(impl != nullptr);                 \
  return impl->file.method(__VA_ARGS__);

// An enciphered file's header is not the file's: sizes and positions leave it out, seeks skip it.
namespace {
constexpr uint64_t kCipherHeader = cache_cipher::kHeaderBytes;
uint64_t contentSize(const uint64_t onCard) { return onCard > kCipherHeader ? onCard - kCipherHeader : 0; }
}  // namespace

void HalFile::flush() { HAL_FILE_WRAPPED_CALL(flush, ); }
size_t HalFile::getName(char* name, size_t len) { HAL_FILE_WRAPPED_CALL(getName, name, len); }
size_t HalFile::size() {
  HAL_FILE_DRAIN();
  assert(impl != nullptr);
  return static_cast<size_t>(impl->cipher ? contentSize(impl->file.size()) : impl->file.size());
}
size_t HalFile::fileSize() { return static_cast<size_t>(fileSize64()); }
uint64_t HalFile::fileSize64() {
  HAL_FILE_DRAIN();
  assert(impl != nullptr);
  return impl->cipher ? contentSize(impl->file.fileSize()) : impl->file.fileSize();
}
bool HalFile::seek(size_t pos) { return seek64(pos); }
bool HalFile::seek64(uint64_t pos) {
  HAL_FILE_DRAIN();
  HalStorage::StorageLock lock;
  assert(impl != nullptr);
  return impl->file.seekSet(impl->cipher ? pos + kCipherHeader : pos);
}
bool HalFile::seekCur(int64_t offset) {
  HAL_FILE_DRAIN();
  HalStorage::StorageLock lock;
  assert(impl != nullptr);
  if (impl->cipher && static_cast<int64_t>(impl->file.position()) - static_cast<int64_t>(kCipherHeader) + offset < 0) {
    return false;
  }
  return impl->file.seekCur(offset);
}
bool HalFile::seekSet(size_t offset) { return seek64(offset); }
int HalFile::available() const {
  if (impl && impl->wb.active()) drainWriteBehind();
  HAL_FILE_FORWARD_CALL(available, );
}
size_t HalFile::position() const {
  assert(impl != nullptr);
  // the pending bytes are already "written" for the caller
  return static_cast<size_t>(impl->cipher ? contentSize(impl->file.position()) + impl->wb.pending()
                                          : impl->file.position() + impl->wb.pending());
}
int HalFile::read(void* buf, size_t count) {
  HAL_FILE_DRAIN();
  HalStorage::StorageLock lock;
  assert(impl != nullptr);
  if (!impl->cipher) return impl->file.read(buf, count);
  RawFsFile raw{impl->file};
  return cache_cipher::read(raw, *impl->cipher, buf, count);
}
int HalFile::read() {
  uint8_t b = 0;
  return read(&b, 1) == 1 ? b : -1;
}
namespace {
// One write to the card, enciphered when the file is of an enciphered folder (the caller holds the storage lock). The
// bytes are the caller's, never touched unless they are in RAM (cache_cipher::write enciphers those where they are
// and restores them).
template <class ImplT>
size_t rawWrite(ImplT& impl, const void* buf, const size_t count) {
  if (!impl.cipher) return impl.file.write(buf, count);
  RawFsFile raw{impl.file};
  return cache_cipher::write(raw, *impl.cipher, buf, count, writableRam(buf));
}
}  // namespace

size_t HalFile::write(const void* buf, size_t count) {
  assert(impl != nullptr);
  if (impl->wb.active()) {
    Impl* const self = impl.get();
    return self->wb.write(static_cast<const uint8_t*>(buf), count, [self](const uint8_t* p, size_t n) -> size_t {
      HalStorage::StorageLock lock;
      return rawWrite(*self, p, n);
    });
  }
  HalStorage::StorageLock lock;
  return rawWrite(*impl, buf, count);
}
size_t HalFile::write(uint8_t b) { return write(&b, 1); }

bool HalFile::drainWriteBehind() const {
  Impl* const self = impl.get();
  return self->wb.drain([self](const uint8_t* p, size_t n) -> size_t {
    HalStorage::StorageLock lock;
    return rawWrite(*self, p, n);
  });
}

bool HalFile::beginWriteBuffer(size_t capacity) {
  if (!impl) return false;
  return impl->wb.begin(capacity);
}

bool HalFile::endWriteBuffer() {
  if (!impl) return false;
  drainWriteBehind();
  return impl->wb.end();
}
bool HalFile::sync() { HAL_FILE_WRAPPED_CALL(sync, ); }
bool HalFile::rename(const char* newPath) { HAL_FILE_WRAPPED_CALL(rename, newPath); }
bool HalFile::isDirectory() const { HAL_FILE_FORWARD_CALL(isDirectory, ); }
void HalFile::rewindDirectory() { HAL_FILE_WRAPPED_CALL(rewindDirectory, ); }

bool HalFile::close() {
  if (!impl) return true;
  if (impl->wb.active()) {
    drainWriteBehind();
    impl->wb.end();
  }
  HalStorage::StorageLock lock;
  const bool ok = impl->file.close();
  impl.reset();
  return ok;
}

HalFile HalFile::openNextFile() {
  HalStorage::StorageLock lock;
  assert(impl != nullptr);
  FsFile next = impl->file.openNextFile();
  if (!next) return HalFile();
  auto fileImpl = std::unique_ptr<Impl>(new (std::nothrow) Impl(std::move(next)));
  if (!fileImpl) {
    LOG_ERR("HAL", "OOM allocating directory file handle");
    return HalFile();
  }
  return HalFile(std::move(fileImpl));
}

bool HalFile::isOpen() const { return impl != nullptr && impl->file.isOpen(); }
HalFile::operator bool() const { return isOpen(); }
