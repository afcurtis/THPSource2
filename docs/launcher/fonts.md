# THPSource2: Vector fonts

Part of the launcher documentation; the index: `docs/LAUNCHER.md`.

## The set

"Vector fonts" in Graphics reads the player's unpacked `.FNT` files and matching screen-pack `*.PRE` copies, redraws the fonts that have repository
hints, and writes `Data\VectorFonts\<texture key>.png` plus `stamp.txt`. On in Enhanced and a new file, off in both originals (2026-12-25). The set is built by PLAY when the setting is on and
there is none (after the true-color textures, in the same "Preparing" window; a failure is logged, the game starts without the set, and it is not tried again in that run of the launcher), or by the
"Upscale fonts..." button beside the checkbox (above Upscaled textures; `Task::Kind::Fonts`); before the first set the row says "Made the next time you play", after it its letters and
size, or "Update available" when the stamp is not current (another resolution or version). The button follows the stamp (2026-12-19): "Fonts up to
date" and disabled when it is current (a redraw would make the same set), "Update fonts..." when not. So **every change to what the set draws (glyphs,
hints, medals, PAUSED, a new picture) raises `kVersion`** (`vector_font.hpp`), or the button stays disabled and players keep the old set. PLAY uses whatever set exists, also one of another resolution or version. `OT_TEXTURE_PACK` puts
this folder first, so redrawn glyphs replace the same texture keys while the game's shadow, colour, scale and effects remain.

**Skip** (2026-12-26): the "Preparing" window of PLAY has Skip once it has run 5 seconds (`Task::skip_from`: a fast PC never sees it), which asks first (the work goes on behind the question; when it ends first the game starts). Skipped, the game starts
with the true-color pictures written so far and without the vector fonts; neither set has its stamp, so the next PLAY goes on: the textures from where they stopped, the fonts from the
start. `Task::skip`, `vector_font::Progress::cancel`; `--page preparing`, `preparing:skip` and `preparing:early` (before Skip shows) draw the window.
**Time** (4x, 2026-12-26): 3.4 s on 12 threads, 8.7 s on 2 (11.3 and 26.7 before, 80% of it `calibrate_rim`, before the bar moved: 151 tries of the rim a font, each measuring every
pixel against every segment). It now stops a try that cannot win and passes over segments out of reach; the set is byte for byte the same.

The set is rebuilt for the current screen scale. Fonts without a hints file keep their original traced or exact bitmap. TIME and SCORE
have drawn hints in F7 for the clock and score digits. LTISYMBOL has none: its glyphs are S G J K, arrows, diagonal arrows and a red plus, not pad
symbols, and the pad-symbol hints written for it in F7 (removed 2026-12-18) replaced arrows with the wrong shapes.
TIME's 4 (open at the top, no diagonal), 9 (no bottom bar) and colon (small dots 7 rows apart) are not INGAME1's shapes: `family.py` draws them
from TIME's own designs (`TIME_OWN`, 2026-12-20, version 18). With INGAME1's they failed the faithful measure and the set kept the originals.
MAINF's period is a rounder dot placed in its frame (`family.py` `PLACED`, version 19): INGAME1's dot fitted to its core measured 0.79 against the
drop shadow's corner. **The seven added glyphs** (59..65: ( ) < > tick up down, the 64-bit game's Extended font characters) are made by one
function for the game and the launcher, `runtime/font_extension_glyphs.hpp` (2026-12-20, version 19): `outlines.ADDED`'s polygons sized to the
font's 'A' body, leaned 0.2, with a rim as wide as the 'A''s on each side. Until then the launcher drew its own 2-pixel strokes with no rim while
the game had added a rim, so the set's keys for them never matched what the game uploaded. INGAME1 draws them from `outlines.py`, the other
fonts from `family.py --only 59-65`, which fits the designs to the Python copy of the same pictures (`added_glyphs`; keep the two alike).
S2TRICKS keeps all seven and S2FONT3 its up and down as the game's pictures (`exact`, the `skip` sets): S2TRICKS's letters stand in a
filled dark cell no rim copies (0.66 to 0.75), S2FONT3's arrows measured 0.78 and 0.80. `family.py FONT --only LIST` rewrites only those lines in the file's own slant: a whole rerun moves every glyph (the measured slant has drifted).
`sheet.sh "" "" MAINF` draws one font (15 s, all of them a minute); `<FONT>_fit.txt` has every glyph's measure.

