# Flash budget (x3x4-release, 2026-12-10)

Update: the German hyphenation trie (201 KB) and the built-in DejaVu Sans family (≈140 KB) were removed at the owner's request: base support is English + Russian, Bitter is the only built-in reading font. French, Spanish, Italian, Polish, Swedish and German are now downloadable SD packs (German needs a board with PSRAM). Flash after that: 87.0–87.8 %. The table below is the measurement taken before that.

App partition 6 553 600 bytes; used ≈ 93.9 % after Bitter. Largest objects (size in the final ELF):

| Object | Size | Can it move or shrink? |
|---|---|---|
| `de_trie_data` (German hyphenation) | 201 KB | Not to the SD card on ESP32-C3: SD packs are read into RAM whole (`HyphenationPack::kMaxFileSize` = 160 KB), the C3 has no room for 200 KB. Would need streaming trie access first. |
| `FilesPageHtml` | 89 KB | Already gzip-compressed (`Content-Encoding: gzip`). |
| Inter 14 / 12 / 11 / 10 / 8 bitmaps and kern matrices | ≈ 420 KB together | UI fonts, all sizes in use (`applyUiTextSize` steps up one size). |
| `inter_14_ipa_fallback` | ≈ 75 KB | Phonetics fallback for SD reading fonts. The 12 pt copy was removed on 2026-12-24; SD fonts of every size now borrow from the 14 pt one. |
| DejaVu Sans 12 + Bitter 12 (8 files) | ≈ 250 KB | Built-in reading fonts for use without an SD card; removing one family frees ≈ 100 KB. |
| `LogoPng` | 4 KB | Web-page logo, re-encoded to 32 colours (was 45 KB), visually identical. |
| `ru_trie_data`, `en_trie_data`, `sv_trie_data` | 32 + 26 + 23 KB | Built-in languages. |
| `STRINGS_RU_DATA` / `STRINGS_EN_DATA` | 36 + 18 KB | UI strings. |
| Theme code (all themes) | ≈ 60 KB | Already reduced (RoundedRaff removed, ≈ 7 KB). |

Realistic options, cheapest first:
1. ~~Re-encode `LogoPng`~~ done: 46 KB → 4 KB.
2. ~~Use one IPA fallback size~~: done (14 pt kept).
3. Stream the German trie from the SD card (new reader, no RAM copy): 200 KB, a task of its own.
4. Choose one of the two built-in reading fonts (DejaVu or Bitter): ≈ 100 KB.

Nothing was removed in this round; the numbers are from the ELF symbol table (`nm -S`).
