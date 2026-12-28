#include "ClippingStore.h"

#include <BookOrbitHighlights.h>

#include <HalStorage.h>
#include <Logging.h>
#include <SafeWrite.h>
#include <Serialization.h>
#include <uzlib.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
constexpr uint8_t CLIPPING_FILE_VERSION = 2;
constexpr char CLIPPING_DIR[] = "/.inkopt/clippings";
constexpr char KINDLE_EXPORT[] = "/My Clippings.txt";

bool writeFixed(FsFile& file, const void* data, const size_t size) {
  return file.write(reinterpret_cast<const uint8_t*>(data), size) == size;
}

bool readFixed(FsFile& file, void* data, const size_t size) {
  return file.read(reinterpret_cast<uint8_t*>(data), size) == static_cast<int>(size);
}
}  // namespace

namespace {
// Removes a state file together with its side files, so that recover() cannot bring it back.
void removeWithBackup(const std::string& path) {
  for (const char* suffix : {".old", ".tmp", ""}) {
    const std::string name = path + suffix;
    if (Storage.exists(name.c_str())) Storage.remove(name.c_str());
  }
}
}  // namespace

std::string ClippingStore::makeStorePath(const std::string& filePath, const std::string& bookType) {
  const uint32_t crc = uzlib_crc32(filePath.data(), static_cast<unsigned int>(filePath.size()), 0);
  return std::string(CLIPPING_DIR) + "/" + bookType + "_" + std::to_string(crc) + ".bin";
}

bool ClippingStore::loadForBook(const std::string& filePath, const std::string& title, const std::string& author,
                                const std::string& bookType) {
  filePath_ = filePath;
  title_ = title;
  author_ = author;
  bookType_ = bookType;
  storePath_ = makeStorePath(filePath, bookType);
  clippings_.clear();
  clippings_.reserve(8);
  return load();
}

bool ClippingStore::getAllClippedBooks(std::vector<ClippedBookEntry>& out) {
  if (!Storage.exists(CLIPPING_DIR)) return true;

  const auto files = Storage.listFiles(CLIPPING_DIR);
  for (const auto& name : files) {
    const std::string nameStr = name.c_str();
    if (nameStr.size() < 5 || nameStr.compare(nameStr.size() - 4, 4, ".bin") != 0) continue;

    FsFile file;
    if (!Storage.openFileForRead("CLIP", std::string(CLIPPING_DIR) + "/" + nameStr, file)) continue;

    uint8_t version = 0;
    uint16_t count = 0;
    ClippedBookEntry entry;
    const bool ok = serialization::tryReadPod(file, version) && serialization::tryReadPod(file, count) &&
                    serialization::tryReadString(file, entry.title) &&
                    serialization::tryReadString(file, entry.author) &&
                    serialization::tryReadString(file, entry.path);
    file.close();
    if (!ok || version != CLIPPING_FILE_VERSION || count == 0 || count > MAX_CLIPPINGS || entry.path.empty()) {
      continue;
    }

    const size_t underscore = nameStr.find('_');
    entry.bookType = underscore == std::string::npos ? "epub" : nameStr.substr(0, underscore);
    entry.count = count;
    out.push_back(std::move(entry));
  }
  return true;
}

