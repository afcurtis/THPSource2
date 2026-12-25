# THPSource2 launcher: Upscaled and true-colour textures

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## Upscaled textures

Plan: `docs/plans/textureupscale.md` (THPS2 docs). The game draws a larger picture for a texture whose key (a hash of its texels) has a PNG in
`OT_TEXTURE_PACK` (the GL backend, `sdl_video_gl.cpp`). The launcher makes that set from the dump, by each key's class in the class table (`world` or `2d`):

    THPSource2.exe --upscale-textures [--model3d NAME] [--model2d NAME] [--scale 2|4] [--alpha model|bicubic] [--keys FILE]
                            [--dump DIR] [--table FILE] [--out DIR] [--tool EXE] [--models DIR]

`NAME` is a model in `--models` (`NAME.param` + `NAME.bin`, run by the ncnn tool over a folder at a time), `nearest` (built in, no tool) or `none` (that class is
left out). Defaults (the person's pick, T4.5): `ultrasharp-4x` for the world, `nearest` for 2D, the model's alpha, 4x, `Data\TextureDump`, `Data\Upscaler\texture_classes.tsv`, `Data\Upscaled`,
`Data\Upscaler\upscayl-bin.exe`, `Data\Upscaler\models`. Progress goes to the console it was started from and to `Logs\upscale.txt`; the exit code is 0 when
every selected texture was written. It opens no window and makes no SDL call.

The pipeline is `core/upscale.cpp` (portable; PNGs through `core/png.cpp` on zlib), natively tested by `opentony_upscale_test` with a stub model. Per texture:
world textures under 16 a side are left out (2D ones never are); transparent texels take their neighbours' colours (bleed); a 16-texel border is added (tiled for a
texture drawn wrapped or of unknown wrap, edge-repeated for a clamped one); each class goes through its model in batches of 400 (colour as RGB); the border is
cropped; 2x is the mean of 2 x 2 of the 4x result; each original texel's area gets the original's mean colour back (models drift); a world texture's alpha goes
through the model as a grey picture (or bicubic), a 2D texture's by nearest (a glyph keeps its outline). `stamp.txt` names the tool (file name and size), both
methods, the scale, the alpha method, the pipeline version and the class table's hash: a run under the same stamp skips what is there (a stopped run resumes),
another stamp removes the old set first, except when only the class table's hash differs: then a texture stays while its key is in the new table with the
class it was made with (`classes.txt` beside the stamp, written every run; a set older than that file keeps every key still in the table), so a table that
gained rows costs only those rows. Add rows with `scripts/texture_classes.py CENSUS --extend` (keeps every row as it is) from a census of the new runs only
(`scripts/texture_census.py OUT --only '^thps1-'`: a `set` run uses the x86-64 build). THPS1's Warehouse is THPS2's (no new key); the other eight added
764 keys, all `world`. The launcher's button runs it after the download and the census (below).

With "sharp menus and HUD" on, a replaced 2D texture is snapped to its picture's texels, not the original's (`u_sharp` takes the real size).

