#include "SdHyphenationPack.h"

#include <HalStorage.h>
#include <esp_heap_caps.h>
#include <Logging.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "HyphenationCommon.h"
#include "HyphenationPackFormat.h"
#include "PagedPatternSource.h"
#include "LanguageRegistry.h"

namespace {
constexpr char kDir[] = "/.inkopt/hyphenation";
constexpr size_t kMaxLoaded = 2;  // books rarely mix more than two languages

// Pack buffers come from malloc/heap_caps_malloc, so they are released with free().
struct BufferFree {
  void operator()(uint8_t* p) const { free(p); }
};
using Buffer = std::unique_ptr<uint8_t[], BufferFree>;

// Large packs (German is ~200 KB) go to PSRAM where the board has it; elsewhere they need a free block in internal RAM
// and a pack that does not fit is simply not loaded (the book is laid out without hyphenation for that language).
uint8_t* allocatePackBuffer(const size_t size) {
#ifdef BOARD_HAS_PSRAM
  if (auto* p = static_cast<uint8_t*>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))) return p;
#endif
  return static_cast<uint8_t*>(malloc(size));
}

// Reads a pack file through SdFat for PagedPatternSource. The file stays open while the pack is cached.
class SdFileReader {
 public:
  explicit SdFileReader(FsFile file) : file_(std::move(file)) {}
  SdFileReader(SdFileReader&&) = default;
  SdFileReader& operator=(SdFileReader&&) = default;
  ~SdFileReader() {
    if (file_) file_.close();
  }
  size_t readAt(const size_t offset, uint8_t* out, const size_t len) {
    if (!file_.seekSet(static_cast<uint32_t>(offset))) return 0;
    const int got = file_.read(out, len);
    return got > 0 ? static_cast<size_t>(got) : 0;
  }

 private:
  FsFile file_;
};
using StreamedSource = PagedPatternSource<SdFileReader>;

struct Loaded {
  std::string tag;  // empty slot = unused; `hyphenator` null = remembered miss
  Buffer buffer;    // whole-file packs
  std::unique_ptr<StreamedSource> source;  // streamed packs
  // The hyphenator keeps a reference to these, so they must not move when the Loaded is moved into the cache.
  std::unique_ptr<SerializedHyphenationPatterns> patterns;
  std::unique_ptr<LanguageHyphenator> hyphenator;
};

std::vector<Loaded>& cache() {
  static std::vector<Loaded> c;
  return c;
}
std::vector<std::string>& misses() {
  static std::vector<std::string> m;
  return m;
}

// Our own pack first, then the CPHY packs other firmware installs (CrossPoint, CrossInk, witchhunt-reader).
constexpr const char* kCphyDirs[] = {"/.inkopt/hyphenation", "/.crosspoint/hyphenation", "/.crossink/hyphenation"};

// Reads a whole file of at most maxSize bytes into a new buffer; null when absent, too big or short.
Buffer readWhole(const std::string& path, const size_t minSize, const size_t maxSize,
                                     size_t& sizeOut) {
  if (!Storage.exists(path.c_str())) return nullptr;
  FsFile file;
  if (!Storage.openFileForRead("HYPH", path, file)) return nullptr;
  const size_t size = file.size();
  if (size < minSize || size > maxSize) {
    file.close();
    return nullptr;
  }
  Buffer buf(allocatePackBuffer(size));
  if (!buf) {
    file.close();
    return nullptr;
  }
  const bool readOk = file.read(buf.get(), size) == static_cast<int>(size);
  file.close();
  if (!readOk) return nullptr;
  sizeOut = size;
  return buf;
}

// Packs up to this size are read into memory whole (fast lookups); bigger ones are streamed from the card, so a
// 200 KB German pack needs a 4 KB page cache instead of a 200 KB block. PSRAM boards keep everything resident.
#ifdef BOARD_HAS_PSRAM
constexpr size_t kResidentLimit = HyphenationPack::kMaxFileSize;
#else
constexpr size_t kResidentLimit = 32 * 1024;
#endif

void makeHyphenator(Loaded& out, const HyphenationPack::Parsed& parsed) {
  const size_t minPrefix = parsed.minPrefix ? parsed.minPrefix : LiangWordConfig::kDefaultMinPrefix;
  const size_t minSuffix = parsed.minSuffix ? parsed.minSuffix : LiangWordConfig::kDefaultMinSuffix;
  const SerializedHyphenationPatterns& patterns = *out.patterns;
  out.hyphenator.reset(parsed.script == 1 ? new LanguageHyphenator(patterns, isCyrillicLetter, toLowerCyrillic,
                                                                    minPrefix, minSuffix)
                                          : new LanguageHyphenator(patterns, isLatinLetter, toLowerLatin,
                                                                   minPrefix, minSuffix));
}

