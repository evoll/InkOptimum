#pragma once
// Which shelves a book in the recycle bin was on, so that restoring puts it back. Pure logic (no storage).
// One record per line: "<shelf id>\t<path in the bin>". A folder path given to the calls has no trailing '/'.

#include <string>
#include <vector>

#include "Shelves.h"

namespace shelves {

class TrashRecords {
 public:
  bool empty() const { return records_.empty(); }
  size_t size() const { return records_.size(); }
  void loadLine(const std::string& line);  // without the newline; a damaged line is ignored
  std::string line(size_t index) const;    // without the newline

  // Notes the shelves of `binPath` (or of every book under it) and takes the books off those shelves.
  // Older records at the same place are dropped. True when a shelf changed.
  bool take(ShelfStore& store, const std::string& binPath, bool isFolder);
  // The item left the bin for `to`: back onto the shelves that still exist. True when a record was used.
  bool putBack(ShelfStore& store, const std::string& binPath, const std::string& to, bool isFolder);

 private:
  struct Record {
    std::string shelfId;
    std::string path;
  };
  std::vector<Record> records_;
};

}  // namespace shelves
