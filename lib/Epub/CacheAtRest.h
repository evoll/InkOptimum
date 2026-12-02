#pragma once

#include <CacheCipherFile.h>

#include <cstdint>
#include <string>

// A protected book's cache at rest (port of witchhunt's D2, docs/CACHE_CIPHER.md). The cache folder of an LCP/ADEPT book
// holds what the reader derives from its decrypted entries: extracted chapters, laid-out pages, footnotes, images and
// their pixel caches, the book's fonts. HalStorage enciphers every file of a marked folder (lib/CacheCipher); this is
// where a folder gets its key and its mark.
namespace book_protection {

// The key of an enciphered cache folder from its marker's salt: lib/CacheCipher's derivation over a device key,
// sha256("cache-key:" || the device secret). Bound to this device as the book keys are (BookKey.cpp): a card read on a
// computer, or moved to another reader, holds nothing readable. What HalStorage::setCacheKeySource() is given.
bool cacheFolderKey(const uint8_t (&salt)[cache_cipher::kSaltBytes], uint8_t (&key)[cache_cipher::kKeyBytes]);

// Makes the cache folder `cacheDir` of a protected book enciphered (created when missing). A folder made before, by
// firmware without the cipher, is emptied first: the reading state (progress, stats, reader settings) is kept and
// written back enciphered, everything else is made again by the next open. True when the folder is enciphered after
// it; false leaves nothing in the clear that was not before, and the book should not be opened.
bool encipherCache(const std::string& cacheDir);

}  // namespace book_protection
