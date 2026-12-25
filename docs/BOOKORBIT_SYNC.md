# BookOrbit synchronisation — analysis and plan

Reference repositories (read-only shallow clones, pinned 2026-12-13):

| Repository | Pin | What it is |
|---|---|---|
| bookorbit/bookorbit | `000ee3a` ("preserve progress across KOSync handoffs") | The server: NestJS, AGPL-3.0-only **with additional terms** (`ADDITIONAL_TERMS.md`) |
| agosez/CrossInk-Bookorbit | `762246f` (2026-12-01, v2.0.0+bookorbit.2) | A fork of CrossInk (MIT) that already contains a working device-side client |

Nothing below was run against a live BookOrbit server or on a device.

## 1. What BookOrbit offers a reader

Everything sits under `/api/v1/koreader` and authenticates like a KOReader sync server (`x-auth-user`, `x-auth-key` = MD5 of the
password; the credentials are created in BookOrbit under *Settings > Devices & Sync > KOReader*, not the web login).

| Area | Endpoints | Direction |
|---|---|---|
| Progress | `GET users/auth`, `GET syncs/progress/:doc`, `PUT syncs/progress` | both, plain kosync protocol |
| Book matching | `POST plugin/match-check` (up to 500 partial-MD5 hashes) | device → server, returns the server's book ids |
| Reading statistics | `POST plugin/page-stats`: events `{page, startTime, durationSeconds, totalPages}` | device → server only |
| Sync receipt | `POST plugin/sweeps` | tells the server this device uploads measured sessions, so it stops inventing estimated ones from progress pushes |
| Highlights | `POST plugin/annotations/exchange` (≤ 20 books, ≤ 50 changes per book), `…/exchange-ack`, `…/pending` | both |
| Bookmarks | `POST plugin/bookmarks/exchange`, `…/exchange-ack` | both |
| Capabilities | `GET plugin/version` (e.g. `sidecarState`, BookOrbit ≥ 3.5.0) | server → device |
| Catalog | `koreader-catalog.controller` (shelves, authors, series, collections, book detail, download) and an OPDS module | server → device |

Books are identified by the KOReader binary partial-MD5 of the file, so the same EPUB has to exist on both sides (a book downloaded
from the catalog is that exact file).

### Exchange protocol in short (highlights; bookmarks are analogous)

* The device sends, per book: its `hash`, the list of keys it knows `{k: md5 hex, dt: "YYYY-MM-DD HH:MM:SS"}`, `keysComplete`
  (false when the list was capped, which disables deletion detection), `sidecarState` (`known` or `new`: a `new` sidecar never
  deletes anything and offers all it has) and up to 50 changed annotations in KOReader's shape (`pos0`/`pos1` xpointers, `pageno`,
  text, note, chapter, datetime).
* The server answers with what to apply (new/changed/deleted on the web side). The device applies it and reports back with
  `exchange-ack` (`applied`/`failed` per `serverId`+`version`, with the corrected positions it resolved, and `deleted`).
* Deletions are inferred: a key the device had that is gone from the other side means "deleted there".
* Identity is `deviceId` (`crossink-` + 12 hex digits of the MAC in the fork). Two readers sharing one id would delete each other's
  highlights, so the id must be unique per physical device.

## 2. What InkOptimum has today

* **Progress**: `lib/KOReaderSync` (client, document id by content hash or file name, `ProgressMapper` and `ChapterXPathResolver` for
  EPUB/FB2 position ↔ xpointer), named server profiles with an optional extra header (`lib/SyncProfile`; this also carries Cloudflare
  Access service-token headers). Pointing a profile at `https://host/api/v1/koreader` with binary matching should therefore already
  sync progress with BookOrbit. **To be verified against a real server.**
* **Bookmarks and highlights** are local only: `src/BookmarkStore`, `src/ClippingStore`. A clipping is
  `{spineIndex, pageNumber, endPageNumber, startWordIndex, endWordIndex, timestamp, chapterTitle, text}`. It has no sync identity, no
  xpointer and no deletion tracking.
* **Reading time** is kept as aggregated sessions (`lib/ReadingSessions`: `start`, `secs`) and per-day seconds (`lib/ReadingDaily`), not as
  per-page events.
