#include "BookPosition.h"

#include <BookProgress.h>
#include <Epub.h>
#include <Fb2.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Txt.h>
#include <Xtc.h>
#include <mbedtls/sha256.h>

#include <algorithm>
#include <cstring>

#include "BookArchiveUtils.h"
#include "activities/reader/BookReadingStats.h"
#include "activities/reader/EpubReaderUtils.h"
#include "activities/reader/XtcReaderNavigation.h"

namespace BookPosition {
namespace {

constexpr const char* CACHE_BASE = "/.inkopt";
constexpr const char* PENDING_NAME = "/pending_jump.bin";

enum class Kind { Epub, Converted, Xtc, Txt, Other };

Kind kindOf(const std::string& path) {
  if (FsHelpers::hasXtcExtension(path)) return Kind::Xtc;
  if (FsHelpers::hasTxtExtension(path)) return Kind::Txt;
  const bool isZip = FsHelpers::checkFileExtension(path, ".zip");
  const BookArchiveType archive = isZip ? detectBookArchiveType(path) : BookArchiveType::None;
  // Same routing as the file browser: these go through the FB2 converter and are read as a prepared package.
  if (FsHelpers::checkFileExtension(path, ".fb2") || FsHelpers::checkFileExtension(path, ".fb3") ||
      FsHelpers::checkFileExtension(path, ".docx") || FsHelpers::hasConvertedBookExtension(path) ||
      FsHelpers::hasMarkdownExtension(path) || archive == BookArchiveType::Fb2) {
    return Kind::Converted;
  }
  if (FsHelpers::hasEpubExtension(path) || archive == BookArchiveType::Epub) return Kind::Epub;
  return Kind::Other;
}

// Where the reader keeps this book: the file itself for an EPUB, the prepared package for a converted book (empty
// when it has never been opened).
std::string readerPathFor(const std::string& path, const Kind kind) {
  if (kind == Kind::Epub) return path;
  if (kind == Kind::Converted) {
    Fb2 converter(path, CACHE_BASE);
    const std::string pkg = converter.getCachePath() + "/package.epub";
    return Storage.exists(pkg.c_str()) ? pkg : std::string();
  }
  return path;
}

bool readSmall(const std::string& path, uint8_t* buf, size_t cap, size_t& got) {
  HalFile f;
  got = 0;
  if (!Storage.openFileForRead("BPOS", path, f)) return false;
  const int n = f.read(buf, cap);
  f.close();
  if (n < 0) return false;
  got = static_cast<size_t>(n);
  return true;
}

bool writeAtomic(const std::string& path, const uint8_t* data, size_t len) {
  const std::string tmp = path + ".tmp";
  HalFile f;
  if (!Storage.openFileForWrite("BPOS", tmp, f)) return false;
  const bool ok = f.write(data, len) == len;
  const bool closed = f.close();
  if (!ok || !closed) {
    Storage.remove(tmp.c_str());
    return false;
  }
  if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
  if (!Storage.rename(tmp.c_str(), path.c_str())) {
    Storage.remove(tmp.c_str());
    return false;
  }
  return true;
}

bool loadEpub(Epub& epub) { return epub.load(false, true); }

std::function<size_t(int)> cumulativeOf(const Epub& epub) {
  return [&epub](int i) { return epub.getCumulativeSpineItemSize(i); };
}

bool readEpub(const std::string& readerPath, const bool converted, Info& out) {
  Epub epub(readerPath, CACHE_BASE);
  if (!loadEpub(epub)) return true;  // never opened: the book exists, there is no position
  out.title = epub.getTitle();
  out.author = epub.getAuthor();
  int spine = 0;
  float inSpine = 0.0f;
  bool have = false;
  uint8_t pending[bookprogress::kPendingBytes];
  size_t got = 0;
  // A position sent by the phone that the reader has not applied yet counts as the current one.
  if (readSmall(epub.getCachePath() + PENDING_NAME, pending, sizeof(pending), got) &&
      bookprogress::decodePending(pending, got, spine, inSpine)) {
    have = true;
  } else {
    EpubReaderUtils::Progress p;
    if (EpubReaderUtils::loadProgress(epub, p)) {
      have = true;
      spine = p.spineIndex;
      inSpine = p.hasPageCount && p.pageCount > 0
                    ? std::min(1.0f, static_cast<float>(p.pageNumber) / static_cast<float>(p.pageCount))
                    : 0.0f;
    }
  }
  if (!have) return true;
  const int count = epub.getSpineItemsCount();
  if (spine < 0 || spine >= count || epub.getBookSize() == 0) return true;
  out.hasPosition = true;
  out.percent = epub.calculateProgress(spine, inSpine) * 100.0f;
  out.spineCount = count;
  if (!converted) {  // spine numbers of converted books differ between device and app
    out.hasSpine = true;
    out.spine = spine;
    out.inSpine = inSpine;
  }
  return true;
}

bool readXtc(const std::string& path, Info& out) {
  Xtc xtc(path, CACHE_BASE);
  if (!xtc.load()) return true;
  out.title = xtc.getTitle();
  out.author = xtc.getAuthor();
  uint8_t d[4];
  size_t got = 0;
  if (!readSmall(xtc.getCachePath() + "/progress.bin", d, sizeof(d), got) || got != 4) return true;
  const uint32_t page = d[0] | (d[1] << 8) | (d[2] << 16) | (static_cast<uint32_t>(d[3]) << 24);
  const uint32_t count = xtc.getPageCount();
  if (count == 0 || page >= count) return true;
  out.hasPosition = true;
  out.percent = static_cast<float>(page + 1) * 100.0f / static_cast<float>(count);
  return true;
}

bool readTxt(const std::string& path, Info& out) {
  Txt txt(path, CACHE_BASE);
  uint8_t d[6];
  size_t got = 0;
  // The 6-byte form carries the file offset of the page: the share of the file is exact.
  if (!readSmall(txt.getCachePath() + "/progress.bin", d, sizeof(d), got) || got != 6) return true;
  const uint32_t offset = d[2] | (d[3] << 8) | (d[4] << 16) | (static_cast<uint32_t>(d[5]) << 24);
  HalFile f;
  if (!Storage.openFileForRead("BPOS", path, f)) return true;
  const size_t size = f.size();
  f.close();
  if (size == 0 || offset >= size) return true;
  out.hasPosition = true;
  out.percent = static_cast<float>(offset) * 100.0f / static_cast<float>(size);
  return true;
}

std::string cachePathFor(const std::string& path, const Kind kind) {
  switch (kind) {
    case Kind::Xtc: return Xtc(path, CACHE_BASE).getCachePath();
    case Kind::Txt: return Txt(path, CACHE_BASE).getCachePath();
    default: {
      const std::string rp = readerPathFor(path, kind);
      return rp.empty() ? std::string() : Epub(rp, CACHE_BASE).getCachePath();
    }
  }
}

}  // namespace

bool bookId(const std::string& path, std::string& out) {
  HalFile f;
  if (!Storage.openFileForRead("BID", path, f)) return false;
  const uint64_t size = f.size();
  uint8_t prefix[8];
  bookprogress::sizePrefix(size, prefix);
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts(&ctx, 0);
  mbedtls_sha256_update(&ctx, prefix, sizeof(prefix));
  uint8_t buf[512];
  size_t left = static_cast<size_t>(std::min<uint64_t>(size, bookprogress::kBookIdPrefixBytes));
  bool ok = true;
  while (left > 0) {
    const int n = f.read(buf, std::min(left, sizeof(buf)));
    if (n <= 0) {
      ok = false;
      break;
    }
    mbedtls_sha256_update(&ctx, buf, static_cast<size_t>(n));
    left -= static_cast<size_t>(n);
  }
  uint8_t digest[32];
  mbedtls_sha256_finish(&ctx, digest);
  mbedtls_sha256_free(&ctx);
  f.close();
  if (!ok) return false;
  out = bookprogress::bookIdFromDigest(digest);
  return true;
}

bool read(const std::string& path, Info& out) {
  out = Info();
  if (!Storage.exists(path.c_str())) return false;
  out.fileExists = true;
  const Kind kind = kindOf(path);
  switch (kind) {
    case Kind::Xtc: return readXtc(path, out);
    case Kind::Txt: return readTxt(path, out);
    case Kind::Epub:
    case Kind::Converted: {
      const std::string rp = readerPathFor(path, kind);
      if (rp.empty()) return true;
      return readEpub(rp, kind == Kind::Converted, out);
    }
    default: return true;
  }
}

ApplyResult apply(const std::string& path, float percent, const bool hasSpine, const int spine, const float inSpine,
                  float& percentOut, bool& exact) {
  exact = false;
  if (!Storage.exists(path.c_str())) return ApplyResult::NotFound;
  const Kind kind = kindOf(path);
  percent = std::clamp(percent, 0.0f, 100.0f);
  if (kind == Kind::Xtc) {
    Xtc xtc(path, CACHE_BASE);
    if (!xtc.load() || xtc.getPageCount() == 0) return ApplyResult::Failed;
    const uint32_t page = xtcPageForPercent(percent, xtc.getPageCount());
    const uint8_t d[4] = {static_cast<uint8_t>(page), static_cast<uint8_t>(page >> 8), static_cast<uint8_t>(page >> 16),
                          static_cast<uint8_t>(page >> 24)};
    Storage.mkdir(xtc.getCachePath().c_str(), true);
    if (!writeAtomic(xtc.getCachePath() + "/progress.bin", d, sizeof(d))) return ApplyResult::Failed;
    percentOut = static_cast<float>(page + 1) * 100.0f / static_cast<float>(xtc.getPageCount());
    exact = true;
    return ApplyResult::Ok;
  }
  if (kind != Kind::Epub && kind != Kind::Converted) return ApplyResult::Unsupported;  // TXT/others: no layout to map
  const std::string rp = readerPathFor(path, kind);
  if (rp.empty()) return ApplyResult::Unsupported;  // a converted book that was never opened has no package yet
  Epub epub(rp, CACHE_BASE);
  if (!loadEpub(epub) || epub.getSpineItemsCount() == 0 || epub.getBookSize() == 0) return ApplyResult::Unsupported;
  const auto cum = cumulativeOf(epub);
  bookprogress::Spot spot;
  if (kind == Kind::Epub && hasSpine && spine >= 0 && spine < epub.getSpineItemsCount()) {
    spot.spine = spine;
    spot.inSpine = std::clamp(inSpine, 0.0f, 1.0f);
  } else {
    spot = bookprogress::locate(epub.getSpineItemsCount(), epub.getBookSize(), percent, cum);
  }
  uint8_t rec[bookprogress::kPendingBytes];
  bookprogress::encodePending(spot.spine, spot.inSpine, rec);
  Storage.mkdir(epub.getCachePath().c_str(), true);
  if (!writeAtomic(epub.getCachePath() + PENDING_NAME, rec, sizeof(rec))) return ApplyResult::Failed;
  percentOut = epub.calculateProgress(spot.spine, spot.inSpine) * 100.0f;
  return ApplyResult::Ok;
}

State state(const std::string& path) {
  const Kind kind = kindOf(path);
  const std::string cache = cachePathFor(path, kind);
  if (cache.empty()) return State::None;
  if (BookReadingStats::load(cache).isCompleted) return State::Finished;
  uint8_t d[6] = {0};
  size_t got = 0;
  if (!readSmall(cache + "/progress.bin", d, sizeof(d), got) || got == 0) return State::None;
  // A saved position at the very start (all zero) does not count as started.
  if (kind == Kind::Txt && got >= 2) return (d[0] | d[1] | (got >= 6 ? (d[2] | d[3] | d[4] | d[5]) : 0)) ? State::Reading : State::None;
  for (size_t i = 0; i < std::min<size_t>(got, 4); i++) {
    if (d[i]) return State::Reading;
  }
  return State::None;
}

}  // namespace BookPosition
