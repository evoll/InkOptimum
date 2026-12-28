"""
PlatformIO pre-build hook: apply the SdFat patches in scripts/sdfat_patches/ to the SdFat copy this env builds
(.pio/libdeps/<env>/SdFat).

Taken from witchhunt-reader (jpirnay, up to commit 723ed7f7; MIT). The patch files are copied unchanged:

  0001-0004  card read errors, a second cache for FAT sectors and its write order, free cluster search.
  0005/0006  FAT / exFAT: a new folder's cluster is zeroed eight sectors a write; a power cut in the middle of a
             rename no longer lets one of the two names free the other's clusters.
  0007/0008  test builds only (SERIAL_TEST_API): card reads can be made to fail. This firmware never defines it.
  0009-0011  a folder stays usable after a power cut; exFAT frees clusters as free.
  0012       the mark of an entry that shares its clusters.

A copy patched by an earlier set of these files is not recognised and is left as it is (with a warning): delete
.pio/libdeps/<env>/SdFat and build again.

Safety gates, as upstream's: SdFat must be exactly the release the patches were reviewed against, and each file a
patch touches must hash to that release's bytes (or to the reviewed patched bytes). Everything is checked before
anything is written; an already-patched file is left untouched so incremental builds recompile nothing.

Unlike upstream's, any mismatch (another SdFat version, a file changed by hand, no copy found, git missing) only
prints a warning and leaves SdFat as it is: the firmware then builds exactly as before, just without the speed-up.

Runs as a PlatformIO pre: hook and standalone:
  python scripts/patch_sdfat.py              # every .pio/libdeps/*/SdFat
  python scripts/patch_sdfat.py DIR [DIR..]  # the given SdFat directories
"""

import glob
import hashlib
import os
import subprocess
import sys

try:
    Import("env")  # noqa: F821 -- provided by PlatformIO when run as a build hook
    PIO_ENV = env  # noqa: F821
    PROJECT_DIR = env["PROJECT_DIR"]  # noqa: F821
except (NameError, Exception):  # not under PlatformIO -> standalone invocation
    PIO_ENV = None
    PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

PATCH_DIR = os.path.join(PROJECT_DIR, "scripts", "sdfat_patches")

# The greiman/SdFat release the patches were reviewed against.
SDFAT_VERSION = "2.3.1"

# patch -> (file it changes, sha256 of SdFat 2.3.1's file, sha256 once patched). Applied in this order.
PATCHES = (
    (
        "0001-invalidate-failed-cache-fill.patch",
        "src/common/FsCache.cpp",
        "ba4f99dd660c7c6a747b20abcf11354379aa689115d1ee1ad1cf9577706a67bb",
        "f46a551f97c674ab00c9c25385af7c370a776725f17e14502fcc357858f583da",
    ),
    (
        "0002-allow-separate-fat-cache-override.patch",
        "src/SdFatConfig.h",
        "7889975cad262158e1623c873730210c41c55c2198830d668952b82e588ff7cc",
        "32104db82acc857b70c7fe20740afbffa9f7dee0a7c685c106febfa989fdbe77",
    ),
    (
        "0003-sync-fat-cache-before-data-cache.patch",
        "src/FatLib/FatPartition.h",
        "fb91c81beac2779a0d4b08e886a5fefdf8062b8ad422ccec4e178ae4e88b72e5",
        "9e29bbda9fa9bb932e669bb0905ca3bb33c4f804ec23590e5845d916d0c2e79a",
    ),
    (
        "0004-keep-free-cluster-search-moving-forward.patch",
        "src/FatLib/FatPartition.cpp",
        "36163b3dc4ee985da9a6c6fb99b635fb5b63255d35fa5b3ccc1778db1534c0fe",
        "15bf921b29603dd2c98850c4ccfce19f20b259f720352e407f2e2e7168de510c",
    ),
    (
        "0005-zero-new-folder-cluster-fat.patch",
        "src/FatLib/FatFile.cpp",
        "c1757a57ea134df2aab650d2db109b7d731f66cf309e5a070a9b50667c258948",
        "fdfa48ab72330e208f57e7cc5db971a5f0e59673a55fc83b2798a985bc76b0e1",
    ),
    (
        "0006-zero-new-folder-cluster-exfat.patch",
        "src/ExFatLib/ExFatFileWrite.cpp",
        "439e1fe566bc04c8e53962eeb8bdd91c89d5358cfff20bcf8be90c742e683ea4",
        "f13769976c9054cee91634c7ad871b91ebaf4d0cd538c93d5e424b46e7f173f0",
    ),
    (
        "0007-fail-card-reads-in-test-builds.patch",
        "src/common/FsCache.h",
        "8bfdfac0ce212fb0db0353acf8974aa79b30bb20e66e2c324d00acf6b327f19c",
        "190f513bf084b2f39848cf1d9c813719c9558229830ccbaab45623fa5dbbff00",
    ),
    (
        "0008-fail-card-reads-in-test-builds-exfat.patch",
        "src/ExFatLib/ExFatPartition.h",
        "7d542a80c4e68c52ec1c53b349e72d3fa8a271c18a02d28332a3d75aff9fef04",
        "f3ac0cdd7240ae00ceae3609eea92c8f748c82bb761e263d75baef5d34d13373",
    ),
    (
        "0009-keep-a-folder-usable-after-a-power-cut-fat.patch",
        "src/FatLib/FatFileLFN.cpp",
        "e7a13328625505c5f2c18279087a36d90b308bc7c97513371a6ce14884026be2",
        "5234156bd93468ac49f84f5eb7ad6efb06c9e3b35b0615af73fc702a97b188cb",
    ),
    (
        "0010-free-clusters-that-are-free-exfat.patch",
        "src/ExFatLib/ExFatPartition.cpp",
        "50f5d03be0f0f6c282bbbecd5b1d20c76c1ee095850c057394e977689f77aa3b",
        "c0606feb1e129e7252dd1827872041bab6caa5d5e05426c7a50f67c4c401f2bb",
    ),
    (
        "0011-keep-a-folder-usable-after-a-power-cut-exfat.patch",
        "src/ExFatLib/ExFatFile.cpp",
        "ebcdb4c15e9200caf15a93095a37428d987e96da0f85733104550373ce6f0aa0",
        "8c23e5064af7f6d08d74dce2993a9fa95a4c8a74dc1a7a646dc3e0fc38ff1087",
    ),
    (
        "0012-an-entry-can-share-its-clusters.patch",
        "src/common/FsStructs.h",
        "e7f2f85ce6dfdc915fdb7cf558b6a404c20437d0475bc4a9f9f56d263011d1e4",
        "eb6ac39ee8b9f048ee3963d33c8075d9c407ca7ab85c7b910583ab291ef1b2dd",
    ),
)


