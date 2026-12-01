#pragma once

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

  static HalStorage& getInstance() { return instance; }

  class StorageLock;

 private:
  static HalStorage instance;

  bool initialized = false;
  SemaphoreHandle_t storageMutex = nullptr;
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