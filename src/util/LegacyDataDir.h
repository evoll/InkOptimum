#pragma once

// Firmware before the InkOptimum rename kept its data in /.inkmod/ (and /.inkmod-stats-backup/). The data now lives in
// /.inkopt/ and /.inkopt-stats-backup/. Called once right after the card mounts, before anything reads the new
// folders: a legacy folder is renamed in one step when the new one does not exist; when both exist (the card was used
// by both firmwares) every entry the new folder lacks is moved over and nothing already there is replaced.
namespace LegacyDataDir {
void migrate();
}