**A drawn hint can still fall back.** `font_redraw::draw` keeps the original bitmap of any glyph whose drawn outline places under 80% of its area
(`Faithful::kMinDrawn`); the set then holds a trace of the original under that key, with no warning. The `_redraw.png` sheets draw every hint
whether it passed or not, so they can show a redrawn glyph the game never gets: read the sheet script's "N of M redrawn; worst ten" on stdout,
where `EXACT` marks a glyph that kept its original (a hint of `exact`, or a failed measure).

## Arcade's medals

The set also holds Arcade's three medal pictures (PROGRESS, THPS4's contests) (S2MEDAL1..3.BMP), redrawn by `core/medal_redraw.hpp` (2026-12-18): a coin shaded as metal with a raised
number, bronze browner than the game's, at the set's scale. They replace the game's 64 x 32 textures by their keys (fixed: the PC disc's bitmaps as uploaded,
found with `OT_TEXTURE_DUMP` on the Competition list, since retired). With Vector fonts off the game's own medals draw. `opentony_vector_font_test --medals OUT` writes them at 8x.

## The pause menu's PAUSED

The set also holds the pause menu's blue "PAUSED" title (one 256 x 32 cutout texture, key `c9f4eea8f5631250`, found in the test install's texture dump),
traced by `core/paused_redraw.hpp` (2026-12-19) from the player's own `PAUSED.BMP` (130 x 18, 8-bit, beside the fonts): the outline and the dark body are
two Gaussian-weighted masks cut at one half, the colours the same field over each mask's pixels, so the shapes and shading stay the game's and only the
stairs round off. A designed lettering was rejected ("looks nothing alike"). No `PAUSED.BMP`: no title in the set. Vector fonts off: the game's own.
`--medals OUT PAUSED.BMP` also writes it (`paused.png`, 8x). Drawn at most 4x (1024 x 128, `paused_redraw::kMaxSide`): the game refuses a pack
picture with a side past 1024 (`kPackMaxSide`), and at the set's 9x it fell back to the game's own (version 16). The bitmap's P and D touch its edges (the game's own title is cut flat there): the trace leaves a 2-pixel clear margin each side so
the outline closes round them (version 17). Any new picture in the set: its texture
side x scale must stay within 1024.

## The style and hints

`core/font_style.{hpp,cpp}` measures rim, fill and glow colours from the player's fonts. `core/font_redraw.{hpp,cpp}` draws the hints as closed
outlines and renders the font's measured style. The embedded hint files are `core/font_hints/*.txt`; `scripts/play/fonts/outlines.py` rewrites
INGAME1's outlines and `scripts/play/fonts/family.py` rewrites the other font families from the common INGAME1 designs.

The raster is 16 samples per glyph pixel. Redrawn outlines are accepted only by the faithful measure: designed outlines must place at least 80%
of their opaque area against the original, while fitted outlines also check shape intersection and fill colour against the original.

## Sheets and play checks

`bash scripts/play/fonts/sheet.sh` builds and writes the font sheets under `build/play/fonts/sheet/`. It writes original and redrawn 6x pictures,
the worst glyph report and each font's fit text. `opentony_vector_font_test --build FNT_DIR OUT SCALE` rebuilds the set directly.

## Launcher titles

Graphics > Game font titles is an opt-in preview of F9. It draws page titles and the home-card names with redrawn S2FONT1 glyphs from the player's
unpacked game files. Other launcher text stays in the system font. Turn it off to compare; without S2FONT1.FNT, the launcher keeps its system font.

