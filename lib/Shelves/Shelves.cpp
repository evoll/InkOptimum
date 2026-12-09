#include "Shelves.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace shelves {

static uint32_t (*g_random)() = nullptr;
static uint32_t g_counter = 0x9E3779B9u;

void ShelfStore::setRandomSource(uint32_t (*fn)()) { g_random = fn; }

static std::string lower(std::string s) {
  for (auto& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

static std::string hex8(const uint32_t v) {
  char buf[9];
  snprintf(buf, sizeof(buf), "%08x", static_cast<unsigned>(v));
  return buf;
}

static bool isHex8(const std::string& s) {
  if (s.size() != 8) return false;
  for (const char c : s) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

static uint32_t fnv(const std::string& s) {
  uint32_t h = 2166136261u;
  for (const unsigned char c : s) {
    h ^= c;
    h *= 16777619u;
  }
  return h;
}

std::string ShelfStore::cleanName(const std::string& in) {
  std::string out;
  for (const unsigned char c : in) {
    if (c < 0x20 || c == 0x7F) continue;  // tabs/newlines would break the file format
    out += static_cast<char>(c);
  }
  size_t b = 0;
  while (b < out.size() && out[b] == ' ') b++;
  size_t e = out.size();
  while (e > b && out[e - 1] == ' ') e--;
  out = out.substr(b, e - b);
  if (out.size() > kMaxNameBytes) {
    size_t cut = kMaxNameBytes;
    while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) cut--;  // do not split a UTF-8 sequence
    out.resize(cut);
  }
  return out;
}

bool ShelfStore::validPath(const std::string& path) {
  if (path.empty() || path.size() > kMaxPathBytes) return false;
  for (const unsigned char c : path) {
    if (c < 0x20 || c == 0x7F) return false;
  }
  return true;
}

bool ShelfStore::nameTaken(const std::string& name, const size_t ignore) const {
  const std::string key = lower(name);
  for (size_t i = 0; i < shelves_.size(); i++) {
    if (i != ignore && lower(shelves_[i].name) == key) return true;
  }
  return false;
}

bool ShelfStore::idTaken(const std::string& id) const {
  for (const auto& s : shelves_) {
    if (s.id == id) return true;
  }
  return false;
}

std::string ShelfStore::newId() const {
  for (;;) {
    const uint32_t v = g_random ? g_random() : (g_counter = g_counter * 1664525u + 1013904223u);
    const std::string id = hex8(v);
    if (!idTaken(id)) return id;
  }
}

int ShelfStore::create(const std::string& name) {
  const std::string n = cleanName(name);
  if (n.empty() || shelves_.size() >= kMaxShelves || nameTaken(n, static_cast<size_t>(-1))) return -1;
  shelves_.push_back({newId(), n, {}});
  rev_++;
  return static_cast<int>(shelves_.size()) - 1;
}

bool ShelfStore::rename(const size_t index, const std::string& name) {
  const std::string n = cleanName(name);
  if (index >= shelves_.size() || n.empty() || nameTaken(n, index)) return false;
  if (shelves_[index].name != n) {
    shelves_[index].name = n;
    rev_++;
  }
  return true;
}

bool ShelfStore::removeShelf(const size_t index) {
  if (index >= shelves_.size()) return false;
  shelves_.erase(shelves_.begin() + static_cast<long>(index));
  rev_++;
  return true;
}

bool ShelfStore::contains(const size_t index, const std::string& path) const {
  if (index >= shelves_.size()) return false;
  const auto& b = shelves_[index].books;
  return std::find(b.begin(), b.end(), path) != b.end();
}

bool ShelfStore::addBook(const size_t index, const std::string& path) {
  if (index >= shelves_.size() || !validPath(path) || contains(index, path)) return false;
  if (shelves_[index].books.size() >= kMaxBooksPerShelf) return false;
  shelves_[index].books.push_back(path);
  rev_++;
  return true;
}

bool ShelfStore::removeBook(const size_t index, const std::string& path) {
  if (index >= shelves_.size()) return false;
  auto& b = shelves_[index].books;
  const auto it = std::find(b.begin(), b.end(), path);
  if (it == b.end()) return false;
  b.erase(it);
  rev_++;
  return true;
}

void ShelfStore::renamePath(const std::string& from, const std::string& to) {
  if (from.empty() || from == to) return;
  const bool folder = from.back() == '/';
  bool changed = false;
  for (auto& s : shelves_) {
    for (auto& p : s.books) {
      if (folder ? p.compare(0, from.size(), from) == 0 : p == from) {
        p = folder ? to + p.substr(from.size()) : to;
        changed = true;
      }
    }
  }
  if (changed) rev_++;
}

void ShelfStore::forgetPath(const std::string& path) {
  if (path.empty()) return;
  const bool folder = path.back() == '/';
  bool changed = false;
  for (auto& s : shelves_) {
    const size_t before = s.books.size();
    s.books.erase(std::remove_if(s.books.begin(), s.books.end(),
                                 [&](const std::string& p) {
                                   return folder ? p.compare(0, path.size(), path) == 0 : p == path;
                                 }),
                  s.books.end());
    if (s.books.size() != before) changed = true;
  }
  if (changed) rev_++;
}

ShelfStore::ReplaceResult ShelfStore::replaceAll(const std::vector<Incoming>& in, const uint32_t expectedRev,
                                                 std::vector<std::string>& idsOut) {
  idsOut.clear();
  if (expectedRev != rev_) return ReplaceResult::Conflict;
  if (in.size() > kMaxShelves) return ReplaceResult::Invalid;
  std::vector<Shelf> next;
  for (const auto& s : in) {
    // Names must be valid as sent: a name that needs cleaning is rejected rather than silently altered.
    if (s.name.empty() || s.name.size() > kMaxNameBytes || cleanName(s.name) != s.name) return ReplaceResult::Invalid;
    if (s.books.size() > kMaxBooksPerShelf) return ReplaceResult::Invalid;
    const std::string key = lower(s.name);
    for (const auto& t : next) {
      if (lower(t.name) == key) return ReplaceResult::Invalid;
    }
    Shelf sh;
    sh.name = s.name;
    for (const auto& b : s.books) {
      if (!validPath(b)) return ReplaceResult::Invalid;
      if (std::find(sh.books.begin(), sh.books.end(), b) == sh.books.end()) sh.books.push_back(b);
    }
    if (!s.id.empty()) {
      if (!isHex8(s.id)) return ReplaceResult::Invalid;
      for (const auto& t : next) {
        if (t.id == s.id) return ReplaceResult::Invalid;  // the same id twice in one request
      }
      sh.id = s.id;
    }
    next.push_back(std::move(sh));
  }
  // Ids unknown to the device are accepted as given only if they are not taken; empty ones are generated.
  // Generation checks the shelves being built as well as the old ones, so it cannot collide.
  const auto old = shelves_;
  shelves_ = next;
  for (size_t i = 0; i < shelves_.size(); i++) {
    if (!shelves_[i].id.empty()) continue;
    shelves_[i].id = newId();
  }
  bool same = old.size() == shelves_.size();
  for (size_t i = 0; same && i < old.size(); i++) {
    same = old[i].id == shelves_[i].id && old[i].name == shelves_[i].name && old[i].books == shelves_[i].books;
  }
  if (!same) rev_++;
  for (const auto& s : shelves_) idsOut.push_back(s.id);
  return ReplaceResult::Ok;
}

std::string ShelfStore::serialize() const {
  std::string o = "R\t" + std::to_string(rev_) + "\n";
  for (const auto& s : shelves_) {
    o += "S\t" + s.name + "\t" + s.id + "\n";
    for (const auto& b : s.books) o += "B\t" + b + "\n";
  }
  return o;
}

void ShelfStore::beginLoad() {
  shelves_.clear();
  rev_ = 0;
  loadRev_ = 0;
  loadDirty_ = false;
}

void ShelfStore::loadLine(const std::string& rawLine) {
  std::string line = rawLine;
  if (!line.empty() && line.back() == '\r') line.pop_back();
  if (line.size() < 3 || line[1] != '\t') return;
  const std::string value = line.substr(2);
  if (line[0] == 'R') {
    loadRev_ = static_cast<uint32_t>(strtoul(value.c_str(), nullptr, 10));
  } else if (line[0] == 'S') {
    std::string name = value, id;
    const size_t tab = value.rfind('\t');
    if (tab != std::string::npos && isHex8(value.substr(tab + 1))) {
      name = value.substr(0, tab);
      id = value.substr(tab + 1);
    }
    const std::string n = cleanName(name);
    if (n.empty() || shelves_.size() >= kMaxShelves || nameTaken(n, static_cast<size_t>(-1))) {
      shelves_.push_back({"", "", {}});  // keeps the slot so that following "B" lines are dropped; removed at the end
      return;
    }
    if (id.empty() || idTaken(id)) {
      // Stable id for a legacy shelf: derived from the name, so it is the same on every reload until saved.
      uint32_t seed = fnv(lower(n));
      do {
        id = hex8(seed);
        seed = seed * 1664525u + 1013904223u;
      } while (idTaken(id));
      loadDirty_ = true;
    }
    shelves_.push_back({id, n, {}});
  } else if (line[0] == 'B' && !shelves_.empty() && !shelves_.back().name.empty()) {
    auto& b = shelves_.back().books;
    if (validPath(value) && b.size() < kMaxBooksPerShelf && std::find(b.begin(), b.end(), value) == b.end()) {
      b.push_back(value);
    }
  }
}

void ShelfStore::endLoad() {
  shelves_.erase(std::remove_if(shelves_.begin(), shelves_.end(), [](const Shelf& s) { return s.name.empty(); }),
                 shelves_.end());
  rev_ = loadRev_ + (loadDirty_ ? 1u : 0u);
}

void ShelfStore::load(const std::string& text) {
  beginLoad();
  size_t pos = 0;
  while (pos < text.size()) {
    size_t e = text.find('\n', pos);
    if (e == std::string::npos) e = text.size();
    loadLine(text.substr(pos, e - pos));
    pos = e + 1;
  }
  endLoad();
}

}  // namespace shelves
