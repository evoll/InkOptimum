#include "BookOrbitHighlightSync.h"

#include <BookOrbitBookmarks.h>
#include <BookOrbitHighlights.h>
#include <BookOrbitStats.h>
#include <HighlightResolver.h>
#include <Logging.h>
#include <Print.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../../src/ClippingStore.h"
#include "../../src/InkOptimumSettings.h"
#include "Fb2.h"
#include "KOReaderCredentialStore.h"
#include "ProgressMapper.h"

namespace BookOrbitHighlightSync {
using BookOrbitSync::deviceId;
using BookOrbitSync::Session;
using BookOrbitSync::sidecarPath;
using BookOrbitSync::trustedNow;

namespace {
constexpr char TAG[] = "BOHL";
constexpr size_t kMaxResolvePerSync = 16;  // each resolution reads the chapter twice
constexpr uint16_t kScale = 10000;

namespace bh = bookorbithighlights;

// Feeds the resolver from the chapter stream of the EPUB.
class SinkPrint final : public Print {
 public:
  explicit SinkPrint(const bh::ChapterSink& sink) : sink(sink) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* data, size_t size) override {
    if (!done && !sink(data, size)) done = true;
    return size;
  }

 private:
  const bh::ChapterSink& sink;
  bool done = false;
};

bool resolve(const std::shared_ptr<Epub>& epub, const Clipping& clip, bh::TextRange& range) {
  if (clip.spineIndex >= epub->getSpineItemsCount()) return false;
  const std::string href = epub->getSpineItem(clip.spineIndex).href;
  if (href.empty()) return false;
  const float fraction = static_cast<float>(clip.pageNumber) / std::max<uint16_t>(1, clip.pageCount);
  return bh::resolveHighlight(
      [&epub, &href](const bh::ChapterSink& sink) {
        SinkPrint out(sink);
        return epub->readItemContentsToStream(href, out, 1024);
      },
      clip.spineIndex, fraction, clip.text, range);
}

int findClipping(const ClippingStore& store, const bh::Record& rec) {
  const auto& items = store.getClippings();
  for (size_t i = 0; i < items.size(); ++i) {
    if (items[i].spineIndex == rec.spine && items[i].timestamp == rec.stamp && bh::textHash(items[i].text) == rec.textHash) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

bh::Record recordFor(const Clipping& clip, uint32_t epoch, const std::string& pos0, bool sent) {
  bh::Record rec;
  rec.spine = clip.spineIndex;
  rec.stamp = clip.timestamp;
  rec.textHash = bh::textHash(clip.text);
  rec.epoch = epoch;
  rec.pos0 = pos0;
  rec.sent = sent;
  return rec;
}

// Spine item and position inside it (0..1) of a server xpointer.
bool locate(const std::shared_ptr<Epub>& epub, const std::string& xpointer, uint16_t& spine, float& fraction) {
  const size_t frag = xpointer.find("/body/DocFragment[");
  const int hint = frag == std::string::npos ? 0 : std::max(0, atoi(xpointer.c_str() + frag + 18) - 1);
  const InkOptimumPosition pos = ProgressMapper::toInkOptimum(epub, KOReaderPosition{xpointer, 0.0f}, hint, kScale);
  if (pos.spineIndex < 0 || pos.spineIndex >= epub->getSpineItemsCount() || pos.totalPages <= 0) return false;
  spine = static_cast<uint16_t>(pos.spineIndex);
  fraction = std::clamp(static_cast<float>(pos.pageNumber) / static_cast<float>(pos.totalPages), 0.0f, 0.9999f);
  return true;
}
}  // namespace

bool enabled() { return KOREADER_STORE.usesBookOrbitServer() && KOREADER_STORE.getSyncClippings(); }

Result sync(Session& session, const std::string& documentHash, const std::shared_ptr<Epub>& epub,
            const std::string& epubPath) {
  Result r;
  if (!enabled() || !KOREADER_STORE.hasCredentials() || !epub || !bookorbitstats::isDocumentHash(documentHash)) return r;
  // FB2 books are converted on the device: positions inside the conversion mean nothing to the server.
  if (Fb2::resolveOriginalPath(epubPath) != epubPath) return r;
  const int64_t now = trustedNow();
  if (now <= 0) {
    LOG_INF(TAG, "clock not set: highlight sync skipped (new identities need a real date)");
    return r;
  }
  r.attempted = true;

  ClippingStore store;
  if (!store.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), "epub")) {
    r.ok = false;
    return r;
  }