## Facts from the plan (fonts.md F1 to F7, moved here 2026-12-22)

Numbers of the day they were measured; the sections above win where they differ.

- **The copies in .PRE (2026-12-17, the person saw no vector font in Arcade):** the PC game draws fonts out of the screens' packs, not only the loose
  `.FNT`s: `PANEL.PRE` (every level: INGAME1, S2TRICKS, TIME, SCORE), `LEVELSEL`, `CARSEL`, `CRESEL`, `OPTIONS`, `PLAYER`, `MAINMENU`, `MULTISEL`,
  `CREATE`, `EQUIPSEL`, `STATEDIT`, `TRICKSEL`.PRE. 11 fonts have one copy that differs from the loose file (MAINF two): other palettes and pixels, so
  other keys (the census index has all of them: in-level keys first seen as `pc-L0`, menu ones `menu-career-hangar`). F1's "every glyph is in the census
  with exactly that key" was true and missed that a second key is drawn too. `vector_font::build` now reads every `*.PRE` beside the `.FNT`s
  (`pre_files`, the format of `tony/assets.py` PreArchive), adds each copy that differs, a key once: 1210 pictures. A copy's style is measured from
  its own palette; S2FONT1..3's copies measure none and keep the original look (not a failure: only a loose file's failure stops the stamp).
  Check: `opentony_vector_font_test --build FNT_DIR OUT SCALE` (counts, seconds), then `scripts/play/shots/level.py TAG 3 500 480 OT_ARCADE=1
  OT_TEXTURE_PACK_LOG=1 OT_TEXTURE_PACK=Z:...` (no 16x16 `missed 2d` under the Arcade menu; the run does not finish, the output still has the log).
- **A glyph's texture key (F1, checked):** the texture is the glyph's own width (record word 3, low byte) by its rows (word 1, low byte), each
  padded up to the next power of two (no minimum: 2 x 2 happens) with 0x0000 texels; texel = palette entry of the 4-bit index (low nibble first,
  row stride = word 0 x 4 pixels), entry 0x0000 -> 0x0000 (transparent), any other PlayStation colour `0bbbbbgggggrrrrr` -> `0x8000 | r<<10 | g<<5 | b`
  (the STP bit is dropped); format ARGB1555 (2); key = `texture_key_hash.h` over that. `scripts/play/fonts/glyph_keys.py` computes all 954.
  Checked: every glyph of the 14 letter fonts (754) is in the full census dump with exactly that key except s2menu1 glyph 52 (never uploaded;
  not drawn). So the CLUT slot a font gets does not change the key: the file's own palette is uploaded. The 754 keys are all different (a key
  names one font and glyph); only s2skata2 repeats keys among its own pieces.
- **How a glyph is drawn (F1):** `RenderKit::sliced_draw` makes one quad of the glyph's width x rows times the font scale (12-bit) in the
  512 x 240 layer, UVs 0..w-1 and 0..h-1 of the padded texture (the padding is never sampled, except by the filter at the edge). Textured 2D
  draws are bilinear and clamped (`DrawKit::general_polygon`, `OT_HAL_DRAW_FILTER`; `OT_HUD_FILTER=sharp` keeps whole texels). The scale effect
  (the pulsing line) only changes the quad's size. The shadow is the same sprite again (`FontTools::draw`): shadow flag, PSX blend mode 2
  (subtract), colour white, offset by the font's shadow x, y times scale; so one pack picture serves letter and shadow, and its alpha must
  be the glyph's shape (cut-out: 0 or 255 is what the original has).
- **The census (F1):** from texture dumps, not a print in `FontTools::draw`: a run's `seen.tsv` lists the keys it drew, and the keys name the glyphs
  (`glyph_keys.py FNT_DIR --census OUT` over `scripts/texture_census.py OUT --only REGEX`). No game code was changed.
