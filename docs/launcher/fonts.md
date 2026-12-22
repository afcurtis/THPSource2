# THPSource2: Vector fonts

Part of the launcher documentation; the index: `docs/LAUNCHER.md`.

## The set

"Vector fonts" in Graphics reads the player's unpacked `.FNT` files and matching screen-pack `*.PRE` copies, redraws the fonts that have repository
hints, and writes `Data\VectorFonts\<texture key>.png` plus `stamp.txt`. The set is built only by the "Upscale fonts..." button beside the checkbox
(above Upscaled textures; `Task::Kind::Fonts`), never at PLAY (2026-12-18); the checkbox is disabled until a set exists, the row shows its letters and
size, or "Update available" when the stamp is not current (another resolution or version). The button follows the stamp (2026-12-19): "Fonts up to
date" and disabled when it is current (a redraw would make the same set), "Update fonts..." when not. So **every change to what the set draws (glyphs,
hints, medals, PAUSED, a new picture) raises `kVersion`** (`vector_font.hpp`), or the button stays disabled and players keep the old set. PLAY uses whatever set exists. `OT_TEXTURE_PACK` puts
this folder first, so redrawn glyphs replace the same texture keys while the game's shadow, colour, scale and effects remain.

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