bool ClippingStore::randomQuote(ClippingQuote& quote, uint32_t (*randomBelow)(uint32_t)) {
  quote = {};
  if (!randomBelow) return false;
  std::vector<ClippedBookEntry> books;
  if (!getAllClippedBooks(books) || books.empty()) return false;
  uint32_t total = 0;
  for (const auto& b : books) total += b.count;
  if (total == 0) return false;

  uint32_t pick = randomBelow(total);
  for (const auto& b : books) {
    if (pick >= b.count) {
      pick -= b.count;
      continue;
    }
    FsFile file;
    if (!Storage.openFileForRead("CLIP", makeStorePath(b.path, b.bookType), file)) return false;
    uint8_t version = 0;
    uint16_t count = 0;
    std::string title, author, path;
    if (!serialization::tryReadPod(file, version) || !serialization::tryReadPod(file, count) ||
        !serialization::tryReadString(file, title) || !serialization::tryReadString(file, author) ||
        !serialization::tryReadString(file, path) || version != CLIPPING_FILE_VERSION || pick >= count) {
      file.close();
      return false;
    }
    Clipping clipping;
    bool ok = true;
    for (uint32_t i = 0; i <= pick && ok; ++i) ok = readFixed(file, &clipping, sizeof(clipping));
    file.close();
    if (!ok) return false;
    clipping.text[sizeof(clipping.text) - 1] = '\0';
    quote.text = clipping.text;
    quote.title = std::move(title);
    quote.author = std::move(author);
    return quote.text.find_first_not_of(" \t\r\n") != std::string::npos;
  }
  return false;
}

bool ClippingStore::load() {
  if (storePath_.empty()) return true;

  safewrite::recover(Storage, storePath_);
  FsFile file;
  if (!Storage.openFileForRead("CLIP", storePath_, file)) return true;

  uint8_t version = 0;
  uint16_t count = 0;
  std::string storedTitle;
  std::string storedAuthor;
  std::string storedPath;
  const bool headerOk = serialization::tryReadPod(file, version) &&
                        serialization::tryReadPod(file, count) &&
                        serialization::tryReadString(file, storedTitle) &&
                        serialization::tryReadString(file, storedAuthor) &&
                        serialization::tryReadString(file, storedPath);
  if (!headerOk || version != CLIPPING_FILE_VERSION || count > MAX_CLIPPINGS) {
    LOG_ERR("CLIP", "Invalid clipping file: %s", storePath_.c_str());
    file.close();
    return false;
  }

  clippings_.clear();
  // The validated file header already tells us the final vector size. Reserve
  // it exactly so books with many clippings do not repeatedly grow/copy the
  // vector while loading; the final memory footprint is unchanged.
  clippings_.reserve(count);
  for (uint16_t i = 0; i < count; ++i) {
    Clipping clipping;
    if (!readFixed(file, &clipping, sizeof(clipping))) {
      LOG_ERR("CLIP", "Truncated clipping file at record %u", i);
      file.close();
      clippings_.clear();
      return false;
    }
    clipping.chapterTitle[sizeof(clipping.chapterTitle) - 1] = '\0';
    clipping.text[sizeof(clipping.text) - 1] = '\0';
    clippings_.push_back(clipping);
  }
  file.close();
  return true;
}

bool ClippingStore::save() const {
  if (storePath_.empty()) return false;
  Storage.mkdir(CLIPPING_DIR, true);

  if (clippings_.empty()) {
    removeWithBackup(storePath_);
    return true;
  }

  return safewrite::writeWith<FsFile>(Storage, "CLIP", storePath_, [this](FsFile& file) {
  const uint8_t version = CLIPPING_FILE_VERSION;
  const uint16_t count = static_cast<uint16_t>(clippings_.size());
  bool ok = serialization::tryWritePod(file, version) &&
            serialization::tryWritePod(file, count) &&
            serialization::tryWriteString(file, title_) &&
            serialization::tryWriteString(file, author_) &&
            serialization::tryWriteString(file, filePath_);
  for (const auto& clipping : clippings_) {
    if (!ok) break;
    ok = writeFixed(file, &clipping, sizeof(clipping));
  }

  return ok;
  });
}

bool ClippingStore::appendKindleExport(const Clipping& clipping) const {
  FsFile file = Storage.open(KINDLE_EXPORT, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) {
    LOG_ERR("CLIP", "Unable to append %s", KINDLE_EXPORT);
    return false;
  }

  const char* chapter = clipping.chapterTitle[0] ? clipping.chapterTitle : "Unknown chapter";
  file.print(title_.c_str());
  if (!author_.empty()) {
    file.print(" (");
    file.print(author_.c_str());
    file.print(")");
  }
  file.print("\r\n");
  if (clipping.endPageNumber > clipping.pageNumber) {
    file.printf("- Your Highlight on %s | InkOptimum pages %u-%u\r\n\r\n", chapter,
                static_cast<unsigned>(clipping.pageNumber + 1),
                static_cast<unsigned>(clipping.endPageNumber + 1));
  } else {
    file.printf("- Your Highlight on %s | InkOptimum page %u\r\n\r\n", chapter,
                static_cast<unsigned>(clipping.pageNumber + 1));
  }
  file.print(clipping.text);
  file.print("\r\n==========\r\n");
  return file.close();
}