- **Pictures larger than 640 x 480 headless (F3):** `scripts/play/qs/shots.py` with `OT_VIDEO_SHOW=1 OT_WINDOW_MODE=windowed OT_WINDOW_SIZE=1280x960
  OT_INTERNAL_RESOLUTION=window` (without SHOW the window stays 640 x 480 whatever the size); its Xvfb screen is 1280 x 1024, so a 4K picture needs
  the script's `-screen` made larger. A set made by hand for a run: `OT_TEXTURE_PACK=Z:\...` (`tony.standalone_warehouse._wine_z_path`). Crops side by
  side: `build/play/fonts/f3/crop.py` (RGBA PNGs); font sheets: `build/play/fonts/f3/sheet3.cpp` (copy what is kept into `scripts/play/fonts/`).
- **INGAME1's style (F4, measured, `font_style::measure` + `font_redraw::prepare`):** body 12 rows; rim colours (luminance <= 10 of 31, 57-100 % of their
  pixels touch the outside; the fill's 7-26 %) 8420 8821 8c63 9084 98c6 a0e7 ad49. The counters and the gaps between strokes are rim colours, not
  transparent: the shape is the body (the fill pixels), the rim the body grown outward. Rim runs from the outside in: left 1.08, right 1.17, top 1.13,
  bottom 1.29; drawn across the outline with a square pen that is 0.62 wide, offset (0.14, -0.07) (fitted to the opaque pixels: the runs are
  horizontal and vertical, a slanted stroke's run of 1 is about 0.7 across). Slant -0.190 (x per y down; weighted median of the long upright edges).
  The chrome is lit across each stroke as well as banded (rows run bright on a stroke's left to dark on its right): the colour is fitted (least
  squares) as row stop + light x n.x + light y n.y, n the outward normal: fill light x -18, y -25 (8-bit levels per unit: brighter up and left),
  stops by row aaafb6 aaafb6 9a9da9 979ba6 979aa6 999ca7 969aa5 9599a4 9598a4 989ca6 838391 838391; rim 40 41 45, light y -9. A row gradient alone
  (row means) is a flat grey: the light is what reads as chrome.
- **The fitter (F4, `core/font_redraw.{hpp,cpp}`):** points = every unit edge's middle plus each pixel corner whose two runs are both >= 2 (without the
  corners, a tolerance above 0.5 eats a 3 x 2 dot's sides); Douglas-Peucker at `tol` 0.6, then a merge pass (two pieces whose points fit one line within
  tol). Edge = a piece >= `long` 2.5 that is >= `straight` 5 or ends in a turn >= 70 degrees, the turn measured across a corner cut <= `chamfer` 1.6 (else
  a small rectangle's 45 + 45 degree cuts make it a bowl); edges are least-squares lines with only the end points trimmed (trimming a stair's own points
  leans every slanted line upright), snapped to horizontal (10 degrees), upright or the slant (lean within 0.15). Edges meeting: sharp at the crossing;
  a short cut between them: sharp; else a Hermite curve through the run. Hints file `core/font_hints/INGAME1.txt` embedded by
  `cmake/opentony_font_hints.cmake` (configure time, a changed hints file reconfigures): K `tol 0.4`; the four umlauts `exact` (their two dots are one
  run of fill told apart by shade only: any shape makes them a bar). `_fit.txt` from `sheet.sh` names the vertices (`L.V`) hints use.
- **The faithful measure as built (F4):** a pixel-exact IoU cannot reach 0.9 on a correct redraw of a 12-px slanted glyph: straightening a stair flips
  about half its edge pixels (the A: 0.84 with nothing wrong). So a differing pixel counts half when the other picture has its value in a 4-neighbour
  (a half-pixel shift) and whole otherwise (a stroke lost or added); bar 0.9. Colour: the colour drawn at each original fill pixel's centre within its
  3 x 3 fill neighbours' luminance range +- 2 of 31; bar 0.8. Result: 53 of 59; worst: the apostrophe (40) 0.877 and Ç (50) 0.899 fall back to exact,
  then 23 0.902, 39 0.919, 28 0.921, 38 0.923.
