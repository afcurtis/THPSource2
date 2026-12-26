# THPS3's and THPS4's levels: code and disc facts

Facts from the closed plans THPS3+4 (import, levels, sound, gaps, parks: L1 to L9), THPS3goals (G1 to G5) and ClassicCareer (C1: the three
games' unlock rules, judges and purses), moved here 2026-12-22. "L3", "G3a", "C1" in the source's comments are those plans' milestones. Some facts are of
the day they were read: where a later line or `ARCADE_MODE.md` says otherwise, that is what holds. Behaviour: `ARCADE_MODE.md` ("Level pages", "CAREER pages",
"SPEED RUN pages", "Parks page"), `launcher/setup.md` (the import), `HAL.md` (time of day, weather). THPS4's career: `THPS4_CAREER.md`.

Nothing read out of the discs is committed, in `tests/` neither: tests that need a disc skip without it.

## What the discs hold

- One Mode 2 data track each, no audio tracks. CHD v5, hunks LZMA (`cdlz`) and deflate (`cdzl`) only: THPS3 61/39 %, THPS4 85/15 %. No FLAC hunks.
- ISO 9660 root: `CD.HED` + `CD.WAD` (the game files), `SLUS_014.19` / `SLUS_014.85` (the exe), `SYSTEM.CNF`, `COMPILED.XA`, the `.STR` movies.
  The levels are all inside `CD.WAD`.
- THPS3: nine levels, each with THPS2's own file set (`<base>.psx`, `_l.psx`, `_o.psx`, `_2.psx`, `_t.trg`). Tokyo has no `_2`.
- THPS4: eight level bases, each with `_g.psx` (the world, in place of the plain `.psx`), `_l.psx`, `_o.psx`, `_t.trg`. None has a `_2`.
- `tony.assets.PsxArchive` reads THPS3's `aafoun.psx` and THPS4's `a1col_g.psx` whole: version 4, marker 2, no unknown tag types, no trailing bytes.
  `TrgArchive` reads both trigger files (version 2).
- Both discs also hold THPS2's `skny*` (New York) and `skhan.psx` (Hangar) under THPS2's names: leftovers, ignored.

## Levels, import, sound, gaps, parks (THPS3+4)

- **Faces in one plane (PolishList2 M3).** The levels lay road lines, shadows and posters in the exact plane of the ground or wall under them (College's double lines,
  models 239 and 249..252, over the road 6 and 433: all at y -348, no shared corners). Bits 0x6000 of a face's flags pick a sort offset for the PSX's ordering table:
  0x2000 `M3d_OTPushback` (trigger command 0xa6), 0x4000 `M3d_OTPushback2` (0xa9), 0x6000 a third; a level object's bytes +0x1c..+0x1e x 32 replace them. THPS4's restarts
  set 300 / -30 (some of College's 1024 / 128), THPS3's 128 / 384 or 1024 / 128. The PC game drops them on a depth buffer (THPS2's own levels have the per-model table
  0x005808ac instead), so the faces z-fought. `level_set::ordered_reciprocal` puts only their order into the depth (`RenderKit::model_classify_depth`), on imported rows'
  level objects only. Faces in one plane with the
  *same* offset stay unordered. San Francisco, Downhill and Rio were searched for them and filmed near and far (LaunchFixes M4, 2026-12-24): only San Francisco's pier house
  windows and door (model 130 on walls 195 and 517) and two lamp posts' shadows (237, 238 on 435) flickered; `level_set::lies_on_top` puts those in front. The spots suspected
  before are ordered already and steady: San Francisco 418/530 and Rio 471/630 by their objects' bytes, Downhill's backdrops (283/439, 265/437 and the like) by those or because
  one of the two is see-through and drawn at a depth scale of its own. Measured with `scripts/play/thps34/coplanar.py` on a real GPU: llvmpipe hides most of it.
- **Progress card order (L7).** THPS3 in its career order by row id (Foundry 23, Canada 29, Rio 25, Suburbia 26, Airport 27, Skater Island 28, LA 24, Tokyo 30, Downhill 31). THPS4's PSX menu order was not checked: rows 32..39 as named.

- **CD.HED** (both games): 12-byte entries `{u32 name hash, u32 offset, u32 size}`, little-endian, then a u32 0. Offsets in `CD.WAD` ascending,
  byte offsets, no compression. THPS3 1671 entries (`CD.WAD` 40,675,328 bytes), THPS4 1740 (39,593,984). THPS2's PSX disc stores names instead.
- **The name hash** is a rotating CRC over the **lowercased** name, start 0xFFFFFFFF, no final xor (from codeberg thpsdump/thps2-tools
  `common.py`, whose test vector 0xB57D1831 is THPS3's first entry):
  ```python
  def name_hash(name):
      r = 0xFFFFFFFF
      for b in name.lower().encode():
          m = r ^ b
          for _ in range(8):
              r = ((r << 1) | (r >> 31)) & 0xFFFFFFFF
              if m & 1: r ^= 0xEDB88320
              m >>= 1
      return r
  ```
  442 of THPS3's 1671 names come from the exe's strings alone. DCxDemo's WAD-Tool (GPL-2) brute-forces the rest and ships a `filenames.txt`.
- **THPS3 level bases** (from the exe's level table: `aa<name>_T`; the `.vab` is the short name): Foundry `aafoun` (foun), Los Angeles `aala` (la),
  Rio `aario` (rio), Suburbia `aaburb` (sub), Airport `aaair` (ap), Skater Island `aaskil` (skil), Canada `aacana` (can), Tokyo `aajap` (jap),
  Downhill `aadnhl` (down). No Cruise Ship. World file sizes 380 to 410 KB.
- **THPS4 level bases** (`a<n><name>_T`): College `a1col`, San Francisco `a2sfp`, Alcatraz `a3alc`, "The Sewers" `a5und`, Shipyard `a6shp`,
  Kona Skatepark `a7kon`, London `a8lon`, `a9xxx` (name unknown). No `a4???.psx` exists (all `a0..a9` + three letters tried).
- **Foundry `aafoun.psx` vs THPS2 Warehouse `SKWARE.PSX`:** 650 objects/650 models vs 252/288, 10,113 vertices vs 3,390, 6,471 faces vs 1,869,
  93 texture names vs 89, 4 tags vs 2, blockmap 400 cells both. College `a1col_g.psx`: 609 objects, 5,571 faces, 100 texture names, 3 tags.
- **`_l.psx` textures:** the same layout as PC: header, `ffffffff`, texture-name count and names, 4-bit palettes `{hash, 16 x u16}`, 8-bit palettes
  `{hash, 256 x u16}`, texture count, offsets; each texture `{u32 1, u32 palette size 16|256, u32 hash, u32 index, u16 w, u16 h, pixels}`.
  PC Warehouse: 99 textures, 72 4-bit + 25 8-bit palettes, mostly 8-bit 64x64. PSX Foundry: 103 textures, 102 4-bit + 1 8-bit, mostly 4-bit 128x128.
  College: 114 textures, 69 + 45. `PsxArchive` skips these tables in a file with no models (`tony/assets.py` ~1027).
- **TRG node types** (count): Warehouse 313 nodes; Foundry 1269 (type 10 rail: 696, 6: 274, 12: 142, 13: 56, 15: 1; Hangar has a type 15 too: not new); College 1242
  (type 10: 845, 12: 205, 5: 57).
- **Reading the CHD in a probe:** chdman from Ubuntu's `mame-tools` deb unpacked without installing (`apt-get download mame-tools libutf8proc3`,
  `dpkg-deb -x`, `LD_LIBRARY_PATH`), `chdman extractcd -i X.chd -o X.cue -ob X.bin`. Raw 2352 sectors; user data at +24, 2048 bytes (Form 1).
  `7z` lists the ISO after that strip.
- **L1 probes** (`scripts/play/thps34/`, README section `thps34/`): `extract.py` (`.bin`/`.iso`; the chdman `.bin`s and extracted files are in
  `~/THPSource2/build/play/thps34/disc/`), `inspect_levels.py`, `boot.py` (a mod with the level's files, row 0's name field = `<base>_T` and its TRG
  pointer (+0x4c, 0x0053c244) at it, by pokes). Runs and frames in `build/play/thps34/boot/<base>/`.
- **L1 boots (2026-12-21, 64-bit standalone, row 0 = Hangar's other fields and bank, two minutes of thps1/boot.py's seeded riding):** Foundry,
  Rio, College finish clean, draw right (sky, 4-bit 128x128 textures, geometry), skater rides; Rio's run grinds a rail (FS Crooked).
  Asserts: "Failed to turn reverb on" once (THPS1's boots have it too), Rio "trickdb.cpp(1335) not four bits" (THPS2's own runs have it: a deck
  bitmap), College 26 "Bad powerup type" and 1 "Unknown command" (L2 items 2 and 3). No cap hit: 650 objects, 10,113 vertices, 216 vertices in
  one model, 1347 TRG nodes, 143 texture names all load (the texture-name cap is 1000, `psx_env_kit.cpp` kMaxChecksums).
- **The files a level opens** are named by its TRG (strings `a1col_G`, `a1col_L`, `a1col_O`), not built from the row: THPS3 opens `<base>.psx`,
  THPS4 `<base>_g.psx`, both `_l.psx`, `_o.psx`, `_t.trg`; `_2.psx` was not opened in one-player. A missing one: `trig.cpp(1552)` "PClseek
  failed ... size exceeds 28 bit range" and the load never ends.
- **Rail nodes** of both games have THPS2's layout (Hangar's: type, link count, links, position, trigger word), not THPS1's 6-byte shift:
  `level_set::thps1_row` must stay false for them (`rail_nodes.cpp` `trigger_pointer`).
- **Script opcodes:** THPS3's nine TRGs use only opcodes THPS2's files use. THPS4's (seven of eight; not `a9xxx`) add 0x12c (no operands),
  0x12d (one u16), 0x12e (no operands), in type-6 nodes (e.g. College node 1103 `... 2e01 ffff`). The dispatcher asserts "Unknown command"
  (`trig.cpp(2493)`) and steps over the opcode word only, so 0x12d's operand is then read as a command.
- **London's lightning is left out** (the person's wish, 2026-12-26: the weather is ours). On the disc node 41 (a 0xcb script object; the only 0x429c of THPS4) waits a random time up to
  500 frames, then four full-screen grey fades (0x78) within a second, and for that second shows a second, lighter sky dome (0x7eb6596f, script object 1, over 0x3550843c: the same
  model with paler cloud colours) by pulses 43 (0x83, show) and 42 (0x84, hide). On THPS4's rows `world_script.cpp` steps over 0x429c and `world_trig_commands.cpp` over 0x83
  (London has the only one). THPS2's and THPS3's script flashes stay; `Fade_Update` in play steps on 30 Hz frames, so they last as long at any frame rate. `tony`'s TRG decoder gives no
  script for type-1 nodes: search the bytes for an opcode.
- **Other weather and sky in THPS4's levels** (2026-12-26, all eight TRGs, `_o` and `_g` files, the exe's TRG dispatcher 0x80050700.. and strings). Nothing here was removed.
  - None: rain, snow, leaves, wind, thunder, sound commands of any kind, a fog or background colour changed in play (0x68, 0xc8, 0xca only in start nodes), objects that make them (type-1
    nodes are only 0xcb and 0x192: letters, breakables, goal pulses). The exe has no name of such an effect; an unnamed one in its code was not searched for.
  - Sky: one painted dome a level (0xab), still. Its three words (0, 90, 0) are read and not used by THPS4's exe either (constructor 0x80084b54), and its update is empty.
    A chosen hour replaces it where `sky_band` is true (College, San Francisco, Shipyard, Kona, London), tints it on Alcatraz, leaves it in The Sewers and Little Big World (indoor).
  - Fog: a fixed colour and range a start node. One player / the two-player and Horse starts differ on San Francisco, Shipyard, Kona and London: London's is near black (0x202020) alone, white
    over a grey background (0x4d4d4d) in Split Screen, where the game draws no dome, so its night sky is pale there at the level's own hour.
  - Moving textures (tag 6) on Alcatraz and in The Sewers, pulsing colours (tag 7) on College, Alcatraz and in The Sewers: water and lamps by their place (not looked at one by one).
  - Glows and beams: additive faces on Alcatraz (36), The Sewers (15), Kona (22), London (15): painted light, not weather.
