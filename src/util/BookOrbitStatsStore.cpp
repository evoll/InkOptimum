#include "BookOrbitStatsStore.h"

#include <HalStorage.h>
#include <Logging.h>
#include <SafeWrite.h>

namespace BookOrbitStatsStore {
namespace {
constexpr char TAG[] = "BOS";
constexpr char DIR[] = "/.inkopt/bookorbit";

std::string pathFor(const std::string& hash) { return std::string(DIR) + "/" + hash + ".bos"; }

bool load(const std::string& hash, std::string& blob) {
  blob.clear();
  const std::string path = pathFor(hash);
  safewrite::recover(Storage, path);
  if (!Storage.exists(path.c_str())) return true;
  HalFile f;
  if (!Storage.openFileForRead(TAG, path, f)) return false;
  const size_t size = f.size();
  if (size > bookorbitstats::kHeaderSize + bookorbitstats::kMaxQueued * bookorbitstats::kRecordSize) {
    f.close();
    return false;  // not a queue this firmware wrote
  }
  blob.resize(size);
  const int got = size ? f.read(&blob[0], size) : 0;
  f.close();
  if (got < 0 || static_cast<size_t>(got) != size) {
    blob.clear();
    return false;
  }
  return true;
}

bool store(const std::string& hash, const std::string& blob) {
  const std::string path = pathFor(hash);
  if (blob.empty()) {
    Storage.remove((path + ".old").c_str());
    if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
    return true;
  }
  if (!Storage.ensureDirectoryExists("/.inkopt") || !Storage.ensureDirectoryExists(DIR)) return false;
  // Written beside the queue first, so a power cut never loses it.
  return safewrite::writeWith<HalFile>(Storage, TAG, path,
                                       [&blob](HalFile& f) { return f.write(blob.data(), blob.size()) == blob.size(); });
}
}  // namespace

bool append(const std::string& documentHash, const std::vector<bookorbitstats::Event>& events, int64_t now) {
  if (!bookorbitstats::isDocumentHash(documentHash) || events.empty()) return false;
  std::string blob;
  if (!load(documentHash, blob)) {
    blob.clear();  // an unreadable queue is replaced rather than blocking new events
  }
  if (!bookorbitstats::append(blob, events, now)) {
    blob.clear();
    if (!bookorbitstats::append(blob, events, now)) return false;
  }
  return store(documentHash, blob);
}

size_t queued(const std::string& documentHash) {
  if (!bookorbitstats::isDocumentHash(documentHash)) return 0;
  std::string blob;
  if (!load(documentHash, blob)) return 0;
  return bookorbitstats::count(blob);
}

std::vector<bookorbitstats::Event> readFront(const std::string& documentHash, size_t max) {
  std::string blob;
  if (!bookorbitstats::isDocumentHash(documentHash) || !load(documentHash, blob)) return {};
  return bookorbitstats::read(blob, 0, max);
}

bool dropFront(const std::string& documentHash, size_t n) {
  std::string blob;
  if (!bookorbitstats::isDocumentHash(documentHash) || !load(documentHash, blob)) return false;
  bookorbitstats::dropFirst(blob, n);
  return store(documentHash, blob);
}

}  // namespace BookOrbitStatsStore