// Opens `path` and, when it is a valid own-format pack too big to keep resident, prepares a streamed source.
bool loadStreamedPack(const std::string& path, Loaded& out) {
  if (!Storage.exists(path.c_str())) return false;
  FsFile file;
  if (!Storage.openFileForRead("HYPH", path, file)) return false;
  const size_t size = file.size();
  if (size <= kResidentLimit || size > HyphenationPack::kMaxFileSize) {
    file.close();
    return false;
  }
  uint8_t head[HyphenationPack::kHeaderSize + 4];
  if (file.read(head, sizeof(head)) != static_cast<int>(sizeof(head))) {
    file.close();
    return false;
  }
  // Same checks as HyphenationPack::parse(), which needs the whole blob; here only the header is read.
  HyphenationPack::Parsed parsed;
  if (head[0] != 'I' || head[1] != 'H' || head[2] != 'Y' || head[3] != 'P' || head[4] > 1) {
    file.close();
    return false;
  }
  const size_t blobLen = size - HyphenationPack::kHeaderSize;
  const size_t root = (static_cast<size_t>(head[8]) << 24) | (static_cast<size_t>(head[9]) << 16) |
                      (static_cast<size_t>(head[10]) << 8) | static_cast<size_t>(head[11]);
  if (root < 4 || root >= blobLen) {
    file.close();
    return false;
  }
  parsed.script = head[4];
  parsed.minPrefix = head[5];
  parsed.minSuffix = head[6];
  parsed.size = blobLen - 4;
  parsed.rootOffset = root - 4;
  out.source.reset(new StreamedSource(SdFileReader(std::move(file)), HyphenationPack::kHeaderSize + 4, parsed.size));
  if (!out.source->ok()) {
    out.source.reset();
    return false;
  }
  out.patterns.reset(new SerializedHyphenationPatterns{parsed.rootOffset, nullptr, parsed.size, out.source.get()});
  makeHyphenator(out, parsed);
  return true;
}

bool loadPack(const std::string& tag, Loaded& out) {
  Buffer buf;
  HyphenationPack::Parsed parsed;
  size_t size = 0;
  const std::string ownPath = std::string(kDir) + "/hyph-" + tag + ".trie";
  if (loadStreamedPack(ownPath, out)) {
    out.tag = tag;
    return true;
  }
  buf = readWhole(ownPath, HyphenationPack::kHeaderSize + 5, HyphenationPack::kMaxFileSize, size);
  if (buf && !HyphenationPack::parse(buf.get(), size, parsed)) {
    LOG_ERR("HYPH", "Invalid hyphenation pack %s", ownPath.c_str());
    buf.reset();
  }
  if (!buf) {
    for (const char* dir : kCphyDirs) {
      const std::string path = std::string(dir) + "/hyph-" + tag + ".cphyph";
      buf = readWhole(path, HyphenationPack::kCphyHeaderSize + 1,
                      HyphenationPack::kCphyHeaderSize + HyphenationPack::kCphyMaxPayload, size);
      if (!buf) continue;
      if (HyphenationPack::parseCphy(buf.get(), size, tag.c_str(), parsed)) break;
      LOG_ERR("HYPH", "Invalid CPHY hyphenation pack %s", path.c_str());
      buf.reset();
    }
  }
  if (!buf) return false;
  out.tag = tag;
  out.buffer = std::move(buf);
  out.patterns.reset(new SerializedHyphenationPatterns{parsed.rootOffset, parsed.data, parsed.size, nullptr});
  makeHyphenator(out, parsed);
  return true;
}
}  // namespace

namespace SdHyphenationPack {

const LanguageHyphenator* find(const std::string& primaryTag) {
  if (primaryTag.empty() || primaryTag.size() > 8) return nullptr;
  for (const char c : primaryTag) {
    if (c < 'a' || c > 'z') return nullptr;  // tags are lower-cased by the caller; refuse path tricks
  }
  auto& c = cache();
  for (const auto& e : c) {
    if (e.tag == primaryTag) return e.hyphenator.get();
  }
  for (const auto& m : misses()) {
    if (m == primaryTag) return nullptr;
  }
  if (!Storage.ready()) return nullptr;
  Loaded fresh;
  if (!loadPack(primaryTag, fresh)) {
    misses().push_back(primaryTag);
    return nullptr;
  }
  if (c.size() >= kMaxLoaded) c.erase(c.begin());  // oldest pack out; frees its trie
  c.push_back(std::move(fresh));
  LOG_INF("HYPH", "Loaded SD hyphenation pack: %s", primaryTag.c_str());
  return c.back().hyphenator.get();
}

void forgetMisses() {
  misses().clear();
  cache().clear();  // reload from the card on the next lookup
}

void install() { setExternalHyphenatorFinder(&find); }

}  // namespace SdHyphenationPack
