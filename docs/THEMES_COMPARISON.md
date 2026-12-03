# UI themes: InkOptimum compared with the reference firmwares (2026-12-03)

"Theme" here means the UI drawing layer (home screen, lists, headers, buttons hints); reader text styling is separate.

| Firmware | Themes | How selected | Notes |
|---|---|---|---|
| **InkOptimum** (this build) | **Optimum** (default, formerly "Grid"), Classic, Minimal, Lyra, Lyra Extended (3 covers), Lyra Carousel, RoundedRaff, Dashboard | Settings → Display, `uiTheme` (stored value 7 = Optimum, unchanged by the rename) | Optimum = Lyra look with a fixed 2×3 tile home (Browse, Search, Recent, Library, Apps, Settings; Plugins as a full-width 7th tile when the Plugins setting is on) and the Recent/Apps/Library screens reached from tiles. Default only for fresh settings; saved choices stay. |
| inkmod (upstream of ours) | Classic, Lyra, Lyra 3 Covers, RoundedRaff, Lyra Carousel, Minimal, Dashboard | same | the set we inherited; no tile home |
| CrossPoint | Classic, Lyra, Lyra 3 Covers, RoundedRaff, Cover Grid | `uiTheme` | Cover Grid = recent books as a cover grid on the home screen (only on boards with enough RAM); RoundedRaff is the rounded-card variant |
| CrossInk | Classic, Lyra, Lyra 3 Covers, RoundedRaff, Lyra Carousel, Minimal, Dashboard, Cover Grid | `uiTheme` (+ separate "recent books view" list/grid) | superset of CrossPoint and inkmod; Dashboard and Minimal come from here |
| Paperio | Classic, Lyra, Lyra 3 Covers, Lyra Carousel, Minimal | `uiTheme` | smallest set; Lyra family only |
| WitchHunt | Classic, Lyra, Lyra Tiles, Lyra Carousel | `uiTheme` + UI font size (default/large) | the most engineering around themes: shared layout helpers (HeaderLayout, ButtonHintStrip, TapTargets, HomeGridNav, CardTextFit, PanelMetrics) so touch targets and large UI text work in every theme. Lyra Tiles = tile home, the closest relative of Optimum |
| Papyrix | no drawn themes; `.theme` files in `/config/themes/` (light, dark, custom) | Settings → theme | A theme only holds colours (inverted mode, selection fill/text), margins, item height/spacing, and font choices (reader fonts per size); one fixed layout, many font-focused presets (Literata, Noto, OpenDyslexic, Arabic, CJK) |

## Reading the table

- **Common core:** every Lyra-based firmware has Classic and Lyra; the Lyra family (3 covers, carousel, tiles) is where most variation lives.
- **Tile/grid home** exists in three forms: Optimum (menu tiles), WitchHunt Lyra Tiles (menu tiles), CrossPoint/CrossInk Cover Grid (book covers). Optimum is the only one that adds the Plugins entry to its tile set automatically.
- **Our additions** over the pack: Optimum as default, Dashboard + Minimal (kept from inkmod), Lyra Extended wording for 3 covers.
- **Cover grid:** our Recent screen already has a cover-grid view (Settings → Display → Recent books: List/Grid, `RecentBooksGridActivity`, CrossInk-style) and it is the default now; what CrossPoint/CrossInk call the "Cover Grid theme" additionally puts that grid on the home screen itself, which Optimum does not (its home is the menu tiles).
- **Missing in ours, present elsewhere:** Cover Grid as the home screen itself, Lyra Tiles (WitchHunt; equivalent to Optimum), WitchHunt's shared touch-target helpers (a system-wide UI text size switch exists in ours too, inherited from inkmod), Papyrix-style user `.theme` files.
- **Not planned:** Papyrix's file-based themes (a different UI engine); evaluating Cover Grid for Optimum's Recent screen is the natural next step.
