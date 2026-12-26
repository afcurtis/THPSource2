# What THPS1's Dreamcast disc and the THPS3 and THPS4 PSX discs give besides levels

Agent notes (plan PSXAssets.md). The levels, gaps, goals and level sound: `docs/THPS34_LEVELS.md`, `docs/launcher/setup.md`. One import makes both.
THPS1's comes from its Dreamcast disc since 2026-12-24 (plans dreamcastTHPS1.md); its PSX disc is refused.

## Layout

`Data\Imported\<THPS1|THPS3|THPS4>\` (the game: `level_set_import_dir`, `OT_IMPORT_DIR` overrides the root). `runtime/imported_assets.hpp` (header only, launcher and game)
has the kinds, folder names, versions, manifest reading and the tables' readers and writers; namespace `runtime::imported`.

| Kind | Folder | What is in it |
|---|---|---|
| `kSkaters` (THPS1: "The Dreamcast disc's skaters") | `skaters\` | each style's `<model>.psx` + `.psh`, its two-player model, the faces `s2face*.bmp`; `roster.tsv`: name, short, face, styles (`model:low` joined by `\|`), eight decks |
| `kDecks` | `decks\` | 64x256 8-bit BMPs under the disc's names (the same name on two discs is two pictures), and their boards in play (A3); `decks.tsv`: file, name, owner, slot (no name or owner: the exe does not list it) |
| `kMusic` | `music\` | a file a song, only its own sectors: THPS3/4 `song<NN>.xa` (NN = the length table's entry; THPS3's 0 to 8 are ambience, `is_song`), THPS1 by film (`dk.adx`: CRI ADX as in the film); `songs.tsv`: index, file, sectors, rate, channels; `music.txt`, `credits.txt` |
| `kTricks` (not THPS1) | `tricks\` | `tricks.bin`, `sk2anim.psx/.psh`, `anims_fe.psx/.psh`, `exe.bin`: the boot file whole (load 0x80010000 at +0x800), for tables a later kind needs. Used by the merged trick list (`launcher/trick-sets.md`, "Imported tricks") |
| `kPictures` | `pictures\` | loading pictures, level pictures, the balance meters |
| `kItems` | `items\` | `items.psx`, `skmedals.psx` (THPS1's converted, with `<key>.png`: a texture pack as `levels\` is), THPS4's `sk4items.psx`, under the disc's names (the game's own copies, `sk3items.psx` / `sk4medal.psx`, stay in the set's folder) |
| `kFilms` | `films\` | every `.STR`, lower case; THPS1: every `.SFD` without its stuffing ("THPS1's Dreamcast films" below) |
| `kLevels` (THPS1 only) | `levels\` | the Dreamcast's level and car files as version 4 ones (`imported::dreamcast`, "Version 6" below), and `<key>.png`, each texture in full colour: the folder is a texture pack |

- **Sectors.** `.xa` and `.str` files are 2336-byte sectors (`kSectorBytes`): subheader twice (file, channel, submode, coding: 8 bytes), then 2328. Audio: submode bit 0x04, 2304 bytes of XA ADPCM
  at +8. A film's picture sector: 2048 bytes at +8. The error-correction bytes (+2060 on) of a data sector read from a .chd are zeros.
- **Manifest.** `manifest.ini` `[asset.<folder>]`: `version`, `count`, `bytes`, then `file = size [sha256]` (no hash for songs and films). A kind the disc did not give: `version = 0`, `error = why`.
  `imported::has(states, kind)` = imported in today's version. Raise `KindInfo::version` when a kind's files change: Settings then asks for the disc again.
- **A kind on its own.** `core/ps1_assets.cpp` `kReaders`, one function a kind, run after the levels. One that fails, or is not asked for (`import_ps1_levels(..., kinds)`), keeps what the import before had
  (hard links), else is an `error` line; the levels never fail for it. THPS1 has no levels here: it fails only if no kind reads; its kinds are `kDreamcastKinds`.
- **A new kind:** a row in `Kind` / `kKinds`, a reader in `kReaders`. A new disc file (not in CD.WAD) goes in `ps1_asset_disc_files` too, or a zipped image is not unpacked far enough (`unpack_image` looks at the listing again each time it has what it wanted, and counts folder `X\`'s end itself: until A12 THPS4's films in `X\`
  were cut off a zipped image, `version = 0, cannot read X/...`; the disc has to be added again).

## Disc facts

- **THPS1's PSX disc**, read only to refuse it by name: its `CD.HED` has names (NUL-ended, padded to 4), u32 offset, u32 size, 0xff at the end; known by that and `hawk.psx` + `b1hawk01.bmp`, any region.
- **THPS1's Dreamcast disc.** Program `1ST_READ.BIN`, loaded at 0x8c010000 from its first byte (`exe_base`), the same tables on both discs. 130 decks (96 named: the eights of its ten skaters, Private Carrera and Officer Dick), 33 pictures
  (no `loading.bmp`: nothing asks for it), ten songs: seven on both discs, AIM, AQUASKY and GRAND (these three mono) on the European, EVENRUDE, SPEED and VANDALS on the American. 29 films. An import is 449 MB (American) or 436 MB, 341 and 337 of it films, 63 songs, 32 the levels; 4.2 s from a `.chd` on 12 threads, 8 s on 4 (24 s on one, before 2026-12-26; `ChdFile::Ahead`, `Conversions`).
- **Its songs** are in the `.SFD` films named for the bands (60 MB each, picture stuffing): an MPEG-1 program stream, stream 0xC0 is one ADX file (`core/sfd_audio.hpp` takes it out as it is). `runtime/adx_audio.hpp` (`adx::Song`: length, sound, jump) is read by
  the game (`xa_source.cpp`) and the launcher's player. Checked against the PSX's `dk.xa` and `evenrude.xa`: the same recordings, correlation 0.98 and 0.9995 at lag 0. Their names in lists stay `dk.xa` (`disc_music.hpp` `song_key`).
- **Exe tables are found by shape** (`ps1_exe_roster`, `ps1_exe_decks`, `ps1_exe_songs`), so every region works. Roster: eight deck pictures 0x20 apart, name before them (THPS1 -60, models -108; THPS3/4 -8, model pairs from -40).
- **Songs.** The length table is rows of eight, entry k in channel k % 8; a row starts where the longest song of the row before ends, and the rows' longest add up to a channel's length (that is how
  the table is found). THPS3's rows start at 0, 4462, 7286, 11894; THPS4's at 0, 4027. THPS3's entry 5 (1:00) is silence: not written.
- **THPS3's entries 0 to 8 are its nine levels' ambience** (sirens, waves, birds, jets; 2 and 8 the same bytes), as THPS2's `LTIX00`..`09` are; the soundtrack is 16 to 27, **12 songs**. `imported::is_song` leaves
  the ambience out of the count and the playlist; the files stay in `music\`. Nothing plays them.
- **Regions.** All assets are the same bytes but THPS4's nine loading pictures (`a?ls1car.bmp`: French and German words drawn in) and the exe.
- **An .iso has no songs or films** (2048-byte sectors drop the sound): those kinds say so.
- Counts (USA): THPS3 30 styles, 164 decks, 12 songs, 19 films, 506 MB; THPS4 32 styles, 172 decks, 16 songs, 21 films, 570 MB. 3 s a disc from a .chd on 12 threads, 5 to 7 s on 4.

- **Exe tables (USA).** Roster, stride 0x154: THPS3 0x800b7a9c, THPS4 0x800b9b00 (+0 models and `_L` models in pairs, +0x20 name, +0x24 short name, +0x28 eight decks of 0x20, +0x134 face). Song lengths: THPS3 0x800bb478, THPS4 0x800be130.
  THPS4's `secret2` (the chef) has no row. THPS3's art: 137 decks new to THPS2, THPS4's 95 new to both, by picture.
- **Trick files** have THPS2's layout: 105 tricks (THPS2), 126, 124, together 157 with the revert; no script uses a command the port lacks. Animation banks: 218, 226, 235 (THPS4's first 226 as THPS3's), every animation packed again.
- **Models.** Every skater is 19 parts, 360 to 450 vertices, parts in any order, a `.psh` to name them. `ALL.PKR` has THPS1's skaters as on its disc (`HAWK BURNQ CAMPB GLIF LASEK MUSKA ROWLEY RYNLD STEAMR THOMAS FATCOP SKATER`), with 78
  animations of their own.
- **Looked at, nothing to gain:** THPS3's and THPS4's pre-made parks and created-skater parts (THPS2's), the skating sounds, the cheats, the demo replays.
- **THPS1's decompiled source** (`Reference/TonyWasAProSkater-main`) says MIT but has no licence file: facts only, no code.

## Decks in play and the deck page (A3)

- **Names.** `thps<1..4>:<art file without .bmp>` (`runtime/deck_pictures.hpp`). THPS2's own file names are in `deck_names_generated.hpp` (`scripts/play/qs/deck_names.py`).
- **Two pictures a deck:** the 64x256 art (shop, the page) and the 32x64 board in play, trucks painted on (`s2g*`, the art's name with `g` third; the decks kind from version 2
  takes THPS3's and THPS4's). Every board in play is the art upside down. THPS1's Dreamcast disc has it as `b_*.pvr` (64x256, 565): the import makes the game's `g1*.bmp` (32x64, 256 colours: `core/pvr.hpp` `shrink`, `reduce_colours`) and keeps
  the whole picture as `b_*.bmp` (24-bit; nothing reads it yet: for the texture pack and the upscaler). The nine `b1acti*` have none: theirs is made at run time from the art and the trucks of the board it replaces.
- **List** (`core/deck_library.cpp`, launcher only): THPS2's from `Data\Unpacked\data\data`, then THPS1, THPS3, THPS4; one tile a picture, its games and skaters merged
  (`same_deck`: of the board's inside at most 1 pixel in 100 differs by more than 4/31 after a 3x3 mean; measured: same art <= 0.34, nearest different 2.2). The USA discs give
  499 tiles; 0.3 s to read. `s2dze0?a` without a name (red boards with a number) are left out; other unlisted pictures are "THPS3 deck 14", under All skaters only.
- **Page:** `View::Decks` (`main.cpp` `deck_page`, `deck_row`); `--page decks` (Arcade), `--page decks2` (Split Screen's player two). It opens on the skater's own decks (`deck_show_skater`; All for one with none). `[Arcade] DeckGame`, `DeckSkater` are what the Shuffle draws from: written while the page's Shuffle is on, and shown when it opens so.
- **Settings:** `[Arcade] ImportedDecks` (20 names by skater row, empty: `Decks`' 0..7, which stays the stat stand-in), `ShuffleDeck`; `[SplitScreen] P1Deck`, `P2Deck`,
  `P1ShuffleDeck`, `P2ShuffleDeck`. Shuffle is drawn by the launcher at each start (`OT_DECK`; the Split Screen's in `OT_SPLIT_SCREEN` `deck1=`, `deck2=`).
- **Game:** `CoreKit::setup_appearance` asks `HostOptions::board_picture` (Arcade and Split Screen only) before loading `s2g*`; `standalone_deck.cpp` hands the file backend the
  chosen board under a name of its own (`otdNNNNN.bmp`). A picture that is not there: the board retail would load. Arcade's DECK row steps the eight and then the named one.
- **Split Screen with no deck named** loads `s2gbi01a` for both players whoever they are (seen in runs; not changed); `deck_row` pictures that deck (`s2dbi01a`) beside "Default deck".

## Styles in play (A4)

- **A style is its own skater's only** (the person, 2026-12-22; decks are the opposite). `runtime/style_models.hpp` `kStyles`: 39 rows (skater row, game, model, letter); every reader asks `find(row, ref)`,
  so another skater's model reads as none. A style is named `thps<1|3|4>:<model>`. Left out as copies: THPS3's B of nine skaters and THPS4's B of all (THPS2's or THPS3's files), Hawk's THPS3 B (his A but
  for the board's picture, which the deck replaces). THPS1's are in `ALL.PKR` (no disc); `RASTA` is out.
- **Settings:** `[Arcade] ImportedStyles` (20 names by skater row, so remembered per skater), `[SplitScreen] P1ImportedStyle`, `P2ImportedStyle`. `QuickLook` / `P1Look` stay the THPS2 style worn when the
  file is not there; the named one is kept. The game: `Run::style_ref`; `OT_SPLIT_SCREEN` `style1=`, `style2=`.
- **How a model is chosen and loaded.** Row's name from `Skater_SelectModelName` (0x004b1700, unchanged), then `HostOptions::style_model(player, character, name)` may put another in its place, at the two loads of play:
  `CoreKit::create_skater_objects` and `FrontScreens::skater_load_player_resources`. Retail's player select and stat screens do not ask (Classic Mode only). `standalone_style.cpp` serves `.psx` and `.psh` under
  a name of its own (`ots` + 5 hex): the names clash with THPS2's (`hawk2`), are at most 8 characters, and the region is found by the name with the player's digit for its first character.
  The name lives at `kStyleName` (0x7ff0e9c0) while it loads. The full model serves two players too; the `_L` models are not used (nor does the PC game).
- **Matched to the animations by part name.** The `.psh`'s k-th name is model k; `merge_model_parts` finds it in `sk2anim.psh`. The token before `PART_` must be the file's own name (`write_parts`). A name the bank
  lacks leaves the part on what the order held. All play THPS2's `sk2anim`.
- **Skeleton.** Every THPS2, THPS3 and THPS4 skater has the bank's rest joints exactly (`kJoints`), so those files go in as they are. **THPS1's do not:** same standing pose, but legs (and most trunks and arms)
  hang from the shoulder's height, and Hawk's, Glifberg's and Rowley's `.psh` misname parts. `fit_thps1` names limbs by place and moves each part's vertices to the joint (not the ones with flag 2: a neighbour's
  vertex by number). Steamer's and Private Carrera's bodies are shorter: `kShortJoints`, estimated from their meshes. Muska's boombox goes with the right hand; his wheels are one part, so
  `setup_appearance` uses the back pair for the missing front pair.
  The other way round (a THPS1 animation on THPS2's bank): turns copied by part, THPS2's offsets, the pelvis shifted (`launcher/trick-sets.md` "THPS1's tricks").
- **Tony's third style** has its own trick bindings (`kAlternateBindings`): under an imported style the costume is 0, his usual tricks.
- **Checked** in Split Screen under Wine: all 39 played and looked at; as player one (half of them) grind, air and bail, as player two (the other half) riding, grab and air. Not every style in every pose.

## Skater models as pictures (the launcher)

`core/skater_model.cpp` draws a skater's `.psx` on the CPU (5 to 10 ms at 340 pixels): `skater_model_file` (THPS2's names by row and style are a table there), `SkaterModel` (`draw_skater_model`: a file as it stands).
- **The idle** (2026-12-26) is the player select's: `ANIMS_FE.PSX`, four animations of 49, 46, 50 and 90 frames at 30 a second, in sk2anim's packed form and part order (`trick_list::read_bank`, `decode`). Which one and the heading are in the
  skater table (+0x164, +0x160; `kStances`): 0 for all but Steamer (1) and Spider-Man (2, hanging from his web: its top is cut off and faded). **A bone's three angles are its whole turn**, not one on top of its parent's; only its offset is turned
  by the parent. Parts by the `.psh`'s names; THPS1's PC files go through `fit_thps1` first. A file with parts the idle lacks, or no `ANIMS_FE.PSX`: one frame, as it stands. Looked at: every THPS2 look, THPS1's of the PC data, THPS3's and
  THPS4's (77); not those of THPS1's Dreamcast disc.
- **The file is a standing pose:** part k is model k (not the object's model field), hung at the object's place / 4096; vertices are 1/16. A vertex with flag 1 goes in a list all parts share, in file order;
  one with flag 2 is entry `y` of that list. A face's texture is by its name's place in the names' table, its corners four u,v pairs (`tony/assets.py` reads those wrongly); 0x7c1f is see-through.
- **The skateboard is left out** (`board_parts`), as the deck's art is on its underside only: the launcher shows the deck beside him. Found by shape, as the parts' order and names differ: the board is the long flat part
  (about 100 units by 7), its wheels the parts under it on both sides of the middle (THPS1's Muska has all four in one).
- **Face photos, looked at and not used:** `s2face<N>.bmp` 62x47 (THPS2 all, THPS3 and THPS4 their own, none for the chef), 14 of THPS2's at 128x128 in `newbmp`; the number is not the skater's row.

## New skaters (A5)

- **Who.** `runtime/new_skaters.hpp` `kSkaters`: 20 `thps3:bam` (THPS3's and THPS4's models), 21 `thps3:wolverine`, 22 `thps4:clown` (THPS4's
  clown, two outfits; his name is the disc's), 23 `thps4:chef` (THPS4's `secret2`, nameless on the disc: "Chef", with the created skaters' decks and a THPS2 skater's tricks). Left out: `secret2b` of both discs (THPS2's Private Carrera).
  THPS3's masked Officer Dick (`secret1`) is a style of THPS2's, row 17 (2026-12-23; a skater of his own, number 22, before that, never released).
- **Numbers and keys.** The number is for good (scores, stats, careers have it; add at the end only); settings name one by key. `new_skaters::table()` is what the imports have (`new_skaters_import.hpp` `find`: roster,
  decks table, models there), filled by `new_skaters_boot` in the game and `find_new_skaters` in the launcher (start, import, Remove). Names, decks and faces are read from the import, never in the repository.
- **In the game** (`standalone_new_skaters.cpp`): the table's 20 rows cannot grow (0x0053c078 holds the extra decks), so he is laid over a spare row at each level select: player one's on row 16 (the fourth created
  skater, never offered), player two's on row 15 (the Split Screen offers no created one). The row is a copy of a THPS2 one (`like`: base stats, voice) with his name, face, flags; without the row's flag 0x02 nothing
  treats it as created. `row_of_skater` and `skater_of_row` are the only crossing: memory has the row, every file, list and setting the number.
- **Models, deck:** through `style_model` and `board_picture` as A3's and A4's; with no style or deck named, his first. **Tricks:** `OT_NEW_SKATERS` = `<merged list's hash>;<number>:<106 hex>,...`
  (`TrickCatalog::default_tricks_text`: the disc's own set, of the game chosen in Settings > Player's Tricks; THPS2's skaters are in it too when theirs is another game's) into the row's career record, the merged list served for that level alone (`new_skater_trick_list`). A chosen trick set wins.
