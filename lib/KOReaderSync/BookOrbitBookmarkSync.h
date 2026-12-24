#pragma once

#include <Epub.h>

#include <cstdint>
#include <memory>
#include <string>

#include "BookOrbitSync.h"


// Two-way bookmark sync with a BookOrbit server (docs/BOOKORBIT_SYNC.md, section 8). Runs inside a manual sync, with the
// book open. Conservative by design:
//  * a bookmark's identity (datetime + KOReader xpointer) is minted once and kept in /.inkopt/bookorbit/<hash>.bmk;
//  * the key list is never sent as complete, so nothing is ever deleted on the server because of this device;
//  * a bookmark the server deleted is removed here only when this device had uploaded or acknowledged it.
namespace BookOrbitBookmarkSync {

struct Result {
  bool attempted = false;
  bool ok = true;
  uint32_t uploaded = 0;  // local bookmarks sent to the server
  uint32_t added = 0;     // bookmarks created on the web and added here
  uint32_t removed = 0;   // bookmarks deleted on the web and removed here
  uint32_t deletedRemote = 0;  // bookmarks deleted here and reported to the server
  bool morePending = false;
};

bool enabled();

Result sync(BookOrbitSync::Session& session, const std::string& documentHash, const std::shared_ptr<Epub>& epub,
            const std::string& epubPath);

}  // namespace BookOrbitBookmarkSync