  const std::string path = sidecarPath(documentHash, ".hlt");
  std::string blob;
  bool sidecarExisted = false;
  bool sidecarOk = BookOrbitSync::readSidecar(path, blob, sidecarExisted);
  std::vector<bh::Record> records;
  if (sidecarOk) records = bh::parseSidecar(blob, sidecarOk);
  blob.clear();
  if (!sidecarOk) {
    LOG_ERR(TAG, "sidecar is unreadable or not in the expected format; highlight sync skipped");
    r.ok = false;
    return r;
  }

  // Forget identities of highlights that no longer exist here (they stay on the server).
  records.erase(std::remove_if(records.begin(), records.end(),
                               [&store](const bh::Record& rec) { return findClipping(store, rec) < 0; }),
                records.end());

  // Upload what the server has not got yet.
  std::vector<bh::Change> changes;
  std::vector<size_t> changeRecords;
  size_t resolved = 0;
  for (const Clipping& clip : store.getClippings()) {
    if (changes.size() >= bh::kBatch || resolved >= kMaxResolvePerSync) break;
    if (clip.unplaced() || !clip.text[0]) continue;
    int idx = bh::findRecord(records, clip.spineIndex, clip.timestamp, bh::textHash(clip.text));
    if (idx >= 0 && records[static_cast<size_t>(idx)].sent) continue;
    if (idx < 0 && records.size() >= bh::kMaxRecords) break;
    ++resolved;
    bh::TextRange range;
    if (!resolve(epub, clip, range) || range.pos0.size() > bh::kMaxPos) {
      ++r.unresolved;
      continue;
    }
    if (idx < 0) {
      records.push_back(recordFor(clip, static_cast<uint32_t>(now), range.pos0, false));
      idx = static_cast<int>(records.size()) - 1;
    }
    const bh::Record& rec = records[static_cast<size_t>(idx)];
    bh::Change c;
    c.datetime = bookorbitbookmarks::formatDateTime(rec.epoch);
    c.pos0 = rec.pos0;
    c.pos1 = range.pos1;
    c.text = bh::clipText(range.text, 2 * bh::kMaxText);
    c.chapter = clip.chapterTitle;
    changes.push_back(std::move(c));
    changeRecords.push_back(static_cast<size_t>(idx));
  }
  // Identities are on the card before they reach the server, so a lost reply never gives a highlight a second one.
  if (!BookOrbitSync::writeSidecar(path, bh::serializeSidecar(records))) {
    LOG_ERR(TAG, "sidecar could not be written");
    r.ok = false;
    return r;
  }

  std::string sidecarState;
  if (!sidecarExisted && BookOrbitSync::supportsSidecarState(session)) sidecarState = "new";

  bh::Reply reply;
  {
    const std::string body = bh::buildExchangeBody(deviceId(), SETTINGS.getEffectiveDeviceName(), now, documentHash,
                                                   sidecarState, changes);
    changes.clear();
    bh::ReplyReader reader(documentHash);
    int code = 0;
    if (!session.postStreamed("/plugin/annotations/exchange", body,
                              [&reader](const uint8_t* data, size_t size) { reader.feed(data, size); }, code)) {
      LOG_ERR(TAG, "annotations/exchange failed: HTTP %d", code);
      r.ok = false;
      return r;
    }
    reply = reader.take();
  }
  if (!reply.complete) {
    LOG_ERR(TAG, "annotations/exchange: unreadable reply");
    r.ok = false;
    return r;
  }
  if (reply.unmatched) {
    LOG_INF(TAG, "server does not take highlights for this copy of the book");
    return r;
  }
  for (const size_t i : changeRecords) records[i].sent = true;
  r.uploaded = static_cast<uint32_t>(changeRecords.size());
  r.morePending = reply.more;

