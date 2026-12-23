# inkemu and mini-app (XtApp) compatibility

Source: github.com/ermakov-oleg/inkemu (MIT), an emulator and test harness for Lua apps written for the **stock
Xteink X4 Pro firmware** ("XT Licorice", API 2.33). We use three things from it (the third, since 2026-12-23, is its `ctx.ui` Lua library,
copied under its MIT licence into `lib/XtApp/ui`):

1. **The API description** (`docs/reference/api.md`, `differences.md`, `spec/deviations.md`): the exact limits and error
   codes of the official host, in some places measured on a real firmware (26112001).
2. **The conformance checks** (`tests/conformance`, 255 tiny apps with their expected results). They are a ready-made
   oracle for our `lib/XtApp` runtime, so we no longer have to compare by eye.

Nothing here decrypts or runs official encrypted `.xtapp` packages, and nothing will (docs/XTAPPS.md). inkemu itself only
runs unpacked app folders (`manifest.json` + `index.lua`), the same thing we run from `/XTApps/<name>/`.

## Measuring: `xtapp_conformance`

`test/xtapp_conformance/Runner.cpp` runs the checks through our runtime in the native test build:

```sh
git clone --depth 1 https://github.com/ermakov-oleg/inkemu.git /tmp/inkemu
cmake --build <build dir> --target xtapp_conformance
<build dir>/xtapp_conformance/xtapp_conformance /tmp/inkemu/tests/conformance            # every section
<build dir>/xtapp_conformance/xtapp_conformance /tmp/inkemu/tests/conformance 09 26 29   # chosen sections
XTCONF_DUMP=1 ...                                                                         # print the records of each check
```

It is a measuring tool, not a gate: the checks pin the official contract, which we implement only partly, so some checks
are expected to fail. It supports checks whose steps are `wait`, `tap`, `key`, `answer`; the rest are reported as skipped
(36 need helper files, 31 need pixels, 25 need network fixtures, 15 use `observe`). The skipped ones are not measured.

### Result (2026-12-15, API 2.33.2 checks)

| | ok | differ | skipped |
|---|---|---|---|
| before this work | 38 | 109 | 108 |
| after | 101 | 46 | 108 |

By section (after): 09 private storage 14/14, 14 network 11/11 (the 11 that run), 26 encoding and hashes 19/19,
25 system 2/2 (the 2 that run), 29 files 23/25, 12 clock/log 8/9, 05 frames 5/8, 06 drawing 8/15, 07 text 10/24,
16 `ctx.ui` 0/16, 03 device profile 0/1, 04 input 0/2.

## What changed in our runtime because of it

* `ctx.storage`: names `[a-z0-9._-]`, 1-64 bytes, no leading/trailing dot; 262144 bytes per write and 512 files, over that
  `limit_exceeded`; `remove` of an absent file is `true`; `list` is sorted; `size` of a bad name is `invalid_argument`.
* `ctx.files`: its own, wider name rule (1-128 bytes, capitals, spaces and UTF-8 allowed; no `/ \ : * ? " < > | ~`, no
  leading/trailing dot, no trailing space, no DOS device names); `append`; `read(name, offset, len)` (default length 65536,
  `invalid_argument` for a negative offset or a length below 1, `limit_exceeded` above 65536); `list` returns
  `{name, size}` items.
* `ctx.hash`: `md5`, `crc32` (signed 32-bit), `hmac_sha256`; every hash and encoder refuses input over 1 MiB.
* `ctx.base64`: `encode(bytes, {url=true})`, `decode` takes both alphabets, with or without padding, a length of 4k+1 is
  `invalid_argument`. `ctx.url`: `decode` keeps `+` and rejects a malformed `%XX`; new `query({...})`. `ctx.random:bytes`
  takes 1-1024.