* OPDS browser (`lib/Opds2`, `OpdsProfile`) for catalogs, companion API, TLS pinning (`lib/TlsTrust`, `TlsPolicy`), a trusted clock
  (`lib/TrustedTime`).

## 3. Gaps and how the fork closes them

| Piece | Fork's solution | What InkOptimum needs |
|---|---|---|
| Smart progress sync (apply / upload / ask only on a real conflict; web reader's "open" must not count as movement) | `src/util/BookOrbitSmartSync.h`, per-book sidecar with the last synced server date and position | small port next to our progress screen |
| Page statistics | `BookOrbitStatsQueue` (237 lines): per-book queue on the SD card, one event per page, clock-timeline repair for devices without a clock chip | new per-page event recorder hooked into page turns; queue file; upload in batches; `sweeps` call |
| Highlight / bookmark sync | `BookOrbitAnnotationStore`, `BookOrbitBookmarkStore`, `BookOrbitAnnotations` (exchange client), `HighlightPositionResolver` (473 lines, text range ↔ xpointer), 8 items per request because of TLS memory | add a stable key (16 bytes) + datetime + server id to clippings and bookmarks (file format migration), a resolver from our `spine/page/word` range to xpointers and back, an exchange client with ack |
| Catalog | `BookOrbitCatalogClient` and browser screens | we already have OPDS; the catalog API adds shelves/authors/series. Optional, and BookOrbit also serves OPDS |
| Home theme "BookOrbit" | large | not wanted: the themes were just reduced and BookOrbit's additional terms ask not to reuse its branding |

## 4. Licensing

* The fork is MIT (Copyright (c) 2025 Dave Allie, CrossPoint lineage), so its device code can be ported with the licence notice kept.
* BookOrbit itself is AGPL-3.0-only plus non-permissive additional terms (attribution notice, "modified version" notice, trademark:
  the name may not be the primary name or branding of a modified version). These apply to *BookOrbit material*. A device client that
  only speaks the HTTP API contains none, so keep it that way: do not copy server code, DTO files, `@bookorbit/types`, logos or
  screens. Use the name only factually ("works with BookOrbit"). Wire formats listed above are interface facts.

## 5. Plan

1. **Stage A — progress (small).** Document the profile recipe, add a "BookOrbit" preset (URL path, binary matching forced), port smart
   sync. Verify against a live server.
2. **Stage B — statistics (medium).** Per-page event queue, `match-check` + `page-stats` + `sweeps` at the end of a sync, batches small
   enough for the C3's TLS memory, timestamp repair using `TrustedTime`.
3. **Stage C — highlights and bookmarks (large).** Migrate `ClippingStore`/`BookmarkStore` files (key, datetime, server id,
   tombstones), xpointer resolver, exchange + ack, the "sidecarState" capability, deletion rules, conflict rules. Native tests for the
   resolver and the exchange state machine with recorded server responses.
4. **Stage D — optional.** Catalog shelves on top of OPDS; sync when going to sleep.

Stage C is where most of the risk is: a wrong deletion inference would erase highlights on the server. It should ship behind a
setting that starts off, with "never delete on the server" as the first release behaviour.

## 6. Stage A as implemented

* A server URL ending in `/api/v1/koreader` is recognised as BookOrbit (`sync_profile::isBookOrbitUrl`,
  `KOReaderCredentialStore::usesBookOrbitServer`). For such a server the document-matching method is forced to *Binary*
  (`getEffectiveMatchMethod`, used by the sync screen, sync-on-sleep and the settings display), because BookOrbit finds books only by
  the partial-MD5 of the file content. The stored setting is left untouched and applies again for other servers.
* Smart sync (`KOReaderSyncBehavior::SMART`) already existed; no port from the fork was needed for progress.
* Recipe: in BookOrbit create KOReader credentials (*Settings > Devices & Sync*); in InkOptimum add a sync profile with server URL
  `https://<host>/api/v1/koreader`, that username and password; for a server behind Cloudflare Access add the service-token header
  `CF-Access-Client-Id: …` in the profile's header field (one header per profile; if both id and secret headers are needed, put the
  secret in a Cloudflare service-auth policy that accepts a single header or use a bypass policy for `/api/v1/koreader`).
