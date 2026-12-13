#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <BookOrbitStats.h>

// SD side of the BookOrbit page-event queue: one small file per book under /.inkopt/bookorbit/, named after the
// book's KOReader document id. The queue format and limits live in lib/BookOrbitStats.
namespace BookOrbitStatsStore {

// Appends events to the book's queue (creating it). False when the write failed or the file is not a queue.
bool append(const std::string& documentHash, const std::vector<bookorbitstats::Event>& events, int64_t now);

// Number of queued events.
size_t queued(const std::string& documentHash);

// Reads up to `max` events from the front of the queue.
std::vector<bookorbitstats::Event> readFront(const std::string& documentHash, size_t max);

// Removes the first `n` events after the server accepted them; deletes the file when the queue is empty.
bool dropFront(const std::string& documentHash, size_t n);

}  // namespace BookOrbitStatsStore