- **F4b (hints grammar):** `corners round` (font line) makes every corner between two edges a fillet of `radius`, clamped to 0.45 of either edge;
  `sharp L.V` keeps one. A loop of a pixel or two (it used to simplify to two points, a line of no area: A's counter vanished) is a smooth ring
  through all its points, dumped as `L.* small`. `grow L d` moves loop L's points d outward from its centre (A's counter 0.45, %'s ring 0.4; the
  rim grows into a hole, so a 1-pixel counter needs it). Lowering `tol` below 0.4 makes strokes wobble (K, 8, ß at 0.3-0.4): use `smooth L.V` on a
  spike's end vertex instead (K 0.11, 4 0.3, 8 0.4). Left as they are: M's top, Z's left ends, ß (all read fine at play size). X (23) falls to exact
  with round corners (0.894).
- **F4b round 2:** `bowls D` (font line): a piece <= D long at 25-65 degrees whose neighbours meet at 60-120 degrees is not an edge, and a joint
  of 1-2 pieces between two such edges is one cubic a -> 0.55 toward the crossing -> b (a round corner over the whole cut). INGAME1's cuts are
  5.7-6.4 long, so 7. `tol` 0.4 on the digit 0 made its counter lumpy (removed). K stays soft at the stem whatever the sharp hints.
