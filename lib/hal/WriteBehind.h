#pragma once
// Write-behind buffer for HalFile (opt-in per file). The section cache writes a page one field at a time (a byte, a
// 2-byte length, ...); each of those is a storage-lock round trip plus an SdFat call. Behind this buffer the same bytes
// reach the card in blocks. The XTOS reverse-engineering report (EZIX builder: two 32 KiB buffers, entries gathered
// before one write) points the same way.
//
// `Sink` is a callable `size_t(const uint8_t*, size_t)` returning the bytes it wrote. A short or failed write makes the
// buffer fail for good: every later write returns 0 and drain() returns false, so a caller may check once at the end.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

class WriteBehind {
 public:
  bool active() const { return buf_ != nullptr; }
  bool failed() const { return failed_; }
  size_t pending() const { return used_; }

  // false when the block could not be allocated (the file then simply stays unbuffered).
  bool begin(const size_t capacity) {
    if (buf_) return true;
    buf_.reset(new (std::nothrow) uint8_t[capacity]);
    if (!buf_) return false;
    cap_ = capacity;
    used_ = 0;
    failed_ = false;
    return true;
  }

  // Caller drains first; true when nothing was lost.
  bool end() {
    const bool ok = !failed_ && used_ == 0;
    buf_.reset();
    cap_ = used_ = 0;
    failed_ = false;
    return ok;
  }

  template <class Sink>
  size_t write(const uint8_t* data, const size_t len, Sink&& sink) {
    if (failed_) return 0;
    if (len >= cap_) {  // large blocks go straight through, behind what is already pending (keeps the order)
      if (!drain(sink)) return 0;
      if (sink(data, len) != len) {
        failed_ = true;
        return 0;
      }
      return len;
    }
    if (used_ + len > cap_ && !drain(sink)) return 0;
    std::memcpy(buf_.get() + used_, data, len);
    used_ += len;
    return len;
  }

  template <class Sink>
  bool drain(Sink&& sink) {
    if (failed_) return false;
    if (used_ == 0) return true;
    const size_t n = used_;
    used_ = 0;
    if (sink(buf_.get(), n) != n) {
      failed_ = true;
      return false;
    }
    return true;
  }

 private:
  std::unique_ptr<uint8_t[]> buf_;
  size_t cap_ = 0;
  size_t used_ = 0;
  bool failed_ = false;
};
