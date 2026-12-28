#include "TrashShelves.h"

#include <algorithm>

namespace shelves {
namespace {
bool covers(const std::string& item, const bool isFolder, const std::string& path) {
  if (!isFolder) return path == item;
  return path.size() > item.size() && path[item.size()] == '/' && path.compare(0, item.size(), item) == 0;
}
}  // namespace

void TrashRecords::loadLine(const std::string& line) {
  const size_t tab = line.find('\t');
  if (tab == std::string::npos || tab == 0) return;
  Record r{line.substr(0, tab), line.substr(tab + 1)};
  if (ShelfStore::validPath(r.path)) records_.push_back(std::move(r));
}

std::string TrashRecords::line(const size_t index) const {
  return records_[index].shelfId + "\t" + records_[index].path;
}

bool TrashRecords::take(ShelfStore& store, const std::string& binPath, const bool isFolder) {
  records_.erase(std::remove_if(records_.begin(), records_.end(),
                                [&](const Record& r) { return covers(binPath, isFolder, r.path); }),
                 records_.end());
  const uint32_t before = store.rev();
  for (const auto& shelf : store.shelves()) {
    for (const auto& book : shelf.books) {
      if (covers(binPath, isFolder, book)) records_.push_back({shelf.id, book});
    }
  }
  store.forgetPath(isFolder ? binPath + "/" : binPath);
  return store.rev() != before;
}

bool TrashRecords::putBack(ShelfStore& store, const std::string& binPath, const std::string& to, const bool isFolder) {
  bool used = false;
  const auto last = std::remove_if(records_.begin(), records_.end(), [&](const Record& r) {
    if (!covers(binPath, isFolder, r.path)) return false;
    used = true;
    for (size_t i = 0; i < store.shelves().size(); ++i) {
      if (store.shelves()[i].id == r.shelfId) {
        store.addBook(i, to + r.path.substr(binPath.size()));
        break;
      }
    }
    return true;
  });
  records_.erase(last, records_.end());
  return used;
}

}  // namespace shelves