**The button** (T5; `app/upscale_task.cpp`, `core/upscale_setup.cpp`). Graphics > "Upscale textures..." opens the Upscale Textures window: the status (the upscaler
installed or not, the game textures found, the upscaled count and MB), the scale (4x for 1440p and 4K, 2x for 1080p, with the disk estimates of `estimate_bytes`, about 800 MB
and 210 MB, and 385 and 102 more with THPS1's Dreamcast disc, 76 / 20 with THPS3's, 62 / 16 with THPS4's; "Recommended for your display" on 4x when the launcher's resolution, or the desktop's, has 1440 lines or more, else on 2x, and with no set yet the
window opens on that one), the components (the tool and the chosen world model, their licences, the download size), Start (Update once a set exists)
and Delete. Start runs, in the task window with its progress bar (download MB, census step of the runs to do, textures upscaled of the run's total, from the
pipeline's `progress` callback) and Cancel:

1. **Download** what is missing into `Data\Upscaler` with Windows' own `curl.exe` (the zip unpacked with `tar.exe`, `LICENSE-upscayl-bin.txt` kept beside it),
   each file checked against its pinned size and SHA-256; a wrong one is deleted and named.
2. **The census**: every run of the shipped recipe (`re/config/texture_census.yml`, 203 runs: every level in both texture modes, THPS1's nine levels in both (`set: thps1`, OT_LEVEL_SET; runs 168..185), the imported discs' levels (below), every skater and look, the
   menus), `Build\opentony_spike.exe` started directly with no window (`OT_TEXTURE_DUMP` and no `OT_VIDEO_SDL`: recorded-only video), a lockstep clock and the
   session limit, each run into `Data\TextureDump\runs\<name>\` with its own empty saves and config folder (a career run never touches `Saves\` or the player's
   options), several side by side, the environment the launcher's own minus every `OT_` / `OPENTONY_` variable (`run_isolated`). A run that writes `session.done`
   and does not exit is ended 15 s later (seen under Wine since T3); one that runs 20 minutes is ended and counted failed. The runs' dumps are merged into
   `Data\TextureDump` (a dump there already, from Debug mode, is kept; a known key's use, wrap and mod2x are widened as `scripts/texture_census.py` merges), then
   `census.done` holds the recipe's hash and `runs\` is removed. A finished census is not run again; a stopped one goes on from the runs it finished.
   **New runs are appended to the recipe, never inserted**: `census_hash(n)` is the hash of the first n runs, so a `census.done` of an older recipe names how many
   runs it covered (`census_runs_done`) and only the runs after them go, merged into the dump there (2026-12-13: 168 -> 186, THPS1's levels; the window then
   says "Update available: new textures" and Update takes a few minutes). A run of THPS2's set hashes as before the level set existed.
   **An imported THPS3 / THPS4 PSX disc's levels** (2026-12-21: `set: thps3|thps4`, 17 runs after the 186, PSX textures, `OT_IMPORT_DIR` = `Data\Imported`) run only
   while that disc is imported (`census_sets`, `ps1_levels_imported`): `census_base()` (186) is every player's runs and `census_hash()` theirs; census.done's later
   lines `set<N> <census_set_hash(N)>` name the discs done, so a disc imported after a census shows "Update available" and Update runs its runs alone
   (`census_todo`). Their 1,660 keys (all `world`) were classified from the person's USA discs (`scripts/texture_census.py OUT --only '^thps[34]-'` with
   `OT_IMPORT_DIR` set to an install's `Data\Imported`, then `texture_classes.py --extend`); another region's disc would add keys no row has (left original).
   **THPS1's Dreamcast disc** (2026-12-24) has no runs: the import holds every texture's picture under its key (`levels\`, `skaters\`, `items\`) and a deck's board in play is a bitmap whose key can
   be worked out (`board_key`), so `add_disc_textures` copies those the class table knows into the dump, in their own colours and 8-bit alpha, after the runs. `dreamcast.done` in the dump holds a hash of
   the import's file names (`disc_mark`): another import's shows "Update available". Their 1,319 rows (all `world`, evidence `disc:wrap` or `disc:clamp`: repeated by some face or not) are written by
   `texture_classes.py --disc` (its docstring); 28 more keys are textures of the PC game's too and keep their rows. **After any change of `psx6_convert.cpp`'s output or `pvr::reduce_colours`, write them again.** THPS1's
   own runs keep giving the PC game's files (they do not set `OT_PARK_UNLIMITED`), so a set serves both choices of Texture set.
   A created skater's own textures (its parts, baked from the player's part and colour choices, and its 20 decks) are not in the census and stay original by
   design (decided 12-03: covering the default colours alone would add census runs for every player and still miss any recoloured part).
3. **The pipeline** above, by the person's pick (`re/config/upscaler.yml` `chosen`), with the class table written from the copy compiled into the launcher
   (`Data\Upscaler\texture_classes.tsv`, byte for byte the repo's, so a set made before keeps its stamp).

The recipe, the class table and the pins are compiled in from `re/config` by `scripts/make_upscale_tables.py` (`core/upscale_tables.inc`;
`tests/test_upscale_tables.py` keeps them equal). The same steps from a console: `THPSource2.exe --download-upscaler`, `--texture-census [--game DIR]`
(both into the install's folders; progress on the console and in `Logs\upscale.txt`), then `--upscale-textures`.

**The checkbox** "Upscaled textures" (`[Graphics] UpscaledTextures`, off by default) sets `OT_TEXTURE_PACK` = `<install>\Data\Upscaled` at the next PLAY when a set
exists there (`stamp.txt`) and textures are smooth with texture detail on (mip maps: without them a replaced texture shimmers when minified); greyed with a hint
otherwise. Unticking only stops the game reading the set. When an upscale run finishes the launcher ticks it (when the smooth filtering it needs is on) and says
"Upscaled textures are ready." in the footer. The Original PC and Original PSX presets switch it off; Enhanced switches it on once a set has been made. A pack named in the
launcher's own environment (the test `.cmd` files of T2 to T4.5) still wins over the setting.

## True-colour textures

Plan: `docs/plans/graphics2[complete].md`, G5. The PC port's level textures (`newtex\`, 1,458 files) and some skater parts (`newbmp\`) are 24-bit bitmaps, but `TextureKit`
(`upload_rgb_pixels`, 0x004d9310) writes them into a 16-bit 1555 surface, five bits a channel, and the backend stores that as it is. `core/true_colour.{hpp,cpp}` reads each
24-bit bitmap of `Data\Unpacked\data\newtex` and `\newbmp` (up to 256 a side, bottom row first, the key colour R > 0xf7, G = 0, B > 0xf7 written as black with alpha 0), builds the
1555 surface the game builds, takes its key (`src/hal/texture_key_hash.h`: the same hash the dump and the pack use) and writes the bitmap's own 8-bit texels as
`Data\TrueColour\<key>.png`, opaque unless the bitmap has key-colour texels. No dump and no census are needed: the key comes from the file. The GL backend's texture pack then draws
that picture for the texture (the cut-out class is taken from the original, so fences keep their edges). About 1,500 files, 38 MB, 10 s through WSL (a few seconds native); a bitmap
that no level loads (the park editor's and Bullring's unused ones) writes a file nobody asks for.

**The upscaler starts from them.** `upscale::Options::originals`: a `<key>.png` there of the dump's size is the original the pipeline bleeds, pads, upscales and colour-matches
instead of the dump's 15-bit one. The button (`run_upscale_task`) makes `Data\TrueColour` first when it is missing or old and passes it; `--upscale-textures` uses it when it
is current and the dump is the install's. The stamp gets a line `originals true-colour`, so a set made from the dump alone is another set (and is replaced at the next run).

`OT_TEXTURE_PACK` may name up to six folders joined by `|`; the first that holds a key supplies the picture. The launcher passes `<upscaled>|<true colour>`, so an upscaled
picture wins for a key both hold. The set is made at PLAY (the thread that starts the game, one log line) when `stamp.txt` is missing or names another version or another number
of bitmaps; "True-colour textures" is greyed with the PlayStation textures (15-bit at source). Measured: 1,255 keys of the set are keys of the census dump (the rest are textures the
census never loads); in Hangar and NYC (headless, 960 lines) 84 and 63 textures are drawn from it and a frame differs from the 15-bit one by at most 5 of 255 (the cut loses up to 7),
visible as mottling in smooth concrete and sky when the contrast is stretched.

## See-through pictures

THPS1's Dreamcast glass, beams and shadows have an alpha of their own, but the game's 1-bit copy looks like a cut-out, whose alpha multisampling sharpens. `see_through` (`sdl_video_gl.cpp`) tells them by the
picture of the texture's own size. Upscaled, soft edges and glass cannot be told apart, so for a larger picture the backend asks the key's file in the **last** folder of the pack that has it (`PackKey::last`):
the import's, always named last.

## Decoding during play

A pack picture takes 5-40 ms of PNG, and a level uploads 150 to 190 of them in the frame it loads in. `pack_replace_timed` sends the game's own texels up at once and
queues the picture (`pack_queue`) to a few worker threads (one fewer than the CPU threads the program may use, 1 to 6; plain Win32: the HAL builds with the VC6 SDK, no
C++ library). `pack_prepare`, which touches no GL, does all but the upload there: decode, shape check, see-through check, a cut-out's mip chain (`cutout_chain`).

- **A load's burst** (8 uploads of pack textures in one frame, and 60 frames after): `texture.pending` names the job, and the texture's first draw waits for it
  (`pack_settle`; a job no worker has begun is done by the game's thread itself), so nothing is drawn with the small texels. A level's first frame uploads and draws
  in turn, so a draw whose set-up the picture cannot change (not a cut-out: `pending_plain`) is only queued and `flush_draws` does the waiting: the pictures are decoded side by
  side. Hence an upload flushes only when the queue holds a draw of that texture (`queued_in`). Pictures no draw has asked for yet come with the next frames.
- **After that** nothing waits: `pack_take` (start of a frame, 2 a frame) makes the finished ones level 0 if the texture's `serial` is unchanged.
- At most 128 MB of decoded pictures wait to go up (`kPackReadyBytes`): past it the workers rest. A full table (512) or a recoloured picture (the golf cart's paint,
  `pack_recolour`) decodes at once, as everything does on Linux (the workers are `#ifdef _WIN32`).

**The upscale banner** (v1.2.0, `upscale_banner` in `main.cpp`): a slim notice on the home page only, once a game has been played (`last_run`), while `Data\VectorFonts` has no set or the
upscaled set does not exist. Not under the crash panel, nor while a disc notice (`disc_notice`, `new_discs_notice`, `setup.md`) is up. Its line
names what is missing (both, the fonts as new, or the textures). **Upscale now** opens Settings > Graphics scrolled to Textures (`scroll_to_textures`), where both
buttons are; **Not now** sets `[Launcher] UpscalePromptDismissed=1` for good. It goes by itself once both sets exist.
