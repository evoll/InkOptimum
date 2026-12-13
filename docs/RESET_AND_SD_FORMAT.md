# Device reset and SD-card formatting

Both live in Settings > System. Nothing here was run on a device yet.

## About the stock firmware

The reset behaviour of the official Xteink firmware could not be inspected (no source or documentation reachable), so this is
designed from InkOptimum's own inventory of what it stores, not copied from the stock firmware.

## Reset device (`reset_flow`, `lib/ResetPlan`)

Four levels, each includes the previous one. Pick a level, confirm; the last two ask a second time. The device then removes
the files, shows the count, and restarts by itself after 2.5 s (so no in-memory copy is written back).

| Level | Removes |
|---|---|
| Settings | `inkopt-settings.json`, `settings.*`, PIN, button map, language, weather setup, diagnostics config |
| + networks and accounts | Wi-Fi, OPDS, KOReader/kosync, LCP/DRM keys, TLS pins, custom CA, companion pairings, plugin hub URL |
| + reading data | recent books, positions, bookmarks, clippings, statistics, synced stats, library index, carousel cache, shelves (`/.crosspoint`), organizer (`/.organizer`) |
| Everything | all of `/.inkopt` (caches, plugins, hyphenation and language packs, fonts), `/.inkoptimum` (skins), `/.inkopt-stats-backup` |

Never touched: books and every folder outside the dot-folders above. NVS is not erased as a whole: the device secret there
ciphers cached data, and the hardware calibration is costly to redo. The list is one table (`lib/ResetPlan/ResetPlan.cpp`);
a native test checks each level, that missing paths are not failures, and that only firmware dot-folders are ever listed.

## Format SD card (`SdFormatActivity`, `SDCardManager::formatCard`)

* Settings > System > Format SD card shows size, the new file system (FAT32 up to 32 GB, exFAT above, the SD Association
  scheme used by SdFat's `FsFormatter`), a bold warning, then a confirmation.
* At boot, if the card answers but has no mountable FAT32/exFAT volume (blank, unpartitioned, ext4, NTFS...), the firmware
  opens the same screen instead of "SD card error". A card that does not answer, or a read error, is not offered a format.
* SPI boards (X3/X4, X4 Classic) use `sd.card()`, the X4 Pro uses its SDMMC block device; both call the same formatter, which
  only needs `sectorCount()` and `writeSector()`.
* After success the device restarts. Failure keeps the screen with Retry.