- **F4b round 3 (glyph hints):** `radius R` (the glyph's fillet radius; for a bowl corner also how far back along both edges the curve starts),
  `flat L.P` (edge P level), `dent L.P D` (a vertex at the middle point of piece P, numbered before the dent, moved D inward, outward when
  negative; its pieces become curves; the later vertices renumber and the dump shows the new numbers). Used: O, 0 radius 2, C 2.5, N 1.5, B dent
  0.1 0.8, M flat 0.0, 4 dent 0.3 -1.1 with sharp 0.4 0.3 (tol 0.4/0.5 and flat made the 4 a blob).
- **F4b round 4 (grammar, Opus 5.5 high):** the round-3 faults had two causes: Douglas-Peucker at tol 0.6 merged 1-pixel structure (M's flat
  peak and its 45-degree cut became one slanted line; Z's inner corner and its 1-pixel corner cut vanished), and curves overshot the body's rows (M
  0.5..11.24, the 1 from -1.0 for rows 0..10, the 4's foot a 2-pixel nub: "floats"). Fixes, all in `font_redraw.cpp`: `flats 4` pins both
  corners of a horizontal run of 4+, of 3+ on the body's top or bottom line or between two turns the same way (a plateau or trough; a stair's
  step turns one way then the other, so diagonals' 3-pixel steps stay free), and an upright run's end where a 1-pixel cut parts it from a flat;
  the simplification keeps pinned points (sections between them). Every shape is kept in the body's rows (a line crossing the top or bottom is
  cut where it crosses, keeping its slope; curves clamped) and the picture's columns. `italic`: an edge between upright and the slant, near
  the slant or within 0.06 of upright leans at the slant (D, O, P, R right sides were upright); one leaning the other way (A's right leg)
  keeps its lean. `parallel 12`: a loop's diagonal edges within 12 degrees take their weighted mean angle. `straight 3` (font): short sides
  (X's legs) are edges, not bowl curves. The slant is measured with the font's numbers only (glyph hints and flats moved it: -0.158..-0.195).
  Glyph hints: `stem L.P` (a piece at the slant however short: 4's stem to the line, +, K's foot, $), `straight L.V L.W` (vertices between
  dropped, one line: K's arm), `notches` (a 1-pixel notch filled: K, the box). A dent's pieces are now lines through the dent (a crisp V; as
  curves B's side waved). `straight` and `dent` number vertices as the fit before them; the rest as the dump prints. Every round-3 vertex hint
  was renumbered or dropped (the grammar now does M, Z, 8, Q, G). `scripts/play/fonts/zoom.sh INGAME1 OUT.png N...` draws the fit over the
  pixels at 24x; `sheet.sh` also writes `<FONT>_text.png` (text set on its baselines, original above the set). Left as is: Q's tail is a
  2-pixel nub on the counter floor (the original's), X's right leg wider than its left (the original's), the umlauts exact.
- **F4c (drawn letters, 2026-12-17; the person approved shipping drawn outlines in the repository):** glyph hint `draw M x y L x y C ... Z`
  (`font_redraw.hpp`): closed outlines, even-odd, drawn upright in a capital's frame (body rows 1..10: top y 1, baseline y 11, x = the picture
  column at the baseline), leaned by the measured slant (-0.195) about y 11 and moved down base - 12 rows (`fit()` returns them; no fitter).
  Loops of a glyph must not overlap (even-odd would punch a hole): a mark joined to a letter is spliced into its outline (Ç's cedilla, $'s bar).
  Holes under ~2 px draw all rim colour (dark): that is how %'s rings and ß's slit read. A drawn glyph passes the faithful measure on IoU >= 0.8
  alone (`Faithful::drawn`): it is meant to differ. The design (`outlines.py`): stems 4, bars 2 at rows 1-3 / 5-7 / 9-11, bowl corners 3.2,
  counters 1.2, square corners 0.35, fillets 1.08 x a circle's; the font's Λ (A, M) is a diagonal left leg and a near-upright right one; W is M
  turned half round, 9 is 6 turned. Measured by deshearing the body runs: x - 0.19 * (11 - y). Umlauts are two dots now (were exact).
- **F5 (glow fonts drawn, 2026-12-17):** THPS2's fonts are one lettering family: `family.py` puts INGAME1's designs (outlines.py) in each font's
  frame, measured from its core (colours of level >= `core`, font_style::level = (2r+3g+b)/6 of 31): S2FONT2 stands on 16, top 3 base 13, x1.15,
  slant -0.25; S2FONT3 15, 1-13, x1.20, -0.15; S2SKATA1 13, 1-11, x1.10, -0.225; S2PARK1 7, 1-6, x0.575, -0.275. Per glyph dx and width
  (0.85-1.15) fitted to the core (IoU; < 0.6 stays exact); corner radii x1.5 (S2PARK1 x1.2). Hints grammar: `core N`, `glow`, `frame CAP PIVOT`
  (drawn coordinates for a glyph standing on CAP, leaned about y PIVOT; INGAME1 default 12 11). Glow style (`Style::glow`): the rim round
  (Euclidean, not the square pen) and coloured by distance from the body (`glow_profile`, half-pixel bins); the fill by depth (`depth_profile`)
  instead of row stops and light (the originals are yellow in a stroke's middle, orange at its edge). S2PARK1 is a rim font (no `glow`). Glyphs
  not designed (S2FONT2 45 heart, 48 underscore) are `exact`. Stamp kVersion 8.
- **F6 (2026-12-17):** family.py frames (stands on, top-base, width, slant): MAINF 18, 1-15, x1.325, -0.200 (core 13); S2FONT1 22, 1-19, x1.450, -0.225 (core 13);
  S2TRICKS 14, 0-12, x1.250, -0.200 (core 12). Rim style, no `glow` (`"rim": True` in FONTS). S2MENU1 (core 10, x0.55) mean IoU 0.50, S2BIO 0.41: not drawn. Stamp kVersion 9.

**The launcher's own letters.** Segoe UI (or the fallback) has no Japanese, Korean or Chinese: `App::letters_tick` merges the system's font for a script (`ui_fonts.hpp letters_font`) into the launcher's fonts once a song's title or
band needs it (`letters_in`).