* `ctx.clock:now()`: `revision`, `offset_minutes`, `date_sep`.
* `ctx:invalidate(arg)` and `ctx:defer_full_refresh(ms)` check their arguments; `ctx.system:act("refresh")`;
  `ctx.perf:info()` (counters this host does not measure read 0). A Lua prelude line used to replace `ctx.perf` with an
  empty stub; it is gone.
* `g`: `polygon` (3-128 points) and `polyline` (2-128) refuse bad point lists; text must be valid UTF-8, without
  right-to-left characters and at most 8192 bytes; new `g:pattern(x, y, w, h, {kind, density, color})`.
* `ctx.fonts:size(px, sample)`: `px` 8-96, a sample over 256 bytes or with invalid text is `invalid_argument`.
* `ctx.net:request`: upper-case methods only, `timeout_ms` 1000-60000, at most 16 headers, no CR/LF/NUL, a body on GET/HEAD
  refused, body over 64 KiB and URL over 1024 bytes are `limit_exceeded`, `save` must name a valid file;
  `keep_wifi` takes -1 to 2147483647.

**Behaviour that changes for existing apps.** An app that worked here only because we were lenient now gets
`nil, "invalid_argument"` (or `limit_exceeded`) where the stock firmware also refuses: lower-case HTTP methods, upper-case
`ctx.storage` names, files over 256 KiB in one write, polygons with fewer than 3 points, header names with spaces. Apps
written for the stock firmware already obey these rules.

## What is still different (from the failing checks)

| Area | Gap | Cost / decision |
|---|---|---|
| `ctx.ui` (§16, 16 checks, plus `ui` in `ctx.capabilities`) | not implemented at all: no controls, focus, layout | The largest gap: apps built on `ctx.ui` do not run. A subset (label, button, row, column, list, focus by arrows) would be a few thousand lines; not started |
| `font:layout`, `g:text_box` options (`overflow`, `line_gap`, `valign`, `italic`, `underline`, `strike`, bold width), line-break rules (§7) | text layout is simpler than the host's; metrics (`ascent`, `large` line height) differ | Needs the real device fonts; do after the on-device check of text |
| Command cap of 1024 per frame, `g` inactive after the callback, `g:image` argument errors, `src`/`invert`/`radius` options, `release()` result (§5, §6) | not enforced | Low value for apps that already run on the stock firmware |
| `ctx.files` case-insensitive names, `ctx.storage` and `ctx.files` as two separate stores (§29) | both are one folder `/XTApps/<name>/files/` here | Separating them would hide the data of existing apps; left as is |
| `ctx.log` argument checks, `ctx.input:edit` option checks and docked keyboard (`keyboard_h`) | we open a full-screen keyboard | Different input model |
| `ctx.device.model` (`x4_pro`), `screen.gray_levels`/`gray_still`, gray frames | we report `InkOptimum` and have no gray frames | Honest values; apps that branch on the model string need a compatibility switch |
| `ctx.lock`/lock-screen sessions (`interval_sec` clamp 30-3600, `net_interval_sec`), `on_resume`, `ctx.widget`, `ctx.crypto`, `ctx.nn`, `dialog:choose`, `i18n:t`, `input.keys/listen/gamepad` | partly or not provided | Not requested by any app we know of |
| Manifest `requires` and the `api` ceiling (a manifest asking for an API above 2.33 is refused by the stock host) | not checked | Cheap; do together with `ctx.ui` |

Nothing in this list was tested on a device; only the native runtime and the conformance runner were run.

## Keeping in step

`spec/contract.lock` in inkemu pins the contract tag (`api-2.33.2`) and section hashes. When it moves, re-run the runner
and compare the table above; the upstream log is `docs/UPSTREAM_SYNC.md`.

### Update 2026-12-23: `ctx.ui`
All sections: 135 ok / 31 differ / 89 skipped. Section 16: 30 ok, 4 differ (`field_option_type`, integers beyond 32 bits in
`layout_errors`, and `progress` and `skins_validation`, which need PNG decoding the test host does not have), 18 need
pixels or unsupported steps. PSRAM boards only (WORK_HISTORY 95).
