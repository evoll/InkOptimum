#pragma once

#include <Organizer.h>

// The one organizer store of the firmware (notes, lists, notes on dates; see lib/Organizer). The reader apps and the
// companion API share it, so what one writes the other sees straight away and the in-RAM index never diverges.
// Not thread-safe: use it from the activity or web-server loop only, like the rest of the SD code.
organizer::Store& organizerStore();

// Makes sure the index is loaded (reads the card once; a failed load is retried on the next call).
bool organizerEnsureLoaded();

// Drops the in-RAM index so the next use reads the card again (after the card was swapped or wiped).
void organizerForget();
