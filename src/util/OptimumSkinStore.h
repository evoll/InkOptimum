#pragma once
// Optimum theme skins: small JSON files in /.inkoptimum/themes/<name>.json on the SD card.
// A skin only supplies numbers for the home menu grid (see lib/OptimumSkin); every value is clamped, and any problem
// (missing card, unreadable or invalid file) leaves the built-in Optimum look.

#include <OptimumSkin.h>

#include <string>
#include <vector>

namespace OptimumSkinStore {

constexpr char kDir[] = "/.inkoptimum/themes";

// Names (file stems) of the skins found on the card, sorted, at most 16.
std::vector<std::string> scan();

// Load `name` into `out`; false (and `out` untouched) when it cannot be read.
bool load(const char* name, optimum_skin::Params& out);

// Make the active skin match SETTINGS.optimumSkin. Cheap when nothing changed.
void applyFromSettings();

}  // namespace OptimumSkinStore
