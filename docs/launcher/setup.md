# THPSource2 launcher: Setup and import: finding the game files

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

**The four games (2026-12-23).** The setup page lists THPS1 to THPS4 in order (`game_files_list(true)`): THPS2 "PC version, required", THPS1 "Dreamcast disc, optional", the others "PlayStation disc, optional", each with Add. On a new install (`first_setup`) the page stays when
THPS2 is in, with Continue, unless all three discs are there (`setup_done`); opened from System's Change... it goes home at once. Settings > System has the same order; every row counts levels, songs, decks, films (`thps2_contents`; THPS1 no levels: they are THPS2's).

1. **Finding the game files.** The setup screen is a drop zone (a dashed box that lights up while a file is dragged over the window:
   `SDL_EVENT_DROP_BEGIN`/`POSITION`) with two buttons of the same size in it: **Choose a file...** opens a file dialog for anything the game can come
   from, **Choose a folder...** a folder dialog; a file or folder dropped on the window (`SDL_EVENT_DROP_FILE`) counts the same. The dialogs open in the
   folder of the last pick, else the game folder, else Downloads. `--drop PATH` acts as a drop at start (with `--screenshot` a disc is added whole, without the question; with `--page setup --screenshot`, the
   picture waits for the folder search). `resolve_pick`
   (`core/game_files.hpp`) turns the pick into a folder or a file, and says what it did:
   - a folder: an installed game (`THawk2.exe` beside `ALL.PKR`; movies in `med\Movies` or `Movies`), copied in as a disc is (2026-12-24, so the install folder is portable; used where it was before, and a `GameDir` an older setup stored still is: `own_game_folder`), or the disc as a drive letter or a
     copy of it (`SETUP\data`, `SETUP\med`), which is imported. `THawk2.exe` or `ALL.PKR` stands for its folder (the disc's `SETUP\data` for `SETUP`),
     a disc's `SETUP.EXE` or `AUTORUN.INF` for the disc;
   - a disc image, read directly with no mounting (`core/iso9660.cpp`): 2048-byte sectors (`.iso`), raw 2352-byte Mode 1 or Mode 2 (`.bin`, `.img`,
     `.mdf`), 2336-byte Mode 2 or 2448 bytes with the subchannel; an image that starts late (a pregap, a container header such as `.nrg`) is found by
     searching its first 8 MB for the volume descriptor. A `.cue` sheet stands for its data track (the `FILE` before the first `MODE1`/`MODE2` track);
     an audio track (`Track 2.bin`) for the data track a cue sheet beside it names, or its own name points to (`Track 1`/`Track 01`). A CD CHD v5
     (`core/chd.cpp`: the Huffman-coded hunk map, plain/copy hunks, `zlib`, `lzma`, `cdzl`, `cdlz`, `cdfl`; no parent; a read that goes straight on has the next hunks unpacked by a thread a core, `ChdFile::Ahead`, the file itself read by the caller only) reads as 2448-byte frames
     under the same ISO 9660 reader;
   - an Inno Setup installer, such as the "repacks" of download sites (`core/inno_setup.cpp`, Inno Setup 5.0 to 6.x): its files are read out of it (a chunk a core, a repack has one a file: 61 files in 7 s, not 22),
     nothing is installed or run. The loader table gives the setup header; its two CRC-checked LZMA blocks are the entries and the data entries. The
     launcher finds the file entries by their destination string (`{app}\...` after an empty source), unpacks each file's chunk (`zlb\x1a`, LZMA1,
     LZMA2 or zlib, in the setup program or its `-N.bin` slices; `core/lzma.cpp` is the decoder), undoes the x86 call filter, and checks the file
     against the installer's own SHA-1/MD5/CRC32 (SHA-256 from 6.4), so a misread is refused. An installer's `-1.bin` stands for its setup program.
     Password-protected installers and bzip2 chunks are refused with the reason;
   - a `.zip` (`core/zip_archive.cpp`: stored, deflate, LZMA, Zip64): a zipped installed game or disc copy is read straight out of it; a zip holding a
     disc image (its cue sheet's data track, or a `Track 1` file, or the largest image) or an installer is unpacked into `<destination>\.unpacking`
     first, imported from there and removed. A `.7z` or `.rar` is refused with "unpack it first".
   - a folder that is not a game itself (a Downloads folder, a folder of disc images): `scan_folder` searches it on another thread for every copy of the
     game in it and its subfolders (a game folder is recognised one level further down), each once (a cue sheet and its tracks, an installer and its
     slices). Each is planned, and its `THawk2.exe` read where that is quick (a folder, a disc image, a zip of the game's files) to name the release.
     The best is planned: the Value release, then the original 2000 release, then copies that could not be checked (an installer, an image inside a
     zip; a name with another language's tag, `DE`, `KO` ..., after the rest); among those, the one with nothing to unpack first. The others are
     listed under **From** to switch to. A copy whose `THawk2.exe` is of no supported build is left out, and named with the reason when it is the only
     one; a `.7z`/`.rar` named as the game is named as needing unpacking.

   An import copies `THawk2.exe`, `ALL.PKR`, `Music\` and `med\Movies\` into `Data\Game` (the default; `[Launcher] GameDir` is empty then, so a moved install
   still finds its files). Two builds of `THawk2.exe` are used: the Activision Value re-release's (the SHA-256 in `re/config/native_hooks.yml`) and the
   original 2000 release's unprotected one (`re/xref/config.yml` `variants.original_2000`; `opentony.exe --prepare` rebuilds its static data at the
   re-release's addresses from `src/launcher/original_2000_static.inc`). A build is known by the SHA-256 of its *data image* (the sections that are not
   code, in the static-data format: `src/launcher/static_image.hpp`, shared by the launcher and `opentony.exe`), since that is all `--prepare` reads: an
   executable that differs only in its code or headers is the same build. Known variants (`src/launcher/exe_variants.inc`, written by
   `scripts/exe_variants.py` from the variant and its base) become their base by a few bytes put back, and the result must then hash to the base's data
   image: the Value exe built again a day later (the THPS2 Cumulative Patch's `THawk2.exe.bak`: build date strings and the debug time stamp, 7 bytes), and
   the original 2000 disc's copy-protected exe in the pressing whose SafeDisc leaves `.text` and `.data` readable (its import tables, 412 runs; the
   common "Win_ISO_EN" image). Any other, a copy-protected one whose data cannot be read included (the SafeDisc 2 pressing, or any unknown exe with
   SafeDisc's `BoG_` marker), is refused before anything is imported, with the German and Korean releases named and the player pointed to another
   release: `check_planned_exe` (on another thread, "Checking the game files...") reads the exe straight out of a folder, disc image or zip, takes it
   alone out of an installer, and unpacks a disc image inside a zip into `Data\Game\.checking` only until its `SETUP\data\THawk2.exe` can be read, then
   on to its end: what a zip holds stays there for the import (`ImportPlan::kept`), which removes it; `forget_plan` and closing the launcher do too (a refused copy's goes at once). Only a copy that passes is offered: the **To** line shows `Data\Game` (fixed, not editable) and **Import** starts it; picking another file
   or folder replaces it. The import checks the exe again as soon as it is copied.
   The launcher then runs `opentony.exe --prepare` once.

## THPS3 / THPS4 levels from a PSX disc (disc facts: `docs/THPS34_LEVELS.md`)

**The same import also takes the discs' songs, decks, skaters, tricks, pictures, pick-ups and films, and THPS1's Dreamcast disc for levels, skaters, decks, songs, pictures, pick-ups and films: `docs/PSX_ASSETS.md`.** **Movies and music too** (one tick, `media_too`, on each time): a disc asks first (`add_disc_popup`; the rest of one drop goes by the same answer; a disc with none to read and `--drop` are added without asking; `--page adddisc:PATH` shows it), THPS2's files have it on the setup screen (`ImportPlan::media`). The size is the source's (`ps1_media_bytes`, `ImportPlan::media_bytes`), for a zip "about", and for THPS1 too: its films lose their stuffing at the import, so two fifths of them are counted. Unticked, a disc's two kinds are `left_out = 1` in the manifest (`KindState::left_out`, and `deleted`, so nothing asks for them), what an import before had stays, and THPS2's level clips and LTIX00 to 09 still come.

**The Game files list** (`game_files_list`; Settings > System, and the setup screen without **Add game files...** and THPS2's **Change...**): a line a game: state, contents (levels, songs, decks,
films), size (`App::disc_state`, `game_size`: cached, not read each frame), buttons. THPS2 has only **Change...** (the person's choice: never removed); its row counts THPS1's nine levels, "(9 from THPS1)", only while the Dreamcast disc's are not there. A disc is *Incomplete* when `disc_lacks`
finds something (an older import's kind version, or a kind that could not be read): the row says "Missing decks and movies", the tooltip why, **Update...** picks the image again. While something is missing that an
older import did not read, the home page has a line with the same button (`disc_notice`; Not now hides it until the next start). While a disc is missing the home page has one line instead (`new_discs_notice`, a reminder: `docs/launcher/home.md` "The two reminders"; not in the run of the launcher whose setup page has just offered them, `discs_offered`); its **Add discs...** opens System with the missing games' rows glowing until the page is left (`glow_discs`, `--page newdiscs`). Each game's name has its system beside it (Dreamcast, PC, PSX). **Remove** asks first (`remove_disc_popup`). The
import's progress is in the game's row, or under the list for a zip (which game it is is not known until it is unpacked). **Add game files...** (`Pick::GameFiles`) takes any of the four
games, as a drop does: a PSX disc is added, anything else opens the setup screen. After an import only what could not be read gets a message.
**Damaged level files** (`ps1_levels_whole`: one missing, or not the length the manifest says): the row is *Incomplete*, the home page asks for the disc again, and `App::levels_in` offers none of the set's levels.
**Storage** (`storage_section`, `core/media_files.hpp`; under the list): Game (the install without them), Movies, Music and Total (`storage_sizes`; the total is of the MB shown, `Mods\Music` is in none), the movies and the songs each with a **Delete all...** that asks first (install size now and after; `--page deletemovies`, `deletemusic`).
Sizes are read on a thread each time System is opened. A disc's `films\` or `music\` goes whole and its manifest section becomes `version = 0`, `deleted = 1`: `KindState::deleted`, so the row stays *Ready*, with **Update...** to get it back,
and the home page does not ask. THPS2's only in `Data\Game` (never an installed game elsewhere), and only what the pages list: the level clips and LTIX00 to 09 stay, as does `Mods\Music`.
**Free room** (`core/disk_room.hpp`) is checked before anything is written: `ps1_import_room` (songs and movies as the disc lists them, unless left out, + 60 MB; a zip: what is unpacked + 700 MB),
`import_room` (THPS2: the files not there yet; a zipped image or installer unpacked on top) + 210 MB for `--prepare`. Too little: "Not enough free space to add THPS3. It needs 649 MB and 289 MB is free."
On the setup screen the discs' messages are over the list; under 560 points of height (`setup_low`) the drop area and the words shrink so all four games show. Pictures: `--page system`, `remove`, `credits`.

`core/neversoft_wad.cpp` `import_ps1_levels(image, Data\Imported, ...)`: the image (`.chd`, `.bin`/`.cue`, `.iso`, or a `.zip` of one) through `DiscImage`, the disc
known by its first level's file in `CD.HED`, whatever its region (THPS2's PSX discs, the PC disc refused with the reason),
`CD.HED` (`{u32 name hash, u32 byte offset, u32 size}`; `neversoft_name_hash`: the rotating CRC of the lower-cased name) over `CD.WAD`. The files
are `runtime/level_set.cpp` `imported_files` of each level (the one-player four; no `_2.psx`): all are found before anything is written, written
to `<set>.part\`, then `manifest.ini` (`[disc]` game, boot, image; `[files]` name = size sha256), then renamed over `THPS3\` / `THPS4\`. ~0.3 s a disc.
ctest `opentony_launcher_core_test` builds a THPS4 disc as a CHD and a `.bin`/`.cue`; `OPENTONY_PS1_DISCS` (a folder with the two USA `.chd`s)
adds the real discs, and compares every other `.chd` / `.zip` of them there with the USA import. (Two runs at once need a `TMPDIR` each.)

**THPS1's Dreamcast disc** (`core/dreamcast_disc.cpp`; plans dreamcastTHPS1.md). `open_dreamcast(path)` gives a `DiscImage` over the disc's own sectors from a `.gdi`, `.cue`, GD-ROM `.chd`, any one track, `.iso`,
`.cdi`, or a folder of these (one level down too) or of the unpacked files; `dreamcast_in_zip` / `open_dreamcast_zip` the same from a `.zip`, unpacking only the tracks with files (into `disc.part\`).
`ps1_image_level_set` and `import_ps1_levels` try it where a PSX disc is not found; the kinds it reads: `kDreamcastKinds` (`offers`). The manifest's `[disc]` has `disc = dreamcast`, `region`, `product`.
- **Where a track goes:** the sheet's or the CHD's table; a `.cue`'s or loose raw track by its sectors' own addresses; a loose 2048-byte last track by the disc's end (549150). The root folder names its own address, which puts
  right a volume whose track is given at another place (`.iso`, `.cdi`: `DiscImage::open_tracks`).
- **Whole or not:** a `.gdi`, `.chd` or set of tracks that lacks a file is refused with the track's name; an `.iso`, `.cdi` or folder is taken, `DreamcastDisc::missing` names the files.
- **Drops:** a sheet stands for the tracks it names, one loose track for its fellows; a folder on the setup screen is searched for THPS2 after its disc is added (`look_for_game_too`).

- **THPS1's PlayStation disc** is refused ("this is the PlayStation disc of THPS1; add the Dreamcast one", `ps1_disc_level_set`). An import of it (development builds; `imported::retired`: no `disc = dreamcast`) counts as not there in the
  launcher and the game; the next import replaces its folder and takes nothing over.

**Cut off or damaged.** `tidy_imports` (at the launcher's start) puts a `<set>.old` back when its `<set>` is missing and deletes `*.part` and `disc.part.*` left an hour or longer ago; Remove deletes
`manifest.ini` first. A disc whose `CD.HED` points past `CD.WAD` is said to be damaged. An uncompressed CHD (`chdman -c none`) has no CRCs in its map (type 8).

**Regions.** USA (`SLUS_014.19` / `SLUS_014.85`), Europe (`SLES_036.45` / `039.54`), France (`036.46` / `039.56`), Germany (`036.47` / `039.55`): levels, models,
textures, TRGs and sounds are the same bytes on all four; only menus, fonts, overlays and the exe differ. The gap names are English on all. The goal and gap tables are
elsewhere in each: THPS3's are found by their shape, THPS4's by `thps4_goals.cpp` `kLayouts` (an unknown release gives its levels without goals). The French and German
goal texts are kept in the disc's language, without accents (`runtime/ps1_text.hpp`); the four THPS4 goal numbers those discs change are put back to the USA's.
**Zips** (`zipped_ps1_images`): a track is a PSX disc by "PLAYSTATION" in its volume descriptor; it is unpacked to `Data\Imported\disc.part.*` only as far as `CD.WAD`
ends, or the last song or film asked for (a zipped CHD whole) and removed after.

**In the launcher (L5).** Files dropped together are taken in turn (`App::drops`, `take_drops`: the next when the import, search or task before it is done; each problem keeps its line; a `.cue`'s `.bin` tracks are passed over, and so are more THPS2 files once one was good). A file dropped on the window (setup screen or main screen) is first tried as a PSX disc (`ps1_image_level_set`: -1 no PSX
image, it goes on to the game's setup; 0 a PSX disc refused, its reason shown; `kPs1Zipped` one in a zip, told by the import; else the set). A THPS3/THPS4 disc imports on another thread
(`App::use_level_disc`, `poll_level_import`); a drop on the main screen opens Settings > System to show it. The Game files list (above) shows each set's state (`ps1_levels_imported`:
`manifest.ini` present; the image's name from it), with **Remove** (`remove_ps1_levels`, deletes `Data\Imported\<set>\`) and **Add...** / **Update...** (`Pick::Ps1Disc`). The game finds the folder from `OPENTONY_DATA_DIR` (`Data\Unpacked\data\..\..\Imported`; `OT_IMPORT_DIR` overrides it).
The levels are listed in Split Screen's level list (`settings.hpp` `split_level_list`, ids 23 + row THPS3, 32 + row THPS4: `docs/launcher/split-screen.md`)
and on Arcade's FREE SKATE and SINGLE SESSION pages (`docs/ARCADE_MODE.md` "Level pages"). Runs on them are recorded under those ids (`highscores.tsv` set
column `thps3` / `thps4` with the row; the stats file's level 23..39; `scores.hpp` `set_level`); no gaps are counted on them. Split Screen's round lines
carry the id (`standalone_split.cpp` `write_round`). The launcher's Leaderboard lists THPS3's and THPS4's levels when that disc is imported or a run on
them is in the file, and so do the Progress level cards (`docs/launcher/stats.md`).

**The levels' gaps (L8).** The import also reads the gap table (`neversoft_wad.hpp` `ps1_exe_gaps`: THPS3's in `SLUS_014.19` at 0x800bd108;
`ps1_overlay_gaps`: THPS4's in the CD.WAD overlay of HED hash 0x9eb19417, every record found) into `gaps.bin` (`level_set.hpp` `GapRow`,
`write_imported_gaps` / `parse_imported_gaps`: "OTGP", the rows with headers in the disc's order, names after), listed under the manifest's `[gaps]`
(size, gap count: THPS3 237, THPS4 285). A table that does not read leaves the levels without gaps, never refused. An import made before L8 has no
`gaps.bin`: Settings shows "no gaps: drop the disc again" (`ps1_levels_gaps`).
The game's side (L8 step 3): `standalone_level_set.cpp` `level_set_apply` reads `gaps.bin` and writes one list a level (`level_set.hpp`
`imported_gap_lists`: the 0x2c-byte entries ActiveGapDefinitionTable reads, a section header kept before the level's first gap under it, id 0xffff
ending each) from `kSetGapLists` (the data window's second 16 KB: THPS3 11.8 KB, THPS4 14.6 KB); `front_shell.cpp` `launch_game_level` points
0x0056dd58 at the row's list (`imported_gap_list`). A row's gaps are the ids of its range (`imported_gap_level`: THPS3 by the hundreds, LA 10xx ...
Downhill 28xx; THPS4 by the base's digit, d00..d99 and d000..d999), because THPS4's rows come category by category; every disc gap has a level.
The PSX kinds are THPS2's cancel masks (the dispatcher reads the low 16 bits: 0x1 air, 0x2 rail, 0x4 manual, 0x10 lip, 0x20); `complete_gap` stays
skipped on the rows (no gap counted, no every-gap award). The run prints "level set: THPS3 gaps: 237".

**The goals.** THPS3: `goals.bin` (`level_set.hpp` `GoalLevel`; `docs/ARCADE_MODE.md`), and `sk3items.psx` (the disc's `items.psx`, any region's, for the stat points' and
decks' models; `ps1_levels_items`: an import without it plays them with THPS2's cash models and Settings asks for the disc again). THPS4 (plans THPS4career.md F2): `goals4.bin` (`runtime/thps4_goals.hpp`,
one source for the launcher and the game: `read_disc` takes the gap overlay and `SLUS_014.85`, checks every pointer, type and threshold; `write_goals` /
`parse_goals`: "OTG4", version 1; `trg_powerups` lists a TRG's goal icons and items), with `sk4items.psx` (icons, letters, tape, items) and `sk4medal.psx` (the
disc's `skmedals.psx` under a name THPS2 does not use), all three or none (`LevelImport::goals_error`), sizes and hashes under the manifest's `[goals]`. The level
files are copied byte for byte, TRGs too: nothing of THPS4's scripts is changed at import. `ps1_levels_goals` is false for an import without them, or with another
version: Settings shows "No career goals: drop the disc again for them." (what an import lacks is a line of its own under the image's name), the levels play as before. The game's side: `level_set_thps4_goals()` (read once, empty without
them), `host_options().career_thps4` under Arcade, the run's line "level set: THPS4 goals: 8 levels" (0 without). `standalone_files.cpp` serves the two models in the
THPS4 set (`imported_file`).

**The levels' own sound (L6).** The import also reads each bank of the set (`level_set.hpp` `imported_banks`: THPS3 one a level, `foun` ... `down`;
THPS4 one for all, its own `sub`) as `<bank>.vab` + `<bank>.sfx` and writes `sound\ps1_<bank>_<program>_<tone>.wav` (16-bit mono, 44100 Hz, `core/ps1_sound.cpp`:
SPU ADPCM decoded, resampled from the tone's rate at note 60, the tone's and program's volumes folded in) and `<bank>.sfx` (only the entries with a
sample) beside the level files, listed under the manifest's `[sound]`. THPS3 343 files (34 MB), THPS4 31 (3 MB), under a second a disc. A disc without
the banks still imports its levels (`LevelImport::sound_files` 0); a bank that does not convert gives `sound_error` and no sound for the set. An import
made before L6 has no `.sfx` (`ps1_levels_sound` false): Settings shows "THPS2's sounds: drop the disc again for their own". The game's side
(`standalone_level_set.cpp` `level_set_apply`): with every bank's `.sfx` present the set writes them over VABLookup banks 4.. (THPS3 row k: bank 4 + k;
THPS4: bank 4) as `ps1_...` records (`imported_sound_banks`) and the rows name those banks by THPS2's names (`hangar` ... `b1`); `standalone_files.cpp`
serves `audio/ps1_*.wav` from `sound\`. THPS3's own ids run past the 400-entry bank table (419..480): each gets an id below 400 that no THPS2 bank and no
`.sfx` of the set names (from 399 down) and `audio_game.hpp` `bank_record` reads it there (`sound_alias`). The PSX exe's side: `SFX_PlayX` 0x800532f8 in
THPS3's `SLUS_014.19` looks the id up in the level bank's list, then the skater's (0x80054648, 0x800545f4: 72 u16 ids each), filled from `<bank>.SFX`
(0x80054430, the name's `VAB` swapped for `SFX`). PC THPS2's `ALL.PKR` `data\*.SFX` are the same tables: its VABLookup is made from them.
