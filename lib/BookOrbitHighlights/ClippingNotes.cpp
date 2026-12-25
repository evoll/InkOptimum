#include "ClippingNotes.h"

#include <cstring>
#include <utility>

namespace clippingnotes {
namespace {
void put16(std::string& s, const uint16_t v) {
  s.push_back(static_cast<char>(v & 0xFF));
  s.push_back(static_cast<char>(v >> 8));
}
void put32(std::string& s, const uint32_t v) {
  put16(s, static_cast<uint16_t>(v & 0xFFFF));
  put16(s, static_cast<uint16_t>(v >> 16));
}
uint16_t get16(const char* p) {
  return static_cast<uint16_t>(static_cast<uint8_t>(p[0]) | (static_cast<uint8_t>(p[1]) << 8));
}
uint32_t get32(const char* p) { return get16(p) | (static_cast<uint32_t>(get16(p + 2)) << 16); }

// Cuts at a UTF-8 character boundary.
void clip(std::string& s, const size_t max) {
  if (s.size() <= max) return;
  size_t n = max;
  while (n > 0 && (static_cast<uint8_t>(s[n]) & 0xC0) == 0x80) --n;
  s.resize(n);
}
}  // namespace

std::vector<Note> parse(const std::string& blob) {
  std::vector<Note> out;
  if (blob.size() > kMaxFile || blob.size() < 4 || std::memcmp(blob.data(), "CLN1", 4) != 0) return out;
  size_t off = 4;
  while (off + 11 <= blob.size()) {
    Note n;
    n.spine = get16(blob.data() + off);
    n.stamp = get32(blob.data() + off + 2);
    n.textHash = get32(blob.data() + off + 6);
    const size_t colorLen = static_cast<uint8_t>(blob[off + 10]);
    off += 11;
    if (colorLen > kMaxColor || off + colorLen + 2 > blob.size()) break;
    n.color.assign(blob, off, colorLen);
    off += colorLen;
    const size_t noteLen = get16(blob.data() + off);
    off += 2;
    if (noteLen > kMaxNote || off + noteLen > blob.size()) break;
    n.note.assign(blob, off, noteLen);
    off += noteLen;
    out.push_back(std::move(n));
  }
  return out;
}

std::string serialize(const std::vector<Note>& notes) {
  std::string s = "CLN1";
  for (const Note& n : notes) {
    put16(s, n.spine);
    put32(s, n.stamp);
    put32(s, n.textHash);
    s.push_back(static_cast<char>(n.color.size()));
    s += n.color;
    put16(s, static_cast<uint16_t>(n.note.size()));
    s += n.note;
  }
  return s;
}

int find(const std::vector<Note>& notes, const uint16_t spine, const uint32_t stamp, const uint32_t textHash) {
  for (size_t i = 0; i < notes.size(); ++i) {
    if (notes[i].spine == spine && notes[i].stamp == stamp && notes[i].textHash == textHash) return static_cast<int>(i);
  }
  return -1;
}

bool set(std::vector<Note>& notes, Note note) {
  clip(note.color, kMaxColor);
  clip(note.note, kMaxNote);
  const int at = find(notes, note.spine, note.stamp, note.textHash);
  if (note.color.empty() && note.note.empty()) {
    if (at >= 0) notes.erase(notes.begin() + at);
    return true;
  }
  std::vector<Note> next = notes;
  if (at >= 0) {
    next[static_cast<size_t>(at)] = std::move(note);
  } else {
    next.push_back(std::move(note));
  }
  if (serialize(next).size() > kMaxFile) return false;
  notes = std::move(next);
  return true;
}

bool isPlain(const std::string& color) { return color.empty() || color == "yellow"; }

}  // namespace clippingnotes