* The book on the device must be byte-identical to the one BookOrbit holds (the easiest way is to download it from BookOrbit's
  OPDS/catalog).
* Not verified against a live BookOrbit server.

## 7. Stage B as implemented (reading statistics)

* **Switch.** "Reading Stats" in the KOReader sync settings. It is honoured only for a BookOrbit server (see section 6); for the
  CrossPoint server it keeps its old meaning.
* **Recording.** `EpubReaderActivity::recordCurrentPageReadingTime` already measures the dwell on each page with the reader's own
  rules (idle limit, 2–1800 s, no credit for the page reached by a reverse turn or a jump). The same moment now also queues one
  event `{start, seconds, progress in basis points}` for the page that was just left. Without a trusted clock nothing is queued: a
  wrong timestamp would corrupt the server's sessions.
* **Queue.** `lib/BookOrbitStats` (pure, 9 tests) defines the file format (`BOS1` + 10-byte records, at most 2000 per book, oldest
  dropped first, torn or foreign files rejected) and the request bodies. `src/util/BookOrbitStatsStore` keeps one file per book,
  `/.inkopt/bookorbit/<document id>.bos`, written through a temporary file. The reader buffers up to 64 events in RAM and appends
  them to the queue in one write, and again when the reader closes.
* **Upload.** `lib/KOReaderSync/BookOrbitSync`: at the end of a manual sync and of sync-on-sleep the queue is sent in batches of
  100 events to `/plugin/page-stats` (the book being read first; the manual sync also drains up to six other books with a queue),
  at most 1000 events per book per sync. Accepted batches are removed from the queue. A batch the server rejects as invalid
  (400/413/422) is discarded so it cannot block the queue; network and authentication errors keep it.
* **Sweep.** After a successful upload `/plugin/sweeps` is called once, which tells BookOrbit that this device reports measured
  page timings so it stops estimating sessions from progress pushes.
* **Wire format.** `page` is the whole-book progress in basis points and `totalPages` is always 10000, so `page/totalPages` is the
  exact reading fraction on any layout. `deviceId` is `inkopt-` plus the MAC (unique per physical device),
  `pluginVersion` is `inkoptimum-bo-1` (the server accepts at most 20 characters).
