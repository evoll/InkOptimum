# Optimum skins

Copy a `.json` file into `/.inkoptimum/themes/` on the SD card. With the Optimum theme selected, Settings > Display
shows a "Optimum skin" row (only when at least one skin is present). The file name without `.json` is the skin name
(letters, digits, space, `_`, `-`, `.`, up to 31 characters).

A skin changes only the home menu grid; colours, fonts and all other screens are not affected. Every key is optional
(missing keys keep the built-in value) and is clamped to the range shown. A broken file falls back to the built-in look.

| Key | Range | Default | Meaning |
|---|---|---|---|
| `columns` | 1..3 | 2 | buttons per row (a partly filled last row shares the full width) |
| `columnGap` | 4..24 | 10 | horizontal gap, px |
| `rowSpacing` | 0..24 | 10 | vertical gap, px |
| `maxCellHeight` | 40..120 | 80 | tallest button, px (buttons shrink to fit the screen, never below 40) |
| `cornerRadius` | 0..20 | 10 | corner radius, px |
| `innerPadding` | 6..24 | 14 | space between border and icon/label, px |
| `selectedBorder` | 1..3 | 2 | border thickness of the selected button, px |
| `iconSize` | 0, 24, 32 | 32 | 0 hides icons; other values snap to 24 or 32 |
| `labelSize` | `small`, `normal`, `large` | `normal` | label font |

Samples: `optimum/compact-3col.json`, `optimum/large-1col.json`, `optimum/flat.json`.
