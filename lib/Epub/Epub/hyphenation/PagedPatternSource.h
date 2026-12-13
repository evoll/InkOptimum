#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

#include "SerializedHyphenationTrie.h"

// Streams a trie from a file through a small direct-mapped page cache, so a 200 KB pack needs only kSlots * kPageSize
// bytes of RAM. The top of the trie (reached by every lookup) stays cached; deeper nodes cost one page read.
//
// `Reader` must provide: size_t readAt(size_t fileOffset, uint8_t* out, size_t len)  // bytes read, 0 on error
// `baseOffset` is the file offset of trie address 0, `size` the trie length.
template <typename Reader, size_t kPageSize = 512, size_t kSlots = 8>
class PagedPatternSource final : public PatternSource {
 public:
  PagedPatternSource(Reader reader, const size_t baseOffset, const size_t size)
      : reader_(std::move(reader)), base_(baseOffset), size_(size), pages_(new (std::nothrow) uint8_t[kSlots * kPageSize]) {}

  bool ok() const { return pages_ != nullptr; }

  bool read(const size_t addr, uint8_t* out, size_t len) const override {
    if (!pages_ || addr > size_ || len > size_ - addr) return false;
    size_t abs = base_ + addr;
    while (len > 0) {
      const size_t page = abs / kPageSize;
      const size_t inPage = abs % kPageSize;
      Slot& slot = slots_[page % kSlots];
      uint8_t* buf = pages_.get() + (page % kSlots) * kPageSize;
      if (slot.page != page) {
        slot.page = kNoPage;  // stays invalid if the read fails
        const size_t got = reader_.readAt(page * kPageSize, buf, kPageSize);
        if (got == 0) return false;
        slot.page = page;
        slot.bytes = got;
      }
      if (inPage >= slot.bytes) return false;
      const size_t n = std::min(len, slot.bytes - inPage);
      std::memcpy(out, buf + inPage, n);
      out += n;
      abs += n;
      len -= n;
    }
    return true;
  }

 private:
  static constexpr size_t kNoPage = static_cast<size_t>(-1);
  struct Slot {
    size_t page = kNoPage;
    size_t bytes = 0;
  };

  mutable Reader reader_;
  size_t base_;
  size_t size_;
  std::unique_ptr<uint8_t[]> pages_;
  mutable Slot slots_[kSlots];
};
