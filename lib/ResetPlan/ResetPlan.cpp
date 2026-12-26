#include "ResetPlan.h"

#include <string>

#include <cstring>

namespace resetplan {
namespace {

constexpr Target kTargets[] = {
    // ---- Settings ----
    {"/.inkopt/inkopt-settings.json", false, Level::Settings},
    {"/.inkopt/settings.json", false, Level::Settings},
    {"/.inkopt/settings.bin", false, Level::Settings},
    {"/.inkopt/settings.bin.bak", false, Level::Settings},
    {"/.inkopt/settings_pin.json", false, Level::Settings},
    {"/.inkopt/button-settings.txt", false, Level::Settings},
    {"/.inkopt/language.bin", false, Level::Settings},
    {"/.inkopt/language.bin.bak", false, Level::Settings},
    {"/.inkopt/weather.cfg", false, Level::Settings},
    {"/.inkopt/weather_cache.txt", false, Level::Settings},
    {"/.inkopt/diagnostics.cfg", false, Level::Settings},

    // ---- Accounts and networks ----
    {"/.inkopt/ap_password.txt", false, Level::Accounts},
    {"/.inkopt/wifi.json", false, Level::Accounts},
    {"/.inkopt/wifi.bin", false, Level::Accounts},
    {"/.inkopt/wifi.bin.bak", false, Level::Accounts},
    {"/.inkopt/opds.json", false, Level::Accounts},
    {"/.inkopt/opds", true, Level::Accounts},
    {"/.inkopt/koreader.json", false, Level::Accounts},
    {"/.inkopt/koreader.bin", false, Level::Accounts},
    {"/.inkopt/koreader.bin.bak", false, Level::Accounts},
    {"/.inkopt/koreader_profiles.json", false, Level::Accounts},
    {"/.inkopt/kosync_ext", true, Level::Accounts},
    {"/.inkopt/lcp_device.json", false, Level::Accounts},
    {"/.inkopt/lcp_passphrases.json", false, Level::Accounts},
    {"/.inkopt/lcp_loans.json", false, Level::Accounts},
    {"/.inkopt/tls_pins.json", false, Level::Accounts},
    {"/.inkopt/ca.pem", false, Level::Accounts},
    {"/.inkopt/companion-pairs.txt", false, Level::Accounts},
    {"/.inkopt/pluginhub.url", false, Level::Accounts},
    {"/.inkopt/ota.sig", false, Level::Accounts},

    // ---- Reading data and caches ----
    {"/.inkopt/recent.json", false, Level::Reading},
    {"/.inkopt/recent.bin", false, Level::Reading},
    {"/.inkopt/recent.bin.bak", false, Level::Reading},
    {"/.inkopt/state.json", false, Level::Reading},
    {"/.inkopt/state.bin", false, Level::Reading},
    {"/.inkopt/state.bin.bak", false, Level::Reading},
    {"/.inkopt/bookmarks", true, Level::Reading},
    {"/.inkopt/clippings", true, Level::Reading},
    {"/.inkopt/global_stats.bin", false, Level::Reading},
    {"/.inkopt/global_stats.bin.bak", false, Level::Reading},
    {"/.inkopt/global_stats.restore.tmp", false, Level::Reading},
    {"/.inkopt/daily_seconds.bin", false, Level::Reading},
    {"/.inkopt/daily_seconds.bin.tmp", false, Level::Reading},
    {"/.inkopt/synced_stats", true, Level::Reading},
    {"/.inkopt/wrapped_epub", true, Level::Reading},
    {"/.inkopt/library.idx", false, Level::Reading},
    {"/.inkopt/library_meta.idx", false, Level::Reading},
    {"/.inkopt/home_carousel_cache.bin", false, Level::Reading},
    {"/.inkopt/home_carousel_cache.tmp", false, Level::Reading},
    {"/.inkopt/file_browser_position.bin", false, Level::Reading},
    {"/.inkopt/sleep_frame.bin", false, Level::Reading},
    {"/.crosspoint", true, Level::Reading},  // shelves
    {"/.organizer", true, Level::Reading},   // notes, lists, date notes

    // ---- Everything else the firmware keeps on the card ----
    {"/.inkopt", true, Level::Full},  // caches (epub_*, xtc_*, txt_*), plugins, hyphenation, languages, fonts
    {"/.inkoptimum", true, Level::Full},  // Optimum skins
    {"/.inkopt-stats-backup", true, Level::Full},
};

}  // namespace

const Target* targets(size_t& count) {
  count = sizeof(kTargets) / sizeof(kTargets[0]);
  return kTargets;
}

Result execute(Fs& fs, const Level level) {
  Result result;
  for (const Target& t : kTargets) {
    if (!includes(level, t.level)) continue;
    if (!t.isDirectory) {
      // Side files of a safe rewrite: a left "<file>.old" would otherwise be restored after the reset.
      for (const char* suffix : {".old", ".tmp"}) {
        const std::string side = std::string(t.path) + suffix;
        if (fs.exists(side.c_str()) && !fs.removeFile(side.c_str())) ++result.failed;
      }
    }
    if (!fs.exists(t.path)) continue;
    const bool ok = t.isDirectory ? fs.removeDirRecursive(t.path) : fs.removeFile(t.path);
    if (ok) {
      ++result.removed;
    } else {
      ++result.failed;
    }
  }
  return result;
}

}  // namespace resetplan
