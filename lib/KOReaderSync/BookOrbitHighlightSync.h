#pragma once

#include <Epub.h>

#include <cstdint>
#include <memory>
#include <string>

#include "BookOrbitSync.h"

// Two-way highlight sync with a BookOrbit server (docs/BOOKORBIT_SYNC.md, section 9). Runs inside a manual sync, with the
// book open, for EPUB books. Conservative like the bookmark sync:
//  * a highlight's identity is minted once and kept in /.inkopt/bookorbit/<hash>.hlt;
//  * the key list is never sent as complete, so nothing is ever deleted on the server because of this device;
//  * a highlight the server deleted is removed here only when the server is known to have had it.
namespace BookOrbitHighlightSync {

struct Result {
  bool attempted = false;
  bool ok = true;
  uint32_t uploaded = 0;
  uint32_t added = 0;    // highlights made on the web and added here
  uint32_t removed = 0;  // highlights deleted on the web and removed here
  uint32_t unresolved = 0;  // local highlights whose text could not be located in the chapter
  bool morePending = false;
};

bool enabled();

Result sync(BookOrbitSync::Session& session, const std::string& documentHash, const std::shared_ptr<Epub>& epub,
            const std::string& epubPath);

}  // namespace BookOrbitHighlightSync
