#pragma once

#include <CacheCipherFile.h>
#include <Print.h>
#include <common/FsApiConstants.h>
#include <freertos/semphr.h>

#include <memory>
#include <string>
#include <vector>

class HalFile;

enum class UsbDriveState : uint8_t { Unsupported, WaitingForHost, Connected, Ejected, Disconnected, IoError };

class HalStorage {
 public:
  HalStorage();
  bool begin();
  bool ready() const;
  // Card answered but has no FAT32/exFAT volume (blank, unpartitioned, other file system): offer to format it.
  bool cardNeedsFormat() const;
  uint64_t rawCardBytes();  // capacity the card reports, 0 without a readable card
  // Writes FAT32 (up to 32 GB) or exFAT over the whole card. ALL DATA IS LOST. True when the new volume is mounted.
  bool formatCard(print_t* progress = nullptr);
  void prepareForDeepSleep();
  bool beginUsbDrive();
  bool disconnectUsbDriveHost();
  void endUsbDrive();
  UsbDriveState usbDriveState() const;
  std::vector<String> listFiles(const char* path = "/", int maxFiles = 200);
  String readFile(const char* path);
  // SDCardManager already uses a bounded 1 KiB stream buffer; make the HAL
  // default match it so normal callers don't accidentally fall back to 256 B.
  bool readFileToStream(const char* path, Print& out, size_t chunkSize = 1024);
  size_t readFileToBuffer(const char* path, char* buffer, size_t bufferSize, size_t maxBytes = 0);
  bool writeFile(const char* path, const String& content);
  bool ensureDirectoryExists(const char* path);

  HalFile open(const char* path, const oflag_t oflag = O_RDONLY);
  bool mkdir(const char* path, const bool pFlag = true);
  bool exists(const char* path);
  bool remove(const char* path);
  bool rename(const char* oldPath, const char* newPath);
  bool rmdir(const char* path);
  // Whether two paths name one file or folder. FAT compares names without case, so
  // "/Books/a.epub" and "/books/A.EPUB" are the same file, which comparing the strings misses.
  // False when either cannot be opened, `same` then false as well.
  bool areSameFile(const char* first, const char* second, bool& same);

  bool openFileForRead(const char* moduleName, const char* path, HalFile& file);
  bool openFileForRead(const char* moduleName, const std::string& path, HalFile& file);
  bool openFileForRead(const char* moduleName, const String& path, HalFile& file);
  bool openFileForWrite(const char* moduleName, const char* path, HalFile& file);
  bool openFileForWrite(const char* moduleName, const std::string& path, HalFile& file);
  bool openFileForWrite(const char* moduleName, const String& path, HalFile& file);
  bool removeDir(const char* path);

  uint64_t getCardTotalBytes();
  uint64_t getCardUsedBytes();

  // At-rest cipher for a protected book's cache folder (lib/CacheCipher/CacheCipherFile.h, docs/CACHE_CIPHER.md).
  // Every file opened under a folder that holds the marker `cipher.bin` is enciphered on the card; HalFile hides the
  // header, so sizes, positions and seeks are the content's. The key of a folder comes from `source` (the firmware
  // installs one made from the device secret); without it a marked folder cannot be read or written at all.
  void setCacheKeySource(cache_cipher::KeySource source);
  // Marks the existing folder `folder` ("/.inkopt/epub_<n>") enciphered: a new random salt in its marker. Files made
  // there afterwards are enciphered; anything already in it must be emptied first (book_protection::encipherCache).
  bool markCacheFolderEnciphered(const char* folder);
  // Whether `folder` is marked and this device has its key.
  bool cacheFolderEnciphered(const char* folder);
  // The file's bytes as they are on the card, never deciphered: for whatever hands files to the outside (the web
  // server's download), which then gives out an enciphered folder's files enciphered.
  HalFile openRaw(const char* path, oflag_t oflag = O_RDONLY);

  static HalStorage& getInstance() { return instance; }

  class StorageLock;

 private:
  static HalStorage instance;

  // Attaches the cipher to `file`, just opened at `path`, when its folder is enciphered. A file that is not one of the
  // folder's (no header) is removed; one the heap or the card refused is kept; either way the open fails. Under the
  // storage lock.
  void attachCacheCipher(HalFile& file, const char* path, bool mayWrite);
  cache_cipher::FolderState cacheFolderState(const char* path, size_t folderLen,
                                             uint8_t (&key)[cache_cipher::kKeyBytes]);
  // Whether `path` lies in a folder enciphered under a key this device cannot have: such a file is never opened.
  bool cacheFolderRefuses(const char* path);
  // Whether `path` lies in a marked folder (the whole-file helpers then go through HalFile). Takes the lock.
  bool insideEncipheredFolder(const char* path);
  HalFile openRawLocked(const char* path, oflag_t oflag);

  bool initialized = false;
  SemaphoreHandle_t storageMutex = nullptr;
  cache_cipher::FolderTable cipherFolders_;
  cache_cipher::KeySource cacheKeySource_ = nullptr;
};

#define Storage HalStorage::getInstance()

class HalFile : public Print {
  friend class HalStorage;
  class Impl;
  std::unique_ptr<Impl> impl;
  explicit HalFile(std::unique_ptr<Impl> impl);
  bool drainWriteBehind() const;  // pending write-behind bytes to the card; takes the storage lock

 public:
  HalFile();
  ~HalFile();
  HalFile(HalFile&&);
  HalFile& operator=(HalFile&&);
  HalFile(const HalFile&) = delete;
  HalFile& operator=(const HalFile&) = delete;

  void flush();
  size_t getName(char* name, size_t len);
  size_t size();
  size_t fileSize();
  uint64_t fileSize64();
  bool seek(size_t pos);
  bool seek64(uint64_t pos);
  bool seekCur(int64_t offset);
  bool seekSet(size_t offset);
  int available() const;
  size_t position() const;
  int read(void* buf, size_t count);
  int read();
  size_t write(const void* buf, size_t count);
  size_t write(uint8_t b) override;
  // Opt-in write-behind buffering for a file that is written in many tiny pieces (the section cache). While it is on,
  // write() collects bytes without taking the storage lock; every other call drains first, position()/size() include
  // the pending bytes, and a failed block write makes write() return 0 from then on. endWriteBuffer() drains, turns
  // buffering off and returns false when any byte was lost. false from begin: no memory, the file stays unbuffered.
  bool beginWriteBuffer(size_t capacity = 4096);
  bool endWriteBuffer();
  bool sync();
  bool rename(const char* newPath);
  bool isDirectory() const;
  void rewindDirectory();
  bool close();
  HalFile openNextFile();
  bool isOpen() const;
  operator bool() const;
};

#ifndef HAL_STORAGE_IMPL
using FsFile = HalFile;
#endif

#ifdef SdMan
#undef SdMan
#endif