  std::vector<bh::AckApplied> acks;
  std::vector<uint32_t> deletedIds;

  // Colour and note travel with the highlight and are kept beside the clippings.
  std::vector<clippingnotes::Note> notes = store.readNotes();
  bool notesChanged = false;
  auto keepNote = [&notes, &notesChanged](const bh::Record& rec, const bh::Incoming& in) {
    clippingnotes::Note note{rec.spine, rec.stamp, rec.textHash, clippingnotes::isPlain(in.color) ? "" : in.color,
                             in.note};
    const int at = clippingnotes::find(notes, rec.spine, rec.stamp, rec.textHash);
    const bool same = at < 0 ? note.color.empty() && note.note.empty()
                             : notes[static_cast<size_t>(at)].color == note.color &&
                                   notes[static_cast<size_t>(at)].note == note.note;
    if (!same && clippingnotes::set(notes, std::move(note))) notesChanged = true;
  };

  for (const bh::Incoming& in : reply.adds) {
    int64_t epoch = 0;
    if (!bookorbitbookmarks::parseDateTime(in.datetime, epoch) ||
        bookorbitbookmarks::formatDateTime(epoch) != in.datetime) {
      continue;
    }
    const int known = bh::findByKey(records, bookorbitbookmarks::identityKey(in.datetime, in.pos0));
    if (known >= 0) {
      keepNote(records[static_cast<size_t>(known)], in);
      acks.push_back({in.serverId, in.version, ""});  // applied earlier; the acknowledgment was lost
      continue;
    }
    if (records.size() >= bh::kMaxRecords) continue;
    uint16_t spine = 0;
    float fraction = 0.0f;
    if (!locate(epub, in.pos0, spine, fraction)) continue;  // may resolve later: unacknowledged

    // The same text already highlighted here (for example after the sidecar was lost): join it, do not double it.
    const std::string wanted = bh::strippedText(in.text);
    const Clipping* same = nullptr;
    for (const Clipping& c : store.getClippings()) {
      if (c.spineIndex == spine && bh::strippedText(c.text) == wanted) {
        same = &c;
        break;
      }
    }
    if (same) {
      records.push_back(recordFor(*same, static_cast<uint32_t>(epoch), in.pos0, true));
    } else {
      Clipping clip;
      clip.spineIndex = spine;
      clip.pageNumber = clip.endPageNumber = static_cast<uint16_t>(fraction * kScale);
      clip.pageCount = kScale;
      clip.startWordIndex = clip.endWordIndex = Clipping::kUnplaced;
      clip.timestamp = static_cast<uint32_t>(epoch);
      const int toc = epub->getTocIndexForSpineIndex(spine);
      if (toc >= 0) {
        const std::string title = bh::clipText(epub->getTocItem(toc).title, sizeof(clip.chapterTitle) - 1);
        std::memcpy(clip.chapterTitle, title.data(), title.size());
      }
      std::memcpy(clip.text, in.text.data(), std::min(in.text.size(), sizeof(clip.text) - 1));
      if (!store.upsertFromSync(clip)) continue;
      records.push_back(recordFor(clip, static_cast<uint32_t>(epoch), in.pos0, true));
      ++r.added;
    }
    keepNote(records.back(), in);
    acks.push_back({in.serverId, in.version, ""});
  }

