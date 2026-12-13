#pragma once

#include <cstddef>
#include <cstdint>

// Random access to a serialized trie that is not resident in memory (a pack streamed from the SD card).
struct PatternSource {
  virtual ~PatternSource() = default;
  // Copies `len` bytes starting at trie address `addr` into `out`. False when the range is outside the trie or the
  // storage fails.
  virtual bool read(size_t addr, uint8_t* out, size_t len) const = 0;
};

// Lightweight descriptor that points at a serialized Liang hyphenation trie: in flash or RAM (`data`), or, when
// `source` is set, streamed on demand (`data` is then unused and `size` is the trie size in bytes).
struct SerializedHyphenationPatterns {
  size_t rootOffset;
  const std::uint8_t* data;
  size_t size;
  const PatternSource* source = nullptr;
};
