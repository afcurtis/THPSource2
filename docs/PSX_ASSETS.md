# What the THPS1, THPS3 and THPS4 PSX discs give besides levels

Agent notes (plan PSXAssets.md). The levels, gaps, goals and level sound: `docs/THPS34_LEVELS.md`, `docs/launcher/setup.md`. One import makes both.

## Layout

`Data\Imported\<THPS1|THPS3|THPS4>\` (the game: `level_set_import_dir`, `OT_IMPORT_DIR` overrides the root). `runtime/imported_assets.hpp` (header only, launcher and game)
has the kinds, folder names, versions, manifest reading and the tables' readers and writers; namespace `runtime::imported`.

| Kind | Folder | What is in it |
|---|---|---|
| `kSkaters` (not THPS1) | `skaters\` | each style's `<model>.psx` + `.psh`, its two-player model, the faces `s2face*.bmp`; `roster.tsv`: name, short, face, styles (`model:low` joined by `\|`), eight decks |
| `kDecks` | `decks\` | 64x256 8-bit BMPs under the disc's names (the same name on two discs is two pictures); `decks.tsv`: file, name, owner, slot (no name or owner: the exe does not list it) |
| `kMusic` | `music\` | a file a song, only its own sectors: THPS3/4 `song<NN>.xa` (NN = the length table's entry), THPS1 by film (`dk.xa`); `songs.tsv`: index, file, sectors, rate, channels; `music.txt`, `credits.txt` |
| `kTricks` | `tricks\` | `tricks.bin`, `sk2anim.psx/.psh`, `anims_fe.psx/.psh` (not THPS1), `exe.bin`: the boot file whole (load 0x80010000 at +0x800), for tables a later kind needs |
| `kPictures` | `pictures\` | loading pictures, level pictures, the balance meters |
| `kItems` | `items\` | `items.psx`, `skmedals.psx`, THPS4's `sk4items.psx`, under the disc's names (the game's own copies, `sk3items.psx` / `sk4medal.psx`, stay in the set's folder) |
| `kFilms` | `films\` | every `.STR`, lower case, THPS1's ten music films included |

- **Sectors.** `.xa` and `.str` files are 2336-byte sectors (`kSectorBytes`): subheader twice (file, channel, submode, coding: 8 bytes), then 2328. Audio: submode bit 0x04, 2304 bytes of XA ADPCM
  at +8. A film's picture sector: 2048 bytes at +8. The error-correction bytes (+2060 on) of a data sector read from a .chd are zeros.
- **Manifest.** `manifest.ini` `[asset.<folder>]`: `version`, `count`, `bytes`, then `file = size [sha256]` (no hash for songs and films). A kind the disc did not give: `version = 0`, `error = why`.
  `imported::has(states, kind)` = imported in today's version. Raise `KindInfo::version` when a kind's files change: Settings then asks for the disc again.
- **A kind on its own.** `core/ps1_assets.cpp` `kReaders`, one function a kind, run after the levels. One that fails, or is not asked for (`import_ps1_levels(..., kinds)`), keeps what the import before had
  (hard links), else is an `error` line; the levels never fail for it. THPS1 has no levels here: it fails only if no kind reads.
- **A new kind:** a row in `Kind` / `kKinds`, a reader in `kReaders`. A new disc file (not in CD.WAD) goes in `ps1_asset_disc_files` too, or a zipped image is not unpacked far enough.

## Disc facts

- **THPS1's `CD.HED`** has names (NUL-ended, padded to 4), u32 offset, u32 size, 0xff at the end. The disc is known by that and `hawk.psx` + `b1hawk01.bmp`, any region.
- **Exe tables are found by shape** (`ps1_exe_roster`, `ps1_exe_decks`, `ps1_exe_songs`), so every region works. Roster: eight deck pictures 0x20 apart, name before them (THPS1 -40, models -84; THPS3/4 -8, model pairs from -40).
- **Songs.** The length table is rows of eight, entry k in channel k % 8; a row starts where the longest song of the row before ends, and the rows' longest add up to a channel's length (that is how
  the table is found). THPS3's rows start at 0, 4462, 7286, 11894; THPS4's at 0, 4027. THPS3's entry 5 (1:00) is silence: not written, so 20 songs, not 21.
- **Regions.** All assets are the same bytes but THPS4's nine loading pictures (`a?ls1car.bmp`: French and German words drawn in) and the exe.
- **An .iso has no songs or films** (2048-byte sectors drop the sound): those kinds say so.
- Counts (USA): THPS1 121 decks, 10 songs, 26 films, 628 MB; THPS3 30 styles, 164 decks, 20 songs, 19 films, 506 MB; THPS4 32 styles, 172 decks, 16 songs, 21 films, 570 MB. 20 to 27 s a disc from a .chd.

## Checks

`opentony_launcher_core_test` `test_ps1_assets` (made-up THPS1 and THPS4 discs). `OPENTONY_PS1_DISCS=<folder of .chd / .zip>` compares every region's small kinds with the USA disc's; with `OPENTONY_PS1_KEEP=<dir>` too it
imports the three USA discs whole into that folder (an `OT_IMPORT_DIR`, or `IMPORTED=` of `shots/launcher_page.sh`).
