# Hosting the downloadable SD fonts

The "Fonts" catalogue (device screen and web page) reads `fonts.json` and downloads `.cpfont` files over plain HTTP
(HTTPS stalls inside `esp_http_client` on the ESP32-C3; every file is CRC-checked before install).

## What the firmware uses

1. Primary: `http://inkoptimum-fonts.s3.us-east-1.amazonaws.com/sd-fonts-m<manifest>-b<cpfont>/fonts.json`
   (`FONT_MANIFEST_URL`, `src/activities/settings/FontDownloadActivity.h`; currently `sd-fonts-m1-b4`).
2. Fallback, tried only if the primary fails: the legacy bucket `inkmod-fonts` of the firmware this one descends from
   (`FONT_MANIFEST_URL_FALLBACK`). The web page does the same (`manifestUrlFallback`).

Both can be overridden with `-DFONT_MANIFEST_URL=...` / `-DFONT_MANIFEST_URL_FALLBACK=...`. Without our bucket the fallback keeps
the catalogue working; once it is filled the legacy bucket is no longer touched.

## One-time setup (needs your accounts; not doable from the build sandbox)

1. GitHub repo `evoll/InkOptimum-fonts` with the source fonts as `fonts/<Family>/<Family>-<Style>.ttf|otf` (the layout of the legacy
   `inkmod-fonts` repo). `lib/EpdFont/scripts/sd-fonts.yaml` already points its 13 downloadable sources there.
2. S3 bucket `inkoptimum-fonts` in `us-east-1`, public read (bucket policy `s3:GetObject` for `*`; "Block public access" off), no
   website hosting needed.
3. Repository secrets `AWS_ACCESS_KEY_ID` / `AWS_SECRET_ACCESS_KEY` (write access to that bucket only).
4. Run the "Release SD fonts" workflow (`.github/workflows/release-fonts.yml`). It builds everything with `build-sd-fonts.py --manifest`
   and syncs `sd-fonts-m1-b4/` to the bucket.

The ready-made contents of the fonts repository, the bucket policies (public read, CORS for the web page) and a step-by-step
deployment guide are in the separate archive `InkOptimum-fonts.zip`.

`build-sd-fonts.py` also needs `lib/EpdFont/builtinFonts/source/NotoSans/NotoSans-Regular.ttf` as its fallback font; the tree does not carry it,
so the workflow fetches it from the fonts repository (for a local build copy it there by hand).

## Bumping versions

When `CPFONT_VERSION` or `FONTS_MANIFEST_VERSION` change (`cpfont_version.py` plus the copies in `SdCardFont.h` /
`FontDownloadActivity.h`), the prefix changes and the workflow publishes under the new prefix; older firmware keeps reading its own.

To build locally: `python3 lib/EpdFont/scripts/build-sd-fonts.py --manifest --base-url "http://localhost:8000/"`.