ClippingStore::AddResult ClippingStore::add(const Clipping& clipping) {
  const auto sameRange = [&clipping](const Clipping& existing) {
    // Highlights without word positions have no range to compare.
    return !clipping.unplaced() && existing.spineIndex == clipping.spineIndex &&
           existing.pageNumber == clipping.pageNumber &&
           existing.endPageNumber == clipping.endPageNumber &&
           existing.startWordIndex == clipping.startWordIndex &&
           existing.endWordIndex == clipping.endWordIndex;
  };

  const auto existing = std::find_if(clippings_.begin(), clippings_.end(), sameRange);
  if (existing != clippings_.end()) {
    const size_t index = static_cast<size_t>(std::distance(clippings_.begin(), existing));
    const Clipping removed = *existing;
    clippings_.erase(existing);
    if (!save()) {
      clippings_.insert(clippings_.begin() + static_cast<std::ptrdiff_t>(index), removed);
      return AddResult::SaveFailed;
    }
    dropNote(removed);
    return AddResult::RemovedExisting;
  }

  if (clippings_.size() >= MAX_CLIPPINGS) return AddResult::LimitReached;
  clippings_.push_back(clipping);
  if (!save()) {
    clippings_.pop_back();
    return AddResult::SaveFailed;
  }
  appendKindleExport(clipping);
  return AddResult::Added;
}

namespace {
constexpr char kNotesDir[] = "/.inkopt/clipping_notes";

std::string notesPath(const std::string& storePath) {
  const size_t slash = storePath.find_last_of('/');
  return std::string(kNotesDir) + "/" + storePath.substr(slash == std::string::npos ? 0 : slash + 1);
}
}  // namespace

bool ClippingStore::migrateForFilePath(const std::string& oldPath, const std::string& newPath) {
  bool allMoved = true;
  for (const char* type : {"epub", "fb2", "txt", "xtc"}) {
    const std::string source = makeStorePath(oldPath, type);
    const std::string target = makeStorePath(newPath, type);
    safewrite::recover(Storage, source);
    if (source == target || !Storage.exists(source.c_str())) continue;

    FsFile in;
    if (!Storage.openFileForRead("CLIP", source, in)) {
      allMoved = false;
      continue;
    }
    uint8_t version = 0;
    uint16_t count = 0;
    std::string title, author, path;
    if (!serialization::tryReadPod(in, version) || !serialization::tryReadPod(in, count) ||
        !serialization::tryReadString(in, title) || !serialization::tryReadString(in, author) ||
        !serialization::tryReadString(in, path) || version != CLIPPING_FILE_VERSION) {
      in.close();
      allMoved = false;
      continue;
    }

    // Highlights of an earlier book at the new name are set aside, not destroyed.
    if (Storage.exists(target.c_str())) {
      const std::string aside = target + ".replaced";
      Storage.remove(aside.c_str());
      Storage.rename(target.c_str(), aside.c_str());
    }
    // Copied record by record through a small buffer: the whole list may not fit in memory twice.
    const bool written = safewrite::writeWith<FsFile>(Storage, "CLIP", target, [&](FsFile& out) {
      if (!serialization::tryWritePod(out, version) || !serialization::tryWritePod(out, count) ||
          !serialization::tryWriteString(out, title) || !serialization::tryWriteString(out, author) ||
          !serialization::tryWriteString(out, newPath)) {
        return false;
      }
      uint8_t buffer[256];
      for (;;) {
        const int got = in.read(buffer, sizeof(buffer));
        if (got < 0) return false;
        if (got == 0) return true;
        if (!writeFixed(out, buffer, static_cast<size_t>(got))) return false;
      }
    });
    in.close();
    if (!written) {
      allMoved = false;
      continue;
    }
    removeWithBackup(source);

    const std::string notes = notesPath(source);
    safewrite::recover(Storage, notes);
    if (Storage.exists(notes.c_str())) {
      const std::string movedNotes = notesPath(target);
      removeWithBackup(movedNotes);
      if (!Storage.rename(notes.c_str(), movedNotes.c_str())) allMoved = false;
    }
  }
  return allMoved;
}

