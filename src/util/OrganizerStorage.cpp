#include "OrganizerStorage.h"

#include <FileReplace.h>
#include <HalStorage.h>
#include <Logging.h>

#include <memory>

namespace {
class SdFileIo : public organizer::FileIo {
 public:
  bool exists(const std::string& path) override { return Storage.exists(path.c_str()); }

  bool readAll(const std::string& path, std::string& out, const size_t maxBytes) override {
    HalFile f;
    if (!Storage.openFileForRead("ORG", path, f)) return false;
    if (f.fileSize64() > maxBytes) return false;
    out.clear();
    out.reserve(static_cast<size_t>(f.fileSize64()));
    char buf[256];
    int n;
    while ((n = f.read(buf, sizeof(buf))) > 0) out.append(buf, static_cast<size_t>(n));
    return n >= 0;
  }

  bool writeAtomic(const std::string& path, const std::string& data) override {
    const std::string tmp = path + ".tmp";
    {
      HalFile f;
      if (!Storage.openFileForWrite("ORG", tmp, f)) return false;
      const size_t w = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
      f.flush();
      f.close();
      if (w != data.size()) {
        Storage.remove(tmp.c_str());
        return false;
      }
    }
    if (!FileReplace::replace(Storage, tmp.c_str(), path.c_str())) {
      Storage.remove(tmp.c_str());
      return false;
    }
    return true;
  }

  bool remove(const std::string& path) override { return Storage.remove(path.c_str()); }
  bool rename(const std::string& from, const std::string& to) override {
    return Storage.rename(from.c_str(), to.c_str());
  }
  bool makeDir(const std::string& path) override { return Storage.exists(path.c_str()) || Storage.mkdir(path.c_str()); }

  bool listDir(const std::string& dir, std::vector<std::string>& names) override {
    HalFile d = Storage.open(dir.c_str());
    if (!d || !d.isDirectory()) return false;
    for (HalFile f = d.openNextFile(); f; f = d.openNextFile()) {
      if (f.isDirectory()) {
        f.close();
        continue;
      }
      char name[64];
      f.getName(name, sizeof(name));
      f.close();
      names.emplace_back(name);
    }
    return true;
  }
};

SdFileIo& io() {
  static SdFileIo instance;
  return instance;
}

std::unique_ptr<organizer::Store>& slot() {
  static std::unique_ptr<organizer::Store> store;
  return store;
}
}  // namespace

organizer::Store& organizerStore() {
  auto& s = slot();
  if (!s) s = std::make_unique<organizer::Store>(io());
  return *s;
}

bool organizerEnsureLoaded() {
  organizer::Store& s = organizerStore();
  if (s.loaded()) return true;
  if (!Storage.ready()) return false;
  if (!s.load()) {
    LOG_ERR("ORG", "Organizer index could not be loaded");
    return false;
  }
  return true;
}

void organizerForget() { slot().reset(); }
