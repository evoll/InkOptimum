#pragma once

// Colour and note of highlights, as received from a sync server. Kept in a file of its own next to the clippings, so the
// clipping format does not change. Pure functions: no card access here.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace clippingnotes {

inline constexpr size_t kMaxNote = 1024;
inline constexpr size_t kMaxColor = 16;
inline constexpr size_t kMaxFile = 24 * 1024;  // the whole file of one book

// Joined to a clipping by (spine, timestamp, hash of its text).
struct Note {
  uint16_t spine = 0;
  uint32_t stamp = 0;
  uint32_t textHash = 0;
  std::string color;
  std::string note;
};

// "CLN1", then per record spine u16, stamp u32, textHash u32, colorLen u8, color, noteLen u16, note. A damaged tail
// ends the list.
std::vector<Note> parse(const std::string& blob);
std::string serialize(const std::vector<Note>& notes);
int find(const std::vector<Note>& notes, uint16_t spine, uint32_t stamp, uint32_t textHash);

// Replaces or removes (both strings empty) the entry. False when the file would exceed kMaxFile: nothing changes.
bool set(std::vector<Note>& notes, Note note);

// A default colour carries no information worth showing.
bool isPlain(const std::string& color);

}  // namespace clippingnotes