- **Power-up kinds** (type-5 node, byte +2): THPS3 uses only THPS2's (4, 5, 6, 10, 15, 16, 24, 26). THPS4 adds 1 (14 nodes), 2 (28), 3 (14),
  7 (14), 17 (14), 21 (46), 22 (73), 23 (49), and uses 0x21 (79). 1, 2, 2, 3, 7 two per level may be COMBO's letters (a guess).
- **Rio's type-1000 nodes:** 16 (827..843), two chains, `{type, links, position, 6 zero bytes, 0x4100}`: THPS2's car-road points (L2 below).
- **Per-model sizes** (max faces / vertices in one model): THPS2 Hangar 34/67, Warehouse 55/54; THPS3 up to 127/216 (Foundry 120/216);
  THPS4 up to 76/82.
- **The sets (L2, code):** `runtime/level_set.hpp` `kThps3` = 2, `kThps4` = 3; `set_row` (a row the set wrote), `imported_row`, `imported_levels`
  (base, `<base>_T`, name, THPS2 bank), `imported_files` (the four one-player files), `imported_writes` (rows from row 0: name, city "THPS3"/"THPS4",
  THPS1's pictures and map words, intro 0, goals all -1, not a contest, +0x1a8 the out-of-bounds list; the window's gap list = its terminator alone).
  Host: `standalone_level_set.cpp` (refuses the set when any level's file is missing, printing which; keeps THPS2's bytes per address and puts them
  back before any set's writes, so THPS1 -> THPS3 leaves no THPS1 bank), `standalone_files.cpp` `read_game_file` (a file whose lower-case leaf is
  `<base>.` or `<base>_` of the set: from the import folder, a mod still in front). On imported rows: thps1_row false (THPS2 rail layout),
  render_row 14, atmosphere_row 0 (Hangar's), no D3DLevelName (no `newtex/`), the window's empty gap list and no gap counted, every power-up
  hidden without the assert (as retail's rows 10..12), opcodes 0x12c (since 2026-12-25 a teleport in every mode, `docs/THPS4_CAREER.md` "Teleports")/0x12e (0 bytes) and 0x12d (2) stepped over in the dispatcher and the skip
  walker, New York's open subway rule off. Kind 0x21 reads goal index -1 = the row's +0xa4 (intro z, 0): kind 4's model, then hidden.
- **Banks picked** (`level_set.cpp`; since L6 only for an import without sound): Foundry hangar, LA ny, Rio ss, Suburbia venice, Airport hangar, Skater Island ss, Canada philly, Tokyo
  bullring, Downhill JAM; College school2, SF venice, Alcatraz philly, a5und hangar, Shipyard ware, Kona ss, London ny, a9xxx hangar.
  "Playing unloaded sound N" is heard often (Foundry: 169 x1104, 57 x641, 4xx; College: 119 x469): ids the levels' scripts ask for that the THPS2
  bank lacks. L6's matter.
- **Rio's type-1000 nodes are THPS2's own** (L2 correction of L1): type 0x3e8 is the car-road point (`trg_decode_node_position` knows it; eight
  THPS2 TRGs have them, Bullring 72). Rio's two chains (827..834, 836..843) are driven by two type-1 baddies of kind 0xd5 (a traffic car),
  nodes 835 and 844. Nothing to do.
- **L2 runs** (`boot.py --set thps3|thps4 K`, `build/play/thps34/set/`): College (THPS4 row 0) and Foundry (THPS3 row 0) finish two minutes, draw
  right; asserts only "Failed to turn reverb on". With `aafoun_o.psx` missing: "level set: THPS3 refused: ... lacks 1 of its levels' files
  (aafoun_o.psx)" and the run plays THPS2's Hangar.
- **Community tools:** thps2-tools (codeberg thpsdump, MIT): THPS1/2 formats, the hash. DCxDemo WAD-Tool (GPL-2, C#): HED/WAD for THPS1 to 4 PSX.
  GreaseMonkey's public-domain THPS2 `.psx` format gist (iamgreaser). A THPS4 PSX static recompilation exists (alexbeavs-ps1-ports, PolyForm
  Noncommercial: no format notes). Nobody has published a THPS3/4 PSX level port to PC THPS2.
- **L3 runs** (`boot.py --set thps3|thps4 K` for K in 0..8 / 0..7, `build/play/thps34/set/<set>-K/`; sheets `build/play/thps34/l3/sheet3.png`,
  `sheet4.png`): all finish two minutes of seeded riding and draw. Asserts left: "Failed to turn reverb on" (all), "trickdb.cpp(1335) not four bits"
  (THPS3 LA, Rio, Skater Island, Canada, Tokyo, Downhill: THPS2's own deck-bitmap assert), Alcatraz one "Illegal Goal (%d)" (`object_script.cpp`
  0x4123 "if goal N got" with N >= 11: THPS4 has more goals; the block is skipped, as retail would; left alone).
  **Parallel runs:** three `boot.py` at once collide at the start (no-CD exe step): run them one at a time or 90 s apart.
- **Split Screen** (`scripts/play/thps34/split.py thps3|thps4 ROW...`, `build/play/thps34/split/<set>-ROW/`): every row loads the one-player files
  (`<base>.psx` / `_g.psx`, `_l`, `_o`, `_t.trg`; THPS2's PC game has no per-level `_2.psx` either, only `SKB1_2.PSX`): the discs' `_2.psx` are never
  read and need not be imported. Both players spawn and ride; the one-minute Trick Attack ends on GAME OVER. No memory or cap trouble seen.
- **Sound ids past the bank table** (L3 fix, `audio_game.hpp` `bank_record`): `kBankTable` 0x029d7d20 holds 400 pointers (to `kAudioOpen`; the old
  comment said 128; THPS2's ids reach 0x18b). THPS3/4 scripts ask for 434..464 (Tokyo), 641, 1104 (Foundry): retail reads the words past the table
  as a record (Skater Island: CRASH in `store_pitch`). With an imported set, an id >= 400 is "not loaded" ("Playing unloaded sound N").
- **Texture wobble loop** (L3 fix, `render_m3d.cpp` `apply_texture_wib`, 0x00461cf0 M3D_ApplyTextureWib): the UV re-wrap loops `while` the four UVs
  straddle bit 16, stepping by a wrap from the face's texture word; a word with no size bits gives step 0: Airport and Tokyo hung at level start.
  Capped at 64 steps and a non-zero step (smallest step 0x800, period 0x20000: every case retail finishes is unchanged).
- **Every-gap award** (L3 fix, `front_load.cpp`): `Career_GotAllGaps` is `kTotalGaps <= gaps got`; an imported row's empty gap list makes it 0 <= 0, and
  the front showed "UNBELIEVABLE!!! YOU'VE FOUND EVERY GAP!" and unlocked Private Carrera (`0x00416f80(0x80)`, flag 4 of 0x0056a68c: the save)
  after a Split Screen round. Skipped on imported rows. THPS1 rows have a real gap list (not affected).
- **Names from the THPS4 exe's level table** (`SLUS_014.85`, row = name ptr at -4 from the `<base>_T` ptr, stride 0x68): College "California College",
  SF "San Francisco Pier", Alcatraz, "The Sewers" (a5und: sewer tunnels, green grates, a skatepark in them: confirmed in frames), Shipyard,
  "Kona Skatepark", London, **a9xxx "Little Big World"** (a skater-shrunk house: kitchen tiles, a wall socket, a window; the set's name now).
- **"DON'T DO DRUGS!"** shows on Alcatraz and Little Big World: a bail line from THPS2's message list; THPS4's exe has the same list tail
  ("Out of bounds!", "Nice one!", "You suck!", "Don't do drugs!", "You got shafted", ...): most likely the level's own line, not a mismatch.

- **L4 code** (`src/launcher/thpsource2/core/`): `chd.cpp` `ChdFile` (v5 only; the map: 16-byte header {u32 packed bytes, 48-bit first hunk offset, u16 CRC,
  length/self/parent bits}, a 16-symbol Huffman code of max 8 bits sent RLE in 4-bit fields, types then per hunk length+CRC16 / self index; the
  rebuilt 12-byte entries' CRC-16/CCITT is checked). `cdlz`/`cdzl` hunks: {ECC bit per frame}{u16 BE packed sector size}{sector data, LZMA
  raw lc3 lp0 pb2 or raw deflate}{subcode}; only the sector data is unpacked (the subcode and dropped sync/ECC bytes are outside the Form 1 user
  data), so a CD hunk's CRC is not checked. `DiscImage` opens a `.chd` as 2448-byte frames, data at +24. `neversoft_wad.cpp`: `ps1_disc_level_set`,
  `NeversoftWad`, `import_ps1_levels` (`.cue` resolved to its data track). The launcher links `runtime/level_set.cpp` + `thps1_data.cpp` for the file lists.

- **L5 code:** `core/neversoft_wad.hpp` `ps1_image_level_set` (-1 no PSX image, 0 refused, else set), `ps1_levels_imported`, `remove_ps1_levels`;
  `app/main.cpp` `use_level_disc`, `poll_level_import`, `imported_levels_section`, `Pick::Ps1Disc`; `core/settings.cpp` `split_level_list`,
  `split_level_set/row` (ids 23..31 THPS3, 32..39 THPS4; env OT_LEVEL_SET=thps3|thps4, OT_QUICK_START=row). Game: `level_set::imported()` makes
  `standalone_scores.cpp` (run end, combo card, sessions) and `standalone_stats.cpp` (whole poll) skip; `write_round` writes 23/32 + row.
  Arcade (L5b) would need: arcade_lists.hpp ids and lists, scores.hpp kBoardLevelCount/set column "thps3|thps4", stats.hpp level range, the
  set swap in `options_each_poll` for sets 2/3, and then the skips above removed. (Done in L5b: the skips are gone.)
- **L5b code** (facts in `docs/ARCADE_MODE.md` "Level pages"): `arcade_lists.hpp` pages (`paged`, `page_list`, `page_of`), `host_options().imported_sets`
  (`level_set_imported`), `scores.hpp` `kThps3First`/`kThps4First`, `set_level`, `set_word`, `game_name`, `kBoardLevelCount` 40; `stats.hpp`
  `level_gap_total` past the generated 23-entry table is 0. CMenu loops forever when every line is disabled: a greyed page keeps NOT IMPORTED enabled.
  Probe `scripts/play/thps34/arcade.py`.

- **L6: where the PSX sound ids live** (THPS3 `SLUS_014.19`, MIPS, load 0x80010000, file +0x800): `SFX_PlayX` 0x800532f8 (found as the target of 136 calls
  with `$a1` = 0x2000) strips bit 0x4000, looks the id up in the level bank's u16 list (0x80054648, list 0x800be5d0) then the skater's (0x800545f4,
  0x800be9c0), 72 each, and reads a 12-byte voice record (0x800be270 / 0x800be660). The lists are filled at bank load (0x80054430) from `<bank>.SFX`: the
  VAB's name with `VAB` swapped for `SFX`. No id table is in the exe (641 and 1104 occur nowhere in it). PC THPS2's `ALL.PKR` `data\*.SFX` are the same
  tables (PC `NY.SFX` = PC VABLookup bank 7: ids, volume/4096, tuning).
- **`.sfx` entry** (16 bytes): u8 0xfe looping / 0; u8 program; u8 tone; u8 tuning (PC's field; 60 = as sampled); u16 4096 or 8192 (no PC field); u16
  volume (4096 = 1.0); u16 id; u16 0; u32 0. Ends with a -1 word. Foundry 49 entries, LA 45, Rio 39, Suburbia 37, Airport 39, Skater Island 32, Canada 38,
  Tokyo 38, Downhill 37; THPS4 `sub` 33. `ny.sfx` is 0 bytes on both discs. Skater banks: THPS3's `skate2*.sfx` = PC's ids but 473 (and 184..187, 384
  missing from `skate2`): PC's skater banks are kept.
- **THPS4's rows all name `sub`** (its exe's level rows: name, city, vab "sub", ...): THPS4's own `sub.vab` (32 VAGs, 314,608 bytes), not THPS3's (34).
  THPS4's disc holds THPS3's nine banks too (leftovers) and an unnamed 33-VAG bank (hash c32151a1).
- **VAB samples past the file:** the size table lists 58 VAGs, the file holds the header's count; Rio's tone (0, 6) names VAG 48 of 44, THPS4 sub's (4, 6)
  33 of 32. Their entries are left out of the imported `.sfx`.
- **Pitch:** the PC engine plays a record at tuning / 60 * 44100 Hz (`standalone_audio.cpp` `frequency_of`), absolute: the WAVs are resampled to 44100
  from 44100 * 2^((60 - centre) / 12) (centre 84 = 11025 Hz, most tones). Foundry's id 1 (wood roll) vs PC `ROLLWOODA.WAV`: same length, correlation 0.986.
- **L6 code:** `runtime/level_set` `Ps1Sound`, `parse_ps1_sfx`, `imported_banks`, `imported_sound_banks` (records + aliases), `sound_alias`, rows name
  THPS2's bank names of 4.. (`kThps2BankNames`); `audio_game.hpp` `bank_record`; `standalone_level_set.cpp` `imported_sfx` (banks 4..12 freed and marked);
  `standalone_files.cpp` serves `ps1_*.wav`; launcher `core/ps1_sound.cpp` (VAB, VAG ADPCM, resample, WAV), `neversoft_wad.cpp` import, `ps1_levels_sound`,
  Settings line. 66 THPS3 ids aliased (399 down). Facts copied into `docs/launcher/setup.md` "The levels' own sound". Probe: `build/play/thps34/l6/`
  (`import_probe`, `dis.sh` MIPS disassembly with a scratch capstone), `boot.py --import DIR`.

- **L8: the gap tables** (2026-12-21, probes in the untracked probe folder `thps34-gaps/` of the build tree: `dump.cpp` copies an ISO file off a CHD with the launcher's core,
  `table.py`/`t2.py`/`ovall.py` dump). Both use THPS2's PSX record: 12 bytes, u32 kind, u16 id, u16 points, u32 name pointer; a header row is
  kind 0x80, id 0xfffe, points 0 ("AIR GAPS", "GRIND GAPS", "MANUAL GAPS", "LIP GAPS", "OTHER GAPS", "Wall Grind Gaps"); kinds seen 0x13, 0x19, 0x10013,
  0x20019, 0x22, 0x27, 0x33, 0x47 (THPS3), 0x17, 0x31, 0x37, 0x117, 0x1017 (THPS4).
  - THPS3: one table in `SLUS_014.19` at 0x800bd108 (file +0xad908; load 0x80010000, file +0x800), 266 rows and an end row (kind 0, id 0xffff):
    237 gaps, ids by level (LA 1000.., Canada 2000.., Suburbia 2100.., Skater Island 2200.., Airport 2300.., Rio 2400.., Foundry 2500..,
    Tokyo 2600.., Cruise Ship 2800..). Ids a TRG opens (0xc9) with no row: Airport 2300, 2353, 2356; Canada 2003, 2043; Tokyo 2601; Rio 2404, 2457.
  - THPS4: not in the exe. A relocatable overlay in CD.WAD, HED hash 0x9eb19417 (76,440 bytes; 0x5541e9b5, 71,592 bytes, holds the same records;
    neither name is known; `levelsel.pre` also carries a copy). Name pointers are offsets into the overlay itself (base 0). One block per level
    from +0xc6dc (College) to +0xd6b8: section headers each followed by fixed slots, unused slots all zero; 285 gaps, ids by level (College 1xxx and
    1xx, SF 2xxx, Alcatraz 3xxx, Kona 7xxx, ...). Every id the THPS4 TRGs open has a row but San Francisco's 2402.
  - gaps.bin (step 2): rows headers included, disc order, THPS4's empty slots dropped; THPS4's blocks run category by category (8 AIR blocks, then
    MANUAL, GRIND, LIP...), not level by level: step 3 groups rows into a level's list by id range. Reader: `level_set.hpp` `parse_imported_gaps`.
  - Each level's TRG opens its gaps with command 0xc9 as THPS1/THPS2 do (`scripts/play/retail/gap_totals.py`'s rule): THPS3 7 (Cruise Ship) to 52 (Foundry), THPS4 14 (Little Big World) to 43 (Zoo).
  - Step 3 (2026-12-21): `level_set.hpp` `imported_gap_lists` / `imported_gap_level` / `imported_gap_list`, the window grown to 0x8000 (lists from +0x4000;
    THPS3 11.8 KB, THPS4 14.6 KB of 16). Row ranges: THPS3 by hundreds (LA 10, Canada 20, Suburbia 21, Skater Island 22, Airport 23, Rio 24, Foundry 25,
    Tokyo 26, Downhill 28: `aadnhl` is the 28xx table's "Cruise Ship" ids), THPS4 by the base digit (d00..d99, d000..d999); every disc gap lands in a level.
    Checked: `thps34-gaps/l8s3/` (probe on the step 1 dumps, gaps.bin written from them, boot runs: "THPS4 gaps: 285", SF's pointer 0x7ff147bc).
    No run saw a gap land (seeded riding): the lookup is THPS1's, unchanged.
  - Step 4: `stats.hpp` `set_imported_gap_names(set, rows)` fills levels 23..39's names (cut to 35, as the game's list) from gaps.bin; main.cpp `load_stats` reads them. No gaps.bin: 0 gaps, the card as before.

- **L9 step 2 facts (2026-12-21): a pre-made park from Arcade (the page was removed 2026-12-24, `docs/ARCADE_MODE.md` "Parks page").**
  - The 50 parks: `PARK0.PRK`..`PARK49.PRK` in ALL.PKR `data/`, names in `CDPARKS.TXT` (`N<TAB>$Name`, CRLF; the game's own list, LevelEditor::load_labels).
    All retail current format (magic 0x4e25), 10 gap records, 8 score rows. Sizes: 16x16 (10), 24x24 (25), 30x30 (2), 30x18 (5), 60x6 (8). Odd ones:
    PARK9 "Montana" 30x30 holds 7 pieces (near empty floor: look at it in play before listing it); PARK40 "Moat" carries a junk score row ("333", 0x33333333).
    Arena-like names (Two Lane Raceway, Congested Raceway, Obstacle Course, Tag Maze, Tag Arena, Race Away, The Milve Raceway) are ordinary parks to ride.
  - Retail's route (LevelSelect::update, level_select.cpp): level 0xd -> mode menu "Pre-made parks" (row 4) -> ParkMenu kind 0 (0x004329d0) ->
    `menu_process` mode 0 (0x00432c60): `park%d.prk` -> FileIO_OpenResource 0x00449030 (size) + LoadResource 0x00449230(buffer) + Sync 0x00449660 into the
    editor's block `*(*0x005614cc)`; NetGame::set_custom_level(0, name) sets the custom-park byte 0x005614c4 = 1; set_park_name puts the label at 0x0053d7b4
    (0x00561450 = 0); the level select sets map state 0x005614bc = 3; Play answers level 0xd. LevelEditor::load_buffer (0x00433280) parses the block at
    state 3 and sets 2 (Retry builds from the parsed statics).
  - **Done from the host, it boots (probe, 64-bit, free skate and Arcade):** at the skipped level select (`options_before_call`, `q.level_select == 1`) the
    file name in the scratch window (0x7ff0ffc0 is free), those three FileIO calls through `call_native_or_seam`, 0x005614bc = 3, 0x005614c4 = 1, the label,
    answer 0xd. The block exists from the front shell's `alloc_maps` (state 1 at the first level select). RADlands (PARK3) rides; Arcade's home menu runs
    over it; FREE SKATE -> School II after it loads School II once 0x005614c4 is set back to 0 (the host must clear it on every non-park pick: tables 0xd,
    the HUD and the end menus read it); a second park load at state 2 parses again (state 3 forced). Frames: `build/play/qs/l9-park3{,a,b,c}/`.

## THPS3's goals (THPS3goals)

- **G1: the goal table is THPS3's level table** (2026-12-21, static; `SLUS_014.19`, load 0x80010000, file +0x800; probes `thps3-goals/`:
  `rows.py EXE` dumps the rows, `gaps.py` the flagged gaps, `refs.py`/`xref.py`/`imm.py` find pointers, `lui`+`addiu` pairs and field immediates;
  MIPS disassembly `build/play/thps34/l6/dis.sh EXE VA COUNT`). 0x800b9404 (file +0xa9c04), 11 rows of 0x174 bytes in this order: Foundry, Los Angeles,
  Rio, Suburbia, Airport, Skater Island, Canada, Tokyo, Downhill, the custom park ("Custom park name goes here"), a blank row. The row:
  | THPS3 PSX | What | PC THPS2 (stride 0x1ac) |
  |---|---|---|
  | +0, +4, +8 | name, city, bank short name (pointers) | +0 name inline, +0x40 city |
  | +0xc | u32 contest: 1 for Rio, Skater Island, Tokyo | +0x48 u8 |
  | +0x10 | 1 but Foundry and Skater Island: unknown | |
  | +0x14 | world name `aa<base>_T` (pointer) | +0x4c |
  | +0x18..+0x20 | three scores: contests Rio 50,000/35,000/20,000, Skater Island 75,000/50,000/25,000, Tokyo 100,000/70,000/40,000 (the medals' scores, likely; G6); others 10,000/25,000/75,000, Canada 50,000/125,000/250,000 | |
  | +0x24..+0x2c | 20,000 / 7,000 / 3,000: gold/silver/bronze cash | +0x5c..+0x64 |
  | +0x30, +0x40 | `s3mv*.bmp`, `s3lv*.bmp` | |
  | +0x44 | goals needed to open: Foundry 0, LA 4, Rio 10, Airport 18, Skater Island 26, Tokyo 35, Downhill 50,000,000 (never) | +0x7c is cash needed |
  | +0x48 | medals needed: Suburbia 1, Canada 2 (when nonzero it replaces +0x44; 0x80026200, medals counted at 0x800261a8 from the contest rows' 0x1c00 bits) | +0x80 |
  | +0x78, +0x7c | gap id range (Foundry 2500..2599) | +0xb0, +0xb4 |
  | +0x80 | ten goal rows of 0x18 | +0xb8 |
  | +0x170 | the bail-message list (NULL-ended pointers: "Auto punking", ...) | +0x1a8 |
  The goal row is PC's: +0 type, +4 count/threshold, +8 noun, +0xc cash, +0x10 text, +0x14 0. Types 0..7 are THPS2's (0 score, 1 SKATE, 2 goal gaps,
  4 count, 5 trick gaps, 6 tape, 7 100%). Only the USA disc checked: another region's exe has other addresses (G2 finds the table by its rows).
- **The career order is the table's**: Foundry, LA, Rio (contest), Suburbia, Airport, Skater Island (contest), Canada, Tokyo (contest). Not L7's Progress order
  (Foundry, Canada, Rio, ...: the PS2 game's). "Level Goals: %d of 50": the five goal levels x 10.
- **The goals** (cash 100/200/500 for the scores, 150 each, 200 the 100% row; $1,900 a goal level):
  | Level | High/Pro/SICK | count goals (type 4, N = 0x42c0's argument) | goal gap (2) | trick gap (5): noun | others |
  |---|---|---|---|---|---|
  | Foundry | 10,000/25,000/75,000 | 0 Valves Unjammed (5 VALVES), 1 Activate Press (1), 2 Grind The Control Booth (1) | - | Cannonball over the Halfpipe: "Cannonball" (gap 2500 "[Over the Halfpipe]") | SKATE, tape, 100% |
  | Los Angeles | 15,000/40,000/100,000 | 0 TRANSFORMERS SHUTDOWN (5), 1 Grind The Electric Rail (1) | Elevator Grind (1043 "[Elevator Grind!!]") | Kickflip Over Elevator Lobby: "Kickflip" (1002 "[Wrath of God!]") | same |
  | Suburbia | 20,000/50,000/150,000 | 0 Appall The Appliances (5), 1 Disrespect The Dishes (3), 2 Ice The Ice Cream Man (1) | - | 360 Flip The Weathervane: "360 Flip" (2114) | same |
  | Airport | 40,000/100,000/200,000 | 0 Snag The Flags (5), 1 Lost Luggage Found! (5 Suitcases) | Grind The Plane (2354 "[Plane Bash]") | Nosebluntslide The Airport Sign: "nosebluntslide" (2347 "[Hey Get Down]") | same |
  | Canada | 50,000/125,000/250,000 | 0 Totem Poles (5), 1 Blow up the Tree (1) | Ollie over the Pool (2001 "[Over the Pool]") | Nosegrind Over The Tree: "NOSEGRIND" (2040 "[The Tree]") | same |
  Contests (Rio, Skater Island, Tokyo): ten type-0 rows, High/Pro/SICK 10,000/25,000/75,000 and placeholders "a Score - 100,000" .. "g Score! - 10,000,000"
  (cash 1,000 .. 100,000): not goals. Downhill: ten type-8 rows (n 1000..8000, 10,000,000; the cash word 1000..1007; no text), and it never opens in the
  career: type 8 is no THPS2 type; treat Downhill as a level with no goals.
- **How each kind fires.** Score, SKATE (power-ups 4, 5, 6, 10, 15), tape (16) and 100% are THPS2's own paths. Goal and trick gaps: the gap record's kind has
  THPS2's flag in its high u16 (1 goal gap, 2 trick gap: PC `gap_is_goal`/`gap_is_trick` read +2), the 8 gaps above are the only flagged ones, one of each a
  level, and gaps.bin keeps the kind whole. THPS2 checks a trick gap on landing by finding the type-5 row's noun in the combo's trick names, case-insensitively
  (`hud_panel.cpp`): Kickflip, 360 Flip, BS/FS Nosebluntslide, BS/FS NoseGrind are THPS2 names; **Cannonball is not** (not in `TRICKS.BIN` or
  `ALLTEXT.TXT`), so Foundry's trick goal cannot be got as is. No THPS3 TRG uses 0x4123.
- **Count goals are per index in THPS3, not in THPS2.** THPS3's 0x42c0 handler (0x8004785c): mode 1, "got the Nth type-4 goal" (0x80024e54) false, no
  video, then `CollectibleCounted(N)` (0x80066cc8): the Nth type-4 row (`GoalIndex(4)` 0x80024bec, then `NextGoalIndex(4, i+1)` 0x80024c4c N times), its own
  counter at player +0x1564 + 4N, at the row's +4 the counter goes to 99 and `GiveNthGoalOfType(4, N)` (0x80024cf0 -> `GiveGoal(index)` 0x80024a1c).
  THPS2's 0x42c0 (`world_script.cpp`) ignores the argument (its scripts all pass 0), checks `GotGoalType(4)`, one counter (+0x299c) and gives the first type-4
  row: on a THPS3 row every count object would count toward goal 0 and goals 1 and 2 never fire. TRG uses: Foundry N 0,1,2; LA 0,1; Suburbia 0,1,2; Airport
  0,1; Canada 0,1; Skater Island and Tokyo one stray N 0 (their rows have no type 4: nothing happens). THPS3 globals: level 0x800d6360, game mode 0x800d635c,
  player 0x800d68c4.
- **Engine work G3 needs** (beyond the row swap): (1) an N-aware 0x42c0 on imported rows (counter per N, give goal index, "got" per goal); (2) the gap goals:
  `Career::complete_gap` returns at once on imported rows, and the gap bits (`kGapBits`, 3 words a level up to 0x0056a29c) cover rows 0..12 only, so rows
  23..31 need bits of their own; (3) Foundry's "Cannonball" (decide: a THPS2 grab stands in, any grab, or the noun matched by a THPS3 trick set).
- **G1 step 3, the boot** (2026-12-21, `scripts/play/thps34/goals.py`, 64-bit, Arcade CAREER on row 0 with Foundry's files and goal rows poked over it):
  retail's level-goals checklist shows Foundry's ten THPS3 goals and cash as they would be ("aafoun_T Checklist", "Valves Unjammed $150", ...;
  `thps3-goals/checklist.png`), so the goals screen takes the rows as they are. Not seen: a letter or the tape picked up. The teleports
  (thps1/goals.py's pokes of skater 0x0056a960 +8) land and stay (y never falls) while the skater seen stays at the start: under Arcade CAREER that object
  is not the one simulated. `OT_CAREER_TEST=60:0x108` set row 0's word to SKATE + tape (0x108) but before PLAY, so the run ended on Statistics, not the
  strike-out. PLAY on the checklist starts the run 1000 to 2900 polls in. G3's test needs another route to the pickups (a single session on row 23 in the
  THPS3 set and the career mode word, or the real skater found first).

- **G2: goals.bin** (2026-12-21). `level_set.hpp` `GoalLevel`/`GoalRow`, `write_imported_goals`/`parse_imported_goals`: "OTGL", u32 levels, per level
  u32 world, contest (+0xc), goals to open (+0x44), medals to open (+0x48), ten {type, count, cash, noun, text}; strings by offset (0xffffffff none).
  The import (`neversoft_wad.cpp` `ps1_exe_goals`) finds the row whose +0x14 names "aafoun_T" and reads rows while +0x14 names "aa..._T": 9 levels,
  Foundry .. Downhill in table order (not imported_levels' order: G3 matches by world name, case-insensitively: "aaLA_T" vs base "aala"). Manifest
  `[goals]`. An older import: Settings says "no goals: drop the disc again" (`ps1_levels_goals`); the game must treat goals.bin missing as no goals.
  Checked: launcher_core_test synthetic + the real disc (OPENTONY_PS1_DISCS).

- **G3: the goals in play** (2026-12-21). Checks: `opentony_level_set_test`, `opentony_career_test` (`test_imported_row_gaps`),
  `opentony_world_trig_commands_test` (`test_imported_count_goals`), `scripts/play/thps34/career.py` (the route G1 lacked: `OT_LEVEL_SET=thps3`,
  `OT_IMPORT_DIR`=the import, PLAY's career through the real menus to row 0 = Foundry; moves from poll 2600, after the goals screen's Enters):
  S, K, A, T, E, S-K-A-T-E (bit 3), the tape (bit 8), High/Pro/SICK (bits 0..2) awarded, row 0's goal word 0x10f. Not headless: the count
  objects (Foundry's three 0x42c0 nodes are not set off by a position sweep, as THPS1's) and the gaps (need riding): their logic is in the unit tests.
  - **G3a, the rows.** `standalone_level_set.cpp` parses goals.bin and `level_set::imported_writes(set, own_sound, goals)` gives each row the goals of
    the goals.bin level whose world names its TRG (case-insensitive); a contest (Rio, Skater Island, Tokyo) and a type outside 0..7 (Downhill's 8) get
    none (-1); no goals.bin: none, as before. Log line `level set: THPS3 goals: 9 levels`. The row's gap range (+0xb0/+0xb4) is the level's hundreds
    (`imported_gap_range`: Foundry 2500..2599; THPS4 keeps 2700..2799, Hangar's, which no THPS4 gap is in). Power-ups: an imported row hid every one
    (L1, for THPS4's kinds without a model); now `WorldKit::imported_goal_powerup` lets the letters show with a type-1 goal, the tape (0x10) with a
    type-6 goal, cash (0x18..0x1a) on a row with any goal. Cash pickups write the record's money masks of rows 0..8 (THPS2's rows' words: G4's
    progress overwrite at each run start, as THPS1's). 100% (type 7): THPS2's rule (the other nine goals and every cash icon; stats and decks ignored,
    open question 3's default).
  - **G3b, count goals.** `world_script.cpp` 0x42c0 on an imported row: mode 1 and no video, then the Nth type-4 row (`level_set::nth_count_goal`),
    `Career_Got(index)`, a counter of its own at `level_set::kSetCounts` + 4*index (the window, +0x1000; zeroed by `Career::count_things` at the
    level's load), "n OF total NOUN" in Panel_CollectibleCounted's buffer and message program, `Career_GiveGoal(index)` at the count (counter 99).
    THPS2's rows keep the retail path word for word.
  - **G3c, gaps.** `Career::complete_gap` counts gaps on imported rows (THPS1's rows still return); their bits are `level_set::gap_bits` (window
    +0x1040, three words a row, zeroed with each set swap; THPS2's `kGapBits` untouched); a flagged gap parks nothing on an imported row without that
    goal type (contests, Downhill, no goals.bin). The trick gap is matched by the row's noun in the combo's trick names as on THPS2.
    **Cannonball -> Rocket Air** (open question 4's default): `level_set::kCannonballStandIn` replaces "Cannonball" in a type-5 row's noun and text
    ("Rocket Air over the Halfpipe"); THPS2's two-handed grab nearest a cannonball (nose and tail grabbed). The player needs Rocket Air in their trick set.
  - Window map (level_set.hpp): +0x1000 counters, +0x1040 gap bits (0x6c), both in the gap list's part, which an imported set does not use past 0x2c.

- **G4: Arcade CAREER** (2026-12-21): `docs/ARCADE_MODE.md` "CAREER pages". For G5: SPEED RUN keeps its one list (`arcade::paged` leaves it out;
  `page_count` gives a mode's pages, `career_page` is THPS3's goal levels); `standalone_challenge.cpp`'s speed run set-up tests `level_set == 1` for THPS1, so an
  imported row takes THPS2's path (every goal and the cash); COMPETITION's `list_id` maps THPS1's rows only.

- **G5: SPEED RUN** (2026-12-21): `docs/ARCADE_MODE.md` "SPEED RUN pages". CAREER's pages and chains (`arcade::chain_pages`); the set-up's THPS2 path is right for
  THPS3 rows (mask 1023); the score file keeps row 0..8 with the set column `thps3`. Check: `scripts/play/thps34/arcade_speed.py` (key times are polls).

## Unlock rules, judges, purses (ClassicCareer C1)

Static reads made before C3 built it; what was built is in `ARCADE_MODE.md` "CAREER pages".

- **One rule, three games.** THPS2 PC (0x00415910), THPS3 PSX (`SLUS_014.19` 0x80026200) and THPS1 (PARTYMOD's rows run on THPS2's code) open a level the
  same way: for **every row 0..level** (cumulative, not only the row itself), a row with medals-needed 0 needs the counter >= its need, else the count of contest
  rows with any medal (0x1c00 bits) >= its medals need. Only the counter differs: THPS2 cash earned (record +0x04), THPS1 tapes (the same +0x04: each goal row
  pays $1, the 100% row $0), THPS3 goals (record byte +0x00: goals got on non-contest levels, as PC's `give_goal` counts all ten bits). Unlock = per game,
  on Arcade's progress of that game's own ids only (retail's counter never sees another game's).
- **THPS2** (exe level table 0x0053c1f8, `kLvCashNeeded` +0x7c / `kLvMedalsNeeded` +0x80; ids = rows): Hangar 0 open; School II $1,000; Marseille (contest)
  $3,000; NY City 1 medal; Venice $15,000; Skatestreet (contest) $25,000; Philadelphia 2 medals; The Bullring (contest) $60,000. (Chopper Drop, Skate Heaven:
  $50,000,000 = never by cash; retail opens them by unlock flags, not in the chain.)
  - **Counter:** `kRecCashTotal` += goal cash (`give_goal`), cash pickups (`give_money`) and the medal purse (`GoalScreens::comp_prize_money_display` adds the
    prize to +0x04 and +0x08). Arcade's `cash_total` already has goals + pickups; C3 adds purses, counted for THPS2's ids only.
  - **Purse** (`comp_win_lose_display` 0x00419da0): row +0x5c/+0x60/+0x64 are increments, paid for each medal step not held: a fresh gold = g+s+b, silver
    s+b, bronze b; an upgrade pays the steps between. So the total a skater has from a contest = the sum for their best medal, nothing to store but the medal.
    Marseille 2,750/2,250/2,000 (gold total $7,000), Skatestreet 7,000/6,500/5,500 ($19,000), The Bullring 30,000/20,000/12,500 ($62,500). All three gold
    $88,500; goals $53,750 + pickups $3,750 = $57,500 (A11's figure). Before The Bullring at most $83,500 can be had: $60,000 is reachable.
  - **Judges** (row +0x50 t_mid, +0x54 t_high, +0x58 t_low; `Competition::judge_score`): Marseille 50,000/35,000/20,000, Skatestreet 75,000/50,000/25,000,
    The Bullring 100,000/70,000/40,000. Deduction `rand(3)+5` on level index 2, `rand(10)+10` elsewhere (x player +0x174), `judge_bail_percent` 100.
- **THPS1** (PARTYMOD `level.c`, "derived from SLUS_008.60"; `scripts/play/thps1/rows.py parse_partymod`; ids 14..22). `CashToUnlock` is a tape count (so the
  open question's two readings are one): Warehouse 0; School 2 tapes; Mall 5; Skatepark Chicago (contest) 8; Downtown 1 medal; Downhill Jam 13;
  Burnside (contest) 18; Streets 2 medals; Roswell (contest) 26. A tape = goals 0..4 (High, Pro, S-K-A-T-E, the five things, the hidden tape), 5 a level, 30
  in all; the 100% row (bit 5) pays 0 and is no tape. Contest purses: GoldCash/SilverCash/BronzeCash all 0 (THPS1 had no money): a THPS1 medal pays $0.
  - **Judges** (row +0x50.., PARTYMOD Gold/Silver/BronzeScore, already in `thps1_data.cpp`): Chicago 30,000/12,000/5,000, Burnside 40,000/22,000/15,000,
    Roswell 40,000/30,000/25,000.
  - **High/Pro before the 2026-12-20 ramp** (b34927c~1: PARTYMOD's own, `convert.py` passed them through): Warehouse 5,000/15,000, School 7,500/25,000, Mall
    10,000/30,000, Downtown 15,000/40,000, Downhill Jam 20,000/40,000, Streets 25,000/50,000 (contest rows: 10,000/30,000, no run shows them).
  - **GOAL_CASH before the ramp** (8db4ba1, = b34927c~1; High, Pro, SKATE, five things, tape, 100%; $4,000..11,000 a level, $42,500): warehouse
    (500, 750, 600, 650, 1000, 500), school (600, 900, 800, 1000, 1200, 500), mall/vans (750, 1250, 1000, 1250, 1500, 500), downtown (1000, 1500, 1250, 1500,
    1750, 500), jam/burnside (1250, 1750, 1500, 1750, 2000, 500), sf/roswell (1500, 2500, 2000, 2000, 2500, 500). C2 restores these and drops `SCORES`/`SICK_SLOT`
    (slot 6 type -1 again). This is Arcade's display cash; THPS1's unlock counts tapes, not these dollars.
- **THPS3** (`SLUS_014.19` table 0x800b9404, rows of 0x174; ids 23..31 = table rows 0..8). **The career order is the table's**: Foundry, Los Angeles, Rio
  (contest), Suburbia, Airport, Skater Island (contest), Canada, Tokyo (contest), Downhill (never: 50,000,000 goals). The plan's "Foundry, Canada, Rio, ..." is
  the PS2 game's: the PSX disc we import has its own, and its needs are built for it; today's CAREER chain (23, 24, 26, 27, 29) is already this order minus
  contests. Needs (+0x44 goals, +0x48 medals): Foundry 0; LA 4 goals; Rio 10; Suburbia 1 medal; Airport 18; Skater Island 26; Canada 2 medals; Tokyo 35
  (of 50: five goal levels x 10).
  - **Judges** (+0x18/+0x1c/+0x20 = PC +0x50/+0x54/+0x58): Rio 50,000/35,000/20,000, Skater Island 75,000/50,000/25,000, Tokyo 100,000/70,000/40,000
    (THPS2's three, in the same order). Deduction: on the THPS3 set Rio is row 2, so PC's `judged == 2` gives it Marseille's lighter `rand(3)+5`; THPS3's own
    rule not read.
  - **Purse:** +0x24/+0x28/+0x2c = 20,000/7,000/3,000 on every row, contests too; 0x8007f0ac..0x8007f170 is PC's `comp_win_lose_display` step for step
    (0x400/0x800/0x1000 tests, the three words, then 0x80024eb8 the medal): a fresh gold pays $30,000, silver $10,000, bronze $3,000; three golds $90,000.
  - **goals.bin carries** world, contest, open_goals (+0x44), open_medals (+0x48) and the ten goal rows (`level_set.hpp GoalLevel`, launcher
    `neversoft_wad.cpp` read), but **not** the three judge scores or the three purse words. `imported_row_data` writes THPS3 rows as no contest (+0x48 0,
    +0x50.. 0, purses 0) and drops a contest level's goals. So C3's import must add the six words (goals.bin has no version field: "OTGL", count, fixed
    `kLevelBytes`; a new magic or a longer level makes older files re-read, the "AGAIN" route), and the row write must set +0x48 = 1, +0x50.. and +0x5c.. for
    Rio/Skater Island/Tokyo. Read from the user's disc at import, never shipped. Without the thresholds `judge_score` divides by 0.
- **Where the medal lives (C3).** `arcade_career.tsv` stays as it is: the contest's medal goes in its line's goal word as retail's record keeps it (0x400 gold,
  0x800 silver, 0x1000 bronze; `merge` ORs, best = lowest bit set). Contest ids (2 5 7, 17 20 22, 25 28 30) never had lines, so an old file reads unchanged and
  contest medals start empty; no new column, no v3 (a 6-field line would be skipped by today's reader: `f.size() != 4 && != 5`). Purse in `cash_total` from
  the best medal (THPS2 and THPS3 sums above; THPS1 0). `countable()` must keep the medal bits out of goal counts (it masks by game today).
- **How a CAREER contest pick runs (C3).** COMPETITION already is front mode 1 (`quick_front_mode`: Competition and Career both `kModeCareer`) on a row whose
  contest byte is set, so a CAREER pick of a contest row runs retail's heats unchanged: the clock's 60 s heats, judges, `switch_on_end_level`'s mode-1 contest
  branch (`switch_on_end_heat`; its `arcade_career` 0xb shortcut already excludes contest rows), standings at 0x17. Host side, `standalone_challenge.cpp`:
  - `challenge_prepare_level`: the Career branch returns before the competition set-up; a contest id must take the competition set-up instead (keep
    `judge_level` -1 and `judge_thresholds` 0 = the row's own +0x50..; no `co::judging`, no `g_made_contest`, `crowd_everywhere` off: the contest rows' own
    crowd, THPS2 rows +0x84 = 1).
  - `challenge_before_call`: the competition branch (all goals, money masks 0xffffffff) but with the stored medal bits seeded into the level mask, not cleared