std::vector<clippingnotes::Note> ClippingStore::readNotes() const {
  if (storePath_.empty()) return {};
  const std::string path = notesPath(storePath_);
  safewrite::recover(Storage, path);
  FsFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("CLIP", path, file)) return {};
  const size_t size = file.size();
  if (size == 0 || size > clippingnotes::kMaxFile) {
    file.close();
    return {};
  }
  std::string blob(size, '\0');
  const bool ok = readFixed(file, &blob[0], size);
  file.close();
  return ok ? clippingnotes::parse(blob) : std::vector<clippingnotes::Note>{};
}

bool ClippingStore::writeNotes(const std::vector<clippingnotes::Note>& notes) const {
  if (storePath_.empty()) return false;
  const std::string path = notesPath(storePath_);
  if (notes.empty()) {
    removeWithBackup(path);
    return true;
  }
  if (!Storage.ensureDirectoryExists(kNotesDir)) return false;
  const std::string blob = clippingnotes::serialize(notes);
  return safewrite::writeWith<FsFile>(Storage, "CLIP", path,
                                      [&blob](FsFile& file) { return writeFixed(file, blob.data(), blob.size()); });
}

void ClippingStore::dropNote(const Clipping& clipping) const {
  std::vector<clippingnotes::Note> notes = readNotes();
  const int at = clippingnotes::find(notes, clipping.spineIndex, clipping.timestamp,
                                     bookorbithighlights::textHash(clipping.text));
  if (at < 0) return;
  notes.erase(notes.begin() + at);
  writeNotes(notes);
}

bool ClippingStore::removeAt(const size_t index) {
  if (index >= clippings_.size()) return false;
  const Clipping removed = clippings_[index];
  clippings_.erase(clippings_.begin() + static_cast<std::ptrdiff_t>(index));
  if (!save()) return false;
  dropNote(removed);
  return true;
}

bool ClippingStore::replaceAt(const size_t index, const Clipping& clipping) {
  if (index >= clippings_.size()) return false;
  clippings_[index] = clipping;
  return save();
}

bool ClippingStore::upsertFromSync(const Clipping& clipping) {
  const auto sameIdentity = [&clipping](const Clipping& existing) {
    return existing.timestamp == clipping.timestamp && std::strcmp(existing.text, clipping.text) == 0;
  };
  auto it = std::find_if(clippings_.begin(), clippings_.end(), sameIdentity);
  if (it != clippings_.end()) {
    *it = clipping;
    return save();
  }

  const auto sameRange = [&clipping](const Clipping& existing) {
    // Highlights without word positions have no range to compare.
    return !clipping.unplaced() && existing.spineIndex == clipping.spineIndex && existing.pageNumber == clipping.pageNumber &&
           existing.endPageNumber == clipping.endPageNumber && existing.startWordIndex == clipping.startWordIndex &&
           existing.endWordIndex == clipping.endWordIndex;
  };
  it = std::find_if(clippings_.begin(), clippings_.end(), sameRange);
  if (it != clippings_.end()) {
    *it = clipping;
    return save();
  }

  if (clippings_.size() >= MAX_CLIPPINGS) return false;
  clippings_.push_back(clipping);
  if (!save()) {
    clippings_.pop_back();
    return false;
  }
  return true;
}

void ClippingStore::clearAll() {
  clippings_.clear();
  save();
  writeNotes({});
}
