#pragma once
// Personal vocabulary: every successful dictionary lookup is appended to /.crosspoint/vocab.jsonl when the
// "Save looked-up words" setting is on. One JSON object per line (lib/Vocab):
//   {"id":42,"word":"ephemeral","context":"...","bookPath":"/Books/a.epub","time":123}
// ids come from a counter kept in /.crosspoint/vocab.seq: strictly increasing, never reused after a deletion.
// The file keeps at most vocab::kMaxEntries entries; beyond that the oldest are dropped. The companion app reads and
// deletes entries through GET /api/v1/vocab and POST /api/v1/vocab/delete.

#include <Vocab.h>

#include <string>
#include <vector>

namespace VocabLog {
constexpr const char* PATH = "/.crosspoint/vocab.jsonl";
constexpr const char* SEQ_PATH = "/.crosspoint/vocab.seq";

// No-op unless the setting is on. `context` is the text around the word (already cut to the limit or not: it is cut
// here), `bookPath` the user's own book path. The same word from the same book twice in a row is not repeated.
void append(const std::string& word, const std::string& context, const std::string& bookPath);

// One page for GET /vocab (streams the file, never loads it whole). False when the file cannot be read.
bool readPage(uint32_t since, size_t offset, size_t limit, vocab::Page& out);
// Removes the entries with these ids (at most vocab::kMaxDeleteIds). Returns how many were removed, -1 on an I/O
// error (the file is then unchanged).
int deleteIds(const std::vector<uint32_t>& ids);
}  // namespace VocabLog