* **Not done on purpose.** `match-check` (linking a device's file to a library book by title) is not sent: the progress
  endpoint and page-stats already identify the book by its hash, and an unmatched hash simply stays unmatched on the server.
  Correcting timestamps of events recorded with an approximate clock (the fork's "era" scheme) is not needed because InkOptimum
  records only with a trusted clock.
* Not verified against a live BookOrbit server or on a device.

## 8. Stage C1 as implemented (bookmarks, both ways)

Highlights came later (section 9). Bookmarks were done first because their position mapping already existed.

* **Fixed 2026-12-22.** Positions are mapped as a fraction of the chapter. The first version read the page count of an unloaded section, so bookmarks pointed at chapter starts in both directions (WORK_HISTORY 93).
* **Switch.** "Bookmarks" in the KOReader sync settings, effective only for a BookOrbit server. Runs inside a manual sync, with the
  book open, over the same TLS connection as the statistics (`BookOrbitSync::Session`, which also sends the profile's extra
  header, e.g. for Cloudflare Access).
* **Identity.** BookOrbit identifies a bookmark by `md5("<datetime>|<pos>")` and both parts must never change.
  InkOptimum bookmarks have no creation time (`Bookmark::timestamp` is reserved), so the identity is minted the first time a
  bookmark is synced (datetime = the trusted clock, pos = the KOReader xpointer from `ProgressMapper`) and kept in
  `/.inkopt/bookorbit/<document id>.bmk` (`lib/BookOrbitBookmarks`: format `BOB2`, md5, request bodies and reply parsing; 12 tests,
  including md5 test vectors). A bookmark is joined to its identity by (spine item, position in 1/10000). Without a trusted clock
  nothing is synced. At most 128 bookmarks per book are synced and at most 24 new identities are minted per sync (each opens the
  bookmark's chapter).
* **Device → server.** Bookmarks whose identity is not yet marked as sent go up in one `bookmarks/exchange` request (16 per sync,
  the rest follows on the next one). On a book's first exchange, `sidecarState: "new"` is added when the server advertises that
  capability (`GET /plugin/version`; BookOrbit older than 3.5 rejects the field): the server then returns every bookmark it holds.
* **Server → device.** Bookmarks created on the web arrive as xpointers, are mapped with `ProgressMapper::toInkOptimum(Fb2)`, added to
  the book's bookmarks (or matched with an existing one on that page) and acknowledged with the identity this device minted for
  them (`exchange-ack`). A position that cannot be placed is left unacknowledged and is offered again. The identities are written to
  the SD card before the acknowledgment, so a lost acknowledgment never duplicates a bookmark.
* **Deletions.** A bookmark deleted on the web is removed here. In the other direction there is a separate switch,
  "Delete bookmarks on server" (`deleteRemoteBookmarks`), **off by default**:
  - Only a deletion the user makes (reader, bookmark lists, web page of the device, "delete all") is sent. It is logged in
    `/.inkopt/bookorbit/del/`. A missing bookmark file, a reset or a deleted book never counts as a deletion.
  - Turning the switch on clears the log, so earlier deletions are not sent.
  - A key list is called complete only in a sync that has something to delete, and only for a sidecar known to hold all
    of this device's links. A sidecar written by an earlier build is first exchanged once as `new` (nothing is deleted,
    links are rebuilt), so its deletions go out with the following sync.
  - Needs a server that advertises `sidecarState` (BookOrbit 3.5+); otherwise nothing is deleted.
  - Moving or renaming a book before syncing loses the pending deletions (the bookmarks stay on the server).

* Not verified against a live BookOrbit server or on a device. Please try it first on a test book and a test account.

## 9. Stage C2 as implemented (highlights, both ways), 2026-12-23
Not tried on a device or against a server.

* **Switch.** "Highlights" (clippings) in the KOReader sync settings, effective only for a BookOrbit server. Runs inside a
  manual sync, after the bookmarks. EPUB only: FB2 is converted on the device and positions inside the conversion mean
  nothing to the server. Needs a set clock.
* **Device to server.** The text of a clipping is located in the chapter (`lib/BookOrbitHighlights/HighlightResolver`,
  ported from the MIT fork) and sent with its xpointer pair. Up to 8 highlights per sync; at most 16 are looked up. A text
  that cannot be found is retried on the next sync. Matching ignores spaces, soft hyphens and hyphens.
* **Server to device.** A highlight made on the web is stored as a clipping without word positions and is found on the
  page by its text while reading, near the place its xpointer points to. It survives font and layout changes. The list of
  clippings shows it with a percentage; opening it jumps to that share of the chapter. Up to 16 per sync.
* **Edits** of note or colour are acknowledged and ignored; a changed text range replaces the local text.
* **Deletions.** Deleted on the web: removed here, only when the server is known to have had it. Deleted on the reader: stays
  on the server (the key list is never sent as complete).
* **Identity** is kept in `/.inkopt/bookorbit/<hash>.hlt`, at most 128 highlights per book. It is written before upload.
* **Memory.** The server reply is read as a stream, one entry at a time; an entry over 8 KB is left for later (it is offered
  again every sync).
* **Limits to check on real books:** a highlight repeated near the same place may be marked twice; one that shares less
  than 16 letters with a page is not drawn on that page; the web interface may show text cut to 512 bytes for long
  highlights made on the reader.

## 10. Colour and notes on the reader, and the live check, 2026-12-24

- The highlight list shows the colour name and the note; an entry with a note opens a screen with the quote and note.
- Highlights synced before this update show a note only after that note is edited on the web.
- `test/bookorbit_live` ran the protocol libraries against a local BookOrbit server: login, progress both ways, page
  statistics, sweeps, bookmarks both ways with deletions, highlights both ways with colour, note and web deletion
  (34/34). Not covered: device code, TLS, Wi-Fi, screens.