def _warn(message):
    sys.stderr.write("WARNING: SdFat patches skipped: %s\n" % message)


def _sha256(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def _read_patch(name):
    with open(os.path.join(PATCH_DIR, name), "rb") as f:
        return f.read().replace(b"\r\n", b"\n")


def _git_apply(sdfat_dir, patch_text, *args):
    git_env = dict(os.environ)
    for key in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_CONFIG_PARAMETERS", "GIT_CONFIG_COUNT"):
        git_env.pop(key, None)
    git_env.update(
        # .pio/libdeps lives inside this project's work tree; without the ceiling git would run as that repo.
        GIT_CEILING_DIRECTORIES=os.path.dirname(os.path.abspath(sdfat_dir)),
        GIT_CONFIG_NOSYSTEM="1",
        GIT_CONFIG_GLOBAL=os.devnull,
    )
    return subprocess.run(
        ["git", "-c", "core.autocrlf=false", "apply"] + list(args) + ["-"],
        cwd=sdfat_dir,
        env=git_env,
        input=patch_text,
        capture_output=True,
    )


def patch_sdfat(sdfat_dir):
    """Bring one SdFat copy to the patched state; on any doubt leave it untouched and say why."""
    properties = os.path.join(sdfat_dir, "library.properties")
    if not os.path.isfile(properties):
        return _warn("%s is not an SdFat library" % sdfat_dir)
    with open(properties, encoding="utf-8", errors="replace") as f:
        if ("version=" + SDFAT_VERSION) not in f.read().splitlines():
            return _warn("%s is not SdFat %s, the release the patches were reviewed against" % (sdfat_dir, SDFAT_VERSION))

    pending = []
    for name, relative, upstream_sha, patched_sha in PATCHES:
        target = os.path.join(sdfat_dir, relative)
        patch_path = os.path.join(PATCH_DIR, name)
        if not os.path.isfile(target) or not os.path.isfile(patch_path):
            return _warn("%s or its patch is missing in %s" % (relative, sdfat_dir))
        current = _sha256(target)
        if current == patched_sha:
            continue
        if current != upstream_sha:
            return _warn("%s in %s is neither SdFat %s's file nor the patched one" % (relative, sdfat_dir, SDFAT_VERSION))
        patch_text = _read_patch(name)
        try:
            result = _git_apply(sdfat_dir, patch_text, "--check")
        except OSError as error:  # git not installed
            return _warn("cannot run git (%s)" % error)
        if result.returncode != 0:
            return _warn("%s does not apply cleanly to %s" % (name, sdfat_dir))
        pending.append((name, target, patched_sha, patch_text))

    for name, target, patched_sha, patch_text in pending:
        result = _git_apply(sdfat_dir, patch_text)
        if result.returncode != 0 or _sha256(target) != patched_sha:
            # Only this patch's file could be touched, and only by a bad apply: say so loudly.
            sys.stderr.write("ERROR: SdFat patch %s left %s in an unexpected state; delete the copy and rebuild\n"
                             % (name, target))
            raise SystemExit(1)
        print("Applied SdFat patch: %s (%s)" % (name, sdfat_dir))


def _pio_targets():
    # `pio run -t clean` runs pre: hooks without installing dependencies first.
    if PIO_ENV.IsCleanTarget():
        return []
    libdeps = os.path.join(PIO_ENV.subst("$PROJECT_LIBDEPS_DIR"), PIO_ENV["PIOENV"])
    if not os.path.isdir(libdeps):
        return []
    copies = sorted(n for n in os.listdir(libdeps)
                    if (n == "SdFat" or n.startswith("SdFat@")) and os.path.isdir(os.path.join(libdeps, n)))
    if len(copies) > 1:
        _warn("%s holds more than one SdFat (%s); which one gets compiled is up to the dependency finder"
              % (libdeps, ", ".join(copies)))
        return []
    return [os.path.join(libdeps, copies[0])] if copies else []


def _standalone_targets(argv):
    if argv:
        return [os.path.abspath(path) for path in argv]
    return sorted(glob.glob(os.path.join(PROJECT_DIR, ".pio", "libdeps", "*", "SdFat")))


def main():
    targets = _pio_targets() if PIO_ENV is not None else _standalone_targets(sys.argv[1:])
    for sdfat_dir in targets:
        patch_sdfat(sdfat_dir)


main()
