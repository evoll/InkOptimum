#pragma once

#include <string>

#include "LanguageHyphenator.h"

// Loads hyphenation packs for languages that are not built into the firmware. Small packs are read into memory
// whole; big ones (German, ~200 KB) are streamed from the card through a 4 KB page cache.
// Call once at start-up; afterwards getLanguageHyphenatorForPrimaryTag() falls back
// to /.inkopt/hyphenation/hyph-<tag>.trie when a language has no built-in patterns.
namespace SdHyphenationPack {
void install();
// Returns nullptr when no valid pack exists (the miss is remembered for the session).
const LanguageHyphenator* find(const std::string& primaryTag);
// Forgets the remembered misses, so a pack that was just downloaded (or deleted) is looked for again.
void forgetMisses();
}  // namespace SdHyphenationPack