- **Settings:** `[Game] NewSkater`, `[SplitScreen] P1NewSkater`, `P2NewSkater` beside the THPS2 skater, who plays while the disc is gone (the key is kept); `[Skater <key>]` `Deck`, `ImportedDeck`, `ImportedStyle`,
  `Trucks`, written once changed. The 20-value keys stay 20. Read and set with `chosen_skater`, `choose_skater`, `offered_skaters`. A launch naming one that is not there: Tony Hawk, a line in run.txt.
- **Files:** older builds read the lines (a skater number below 1000 with its name; careers up to 63). The game's own ten-best table has no place for him (`score_recorder.hpp`). Progress has his page; the completion totals count him while his disc is there (`skater_total`), the trophies never.
- **Checked** under Wine: each model in the air, on a rail, at a lip, in a bail, with his specials; Bam's THPS4 model and the clown's second outfit riding and in the air only. The clown has the others' height: no scaling was
  found in THPS4's exe by a short search, which settles nothing.

## Loading pictures and pick-ups in play (A11)

- **Where.** `standalone_pictures.cpp`, two hooks set for Arcade, Split Screen and quick starts only (never Classic Mode): `HostOptions::loading_picture` (asked by `GoalScreens::loading_start` through `level_picture`,
  and by `career_loading_screen`, the goals checklist) and `level_items` (asked at GameLoad). Both read the import and hand the file to the backend under a made name (`otl<game>_<row>.bmp`, `sk1items.psx`);
  a file that is not there leaves the game's own. Which game a level is of: `game_in_play()` (pictures, songs by level and Moves "match" all ask it; a custom park is THPS2's, whatever level was before it). THPS2's table rows 10, 11, 12 count as THPS1's Downhill Jam, Skate Park and Warehouse. Arcade's home load keeps the title picture.
