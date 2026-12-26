# Hosting the downloadable SD fonts

The device screen "Fonts" reads `fonts.json` and downloads `.cpfont` files; every file is checked by size and CRC32
before install.

## What the firmware uses

`sd-fonts-m<manifest>-b<cpfont>` is currently `sd-fonts-m1-b4`. The device tries, in order (2 attempts each):

1. `https://github.com/evoll/InkOptimum/releases/download/sd-fonts-m1-b4/fonts.json` (`FONT_MANIFEST_URL`);
2. the public CrossPoint catalogue, `github.com/crosspoint-reader/crosspoint-fonts` (`FONT_MANIFEST_URL_FALLBACK`);
3. the S3 buckets `inkoptimum-fonts` and `inkmod-fonts` (`FONT_MANIFEST_WEB_URL`, `..._FALLBACK`).

So the catalogue works before anything of ours is published. Once our release exists, only our families are shown.
Families for scripts the reader cannot shape (the Indic scripts and Sinhala) are hidden; with the Russian interface
families with Cyrillic come first.

The web page first asks the reader to fetch the manifest and the files from the two GitHub sources
(`/api/fonts/manifest`, `/api/fonts/fetch`; needs the reader on a network with internet). On the reader's own hotspot
the browser tries the S3 addresses itself, because GitHub release assets carry no CORS header.

## Publishing our fonts (needs your account; not doable from the build sandbox)

1. GitHub repo `evoll/InkOptimum-fonts` with the source fonts as `fonts/<Family>/<Family>-<Style>.ttf|otf`;
   `lib/EpdFont/scripts/sd-fonts.yaml` points its downloadable sources there. The ready-made contents are in the
   archive `InkOptimum-fonts.zip` delivered earlier.
2. Run the "Release SD fonts" workflow (`.github/workflows/release-fonts.yml`). No AWS account or secrets are needed;
   the release is created with `--latest=false`.

`build-sd-fonts.py` also needs `lib/EpdFont/builtinFonts/source/NotoSans/NotoSans-Regular.ttf` as its fallback font; the tree does not carry it,
so the workflow fetches it from the fonts repository (for a local build copy it there by hand).

## Bumping versions

When `CPFONT_VERSION` or `FONTS_MANIFEST_VERSION` change (`cpfont_version.py` plus the copies in `SdCardFont.h` /
`FontDownloadActivity.h`), the release tag changes and the workflow publishes a new release; older firmware keeps reading its own.

To build locally: `python3 lib/EpdFont/scripts/build-sd-fonts.py --manifest --base-url "http://localhost:8000/"`.