  for (const bh::Incoming& in : reply.edits) {
    const int idx = bh::findByKey(records, in.key);
    if (idx >= 0 && !in.text.empty()) {
      bh::Record& rec = records[static_cast<size_t>(idx)];
      const int at = findClipping(store, rec);
      if (at >= 0) {
        Clipping clip = store.getClippings()[static_cast<size_t>(at)];
        if (bh::strippedText(clip.text) != bh::strippedText(in.text)) {
          // The range changed on the server: the word positions no longer apply, find it by text from now on.
          if (!clip.unplaced()) {
            const float fraction = static_cast<float>(clip.pageNumber) / std::max<uint16_t>(1, clip.pageCount);
            clip.pageNumber = clip.endPageNumber = static_cast<uint16_t>(std::min(0.9999f, fraction) * kScale);
            clip.pageCount = kScale;
            clip.startWordIndex = clip.endWordIndex = Clipping::kUnplaced;
          }
          std::memset(clip.text, 0, sizeof(clip.text));
          std::memcpy(clip.text, in.text.data(), std::min(in.text.size(), sizeof(clip.text) - 1));
          if (!store.replaceAt(static_cast<size_t>(at), clip)) continue;
          const int old = clippingnotes::find(notes, rec.spine, rec.stamp, rec.textHash);
          if (old >= 0) {
            notes.erase(notes.begin() + old);
            notesChanged = true;
          }
          rec.textHash = bh::textHash(clip.text);
        }
      }
    }
    if (idx >= 0) keepNote(records[static_cast<size_t>(idx)], in);
    acks.push_back({in.serverId, in.version, in.datetimeUpdated});
  }

  for (const bh::Incoming& in : reply.deletes) {
    const int idx = bh::findByKey(records, in.key);
    if (idx >= 0) {
      if (records[static_cast<size_t>(idx)].sent) {
        const int at = findClipping(store, records[static_cast<size_t>(idx)]);
        if (at >= 0) {
          if (!store.removeAt(static_cast<size_t>(at))) continue;
          ++r.removed;
        }
      }
      records.erase(records.begin() + idx);
    }
    deletedIds.push_back(in.serverId);
  }

  // Deletions above went through removeAt, which drops their notes from the card: drop them here too before writing.
  if (notesChanged) {
    notes.erase(std::remove_if(notes.begin(), notes.end(),
                               [&store](const clippingnotes::Note& n) {
                                 return std::none_of(store.getClippings().begin(), store.getClippings().end(),
                                                     [&n](const Clipping& clip) {
                                                       return clip.spineIndex == n.spine && clip.timestamp == n.stamp &&
                                                              bh::textHash(clip.text) == n.textHash;
                                                     });
                               }),
                notes.end());
    // Not acknowledged when it cannot be written: the server offers the changes again.
    if (!store.writeNotes(notes)) {
      LOG_ERR(TAG, "notes could not be written");
      r.ok = false;
      return r;
    }
  }
  if (!BookOrbitSync::writeSidecar(path, bh::serializeSidecar(records))) {
    LOG_ERR(TAG, "sidecar could not be written");
    r.ok = false;
    return r;
  }
  const std::string ack =
      bh::buildAckBody(deviceId(), SETTINGS.getEffectiveDeviceName(), now, documentHash, acks, deletedIds);
  if (!ack.empty()) {
    std::string replyText;
    int code = 0;
    if (!session.post("/plugin/annotations/exchange-ack", ack, replyText, code)) {
      LOG_ERR(TAG, "annotations/exchange-ack failed: HTTP %d", code);
      r.ok = false;
    }
  }
  LOG_INF(TAG, "highlights: uploaded=%u added=%u removed=%u unresolved=%u more=%d", static_cast<unsigned>(r.uploaded),
          static_cast<unsigned>(r.added), static_cast<unsigned>(r.removed), static_cast<unsigned>(r.unresolved),
          r.morePending ? 1 : 0);
  return r;
}

}  // namespace BookOrbitHighlightSync
