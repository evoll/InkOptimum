# InkOptimum work history (cumulative, kept in every archive)

Rule: every delivery updates this file — what was done, where it came from, how it was checked. The detailed per-change list stays in `CHANGELOG.md`; the upstream comparison in `docs/UPSTREAM_SYNC.md`; known gaps in `docs/PROJECT_REVIEW.md`.

## Repositories followed (and what we took from each)
| Repository | Role | Taken |
|---|---|---|
| alpzoloto-sudo/inkmod (evoll/InkOptimum is the same line) | upstream of this firmware | all releases merged by 3-way merge; last: `faaa43d` (11-08) |
| Free-Ink/freeink-sdk | hardware/network/font libraries | pinned `e637713` (2026-11-13; was `1e1cec2`) + our patches (SecureNet peer check/TLS1.2, FtFont sfnt tables, SDCardManager) in `freeink-sdk/` |
| jpirnay/witchhunt-reader | most advanced fork | MiniBidi + BidiLine (UAX #9 per line), Indic OpenType shaper (PR #603), bug fixes `39a7ab82 3ab92b1f fb380660 27ff2c4e ec292f03 ed244c89 faf154eb 182ec2f7 0d86c694 742567b2 394cabf6 ff57c2e8 896b1e60 4e6b7a70 a35e1a48 189f2e3c 5a90f7a`… |
| crosspoint-reader/crosspoint-reader | reference | plugins/catalogs, OPDS 2.0, BLE page turner (identical lib), `#4030 #4032`, bracket mirroring L4 (`#4295`), plugins updates-first (`#4319`) |
| uxjulia/CrossInk | reference | word spacing, screen calibration, Wi-Fi TX power, XTC go-to-percent |
| Kapfilm/Paperio-Reader | reference | (planned) compact headings, inline notes, Lyra covers, quotes, power actions |
| bigbag/papyrix-reader | reference | (planned) sleep image picker, CSS rule cache, TOC recovery |

## Timeline
* **Before 2026-10-16** — base `517c8e7`: formats (FB3, DOCX, RTF, MOBI/AZW3, Markdown, HTML, GIF), CJK (ruby, kinsoku, whole-em grid, vertical text), TTF/OTF book fonts, plugins (SD + web), OPDS 2.0, firmware signing, signatures, Grid theme/Apps. Docs in `docs/*.md`.
* **2026-10-19** — re-check: upstream +61 commits merged, ports from crosspoint/witchhunt (see `docs/READER_FEATURES.md`, "Repository re-check").
* **2026-10-22…24** — high-priority list (web uploads nothrow, font upload side file, dictionary paths…), `docs/PROJECT_REVIEW.md`.
* **2026-11-03** — archive 44.5: ukrainian removed; FictionBook core moved (`REMOVED-2026-11-03.txt`).
* **2026-11-07/08** — BLE port + opt-in envs (`x4pro-ble`, `x4classic-ble`, `x3x4-ble`; not buildable in the sandbox), bidi: witchhunt MiniBidi, BidiLine in `ParsedText::extractLine`, `TextBlock` display forms, section v79; word spacing (CrossInk), Wi-Fi TX power, plugin updates-first, Dropbox plugin, screen calibration (CrossInk, in `lib/GfxRenderer`); **bidi markup** (`dir`, `<bdi>`, `<bdo>`, `unicode-bidi`: parallel `BidiMark` list in `ParsedText`, parser `BidiElem` stack, CSS cache v18, 7 tests); **status bar text size** (small/UI10/UI12, `UITheme::getStatusBarFontId`, height grows by font extra).
* **2026-11-09** — environment lost; rebuilt from archive 44.5 + upstream `5bba3d3` (base `517c8e7`, 6 manual conflicts: `ParsedText.cpp`→ours, `main.cpp`/`EpubReaderActivity.cpp`→upstream, `Section.cpp/.h`→ours with v80 and `_layout66`, `CHANGELOG`→both). SDK restored from Free-Ink `1e1cec2`. **Letter spacing** (0–3 px, `LetterSpacing.h`, `GfxRenderer::setLetterSpacing`, section flags mixed radix). Builds x3x4/x4pro/x4classic release OK; 903 native tests.
* **2026-11-10** — inkmod `faaa43d` merged (FB2 footnote boundary, footnote button hints); reconciliation of all repos (`docs/UPSTREAM_SYNC.md`).
* **2026-11-10 (later)** — diagnostics screen: SD card used/total row (crosspoint idea, `STR_DIAG_SD_CARD`); checked that sleep-image non-repeating random order and Auto Turn 5–120 s already exist (no change). x4pro-release builds with the inkmod `faaa43d` merge.
* **2026-11-10 (analysis, no code)** — Paperio items checked against our code: (1) power-button assignments — already covered (27 short/long actions, wake mode); only a double-press power action is missing (needs input disambiguation in MappedInputManager + 3 readers + main.cpp; not done without a device). (2) compact FB2/EPUB headings (Paperio `dae6c68`) — not applicable: our parser never applies default h1–h3 multipliers or publisher-size enlargement, headings are bold/CSS only. (3) Lyra large covers (`0d0321f`, 9 files, layout redesign) — not ported; needs on-device visual tuning.
* **2026-11-10 (quote sleep screen)** — new sleep mode `QUOTE_SLEEP` (value 17, "Quote (saved highlight)"): random saved highlight from `/.inkmod/clippings`, weighted by highlight count, with author/title caption; falls back to the default sleep screen if no highlights exist. Idea from Paperio-Reader (`a4db635`), own implementation on our clipping format (`ClippingStore::randomQuote`). x4pro-release builds; not tested on device.
* **2026-11-10 (analysis, no code)** — Paperio: (1) transparent sleep screens — already present (`OVERLAY`, `COVER_OVERLAY`); adaptive tone mapping for full-screen PNG (jpirnay `d76275c`, `4bad177`) comes from the witchhunt line, not ported. (2) Full inline footnotes (Paperio 2.2.6, `7b33365`/`f803cc3`/`82dada7`): we have only the popup preview (`FootnotePreviews`, 240-byte cap). The inline version touches `Section.cpp` (cache params, layout version), `ChapterHtmlSlimParser` (insert preview after the link), `FootnotePreviews` (chunked SD reads, no byte cap), settings + per-book override; planned as a separate step with its own tests.
* **2026-11-10 (hyphenation packs from SD)** — languages without built-in patterns load `/.inkmod/hyphenation/hyph-<tag>.trie` (`SdHyphenationPack.*`, `HyphenationPackFormat.h`, hook `setExternalHyphenatorFinder` in `LanguageRegistry`); format: `IHYP` header (script latin/cyrillic, min prefix/suffix) + the hypher `.bin` trie; tool `scripts/make_hyphenation_pack.py`; cache of 2 packs plus remembered misses; built-ins always win. Idea: CrossInk language packs, own implementation. 4 native tests pass; x4pro-release builds; not tested on device. Limits: Latin/Cyrillic scripts only; a section cached before the pack was added stays unhyphenated until the book cache is cleared.
* **2026-11-10 (languages)** — UI languages reduced: Ukrainian removed earlier. A first pass also removed `chinese/japanese/korean.yaml`; **that was a mistake and was reverted on 2026-11-11** (the user wanted CJK kept; the 44.5 archive already had CJK interface languages with glyphs taken from the SD reading font via `renderer.setUiCjkEnabled(true)`). Current built-in UI languages: English, Russian, 中文, 日本語, 한국어 (5, 931 keys).
* **2026-11-10 (full comparison)** — `docs/FEATURE_MATRIX.md`: what we have that others lack, parity list, what others have that we lack with a decision per item, work order.
* **2026-11-10 (Ukrainian hyphenation removed, UI language packs from SD)** — `hyph-uk.trie.h`, registry entry, ISO `ukr` mapping and script mentions removed (CJK untouched). New SD UI language packs: `/.inkmod/languages/<code>.lang` (`lib/I18n/I18nPack.h`, `I18n::setExternalPack`, `src/util/LanguagePackLoader.*`, picker in `LanguageSelectActivity`, setting `languagePack`, hash `I18N_KEY_HASH` emitted by `gen_i18n.py`, tool `scripts/make_language_pack.py`). Neither current crosspoint nor CrossInk has this; own design. Pack = whole string table (~35 KB heap while in use), untranslated keys fall back to English, a pack built for another firmware version is ignored. Glyphs: only scripts present in the built-in UI fonts display correctly. 3 + 4 native tests pass (full suite rerun below); x4pro-release builds; not tested on device.
* **2026-11-10 (matrix corrections)** — sorting, status-bar centering/separator and per-server OPDS download folder were wrongly listed as missing: they exist (verified in code).
* **2026-11-11 (correction)** — CJK UI languages restored (see above); `docs/FEATURE_MATRIX.md` corrected; crosspoint 2.0.0 handles CJK/other-script UI through a dedicated size-matched SD UI fallback font (`CjkUiFonts`, "Manage Fonts"); ours still borrows glyphs from the reading font — porting the dedicated fallback is the next item.
* **2026-11-11 (adaptive tone for sleep images)** — new sleep filter "Adaptive" (`ADAPTIVE_TONE`=3): percentile level stretch (1st/99th luminance, blend 3/4, white floor 242, row-subsampled analysis) for custom sleep BMPs, `Bitmap(file, dithering, BitmapToneMapping)`; algorithm and constants from crosspoint PR #2861 (Totofaki) via Paperio-Reader `4bad1771`, own integration. Native quantizer, PNG and `.pxc` followed in the next entry. x4pro-release builds; not tested on device. Correction to the matrix: our sleep screen already had folder choice and no-repeat random memory.
* **2026-11-11 (Paperio port: Native quantizer, PNG tone, `.pxc` sleep cache)** — (1) `lib/GfxRenderer/AdaptiveTone.h` (copied from Paperio-Reader; algorithm Totofaki, crosspoint #2861) is now shared by BMP and PNG; `Bitmap` uses it. (2) `Gray4QuantizationMode {DisplayTuned, Native}` + `quantizeNative()`; Atkinson/Floyd-Steinberg ditherers take the mode; a tone-mapped image is quantized with evenly spaced levels (0/85/170/255) because the tuned thresholds would compensate a second time (idea: Paperio `4bad1771`). (3) PNG sleep images (Paperio `d76275c`): `RenderConfig::adaptiveTone/tonePoints`; `PngToFramebufferConverter` runs a best-effort histogram pass (extra PNGdec decode, every 4th row), then applies the tone to the source row in both the PNGdec and the streaming paths. X4 Pro keeps its own halftone path (tone still applied to luminance). (4) `.pxc` sleep cache (Paperio `c0f6a456`, own implementation): `/dir/.name.png.<srcsize>.t<0|1>.pxc` written by the decoder on first sleep, replayed with geometry and size validation (invalid file is deleted) on later sleeps. Source size and tone flag are in the name; an image replaced by another of exactly the same size would reuse the old cache (delete the `.pxc`). Old caches of replaced images are not cleaned up. 6 new native tests (`test/adaptive_tone`); 916 tests pass; x4pro-release builds; not tested on device.
* **2026-11-11 (book cover from SD)** — Book Info (file browser > action menu > Book info) for `.epub`: Confirm = "Cover" (picker of JPG/PNG, new `FileBrowserActivity::Mode::PickImage`), left button = "Reset cover" when one is set. `lib/Epub/Epub/BookCover.{h,cpp}`: the picture is copied (staged `.part`, size-verified) as `<book>.cover.jpg|png` next to the book, the embedded cover is never touched; `Epub::generateCoverBmp` and both thumbnail generators prefer it (`readCoverSourceToStream`); `Epub::invalidateCoverCache()` deletes `cover_*.bmp`/`thumb_*.bmp` so Home, library and sleep covers are rebuilt. Idea: Paperio-Reader `BookCoverUtils`; own implementation without its revision counter. Limits: plain EPUB only (FB2/FB3/DOCX use a converted cache package, so the book path is not known inside `Epub`; wrapped-EPUB zips and XTC/TXT not covered); a Home carousel frame already rendered in RAM may show the old cover until the next visit. 4 new strings (en/ru), 936 keys. Also found: "pick a specific sleep image" already existed (pin from the file browser sleep folder, BMP viewer, web UI) — matrix corrected. x4pro-release builds; 916 native tests pass; not tested on device.
* **2026-11-11 (dedicated UI glyph font from SD)** — Settings > System > "UI font (CJK)" (`UiFontSelectActivity`, `SETTINGS.uiFontFamily`, JSON `uiFontFamily`): an SD font family that supplies the interface glyphs the built-in fonts lack (CJK/Hangul), loaded by `SdCardFontSystem::applyUiFont` as its own `SdCardFont` at the file closest to the 10 pt UI size, independent of the reading font; "Auto" keeps the old behaviour (borrow the latest reading font). `GfxRenderer::setDedicatedUiGlyphFont` makes it win over the borrowed font (registerSdCardFont/clearSdCardFonts respect it). Idea: crosspoint 2.0.0 UI fallback (`SdCardFontSystem::setupUiFallbacks`); ours is smaller: one size (all UI sizes use the 10 pt face, crosspoint pairs a font per UI size), bitmap `.cpfont` families only (TTF/OTF families are not offered), CJK/Hangul code points only, no download entry in Manage Fonts. Heap guard: needs 48 KB contiguous. 2 new strings; 938 keys. x4pro-release builds; not tested on device.
* **2026-11-12 (highlight style: marker)** — Settings > Reader > "Highlight style" (`savedHighlightStyle`): Inverse (the previous solid box, default), Marker (light-grey band under black text; dark-grey in dark mode) or Underline (2 px). `ClippingUtils::drawSavedWordHighlight`, used by `drawSavedHighlights` in the EPUB reader; the live selection cursor keeps the inverse box. Idea: Paperio-Reader highlight styles (`4a05bf7a`). The style is one global setting, not stored per highlight (Paperio stores it per clipping and adds a black-marker style); no change to the clipping file format. 4 new strings; 942 keys. x4pro-release builds; not tested on device. Also reviewed, not done: double press of the power button (see matrix) — the short power action is handled in several places (readers, main, MappedInputManager); a delayed single press would have to be added to all of them and I cannot check the timing without a device.
* **2026-11-12 (inline footnote text, no 240-byte limit)** — Settings > Reader > "Inline footnote text" (`inlineFootnotePreviews`). The text of a footnote is put into the paragraph right after its reference, in the surrounding font size, italic, in parentheses; the original link stays. `FootnotePreviews` cache v3 (u32 text length, up to `MAX_TEXT_BYTES` = 4096 instead of 240, note buffer on the heap); `Lookup::has()`, `Lookup::stream()` (256-byte chunks cut on UTF-8 boundaries, `failed()`), `Lookup::find(href, out, maxBytes)` (the footnote window now clips at 1200 bytes with "..." instead of 240). `ChapterHtmlSlimParser`: after a footnote link closes, the note is streamed through `characterData`; a failed SD read stops the build (`inlineFootnotesSucceeded()`), `Section` then drops the pages and switches inline notes off (`Section::setInlineFootnotePreviews(false)`) so the retry builds plain pages. Pages with notes have their own cache variant (`_inlfn`) because the page breaks differ; the reader enables it for the open book only when the setting is on and `footnotes.bin` exists (gathered once with the "Collecting footnotes..." popup) and clears it on exit. Idea: Paperio-Reader 2.2.6 (`ce563b6d`, `f803cc3c`); implemented on our SaxParser/expat code, not copied. Not ported: per-book override (Quick overrides), FB2 native-note gatherer, keeping `<span id>` targets, Paperio tests/fixtures. Old v2 `footnotes.bin` files are rejected and gathered again automatically. 1 new string; 943 keys. x4pro-release builds; no on-device test and no native test for the stream chunking.
* **2026-11-12 (reconciliation by reading the code)** — floating images, drop caps, tables (colspan/rowspan) and background pre-layout (`prefetchNextSection`, one chapter ahead) are present in our parser/reader; matrix rows closed without code changes. EPUB embedded fonts (`@font-face`) are not supported (ignored in `CssParser`): needs a TTF/OTF rasterizer, which only the vector families on PSRAM boards have; not started.
* **2026-11-12 (repository update)** — all reference repos fetched. inkmod `9b3ef31` (v1.1.10/1.1.11) merged by hand: no `delay(50)` after image extraction in `ChapterHtmlSlimParser`, footnote list uses one shared layout for drawing and hit-testing (`EpubReaderFootnotesActivity`), X4 on USB keeps the normal CPU clock and `setPowerSaving(false)` on USB change (`main.cpp`). crosspoint: #4442 headings are not hyphenated (`ParsedText::setHyphenationEnabled`, parser `headingDepth`; `SECTION_FILE_VERSION` 81), #3813 `FootnoteEntry` zero-initialised, #4457 screenshots follow the current orientation (`ScreenshotUtil::saveFramebufferAsBmp(filename, renderer)`, 100-byte row buffer for landscape). Skipped: #4444 and #4432 (our margin and Home code differ), #4410 (different toolbar), #4396 (no dictionary lookup module in this tree), #4450, network/auth items (no matching code), witchhunt/SDK (separate engine work; SDK pin update stays open). Paperio, CrossInk, papyrix: no changes. Builds x4pro-release and x3x4-release done in the sandbox, native tests 916/916; not tested on a device.
* **2026-11-13 (drag selection)** — `ClippingSelectionActivity::handleDragSelection` (X4 Pro touch): press on a word, slide to another one, lift — the range between them is selected (anchor = pressed word, cursor follows the finger, page refresh on word change); then Save as before. The swipe/tap produced by the same contact is swallowed after a drag; plain taps, footer hints and the Save button are unchanged. Own implementation on `wasScreenTouchPressed`/`isScreenTouchHeld`/`wasScreenTouchReleased`. Selection stays within one page. Builds x4pro-release; not tested on a device (release-frame ordering of swipe vs release is the thing to check).
* **2026-11-13 (SDK pin update)** — `freeink-sdk/` replaced with Free-Ink/freeink-sdk main `e637713` (52 commits over `1e1cec2`: EEGO A4 touch/GSLX680 multi-touch and power fixes, Murphy gray and waveforms, Picco/Sticky SSD2677 fixes, TTF GDEF-aware GPOS kerning, SD usage failure reports, BLE HID reconnect, HTTP header limits and bounded streamed uploads, slider step icons, landscape number pad). Our 6 local file patches (`FtFont.h/.cpp` sfnt table access, `SDCardManager/library.json`, `SecureClient.h/.cpp`, `SecureHttpClient.h` — peer check/TOFU, TLS 1.2 preference) were re-applied by diff on top of the new tree without conflicts (3 offset hunks). `libs/assets/Icons/lucide` not vendored (as before). Builds: x4pro-release (5 498 912 bytes, OTA fits) and x3x4-release succeed; x4classic and `-ble` not rebuilt; not tested on a device — new display/touch drivers matter most on real hardware.
* **2026-11-13 (per-book inline footnotes)** — new book-menu item "Inline footnote text" (`BookMenuItemId::INLINE_FOOTNOTES`=24, `MenuAction::INLINE_FOOTNOTES`, appended to the default order; existing custom menu layouts get it appended automatically): As in settings / ON / OFF for the open book. The choice is one byte in `<book cache>/inline_notes.mode` (`loadInlineFootnoteMode`/`resolveInlineFootnotes` in `EpubReaderActivity.cpp`); on change footnotes are gathered if needed and the chapter is laid out again (page cache variants `_inlfn` are separate, so switching back is cheap). Deleting the book cache also removes the choice. No native test: the logic lives inside the activity (needs the device/Storage); x4pro-release builds, not tested on a device.
* **2026-11-13 (second repository update)** — fetched again. **Applied:** inkmod after `9b3ef31` (`b2288d5`, v1.1.11 final): X4 Classic tilt page turning through the SDK `Imu` driver (`HalTiltSensor`, `platformio.ini` lib `Imu`, tilt settings now shown on Classic) and X4 Pro LUT 0x02 BMP/sleep-image contrast (`GfxRenderer::drawBitmap` skips the Floyd–Steinberg path on that panel variant). `pio-local.ini` (sandbox copy) got the same `Imu` line. **Not applied, noted:** crosspoint `#4460` (OptionPopup scrolling; we have no `OptionPopup`) and `#4461` (web UI controls grouping); papyrix `2babb6a`/`79eadeb` (Wi-Fi connection/HTTP parsing, 37 files — our HTTP side is SecureNet, whose header limits came with the SDK update); Paperio 2.3.0 — calendar and calendar+weather sleep screens, UTC offset list (we already have calendar sleep and IP-based offset in quarter hours) — no change; candidates for later: nested (collapsible) table of contents for EPUB/FB2, bookmarks anchored to text so they survive re-layout, per-book override tabs (Font/Size/Layout/Style; witchhunt `2cf4a4f6`/`8e33c87d` do the same: per-book margin, paragraph spacing, darkness), medium UI size with Inter 11. witchhunt +reader bars/live layout sheet (PSRAM boards) — engine-level, not ported. SDK: no commits after our pin `e637713`.
* **2026-11-13 (nested contents)** — `EpubReaderChapterSelectionActivity`: the table of contents is now collapsible when it has several levels (idea: Paperio 2.3.0 nested TOC; own implementation). Parents show `+`/`-`; long press (>=500 ms) on Select folds/unfolds a branch, short press opens the chapter as before. Contents with 15 entries or fewer start fully open; longer ones start collapsed except the path to the current chapter. Flat contents behave exactly as before. Touch: a tap opens the row (no fold gesture on touch yet). Works for EPUB/FB2/DOCX alike (all go through `Epub::getTocItem`). Builds x4pro-release; not tested on a device.
* **2026-11-14 (covers for FB2/FB3/DOCX/ZIP)** — custom cover `<book>.cover.jpg|png` now also works for converted books: `Epub::generateCoverBmp`/`generateThumbBmp` look next to the user's original file (`Fb2::resolveOriginalPath(package)` via the `.fb2_original` marker) instead of skipping converted packages; Book info shows the cover row for `.fb2/.fb3/.docx/.zip` and invalidates the cover cache inside the book's package (`Fb2(path).getPackagePath()`). `.fb2.zip` naming is handled by `BookCover::basePath`. Checked while at it: bookmarks anchored to text already exist in our tree (paragraph index + snippet, `getPageForParagraphIndex`); they are deliberately off for FB2 packages. Builds x4pro-release; not tested on a device (existing covers of converted books are re-generated after the cover is set or reset).
* **2026-11-14 (touch folding of nested contents; UI fallback font assessment)** — nested contents: on touch devices a left swipe on a branch row collapses it and a right swipe expands it (`EpubReaderChapterSelectionActivity`, `wasSwipeFrom`); vertical swipes still page the list, a tap still opens the chapter. Per-size UI glyph fonts were looked at and deliberately NOT done: the renderer keeps one dedicated SD glyph font (one glyph cache, loaded at 10 pt) for every built-in UI font id; real per-size fonts need one `SdCardFont` per UI size (extra heap on ESP32-C3, which already needs the 48 KB guard) and a per-font-id cache in `GfxRenderer::uiCjkFallbackFor`, which cannot be validated without a device — kept as an open item (matrix). Builds x4pro-release; not tested on a device.
* **2026-11-14 (per-book reader settings, extended)** — per-book override (`src/reader/overrides/`) now carries font size, line spacing **plus** page margin, paragraph alignment, paragraph spacing and hyphenation. File format `overrides.cfg` v2 (`v2 font line margin align para hyph`, 255 = follow global); v1 files are still read and follow the global values for the new fields. `Session::apply` resolves inherited fields against the remembered globals (not the previous override); `persistLiveIfActive` keeps fields equal to the global as inherited so later global changes still reach the book; `InkMODSettings::saveToFile` swaps all six globals in for the flash write (`captureLive`/`storeLive`). Reading profiles dialog got a 5th entry "This book only" (`STR_PROFILE_CURRENT`): keeps the live reader options as this book's override, after which any edit of reader options inside the book stays with it. Not done: separate tabs UI (Font/Size/Layout/Style) and per-book font family / text darkness. Tests: `test/book_overrides` 9 tests (4 new: v2 round trip, v1 compatibility, range rejection, inheritance against globals); native suite 920/920. Builds x4pro-release, x3x4-release; not tested on a device.
* **2026-11-14 (medium interface size, Inter 11)** — Settings > Display > interface text size now cycles Standard / Medium / Large (`UI_TEXT_SIZE_MEDIUM` = 2, persisted value 2 as in Paperio; Large keeps 1). Medium swaps `UI_10_FONT_ID` (menu/list body text) to new built-in `inter_11_regular/bold` (`lib/EpdFont/builtinFonts`, generated with `fontconvert.py` from the bundled Inter TTFs; recipe added to `convert-builtin-fonts.sh`); the explicit bold interface style works with it. Idea from Paperio 2.3.0 (they ship their own hinted `inter_ui_11`; ours is the same recipe as our Inter 10/12). Difference: the 11 pt faces carry no Hebrew fallback (the IBM Plex Sans Hebrew source font is not in the tree), so Hebrew UI text at Medium falls back to the usual missing-glyph handling. Inter 11 lines are ~28 px, below the 30 px list row of the smallest theme. Flash +137 KB (x4pro-release 86.1 % of the OTA slot). Builds x4pro-release, x3x4-release; not tested on a device.
* **2026-11-14 (third repository update)** — fetched. **SDK** `freeink-sdk/` moved from `e637713` to `3f3e4c1`: linear touch calibration replaces the barycentric one (EEGO / X4 Pro touch), dark anti-aliased pixels fixed on Sticky SSD2677 and Picco SE0400NQW47 panels, SD saves finish before sleep and USB transfer (`SDCardManager`), EEGO factory UID, OPDS download authentication with retry (`OpdsClient`/`SecureHttpClient` — our `SecureHttpClient.h` patch re-applied with 2 offset hunks), Paper Mono power-click timing. Our 6 local SDK patches re-applied without conflicts. **inkmod** `3806f79`/`9af70eb` (v1.1.11 republished): interval picker on X4 no longer adds an extra small step to the large one (`IntervalSelectionActivity`: front Left/Right own the fine step) — applied. **crosspoint** `a4f64a3b`: XTC bit depth from pages (#3806) — already in our tree since the XTC port; `#4473` (Previous Page chevron, `PluginCatalogActivity`) and `#4362` (display enhancements for all panels, SDK side) — no matching code / covered by the SDK update. Paperio: no new commits after 2.3.0 (`d0eb9317` only re-publishes the OTA fix); papyrix, CrossInk, witchhunt: nothing new that is portable. Builds x4pro-release and x3x4-release; not tested on a device (touch calibration and panel drivers matter most).
* **2026-11-14 (Clock app)** — Apps > Clock (`src/activities/apps/ClockActivity.*`, `AppsActivity` action `ACTION_CLOCK`, titles reuse `STR_CLOCK_DISABLED`, new `STR_CLOCK_NOT_SET`, `STR_CLOCK_FACE`): a full-screen clock with three faces — big digital (seven-segment digits drawn with rectangles, so no extra fonts), digital with date, analog (rim, ticks, hour/minute hands). Select or a tap switches the face (kept until power-off); Back exits. Uses the existing `halClock` time/date with `clockUtcOffsetQ` and the 12/24-hour setting; "Time is not set" when the clock was never synced. Redraws when the minute changes (checked every 5 s), full refresh every 10 minutes, half refresh on a face change. Idea: papyrix / witchhunt clock faces (own implementation, not copied). No power-mode special handling: the normal inactivity timeout still puts the device to sleep. Layout checked with a PIL emulation of the digit geometry at 480x800; builds x4pro-release and x3x4-release; not tested on a device.
* **2026-11-15 (larger Lyra Extended covers, format badge)** — theme "Lyra Extended" (3 covers, `Lyra3CoversTheme`): cover slot height 226 -> 252 px (`Lyra3CoversMetrics`: `homeCoverHeight` 252, `homeCoverTileHeight` 326; the home menu already reserves the measured `computeCoverTileHeight`, so it shifts down by the same amount and the menu area shrinks by ~26 px; thumbnails are generated at the new height automatically). New small outlined format badge (EPUB, FB2, FB3, DOCX, TXT...) in the bottom-left corner of each cover, taken from the file extension via `library::formatLabel` (labels longer than 5 characters are not shown); drawn into the cached cover frame, so no extra redraw cost. Idea: Paperio 2.2.7 (enlarged Lyra covers; format badge from its Minimal theme). Deliberately different from Paperio: titles under covers and the selection frame are kept (Paperio drops titles and uses contain-fit without cropping). Builds x4pro-release, x3x4-release; not tested on a device (check that the menu still fits on 6+ entries and that a cover thumbnail regenerates at 252 px).
* **2026-11-15 (double press of the power button)** — new setting Controls > Power > "Double-press power action" (`InkMODSettings::doublePwrBtn`, key `doublePwrBtn`, default Ignore; same action list as the short press, `STR_DOUBLE_PWR_BTN`; included in the button-settings backup, X3-only/X4 Pro-only list filters, tilt entry on X3/X4 Classic). Implemented in the EPUB/FB2/DOCX reader (`EpubReaderActivity::executeShortPowerButtonAction`) the same way as the existing Home-key double tap (320 ms window): the first tap is held back; a second tap inside the window runs the double action (reader actions through `handleShortcutAction`, Sleep via `requestDeferredHomeSleep`, other global ones via `handleGlobalShortcutAction`); without a second tap the held-back tap runs the normal short action. With the setting on Ignore (default) nothing is delayed. Limits: works only when the short-press action is Ignore or a reader-side action (bookmark, font, menu, footnotes...); if the short press is Sleep/Refresh/Wi-Fi etc. these fire immediately in the global handler (`MappedInputManager`), so the double press stays off; PAGE_TURN as the short action also disables it; TXT/XTC readers and Home screens do not have it yet. Native suite 920/920; builds x4pro-release, x3x4-release; not tested on a device (check the 320 ms window feels right and that the delayed single tap is not noticeable).
* **2026-11-15 (reading calendar)** — Apps > Reading calendar (`src/activities/apps/ReadingCalendarActivity.*`, `AppsActivity` action `ACTION_READING_CALENDAR`, new strings `STR_READING_CALENDAR`, `STR_TODAY`, `STR_CAL_READ_DAYS`; month and weekday names reuse `STR_CAL_MONTH_*`/`STR_CAL_DOW_*`): a month grid (Monday first) where every day you read is a filled square, today has a frame; below it "days read: N / month length", current and longest streak. Data: the existing 730-day reading history of the global statistics (`GlobalReadingStats::readingHistoryBits`; synced-device history is merged when present) through the new helper `readingHistoryHasDay` in `ReadingStatsUtils`. Left/Up and Right/Down (or a tap on the left/right half of the screen) change month, Confirm jumps back to today, Back exits; without a clock the latest recorded day is used, and with no history at all "Time is not set" is shown. Idea: monthly calendar from the CrossInk request in the matrix (CrossInk itself has no calendar; own implementation). Not done: per-day reading minutes (the history stores only read / not read), clearing statistics from here. Layout computed for 480x800 (up to six week rows, ~600 px used); builds x4pro-release, x3x4-release; not tested on a device.
* **2026-11-15 (X4 Pro: Back swipe along the bottom edge restored)** — user report: the left-to-right swipe at the bottom of the screen no longer goes Back on X4 Pro. Cause: since inkMOD 1.1.9 (`df05570`) the Back gesture is only a swipe that starts inside the leftmost 5 % of the width (24 px; it used to be the SDK's 25 % band), which a swipe along the bottom hint row almost never satisfies. `MappedInputManager::wasBackGesture()` now accepts a second form: a left-to-right swipe (horizontal-dominant, dx > 2*dy) that starts in the bottom 10 % of the screen, anywhere along it. The strict left-edge swipe is unchanged, and the bottom form is kept out of ordinary swipe navigation (`wasSwipeFrom`, `wasSwipeStartedInRect`) exactly like the edge one, so it never also turns a page. Side effect to know: a right swipe that starts in the bottom 10 % of a reader page is now Back, not "previous page" (page-turn swipes elsewhere on the page are untouched); the bottom swipe-up Home gesture on boards without a Home key is vertical and unaffected. Builds x4pro-release, x3x4-release; not tested on a device (check the 10 % strip height and that swipes in the footer of a book do not exit by accident).
* **2026-11-15 (independent top / bottom reader margins)** — new settings Reader > "Top Margin" and "Bottom Margin" (`InkMODSettings::screenMarginTop/screenMarginBottom`, keys of the same name, range 0..40 step 5, strings `STR_SCREEN_MARGIN_TOP/BOTTOM`). 0 (default) = "as Screen Margin", i.e. exactly the previous behaviour, so nothing changes for existing users; any other value replaces Screen Margin for that edge only (left/right keep Screen Margin). `effectiveMarginTop()/effectiveMarginBottom()` are used by the EPUB/FB2/DOCX viewport (`computeReaderViewportLayout`) and both TXT layout paths; the status-bar/clock reserved height is still the lower bound, so text cannot run under it. Reader settings change detection (`EpubReaderMenuActivity` snapshot) includes both, so a change re-lays out the book. Idea: Paperio 2.3.0 ("top and bottom margins configured independently"). Not done: per-book override of the two margins (the override record v2 has one margin field), Screen Margin picker preview does not show the new values. Native suite 920/920; builds x4pro-release, x3x4-release; not tested on a device.
* **2026-11-15 (per-book overrides, file v3)** — the per-book override record (`<cache>/overrides.cfg`) now carries four more fields: top margin, bottom margin (`screenMarginTop/Bottom`, 0..60, 0 = as screen margin; 255 = follow global), bionic reading and guide reading (0/1/255). New text format `v3 <font> <line> <margin> <align> <paraSpacing> <hyphenation> <top> <bottom> <bionic> <guide>`; v1 and v2 files still read, the fields they lack follow the global values. Wiring: `Values` / `Session::apply` (inherit resolution) / `serialize` / `parse` in `BookOverrides.*`, `captureLive` / `storeLive` / `persistLiveIfActive` in `BookOverridesSettings.cpp` (so the reading profile "This book only" and the automatic saving of edits made in the reader options while a book override is active now include these four). Test: `BookOverridesTest` +1 case (v3 round trip, v2 compatibility, range check), suite 921/921. Idea: Paperio 2.3.0 per-book text overrides (margins, bionic, guide dots...). Deliberately NOT ported: Paperio's tabbed "Font / Size / Layout / Style" override screen — it is built into Paperio's own tabbed reader menu (`EpubReaderMenuActivity` 242-line rework, `BookTextOverrides`), which InkOptimum does not have (our menu is a flat action list; per-book values are edited through the ordinary reader options and saved automatically once the book has an override). Not done: per-book font family (needs the SD font name in the record), per-book text darkness (InkOptimum has no text darkness setting at all), per-book fast AA. Builds x4pro-release, x3x4-release; not tested on a device.
* **2026-11-15 (weather on the Calendar sleep screen)** — new toggle Display > Sleep screen > "Weather on Calendar" (`InkMODSettings::calendarSleepWeather`, default off; shown only while the sleep screen is the portrait Calendar or Calendar inverted). When on, the area at the bottom of the portrait calendar that normally holds the logo shows today's weather from the cache of the Weather app: icon, high / low (with C or F), description, place name. `SleepActivity.cpp::drawCalendarWeather` reads `WEATHER.loadCached()` only — nothing is fetched while going to sleep — and picks the daily entry whose local date (`date + utcOffsetSeconds`) equals today's date; with no cache, no city, or a cache from another day it silently falls back to the logo (wrong-day weather is worse than none). So the data is as fresh as the last time the Weather app refreshed; open Weather once a day (or use the web refresh) to keep it current. Idea: Paperio 2.3.0 "Calendar + weather" sleep screens; deliberately without Paperio's pre-sleep Wi-Fi refresh (cannot be verified here, and a connection attempt on every sleep drains the battery and delays sleep). Not done: landscape calendar variants, weather on other sleep screens. Builds x4pro-release, x3x4-release; not tested on a device (check that the block is centred in the 250 px area and the icon is not cut).
* **2026-11-15 (bounded HTTP parsing for the Wi-Fi transfer web server)** — ported from papyrix-reader `2babb6a` ("Correct WiFi transfer connections and HTTP parsing", #177): `scripts/patch_webserver.py` + `scripts/patches/arduino-esp32-3.3.7-webserver.patch` (new files; the patch is a backport of Espressif commit 5cdf897 with papyrix's local hardening) and a new `pre:scripts/patch_webserver.py` line in `extra_scripts` of `platformio.ini`. At build time a SCons emitter swaps the Arduino-ESP32 `WebServer/src/Parsing.cpp` for a patched copy generated in the environment's build directory (`.pio/build/<env>/patched-webserver/Parsing.cpp`); the installed framework is not modified. The script refuses to build when the framework's `Parsing.cpp` has a different SHA-256 than 3.3.7 (verified here: it matches the installed 3.3.7), so a framework upgrade forces a conscious review. Effect for the Wi-Fi file transfer / web UI: request line limited to 4096 bytes (HTTP 414), header lines limited (HTTP 431), 5 s deadline per line and 10 s for the whole request line + headers (HTTP 408; uploads are not limited), at most 256 query arguments, multipart forms at most 32 arguments, 16 KB per non-file field, bounded multipart metadata phases. Not taken from the same papyrix commit: its own Wi-Fi state machine / credential-store changes (InkOptimum already has a 15 s per-network timeout with cancel and a hang watchdog in `WifiSelectionActivity`), the Python smoke tests. Builds x4pro-release, x3x4-release; not tested against a real browser upload on a device — check one large upload and one web-UI file listing after flashing.
* **2026-11-16 (in-book text search)** — new book-menu item "Search in book" (`BookMenuItemId::SEARCH_BOOK`=25, `MenuAction::SEARCH_BOOK`, appended to the default order; saved layouts get it automatically). Source: feature present in witchhunt, own implementation. Flow: on-screen keyboard (min. 2 characters) -> `BookSearchActivity` -> result list -> jump. `lib/Epub/Epub/BookTextSearch.h` (new, header-only, native tests `test/book_text_search`, 13 cases): streaming matcher over chapter XHTML, strips tags, skips script/style/head, decodes basic and numeric entities, collapses whitespace, splits blocks on block-level tags, matches ignoring case (`dict_word_forms::lowerCodepoint`), U+0301 stress mark, soft hyphen and ё/е; snippet ~28 chars before / ~60 after with ellipses on UTF-8 boundaries; counts `<p>` the same way as `ChapterHtmlSlimParser` (`xpathParagraphIndex`). `src/activities/reader/BookSearchActivity.*` (new): scans one spine item per loop tick (progress bar, hit counter; Back stops the scan and shows what was found), up to 200 hits, list with snippet + chapter + n/total, touch tap/swipe; selection starts at the first hit at or after the current chapter. The reader jumps exactly like for a bookmark (`currentSpineIndex`, `pendingSpineProgress`, `pendingBookmarkParagraphIndex` = UINT16_MAX for FB2, `pendingPercentJump`). Strings: `STR_SEARCH_BOOK`, `STR_SEARCHING` (en, ru; other languages fall back to English); `STR_SEARCH_NO_RESULTS` reused. Limits: hits outside `<p>` (headings, FB2/poetry lines) land on the nearest preceding paragraph, so the page can be off by a few; paragraphs hidden by CSS shift the count; matches that straddle block tags or lines are not found; scan time per chapter on ESP32 not measured; EPUB-family only (TXT reader has no menu item). Not tested on a device.
* **2026-11-16 (longer recent-books list)** — recent books limit 18 -> 50 (`RecentBooksStore::MAX_RECENT_BOOKS`; the stored count is a byte, older files load as before), Recent Books list screen cap 10 -> 50 (`MAX_LIST_RECENT_BOOKS`), grid cap 2 -> 6 pages (`MAX_GRID_BOOKS`). Source: witchhunt ("recent list of 100 books"); 50 rather than 100 on purpose, to keep heap use and the missing-file check at screen entry (one FAT lookup per entry) modest on the ESP32-C3. Not tested on a device.
* **2026-11-16 (Night Mode on a schedule, X4 Pro)** — new settings Display > "Night mode schedule" (`InkMODSettings::nightSchedule`, default off), "Night mode from (hour)" (`nightFromHour`, 22) and "Night mode until (hour)" (`nightUntilHour`, 7); whole hours, the night hours may cross midnight, equal hours = none; hidden on boards other than X4 Pro (the schedule drives its global inversion `screenInverted`). Idea: witchhunt-reader "Dark Mode on a schedule" (`db22fe45`, PR #742); own, much smaller implementation (their version rebuilds the renderer polarity path and the SDK). `src/util/NightSchedule.h` (pure rules, native tests `test/night_schedule`, 5 cases) and `src/util/NightScheduleRuntime.*` (reads `halClock`, local time via `clockUtcOffsetQ`): `ActivityManager` render pass, the Frontlight panel tile and the reader long-press "dark mode" action (EPUB + TXT) now ask `NightScheduleRuntime::inverted()/toggle()`. With the schedule on, a manual switch does not change the stored setting: it holds the other polarity until the night hours next change (kept in RAM only, so a reboot or deep sleep drops it). Clock not set -> the manual setting rules. The polarity changes with the next screen refresh after the hour (nothing wakes the device for it; the hour is not checked during a page that stays on screen). Strings `STR_NIGHT_MODE_SCHEDULE`, `STR_NIGHT_FROM_HOUR`, `STR_NIGHT_UNTIL_HOUR` (en, ru). (see the string-blob entry below: the Russian blob had hit the generator's offset limit, which is now lifted.) Not tested on a device (frame-by-frame effect of changing polarity on a held page, Quick Resume frame polarity across the boundary are unverified).
* **2026-11-16 (string blob offset limit lifted)** — the Russian string blob reached the 15-bit offset limit (32767 bytes) of `scripts/gen_i18n.py` and a new key would not generate. Offsets now count 2-byte units: every blob entry is padded to an even size (`_padded_size`, one extra NUL at most), the offset tables store byte offset / 2, and `I18n::get()` multiplies back (`lib/I18n/I18n.cpp`, three places); the "use English" flag (bit 15) is unchanged. Limit is now 65534 bytes per language blob; cost about 0.5 byte per string per language (~2.4 KB flash across 5 languages). The SD language pack format (`I18nPack`, 32-bit offsets) is separate and untouched. New native test `test/i18n_blob` (every offset of every language is on a string start, known strings decode). The three Night Mode strings got their full Russian names back ("Ночной режим по расписанию" etc.). Not tested on a device (the decode path is exercised on the host by the same arithmetic, `I18n::get()` itself runs only in firmware).
* **2026-11-16 (weather: 24 h graph page)** — the weather screen has a third page, "24 h graph" (`STR_WEATHER_GRAPH`, en/ru); pages cycle Now -> Graph -> Days (swipe, touch "page" control, or the 4th button; its label names the next page). Page content (`WeatherActivity::drawGraph`): icon + current temperature + description, then the next 24 hours as a 2 px temperature curve with whole-degree axis labels at top/middle/bottom and a dotted grid, dots on "now", the maximum and the minimum, a strip of precipitation-probability bars below, hour labels every 6 hours (12/24 h per the clock setting), and a summary line (max / min and the expected precipitation total in the chosen unit). Pure helpers in `lib/Weather/WeatherGraph.h` (`niceAxis`, `scaleY`, `firstCurrentHour`) with 3 native tests in `test/weather`. Idea: witchhunt-reader weather layout (PR #778: large temperature, strip of days, 24 h graph); own, simpler drawing, no new fonts and no new network data (uses the hourly series already fetched). NOT done from that PR: saving each fetched forecast as a sleep image, the "strip of days" on the main page. The graph needs at least 2 hours of hourly data after "now", otherwise it shows the fetch-failed text; very small layouts skip the chart instead of overlapping. Not tested on a device (visual spacing, label widths on X3/X4 and in landscape are unchecked).
* **2026-11-16 (upstream re-check: small fixes ported)** — from crosspoint `3c42dfde` "Misc fixes across firmware" (#4472) and witchhunt `1b5ee33a`:
  - `Epub::resolveHrefToSpineIndex`: an exact path match anywhere in the spine now beats the first filename-only match (crosspoint). New `Epub::resolveLinkToSpineIndex(href, fromSpine)` and an optional link-base argument: an in-book link is resolved against the folder of the document that holds it ("../b/ch.xhtml" in OEBPS/a/ch.xhtml used to reopen the first ch.xhtml, witchhunt), then the href as written, then the filename. Used by the reader's link following (`navigateToHref`) and the note-preview scanner and lookup (`FootnotePreviews`); the note-preview cache version went 3 -> 4 because its keys depend on the resolved spine item. NOT ported from witchhunt: resolving the NCX's links against the NCX's folder (needs a book-cache version bump and a different TOC parser path here).
  - `Bitmap::parseHeaders`: seek to the palette after the DIB header (V4/V5 BMPs with a header longer than 40 bytes read the palette from the wrong place) (crosspoint).
  - `GfxRenderer::drawBitmap`: a bottom-up BMP that starts below the screen no longer stops at the first off-screen row; the rows are consumed and drawing continues as they come up onto the screen (crosspoint).
  - `ZipFile::readFileToStream`: a negative `read()` (SD error) is treated as a failure rather than a huge unsigned count (crosspoint); `KOReaderDocumentId` already had the same guard.
  - `EpubReaderActivity::loadBook`: only a book with no saved position starts at its text reference; a book re-opened at chapter 0 stays at chapter 0 (crosspoint).
  - `InkMODWebServer` JSON lists of OPDS servers and Wi-Fi credentials: the separating comma no longer depends on the index, so a skipped oversize entry cannot leave a leading comma (crosspoint).
  Considered and left: crosspoint `867a1210` (power-button gestures across soft restarts; rewrites the power input path that the double-press feature builds on, and needs the SDK pin that goes with it), `36b9430e` (TTF perf, not applicable), witchhunt 2.52 items (older bookmarks anchored to text on first open and stars keeping a text offset in bookmarks.bin; PSRAM chapter builds; lazy SD font list) — to review separately. Not tested on a device.
* **2026-11-17 (legacy bookmarks get a paragraph anchor)** — a bookmark made before paragraph anchors existed (`paragraphIndex == UINT16_MAX`) is pinned to its text the first time it is opened: after the jump lands (reader bookmark list, Home bookmarks, global bookmark list) the reader reads the paragraph number of the landed page from the section table and a text snippet of it, and writes them into that bookmark (`BookmarkStore::anchorBookmark`; the rule is the pure `src/BookmarkAnchor.h`, native tests `test/bookmark_anchor`, 3 cases). Only the matching bookmark (chapter + stored progress) without an anchor is touched; an existing anchor or snippet is never overwritten; FB2 is skipped (its progress is already exact). From then on a font or layout change keeps the bookmark on its text. Idea: witchhunt "older bookmarks anchored to text on first open". Caveat: the anchor is taken from the page the old progress value lands on in the CURRENT layout, so a bookmark whose layout already changed since it was made can be pinned a page off. Not tested on a device.
* **2026-11-17 (SD font scan deferred until needed)** — `SdCardFontSystem::begin()` scanned the card for font families at every boot. Now it scans only when a saved reading font or UI font needs the list; otherwise it just marks the registry dirty and the scan happens on the first consumer: opening Settings or the reader's options, the font pickers, the web UI font list, the font downloader, or an SD font being selected. `registry()` itself refreshes a pending scan, `ensureLoaded()` leaves it pending for built-in fonts, `applyUiFont()` and `changeReaderFontSize()` do not trigger it without an SD/UI font. The scan is guarded by a mutex so a web-task caller waits for a running scan instead of reading a half-built list (the old dirty-flag swap could expose that). Idea: witchhunt `99726dfc` (lazy SD font list, measured there at ~0.7 s boot and ~12 KB heap on an X3 with 23 families); this is a much smaller variant: the list stays in memory once scanned (they drop it on activity change) and there is no per-family on-demand lookup. Effect for a user with an SD font selected: none (still scanned at boot). Effect for built-in-font users with fonts on the card: boot time and heap until the first Settings visit; Settings then pays the scan once. Not measured and not tested on a device.
* **2026-11-17 (NCX links resolved against the NCX's folder)** — `Epub::parseTocNcxFile` resolved the NCX's `content src` hrefs against the OPF's folder; when the NCX lives in another folder than the OPF (e.g. OPF in `OEBPS/`, NCX in `OEBPS/toc/`) every table-of-contents entry pointed at the wrong path or at nothing. It now uses the NCX's own folder, as the nav-document path already did. Idea: witchhunt `1b5ee33a` (the NCX half, left out of the 11-16 port). The book cache version was NOT bumped (that would re-index every book): a book whose TOC was already cached keeps the old entries until its cache is cleared (Settings > clear book cache, or deleting its cache folder); books opened for the first time are right. Affects only books with the NCX outside the OPF's folder. Not tested on a device.

## Verification status (honest)
* Native tests (`test/`, CMake): all pass. Firmware: `x3x4-release`, `x4pro-release`, `x4classic-release` build. Nothing is tested on a device. `*-ble` envs cannot be built in the sandbox.
* Sandbox build notes: PlatformIO needs the proxy CA appended to every `certifi/cacert.pem`, a hand-made `tool-scons` package (pip `scons`), registry libraries cloned from GitHub into `lib_deps` symlinks (`SdFat 2.3.1, ArduinoJson 7.4.3, QRCode, PNGdec 1.1.7, WebSockets, wolfSSL 5.8.4, JPEGDEC`), a fake `Unity` in `.pio/libdeps/<env>`, and `greiman/SdFat` removed from `SDCardManager/library.json` (sandbox only, never delivered).

## Open work (from the user's list)
UI fallback font; language/hyphenation packs from SD; drag selection; Crosspoint Sync (needs their server); Paperio items (compact headings, full inline notes, Lyra large covers, quote and transparent sleep screens, power-button assignments); SD size in About; AlReaderX plugin (needs sample sync files); FBReader exchange (approximate position only); niqqud anchors; Arabic/RTL-UI/Myanmar from witchhunt; SDK pin update.

## 2026-11-18 — upstream re-check (docs only)
Re-fetched all reference repos; reviewed new crosspoint (490813ff..b6b7a6c1) and witchhunt (a4078b57..5d903ca1)
commits. No firmware code changed; details in docs/UPSTREAM_SYNC.md "Re-check 2026-11-18".

## 2026-11-19 — Lua mini-app host (XtApp) for Licorice-style apps
Request: support `.xtapp` apps of the official XT Licorice firmware (Lua).
Sources: touch-licorice-apps (docs/firmware-notes.md + 57 open-source apps as a test corpus), x4pro-emu
(docs/lua-apps.md, docs/licorice-apps.md), Lua 5.4.7 (MIT).
* Finding: official `.xtapp` packages are encrypted to the vendor firmware key; they cannot be run (and no attempt is
  made to defeat that). Implemented instead: a host for the same Lua API running **unencrypted app folders**
  from `/XTApps/<name>/`. Encrypted packages are listed as unsupported.
* New: `lib/Lua` (vendored Lua 5.4.7 core + base/coroutine/table/string/math/utf8), `lib/XtApp` (XtApp.{h,cpp},
  XtAppJson.{h,cpp}), `src/activities/apps/XtAppActivity.{h,cpp}`, `docs/XTAPPS.md`, `test/xtapp`.
* Changed: `AppsActivity` (lists /XTApps), i18n keys STR_APP_XTAPP / STR_APP_XTAPP_LOCKED (en, ru; generated files).
* Tests: 15 unit tests + corpus run (46 apps without Lua errors).

## 2026-11-19 (2) — XtApp: text input, images, QR, zlib, hashes
Request: add what the host lacked, starting with text input.
* `ctx.input:text` / `ctx.input:edit` -> KeyboardEntryActivity (XtAppActivity launches it, UTF-8-safe max_bytes cut).
* `ctx.image:decode` (JPEGDEC/PNGdec -> gray, decimated), `g:image`, `ctx.qr:encode` (QRCode), own SHA-1/SHA-256 and
  inflate (stored/fixed/dynamic) in `lib/XtApp/XtAppUtil.*`; decoders live behind `Env` so tests run natively.
* Tests: 23 unit tests (known hash vectors, zlib stored/fixed/dynamic, Lua round trips) + corpus run.
* Not done, deliberately: running official encrypted `.xtapp` packages. That would mean using the vendor's decryption
  key extracted from the firmware by reverse engineering; it is not a published developer key, so this is declined.
  Still missing: `ctx.net` (next), layers, lockscreen, reader, BLE.

## 2026-11-20 — XtApp: network (ctx.net)
* `ctx.net:request` / `keep_wifi`: `lib/XtApp` queues requests, `XtAppActivity` runs them on worker tasks through
  `src/network/XtAppNet.{h,cpp}` (esp_http_client, cert bundle, custom headers/body, redirects, body caps, streaming
  `save` to the app sandbox), connects Wi-Fi via WifiSelectionActivity when needed, cancels jobs on exit.
* The `net` permission no longer blocks an app. Corpus test now runs all 57 community apps, answering requests.
* Tests: 25 unit tests + corpus. Not verified on a device (TLS memory on the C3 in particular).

## 2026-11-20 (2) — XtApp: ctx.layers
* `ctx.layers:create(w,h)` with `layer:draw(fn)`: the `g` functions are redirected to an offscreen 1-bit canvas for the
  duration of the call (text is skipped: the host fonts cannot render offscreen), then `g:image(layer, ...)` blits it.
  Test added; corpus (57 apps) still clean.

## 2026-11-20 (3) — upstream re-check (docs only)
- No code changes. UPSTREAM_SYNC.md: new "Re-check 2026-11-20" section (pins, witchhunt 0d6f14b3 and e4fe80b5 judged not applicable, what was only skimmed by subject).
- Source: git fetch of crosspoint, paperio, crossink, inkmod, papyrix, witchhunt.

## 2026-11-20 (4) — witchhunt #845–#850 reviewed (docs only)
- No code changes. UPSTREAM_SYNC.md: per-commit verdicts; the only portable item is inline-anchor page recording (c67fb6b7/0f1116b0), deferred.

## 2026-11-20 (5) — inline anchors recorded at their paragraph
- ChapterHtmlSlimParser.{h,cpp}: new `inlineAnchorIds`; an `id` met mid-paragraph is recorded in `makePages` (and at end of parse) instead of being deferred to the next block, and several ids no longer overwrite each other. Section.cpp: `SECTION_FILE_VERSION` 82 (cached sections rebuild). Source: witchhunt c67fb6b7 + 0f1116b0 (crosspoint #4328), simplified. TOC-boundary ids unchanged.

## 2026-11-20 (6) — witchhunt 920ea6ca reviewed (docs only)
- No code changes; UPSTREAM_SYNC.md: verdict "not ported" with the reason.

## 2026-11-20 (7) — XtApp: ctx.reader
- lib/XtApp: `Env::readerSummary/readerBooks/readerCurrent`, `ReaderSummary`, `ReaderBook`; `ctx.reader` (summary, books, all_books, current, days, book_days, cover) only with the manifest permission `reader`; capabilities.reader = true.
- XtAppActivity.cpp `DeviceEnv`: totals from GlobalReadingStats, books from RecentBooksStore + BookReadingStats (cache path rules copied from HomeActivity). test/xtapp: `ReaderStatisticsNeedThePermission`.
- Source: official API description in touch-licorice-apps `docs/firmware-notes.md` and the Bookworm app's use of it; response formats of days/book_days are unknown, so they are empty. 975 native tests pass.

## 2026-11-21 — web file manager rename keeps the extension
- web/pages/files.js: opening the rename dialog selects only the base name of a file (crosspoint #4547); generated header rebuilt. Re-check section in UPSTREAM_SYNC.md (crosspoint 08d9d68d, witchhunt c699a618 pins; verdicts for #4545/#4549).

## 2026-11-21 (2) — reading seconds per day
- New lib/ReadingDaily (`DailyReadingSeconds`: per-day seconds, midnight splitting, 400-day cap, versioned serialization) with 8 native tests (test/reading_daily).
- src/activities/reader/DailyReadingStore.{h,cpp}: `/.inkmod/daily_seconds.bin` (tmp + rename), `recordSpan`; EpubReaderActivity calls it next to the other statistics at session end (same thresholds: >= 10 s).
- ctx.reader: `today_sec` and `days(from, to)` are now real (Env::readerDays, `ReaderDay`); `book_days` stays empty. Test updated. 983 native tests pass; corpus of 57 apps clean.
- Source: closes the "minutes per day" gap noted in FEATURE_MATRIX (calendar); the calendar screen itself does not show minutes yet.

## 2026-11-21 (3) — minutes in the reading calendar
- ReadingCalendarActivity: loads `DailyReadingStore`; a read day with >= 1 recorded minute prints the minutes (max 999) under the day number inside the filled cell (only when the cell is tall enough for two lines); a "Reading Time: H h MM min" line for the month is added above the streak line. No new strings (STR_STATS_TIME_LBL, STR_UNIT_HOUR_SHORT, STR_UNIT_MIN_SHORT exist).
- Layout was not seen on a screen: the extra line may not fit on a small display, and cells on X3 are untested.

## 2026-11-21 (4) — upstream re-check (docs only)
- crosspoint 428ce8ce: #4551 and #4479 judged not applicable (UPSTREAM_SYNC.md). Nothing else moved.

## 2026-11-21 (5) — upstream re-check (docs only)
- crosspoint #4531 and ca1a8c1e, witchhunt plugin events: judged not applicable / not ported (UPSTREAM_SYNC.md).

## 2026-11-21 (6) — plugin events from a clean boot on ESP32-C3 (witchhunt edfb2409, device-side part)
- src/util/PluginEventBus.{h,cpp}: `wantsCleanBootSend(battery)` (Wi-Fi down, plugins on, a queued event's handler has `connect: true`, battery >= 20 %, last network saved) and `sendFromCleanBoot()` (join with a 10 s deadline, drain with no popups, Wi-Fi off).
- src/main.cpp: silent-reboot targets SLEEP_SEND(_TIMEOUT) and SLEEP(_TIMEOUT) (`SILENT_REBOOT_TARGET_MAX`). On C3 builds (`FREEINK_MCU_C3`) `enterDeepSleep` no longer joins Wi-Fi beside the framebuffers: it queues `sleep.enter`, paints the sleep screen, restarts; the SEND boot (before `setupDisplayAndFonts`) delivers the queue and restarts again; the SLEEP boot sets up the display seamlessly and finishes the sleep without painting or queueing again (`sleepEventsSentPass`). S3 boards (PSRAM) keep the in-place `drainAtSleep`.
- Reason (witchhunt): on the X3 a block under 8 KB remained after the Wi-Fi join beside two framebuffers, too little for TLS.
- Limits: a download that replaces /sleep.bmp during the clean-boot send takes effect at the next sleep (witchhunt redraws the screen in that case; not ported). NOT tested on a device — please test on an X3/X4 with a plugin whose device.json has an event with `"connect": true` (e.g. sleep.enter) and watch the serial log lines `PEVT clean boot: joining ...`.
- Web part of the same commit set (b170fa5e: marking community plugins whose events run) has no counterpart here: our Plugins page has no community "what runs here" judgement.

## 2026-11-21 (7) — crosspoint #4531, part 1: reading-session log and upload, Sync On Sleep (device-side)
Decision (user): a CrossPoint Sync server exists and will be tested on the device after all stages; port the whole layer.
- New lib/ReadingSessions (pure): line format (`doc,start,secs,tz,from,to,title,path`, <= 512 bytes, title cut on a UTF-8 boundary, long path dropped), server limits (start >= 2000-01-01, 10 s .. 7 days, not from the future when the clock is trusted), session id `<start>-<mac12>`, upload body (`device_id` + `items[session_id, document, started_at, ended_at, seconds, utc_offset_minutes]`, titles/paths never leave the device, duplicates by start dropped, 20 per batch) and the acknowledgement check (`accepted_session_ids` must contain every id). 10 native tests (test/reading_sessions).
- src/util/ReadingSessionLog.{h,cpp}: append-only `/.crosspoint/reading_sessions.jsonl`, acknowledged byte offset in `/.crosspoint/reading_sessions_sync.json` (tmp + rename), log restarted once it passes 512 KB and is fully acknowledged. EpubReaderActivity::emitPluginExitEvents appends every session that also produces `reader.session` (>= 10 counted seconds, trusted clock).
- lib/KOReaderSync/CrossPointExtendedSync: `syncReadingSessions` POSTs `/api/v1/stats/sessions` (up to 10 batches per sync; offset moves only over batches the server acknowledged by id; an old server that answers without ids is reported as a failed stats sync and costs one request). It runs inside `sync()` and the new `syncWithoutBook()` behind the existing Reading Stats toggle.
- Sync On Sleep: new setting `syncOnSleep` (KOReader sync settings, menu item "Sync On Sleep" / "Синхронизация при сне", default off; stored in koreader json). src/util/SleepSync.{h,cpp}: the reader (EpubReaderActivity::captureSleepSyncSnapshot, at close) stores document id, xpath, percentage, spine/page/paragraph and metadata in `/.crosspoint/sleep_sync.json`; after the sleep screen is painted, `SleepSync::run()` joins the last saved network (battery >= 20 %, 10 s deadline), reads the server position and does NOT overwrite it when another device is further ahead (> 0.05 % of the book), otherwise uploads (rich position on CrossPoint servers), then `syncWithoutBook()`; Wi-Fi is switched off again. On C3 boards it reuses the clean-boot path (no heap for Wi-Fi beside the framebuffers); on S3 it runs in place.
- Not included: FB2-backed books are skipped by Sync On Sleep (their upload needs the source-section mapping); bookmarks/clippings are not synced at sleep (they need the book in memory) — they sync from the reader menu as before.
- NOT tested on a device or against the server (the user will test after all stages).

## 2026-11-21 (8) — crosspoint #4531, part 2: bookmark protocol alignment, durable offline build
- Compared our bookmark wire format with crosspoint's `src/sync/BookmarkSync.cpp` (ca1a8c1e). The item id is already identical (first 8 bytes of sha256(xpath) as 16 lowercase hex), so bookmarks created on a CrossPoint device and on this firmware are the same record on the server.
- lib/KOReaderSync/CrossPointExtendedSync.cpp: `probeDeltaSync` (GET `/api/v1/bookmarks/<doc>?cursor=0&limit=1`, `sync_version == 2`) runs once per sync. On a delta server: bookmarks are read with `cursor` (10 per page, `since` is sent too for legacy servers), written 10 per request, and every PUT must answer `accepted` == item count; the reading-session log is uploaded only then (crosspoint: "a server that does not offer the extensions must never receive this data"). On a server without the probe answer the previous since/until exchange stays (no regression) and no sessions are sent. `syncWithoutBook(documentHash)` probes with the snapshot's document.
- Deliberately not ported from crosspoint: bookmark `name` labels and `vo` visible-text offsets (our bookmark store has neither; fields are omitted, so a server keeps labels set by other devices), crosspoint's own clipping sync (ours stays), KOReaderServerType.
- Not verified against a real server: the delta-server answers (`sync_version`, `cursor`, `accepted`) are taken from crosspoint's client code only.
- Build setup preserved: `docs/build-offline.sh` (also /home/claude/build.sh) builds with the symlinked libraries in /home/claude/libs because the PlatformIO registry is unreachable; never run a plain `pio run` there (it removed the x3x4-release libdeps once; restored by the script's offline config, platformio.ini untouched).

## 2026-11-21 (9) — upstream re-check (docs only)
- witchhunt moved to 4f1eb18c (18 commits: float-free refactors, gray-level plans for sleep pictures, flash tooling). Judged not applicable / not ported, reasons in UPSTREAM_SYNC.md. Other references unchanged.

## 2026-11-22 (10) — Free-Ink SDK pin 3f3e4c1 → 995d9bd
- `freeink-sdk/` replaced with Free-Ink/freeink-sdk main `995d9bd` (2026-11-21; 36 commits over `3f3e4c1`): new Seeed reTerminal E1001 (UC8179) driver, EEGO A4 / Picco / UC8279C display work, text anti-aliasing overlay and per-display AA LUT, SSD1677/SSD2677 LUT changes (X3/X4/X4 Pro panels: check text sharpness and ghosting), SD card reads with size checks, bounds/null guards, list rows with a value-slot icon (`ListItem::valueIcon` is a pointer now), BoardConfig additions, InputManager change, SecureHttpClient header limits.
- Our 6 local file patches (`FtFont.h/.cpp` sfnt tables, `SDCardManager/library.json`, `SecureClient.h/.cpp`, `SecureHttpClient.h` peer check / TLS 1.2) were re-applied by diff on the new tree: all hunks applied (offsets only), no conflicts; `libs/assets/Icons/lucide` still not vendored.
- Builds: x3x4-release 5 836 429 B, x4pro-release 5 885 618 B (limit 6 553 600). Not tested on a device: the display LUT changes touch the panels we run, so page turns, ghosting and text sharpness on X3, X4 and X4 Pro are the first things to look at.
- crosspoint 79ae14ff (EEGO A4 half-refresh removal): nothing for our boards. Other references unchanged.

## 2026-11-22 (11) — Clock power saving ("Eco"), from papyrix/witchhunt idea
- New src/activities/apps/ClockFace.{h,cpp}: the three faces moved out of ClockActivity (shared by the app and the standby); the app looks the same.
- Clock app: the third hint button toggles "Eco: on/off" (shown only when `ClockStandby::available()`: hardware RTC — X3 DS3231, X4 Pro/Classic BM8563 — with a valid time; the plain X4's software clock cannot keep the minute over a sleep). With Eco on and 15 s without input the app paints the face without button hints and deep-sleeps. The chosen face is now remembered across restarts (`clockFace`); the toggle is also in Settings > System ("Clock power saving", `clockPowerSaving`, default off).
- Wake loop (src/main.cpp, namespace ClockStandby): a timer wake (nothing else arms a timer) with Eco on takes a minimal boot (SD + settings + display/fonts, no activities), waits for the minute boundary, redraws (fast refresh, full refresh when the minute is a multiple of 10) and sleeps again. The timer is aligned to the minute from the RTC's seconds (new `HalClock::readSecond`, `invalidateCache`): wake ~1.5 s before the boundary, so RTC timer drift re-aligns itself every cycle. No wake timer under 8 % battery or when the chip gives no seconds. The power button wakes the device normally (Home). If the tick cannot run (no valid time) the normal boot continues.
- Strings: STR_CLOCK_POWER_SAVING, STR_CLOCK_ECO_ON, STR_CLOCK_ECO_OFF (en/ru).
- NOT tested on a device. To check: (1) frame after the first partial refresh following a deep-sleep wake (the panel's previous-frame RAM must survive; if the minute digits ghost or garble, switch the tick to HALF/FULL refresh); (2) minute really changes on time over 10+ minutes and does not skip/lag; (3) battery drain per hour in Eco; (4) power-button wake lands on Home and Eco ticks stop; (5) X3 especially (C3: timer + GPIO wake together).
- Builds: x3x4-release 5 839 049 B, x4pro-release 5 888 114 B; 993 native tests pass.


## 2026-11-22 (12) — touch selection: page-end dwell; Fast AA analysis recorded
- ClippingSelectionActivity: while dragging a finger selection, holding still (≤8 px) for 1000 ms on the last word of the page loads the next page (`loadPage(currentPage_+1)`); the anchor persists, so one drag selects across a page break (crosspoint behaviour). Dwell state is reset on touch press/release and when the finger leaves the last word. Needs another movement to trigger again.
- Fast AA (crosspoint #4362, immediate-mode AA for X4 Pro/Classic): analysed, NOT ported. The SDK (995d9bd) supports it, but our HalDisplay/GfxRenderer lack the grayscale-capability layer and the reader has no one-pass path; port = rewrite of renderContents' gray path (20 files). Row in FEATURE_MATRIX updated; deferred.
- crosspoint 177d0694 = Paper Mono board only (N/A). FEATURE_MATRIX: Crosspoint Sync and SDK rows updated to current state.
- NOT tested on a device: threshold 1 s / slop 8 px feel; behaviour of the finger over the new page's words after the turn.
- Builds: x3x4-release and x4pro-release OK.

## 2026-11-23 (13) — larger h1–h3 headings (witchhunt/Paperio idea), deferred item 1
- Design: no per-block font id in the cache. A line is flagged "heading" (bit 1 of the TextBlock vertical byte, so the line record size is unchanged; reader accepts 0..3). The heading font is one global (`lib/Epub/Epub/HeadingFont.h`: `set/get/resolve/layoutKey`), published by the SD font system.
- lib/EpdFont/SdCardFontManager: second slot `loadHeadingFont` (bitmap `.cpfont` or vector TTF/OTF via a second `VectorState`): smallest size ≥ 1.25× the body point size, else the family's largest; never the same size; `unloadHeadingFont`; `unloadAll` drops it. `loadVectorFamily/unloadVector` now take the slot.
- src/SdCardFontSystem: `ensureLoaded` = `ensureBodyLoaded` + `syncHeadingFont` (follows SETTINGS.largeHeadings; bitmap sizes only when the largest heap block ≥ 70 KB; a failed try is not repeated for the same family@size); release/preview reset it.
- Parser (ChapterHtmlSlimParser): `headingBig_` set on h1–h3 open (only when a heading font is loaded), cleared with `headingDepth`; `startNewTextBlock` marks the new/reused block; `addLineToPage`/`makePages` use the heading font's line height. ParsedText::layoutAndExtractLines measures with the heading font, marks the resulting TextBlocks; TextBlock::render draws with `HeadingFont::resolve` (falls back to the body font if the heading font is gone).
- Section cache v83: the header font id is `HeadingFont::layoutKey(fontId)` (changes when the heading font is loaded/dropped → cache rebuilt); book-wide page-count signature includes the heading font id.
- New setting "Larger headings" (`largeHeadings`, default on, Reader category; en/ru).
- Known limits: headings inside table cells are measured with the body line height; h4–h6 unchanged; TXT/FB2 headings follow the same parser path only where they go through ChapterHtmlSlimParser.
- NOT tested on a device. To check: (1) heading size/spacing in a book with SD font (bitmap and TTF); (2) page numbers/progress after the cache rebuild; (3) RAM on C3 with the second bitmap size (heading font is skipped below 70 KB largest block); (4) toggling the setting rebuilds the section; (5) dictionary/selection on heading words (positions come from the stored x offsets).
- Tests: 993 native pass (GfxRenderer stubs got `getFontMap`).

## 2026-11-23 (14) — Fast AA (crosspoint #4362), deferred item 2
- Re-analysis corrected the earlier estimate (20 files): in crosspoint #4362 the firmware side is `ReaderRefreshScope` (setReaderRefresh(true) while a page is presented) plus the SDK driver work already present in our SDK 995d9bd. Our reader already stages anti-aliasing as `displayGrayscaleBaseIntermediate(FAST)` + tiled strips + `displayGrayBuffer`; with the reading waveform on, the SDK driver skips the separate BW base frame and composes text AA in one pass (X4ProTextAa), falling back by itself when it is not ready.
- Added: `HalDisplay::setReaderRefresh`, `ReaderUtils::ReaderRefreshScope` (RAII; only X4 Pro/Classic and only with `fastTextAa`), used in EpubReaderActivity::renderContents (not for pages with images: they keep the two-step path) and TxtReaderActivity::renderPage. XTC unchanged (no text AA).
- Setting "Fast text smoothing" (`fastTextAa`, default on, X4 Pro/Classic only, Reader category; en/ru).
- NOT tested on a device. To check on X4 Pro and X4 Classic: text sharpness/ghosting after several page turns, refresh-page cycle, turning pages after an image page, sleep/wake, night/inverted mode, the toggle off.
- Builds x4pro, x4classic, x3x4 OK.

## 2026-11-23 (15) — Folio (guloff/folio-firmware) added to the reference set
Source: https://github.com/guloff/folio-firmware, `c14fb8d`. Docs only: FEATURE_MATRIX section 3a + header + next-steps item 6, UPSTREAM_SYNC entry. No code taken.

## 2026-11-23 (16) — deferred items 3–4 (prefetch depth, small items, XtApp)
* Prefetch depth 3 (EpubReaderActivity: `prefetchTriedSpines`, `PREFETCH_DEPTH`) — own work, from the Paperio/witchhunt prefetch idea.
* Sync On Sleep for FB2 (`captureSleepSyncSnapshot`, `koreaderDocumentFor`); bookmark names in CrossPoint extended sync (`CrossPointExtendedSync.cpp`, crosspoint idea); UI fallback font by size 10/11/12 pt (`SdCardFontSystem`, SettingsActivity).
* XtApp: manifest `lockscreen`, `ctx.lockscreen`, `ctx.lock`, `ctx.system` (stock Licorice API shape), settings field `lockscreenApp`, `XtAppLocator`, in-place app switching, sleep screen hook (`SleepActivity`), `ctx.net:websocket` (own API; device worker = links2004 WebSockets polled in `XtAppActivity::loop`). Tests: XtApp suite +8 (1000/1000 native tests pass). Never decrypts official .xtapp.
* Checked: native tests only; device build results in the delivery message. Device verification pending.

## 2026-11-23 (17) — companion app plan (docs only)
`docs/COMPANION_APP.md`: Flutter app for Windows/Linux/macOS/Android/iOS with FolioLink-level features for our firmware. Finding: the firmware web server already has most data endpoints but no authorization; plan starts with firmware pairing/token API v1. Source of ideas: Folio (guloff/folio-firmware) API/BLE protocol. No code written.

## 2026-11-24 (18) — companion app, stage 0 (firmware pairing + tokens)
New: `lib/CompanionAuth/CompanionAuth.{h,cpp}` (own design, uses `xtapp::sha256`), `src/network/CompanionApi.{h,cpp}`, `test/companion_auth` (9 tests). Changed: `InkMODWebServer.cpp` (routes, Authorization header collected, reset on stop), `InkMODWebServerActivity.cpp` (code on screen, repaint, mDNS service `_inkoptimum._tcp`), i18n `STR_COMPANION_PAIR_CODE` (en, ru; regenerated), `test/CMakeLists.txt`, docs/COMPANION_APP.md. Protocol shape inspired by Folio's pairing (guloff/folio-firmware), not copied. Device verification pending.

## 2026-11-24 (19) — references refreshed, reconciliation against code
All reference repos fetched (crosspoint 92e8714, Paperio a1ba105, papyrix 12b7e6b, sdk a7eb4cc, tla 04d46f0, witchhunt db99b55; inkmod 9af70eb already merged). Report: `docs/RECONCILIATION_2026-11-24.md`; `UPSTREAM_SYNC.md` entry; `FEATURE_MATRIX.md` prefetch row corrected. Docs only, no code changed.

## 2026-11-24 (20) — checks and small items from the reconciliation
* Sleep PNG cache key now includes an FNV hash of the first/last 256 bytes (`SleepActivity.cpp`; crosspoint #4542 idea).
* `Section::createSectionFile` clears glyph caches when a build ends (crosspoint #4469).
* `main.cpp`: activity passes >= 1 s do not count as idle (crosspoint #4538).
* Vocabulary log: `src/util/VocabLog.{h,cpp}`, setting `vocabularyLog` (+ i18n `STR_VOCABULARY_LOG`), hook in `DictionaryActivity`, `GET /api/v1/vocab` in `CompanionApi.cpp` (source of the idea: Folio `vocab.jsonl`, crosspoint #4294).
* Checked and found not applicable / already present: see `docs/RECONCILIATION_2026-11-24.md` section 5.

## 2026-11-24 (21) — year heat map in Reading calendar
`src/activities/apps/ReadingCalendarActivity.{h,cpp}`: year view (Confirm on the current month toggles; Left/Right change the year), i18n `STR_CAL_YEAR_VIEW`/`STR_CAL_MONTH_VIEW` (en, ru). Idea: Folio's reading heat map. Docs: FEATURE_MATRIX, RECONCILIATION. Device verification pending.

## 2026-11-24 (22) — user shelves

- `lib/Shelves` ShelfStore (create/rename/remove, add/remove book, renamePath/forgetPath, JSON serialize/load; limits 16 shelves, 200 books, 40-byte names) + 7 native tests.
- `src/util/ShelfFile` persistence; `ShelvesActivity` (Apps → Shelves; list, open shelf, long-press menu, missing books pruned on open); `shelf_flow::addBook` (choose shelf or create new, toast).
- `FileBrowserAction::AddToShelf = 13` wired into FileBrowser, RecentBooks, RecentBooksGrid; i18n strings STR_SHELVES etc. (en/ru).
- Correction: file-browser 'Pin as Favorite' is for sleep images, not books.
- ShelfFile::onPathRenamed/onPathDeleted hooked into FileBrowser rename/delete (files and folders), RecentBooks(+Grid) delete and move-to-Read; missing books are also pruned on shelf open.
- Pending device verification.

## 2026-11-25 (23) — reset lock-screen app

- Apps: built-in 'Reset lock-screen app' (STR_RESET_LOCKSCREEN_APP, en/ru) shown only while SETTINGS.lockscreenApp is set; clears it and saves. Builds x3x4 OK; pending device check.

## 2026-11-25 (24) — Linked devices screen

- Apps > Linked devices (`LinkedDevicesActivity`): lists companion tokens from /.crosspoint/companion_tokens.txt (name + id), Confirm asks and unpairs (store.revoke + file write); `companionapi::invalidateTokens()` drops the server's cached list. STR_LINKED_DEVICES / STR_UNPAIR_DEVICE / STR_NO_LINKED_DEVICES (en/ru). Builds x3x4; pending device check.

## 2026-11-25 (25) — web password, dictionary suggestions (user-chosen order: 2, 3, 4, 1)

- Web password (item 2): `InkMODSettings::webPassword[33]` (Settings > System > Web password, keyboard in password mode, stored obfuscated, never echoed by /api/settings; empty value on POST = unchanged). WebServer middleware requires HTTP Basic (user `inkoptimum`) for the web UI, /api/* and WebDAV when set; `/api/v1/*` keeps bearer auth. Default off. No rate limiting. STR_WEB_PASSWORD (en/ru).
- Did-you-mean (item 4): `lib/DictSuggest` (edit-distance-1 candidates for Latin/Cyrillic, 5 native tests), `Dictionary::Store::suggest` (one index open, binary search per candidate, no format change), DictionaryActivity appends 'Did you mean: a, b, c' to the not-found article. STR_DID_YOU_MEAN (en/ru). Cost: only on a miss.
- Second SD fallback font (item 3): NOT implemented — needs a second SdCardFont resident next to the reading font plus changes in 4 hot-path call sites of GfxRenderer (getMissingGlyphFallbackFamily); cannot be validated without a device. Pending decision.
- PIN lock (item 1): `lib/PinLock` (4-8 digits, salted 1000-round SHA-256, backoff 30 s doubling to 1 h after 5 wrong tries; 5 tests), `src/util/PinGate` (record + wrong-try counter in /.inkmod/settings_pin.json, so power-cycling does not reset the wait; file is web-protected), `PinEntryActivity` (Up/Down over 0-9, delete, OK; Confirm acts), `pin_flow` (Apps > PIN lock: set twice / change / turn off, current PIN required). main.cpp: start routing moved into `routeStartTarget()`; with a PIN set, cold boot and wake from sleep show the PIN screen first (not for recovery, panic report, or silent in-session reboots) and QuickResume is disabled so the last page is never painted before unlock. It is a screen lock only: it does not encrypt the SD card, and does not stop reading the card elsewhere; if the card cannot be read at boot the lock is not applied. Pending device check, especially wake from sleep and X4 Pro.

## 2026-11-25 (26) — upstream list check

- UPSTREAM_SYNC 'Not yet' list reconciled with code: SD size in diagnostics, skipped special root folders and recent-window random sleep images were already present. No code changes.

## 2026-11-25 (27) — upstream list check, part 2

- Verified already present: side-button orientation, plugin catalog capability filter, end_percent in reading events, .notdef for U+FFFD in TTF. Docs only.

## 2026-11-25 (28) — upstream list check, part 3

- Corrected UPSTREAM_SYNC: dictionary swipe, ruby (basic), generic combining marks present; shared FtFont across sizes (#4308) still open. Docs only.

## 2026-11-26 (29) — repository update, SDK pin 995d9bd → 57cd928

- Fetched all references. Moved: Free-Ink/freeink-sdk 26 commits (`57cd928`), crosspoint 9 (`d2270389`), witchhunt 140 (`532f1467`), CrossInk v2.0.0 (`d53849e1`), Paperio 2.3.3 (`ccbdfdc2`), papyrix 2 (`b78938f`, Sticky board only). Unchanged: inkmod `9af70eb`, emu, tla, folio-firmware, lua.
- **Applied: SDK pin to `57cd928`.** `freeink-sdk/` replaced; our 6 local patches (FtFont.h/.cpp sfnt tables, SDCardManager/library.json, SecureClient.h/.cpp, SecureHttpClient.h) applied with offsets only. Picks of interest in the range: SD saves and USB transfers protected from interruption, SD startup failures told apart, AA rounding fix and status bars refreshed independently on AA pages, UC8279 one-pass init, pngle shift UB fix, smaller flash (shared icon assets, no Adobe Glyph List for CFF, trimmed FreeType, BMI270 code left out), fixed-size Noto Sans slots (not used by us), PSRAM counted for the OPDS entry reserve. `libs/assets/Icons/lucide` is now part of the tree.
- Builds: x3x4-release 5 925 191 B, x4pro-release 5 989 782 B (limit 6 553 600); 1026 native tests pass. NOT tested on a device: display changes touch the panels we run — check text sharpness/ghosting on X3, X4, X4 Pro and the status bar on AA pages; also SD behaviour on a bad card.
- Not ported (reasons): crosspoint `c84f63ed` embedded @font-face fonts in EPUBs (large; our TTF/SD font pipeline differs), `d2270389` PSRAM page-render speed-up (needs their render pipeline), `65bfafda` library title wrapping (their library UI), board targets (OnePage, Paper Mono: N/A), `b1660ead` Adobe Glyph removal (SDK-side, covered by the pin). witchhunt: 140 commits, mostly picture-cache / sleep-image perf (`#919/#920` packed image replay, 2-bit bitmap rows), EPUB layout fixes (nested table cells in parts, list markers in table cells, inline ids between blocks, CSS-degraded marking), controls/footnote bugs: separate review needed, not started. CrossInk 2.0.0 and Paperio 2.3.3: release notes only looked at by title; not reviewed. papyrix: Sticky board (GT911/display) fixes N/A.

## 2026-11-26 (30) — crosspoint port, in order (part 1)

- `cf27f9e3` (partial): TLS — wolfSSL build flags `HAVE_MAX_FRAGMENT`, `FREEINK_WOLFSSL_RETAIN_INPUT_BUFFER`, `FREEINK_WOLFSSL_RELEASE_EMPTY_INPUT_BUFFER`; `scripts/patch_wolfssl.py` now also patches `internal.c` (input buffer SHRINK/GROW) via build middleware (checks wolfSSL 5.8.4). Plugin downloads (`PluginHttp`, `WebPlugins`) restart from zero when a server ignores `Range` and answers 200. BMP: palette only remapped when the file has colours (`Bitmap::hasNativePalette()`).
- `a6be7fd0`: PSRAM boards (X4 Pro/Classic) use a full-plane scratch buffer for the tiled gray pass in `EpubReaderActivity::runTiledGrayscalePass` (one strip instead of many); falls back to the old strip size if allocation fails.
- `d2270389` (adapted): SD font prewarm reads neighbouring glyph bitmaps in 16 KB batches through a PSRAM buffer (`SdCardFont::bitmapReadBuffer_`); not the paired gray-plane decode (our renderer differs).
- N/A: `fed03d62`, `65bfafda`, `a71161f3` (their fui icon alignment / library title wrap / OnePage board); `b1660ead` covered by SDK pin.
- `c84f63ed` @font-face embedded EPUB fonts: ported in block-level form, see entry 31 (the line below is the earlier note).
- (older note) `c84f63ed` @font-face: NOT ported yet. Our fork has no per-word font slots, so it needs a block-level design (CSS @font-face + font-family cache, BookFontSystem, section-file font key, renderer reload handling); touches the section cache format and cannot be validated without a device. Next.
- Builds: x3x4 (TLS/BMP/Range part) and x4pro-release (full) OK; native tests pass. Device check pending: HTTPS stability on X3/X4 (TLS patch), gray page render and SD-font load speed on X4 Pro.

## 2026-11-27 (31) — crosspoint c84f63ed: publisher fonts (@font-face), adapted

Source: crosspoint-reader c84f63ed. Our fork has no per-word font slots, so the font is chosen per paragraph (block), like the heading font.
- `CssParser`: parses `@font-face` (font-family, font-weight, font-style, `src: url()` — first TTF/OTF url, relative to the stylesheet; WOFF/data:/remote urls skipped) and `font-family` (hash of the first name, `cssFamilyHash` in CssStyle.h). Faces are stored beside the rules cache in `/css_fonts.cache` (removed with the cache; removed when the book declares none). `CSS_CACHE_VERSION` 19 (style record +4 bytes).
- `Epub::parseCssFiles` passes the stylesheet dir and saves the table.
- `ChapterHtmlSlimParser`: the block's family (inherited through block CSS; html/body family as default) goes to `ParsedText::setFontFamily` -> `TextBlock` (flag bit 4 + u32 in the section file, `SECTION_FILE_VERSION` 84). Line height uses the book font. Layout and drawing resolve through `lib/Epub/Epub/BookFont.h`; the section header font key folds in BookFont only while it is active, so books without fonts keep their caches.
- `src/BookFontSystem.{h,cpp}` (PSRAM boards): `attach()` after the Epub is loaded reads the listed faces into PSRAM (<=3 MB each, <=8 MB total), `resolve` builds a `TtfEpdFont` per family at the reader's point size and inserts it into the renderer on first use; size change reloads; `detach()` on reader exit and after the sleep-screen render. Attached in `EpubReaderActivity::onEnter` and `drawCurrentPageToBuffer`.
- Setting `publisherFonts` ("Publisher fonts" / "Шрифты издателя"), X4 Pro/Classic only, default off. The page-layout signatures include a marker only while book fonts are active.
- Not ported: per-word/inline family switching, font-size scaling per family, WOFF.
- Tests: `test/css_font_family` (family hash, applyOver); native suite 1029 pass. Builds x3x4-release and x4pro-release OK. Not checked on a device: embedded-font books (glyph faulting, baseline of mixed-font pages, memory), setting toggle rebuilding sections.

## 2026-11-27 (32) — witchhunt review (a4078b57..HEAD, 499 commits), first pass

Taken:
- `0d7aeff7b` OTA without SHA-256: `OtaUpdater::installUpdate` refuses a release that lists no usable digest before downloading (`NO_CHECKSUM_ERROR`, "Update has no checksum" / "У обновления нет контрольной суммы" under "Update failed"). The streaming OTA path of the S3 boards had no digest check at all.
- `ce1833ce4`/`63ee56fa7` `<br>` (adapted): a `<br>` on a line that has a word or text no longer adds a blank line (Calibre contents entries ending in `<br class="calibre1"/>` took two lines each); only a `<br>` on an empty line does, and the blank line goes in padding-top so a run of `<br>` gives a line each. `SECTION_FILE_VERSION` 85. Not ported: their picture-on-line / table-close / hidden-block cases (our parser has no such state). No native parser harness exists, so this is covered by the builds only.
Already present / N/A: screenshot names after the book (`ScreenshotUtil::buildFilename`), 5886e2afd (no in-browser EPUB optimizer here), 0d6f14b38 / 9d2699bc3 / 212b2f419 (our parser has no box scopes or nested-table streaming), Lyra Tiles / home themes / Touch Lock / Picco panel tables / integer-math refactors (their UI, boards or style), did-you-mean (own version done), cache cipher (needs a threat-model decision).
Open (large): plugin events (`edfb24096`, device.json events queue + send at Wi-Fi join/sleep, C3 restart dance), footnote popup over the page (`883c382c4`; we already have inline note previews), the 2.5x reader cold-open perf series (build through the popup, PSRAM chapter build region).
Builds x3x4-release, x4pro-release OK; native tests 1029 pass.

## 2026-11-27 (33) — CrossInk v2.0.0 and Paperio 2.3.1–2.3.3 review

CrossInk v2.0.0 (1450 files, rebased on a newer crosspoint): the changelog is almost entirely things the fork already has (SD plugins, language/hyphenation packs, OPDS 2, scalable fonts, publisher fonts, XTC go-to-percent, dictionary fallback across dictionaries, cover overlay, stats sync) or hardware we do not target (BOOX Picco, EEGO, touch). Not ported, noted as candidates: daily reading history in monthly files (our `DailyReadingStore` differs), support-JSON export in About, finished-book check icons in the file browser, per-status-bar chapter percentage, Inky USB sync.
Paperio (up to a1ba1059): taken from 5c96e3fc (X4 Classic illustration speed-up), the parts that fit our image path: embedded-image extraction chunk 1 KB -> 4 KB (`IMAGE_EXTRACT_CHUNK_SIZE`), `PixelCache::advanceTo` writes the band in one call instead of row by row. Not ported: their `resolveImageSource` / FB2 raw-image path and watchdog timing (different image pipeline, X4 Classic only macros). Not ported (need a device): USB mass storage on X4 Classic (beee65c8), flip-clock sleep screen with quick resume (a1ba1059, adds a font asset and renderer changes), button-hint alignment on X4 Classic (a818dcb3).
Builds x3x4-release, x4pro-release OK; native tests 1029 pass.

## 2026-11-27 (34) — corrections to the review notes (32, 33)

- Plugin events (witchhunt `edfb24096`) are NOT open: `src/util/PluginEventBus.*` already implements device.json subscriptions, the outbox, drain at Wi-Fi join and at sleep (`drainAtSleep`), and the C3 clean-boot send (`wantsCleanBootSend`/`sendFromCleanBoot`) for reader.open/exit/session, book.downloaded and sleep.enter.
- USB drive mode and in-page footnote popups are already in FEATURE_MATRIX; the Paperio X4 Classic USB commit (`beee65c8`) is therefore only a different implementation. Chapter percentage in the status bar exists (`statusBarChapterPageCount == 2`).
- What is really left from the reference review: Paperio flip-clock sleep screen (`a1ba1059`), CrossInk finished-book check icons and monthly reading-history files, spare SD fallback font, cache cipher (needs a threat-model decision), shared FtFont across sizes (#4308), and device verification of everything ported since entry 22.

## 2026-11-27 (35) — forgotten PIN: reset file

- `PinGate::consumeResetFile()` (called in `main.cpp` right after the SD card starts, before the PIN screen is routed): an empty file `/inkoptimum-reset-pin.txt` on the card root, put there from a computer, removes the PIN (and its wrong-try counter) at the next boot and is deleted itself. The path is in `protectedpaths::SENSITIVE_FILES`, so the web file manager cannot create it. No UI; log line "PIN: Reset file found".
- Without a reset file the PIN can still only be turned off from Settings > System > PIN lock with the current PIN. The web password is changed or cleared in Settings > System > Web password (behind the PIN if set). Scope unchanged: the PIN is a screen lock, not card encryption.
- Not tested on a device.

## 2026-11-27 (36) — PIN lock moved to Settings

The PIN lock entry is no longer in Apps: it is Settings > System > PIN lock (`SettingAction::PinLock`, before "Forget TLS pins"), same flow (`pin_flow::open`: set twice / change / turn off with the current PIN). `ACTION_PIN_LOCK` removed from `AppsActivity`. (Entries 25 and 35 above still say "Apps > PIN lock": that was the place until this change.) Not tested on a device.

## 2026-11-27 (37) — finished books marked in the file browser

Source: CrossInk 2.0.0 (finished EPUBs shown with a check in the File Browser). In Books mode an EPUB whose stats.bin has `isCompleted` (set with "Mark finished" in the book menu) gets "[x] " before its extension in the right-hand column (ASCII: the built-in UI fonts have no check glyph). `FileBrowserActivity::isFinishedBook` reads the stats file once per row and keeps the answer until the list is reloaded or the stats are deleted. XTC is not marked (its stats are a different store). Not tested on a device.

## 2026-11-28 (38) — skip identical stats rewrites; review notes corrected again

- New `src/util/FileContentEquals.h` (CrossInk 2.0.0 idea): compares a file with the bytes about to be written (64-byte chunks). `GlobalReadingStats` `saveToFile` and `BookReadingStats::save` (stats.bin) now serialize first and return without touching the SD card when the file already holds the same bytes (reader exit saves unconditionally, so a quick open/close used to rewrite both files).
- Correction to (34): CrossInk has no "monthly reading-history files" in code or docs; that item is removed from the open list.
- Paperio flip-clock sleep screen (`a1ba1059`) deliberately NOT taken: it is X4 Classic only, rewires the boot path (RTC marker, minute timer wake from deep sleep, a redraw without normal boot) and drains the battery every minute; it cannot be checked without the device. Left for a decision.
- Builds x3x4-release, x4pro-release OK; native tests pass.

## 2026-11-28 (39) — spare SD fallback font: analysis only, no code

- What already exists: `GfxRenderer::getMissingGlyphFallbackFamily(primaryFontId)` returns ONE built-in family (small/large size-matched, `missingGlyphFallbackSmall/LargeFontId_`) for SD reading fonts; used at 4 sites (width measuring with the advance table, line draw, `hasGlyph`-style check, per-glyph render). Interface text additionally falls back to the SD "UI font (CJK)" (`uiCjkFont_`, `uiCjkFallbackFor`, glyphs read on demand into `uiCjkLoaded_`), but that fallback is skipped for SD reading fonts (`sdCardFonts_.count(fontId) > 0`).
- Cheapest viable design: when the built-in fallback also lacks a glyph, try `uiCjkFamily_` (the SD family the user already chose in Settings > System > UI font) for book text. Needs: a second step at the 4 sites (the lookup returns one family, so a per-glyph helper `findMissingGlyph(fontId, cp, style)` is required), and the page pre-scan (`FontCacheManager`) must also request those code points from the spare font before the page is drawn, otherwise the glyph is absent at first draw. The advance table of the primary font gives 0 for such glyphs, so layout width must also consult the spare font, and the section cache key would have to include the spare font (layout changes).
- Not implemented: it touches layout (cache key), measuring and drawing at once, and cannot be checked without a device; a mistake would corrupt line widths in every SD-font book. Left as an explicit decision for the user (options: do it with a device check next; or skip).
- Docs only; no build needed.

## 2026-11-28 (40) — spare SD font for book text (implements the open item from 25 / 39)

- Setting "Spare font for missing glyphs" (`bookSpareFont`, Settings > Reader, off by default, all boards). It uses the family chosen in Settings > System > UI font, so no new picker. Bitmap `.cpfont` families only (same limit as the UI glyph font); a vector family is ignored.
- `SdCardFontSystem::applySpareFont` (called from `ensureLoaded`, dropped by `releaseLoadedFont`): loads that family at the READING point size (`getSdFontTargetPointSize`, closest file) as a second `SdCardFont`, only while an SD reading font is active and at least 70 KB of contiguous heap is free. The reading font and the UI glyph font are untouched.
- `GfxRenderer::setBookSpareFont`, `bookSpareFor`, `pickGlyphFallback`: for an SD reading font a glyph missing in the font is looked up first in the flash fallback (as before), then in the spare. Replaced at all four places: `getTextWidthRaw` (advance-table path), `getTextAdvanceXRaw`, `drawText` (base glyphs and combining marks) and `hasGlyph`. Glyphs come from the spare one by one through the SdCardFont overflow loader (`onGlyphMiss`), so no page pre-scan was needed (the earlier plan in 39 assumed one).
- Layout key: `BookFont::spareKey` (FNV-1a of family name and point size) is mixed into `BookFont::layoutKey` and into both layout signatures in `EpubReaderActivity`, so books lay out again when the spare font, its size or the setting changes; with the setting off every key is unchanged (no cache bump).
- Limits: kerning never crosses fonts (as for the flash fallback); only the regular style of the spare is used; a spare glyph whose family is missing from the card is simply not drawn (tofu as before). Not tested on a device.

## 2026-11-28 (41) — SdFat: new folders zeroed eight sectors a write (witchhunt b19162165)

- Source: witchhunt-reader `b19162165` (jpirnay), patches 0005 (FAT) and 0006 (exFAT) verbatim in `scripts/sdfat_patches/`. SdFat zeroed a new folder's cluster one sector at a time, one card write command per sector; on the X4 Pro's exFAT card (128 KB clusters) that is 256 commands per folder, 298 ms and 636 ms for a book's first open's two cache folders (witchhunt's measurement). The patched code writes the cluster from a zeroed block of up to eight sectors, one multi-sector command each, through `cacheSafeWrite()`; the order of the writes is unchanged and the old loop remains as the fallback when the 4 KB block cannot be allocated.
- `scripts/patch_sdfat.py` (pre: hook, registered in `platformio.ini` after `patch_websockets.py`): a trimmed version of witchhunt's, with its digest gates (SdFat must be exactly 2.3.1 and each file's sha256 must be the release's or the reviewed patched one, all checked before writing). Unlike theirs it only warns and leaves SdFat untouched on ANY mismatch, missing copy, a second copy or missing git, so a build can never fail because of it. Also runnable standalone on a directory. witchhunt's other SdFat patches (0001-0004: failed-read cache invalidation, separate FAT cache, FAT-before-directory write order, free-cluster search) are NOT taken: they change the filesystem's consistency behaviour and need the board's card to be trusted; they stay on the list.
- Test `test/sdfat_folder_cluster` (host, in-memory card, SdFat 2.3.1 fetched like googletest, or `-DINKMOD_SDFAT_DIR=` for an offline checkout): a folder made over clusters full of junk comes out zero and lists empty; FAT32 32 KB clusters: 13 write commands instead of 70, exFAT 128 KB clusters: 36 instead of 260. Checked that it fails (70 commands) when FatFile.cpp is unpatched.
- Builds x3x4-release, x4pro-release OK; native tests pass (1031). The offline stand-in `/home/claude/libs/SdFat` was patched with the same script for the builds; in a normal build the hook patches `.pio/libdeps/<env>/SdFat` when SdFat is installed there. Not tested on a device.

## 2026-11-28 (42) — compatibility with the reference firmwares; Licorice report; X4 Classic in every check

- Standing rule from the owner: every change is also built for X4 Classic. From now on the routine is `x4classic-release`, `x4pro-release` and `x3x4-release` (three builds), not two. (Entries 38-41 were built for x4pro and x3x4 only; the Classic build of this stage includes them.) Board gating re-read: the spare font, the SdFat patch, the importer and the CPHY reader are board-neutral; publisher fonts stay behind the PSRAM/vector gate shared by X4 Pro and Classic.
- New `docs/COMPATIBILITY.md`: what each reference firmware keeps on the card (`/.crosspoint/`, `/.papyrix/`), what InkOptimum reads or imports, what is shared on purpose, what is deliberately not shared and why.
- Settings > System > "Import from other firmware" (`src/util/LegacyDataImport.{h,cpp}`, pure rules in `lib/LegacyImport/LegacyImportRules.h`, test `test/legacy_import`): copies from `/.crosspoint` (CrossPoint, CrossInk, Paperio, witchhunt use the same names) into `/.inkmod`, never overwriting: `wifi.json`, `koreader.json`, `opds.json`, `lcp_device.json`, `lcp_passphrases.json`, `recent.json`, `global_stats.bin`, the `bookmarks/` and `clippings/` files, and per book (`epub_`/`txt_`/`xtc_<hash>`, the hash of the path is the same everywhere) `progress.bin` and `stats.bin`. Size bounds on every copy, a failed copy is deleted, nothing is copied when we already hold the data in either our JSON or older binary format, and the recent-books and Wi-Fi stores are reloaded afterwards so the first book opened cannot overwrite the import. Confirmation first, a popup with counts after.
- CPHY v1 hyphenation packs (CrossPoint PR #3706, used by CrossInk and witchhunt): `hyph-<tag>.cphyph` is now read from `/.inkmod/`, `/.crosspoint/` and `/.crossink/hyphenation/` after our own `.trie` pack (`HyphenationPackFormat.h` `parseCphy`, zlib-compatible CRC32, language check, script from the language). Tests in `test/hyphenation_pack` (CRC vector, trie breaks like the built-in, wrong language, damage, odd headers).
- SD fonts: `/.crosspoint/fonts/<Family>/` (Paperio, witchhunt layout) is scanned as a third root beside `/.fonts` and `/fonts`; a family found earlier wins by name.
- `docs/LICORICE_NOTES.md`: the supplied reverse-engineering report compared with our caches line by line. Nothing from it needed code: our equivalents already exist (central-directory handling, book.bin, section files, cancellable sliced builds, buffered writes); the one idea that could shorten a cold open (first pages before the whole section is laid out) is recorded with a measurement plan instead of being built blind.
- Builds x4classic-release, x4pro-release, x3x4-release OK (0 errors); native tests pass. Not tested on a device.

## 2026-11-28 (43) — one open archive for EPUB indexing (crosspoint #4619); decisions on four open items

- `Epub::load` opens the ZIP once (`sharedZip_`, only for a packed, non-FB2 book) and `getItemSize`, `readItemContentsToStream`, `readItemContents`, `discoverCssFilesFromZip` and `coverPictureByName` reuse it, where each used to build a `ZipFile` temporary and reopen the file: container.xml, OPF, cover checks, nav/NCX, CSS discovery. Entries a decryptor owns still bypass the zip. The handle is released (RAII scope, `release()`) before the CSS rebuild and after the TOC pass, so `buildBookBin` and CSS inflation never run beside a second open handle or lose the heap. The central-directory cursor already wraps, so upstream's `restartMemberSearch()` was not needed. Cache files are unchanged (no version bump).
- Checked and NOT taken, with reasons: crosspoint #4308 (shared FtFont) — no multi-size vector font use in our tree, one size per family; witchhunt cache cipher (#880) — needs storage folder rules, a protection manifest and cipher libraries, concerns LCP books only, cannot be checked without a device; Paperio flip clock — X4 Classic only, touches the boot path and battery; SdFat patches 0001-0004 — change filesystem consistency behaviour (see 41); first pages before the whole section is laid out — wait for device timings (see 42).
- Not tested on a device.

## 2026-11-28 (44) — Paperio 2.3.4 section title in the status bar; review of CrossInk 2.0.0, Paperio 2.3.3/2.3.4, papyrix

- New status-bar title mode "Section" (`STATUS_BAR_TITLE::SECTION_TITLE` = 3, appended so saved values keep their meaning): shows the parent TOC heading of the current chapter ("Gospel of Luke" instead of the whole Bible), walking back through `TocEntry::level`; a flat TOC shows the chapter title. XTC treats it as the chapter title. Offered in Settings > Reader > Status bar and the status-bar editor preview (strings `STR_SECTION_TITLE`, `STR_EXAMPLE_SECTION`, en/ru; I18n regenerated).
- Checked, already present: dictionary tries the other installed dictionaries (CrossInk #966) and joins words hyphenated at a line end with the hyphen/no-hyphen distinction (Paperio 2.3.4); screen calibration; OPDS 2; separate word spacing; cover overlay on the sleep image ("Обложка + оверлей"). Checked, N/A: crosspoint #4603 (library builder), #4604 (library list), #4633 (our dictionary view has no hard-coded 2.0 line spacing); #4580 (our `Bitmap` part was already taken, no BMP converter lib here); papyrix `b78938f`/`72ca2d3` (Sticky board only, we have no such target).
- CrossInk 2.0.0 and Paperio 2.3.3/2.3.4 are release squashes (CrossInk: 1448 files). Candidates read from their release notes and NOT yet implemented: character spacing (-5..+5) setting; ruled lines under text; local support-JSON export in About; Paperio's nine games, word-clock sleep and selection starting at mid-page. They go on the open list in `docs/FEATURE_MATRIX.md`.
- Not tested on a device.

## 2026-11-29 (45) — support file in Diagnostics (CrossInk 2.0.0 idea); character spacing and ruled lines assessed

- Settings > System > Diagnostics gets "Save support file": writes `/diagnostics/inkoptimum-support.json` with firmware, variant, device (X3/X4/X4 Classic/X4 Pro), reset reason, battery, heap, SD size, crash-report flag and the settings file with secret-looking keys removed (`DiagnosticManager::isSecretKey`: pass/token/secret/hash/salt/credential/api key, PIN keys). No book titles, paths or Wi-Fi data are included. Meant for sending to the developer or comparing across devices; the text report stays as it was. New strings `STR_SUPPORT_SAVE`, `STR_SUPPORT_SAVED` (en/ru).
- Character spacing: already exists as "Letter spacing" (0..3 px, `LetterSpacing.h`). CrossInk's -5..+5 range would need negative advances through the layout hash and section cache; left as is.
- Ruled lines (CrossInk): NOT implemented. In CrossInk this is a layout feature (line height and text offset per block stored in the section cache, descender clearance, a font-ink probe), so a render-only imitation would put rules at wrong heights relative to our compressed line pitch and cannot be checked without looking at a page on a device. Kept on the open list.
- Not tested on a device.

## 2026-11-30 (46) — review of witchhunt (+367 commits), papyrix GT911; no code change

- papyrix `b78938f` (GT911 bus at 400 kHz before the reset to stop phantom touches on Sticky): our SDK's `InputManager::beginGt911` already does `Wire.begin(sda, scl, 400000)` before the reset dance and powers the touch rail first, so X4 Pro is covered; nothing to port.
- witchhunt subjects read in full: the useful, architecture-neutral ideas are already ours (left-edge Back swipe, tap-or-swipe touch modes, wide line-spacing range, case-folded dictionary lookup). The rest depends on witchhunt's own engines (grid tables, glyph blitters, BLE owner, PSRAM-only Wi-Fi exits) and is listed in `docs/UPSTREAM_SYNC.md` as not portable; the table/list-marker/inline-id fixes stay a candidate only if our buffered-table path shows the same bugs on a real book.
- Nothing built: documentation only.

## 2026-11-30 (47) — word-clock face in the Clock app (Paperio 2.3.4)

- New Clock face 3 "word grid": an 18x17 grid of Russian letters in which the words of the current time are lit ("без десяти минут пять", "половина шестого", "ровно три часа"), with 0..4 dots for the minutes between the five-minute steps and the date underneath. Logic is in `src/util/WordClock.h` (pure, no drawing; own implementation of Paperio's phrase grammar), drawing in `ClockFace.cpp` (`drawWordGrid`), so the power-saving standby frame (`ClockStandby`, once a minute on RTC boards) shows it too with no change to the boot path. Wide capitals (Ш Щ Ы Ю) fall back to the UI 10 font so none crosses a cell; filler letters use the small font.
- The face is a Clock-app face rather than a sleep-screen mode: our sleep screens are static pictures, while the Clock app and its standby already redraw every minute. `kFaceCount` 3 -> 4, the `clockFace` setting range 0..3 (old values keep their meaning). The Confirm key cycles faces as before.
- `test/word_clock/`: grid is rectangular, exact hours with the right plural (час/часа/часов), first half names the next hour in the genitive, second half counts down ("без ..."), minute dots, 23:50 and 12:30 wrap.
- Layout on the real panel (cell size against the 480 px width, letter fit in the UI fonts) is computed, not seen: needs a look on a device.

## 2026-11-30 (48) — new upstream heads checked (crosspoint +4, witchhunt +33); no code change

- crosspoint #4643 (repair invalid UTF-8 in TXT/Markdown -> XHTML): N/A, our `lib/Txt` pages plain text natively and has no XHTML conversion. #4600 (no cover retries, Cover Grid "Loading"): N/A, our thumbnail path already stops at "No known cover image" and the home screen has no Cover Grid. #4584 (reader overlay painted twice): CORRECTED in 49 — wanted, still open (needs the reader overlay). #4609 (shared built-in font tables): CORRECTED in 49 — taken. #4633 was already recorded in 44.
- witchhunt +33: all BLE remote / secondary-heap lending work for the C3 and X3/X4 remote keys. CORRECTED in 49: this was wrong — we do carry the BLE page turner (`lib/BlePageTurner`, `docs/BLE.md`, opt-in `*-ble` envs); the witchhunt BLE work is being compared against it.
- Nothing built: documentation only.

## 2026-11-30 (49) — crosspoint #4609: compact built-in glyphs and shared font tables

- Ported manually (the upstream patch does not apply to our EpdFont/GfxRenderer). Built-in fonts now store 8-byte glyph records and share identical tables via `lib/EpdFont/scripts/share_builtin_tables.py` (run from `platformio.ini`). `EpdFontData::glyphAt(index, decoded)` decodes on demand; `EpdFontFamily::GlyphData` carries a decoded copy and re-points `glyph` on copy; `EpdFont::findGlyph/getGlyph` take a scratch glyph; callers in `GfxRenderer` updated.
- Flash: classic 90.3% -> 87.7%, x4pro 88.0%, x3x4 88.1% (was 90.7%). Builds: x4classic, x4pro, x3x4 release, 0 errors.
- Tests: new `test/builtin_glyphs` (6) and `test/test_builtin_font_tables.py`; native suite 1050/1050.
- Not device-tested: check text rendering in all built-in fonts (sizes, bold/italic, Cyrillic).
- Still to do from the user's list: #4584 (reader overlay double paint, needs the crosspoint reader toolbar) and the BLE comparison with witchhunt (SDK fix 2dcb3f95 for connection parameters).

## 2026-12-01 (50) — toolbar reader menu (crosspoint reader toolbar + #4584), stage 1

- New setting Reader > "Reader menu style" (`readerMenuStyle`, List = default / Toolbar). With Toolbar, Confirm / centre tap in the EPUB reader paints a bottom sheet over the page instead of opening the full-screen menu: scrub row (chapter back, progress track, chapter forward; tap or drag the track to jump) and a Contents / Text / More tool row.
- Files: `ReaderToolbarUi.{h,cpp}` and `components/icons/readerToolbarIcons.*` (copied from crosspoint, FreeInkUI-based; settings include adapted), `EpubReaderOverlay.cpp` (state, input, painting; own implementation on our reader), hooks in `EpubReaderActivity.{h,cpp}` (overlay state, loop dispatch, `overlayPageDrawn()` after a page render, release in `onExit`).
- #4584 is included in the port: `overlayPaintsAfterRender` counter + `overlay` published only after its state is ready, so an overlay opened while a page renders is painted once, not twice.
- Contents opens a paged chapter list (buttons, touch, swipe, hold-to-jump 10 rows). Text and More hand over to the regular full-screen reader menu for now (stage 1): the in-sheet option pickers and the More list from crosspoint need an option-popup component and a refactor of `onReaderMenuConfirm` (menu-internal toggles such as rotate/auto page turn) that we do not have.
- Adaptations: no async refresh/baseline resync on our renderer (plain FAST refresh); closing re-renders the page; `ReaderToolbarUi` is held by pointer and not included in the reader header (FreeInkUI's `local` identifier clashes with PNGdec's zutil.h macro in SleepActivity.cpp).
- Builds: x4classic 88.0%, x4pro 88.3%, x3x4 88.4%, 0 errors. Not device-tested: sheet layout, refresh over the grayscale page (tiled path), panel->toolbar restore, scrub.
- Correction to 48: the earlier "N/A" for #4584 is replaced by this port; BLE comparison with witchhunt is still open.

## 2026-12-01 (51) — BLE: comparison with witchhunt, connection parameters, tests in ctest

- Our BLE port was re-checked against `docs/BLE.md`: the "not done" list was stale. EPUB, TXT and XTC readers already accept the remote, the book menu has the Bluetooth entry. `docs/BLE.md` rewritten accordingly.
- `BleKeyboardHost::onConnParamsUpdateRequest` (freeink-sdk, local patch): accepts the remote's interval/latency, forces the 8 s supervision timeout, clamps latency so the timeout stays valid. Same behaviour as witchhunt's SDK 2dcb3f95 (the commit itself could not be fetched, own implementation). Compiled only in the `*-ble` envs: not built, not device-tested.
- `test/test_ble_learning.py` and `test/test_builtin_font_tables.py` are registered in ctest (`BleLearning`, `BuiltinFontTables`); both pass.
- Not ported: witchhunt's radio owner and standing C3 heap lend (tied to its engine); the radio stays off by default.

## 2026-12-01 (52) — toolbar reader menu, stage 2: Text panel

- The Text tool of the toolbar now opens a sheet panel with three live rows: Font size (tap = next size, wraps to the smallest; uses `sdFontSystem.changeReaderFontSize`), Line spacing (+10 %, wraps 200 -> 70), Paragraph alignment (cycles the 5 modes). Each tap saves, re-paginates (`reindexCurrentSection`) and the render task puts the open sheet back over the new page. More still opens the regular full-screen reader menu.
- Differences from crosspoint: no option-picker popup (values step on tap instead), no font-family row (family stays in Settings), no in-sheet More list.
- Builds: x4classic 88.0%, x4pro 88.3%, x3x4 88.4%, 0 errors. Not device-tested: tap feedback delay (a re-pagination per tap), sheet repaint after re-layout.

## 2026-12-01 (53) — upstream check: tjpgd grayscale MCU fix, CJK/symbol presets

- tjpgd (SDK `third_party/tjpgd/tjpgd.c`): a one-component frame is one block per MCU whatever sampling factor the header declares (witchhunt `aac918970`). Before: a grayscale JPEG marked 0x22 failed with JDR_FMT1 (empty frame in place of the picture) or decoded with blocks out of place. Builds: x4classic, x4pro, x3x4 release, 0 errors; not tested with a real 0x22 grayscale JPEG.
- `fontconvert_sdcard.py` presets: cjk + kanbun/Ainu/compat/sesame, symbols + letterlike and enclosed alphanumerics (crosspoint #4663).
- Skipped: crosspoint #4661 (no idle prewarm here), #4620 (SleepActivity rewrite, differs). Details in UPSTREAM_SYNC.

## 2026-12-01 (54) — XTOS reverse-engineering report: write-behind buffer for the section cache

- Input: `revengreport.zip` (static analysis of XTOS Licorice 26112401, caching). Compared with our code in `docs/XTOS_REPORT_NOTES.md`: ZIP index, EPUB structure cache, `.tmp`+publish, layout cache already have equivalents; no budgeted/sliced layout and no "position ready before the whole chapter" path here. The report has no measurements, so nothing is claimed as a speed-up.
- Done: write-behind buffer (`lib/hal/WriteBehind.h`, tested natively: `test/write_behind`, 5 tests). `HalFile::beginWriteBuffer/endWriteBuffer`: opt-in per file; `write()` copies into a 4 KiB block without taking the storage lock, `position()`/`size()` include pending bytes, every other call drains first, a failed block write fails all later writes and `endWriteBuffer()` reports it. Used only for the section file in `Section::createSectionFile` (page records were written a field at a time). Section file format unchanged (`SECTION_FILE_VERSION` 85).
- Builds: x4classic 88.0%, x4pro 88.3%, x3x4 88.4%, 0 errors; native suite 1057/1057. Not device-tested; gain not measured.
- Proposed next (in the notes, not implemented): draw page 0 of a cold chapter before the rest is laid out (behind a setting, off by default); persistent ZIP entry index only if measured; timing logs for cold chapter open.

## 2026-12-01 (55) — timings in the support file, early first page (opt-in)

- `lib/ReaderTimings` (tested natively, 3 tests): running Stat (count/last/avg/max) for `sectionBuild`, `sectionPagesBuilt`, `zipEntryLookup` (real central-directory walks only), `chapterOpenCold` / `chapterOpenWarm` (chapter request to first page drawn) and `earlyFirstPage`. Written to the `timings` object of `/diagnostics/inkoptimum-support.json` (Settings > System diagnostics > Support file). One run on a device now shows where a chapter open spends its time.
- Early first page (Settings > Reader > "Show first page early", off by default): on a cold open at a chapter start (no page/anchor/percent jump, Normal build mode, no toolbar overlay open) `Section::onPageComplete` hands page 0 to `Section::firstPagePreview` while the rest is still being laid out; the reader draws it text-only (SD-font glyphs prewarmed, no status bar because the page count is unknown, pages with images keep the regular path) with one FAST refresh. The regular full render follows when the section is complete and is what counts for the refresh schedule. The callback captures render() locals and is cleared right after `createSectionFile`.
- Persistent ZIP entry index: not built. `ZipFile::loadFileStatSlim` already walks the central directory from a cursor through a windowed reader (a few block reads even for several hundred entries), so the expected saving is tens of ms per far jump; the new `zipEntryLookup` metric will show whether that is wrong. Revisit with data.
- Builds: x4classic 88.1%, x4pro 88.3%, x3x4 88.5%, 0 errors; native suite passes. Not device-tested: preview look (clear + FAST refresh, then the full render's second refresh), SD-font glyph prewarm in the preview, and whether it feels faster at all (compare `earlyFirstPage` with `chapterOpenCold`).

## 2026-12-01 (56) — upstream check 3: decoder hardening, TOC soft hyphens, SD-font fallbacks

- witchhunt (6 new): `7d7a68de4` tjpgd one-component frames of any declared sampling (replaces our narrower fix: gray 1x2 from ImageMagick now decodes), `9cb38a71a` ProgressiveJpeg (one SOF2 a file; one-component frame normalised to 1x1; a scan may not name a component twice), `3024f99ac` uzlib (a symbol that is no code of an incomplete tree ends the stream; negative distance rejected), `d2991ae5c` PNG chunk walk: chunk length + 4 in 64 bits, a failed seek refuses the file (applied to both our walkers: `PngToFramebufferConverter`, `PngToBmpConverter`; our decoder is not their `PngStreamDecoder`). Their new fixtures/tests were not ported (our ProgressiveJpeg host test needs djpeg, which is not here).
- crosspoint (2 new): #4659 soft hyphens (U+00AD) stripped from TOC titles when the book cache is built (`BOOK_CACHE_VERSION` 8: existing book caches rebuild once); #4664 per-family fallback fonts for SD font builds (`build-sd-fonts.py`, `sd-fonts.yaml`, applied as a patch; no firmware effect).
- Builds: x4classic, x4pro, x3x4 release, 0 errors. Not tested: hostile PNG/JPEG/deflate files (no fixtures here), a Calibre-hyphenated book's TOC.
- Pins: crosspoint `f7e5e655`, witchhunt `522c9067a`; others unchanged.


## 2026-12-01 (57) — SdFat patches 0001–0004 from witchhunt (reverses the deferral in 41/43)

- Source: witchhunt `scripts/sdfat_patches/0001–0004` (jpirnay). Copied verbatim to `scripts/sdfat_patches/`, listed before 0005/0006 in `scripts/patch_sdfat.py` `PATCHES` with the same sha256 gates (SdFat 2.3.1 file → reviewed patched file); our hook keeps its gentler behaviour: any mismatch only warns and SdFat stays unpatched.
  - 0001 `FsCache.cpp`: a failed sector read no longer leaves the cache marked as holding that sector (later reads could return stale/garbage data as valid). Correctness fix.
  - 0002 `SdFatConfig.h`: `USE_SEPARATE_FAT_CACHE` can be set from build flags (SdFat forces 0 on ESP32 otherwise).
  - 0003 `FatPartition.h`: with one shared cache, the FAT sector is written before the data/directory sector it covers (safer order after a power loss).
  - 0004 `FatPartition.cpp`: free-cluster search keeps moving forward from the last allocation (and the FSInfo hint is written), which makes allocation after O_TRUNC rewrites cheaper.
- `platformio.ini` (`[base] build_flags`): `-DUSE_SEPARATE_FAT_CACHE=1` as witchhunt (second 512 B FAT cache, ~512 B static RAM, faster multi-sector writes). Without patch 0002 the flag is ignored.
- Earlier deferral reason (filesystem consistency) re-evaluated: all four are small, gated by hash, and fix or tighten ordering rather than loosen it. Risk: SD behaviour on real cards, so verify on device.
- Builds: x4classic 88.1% (RAM 26.8%), x4pro 88.4% (RAM 26.9%), x3x4 88.5% (RAM 16.8%), 0 errors; native suite 1060/1060 with the patched SdFat copy (`test/sdfat_folder_cluster` still passes; no new test for 0001–0004, there is no card model for failed reads).
- Not device-tested: card behaviour after a power cut, write speed with the separate FAT cache, RAM headroom (check `Flash:`/`RAM:` lines).

## 2026-12-02 (58) — ruled lines (CrossInk), cache cipher judged N/A, games deferred

- Scope set by the user: everything except games; games may come later as separate pluggable add-ons (Paperio has Fifteen, Hangman, Kakuro, Sokoban, Sudoku; papyrix Sokoban and Lights Out). Not touched.
- witchhunt cache cipher (#880, `lib/CacheCipher`, `lib/BookProtection`): enciphers the cache folder of Adobe-/LCP-protected books. We have no Adobe/LCP handling, so there is nothing to protect; not ported (and, as always, no DRM/`.xtapp` decryption).
- New setting Reader > "Ruled lines" (`ruledLines`: None / Light / Medium / Dark; Russian "Линейки под строками"). `src/activities/reader/ReaderRuling.h` (port of CrossInk's draw side): after the page text is composed in the monochrome buffer, a dotted rule (every 4th / 2nd pixel, or solid) is drawn at the bottom of each text row, broken one pixel around existing ink so descenders stay clean. `GfxRenderer::isPixelBlack(x, y)` added for that. Differences from CrossInk: no row grid and no section-format change (their layout snaps rows to the rule grid and re-centres text; here the rule sits at the row's line-height bottom, so headings or mixed fonts can sit slightly off the rule), no per-book override, not drawn on pages with images, in dark mode (white text) or in grayscale passes (the dots live in the BW base).
- Builds: x4classic 88.1%, x4pro 88.4%, x3x4 88.5%, 0 errors; native suite 1060/1060. Not device-tested: look of the rules at each shade, alignment with real fonts and line spacing, refresh behaviour.

## 2026-12-02 (59) — cache cipher for protected books (witchhunt #880), ruled-lines entry corrected

- Correction to entry 58: I wrote that we have no Adobe/LCP handling. That was wrong: LCP (`lib/Epub/LcpUnlock`, `LcpService`, `src/LcpLoans`, `LcpDeviceStore`, `.key` sidecars via `lib/Epub/BookKey`) and the ADEPT path (`lib/Epub/ContentProtection.cpp`) are ours, and the cache of such a book holds its plaintext derivatives. The cipher is needed and is now ported.
- Port (details in `docs/CACHE_CIPHER.md`): `lib/CacheCipher` (ChaCha20 over wolfSSL on device / portable core on host, key derivation, file layer: marker `cipher.bin`, 512 B header per file, `FolderTable`, `CipherStream`) and its host tests (`test/cache_cipher`, 18 tests); `lib/Epub/CacheAtRest.{h,cpp}` (`cacheFolderKey` from the device secret with label `cache-key:`; `encipherCache` empties an old plain cache keeping progress/stats/reader settings and writes them back enciphered); `HalStorage` (`setCacheKeySource`, `markCacheFolderEnciphered`, `cacheFolderEnciphered`, `openRaw`; `HalFile` hides the header in size/position/seek/read/write, write-behind goes through the cipher; the whole-file helpers use `HalFile` for such folders; non-recursive storage lock respected, handles assigned after the lock is released); `Epub::openProtection` enciphers the cache folder of a protected book before anything is written (refuses to open the book, with the generic protected-file popup, when it cannot); `main.cpp` installs the key source after the card mounts; web download reads raw bytes; `BookCacheUtils` carries the marker with the kept files across a clear.
- Not ported: witchhunt's protection manifest and book session (ours has none), enciphering of Home/library covers on sight, plain-cover policy.
- Differences from witchhunt: cache root is `/.inkmod/epub_<n>`; no `Impl::failed` singleton (a refused open returns an empty handle); kept files are `progress.bin(.bak)`, `stats.bin`, `reader_settings.bin`.
- `scripts/patch_wolfssl.py`: defines `HAVE_CHACHA` (not `HAVE_POLY1305`: no ChaCha20-Poly1305 TLS suites appear, handshake unchanged). Offline builds: the glob in that script does not match the symlinked `wolfSSL` libdep, so the offline copy of `user_settings.h` had never received the script's overrides; they were applied once to `/home/claude/libs/Arduino-wolfSSL` (original saved as `user_settings.h.orig`), so the sizes below also include the other overrides (FFDHE, `FP_MAX_BITS 8192`, no `DEBUG_WOLFSSL`) that real builds always had.
- Builds: x4classic 87.6% (RAM 26.9%), x4pro 87.8% (RAM 27.0%), x3x4 87.9% (RAM 16.9%), 0 errors; native suite 1085/1085 (1060 + 25 new, incl. test/cache_cipher). Not device-tested at all: first open of an LCP/ADEPT book (cache made enciphered), reopening, page turns, an older plain cache being replaced (progress kept), cache clear/reload with kept state, SD read in a computer (should show noise), speed of a chapter build (witchhunt measured +2% on X3).

## 2026-12-02 (60) — rename inkMod → InkOptimum, `/.inkopt/`, user logos, per-board recovery file names

- Rename across the whole repo (script-driven, then checked by hand): name InkOptimum everywhere (UI, web portal, mDNS host `inkoptimum.local`, USB product names, docs, tests, build scripts, CMake var `INKOPTIMUM_SDFAT_DIR`); data folder `/.inkmod/` → `/.inkopt/` (constants, paths, protected-path rules, tests: `/.INKOPT/WIFI.JSON`, 8.3 alias `INKOPT~1`); stats backup `/.inkopt-stats-backup`. Excluded on purpose: history docs (WORK_HISTORY, UPSTREAM_SYNC, FEATURE_MATRIX, RECONCILIATION) and external references that must keep working: `inkmod-reader/inkmod-reader` fixtures, `uxjulia/inkmod-fonts` and the inkmod-fonts bucket, Telegram `inkmodx4`, ko-fi, old issue links in `.github/release-notes/v1.1.10.md`.
- SD data migration `src/util/LegacyDataDir.{h,cpp}`: at boot, right after Storage init and before the cache key source and PIN-reset handling, `/.inkmod` is moved to `/.inkopt` (rename when the target is missing, otherwise entry-by-entry merge without overwriting, then rmdir); same for the stats backup. `BOOK_CACHE_VERSION` 9 (FB2 helper classes renamed `inkmod-fb2-*` → `inkopt-fb2-*`).
- OTA: release URL now `evoll/InkOptimum/releases/latest` (that repo must have releases with the assets, otherwise "check for update" finds nothing). USER_GUIDE repo link updated.
- Logos: the two supplied images (light = black on white, dark = white on black) are used as given, not redrawn. `tools/logo/make_logo.py` (sources in `tools/logo/src/`) crops the light image to its content and writes the 1-bit device bitmaps `InkOptimumLogo240` (219x192, height kept at 192 for the sleep/calendar layout), `InkOptimumLogo120`/`Landscape120` (120x120), the web logo `web/assets/logo.png` (transparent, 360 px) and copies the images to `assets/inkopt-logo-{light,dark}.png`. Web headers regenerated by `scripts/build_web.py`. The old redraw script `make_web_logo.py` was removed.
- Font size "up to 30 pt inclusive": since the wordmark is now part of the supplied artwork, no font is set by us; the earlier redraw used Poppins Bold ≤30 pt (≈92 px at 220 ppi).
- Emergency recovery files by board (`src/main.cpp`, `EMERGENCY_FIRMWARE_FILES`): X3/X4 `/inkopt-recovery-x3x4.bin`, X4 Classic `/inkopt-recovery-x4c.bin` (+`/x4c-update.bin`), X4 Pro `/inkopt-recovery-x4pro.bin` (+`/x4pro-update.bin`), then the generic `/update.bin` (needs a board tag check, as before). Renames on result: `<name>.applied.bin`, `.failed.bin`, `.incompatible.bin`. A file for another board is ignored. The old `inkmod-recovery.bin` / `inkopt-recovery.bin` names no longer trigger anything. Docs fixed: README, RECOVERY, USER_GUIDE, docs/READER_FEATURES, CHANGELOG. `scripts/patch_feedback_fixes.py` keys on the word `EMERGENCY_FIRMWARE_PATH`, which stays in a comment in main.cpp so the script no longer re-inserts the old single-file code.
- Native suite 1085/1085. Not device-tested: SD folder migration on a real card, boot/sleep/calendar look of the new bitmaps (1-bit threshold of fine details), recovery file triggers per board, mDNS/USB renames.
- Builds: x4classic 87.7%, x4pro 88.0%, x3x4 88.1% flash, 0 errors; native suite 1085/1085.

## 2026-12-02 (61) — leftover inkmod names: test fixtures renamed, fonts left

- `test/release_json_parser/ReleaseJsonParserTest.cpp`: sample GitHub release JSON used `inkmod-reader/inkmod-reader`; it is only fixture data (no network), now `inkopt-reader/inkopt-reader`. Suite 1085/1085.
- Not changed, real external resources: font downloads `uxjulia/inkmod-fonts` (GitHub raw, `lib/EpdFont/scripts/sd-fonts.yaml`) and the S3 manifest `inkmod-fonts.s3...` (`FontDownloadActivity.h`); upstream issue link in a comment (`BookMetadataCache.cpp`); Telegram `inkmodx4`; ko-fi; old issue links in release notes. Renaming the font URLs needs our own host with the same layout.

## 2026-12-02 (62) — own font hosting (with legacy fallback), Telegram @InkOptimum

- Telegram: `t.me/inkmodx4` / `@inkmodx4` → `t.me/InkOptimum` / `@InkOptimum` (support screen, web home + i18n, README, USER_GUIDE). ko-fi link untouched.
- Fonts catalogue: primary manifest `http://inkoptimum-fonts.s3.us-east-1.amazonaws.com/sd-fonts-m1-b4/fonts.json` (`FONT_MANIFEST_URL`), fallback the legacy `inkmod-fonts` bucket (`FONT_MANIFEST_URL_FALLBACK`); the device tries each with the usual retries, the web page gets `manifestUrlFallback` from `/api/fonts/catalog` and tries both. `lib/EpdFont/scripts/sd-fonts.yaml` sources now `evoll/InkOptimum-fonts` (13 URLs).
- New `.github/workflows/release-fonts.yml` (build + `aws s3 sync`) and `docs/FONTS_HOSTING.md` (one-time setup: GitHub repo with source fonts, public S3 bucket, AWS secrets).
- Not doable here: creating the repo/bucket, copying the fonts (the sandbox cannot reach the legacy bucket; the old raw GitHub path for NotoSans returned 404). Until they exist the fallback keeps the catalogue working; `build-sd-fonts.py` cannot fetch the 13 sources until the repo is filled.
- Builds 0 errors (see flash lines in the build logs), native suite as before.

## 2026-12-03 (63) — fonts repository archive, fonts inventory

- Separate archive `InkOptimum-fonts.zip`: ready-to-push repository for `evoll/InkOptimum-fonts` (ChareInk7 and Lexend Deca Italic copied from CrossInk's source tree; Noto Sans from notofonts, OpenDyslexic from antijingoist/opendyslexic; all OFL; SOURCES.md, SHA256SUMS), `deploy/` (public-read bucket policy, CORS for the web page, CI-user IAM policy, `setup-bucket.sh`) and `docs/DEPLOYMENT.md` (Russian, step by step).
- Checked the build chain locally with those sources: `build-sd-fonts.py --only OpenDyslexic,ChareInk --manifest` produced 16 .cpfont and a fonts.json. The script needs `lib/EpdFont/builtinFonts/source/NotoSans/NotoSans-Regular.ttf` as fallback font, which our tree lacks; the release-fonts workflow now downloads it from the fonts repo.
- `docs/FONTS_INVENTORY.md`: built-in and catalogue fonts of this build and of all reference repos. Finding: Lexend Deca 14 headers are not compiled in and lack Cyrillic glyphs.

## 2026-12-03 (64) — toolbar reader menu, stage 3: More list

- The More tool of the toolbar now opens a sheet list (`Overlay::More`) with the same entries, in the same order, as the full-screen reader menu would show for this page (`EpubReaderMenuActivity::buildMenuItems`, now public; flags computed by `EpubReaderActivity::buildMoreItems`: footnotes, bookmarks/clippings, current page bookmarked, completed, printed pages). Honours the user's menu layout.
- Row actions (`activateMoreRow`): Orientation steps in place (value shown on the right, re-lays out under the open sheet); Reader options, Controls, Bluetooth and Reading profiles are handled inside the full-screen menu, so they still hand over to it; every other entry closes the sheet and runs `onReaderMenuConfirm(action)` with `returnToReaderMenuOnBack` set, so Back from that screen brings the toolbar back. Auto page turn shows the interval as value.
- Not done: the crosspoint option-picker popup for Text rows (values still step on tap) and in-sheet versions of the menu-internal screens.
- Builds: x4classic/x4pro/x3x4 flash 87.7% 88.0% 88.1% , 0 errors. Not device-tested: sheet over a rotated page, return to the toolbar after an action.

## 2026-12-03 (65) — theme Optimum (default), weather duplicate, Plugin Hub first install

- Theme "Grid" → **Optimum** (class/dir `src/components/themes/optimum/OptimumTheme.*`, enum `UI_THEME::OPTIMUM`, string `STR_THEME_OPTIMUM`; stored value 7 unchanged, so saved settings keep working). It is the first entry of the theme list and the default for fresh settings (`uiTheme = OPTIMUM`); existing installs keep their saved theme.
- Bug: with Plugins switched on, the Optimum home had no Plugins entry (the fixed 2x3 tiles ignored it). Now a 7th tile "Plugins" is added before Settings and, being the odd last cell, spans the full row (`cellRect`).
- Settings → Weather removed: it launched the same `WeatherActivity` as Apps → Weather (weather's own settings stay inside that activity). The `SettingAction::Weather` enum/case is left as dead code.
- Plugins first use: new `PluginHubInstallActivity` + a first row "Plugin Hub" in Plugins while no hub is on the card (Confirm → Wi-Fi → download of manifest.json, device.json, optional plugin.js/README.md into `/.inkopt/plugins/pluginhub/`, staged `*.new`, swapped under `.installing`). Sources in order: `/.inkopt/pluginhub.url` (our own server), then CrossPoint's public hub `https://pluginhub.crosspointreader.com/`; the catalog engine already sends `firmware_family=crosspoint` and reads `/.crosspoint/plugins` etc., so the CrossPoint hub works unchanged. New strings STR_PLUGIN_HUB*.
- Our own hub: the server already existed (`tools/plugin-hub`: `server.py`, `build_catalog.py`, `sd-plugin-pluginhub`). Added what the first install needs: `/pluginhub/<file>` (no auth, placeholder server URL replaced by the public URL) in `server.py`, and `<out>/pluginhub/` in `build_catalog.py`; docs/plugin-hub.md §1a. Tested locally (static output, HTTP 200/404 for token.json). Hosting still needs a server of yours.
- `docs/THEMES_COMPARISON.md`: themes of InkOptimum vs inkmod, CrossPoint, CrossInk, Paperio, WitchHunt, Papyrix.
- Builds: flash 87.8% 88.1% 88.2% , 0 errors; native 1085/1085. Not device-tested: the 7-tile Optimum home, the hub install flow and fallback between sources.

## 2026-12-03 (66) — Text sheet steps both ways, cover grid default

- Toolbar Text sheet: values step backwards as well (`applyTextRow(row, direction)`): touch — tap in the left third of the row steps back, elsewhere forward; buttons — Page back / Page forward step the highlighted row down / up, Confirm still steps up. Ends wrap (font size, line spacing 10% steps, alignment). A popup picker was not added: three rows with short cycles gain little from it.
- Cover grid: the Recent screen already had a cover-grid view (Settings → Display → Recent books, `RecentBooksGridActivity`); correction to entry 65's comparison, which listed it as missing. It is now the default for fresh settings (`recentBooksView = GRID`); saved choices stay. What CrossPoint/CrossInk call the Cover Grid theme additionally puts covers on the home screen itself; not done. docs/THEMES_COMPARISON.md corrected (also: a UI text size switch exists in ours, inherited from inkmod).
- Builds: flash 87.8% 88.1% 88.2% , 0 errors. Not device-tested.

## 2026-12-03 (67) — tab bar: labels spread evenly, matching the tap zones

- Bug (all devices, most visible on X4 Pro): in Settings (and Library) the tab titles were drawn one after another from the left edge ("Display Reader Controls System" packed into the left half), while touch handling divides the bar into equal slots (`category = relX * count / width`). Tapping where "System" was drawn hit the "Reader/Controls" slot; "System" itself only reacted far to the right.
- Fix: the tab bar is drawn in exactly the same equal slots as the touch zones, each label centred in its slot (truncated to the slot width if too long). `LyraTheme::drawTabBar` (also used by Optimum) — selected tab is the black pill / underline around its centred label; `BaseTheme::drawTabBar` (Classic) — same slots, underline/inverted block centred. Minimal and RoundedRaff themes already used equal slots. Touch code unchanged.
- Callers affected: SettingsActivity (category tabs), LibraryActivity (tabs).
- Builds: flash 87.8% 88.1% 88.2% (x4classic/x4pro/x3x4), 0 errors.
- Not device-tested: look on all three boards, four tabs with long translations (truncation).

## 2026-12-03 (68) — Settings reorganised as a section list (CrossPoint 2.0 layout)

- Request: lay Settings out like CrossPoint does on all boards (screenshots of the CrossPoint 2.0 emulator: a list of sections with icons, each section on its own screen).
- Reference: `ext/crosspoint/src/activities/settings/SettingsListActivity.*` + `SettingsSection.h` (root list of 6 sections, each opens `SettingsActivity` for that section; version shown in the header's right slot).
- Ours (`src/activities/settings/SettingsActivity.*`): the tab bar is gone. Opening Settings shows the **section list** — System, Display, Reader, Controls, Library, Connectivity — with icons (`UIIcon`: Settings, Image, Book, Transfer, Library, Wifi), header "Settings" + firmware version on the right. A section opens as its own screen with the section name as the header; Back goes section → list → Home; in a submenu Back goes to the section. Same drawList/touch hit-testing as before (the root list is just another list), so all themes and X4 Pro touch work unchanged; the tab-bar touch zone (the cause of entry 67's mismatch) no longer exists. Hold of front Left/Right still cycles sections from inside a section.
- Where things moved (`src/SettingsList.h`): **System** = Device, Reading statistics, Book menu, PIN lock, Import other firmware, Check for updates, Support. **Connectivity** (new) = Wi-Fi networks, Bluetooth page turner, KOReader sync, OPDS servers, Plugins, TLS mode, Forget TLS pins. **Library** (new) = Show hidden files, Hide extension, File browser display, Remove read from recents, Move finished to read folder, Clear reading cache (the old System → "Files & cache" submenu, now a section; `SettingAction::SystemFilesCache` removed). Display, Reader, Controls unchanged. New string `STR_CAT_CONNECTIVITY` (en "Connectivity", ru "Подключения").
- Differences from CrossPoint: our rows stay in our own submenus (Device, Reading statistics, Sleep screen, Reader font options …) instead of CrossPoint's flat per-section lists; Home-button gestures and the other Controls groups keep our structure.
- Builds: flash 87.8% 88.1% 88.2% (x4classic/x4pro/x3x4), 0 errors; native 1085/1085.
- Not device-tested: row icons per theme (Classic may draw none), section order cursor restore after Back, X3 cleanup refresh on section change.

## 2026-12-04 (69) — section-list icons, first boot lands on Home

- Report (emulator, X4 Pro): Settings section list showed icons only for Display and Reader; first boot opened the file browser instead of Home.
- Icons: `LyraTheme::iconForName(…, 24)` had 24 px icons only for file types. Added `src/components/icons/sectionIcons24.h` (Settings, Transfer/Controls, Library, Wifi), area-downscaled from the 32 px menu icons by `scripts/make_icons24.py` (same bit format/orientation as the other icons), mapped in Lyra (Optimum inherits).
- First boot: probable cause — the SD card still held `/.inkmod/` state (a book "to resume" + last sleep from reader) from an earlier run; the rename migration moved it to `/.inkopt/`, the resume opened that book, and leaving it ended in the file browser (selected row was the fb2 in "/"). `LegacyDataDir::migratedThisBoot()` now makes the first boot after a migration route to Home (not for silent in-session restarts). Not reproduced here (no emulator access); the exact reader exit path is unconfirmed — the console log after boot would show it.
- Not device-tested.

## 2026-12-04 (70) — first boot still opened the file browser: ignore Home input right after boot

- Report: with an empty card (no `/.inkmod`/`/.inkopt` folders) the first boot still ended in the file browser; the user's reading: not a redirect but a tap on the highlighted first tile (Browse files). Console log ends at `nvs_open failed: NOT_FOUND` (release build, no further output). This disproves the resume/migration theory of entry 69 for this case (that part stays: it is harmless).
- Fix: `HomeActivity` ignores all input for 2 s after the *first* Home of a boot (`ignoreInputUntilMs`, set in `onEnter`, checked at the top of `loop`). A stray Confirm/Power release (Power is a Confirm fallback when the short-press action is "Ignore") or touch contact left over from starting the device or the emulator can no longer activate the highlighted tile. Later visits to Home are unaffected.
- Not reproduced here and not device-tested: the exact source of the stray event is unconfirmed; if the browser still opens, the event comes later than 2 s after Home appears.

## 2026-12-05 (71) — Library authors from the books, Home/Device/Diagnostics cleanups

- Library authors/titles (report: our Library did not show authors that CrossPoint shows for the same books). Cause: the index took title/author from the file name only. Now the scan reads them from the books, like CrossPoint's LibraryBuilder ("Use Book Metadata"): new setting `libraryUseMetadata` (default on; Settings → Library → "Use book metadata", `STR_USE_BOOK_METADATA`). `lib/Library/BookMeta.h` (pure parsers, native tests `BookMeta.*`): EPUB `dc:title`/up to 3 `dc:creator` from the OPF `<metadata>`; FB2 `<title-info>` (book-title, author first/middle/last or nickname), windows-1251/cp866/koi8-r etc. recoded to UTF-8 via `fictionbook::codepage*`. `Epub::readOpfMetadata` reads only the head (24 KB) of the OPF without building the book cache. FB2 reads the first 16 KB. Reference: `ext/crosspoint/lib/LibraryIndex/LibraryBuilder.cpp`.
- Index: separate file `/.inkopt/library_meta.idx` when the setting is on (the name-only index keeps `library.idx`); toggling the setting switches the index without a reboot. A rescan reuses metadata of books whose path+size are unchanged (only entries that differ from the file-name guess are reused); a scan spends at most 90 s on opening books, the rest is filled on a later rescan. Recent-books titles still override.
- Home: the separate "Recent books" tile is hidden when the Library entry is on (Library has a Recent tab); the grid layout always drops it.
- Default device name per board: "InkOptimum X3" / "InkOptimum X4" / "InkOptimum X4 Pro" (`getDefaultDeviceName`). Existing saved names are unchanged.
- Settings → System → Device: "Update firmware from SD card" and "Boot from other slot" moved there from Diagnostics, placed above "Diagnostics". Diagnostics now has only Force screen clear and Save support file.
- Diagnostics crash (`block_locate_free … tlsf` assert, heap corruption, 1.1.10 x4pro): root cause NOT confirmed. Hardening only: SdUsageScan task stack 8192, `ready()` is an atomic flag, heap-integrity probes logged as `[DIAG] heap integrity on enter / after SD scan: ok|CORRUPT` (console). If it still crashes, that log shows whether the heap was already corrupt before the screen.
- Build note: `scripts/patch_feedback_fixes.py` Minimal-menu patch updated to the new Recent-tile condition.
- Builds: flash 87.9% 88.2% 88.3% (x4classic/x4pro/x3x4), 0 errors; native 1089/1089.
- Not device-tested: first scan time on a big card, FB2 in cp1251, EPUB with encrypted OPF, X3 Device list length.

## 2026-12-05 (72) — Library crash (render race) and serial logging in release builds

- Crash report (x4classic, 1.1.10, ELF sha 29014661c matched our build): `abort()` from `std::terminate` ← `__cxa_throw` ← `std::__throw_length_error` ← `std::string(...)` inside a `LibraryActivity::render` list-row lambda (`LyraTheme::drawList` → `std::function` → `basic_string`). Stack held 0xBAAD5678 heap-poison. Cause: `LibraryActivity::rebuild()/onExit()` replaced `list`/`authors` on the main loop while the render task (other core) was reading them → dangling data → garbage string length. Fix: both now run under `RenderLock`. This is also the most likely source of the earlier "heap corruption" family of crashes in list screens; the Diagnostics crash (entry 71) is a separate, still unconfirmed report.
- Logging: release envs had `LOG_LEVEL=-1` (no serial log), so the emulator console showed only the NVS error. Release now builds with `-DENABLE_SERIAL_LOG -DLOG_LEVEL=1` (ERR+INF, same as developer): boot/SD/RTC/display lines and the `[DIAG] heap integrity` probes appear. Cost ≈ +1.4% flash.
- Builds: flash 89.5% 89.8% 90.1% (x4classic/x4pro/x3x4), 0 errors; native 1089/1089 (no native code touched).

## 2026-12-05 (73) — buttons reacting "every other press": 10 ms poll on USB power

- Report (emulator, X4 Pro, "Sunlight fading fix" off): page-turn/list buttons react only to every other press; log shows exactly one DRF per handled press, no POF (so entry 72's finding "POF after every refresh" was the fading-fix default, confirmed).
- Cause: `loop()` in `src/main.cpp` slept `delay(usbPoweredX4 ? 50 : 10)` in the non-skip branch, i.e. on USB power (always true in the emulator, and when charging) the buttons were polled every ~50–60 ms regardless of activity. A short tap (emulator key click, quick finger tap) that starts and ends between two polls is never seen. CrossPoint polls every 10 ms while active.
- Fix: poll every 10 ms on USB power too (no battery to save there); the battery path is unchanged (10 ms active, 10 MHz + 50 ms after 500 ms idle).
- Also: the sanity check in `SettingsActivity` (`Unexpected controls submenu counts: power=4 …`) accepted 2–3 power rows; the list has 4 → widened to 2–6, so the false ERR line is gone.
- Open question to the user: default of `fadingFix` (1 now, CrossPoint 0).
- Builds: flash 89.5% 89.8% 90.1% (x4classic/x4pro/x3x4), 0 errors. Not device-tested.

## 2026-12-05 (74) — fadingFix default 0, refresh-caller logging

- `fadingFix` ("Sunlight fading fix", powers the panel off after every refresh) now defaults to 0 like CrossPoint (was 1). Saved settings are kept. Answer to the user's "да делать".
- Diagnostic for the "3 DRF per UI update" pattern seen in the emulator log (DRF at t, t+15 ms, t+50 ms on every list/Diagnostics update): `GfxRenderer::displayBuffer` now logs `[DSP] displayBuffer mode=… off=… ra=0x…` (caller return address; resolve with `xtensa-esp-elf-nm -n -C firmware.elf`). Cause not yet identified; next step = read these lines from the emulator console.
- Note: `Logging.h` macros cannot be used from `lib/hal` (link error `MySerialImpl::printf`); log from `lib/GfxRenderer` or `src/`.
- Support-file attempt log (Diagnostics → Save support file) showed no errors, only the optional missing `/.inkopt/diagnostics.cfg`; outcome shown on screen was not reported.
- Builds: flash 89.5% 89.8% 90.1% (x4classic/x4pro/x3x4), 0 errors. Not device-tested.

## 2026-12-05 (75) — Wi-Fi auto-save + long-press save, support file location, Shelves hint

- Wi-Fi: every network joined successfully is saved automatically (open networks too, with an empty password); the "Save password for next time?" prompt is gone (code path kept but disabled). A newly typed password replaces the saved one; an empty one never overwrites a saved password. (`WifiSelectionActivity::checkConnectionStatus`)
- Wi-Fi list: long press (hold Confirm ≥ 0.8 s, or long tap on a row on X4 Pro) on a network that is not saved: open network → saved at once; secured → password keyboard, then saved WITHOUT connecting; already saved → toast. New strings `STR_WIFI_NETWORK_SAVED`, `STR_WIFI_ALREADY_SAVED`. Left still opens "Forget" for saved networks.
- Support file: `Save support file` now writes `/inkoptimum-support.json` in the card root next to `crash_report.txt` instead of creating a `/diagnostics` folder (assumed meaning of "this moment should be fixed" — to be confirmed). Existing `/diagnostics` folders are left alone.
- Apps → Shelves: the feature works as before (user book lists; filled via the book long-press menu "Add to shelf"); the screen now explains this (`STR_SHELVES_HINT`) when there are no shelves / the shelf is empty. The report "nothing can be pressed" is NOT reproduced from code; needs a description of what was pressed.
- Refresh logging (entry 74) read from the user's log: list screens issue ONE displayBuffer per update (ra 0x42201424 for Settings lists, 0x4219bc02 Home, 0x421adc54 Wi-Fi); the earlier "3 DRF per update" came from several updates in a row (e.g. each Up/Down/ready flag), not from one call. Diagnostic log line kept.
- Builds: flash 89.5% 89.8% 90.1% (x4classic/x4pro/x3x4), 0 errors. Not device-tested.

## 2026-12-05 (76) — slow chapter loading: phase timings in the log, earlier next-chapter prefetch

- Report: chapters load slowly when reading. No measurements existed (the earlier timings only go to the support file), so this entry does two things and claims no speed-up:
- Measurement in the console (release logs are on since entry 72): `[SCT] Section built: spine=N pages=P total=… ms (source=… css/setup=… layout=… finalize=…) cached_src=0|1` for every chapter build (source = ZIP inflate on a cold visit or cached-source lookup; css/setup = CSS load and visitor set-up; layout = XML parse + pagination; finalize = section/LUT file write + promotion), and `[ERS] Chapter open: spine=N cold|warm … ms to first page (page draw … ms)`. Compare with the XTOS/CrossPoint mechanisms listed in docs/XTOS_REPORT_NOTES.md (ZIP index, spine source cache, section cache, write-behind: all already present) to see which phase dominates.
- Prefetch (existing mechanism: the next chapter is laid out in the background and saved as a section file): it used to start only in the last 2 pages of a chapter, so quick page turns cancelled it and the next chapter opened cold. It now starts in the second half of the chapter (lead = max(2, pageCount/2) pages before the end; input still cancels it and it retries on the next page). Cost: a chapter may be laid out that is never read (battery/CPU).
- Not changed: "Show first page early" stays off by default (not measured); persistent ZIP name index (only if `source` turns out large).
- Builds: flash 90.1% 89.5% 89.8% (x4classic/x4pro/x3x4), 0 errors. Not device-tested.

## 2026-12-05 (77) — chapter source extraction, prefetch back-off, Library book menu, boot-route explanation

- Log analysis (cold chapter, emulator): spine 6 = 65 pages, total 2922 ms: source (ZIP inflate to the spine cache) 1611 ms (55 %), layout 1255 ms, css/setup 12, finalize 44. Chapter open 3218 ms cold vs 231 ms warm. Background prefetch of the next chapter started on every page turn and was cancelled by input each time after 1–25 KB (log: "Stream inflation cancelled after N bytes" ×20).
- Fixes: spine extraction writes in 4 KiB blocks (was 1 KiB: one inflate call, cancel check and SD write per 1 KiB); after an input-cancelled prefetch there is a 4 s back-off before the next attempt (`prefetchBackoffUntilMs`) so fast page flipping no longer re-opens the ZIP on every page. Not measured on device.
- `[BOOT] Wake route: AfterUSBPower / unconfirmed image, continuing boot`: NOT a defect. A cold power-on with USB attached is classified AfterUSBPower; for a confirmed image the device goes back to deep sleep (plugging a charger into an off reader must not wake it), but an image that has not yet been confirmed by boot_health (fresh flash, emulator with a new flash.bin each start) boots normally so a new install does not look dead. The emulator composes a new flash each run, hence always "unconfirmed". The `nvs_open failed: NOT_FOUND` lines are the same fresh-NVS effect.
- Library (user: "book hangs on long tap"): nothing handled a long tap on a book (log silent after the render) and the Confirm-hold only cycled the view; `longPressFired` could also stay set while Confirm looked pressed. Now: long tap on a row (X4 Pro) or holding Confirm on a book opens the same action menu as Recent (delete, clear cache, delete stats, add to shelf, mark finished); holding Confirm on the tab bar / author list still cycles the view; the long-press latch auto-clears after 2 s. New code `LibraryActivity::showBookMenu`.
- Builds: flash 89.6% 89.8% 90.1% (x4classic/x4pro/x3x4), 0 errors.

## 2026-12-06 (78) — detailed weather in the Paperio-Reader style

- Source checked: Kapfilm/Paperio-Reader is already a tracked reference repo (/home/claude/ext/paperio, pin a1ba1059, listed in UPSTREAM_SYNC.md / FEATURE_MATRIX.md) and stays in the checks.
- New `lib/Weather/MoonPhase.h` (pure, no Arduino): cycle from the clock (mean synodic month, epoch 2000-01-06 18:14 UTC), 8 phases, illuminated fraction, next full moon. Idea and constants from Paperio's WeatherActivity; code written independently. 4 native tests (MoonPhase.*) in test/weather.
- Now page: moon phase + illumination % and date of the next full moon (new string `STR_WEATHER_NEXT_FULL_MOON`, en/ru), on top of the existing sunrise/sunset, UV, hourly list.
- Graph page: 48 h (the API already returned 48 h; previously 24 shown), labels every 12 h with weekday + time, dotted line at each local midnight.
- Days page: weather icon (half-size 32 px, derived from the large icon), weekday/date, hi/lo, description, precipitation, peak UV, sunrise/sunset and moon phase of that day.
- `WeatherText.h`: `moonPhaseId()`.
- Builds: flash 89.6% 89.9% 90.2% (x4classic/x4pro/x3x4), 0 errors; WeatherTest 28/28. Not checked on screen: row heights on X3/X4 (480x800) vs X4 Pro — needs a look in the emulator.

## 2026-12-07 (79) — Companion API v1, stage 0 (pairing, sessions, request signing)

- Task: `docs/FIRMWARE_STAGE0.md` + `docs/API_V1.md` + `docs/api_v1_vectors.json` from the app repo (evoll/inkoptimum-app); copied into docs/ unchanged except the new section 7 (status and deviations) in FIRMWARE_STAGE0.md.
- New `lib/CompanionV1` (pure logic, no Arduino): hex/base64/base64url, SHA-256 (via XtApp), HMAC, HKDF, X25519 (Monocypher, all-zero shared secret rejected), deviceId, SAS, pairing keys + proof, session MACs and SK, canonical request and signature, Authorization parser, `canonicalQuery`, `PairStore` (4 apps, text file), `PairWindow` (120 s window, one session, SHA-256(appPub)==commit check, 3 failures -> 5 min lock), `Sessions` (2 in RAM, ttl 600 s, strictly increasing ctr, constant-time compare, counter not advanced on failure, oldest evicted).
- Tests `test/companion_v1` (20): every value of the shared vectors byte for byte (deviceId, commit, shared, transcript, K, SAS, proof, macReq/macResp, SK, 4 signatures + Authorization headers) and the negative cases from section 5 of the task. Full native suite: 1113 pass.
- New `src/network/CompanionV1Server`: own WebServer on :80 with only /api/v1/* (info, pair/start, pair/reveal, pair/status, session open; status, diagnostics, pair/revoke signed by one middleware), uniform JSON errors, mDNS _inkoptimum._tcp with TXT id/api/dev/pair (pair flag updated when the window opens/closes), headers Authorization and X-Ink-Body-Sha256 collected. Pairs stored in /.inkopt/companion-pairs.txt (prefix "companion" added to web_access::isSecretPath + test).
- New screen `PhoneLinkActivity` (Apps > Phone link): Wi-Fi, address, "Pair new app" opens the 120 s window; app name + code "ddd ddd" with Confirm/Cancel on the reader; lock message. Exit closes server, window and sessions. Linked devices (`LinkedDevicesActivity`) now lists/forgets the new pairs.
- Removed: the earlier draft bearer API (`src/network/CompanionApi.*`, its routes, the web-password exemption for /api/v1/*, pairing code on the file-transfer screen). `lib/CompanionAuth` kept but unused.
- Deviation to confirm with the app (see FIRMWARE_STAGE0.md section 7): the signed query is rebuilt from the decoded arguments (WebServer does not keep the request line): space as '+', %XX upper case, everything outside A-Za-z0-9-._~ encoded, always `key=`.
- Builds: flash $F(x4classic/x4pro/x3x4), 0 errors. Not run on a device; criterion 3 (end-to-end with the app) open.

## 2026-12-09 (80) — Companion API v1, stages 2 and 3 (shelves, personal vocabulary, reading position)

- Task: `docs/FIRMWARE_STAGE2.md` and `docs/FIRMWARE_STAGE3.md` from the app repo (copied; section 5 of each records status and deviations), `docs/API_V1.md` §4.3–4.4 and `docs/READER.md` refreshed from `evoll/inkoptimum-app`.
- Environment note: the build container was recreated during this work (working tree, toolchain and uncommitted stage-2 code were lost). The tree was restored from `origin/ink-merge2`, the build environment rebuilt (PlatformIO registry is blocked: SCons taken from PyPI, ArduinoJson/QRCode/PNGdec/WebSockets/SdFat/wolfSSL/Unity cloned from GitHub at the pinned versions; `platformio.ini` was patched locally for that and is NOT part of the commit) and the new code re-written from scratch.
- `lib/Shelves` extended: stable 8-hex ids (`esp_random` on the device, FNV-derived for old files), `rev` (bumped only on real changes, stored in the file as `R\t<rev>`, restored on load), `replaceAll(expectedRev)` (all-or-nothing, 409/400 semantics), limits 16 shelves / 200 books / 48-byte names / 255-byte paths. 13 tests.
- `src/util/ShelfFile`: save through a temporary file + `FileReplace` (power loss leaves the old or the new file), recovery of a leftover `.old`, random source set once; rename/delete hooks write only when `rev` changed.
- New `lib/Vocab` (pure): jsonl line format with escaping, UTF-8-safe truncation (word 64 / context 300 / path 255 bytes), context window around the word, streaming `LineReader`, `PageCollector` (since/offset/limit/more/nextOffset). 6 tests.
- `src/util/VocabLog` rewritten: new record format, id counter in `/.crosspoint/vocab.seq` (never reused), repeat suppression, 2000-entry cap with eviction of the oldest (down to 1900), `readPage` (streaming), `deleteIds` (temp file + `FileReplace`). Hook in `DictionaryActivity` passes the page-text context and the user's own book path. Still gated by the existing "save looked-up words" setting (default off).
- New `lib/BookProgress` (pure): bookId parts (size prefix, digest → 32 hex), percent ↔ (spine, share) over cumulative spine sizes (same formula as `Epub::calculateProgress`), 4-byte pending-jump record. 8 tests incl. Python-derived SHA-256 vectors.
- New `src/util/BookPosition`: position of a book from the reader caches (EPUB and converted packages: `progress.bin` + spine sizes; XTC: page/count; TXT: file offset), `bookId` by streaming mbedtls SHA-256 (512-byte reads), `apply` (EPUB/converted: `pending_jump.bin`; XTC: `progress.bin` directly; TXT unsupported), automatic list state.
- Reader: `EpubReaderUtils::takePendingJump` + `EpubReaderActivity::onEnter` apply the phone position once at open through the existing `pendingPercentJump` path (no change to recents order).
- Server: `CompanionV1Server` — `GET/POST /api/v1/shelves`, `GET /api/v1/vocab`, `POST /api/v1/vocab/delete`, `GET /api/v1/progress/book`, `GET /api/v1/progress/recent`, `POST /api/v1/progress`; streamed JSON output; the signature middleware now covers every `/api/v1/*` path except info/pair/start/pair/reveal/pair/status/session; `/info` features = `shelves`, `vocab`, `progress`.
- Deviations (full list in FIRMWARE_STAGE2.md / FIRMWARE_STAGE3.md section 5): shelves file stays `shelves.txt`; auto lists limited to recent ∪ shelved books (≤ 100); `applied` is `approximate` except XTC; TXT position can be read but not set; no `snippet`; vocab limit > 24 is clamped; old-format vocab lines are dropped.
- Not run on a device and not tested end-to-end with the app.

## 2026-12-09 (81) — Add-to-shelf freeze fix, shelves streamed, all themes get Library + Apps

- Freeze when adding a book to a shelf (Library, Recent, file browser): the "Added to shelf" toast (and the other toasts of the Library book menu) was drawn and flushed to the display from the activity-manager task, which runs the result handler *without* the render lock, while the render task could be redrawing the screen underneath. Two tasks drove the framebuffer/e-ink SPI at once. `shelf_flow` and `LibraryActivity` now draw the toast under `RenderLock` (released before the 0.9–1 s pause).
- `ShelfFile::load` read the whole file into one `String`; a big shelf collection (16 × 200 paths ≈ 200 KB) cannot be allocated on the ESP32-C3, the read came back empty and the next save overwrote the shelves with a single new one. Load and save are now streamed line by line (`ShelfStore::beginLoad/loadLine/endLoad`; save writes the temporary file in pieces, then `FileReplace`). Test: line-by-line load equals whole-text load (14 Shelves tests).
- Themes: every theme now has the main theme's short menu — Browse files (not on Optimum's grid), Search (when enabled), **Library** (replaces the "Recent books" entry; its Recent tab covers it), **Apps**, Plugins (when enabled), Settings. OPDS browser, File transfer, Reading stats, Bookmarks and Weather were removed from the home menus of the non-main themes: they are listed in Apps. Minimal theme: Library, Search, Apps, Plugins. Returning from OPDS/File transfer/Recents selects Apps/Apps/Library in the menu. The home-screen book cards/carousels of the themes are unchanged.
- The settings "Weather on home screen" and "Library on home screen" no longer change the home menu (the entries are always in Library/Apps); the settings themselves were left in place.
- Not run on a device.

## 2026-12-10 (82) — Bitter built in, Settings reachable in every theme, obsolete home settings removed, themes proposal

- Built-in reader font **Bitter** (OFL, Google Fonts), 12 pt, all four styles (regular/bold/italic/bold italic), Latin + Cyrillic + the default interval set of `fontconvert.py` (`--2bit --compress --pnum --darken-aa`, same flags as DejaVu). Instances cut from the variable fonts with `fontTools.varLib.instancer` (wght 500 / 700; 500 for body, 700 for bold). Files `lib/EpdFont/builtinFonts/bitter_12_{regular,bold,italic,bolditalic}.h` (≈22 KB bitmap per style), included in `builtinFonts/all.h`, `BITTER_12_FONT_ID` in `src/fontIds.h`, registered in `main.cpp` next to DejaVu. Origin: the SD catalogue already listed Bitter (`sd-fonts.yaml`); now it also works with no SD card.
- Font picker generalised: `InkOptimumSettings::BUILTIN_READER_FAMILY_COUNT = 2` (picker order DejaVu Sans, Bitter) plus `isBuiltinReaderFamily / builtinPickerIndex / builtinFamilyForPickerIndex / builtinFamilyName / builtinReaderFamilySelected()`; used in `SettingsList.h` (font family enum, size row, getter/setter), `FontSelectionActivity` (list, preview font id, selection, apply), `SdCardFontSystem` and the settings migration. The old legacy value `BITTER` now keeps working as the built-in Bitter instead of being migrated to the default. Built-in fonts have one size (12 pt), so the size row is hidden for them as for DejaVu.
- Themes, Settings entry: the Minimal theme's pop-up menu had no Settings item (only the bottom navigation had it) and two dispatchers treated `HomeMenuAction::Settings` as a no-op. Now Minimal's menu lists Library, Search (optional), Apps, Plugins, **Settings**, and both dispatchers call `onSettingsOpen()`. Checked by geometry for the other themes (Optimum grid, Classic, Dashboard, Lyra, Lyra 3 Covers, RoundedRaff with 7 rows, Carousel tile selector): the Settings row fits on the 800 px screen and is in the hit-test.
- Removed the settings "Weather on home screen" and "Library on home screen" (no longer influenced anything): list entries in `SettingsList.h`, the row in `WeatherSettingsActivity`, the i18n keys (generated). Fields `weatherOnHome` / `libraryOnHome` and the JSON key `onHome` of the weather API stay for compatibility with old files and the app.
- New `docs/THEMES_PROPOSAL.md`: measured theme code cost (≈66 KB, ≈1 % of the partition), study of popular e-ink UIs (Zen UI, SimpleUI, bookshelf-style UI for KOReader; "Metallio" not found), proposed 3 built-in themes, a parametric SD-card skin format (`/.inkoptimum/themes/*.json`, no code loaded from the card) and five new design variants. Proposal only; waiting for a decision.
- Not run on a device.

## 2026-12-10 (83) — Themes reduced to Optimum, Lyra (1/3 covers), Minimal, Carousel

- Decision taken with the user: shrink the theme list first (SD-card skins later), keep Carousel. Reason for postponing skins: Lyra/Base draw code reads their sizes from `constexpr` tables (≈36 + 38 places), so runtime numbers from a file would need that drawing code rewritten first (see `docs/THEMES_PROPOSAL.md`).
- The picker now offers Optimum, Minimal, Lyra and Lyra Carousel. New setting `lyraThreeCovers` ("Lyra: 3 covers", `STR_LYRA_THREE_COVERS`, English + Russian) replaces the "Lyra 3 Covers" theme entry; `InkOptimumSettings::effectiveUiTheme()` maps Lyra + the toggle to the unchanged `Lyra3CoversTheme`, used by `UITheme` and every theme check in `HomeActivity`.
- Migration of saved settings: `InkOptimumSettings::migrateRetiredUiTheme()` moves Classic, Dashboard and RoundedRaff to Lyra and Lyra 3 Covers to Lyra + `lyraThreeCovers=1`. JSON files: `JsonSettingsIO::loadSettings` re-reads the stored `uiTheme` (the generic loop rejects values no longer offered) and marks the file for resave; binary files: `loadFromFile` calls it after `loadFromBinaryFile`. Enum numbers are unchanged, so old files stay readable.
- Removed `src/components/themes/roundedraff/` (≈6.7 KB). `DashboardTheme` stays because the "Dashboard" sleep screen is drawn by it; `BaseTheme` stays as the base class of Lyra. Unknown themes now fall back to Lyra instead of Classic. Dead branches for the retired themes remain in `SettingsActivity` (compare against values that can no longer occur).
- Simulator smoke test: theme names `optimum`, `minimal`, `lyra`, `lyra-extended`, `lyra-carousel`; the old index 2 migrates through `migrateRetiredUiTheme()`. USER_GUIDE, README and test/README updated.
- Not run on a device.

## 2026-12-10 (84) — Optimum skins from the SD card, 3-covers switch on the Display screen, flash budget

- Fix of entry 83: the new "Lyra: 3 covers" switch was in the global settings list but not in the Display category, so it was not visible there. Added to `buildDisplaySettingsList` right after the theme row.
- New `lib/OptimumSkin` (pure, header-only): `Params` of the Optimum home grid (columns 1..3, column gap, row spacing, max cell height, corner radius, inner padding, selected border, icon size 0/24/32, label size small/normal/large), `sanitize()` clamping every field, `validName()`, and `cell()` (the grid geometry; the defaults reproduce the original 2-column layout, an odd or partly filled last row shares the row width). 9 host tests in `test/optimum_skin`.
- New `src/util/OptimumSkinStore`: `scan()` lists `/.inkoptimum/themes/*.json` (≤ 16, valid names only), `load()` reads a ≤ 2 KB file with ArduinoJson (missing keys keep the built-in value, then `sanitize`), `applyFromSettings()` sets `OptimumMetrics::skin()`; called from `UITheme::reload()` (boot and on leaving Settings). A missing card/file or broken JSON falls back to the built-in look.
- `OptimumTheme` draws and hit-tests the grid from `OptimumMetrics::skin()` instead of fixed constants (cell geometry, radius, padding, border, icon size, label font); `hitTest` and `drawButtonMenu` share `cellRect`, so touch and drawing stay aligned. Colours, fonts and all other screens are unchanged by a skin.
- Setting `optimumSkin` (file stem, ≤ 31 chars; JSON key `optimumSkin`, written only when set). Settings > Display shows "Optimum skin" (`STR_OPTIMUM_SKIN`, English + Russian) only when the Optimum theme is selected and at least one skin file exists.
- Samples and format in `docs/themes/` (`compact-3col`, `large-1col`, `flat`, README with ranges).
- Scope decision (with the user): skins for Optimum only. The Lyra/Base/Minimal/Carousel layouts read their sizes from compile-time tables in about 80 places (some in `constexpr` contexts), so skins for them would need that drawing code rewritten first and could not be checked on a device.
- `docs/FLASH_BUDGET.md`: ranked list of the largest flash consumers and what can realistically be saved. Nothing removed: the German hyphenation trie (201 KB) cannot move to the SD card because SD packs are loaded into RAM whole (ESP32-C3), web pages are already gzip-compressed.
- Flash cut at the owner's request (base support is English + Russian): the German hyphenation trie (`generated/hyph-de.trie.h`, 201 KB) is gone from `LanguageRegistry` (7 built-in languages left; a German pack on the SD card is still looked up through the "deu/ger → de" mapping), together with its evaluation test and word list. DejaVu Sans 12 pt (4 headers, ≈140 KB) is gone: Bitter is the only built-in reading font (`BUILTIN_READER_FAMILY_COUNT = 1`). Old settings that selected DejaVu (`fontFamily = TEST_FONTS`) are moved to Bitter by `migrateRetiredBuiltinFont()` (JSON and binary loads) and resaved; `TEST_FONTS_12_FONT_ID`, its registration in `main.cpp` and the picker entry were removed.
- Not run on a device.

## 2026-12-12 (85) — Companion stage 4 (organizer), hyphenation packs, weather dashboard, device reset, SD formatting

- Stage 4 of the companion API: `lib/Organizer` (notes, lists, date notes; per-object files under `/.organizer`, atomic writes, monotonic revisions stored in `meta.json` before the object file, 8-hex ids never reused, limits and `409` conflict handling), `src/util/OrganizerStorage`, ten signed routes in `CompanionV1Server` (`GET /organizer`, `GET /organizer/<c>`, `POST /organizer/<c>/put|delete`, bodies ≤ 8 KB), feature flag `organizer`. Three reader apps in Apps: Notes, Lists (done/total counter), Notes on dates (month grid, works without a clock). 18 native tests.
- Hyphenation: built-in tries are English and Russian only. French, Spanish, Italian, Polish, Swedish and German are SD packs (`/.inkopt/hyphenation/hyph-<tag>.trie`). `scripts/export_hyphenation_packs.py`, `scripts/build_hyphenation_release.py` (manifest with size and CRC32) and the release workflow publish them as release assets; Settings > Hyphenation packs (`HyphenationPackActivity`) downloads, updates and deletes them over HTTPS with size, CRC32 and header checks. Pack size limit raised to 256 KB for German (206 KB); boards without PSRAM only offer packs up to 64 KB (German needs the X4 Classic/Pro). Origin of the German trie: git history (`71ff1f7^`).
- Weather: dashboard page (compass with bearing, temperature and humidity, feels-like, large icon, pressure/visibility/cloud cover, seven 3-hour slots, sunrise/sunset and moon phase, four 48 h charts: pressure, temperature, humidity, rainfall) laid out for portrait and landscape; the Open-Meteo request now also fetches pressure, cloud cover, humidity, visibility (cache signature `v=2`). Pure helpers in `lib/Weather/WeatherDashboard.h`, tests extended.
- Device reset (`lib/ResetPlan`, `ResetDeviceFlow`): four levels, double confirmation for the last two, automatic restart. See `docs/RESET_AND_SD_FORMAT.md`.
- SD formatting: `SDCardManager::cardNeedsFormat/rawCardBytes/formatCard` for both drivers (SPI and SDMMC), `HalStorage` wrappers, `SdFormatActivity`, offered at boot when the card has no supported file system and in Settings.
- Strings in English and Russian for all of the above.
- Not run on a device; stage 4 not yet tested with the companion app.

## 2026-12-13 (86) — Web logo re-encoded

- `web/assets/logo.png` (web interface logo, served at `/logo.png`): 46 198 → 4 007 bytes by reducing to a 32-colour palette; compared side by side, no visible difference. All `src/network/html/*.generated.h` were regenerated by `scripts/build_web.py` because the asset version hash covers the logo.
- Flash after the change: x3x4 87.5 %, x4classic 86.7 %, x4pro 87.0 % (was 88.2 / 87.4 / 87.6). `docs/FLASH_BUDGET.md` updated. Not run on a device.

## 2026-12-13 (87) — Hyphenation packs streamed from the SD card

- `lib/Epub/Epub/hyphenation/PagedPatternSource.h` (new): reads a pack through an 8 × 512 B direct-mapped page cache. `SerializedHyphenationPatterns` gained an optional `PatternSource* source`; `LiangHyphenation.cpp` got a streamed node decoder (`decodeStreamedState`, streamed branch in `transition`) next to the unchanged in-memory one, so built-in English/Russian tries are untouched.
- `SdHyphenationPack.cpp`: own `.trie` packs larger than 32 KB (all of them on PSRAM boards: whole file) are no longer read into RAM. German (206 KB) now works on X3/X4 too, with a 4 KB cache. CPHY packs from other firmware are still loaded whole (their CRC covers the whole payload).
- Fixed a bug from entry 85: the hyphenator kept a reference to a `SerializedHyphenationPatterns` that lived in a local `Loaded` and was moved into the cache, so the reference dangled after `find()` returned. The descriptor is now heap-allocated and stable.
- `HyphenationPackActivity`: the "Needs a board with PSRAM" restriction is gone (`STR_HYPH_NO_MEMORY` removed); the cache is dropped when the screen opens and before a pack is deleted or replaced, so no open file is overwritten.
- Tests: `HyphenationStreaming.*` compares the streamed result with the in-memory one for 25 000 words (fr, es, it, pl, sv) and for German words on the real shipped packs; all equal. Cost: about 11 page reads per word (German compounds up to ~60), i.e. a few ms to tens of ms per hyphenated word on the card. Not measured on a device.


## (88) BookOrbit: reference repositories and sync plan

* Registered `bookorbit/bookorbit` (`000ee3a`) and `agosez/CrossInk-Bookorbit` (`762246f`, MIT fork of CrossInk with a working
  BookOrbit client) in `docs/UPSTREAM_SYNC.md` and `docs/FEATURE_MATRIX.md`.
* New `docs/BOOKORBIT_SYNC.md`: the server's KOReader-compatible API (progress, match-check, page-stats, sweeps, highlight and
  bookmark exchange with ack), what InkOptimum already covers (progress through a KOReader profile with the optional extra header),
  the gaps (per-page statistics queue, stable keys and xpointers for highlights and bookmarks, exchange client) with the fork's
  solution for each, the licence caveat (BookOrbit is AGPL-3.0 plus additional terms: no copying of server code or DTO files, no use
  of the name as branding; the client code is ported from the MIT fork with its notices kept) and a staged plan A–D.
* No firmware code changed in this entry. Nothing was tested against a live BookOrbit server or on a device.

## (89) BookOrbit stage A: server detection and forced content-hash matching

* `lib/SyncProfile/SyncProfile.h`: `isBookOrbitUrl()` (URL path ends with `/api/v1/koreader`); test `SyncProfile.BookOrbitUrl`.
* `lib/KOReaderSync/KOReaderCredentialStore`: `usesBookOrbitServer()` and `getEffectiveMatchMethod()` (Binary on BookOrbit,
  otherwise the stored choice).
* `KOReaderSyncActivity`, `EpubReaderActivity` (sync on sleep) and `KOReaderSettingsActivity` use the effective method.
* `docs/BOOKORBIT_SYNC.md` section 6 documents the setup recipe. Idea and wire facts: BookOrbit's KOReader API and the
  agosez/CrossInk-Bookorbit client (MIT); no code copied. Not tested against a live server or on a device.

## (90) BookOrbit stage B: per-page reading statistics

* New `lib/BookOrbitStats` (pure): queue file format, limits, `deviceTime` formatting and the `page-stats` and `sweeps` request
  bodies; test `BookOrbitStatsTest` (9 cases, including exact JSON and the 2000-event cap).
* New `src/util/BookOrbitStatsStore` (SD queue per book under `/.inkopt/bookorbit/`), `lib/KOReaderSync/BookOrbitSync` (upload and
  sweep over `SecureHttpClient`, TLS trust applied like the other sync code).
* `EpubReaderActivity`: `noteBookOrbitPage` / `flushBookOrbitEvents` hook the existing page-dwell accounting; flushed every 64
  events and when the reader closes. `KOReaderSyncActivity::runExtendedSyncBestEffort` and `SleepSync` upload for BookOrbit.
* Idea and wire facts from BookOrbit's KOReader plugin API and the agosez/CrossInk-Bookorbit client (MIT); no code copied, the
  per-page queue is a different design (basis-point positions, trusted-clock-only recording).
* Not tested against a live server or on a device.

## (91) BookOrbit stage C1: two-way bookmark sync

* New `lib/BookOrbitBookmarks` (pure): md5, identity key `md5("<datetime>|<pos>")`, sidecar file `BOB2`, `bookmarks/exchange` and
  `exchange-ack` bodies, reply parsing; test `BookOrbitBookmarksTest` (12 cases, md5 vectors, exact JSON, caps, torn files).
* New `lib/KOReaderSync/BookOrbitBookmarkSync` (device side) hooked into `KOReaderSyncActivity::runExtendedSyncBestEffort`.
* `BookOrbitSync` gained `Session` (one shared TLS connection, credentials and the profile's extra header, which stage B had
  forgotten to send), `deviceId()` and `trustedNow()`; `syncStats` takes a session.
* Conservative semantics: the key list is never sent as complete, so nothing is deleted on the server because of this device.
* Wire facts from BookOrbit's plugin API and the agosez/CrossInk-Bookorbit client (MIT); no code copied. Highlights are not part
  of this step. Not tested against a live server or on a device.

## (92) inkemu: conformance measurement and XtApp contract fixes

* Looked at ermakov-oleg/inkemu (MIT, an emulator and test suite for the stock Licorice Lua host, API 2.33.2). Not merged; it is
  an oracle. New native tool `test/xtapp_conformance` runs its 255 checks through `lib/XtApp` (supports `wait/tap/key/answer`
  steps; checks that need pixels, network fixtures, helper files or `observe` are skipped).
* First measurement: 38 ok / 109 differ / 108 skipped. After the fixes below: 101 / 46 / 108.
* `lib/XtApp`: `ctx.storage` and `ctx.files` now have separate name rules and the contract limits (262144 bytes per call, 512 files,
  `limit_exceeded`), `files:append`, `files:read(name, offset, len)`, `{name,size}` list items, `remove` of an absent file is true;
  `ctx.hash` md5/crc32/hmac_sha256 (new `md5`, `crc32`, `hmacSha256` in `XtAppUtil`); base64 url alphabet and unpadded decode,
  `url:query`, strict `url:decode`, `random:bytes` 1-1024, 1 MiB input limits; clock `revision`/`offset_minutes`/`date_sep`;
  `ctx:invalidate`/`defer_full_refresh` argument checks, `ctx.system:act`, `ctx.perf:info` (a Lua prelude stub that hid it was removed);
  `g:polygon`/`g:polyline` point checks, UTF-8/RTL/length checks on text, `g:pattern`; `ctx.fonts:size` checks; `ctx.net:request`
  validation (upper-case methods, timeout 1000-60000, header rules, body rules, URL length, `save`) and `keep_wifi` range.
* Behaviour change: apps that relied on our earlier leniency (lower-case HTTP methods, capitals in `ctx.storage` names, writes over
  256 KiB, 2-point polygons) now get the stock firmware's error codes. `test/xtapp` updated (net test) and extended
  (storage/files/encoding/hash cases, hash vectors).
* Not done: `ctx.ui` (0 of 16 checks), text layout and metrics, per-frame command cap. Details: docs/INKEMU_COMPAT.md.
* Nothing was run on a device.

## 93. BookOrbit bookmark positions fixed; references refreshed (2026-12-22)

**Bug in entry 91.** `BookOrbitBookmarkSync` took the page count from a `Section` that was never loaded, so it was 0.
Bookmarks went to the server pointing at the start of their chapter (or at their paragraph when the chapter position
could not be resolved), and bookmarks created on the web arrived at the chapter start. Both directions now map the
position as a fraction of the chapter. Not testable natively and not tried on a device or a server.

Bookmarks already uploaded by the older build keep the wrong position on the server. To redo them: delete them in the
BookOrbit web interface, then delete `/.inkopt/bookorbit/*.bmk` on the card, then sync. In that order: with the `.bmk`
file gone, the web deletions are not applied to the bookmarks on the reader.

**Still present:** `CrossPointExtendedSync` (CrossPoint server bookmarks) reads the page count the same way. It is not
changed here, because a bookmark's identifier there is the hash of its position, and changing the position would
duplicate already synced bookmarks.

**From crosspoint:** Wi-Fi scan retry (#4752); kerning applied once in the font converters (`68c22f1`).
Full list of repositories and candidates: docs/UPSTREAM_SYNC.md, addendum 2026-12-22.

## 94. BookOrbit highlights, both ways (2026-12-23)

`lib/BookOrbitHighlights` (new): text-to-xpointer resolver ported from agosez/CrossInk-Bookorbit
(`HighlightPositionResolver`, `XPathBuildCommon.h`, MIT, notice kept in `HighlightResolver.h`), streaming reply reader,
identity sidecar, request bodies and placement of a highlight on a page. 11 native tests in `test/bookorbit_highlights`.
`lib/KOReaderSync/BookOrbitHighlightSync` runs the exchange; shared sidecar and capability helpers moved to
`BookOrbitSync`, which also got a streamed POST.

Clippings received from the server have no word positions (`Clipping::unplaced`): the reader finds them on the page by
text, the clipping list shows a percentage and jumps by share of the chapter. The clippings file format is unchanged.
Details and limits: docs/BOOKORBIT_SYNC.md, section 9. Not tried on a device or a server.

## 95. ctx.ui for mini-apps (2026-12-23)

`ctx.ui` is the Lua library of inkemu (github.com/ermakov-oleg/inkemu, `crates/inkcore/src/ctx/inkui`, MIT, licence in
`lib/XtApp/ui/LICENSE`), embedded by `scripts/embed_xtapp_ui.py` into `lib/XtApp/XtAppUiLib.generated.h`. It is compiled
when an app first touches `ctx.ui`, in an environment of its own. Added for it: `font:layout`, `bold` in `font:measure`;
`g:text_box` now shares the wrap of `font:layout` (a word wider than the box is split, `line_gap` works).

Memory: about 217 KB of Lua heap on a 64-bit host, an estimated 140 KB on the chip. So it is offered only on boards with
PSRAM (X4 Classic, X4 Pro), where the whole mini-app heap now lives in PSRAM (512 KB to 2 MB). On X3/X4
`ctx.capabilities.ui` is false and `ctx.ui` is nil.

inkemu checks: all sections 101 ok / 46 differ before, 135 / 31 now (the runner now also provides helper files); section
16 (`ctx.ui`) 30 of the 34 that run. Not tried on a device.

## 96. Bookmark deletion to BookOrbit (opt-in) and one IPA fallback size, 2026-12-24

Source: the two items left open after entries 91 and 94; the BookOrbit plugin API (`keys`, `keysComplete`,
`sidecarState`), no server code used.

- New switch "Delete bookmarks on server", off by default (`KOReaderCredentialStore`, settings screen, en/ru).
- `BookmarkStore` logs the user's deletions per book; `BookOrbitBookmarkSync` sends a complete key list only when there
  is something to delete. Sync-applied removals are not logged. Details: `BOOKORBIT_SYNC.md` section 8.
- Sidecar format `BOB3` adds a "complete" flag; `BOB2` files are read and exchanged once as `new`. An older firmware
  skips bookmark sync for a `BOB3` file instead of overwriting it.
- Records of uploaded bookmarks are now kept when the bookmark is missing (absence is not a deletion).
- `inter_12_ipa_fallback` removed; SD reading fonts take missing phonetic glyphs from the 14 pt fallback, so at small
  reading sizes these glyphs look larger than before.
- Native tests only; not tried on a device or a server.

## 97. CrossPoint sync: bookmarks no longer go to the start of the chapter, 2026-12-24

Source: the defect noted while fixing the same thing for BookOrbit (entry 93). `lib/KOReaderSync`.

- Outside the reader no chapter is laid out, so both directions saw a page count of 0 or 1: uploaded bookmarks pointed at
  the chapter start (with equal ids inside one chapter), downloaded ones landed there.
- Positions are now mapped as a fraction of the chapter.
- The server identity of a bookmark (id and xpointer) is stored per place in the sync state file (`bookmark_places`,
  `BookmarkPlaces.h`) and reused; a bookmark received from the server keeps the server's id.
- Migration needs no step: on the next sync the old chapter-start ids are no longer among the current ones, so they are
  deleted on the server and the corrected ones are uploaded. Other devices on the same server follow.
- Not repaired: bookmarks that earlier builds downloaded to a chapter start stay where they are on this device.
- Native tests only (identity table); the sync itself was not run against a server.

## 98. BookOrbit: highlight colour and note shown on the reader, live check, 2026-12-24

Source: user request. `lib/BookOrbitHighlights`, `lib/KOReaderSync`, `src/ClippingStore`, `src/activities/reader`.

- The colour and note that the server sends with a highlight are kept in `/.inkopt/clipping_notes/<store name>`
  (`ClippingNotes`, format CLN1; 1 KB per note, 24 KB per book). The highlight store format is unchanged.
- Highlight list: colour name before the chapter, a "Note: ..." line for entries with a note. Such an entry opens a new
  screen with the quote and the note (paging; Confirm or tap goes to the place, Back returns to the list).
- Notes follow web edits, are pruned with their highlights, and are written before the server is acknowledged.
- Limit: highlights synced by an earlier build get their note only after it is edited on the web. Notes cannot be
  written or edited on the reader.
- New `test/bookorbit_live`: our protocol libraries against a real BookOrbit server (not part of ctest). Run on
  2026-12-24 against a locally built server: 34 of 34 checks passed. Device code (storage, Wi-Fi, TLS, UI) is not covered.

## 99. Remaining unlocked drawing from result handlers (possible hangs), 2026-12-25

Source: audit after the earlier shelf hang fix (the user reported hangs). `src/activities`.

- Toasts in Recent Books (list and grid), File Browser, Shelves and Home search, and the Library "scanning" message,
  drew and refreshed the display without `RenderLock` while the render task could be drawing. All now take the lock.
- Found by reading the code; the hang was not reproduced here (no device).

## 100. Code audit and upstream review, 2026-12-25

Documents only: `docs/AUDIT_2026-12-25.md`, `docs/UPSTREAM_REVIEW_2026-12-25.md`, `docs/UPSTREAM_SYNC.md`.
No code changed by this entry.

## 101. Audit fixes S1, S3, S4, R2, R3, 2026-12-25

Source: docs/AUDIT_2026-12-25.md; R2 from crosspoint-reader `d1039de`.

- Web settings no longer return the KOReader password (field marked obfuscated; an empty value on save keeps it).
- With a web password set, the WebSocket upload needs a token from `GET /api/ws-token` (`AUTH:<token>`); the Files and
  EpubKit pages send it. Third-party clients that upload over WebSocket without it are refused. Without a web password
  nothing changes.
- WebSocket upload writes `<name>.upl` and renames it when complete; a broken transfer keeps the old file.
- JPEG upscaling: the unchecked interior range now uses the sampler's scale; no reads past the decoded block.
- Bookmarks are written to a temporary file and renamed; an interrupted save keeps the previous version (`.old` is
  restored on opening the book).
- Not tried on a device or in a browser against the device.

## 102. Hotspot password, firmware signing in CI, native tests in CI, 2026-12-26
- Source: audit items S2, S6, R5 (docs/AUDIT_2026-12-25.md).
- File Transfer hotspot now has a password: 8 random characters kept in `/.inkopt/ap_password.txt` (protected from web
  access, removed by the accounts reset), shown on screen and inside the Wi-Fi QR code. On by default; Settings >
  System > Device > hotspot password turns it off.
- `release.yml` signs the images when the public key in `FirmwareSigningKey.h` is not zero (secret
  `INKOPT_SIGNING_KEY`); `c-cpp.yml` got the `native-tests` job. Neither has run on GitHub.

## 103. Safe writes and cross-site requests, 2026-12-26
- Source: audit items R4, S5.
- `lib/FileReplace/SafeWrite.h` (temporary file, rename, `.old` recovery) for reading statistics, TXT/XTC and shared
  book positions, KOReader profiles and credentials.
- The web server refuses changing requests and WebSocket handshakes whose `Origin` is another site. Clients without
  `Origin` (WebDAV, Calibre) are not affected. DNS rebinding is not covered.

## 104. Plugins: parity with CrossPoint, 2026-12-26
- Source: crosspoint-reader commits b4d9458 (uninstall), dbb8d11 (installed version), 428ce8c (web jump list),
  d2b62a0 (error reason), 861683c and d5d0bea (list requirements and mapping), 9ba67ea (connect before headers),
  f97dfce (bounded sleep delivery), 09fedb9 (Library refresh). Rewritten for our code, not copied.
- Also: event subscriptions are re-read when the plugin list opens and after install/uninstall (was boot only);
  the Library now rescans after any book file change (web upload, WebDAV, OPDS, plugins), not only for changes in the
  card root.
- Not ported: KOReader sync button delivering plugin events without a sync server (0f4f82e); touch long-press for
  uninstall.
- Not tried on a device or against a real plugin hub.

## 105. SD font download: GitHub sources and streaming catalogue (2026-12-26)

Problem: the catalogue pointed only at S3 buckets (ours was never filled; neither bucket answered from the build
environment), and the whole `fonts.json` was parsed at once.

- Device sources, in order: InkOptimum GitHub release `sd-fonts-m1-b4`, the public CrossPoint catalogue
  (crosspoint-reader/crosspoint-fonts, same manifest version 1 and `.cpfont` version 4), the two S3 buckets.
- `lib/FontManifest` reads one family at a time (approach of CrossPoint's `FontManifestReader`, MIT), with tests;
  also checked against the real CrossPoint manifest on the host (67 families).
- Families for scripts we cannot shape are hidden; Cyrillic families first with the Russian interface; the list is
  cut rather than crashing on low memory.
- The SD font is released under `RenderLock` before the download screen starts Wi-Fi.
- `release-fonts.yml` publishes to GitHub Releases (`--latest=false`), no AWS. `docs/FONTS_HOSTING.md` rewritten.
- The web page still uses the S3 addresses (GitHub has no CORS header for release assets).

## 106. Web font catalogue through the reader (2026-12-27)

The web page could read only the S3 buckets. Now the reader downloads for it (`src/network/WebFontCatalog.cpp`):
manifest and files from the GitHub sources, URL built only from built-in addresses, size + CRC32 + header checked,
written to a side file first. Without internet (hotspot) the old browser path remains. `assetUrl` and the CRC helper
are now shared by the device screen and the web server.

## 107. Power-safe settings files and stale EPUB cache (2026-12-27)

- Settings, state, recent books, Wi-Fi networks and OPDS servers were rewritten in place; they now go through
  `lib/FileReplace/SafeWrite.h` (side file, then rename) and are recovered before reading. Idea: papyrix `1c6d750`.
- Device reset also removes the `.old`/`.tmp` side files, so a reset file cannot come back.
- EPUB cache remembers the book's size (`source_size.txt`); if another file was copied over it, the index, pages,
  CSS and covers are rebuilt, while position, statistics and reader settings stay. Idea: crosspoint `e652cc2`
  (not its renamed cache folders, which would orphan existing reading positions).

## 108. Аудит и сверка проектов, 2026-12-27

- Только документы, код прошивки не менялся: `docs/AUDIT_2026-12-27.md`, `docs/UPSTREAM_REVIEW_2026-12-27.md`,
  запись в `docs/UPSTREAM_SYNC.md`.
- PapyriX исключён из дальнейшей сверки из-за смены лицензии на MITNC-1.0 (2026-12-20); локальная копия удалена.

## 109. Исправления по аудиту 2026-12-27 и снимок PapyriX (2026-12-28)

Мини-приложения (A1–A3):
- `load` принимает только текст, байткод отклоняется; `__gc` в метатаблицах запрещён.
- Превышение лимита инструкций больше не перехватывается `pcall`/`xpcall`.
- Ограничены поиск по шаблону, `string.rep` пустой строки и `table.move` (`lib/Lua`). 5 новых тестов.

Данные (B1–B8):
- Переименование и перенос (на устройстве, в вебе, WebDAV, в «Read») переносят кэш с позицией, закладки,
  выделения, заметки, недавние и полки: `src/util/BookMoveUtils`. Целые папки тоже.
- Выделения, заметки, очередь статистики BookOrbit и словарь пишутся через `SafeWrite`; шрифт из веба через
  `FileReplace`. Новый файл под существующим именем в другом регистре сохраняет старое написание.
- Переименование на FAT/exFAT при отключении питания: патчи SdFat 0001-0012 и тесты из witchhunt-reader
  (`723ed7f7`, `1152e4ba`, MIT); удаление папки сначала пробует `rmdir`. Локальную копию SdFat, пропатченную
  прежним набором, нужно удалить (`.pio/libdeps/<env>/SdFat`).

Веб (C1–C2): имена файлов и картинок EPUB не выполняются как код; журнал принимает только разрешённую разметку.

Стабильность (D1–D3):
- `releaseLoadedFont` вызывается под `RenderLock` (новый режим `IfNotHeld`).
- Якоря: `id` внутри абзаца получает страницу своего слова, несколько `id` подряд не вытесняют друг друга,
  якоря в таблицах идут вместе с ячейками. Идея: crosspoint `2ef913b`. Версия кэша глав 86: главы перестроятся.
- Списки CSS освобождаются после открытия книги; процент в строке состояния без `%.0f`.

PapyriX: изучен только снимок `28f6600` под MIT, отчёт `docs/PAPYRIX_STUDY.md`; код из него не переносился.

Проверка: 1288 нативных тестов без ошибок (2 пропущены), три сборки; на устройстве не проверялось.

## 110. Корзина, атрибут hidden, защита статистики, проверка свободного места; исправление записи 109, 2026-12-28

- **Корзина** (идея из PapyriX, снимок под MIT 28f6600; код написан заново). Удаление книги или папки с устройства, из веб-интерфейса и по WebDAV (только файлы) переносит объект в `/trash` с сохранением пути. Позиция, закладки и выделения переезжают вместе с книгой; членство в полках не восстанавливается. «Восстановить» есть в меню объекта внутри `/trash`. Удаление внутри корзины или самой папки `/trash` окончательное. Настройка «Корзина» в «Система» включена по умолчанию. Библиотека и поиск корзину пропускают. Файлы: `src/util/RecycleBin*.{h,cpp}`, тесты `test/recycle_bin`.
- **Атрибут `hidden`** в EPUB: такой элемент не показывается; сноски (`aside`, `epub:type`/`role` с note) остаются доступными. `lib/Epub/Epub/parsers/HiddenAttribute.h`, `SECTION_FILE_VERSION` 87, тесты `test/hidden_attribute`.
- **Статистика книги**: файл более новой версии не перезаписывается.
- **Свободное место**: если на карте меньше 8 МБ, ещё не подготовленная EPUB/FB2/MD/DOCX-книга не открывается, показывается «Недостаточно места на SD-карте».
- **Исправление записи 109**: защита удаления папок при обрыве питания (witchhunt 1152e4ba) была внесена в `lib/hardware/SDCardManager`, который не компилируется. Теперь она в `freeink-sdk/libs/hardware/SDCardManager` (он и подключён в `platformio.ini`), неиспользуемая копия возвращена в прежний вид. SdFat-патчи из записи 109 применялись верно.
- На устройстве не проверялось.

## 111. Корзина: возврат на полки и очистка из меню, 2026-12-29

- **Полки.** При удалении в корзину прошивка записывает, на каких полках была книга (`/.crosspoint/trash_shelves.txt`), и возвращает её туда при восстановлении или при переносе из `/trash` через веб-интерфейс. Удалённые к тому времени полки пропускаются. Для книг, удалённых прошивкой из записи 110, записей нет, на полки они не вернутся. Логика: `lib/Shelves/TrashShelves.*`, тесты `test/shelves/TrashShelvesTest.cpp`.
- **Очистить корзину.** Пункт в меню папки `trash` и объектов внутри неё (долгое нажатие) и в «Настройки → Система», с подтверждением. Удаляются файлы, их кэши, позиции и закладки; выделения сохраняются, как при обычном удалении. `src/activities/util/EmptyTrashFlow.*`, `RecycleBin::empty()`.
- **Длинные имена.** `SDCardManager::removeDir` читал имя в буфер 128 байт: файл с длинным русским именем (от 64 букв) обрывал удаление папки. Буфер теперь 766 байт (`freeink-sdk`).
- На устройстве не проверялось.

## 112. Приём файлов через LocalSend, 2026-12-29

- **Что.** «Передача файлов → LocalSend»: читалка в той же Wi-Fi сети видна приложению LocalSend как «InkOptimum». Каждая передача подтверждается на читалке (показаны отправитель, число файлов и размер; ожидание 45 с). Файлы сохраняются в `/Received` под свободным именем через временный файл; «Назад» прерывает приём; не принимается передача, после которой на карте осталось бы меньше 8 МБ.
- **Ограничения.** Только HTTP: в LocalSend надо выключить «Шифрование». Не более 16 файлов за передачу и 256 МБ на файл; остальные отправитель покажет пропущенными. Только приём, без точки доступа читалки, без PIN.
- **Откуда.** `lib/Localsend` и `test/localsend` перенесены из `bigbag/papyrix-reader` 28f6600 (снимок под MIT, Copyright (c) 2026 Pavel Liashkov, заголовки сохранены); `deviceModel` заменён, раннер тестов переведён на gtest. Экран и сетевая часть (`src/activities/network/LocalSendActivity.*`), подтверждение и проверка места написаны заново. Протокол: https://github.com/localsend/protocol
- На устройстве и с приложением LocalSend не проверялось.

## 113. Сверка репозиториев и доработка корзины и LocalSend, 2026-12-30

- **Сноски и ссылки при переносах** (по crosspoint #4999, своя реализация): разделённое переносом слово считалось за два, и сноска могла попасть на предыдущую страницу. Заодно слово, разделённое для строки, которую не взяли (обтекание буквицы), снова склеивается и не остаётся с дефисом в середине строки. Книги один раз перестраиваются (`SECTION_FILE_VERSION` 88).
- **SD-карта** (freeink-sdk 14aa4c4, 0a8c8a1, 742b44b): после сбоя питания остаётся новый сохранённый файл, а не старый `.bak`; повтор инициализации на платах с отключаемым питанием карты; SPI на X3 20 МГц вместо 40.
- **Хост-тесты SDCardManager** снова собираются (заглушки для форматирования).
- **Веб:** длинное русское имя при скачивании больше не превращается в `download` (witchhunt d759ff37); ошибка записи на закрытии файла при загрузке теперь сообщается, а не считается успехом.
- **Сборка** (crosspoint #4959, #4995): `-fno-ipa-sra` уменьшает прошивку; в BLE-сборке второй пульт больше не стирает ключи первого.
- **Корзина:** восстановление папки, чьё место занято одноимённой, переносит содержимое внутрь неё, а не создаёт «Books (2)»; опустевшие папки-пути в `/trash` удаляются.
- **LocalSend:** отключён сон Wi-Fi (иначе теряются пакеты обнаружения); сообщение, если отправитель не выключил шифрование; при более чем 16 файлах видно, сколько будет принято.
- Флеш: X3/X4 86,8 % (было 88,9 %), X4 Classic 87,3 %, X4 Pro 87,5 %. Нативные тесты (1303, 2 пропущены) и хост-тесты SDCardManager пройдены; на устройстве не проверялось.

## 114. Отложенные исправления из witchhunt-reader, 2026-12-30

- **Закладки** (по 6a71a947): повреждённый или созданный более новой версией файл закладок переименовывается в `….unread1`…`3`, а не затирается следующим сохранением.
- **Обратные слэши** (по 3f594d2e, 431adeb0): книги, собранные некоторыми программами Windows, с `\` в именах внутри ZIP или в ссылках на картинки открываются как обычные.
- **KOReader-синхронизация** (по d9c04b11): ответ без процента больше не считается позицией 0 %, и «Синхронизация» не затирает её своей.
- Тесты на компьютере (1305, 2 пропущены) пройдены; закладки и синхронизация тестами не покрыты целиком, на устройстве не проверялось.

## 115. Остаток отложенных исправлений и найденная по пути ошибка ZipFile, 2026-12-30

Группа исправлений из witchhunt-reader проверена на нашем коде.

| Что | Откуда | Изменение |
|---|---|---|
| Выросшая папка на карте: запись каталога не портит первый сектор, поиск файлов не замедляется | witchhunt 28fee1a5 | `scripts/sdfat_patches/0005-zero-new-folder-cluster-fat.patch`, `scripts/patch_sdfat.py`, тест в `test/sdfat_folder_cluster/` |
| Очередь событий плагинов не стирается при нехватке памяти или ошибке чтения | witchhunt 9e32c93d (идея) | `src/util/PluginEventBus.cpp` |
| Так же безопасно пишутся: отметка отправки сессий чтения, снимок синхронизации перед сном, журнал удалённых закладок, настройки погоды | наш аудит | `ReadingSessionLog.cpp`, `SleepSync.cpp`, `BookmarkStore.cpp`, `WeatherService.cpp` |
| Файлы внутри EPUB, записанные с %-кодами (`my%20picture.jpg`), находятся | witchhunt 8bbe8f2c (идея, код наш) | `lib/ZipFile/`, тест в `test/zip_file/` |
| `ZipFile` хранил ссылку на строку пути; LCP и веб-плагины передавали временную строку | найдено при написании теста | `lib/ZipFile/ZipFile.h` |

Не относятся к нам: быстрые повторные листания при предварительной отрисовке (29e42cf4), копия шрифта во флеш (ed52d618),
отказ выделения блока текста (3eef5d71, проверка уже есть), «книга дочитана» на непостроенной главе (648bd4c1,
eeda7c94: у нас глава строится заново).

**Если прошивка собирается локально:** удалить старые копии `.pio/libdeps/<env>/SdFat`, иначе новый патч не применится.

Проверено: нативные тесты (1307, два пропущены), сборка трёх прошивок. На устройстве не проверялось.

## 116. Режим USB и удержание кнопки на клавиатуре, 2026-12-30

| Что | Откуда | Изменение |
|---|---|---|
| Выход из режима USB: окно загрузки рисуется под блокировкой отрисовки | witchhunt f9e83954 | `src/main.cpp` |
| Клавиатура: в режиме курсора удержание «Выбор» больше не вводит знак и не стирает весь текст | witchhunt fa0a0c7d | `src/activities/util/KeyboardEntryActivity.cpp` |

Заодно проверены остальные классы, которые хранят ссылку на чужую строку (как `ZipFile` до записи 115): временных строк им
нигде не передают. Проверено: сборка трёх прошивок. На устройстве не проверялось.

## 117. Проверка разбора книг фаззером и ложная обложка, 2027-01-01

Фаззер с покрытием кода (libFuzzer с AddressSanitizer и UBSan) прогнал испорченные файлы через разбор FB2 и метаданных
библиотеки, XTC, ZIP, стилей CSS и их кэша, `container.xml`, OPF, NCX и NAV. Найдена одна ошибка, в разборе OPF:

| Что | Откуда | Изменение |
|---|---|---|
| Файл без `id` в манифесте принимался за обложку, если книга обложку не объявляет | наша проверка | `lib/Epub/Epub/parsers/ContentOpfParser.cpp` |

Не проверялись: разбор самих глав EPUB, картинки, MOBI, PDF, DOCX. На устройстве не проверялось.

## 118. Проверка разбора глав EPUB фаззером: падение на тексте в таблице, 2027-01-01

Фаззер с AddressSanitizer и UBSan прогнал испорченные главы через разбор XHTML и CSS (`ChapterHtmlSlimParser`),
вёрстку строк и переносы, запись, чтение и отрисовку страниц. Экран, карта и декодеры картинок заменены заглушками;
обвязка лежит вне репозитория.

| Что | Откуда | Изменение |
|---|---|---|
| Текст прямо внутри `<table>` или `<tr>`, вне ячеек (`</tr>заметка<td>`), приводил к обращению по пустому указателю на следующем теге | наша проверка | `lib/Epub/Epub/parsers/ChapterHtmlSlimParser.cpp`: для такого текста открывается абзац, он выводится рядом с таблицей |
| Из повреждённого кэша страницы в `bool` мог прочитаться любой байт | наша проверка | `lib/Serialization/Serialization.h`: `tryReadPod` и `readPod` записывают в `bool` только 0 или 1 |

После исправлений около 1,4 млн прогонов (главы до 8 КБ) без находок, 1307 нативных тестов прошли. Отдельного
регрессионного теста на таблицу нет: у разбора глав нет тестовой цели в наборе. Не проверялись картинки, MOBI, PDF,
DOCX. На устройстве не проверялось.

## 119. Проверка остальных форматов и картинок фаззером: переполнение в прогрессивном JPEG, 2027-01-02

Фаззер с AddressSanitizer и UBSan прогнал испорченные файлы через MOBI, DOCX, RTF, HTML, Markdown, GIF, свой декодер
прогрессивного JPEG и преобразование PNG в BMP. Обвязки лежат вне репозитория. Найдена одна ошибка:

| Что | Откуда | Изменение |
|---|---|---|
| JPEG со вторым заголовком кадра других размеров писал за пределы буферов, выделенных по первому (порча памяти) | наша проверка | `lib/ProgressiveJpegDecoder/ProgressiveJpegDecoder.cpp`: второй заголовок кадра отклоняется |

Прогоны без находок: MOBI 170 тыс., DOCX 970 тыс., RTF 200 тыс., HTML 160 тыс., Markdown 2,5 млн, GIF 25 млн, PNG
440 тыс., прогрессивный JPEG после исправления 1,4 млн. Отдельного регрессионного теста нет: у декодера нет тестовой
цели в наборе. Сторонние декодеры (JPEGDEC, PNGdec) не проверялись. На устройстве не проверялось.