- **Pictures.** THPS1 by row: `load_war`, `load_sch`, `load_mal`, `loadcp1` (Chicago), `load_dow`, `load_dhj`, `loadcp2` (Burnside), `load_san`, `loadcp3` (Roswell). THPS3 `lev2{foun,la,rio,burb,air,skil,cana,toky,down}`
  THPS1's are its career's tapes and its contests' rules, so a run in any other game mode than 1 (free skate, kart, single session, Gap Attack, Split Screen) loads over its photo wall `loadingv` (`otl1_98.bmp`),
  with no lines over it; an import without it keeps the level's own.
  (`lev2dwn2` is Downhill with a title drawn in: unused). THPS4 `a{1,2,3,5,6,7,8,9}ls1car`. A park loaded under the THPS3 or THPS4 set: `lev2park` (never seen: not known to happen).
- **Text over them.** THPS1's carry their titles, goals and rules: no lines over them (`HostOptions::picture_has_text`, the goals screen after the load included), only PLAY / BACK. The rules screens write light on
  dark: THPS4's pale prints are dimmed to 55 %. THPS4's have words drawn in, so a French or German disc shows its own. THPS4's own career has no lines at all: its picture bare, in its own colours.
- **The checklist over THPS3's and THPS4's (2026-12-23; was dark on a picture washed out to 35 %).** The picture in its own colours, the lines in light over a see-through dark panel, the strike-out bright red
  (`HostOptions::checklist_light`, set by `loading_picture`; `runtime/checklist_panel.hpp`). The goal font's ink is its palette and the strike-out a picture, so `light_checklist_files` makes both again from the game's own
  (`otgoal.fnt`, `otscrib.bmp`). The panel is two of the game's half-and-half rectangles, drawn after the lines and before the picture. THPS2's checklist (its own paper) and THPS1's pictures are as they were.
