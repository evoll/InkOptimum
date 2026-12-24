#include "BookOrbitBookmarkSync.h"

#include <BookOrbitBookmarks.h>
#include <BookOrbitStats.h>
#include <Logging.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "../../src/BookmarkStore.h"
#include "../../src/InkOptimumSettings.h"
#include "Fb2.h"
#include "KOReaderCredentialStore.h"
#include "ProgressMapper.h"

namespace BookOrbitBookmarkSync {
using BookOrbitSync::deviceId;
using BookOrbitSync::sidecarPath;
using BookOrbitSync::Session;
using BookOrbitSync::trustedNow;

namespace {
constexpr char TAG[] = "BOBM";
constexpr size_t kMaxMintPerSync = 24;  // each new identity opens the bookmark's chapter

namespace bb = bookorbitbookmarks;

bool isFb2Backed(const std::string& epubPath) { return Fb2::resolveOriginalPath(epubPath) != epubPath; }

std::string chapterTitleForSpine(const std::shared_ptr<Epub>& epub, int spine) {
  const int toc = epub->getTocIndexForSpineIndex(spine);
  return toc >= 0 ? epub->getTocItem(toc).title : std::string();
}

// Positions are mapped as a fraction of the chapter, not as a page: outside the reader no section is laid out, so there is
// no page count to use (an unloaded Section reports 0 pages, which put every bookmark at the chapter start).
constexpr int kFractionScale = 10000;
constexpr float kSamePlace = 0.003f;  // bookmarks of one spine item closer than this are one bookmark

// The KOReader xpointer of the bookmarked position, "" when it cannot be built.
std::string positionOf(const Bookmark& bm, const std::shared_ptr<Epub>& epub, const std::string& epubPath) {
  if (!epub || bm.spineIndex >= epub->getSpineItemsCount()) return "";
  InkOptimumPosition pos{};
  pos.spineIndex = bm.spineIndex;
  pos.pageNumber = bb::quantize(bm.progress);
  pos.totalPages = kFractionScale + 1;  // the mapper reads pageNumber / (totalPages - 1)
  if (bm.paragraphIndex != UINT16_MAX && bm.paragraphIndex > 0) {
    pos.paragraphIndex = bm.paragraphIndex;
    pos.hasParagraphIndex = true;
  }
  if (isFb2Backed(epubPath)) {
    int ordinal = bm.spineIndex + 1;
    Fb2::getOriginalSectionOrdinal(epub->getCachePath(), bm.spineIndex, ordinal);
    return ProgressMapper::generateFb2SourceXPath(epub, epub->getCachePath(), pos, ordinal);
  }
  return ProgressMapper::toKOReader(epub, pos).xpath;
}
}  // namespace

bool enabled() { return KOREADER_STORE.usesBookOrbitServer() && KOREADER_STORE.getSyncBookmarks(); }

Result sync(Session& session, const std::string& documentHash, const std::shared_ptr<Epub>& epub,
            const std::string& epubPath) {
  Result r;
  if (!enabled() || !KOREADER_STORE.hasCredentials() || !epub || !bookorbitstats::isDocumentHash(documentHash)) return r;
  const int64_t now = trustedNow();
  if (now <= 0) {
    LOG_INF(TAG, "clock not set: bookmark sync skipped (new identities need a real date)");
    return r;
  }
  r.attempted = true;

  BookmarkStore store;
  if (!store.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), "epub")) {
    r.ok = false;
    return r;
  }

  std::string blob;
  bool sidecarExisted = false;
  if (!BookOrbitSync::readSidecar(sidecarPath(documentHash, ".bmk"), blob, sidecarExisted)) {
    LOG_ERR(TAG, "sidecar unreadable, bookmark sync skipped this time");
    r.ok = false;
    return r;
  }
  bool sidecarOk = true;
  bool complete = false;
  std::vector<bb::Record> records = bb::parseSidecar(blob, sidecarOk, &complete);
  if (!sidecarOk) {
    // A foreign or damaged sidecar is never overwritten silently: leave it for the user to look at.
    LOG_ERR(TAG, "sidecar is not in the expected format; bookmark sync skipped");
    r.ok = false;
    return r;
  }

  std::vector<bb::Ref> local;
  for (const Bookmark& bm : store.getBookmarks()) local.push_back({bm.spineIndex, bb::quantize(bm.progress)});
  bb::dropUnsentGone(records, local);
  if (bb::evictGone(records, local)) complete = false;

  // The user's deletions on this device, without the places bookmarked again since.
  const bool propagate = KOREADER_STORE.getDeleteRemoteBookmarks();
  std::vector<bb::Ref> deletions;
  if (propagate) {
    for (const bb::Ref& ref : bb::parseDeletionLog(store.readDeletionLog())) {
      if (!bb::contains(local, ref.spine, ref.progressQ)) deletions.push_back(ref);
    }
  }

  // Mint an identity for every bookmark that has none yet.
  size_t minted = 0;
  for (const Bookmark& bm : store.getBookmarks()) {
    if (minted >= kMaxMintPerSync) break;
    const uint16_t q = bb::quantize(bm.progress);
    if (bb::findRecord(records, bm.spineIndex, q) >= 0) continue;
    if (records.size() >= bb::kMaxRecords) break;
    const std::string pos = positionOf(bm, epub, epubPath);
    if (pos.empty() || pos.size() > bb::kMaxPos) continue;
    bb::Record rec;
    rec.spine = bm.spineIndex;
    rec.progressQ = q;
    rec.epoch = static_cast<uint32_t>(now);
    rec.sent = false;
    rec.pos = pos;
    if (bb::putRecord(records, rec)) ++minted;
  }

  // Upload what the server has not got yet.
  std::vector<bb::Change> changes;
  std::vector<size_t> changeRecords;
  for (size_t i = 0; i < records.size() && changes.size() < bb::kBatch; ++i) {
    if (records[i].sent) continue;
    bb::Change c;
    c.datetime = bb::formatDateTime(records[i].epoch);
    c.pos = records[i].pos;
    for (const Bookmark& bm : store.getBookmarks()) {
      if (bm.spineIndex == records[i].spine && bb::quantize(bm.progress) == records[i].progressQ) {
        c.chapter = bm.chapterTitle;
        break;
      }
    }
    changes.push_back(std::move(c));
    changeRecords.push_back(i);
  }

  // A book this device has never exchanged bookmarks for asks the server for everything it holds ("new": deletes
  // nothing). The same is done once before deletions can be sent for a book whose sidecar may lack some of the server's
  // links. Servers older than BookOrbit 3.5 reject the field, so it is only sent when advertised.
  std::string sidecarState;
  bool sendKeys = false;
  if (!sidecarExisted || propagate) {
    if (BookOrbitSync::supportsSidecarState(session)) {
      if (!sidecarExisted || !complete) {
        sidecarState = "new";
      } else {
        for (const bb::Ref& ref : deletions) {
          if (bb::findRecord(records, ref.spine, ref.progressQ) >= 0) sendKeys = true;
        }
        if (sendKeys) sidecarState = "known";  // deleting every bookmark must not read as a lost copy
      }
    }
  }
  const std::vector<bb::Key> keys = sendKeys ? bb::keysWithout(records, deletions) : std::vector<bb::Key>();

  const std::string body = bb::buildExchangeBody(deviceId(), SETTINGS.getEffectiveDeviceName(), now, documentHash,
                                                 sidecarState, changes, sendKeys ? &keys : nullptr);
  std::string replyText;
  int code = 0;
  if (!session.post("/plugin/bookmarks/exchange", body, replyText, code)) {
    LOG_ERR(TAG, "bookmarks/exchange failed: HTTP %d", code);
    r.ok = false;
    return r;
  }
  const bb::ExchangeReply reply = bb::parseExchangeReply(replyText, documentHash);
  replyText.clear();
  if (!reply.parsed) {
    LOG_ERR(TAG, "bookmarks/exchange: unreadable reply");
    r.ok = false;
    return r;
  }
  if (reply.unmatched) {
    LOG_INF(TAG, "server does not take bookmarks for this copy of the book");
    return r;  // nothing marked as sent, nothing applied
  }

  for (const size_t i : changeRecords) records[i].sent = true;
  r.uploaded = static_cast<uint32_t>(changeRecords.size());
  r.morePending = reply.more;
  if (sidecarState == "new") complete = true;
  if (sendKeys) {
    // The server has processed the deletions: forget those identities.
    for (const bb::Ref& ref : deletions) {
      const int idx = bb::findRecord(records, ref.spine, ref.progressQ);
      if (idx >= 0) {
        records.erase(records.begin() + idx);
        ++r.deletedRemote;
      }
    }
  }

  std::vector<bb::Applied> acks;
  std::vector<uint32_t> deletedIds;

  for (const bb::IncomingAdd& in : reply.adds) {
    const KOReaderPosition ko{in.pos, 0.0f};
    // The mapper needs a page count to place a position inside its chapter; give it the fraction scale.
    int hintSpine = 0;
    const size_t frag = in.pos.find("/body/DocFragment[");
    if (frag != std::string::npos) hintSpine = std::max(0, atoi(in.pos.c_str() + frag + 18) - 1);
    InkOptimumPosition pos = isFb2Backed(epubPath)
                                 ? ProgressMapper::toInkOptimumFb2(epub, ko, epub->getCachePath(), 0, kFractionScale)
                                 : ProgressMapper::toInkOptimum(epub, ko, hintSpine, kFractionScale);
    if (pos.spineIndex < 0 || pos.spineIndex >= epub->getSpineItemsCount() || pos.totalPages <= 0) {
      continue;  // may resolve later: unacked
    }
    const float progress = std::clamp(static_cast<float>(pos.pageNumber) / static_cast<float>(pos.totalPages), 0.0f, 0.9999f);
    const uint16_t spine = static_cast<uint16_t>(pos.spineIndex);
    uint16_t q = bb::quantize(progress);
    bool haveLocal = false;
    for (const Bookmark& bm : store.getBookmarks()) {
      if (bm.spineIndex == spine && std::fabs(bm.progress - progress) < kSamePlace) {
        q = bb::quantize(bm.progress);  // join the identity to the bookmark that is already there
        haveLocal = true;
        break;
      }
    }

    // A bookmark the user has just deleted is not brought back: it is acknowledged, and deleted by the next sync.
    for (const bb::Ref& ref : deletions) {
      if (!haveLocal && ref.spine == spine &&
          std::abs(static_cast<int>(ref.progressQ) - static_cast<int>(q)) < static_cast<int>(kSamePlace * kFractionScale)) {
        q = ref.progressQ;
        haveLocal = true;
        break;
      }
    }

    int idx = bb::findRecord(records, spine, q);
    if (idx < 0) {
      if (records.size() >= bb::kMaxRecords) continue;  // no room for its identity: leave it for later
      if (!haveLocal) {
        const std::string chapter = chapterTitleForSpine(epub, spine);
        const uint16_t para = pos.hasParagraphIndex ? pos.paragraphIndex : UINT16_MAX;
        if (store.addBookmark(spine, progress, kFractionScale, chapter.c_str(), para, in.title.c_str()) !=
            BookmarkStore::AddResult::Added) {
          continue;
        }
        ++r.added;
      }
      bb::Record rec;
      rec.spine = spine;
      rec.progressQ = q;
      rec.epoch = static_cast<uint32_t>(now);
      rec.sent = true;  // the server has it: it is where it came from
      rec.pos = in.pos;
      if (!bb::putRecord(records, rec)) continue;
      idx = bb::findRecord(records, spine, q);
    } else {
      records[static_cast<size_t>(idx)].sent = true;
    }
    const bb::Record& own = records[static_cast<size_t>(idx)];
    bb::Applied a;
    a.serverId = in.serverId;
    a.datetime = bb::formatDateTime(own.epoch);
    a.pos = own.pos;
    a.key = bb::identityKey(a.datetime, a.pos);
    acks.push_back(std::move(a));
  }

  for (const bb::IncomingDelete& del : reply.deletes) {
    const int idx = bb::findByKey(records, del.key);
    if (idx >= 0 && records[static_cast<size_t>(idx)].sent) {
      const bb::Record rec = records[static_cast<size_t>(idx)];
      const auto& list = store.getBookmarks();
      for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].spineIndex == rec.spine && bb::quantize(list[i].progress) == rec.progressQ) {
          if (store.removeBookmarkAt(i, false)) ++r.removed;
          break;
        }
      }
      records.erase(records.begin() + idx);
    }
    deletedIds.push_back(del.serverId);  // unknown keys are settled too: there is nothing here to delete
  }

  // The identities are written before the acknowledgment: if the ack is lost the server offers the same entries again
  // and they are found in the sidecar instead of being added twice.
  if (!BookOrbitSync::writeSidecar(sidecarPath(documentHash, ".bmk"), bb::serializeSidecar(records, complete))) {
    LOG_ERR(TAG, "sidecar could not be written");
    r.ok = false;
    return r;
  }
  if (propagate) {
    // Keep the deletions that still have an identity (the server may hold them); the rest are settled.
    std::vector<bb::Ref> pending;
    // With more server changes waiting, a deleted bookmark may still be offered: keep the whole log until then.
    for (const bb::Ref& ref : deletions) {
      if (reply.more || bb::findRecord(records, ref.spine, ref.progressQ) >= 0) pending.push_back(ref);
    }
    store.writeDeletionLog(bb::serializeDeletionLog(pending));
  }
  const std::string ackBody =
      bb::buildAckBody(deviceId(), SETTINGS.getEffectiveDeviceName(), now, documentHash, acks, deletedIds);
  if (!ackBody.empty() && !session.post("/plugin/bookmarks/exchange-ack", ackBody, replyText, code)) {
    LOG_ERR(TAG, "bookmarks/exchange-ack failed: HTTP %d", code);
    r.ok = false;
  }
  LOG_INF(TAG, "bookmarks: uploaded=%u added=%u removed=%u deletedRemote=%u more=%d",
          static_cast<unsigned>(r.uploaded), static_cast<unsigned>(r.added), static_cast<unsigned>(r.removed),
          static_cast<unsigned>(r.deletedRemote), r.morePending ? 1 : 0);
  return r;
}

}  // namespace BookOrbitBookmarkSync