- **Pick-ups.** `items.psx` of THPS1 has only the letters (from its Dreamcast disc, version 6 converted; `dreamcast_files::items()`, off as its levels are: with Texture set on PSX the letters and medals are the game's own); THPS3's has letters, tape (THPS2's, the same), cash and, as its stat points and decks, the money bags (the B3 seam: `sk3items.psx`). THPS4's rows keep
  THPS2's outside its career (its `items.psx` is THPS3's; the career has `sk4items`). `powerup_construct` swaps region and model only: kind, place and reach are untouched.
- **Medals.** THPS1's and THPS3's `skmedals.psx` differ from the PC game's: on their levels they are provided under that name (taken back at the next level). THPS1's gold seen after a contest ("YOU WIN THE GOLD!"), the game's own with Texture set on PSX.
- **Not taken from the Dreamcast disc:** `ripple.pvr`, `bodyshadow.pvr` and the wheel pictures `w_*`, `wt*`: THPS2 draws no water rings, its skater's shadow is his own outline, and no wheels can be chosen.
- **Launcher.** No level pictures there: no launcher card has a picture. `levsel*`, `s3lv*`, `s3mv*` are imported and unused.
- **Looking.** Loading screens: `OT_SCREENSHOTS=<dir> OT_SCREENSHOT_AT=3..8` with `OT_QUICK_WAIT=1`. A pick-up: `career4.py` `to:` / `ride:` in front of it (`OT_THPS4_CAREER=0 OT_QUICK_MODE=speedrun`).

## Songs in play (A2)

- **Decoder:** `runtime/xa_audio.hpp` (header only): `xa::Decoder::decode(sector, out)` takes one 2336-byte sector and appends interleaved 16-bit samples; `sector_format` says whether it is sound and its rate,
  channels, bits (4 and 8). False for a picture sector, so a `.str` can be fed whole (one decoder a file and channel number). Same samples as FFmpeg's `adpcm_xa` on three whole songs.
- **Game:** `hooks/kits/xa_source.cpp` is a `MovieSource` over a `.xa` or `.adx`, opened by `StartBinkMovie`'s seam in place of FFmpeg for a disc's song; the playlist is `standalone_music.cpp`'s
  (`docs/launcher/audio.md` "The discs' soundtracks").
- **Titles:** `src/launcher/disc_music.hpp` `kDiscSongs`, 13 + 12 + 16. The discs do not say which song is which (THPS1's are named for the band, its `music.txt` has the titles). Settled by sound: each file lined up with other copies of the recordings
  (32-band onset features, correlated at every offset and at speeds within 4 %): all 38 against the songs of RETHAWED-style music packs, 35 of them against published previews as well: 0.56 to 0.99 for the
  right file, at most 0.29 for the next. Lengths alone had 9 of 18 wrong. A file not in the table reads "THPS4 song 15".

## Films (A13)

- **Pictures** (THPS3's and THPS4's, `.str`). `core/psx_film.hpp` (`psx::Film`, `decode_picture`): a picture is 4 to 12 sectors, each 32 bytes of header (0x0160, 0x8001, chunk, chunks, picture, bytes, width, height) and 2016 of
  bitstream version 2 (all 66 films): MPEG-1's AC codes, 10-bit DC, blocks Cr Cb Y1..Y4, macroblocks down the columns, full-range 4:2:0. Every picture is whole, so a jump costs nothing. Version 3 is refused.
- **Time is the sector's place:** 150 sectors a second for picture and sound (15 pictures a second). Sound is one stream a film. A few empty sectors end most files.
- **Untrusted:** sizes, counts and codes are checked, a damaged picture or sector is left out; `test_films` damages made-up films at random (also run once under address and undefined sanitizers).
- **THPS1's Dreamcast films** (`.sfd`; plans dreamcastTHPS1.md D6): CRI Sofdec, an MPEG-1 program stream with MPEG-1 video (0xE0, one slice a picture, 29.97 or 30 a second) and ADX sound (0xC0). 320x240, the song films 96x64.
  They are filled up to a steady rate with zeros behind each picture and padding packets; the import (`core/sfd_film.hpp` `SfdStrip`) leaves that out: 904 MB become 341, a song film 63 become 16 (6 of it sound, which `music\` has too).
  FFmpeg plays them (`hal/ffmpeg/movie_source`; the parts switched on: `re/config/ffmpeg.yml`), forward only like Bink; it only estimates their length, so `sfd_info` counts the pictures (the whole file once, at opening), and a jump back opens the file again.
  `ATVILOGO.SFD` is no program stream and no film of the game's (23 pictures, "Max Steel, skipping briefing movie"): not taken. The European intro is `INTROPAL.SFD`.
- **THPS2's** are Bink through `hal/ffmpeg/movie_source` (unchanged; the launcher links it, the DLLs are the game's in `Build\`). It only reads forward: a jump back starts again and reads on, a few ms a frame
  (`FilmReader::jump_step`). `Rowley.dat` has 2 of 615 pictures FFmpeg cannot decode (as in the game): left out.
- **Shape.** Shown as stored but for THPS1's music films (96x64) and THPS2's level films (176x48), which are shown 4:3 (by eye).
- **Names and kinds:** `core/film_library.cpp`, by file name; who is in THPS2's `ms`, `od`, `pc`, `sm` and what `411`, `aaron`, `shaba`, `kona`, `bob` are is by looking. A disc's film it does not know shows
  under its file's name.
- **Page:** `docs/launcher/home.md` "Movies". **Check:** `scripts/play/films/check.sh`: `compare` (every picture and sample against an FFmpeg with `psxstr`: 66 films, THPS1's PSX ones among them, at most 2 of 255 off, sound the same) and `play`
  (all of them through the launcher's player on SDL's dummy devices); `sofdec`: THPS1's as imported and played here against another FFmpeg on the disc's own files: both discs, every picture and sample the same.

## Version 6: THPS1's Dreamcast models and levels, converted

62 of the disc's `.PSX` files are version 6 (0x00020006), the rest the PC's version 4. `core/psx6_convert.{hpp,cpp}` turns one into a version 4 file and the full-colour pictures of its textures; `ps1_assets.cpp` `read_levels` calls it at the import.

- **Version 6 against 4.** A textured face: u0..u3, v0..v3 as u16 from +0x14, 512 a repeat, the window's word at +0x24 (0 in every file). No palettes; a texture record has 65536 colours, +0x14 u8 pixel format (0 1555, 1 565,
  2 4444), u8 data format (2 twiddled with mips, 4 VQ with mips, 9 plain rows, 13), +0x18 u32 size + 8, +0x1c the data (`pvr::texels`). Models follow each other in the table's order.
- **What is written.** Palettes of 256 named by the texture's checksum; magenta (0x7c1f) is the clear entry, never the first (`RenderKit::palette_create`, `model_clip_and_bucket`). Faces with `runtime/wide_face.hpp`'s flag 0x8000 (free in every
  `.psx` of the PC, THPS3 and THPS4; as is 0x200): 8-bit coordinates in retail's place for shatter, the 16-bit pairs behind the window's word, twice in a face a wibble list (tag 6) moves. `RenderKit::model_build_polygon` and
  `apply_texture_wib` are the two readers; the disc's wibble lists have 0 as coordinates and count PSX texels, 8 units each.
- **Alpha.** The disc's 4444 alpha is the final one (beams 0.27, panes 0.47), so such a face is drawn at the texture's alpha, not half of it: the game does that for a texture with a clear texel, and the converter makes one clear where there is
  none. The game's own copy has one bit of alpha: **without its pictures (`OT_TEXTURE_PACK`) glass and beams are solid**, so the game adds the import's `levels\` to the pack itself (`standalone_video.cpp`, last), whatever the player's texture options. `see_through` (`sdl_video_gl.cpp`) keeps such a
  picture out of the cut-out path (multisampled coverage would sharpen it away); it only asks pictures of the texture's own size, so an upscaled one needs its own rule.
- **Palette slots.** Retail has 80 for 256-colour palettes and a level brings up to 190: `wide_palette_slots` (`host_options.hpp`, with `OT_PARK_UNLIMITED`, which the launcher always sets) goes on to 255; past that palettes share the last number (Streets: 210 of its own, 26 of the PC's `SKSF_L`, 25 its cars, then skater and pick-ups). Only the strip's rows, which end at 80, need them apart.
- `psx6::kVersion` is to be raised with any change of what is written: the pictures' keys come from it. The upscaler's class table names them (`docs/launcher/upscaler.md`): write its rows again too.

### The Dreamcast disc's skaters (plans dreamcastTHPS1.md D5)

- **Import:** `skaters\`: the twelve `<model>.psx` converted, a `.psh` of our own making and the textures' `<key>.png` (102, 2 MB); no `roster.tsv`. `read_dreamcast_skaters`; one that fails is left out and the PC's is worn. The `_2p`, `_fe` and `_f` files are not taken.
- **`styles::fit_dreamcast`** (at the import, unlike `fit_thps1`): the disc's parts hang from the joints already, so nothing is moved but Muska's boombox (onto the right hand). Parts are named by where they hang; checked against the
  PC `.psh` by model checksum: the same for eleven but where that list is wrong itself (Hawk, Rowley). The shorter skaters keep their own hang points and are stretched to THPS2's joints by the animation.
- **`styles::raise_dreamcast`** (where a model is read, the game and the launcher's picture; not at the import, so older imports have it): Hawk's and Reynolds's joints are higher than THPS2's (shoulder above -146), which sank the head
  into the collar and put the shoulders low and back; head and arms are moved to where they are against the chest in the file.
- **The board's underside is mirrored on the disc's models** against THPS2's (v the other way, u the same, pictures the same way up): the import turns v for faces of the board's own texture, so any deck put on it reads right.
- **In play:** `standalone_style.cpp` `read_dreamcast` through `dreamcast_files::skaters()` (off as the levels are: Texture set on PSX, no `OT_PARK_UNLIMITED`, 32-bit); run.txt says `style: thps1:hawk from the Dreamcast disc`. A style is still listed by the PC game's own file.
  `skaters\` and `items\` are two more folders of the texture pack (all six it takes are in use, 4096 characters: `g_pack_dir`).
- **The launcher's picture:** `skater_model.cpp` reads the 16-bit coordinates; `skater_model_file(..., dreamcast)`.
- `Part %d not found` (trickdb.cpp 1335) with Muska: his one part for both wheel pairs, on the PC's files too.

## Checks

`psx6_convert_test.cpp` (in `opentony_launcher_core_test`): a made-up version 6 file, spoilt ones, every `.psx` of the unpacked `ALL.PKR` for the flag; `OPENTONY_PSX6="IN|OUT"` converts a folder. In play: `scripts/play/dc/places.py`.

`opentony_launcher_core_test` `test_ps1_assets` (a made-up THPS4 disc, THPS1's PSX one refused); `dreamcast_disc_test.cpp` (THPS1's, made up; the real discs: `scripts/play/README.md` "dc/"). `OPENTONY_PS1_DISCS=<folder of .chd / .zip>` compares every region's small kinds with the USA disc's; with `OPENTONY_PS1_KEEP=<dir>` too it
imports the USA discs whole into that folder (an `OT_IMPORT_DIR`, or `IMPORTED=` of `shots/launcher_page.sh`).
