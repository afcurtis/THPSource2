# THPS1 levels: code facts

The Standing facts of the closed plan thps1 (T1 to T6, 2026-12-11), kept here because the plans folder is not versioned. Milestone names (T1..T6) are
the plan's own. The probes are in `scripts/play/thps1/`; the data is `src/runtime/thps1_data.cpp` (from `scripts/play/thps1/convert.py`).


## The Dreamcast disc's levels (plans dreamcastTHPS1.md D4, 2026-12-24)

- **Which files.** `imported::dreamcast::kLevelFiles` (main, `_O`, `O2`) and `kCarFiles`, served by `standalone_files.cpp` in front of `ALL.PKR`'s and behind a mod's, by name: THPS1's rows and rows 10..12 alike. A level needs all its files
  (`host_options().dreamcast_levels`, a bit a level, set at the start), else it is the PC's whole; cars only in the THPS1 set. The PC's `_L` / `L2` libraries still load (the disc's are the same bytes): no Dreamcast file uses a texture of theirs.
  Off: Texture set on PSX, no `OT_PARK_UNLIMITED`, the 32-bit build, no import of today's version (`dreamcast_files::folder`). `_2` and `_H` are not imported: only `OT_RETAIL_2P_LEVELS` loads them.
- **What goes by a model's number or a texture's key** needs the Dreamcast's own: the depth offsets of rows 11 and 12 (`level_set::pushback_model`; the pieces are the same by checksum, their numbers not), the panes, beams and lamps of
  `lit_textures.h`. A new such list for THPS1's levels wants both.
- **The Skate Park's bowl.** The trigger file swaps its 25 pieces for one coarse model by the skater's distance; the disc has no coarse model, so `trg_send_visible` never hides the pieces (`level_set::keeps_bowl`), or there is a hole in the
  floor from afar. The other eight levels' SetVisible lists name nothing whose stand-in is missing.
- **256-colour palettes.** Past 255 (Streets, with its cars) further textures share slot 0xff (`get_free256_slot`); the texture pack draws the picture, not the palette.
  A level's need (level + `_O`): Warehouse 95, School 100, Mall 164, Chicago 68, Downtown 178, Jam 99, Burnside 105, Streets 212, Roswell 145; a Dreamcast skater 13 more.
- **Cost** (Wine, software renderer): heap in use after two minutes Streets and Downtown 5.5 MB, Mall 5.3, School 4.8, Jam 4.2, Roswell 3.8, Burnside 3.6, Chicago 3.4 (the PC's Warehouse 2.2, the disc's 3.9; retail's heap is 6.1 MB, the
  launcher's 64); Warehouse's first frame 255 ms against 194 (81 pictures decoded).
  On an RTX 5070 Ti (`windows_rig.sh`, 120 fps cap, skater standing): busy 1.1 ms a frame in Warehouse with either's files, Mall 1.4 (the PC's) and 1.4 to 1.6 (the disc's); the level is up 1.1 to 1.6 s after the start with both.
  An `OT_IMPORT_DIR` copy needs `THPS1/manifest.ini`, or the PC's files play without a word.
- **Checking.** `scripts/play/dc/`: `places.py` (a level beside the PC's), `styles.py` (two skaters in Split Screen; `OT_QUICK_START=K,ROW` for another level), `tricks.py` (each kind of trick, a disc skater beside THPS2's own);
  `DC=1 scripts/play/thps1/goals.py K` (the goals: in School, Mall and Jam only K and E, as on the PC's files; a poked place far off is undone in the same tick, also with the last place at +0xbc poked and a speed toward the item).
- **The same with the PC's files** (compared 2026-12-24): HORSE's two "trig.cpp(1491): Unknown command" on School, "Part %d not found" with Muska, "Bad powerup type" on rows 10 and 12, the black sky of School in Split Screen.

## The PC game's levels

- **Names and rows 10..12 (2026-12-13, the person).** THPS1's row 3 is **Skatepark Chicago** everywhere the player reads it: the row's own name (`convert.py`
  `NAMES`, so the checklist title and the debug overlay), `scores.hpp` `kLevelNames[11]`/`kThps1Names[3]`, the launcher's lists ("THPS1 Skatepark Chicago"). The
  older names (Skate Park, Vans Skatepark, Chicago Skate Park) are read from files as it (`current_level_name`). THPS2's rows 10..12 are THPS1's levels in every
  mode: scores (`as_thps1`, career runs too), stats (`progress_level`), the Leaderboard's list (`thps2_copy` not listed).
- **Arcade lists and open contests (ArcadeMode.md A10, 2026-12-12; Arcade's Competition went 2026-12-22, ClassicCareer.md C4).** No "- THPS1 LEVELS -" heading any more; Competition lists all nine THPS1 levels (its contests first). THPS1's non-contest levels as a competition are judged by Roswell (row 8 of the THPS1 set); row 7 there is Streets with no thresholds, which the old `judge_level = 7` read.

- **The goals are in ALL.PKR (checked 2026-12-11, static).** Power-up nodes (TRG type 5, kind = byte at node+2;
  `scratchpad`-style count: `tony.assets.TrgArchive`, read `data[node.offset+2]`):
  | Level | S K A T E (4,5,6,10,15) | tape (16) | score bonus 0x15/0x16/0x17 | count-goal opcode 0x42c0 in scripts |
  |---|---|---|---|---|
  | SkWare | 1 each | 1 | 4/1/1 | 5 (boxes) |
  | SkSchl | 1 each | 1 | 2/5/4 | 2 (tables) |
  | SkMall | 1 each | 1 | 5/4/6 | 1 (directories) |
  | SkDown | 1 each | 1 | 6/3/7 | 6 (No Skating signs) |
  | SkJam | 1 each | 1 | 5/2/8 | 1 (valves) |
  | SkSF | 1 each | 1 | 1/2/2 | 5 (cop cars) |
  | SkVans, SkBurn, SkRos | none | none | none | 0 (competitions) |
  THPS2 for comparison: SkHan 0x42c0 x2 (Barrel Hunt), SkNY x1, SkVen x1, SkPh x1. One script can serve several objects, so the count is per script.
- **How each goal fires in THPS2's engine** (Value addresses): letters and tape in `CPowerUp__TakeEffect` 0x004a86f0 (`WorldKit::powerup_take_effect`,
  `world_extra.cpp`; tape = `Career_GiveGoalType(6)`); the five-object goal is goal type 4, counted by baddy script opcode 0x42c0
  (`world_script.cpp`, retail 0x00402204/0x0040259c) -> `Panel_CollectibleCounted` 0x0048d8a0: skater +0x299c += 1, at the goal row's +4 (5)
  `Career_GiveGoalType(4)`. Its only caller is that opcode. It counts **only in game mode 1** (career) and not when type 4 is already got:
  Arcade's speed run on THPS1 levels needs the same path its THPS2 levels use for Barrel Hunt and the others.
- Score goals (type 0) are the table's +4; THPS1 rows hold two (High, Pro), THPS2 rows three.
- THPS1's score-bonus pickups (kinds 0x15..0x17) are not kinds THPS2 knows: `WorldKit::powerup_construct` and `powerup_take_effect` hit "Bad powerup
  type" (default case). PARTYMOD creates and then hides them (`create_powerup_wrapper`); T2 must skip or hide them without the assertion.
- Retail THPS2 rows 10 (Downhill Jam), 11 (Skate Park) and 12 (Warehouse) carry Hangar's goal rows copied (Barrel Hunt, 5 Wings ...): the items are not
  in their TRGs. THPS1's rows replace them in the THPS1 set.
- `Career::complete_gap` (0x00414c50) counts gaps only on levels < 10 or 13; THPS1 levels run as rows 0..8 of the swapped table, so this holds.
- PARTYMOD's gap list (`gap.c`, 166 gaps) is "derived from SLUS_008.60": THPS1's gaps need no disc either.

- TonyWasAProSkater (`Reference/TonyWasAProSkater-main`): no LICENSE file in our copy; behaviour only. Its importer is `platform/pc/src/pc_assets.cpp`
  (`pc_disc.cpp`), disc `.bin` MODE2/2352 only, extracts `CD.HED`/`CD.WAD` and STR music/movies to `Data/`. It is THPS1's own engine, not THPS2's:
  its level files are not what we load.
- `Reference/thps1 thps3 thps4 bmx levels unlock` has `S1LEVL00..14.BMP` (THPS1 level pictures) of unknown licence: do not ship.

### T1 facts (2026-12-11)

Probes: THPSource2 `scripts/play/thps1/` (README section `thps1/`). `map_addrs.py` prints the whole map below with bytes; `rows.py` packs PARTYMOD's rows;
`boot.py`, `swap.py`, `goals.py` are the 64-bit standalone runs. A THPS1 row goes in with `OT_POKE_AT_POLL` at poll 0 (a quick start loads its level at
polls 17 to 22; the strings sit in rows 1..9's name fields, so the probes write row 0).

- **Both releases.** The 58 THPS1 files (the nine sets' PSX, `_T.TRG` and variants) are byte-identical in the original 2000 and the Value `ALL.PKR`
  (`pkr_compare.py`). The launcher rebuilds the Value static image from the original exe (`opentony_launcher.cpp` `rebuild_original_2000`, only
  Front_KeyTable masked), so every table address below holds for both.
- **All nine boot** in the 64-bit standalone over row 0, two minutes of seeded random riding each, frames in `build/play/thps1/boot/K/`: skater spawns,
  level draws. Asserts: "Bad powerup type" once per score-bonus pickup (kinds 0x15-0x17; Warehouse 3, School 11, Mall 15, Downtown 15, Jam 11, Streets 5),
  "Unknown PowerUp type" when the skater rides through one (Mall: 6). Not fatal. Skate Park, Burnside, Roswell build no power-ups.
  - **Streets crashes as it starts** without PARTYMOD's van fix: `SkaterKit::animation_cycle` on a null object right after `TRG_ConstructTrafficObject`
    makes the bus (kind 2), whose region `c_bus` SkSF has not. With `kNames[2]` (0x00524e60, `world_trig_nodes.cpp` `construct_traffic_object`) reading
    `c_van` it plays clean (`boot.py 7 --poke 0:00524e60=0x61765f63,0:00524e64=0x6e`). In the original, 0x004126df pushes `c_bus` (the string order
    differs between the builds).
  - The probe's THPS1 levels other than Warehouse, Skate Park/Burnside (comp) and Jam ran with the `hangar` sound bank (no THPS1 banks yet): "Playing unloaded sound"
    lines, no crash.
- **The swap works between levels in one run** (`swap.py 1 4`, Arcade): New York -> THPS1 School on row 0 -> School II -> THPS1 Downtown on row 0, each load
  reading its row's TRG name (0x0052dd14) and sound bank (0x0053792c) afresh, no crash, frames right (`build/play/thps1/swap_sheet.png`). Nothing caches a
  row between loads. What a swap must rewrite **both ways** (each stays in guest memory until written again): the rows, the gap list pointer (written by
  `launch_game_level` each launch from the level number: needs the set), the sound banks swapped into VABLookup, `kNames[2]`, D3DLevelName's source.
  What holds state across levels: the career record, indexed by row: goal masks, money masks (`rec + kRecMoneyMasks + level*8`), gap bits
  (`kGapBits + level*12`, `career.cpp` 257), tapes. `Career::complete_gap` writes gap bits in modes 1 to 3, so a THPS1 free skate or single session on rows
  0..8 would credit the THPS2 save's rows 0..8: T2 must skip it on the THPS1 set (PARTYMOD jumps over the whole function). Host side: Arcade names come from
  `scores::kLevelNames` (host), stats and scores files by level number.
- **The engine already has THPS1 rows: 10 and up, 13 excepted.** Every PARTYMOD "THPS1 check" nop turns one of these on for rows 0..8. On the THPS1 set each
  becomes "THPS1 level" instead of `level >= 10 && level != 13`:
  - `front_shell.cpp` 225 `launch_game_level`: gap list 0x00546110 (THPS1, 132 gaps) instead of 0x00541990 (THPS2, 400 with headers); THPS2 rows also run
    EditorMaps_Free (0x004327a0).
  - `skater_physics_frame.cpp` 128: big-drop height 0x786 instead of 0x3c3 (+0x2f3c).
  - `rail_nodes.cpp` 44 `trigger_pointer`: a rail node's trigger word 6 bytes further on: **THPS1's TRG rail-node layout**. Without it THPS1 rails read
    the wrong word (the probes ran without it: rails untested).
  - `world_trig_nodes.cpp` 534 `powerup_construct`: every power-up hidden (+0x6a |= 0x40). This is why THPS2's rows 10 and 12 show no letters or tape.
  - `render_scene.cpp` 471: the background colour and light vectors from a per-level table `kLevelLights + level*0x34` (rows 10..12 have entries).
    THPS1 at rows 0..8 skips it and uses the model's: see T2 whether School, Mall, ... need entries.
  - `career.cpp` 322 `complete_gap`: no gap counted (see above); `career.cpp` 573 `level_open_career_mode`; `front_update.cpp` 240, 335: no
    "skip to restart" line; `audio_redbook.cpp` 109, 113, 190: no level-picked CD track (PARTYMOD's three "ambient stream" patches make every level
    act as 10).
  - `front_main.cpp` 382: D3DLevelName (0x006a0548) from `kLevelNames[level]` for rows 0..9, empty for 10+. A non-empty name loads `newtex/<name>/` PC
    replacement textures (`texture_kit.cpp` 143): THPS1 at row 1 would get School II's. PARTYMOD's "disable texture replacement" jumps past this switch.
- **Other code that keys on a row number and would hit a THPS1 level on rows 0..8:** `render_model.cpp` 416-426 (face colours: row 3 scaled, row 6 all white:
  Skate Park and Burnside in the THPS1 set), `render_model.cpp` 346 (`level*2000 + model` pushbacks: PARTYMOD's commented-out "remove z biases meant for the
  thps2 levels"), `render_model.cpp` ~612 and the M3D_ClipAndBucketPolygon check `level == 6 || level == 10` (0x004d22b2: PARTYMOD's Burnside transparency
  nop), `level_select.cpp`/`goals_loading.cpp` per-level checks (first contest is row 2: PARTYMOD makes it 3), `career.cpp` 590 (rows 10..12 open by bits).
- **Address map** (PARTYMOD original 2000 -> Value -> port; `map_addrs.py` prints bytes; data maps through `re/xref/original_2000.yml`):

  | PARTYMOD | Value | Function | Port | THPS1 behaviour |
  |---|---|---|---|---|
  | 0x0045452a, 0x00454531 | 0x004545ba, 0x004545c1 | Front_LaunchGameLevel | front_shell.cpp 225 | THPS1 gap list (PARTYMOD's 165-gap list replaces the pointer) |
  | 0x0049c0fc | 0x0049e81c | Skater_PhysicsFrame | skater_physics_frame.cpp 128 | big drop 0x786 |
  | 0x004a7881, 0x004a7901 | 0x004a9fa1, 0x004aa021 | TRG_ReadRailTriggerWord, Rail_FlagsPointer | rail_nodes.cpp 44 | trigger word +6 |
  | 0x00453a41 | 0x00453ad1 | FrontEnd_Main | front_main.cpp 382 | no D3DLevelName (no replacement textures) |
  | 0x004a95b6, 0x004a962c, 0x004a97cc | 0x004abcd6, 0x004abd4c, 0x004abeec | Redbook_Next, Redbook_CanContinue | audio_redbook.cpp 109-113, 190 | level >= 10 music path |
  | 0x00414c5a/5f -> 0x00414d85 | same | Gap_CompleteDefinition | career.cpp 320 | the whole function skipped |
  | 0x0045d968 | 0x0045d9f8 | LoadingScreen_Start | goals_loading.cpp 244 | first contest row 3, not 2 |
  | 0x0052fa30, 0x0052fa20 | 0x00532c34, 0x00532c24 | data | | "THPS2 CAREER"/"THPS2 REPLAY" -> THPS1 |
  | 0x004126df | 0x004126df | TRG_ConstructTrafficObject | world_trig_nodes.cpp 348 | bus model c_van |
  | 0x004cf4c2 | 0x004d22b2 | M3D_ClipAndBucketPolygon | render_model.cpp 566 | no row-6 (Philadelphia) case: Burnside transparency |
  | 0x0046ad11 | 0x0046ad81 | LaunchGame -> Game_LevelLoop | core_display.cpp 456, core_main.cpp 1294 | stats by tapes before and after the level loop |
  | 0x00416612, 0x00416667, 0x00417eb8, 0x00458794, 0x0046c312 | 0x00416622, 0x00416677, 0x00417ec8, 0x00458824, 0x0046c382 | Career_ApplyLoadedSave x2, CareerSelect_Poll, Init_AtStart, CardWindow_Update | career_save.cpp 178, career_select.cpp, core_init.cpp 179, mainmenu_screens.cpp 317 | after Career_ResetSaveImage (0x004138f0, career_save.cpp 258): deck bit 0x02 for all 0x11 skaters |
  | 0x0049e7e1 | 0x004a0f01 | CPlatform__ExecuteScriptCommand | world_script.cpp 176 (0x4508) | Streets door: a 16-bit 0xffff sound is -1 |
  | 0x0045e0c0, 0x00415fa7 | 0x0045e130, 0x00415fb7 | GoalsScreen_Run, Career_LoadingScreen | level_select.cpp 166 (engine), createobj_screen.cpp 623 | checklist rows to 0x9c (six goals) |
  | 0x0045e0a8, 0x00415f8f, 0x00450544 | 0x0045e118, 0x00415f9f, 0x004505b4 | same, Front_Update | front_update.cpp | no cash line on the checklists and after play |
  | 0x0041463c | 0x0041463c | Career_CheckClear | career.cpp 169 | 100% at 10 (with the doubled count) |
  | 0x004141b8, 0x00459cbd | 0x004141b8, 0x00459d4d | Career_NumLevelGoals, LevelSelect_ChangeLevel | career.cpp 85, level_select.cpp 567 | Career_LevelTapes x2, capped at 10 |
  | 0x00459c84/98/ac, 0x00459cb4 | 0x00459d14/28/3c, 0x00459d44 | LevelSelect_ChangeLevel | level_select.cpp 570-578 | medal cuts 100/67/33, no cash +10 |
  | 0x0041673f, 0x00416753/59/5f | 0x0041674f, 0x00416763/69/6f | Career_GameCleared | career.cpp 702 | cleared at 36 tapes, no contest-medal checks |
  | 0x0045b642, 0x0045b73d, 0x0045b78d, 0x0045b3b1, 0x0045b428 | 0x0045b6d2, 0x0045b7cd, 0x0045b81d, 0x0045b441, 0x0045b4b8 | VideoWindow_Draw/Update/Destroy | goals_windows.cpp 73, 146 | no level-select movies |
  | 0x00459a94, 0x00459b74, 0x00459ad2 | 0x00459b24, 0x00459c04, 0x00459b62 | LevelSelect_Update, LevelSelect_ChangeLevel | level_select.cpp | Roswell (row 8) on the career globe |
  | 0x0046e674/b1/ea, 0x004a6790 | 0x0046e6e4/721/75a, 0x004a8eb0 | Medal_Create (medals are kinds 0x664..0x666), Powerup_CreateFromTrigger | goals_objects.cpp, world_trig_nodes.cpp 234 | kinds 0x15-0x17 hidden after construct (only the TRG path makes them) |
  | 0x004aaa67 ... 0x004aac58 | 0x004ad187 ... 0x004ad378 | Audio_OpenLevelVab | audio_sfx.cpp 47 `kLevelNames` | bank names for ids 4..11 |
  | 0x00538ff8 / 0x00549730 / 0x0055e8f0 / 0x005674b8 / 0x005656cc / 0x005372fc / 0x0052bddc | 0x0053c1f8 / 0x0054ca50 / 0x00561c90 / 0x0056a858 / 0x00568a6c / 0x0053a4fc / 0x0052ef20 | data | | level table / VABLookup / level id / profile ptr / skater manager (0x104 a skater: +4 count, +52 decks, +56 stats) / original stats (368 a skater) / OOB messages |

- **Gaps.** The Value exe's own THPS1 list (0x00546110, 132 gaps) is a subset of PARTYMOD's 165 (`gap.c`), except ids 1100..1109: "[10 Feet]".."[100 Feet]"
  (score 10) in the exe, Warehouse-area gaps ("[KICKER 2 STREET]", ...) in PARTYMOD's. PARTYMOD adds 1110..1114, 3000..3005 (Burnside), 3300..3322 (Streets).
  T2 writes PARTYMOD's list. Every THPS1 row's gap range is 0xa8c..0xaef (as rows 10..12), so `gap_active` is no use on them: another reason to skip
  `complete_gap`.
  Which level a gap is on (2026-12-20, `scripts/play/retail/gap_totals.py`): a TRG command 0xc9 with a non-zero checksum opens the gap of its id, a command
  point (type 6) with that key that runs a 0xc9 closes it; with checksum 0 the id is never read. 140 ids are opened and closed, one level each but TRANSFER
  1001 (Warehouse, Chicago, Downtown, Burnside) and KICKER GAP 1006 (Warehouse, Downtown); WIMPY GAP 0 and PHAT GAP 2 only on Downtown; 2609 (Small Water
  Hazard, Downhill Jam) is opened but never closed; 26 ids no level opens (every plain "[GAP]", "[]", Hawk Bridge Grind, ...). The id ranges are by kind
  and area, not level: 1300s are Burnside's, 3000s Roswell's.
- **Sound banks.** VABLookup 0x0054ca50, 18 banks x 66 entries x 52 bytes (index, volume float, tuning, name[32], loop, -1). Bank ids by name in
  `audio_sfx.cpp` 47 (`hangar` 4 ... `JAM` 17). THPS1 needs eight: `ware` 15, `comp` 16, `JAM` 17 exist but differ from PARTYMOD's (32, 27 and 1 entries);
  `school`, `mall`, `downtown`, `sf`, `roswell` are new (PARTYMOD writes them over ids 4..11). Every sound PARTYMOD's banks name is in ALL.PKR's
  `audio/` but `drip3`. PARTYMOD also writes its banks 15..17 in THPS2 mode (`patchTHPS1LevelFixes`): the retail bonus levels' own banks are wrong.
- **Rows 10 and 12** (THPS2's Downhill Jam, Warehouse) load `SkJam_T`, `SkWare_T`: the THPS1 files. Their letters and tape are built and then hidden by
  `powerup_construct`'s rows >= 10 check; their goal rows are Hangar's. As THPS1 rows 5 and 0 of the set they are not hidden.
- **Goals award in a career (mode 1) on THPS1 rows** (`goals.py`, skater teleported by pokes; `build/play/thps1/goals.txt`): Warehouse, Downtown and Streets
  gave every letter (Panel 0x0048d7c0), the tape (`Career_GiveGoalType(6)`), S-K-A-T-E (type 1) and the five-object goal (`Panel_CollectibleCounted` from
  opcode 0x42c0, type 4 at five: the probe sets the count to 4 first, then one box, sign or cop car). School, Mall, Downhill Jam: only the letters the
  teleport reached (K, E; the others float and the floor recovery puts the skater back; a pickup is taken by the line from the skater's last place to the
  new one, `world_skater_effects.cpp`). Their count goals have one script node each (tables, directories, valves are counted through other triggers):
  **not play-checked**; T3's close-out or the person's play must ride them. Score goals were not probed (`Panel::display` checks the row's +4 as on THPS2).
- **Arcade's speed run and competition sessions are career mode (1)** (`standalone_challenge.cpp` header), so the count goal's mode-1 test passes there
  as on THPS2's Barrel Hunt: no other path needed. The speed run's target is every goal of the row but type 7 (with cash: all); on THPS1 the 100% goal
  (type 7) is given by `check_clear` at `num_level_goals() == 9`: THPS1 rows need PARTYMOD's doubled count (or `== 5`). No cash icons: `kCashIconCount`
  0 <= 0 passes. The competition session judges a contest by its row's thresholds (+0x50..): THPS1's three have their own.

### T2 facts (2026-12-11)

- **The set:** `OT_LEVEL_SET=thps1` (64-bit only) makes the run THPS1's: `standalone_level_set.cpp` `level_set_apply(1)` at `options_after_load` (before the front
  end reads the table and Audio_Init the banks) writes `runtime/level_set.cpp` `thps1_writes()`: PARTYMOD's nine rows over rows 0..8 (+0x1a8 = 0x0052ef20 as retail's
  rows; PARTYMOD leaves it 0), its gap list (166 entries with the end) and bank names in a data window 0x7ff10000..0x7ff14000 (committed in the arena; the strings
  of the rows from +0x1d80), banks 4..11 of VABLookup, `c_van` over `c_bus` (0x00524e60). The first apply keeps the game's own bytes under every write outside
  the window; `level_set_apply(0)` puts them back (T3's swap between levels calls it; each launch re-reads the row, gap pointer and bank). Data: `src/runtime/thps1_data.cpp`
  from `scripts/play/thps1/convert.py` (PARTYMOD MIT, `THIRD_PARTY_NOTICES.md`).
- **The behaviours**, each `host_options().level_set` = 1 only (`level_set::thps1_row(level)`: retail's `level >= 10 && level != 13`, or rows 0..8 in the set):
  gap list pointer (front_shell.cpp, the window's list for rows 0..8), rail trigger word (rail_nodes.cpp), big drop (skater_physics_frame.cpp), no gap counting
  (career.cpp complete_gap), music as level 10 (audio_redbook.cpp, 3 places), no D3DLevelName (front_main.cpp), banks 4..11 by THPS1 names (audio_sfx.cpp
  open_level_vab), kinds 0x15..0x17 hidden without the assert (world_trig_nodes.cpp powerup_construct; letters and tape stay shown on rows 0..8), Streets' door
  sound 0xffff = none (world_script.cpp 0x4508), contest pictures on rows 3/6/8 (goals_loading.cpp). `level_set::render_row` for the per-row render data
  (render_model.cpp: pushbacks `level*2000`, the face-colour hacks of rows 3 and 6, the material test of rows 6 and 10): Warehouse reads row 12, Skate Park 11,
  Downhill Jam 10 (THPS2's rows of the same files), the rest row 14 (empty). So Burnside gets PARTYMOD's transparency fix; Jam keeps retail's row-10 rule
  (PARTYMOD does not).
- **The atmosphere** (2026-12-20, the person's play: THPS1 Warehouse at Night kept its window beams) reads a level as `level_set::atmosphere_row`: Warehouse
  12, Skate Park 11, Downhill Jam 10 (`level_info`, haze, sky, dust and the Warehouse's beam fade of THPS2's rows of the same files); the others their own row 0..8.
- Not done in T2 (career, T5): save names, checklist rows, cash lines, doubled goal count, 100% at 10, medal cuts, completion at 36, level-select FMVs, Roswell on the
  globe, decks/stats by tapes. `level_open_career_mode` and the pause menu's "skip to restart" keep retail's rule (PARTYMOD leaves them).
- **Played** (`boot.py K --set`, 2 minutes of seeded random riding each, `build/play/thps1/set/K/`, sheet `build/play/thps1/set_sheet.png`): all nine run to the end,
  no "Bad powerup type", Streets clean (no poke). Letters, tape built on the six goal levels, none on the contests. "Playing unloaded sound N" remains (Warehouse 88,
  Downtown 88 x75, Roswell 163 x59, Streets 123..128, Mall 85): none of those ids is in any PARTYMOD bank either, so PARTYMOD has the same silence; THPS1 sounds THPS2
  has no record for. Not chased.
- **Goal cash** (2026-12-13): PARTYMOD's rows give every goal $1 (THPS1's cash was its tape count); `convert.py` `GOAL_CASH` writes dollar amounts continuing past THPS2's
  scale instead (4,000..11,000 a level: Warehouse 500..1000 up to Streets 1500..2500, 100% row 500; $42,500 in all, so the Arcade career totals $100,000), shown on the level goals screen after an Arcade CAREER run and added to
  the career cash. The rows' empty goals (type -1, rows 6..9) are not drawn there (`front_update_late.cpp` case 0xb). The 100% row is given with the other five since 2026-12-13 (`career.cpp` `check_clear`: 5 on a THPS1 row of the set, 9 elsewhere; checked with
  `SET=1 scripts/play/thps1/goals.py 0`).
- **Downhill Jam's finish (2026-12-20, the person: as THPS1+2).** Trigger command 0x9e (LevelEvent_InitializeAndDispatch: retail ends the run) is in SKJAM_T.TRG only
  (nodes 54, 74, 161, 364 by a halfword scan; none in Warehouse). On `level_set::render_row(level) == 10` (THPS2's row 10, the set's Jam) `world_trig_commands.cpp`
  puts the skater at `one_player_start()` instead (`put_skater_at_restart`, KILLBRUCE's steps without the out-of-bounds panel), every mode, then pulses the start node's links as the level start does: Jam has no streamed
  pieces (the start's 0x80 is `skjam`, the whole level); command points down the hill hide the sections behind (SetVisibilityInBox 0x8d), a hidden
  section has no collision, and the start's links 79/80 (0x8d on/off) show the top again (links 3, 332, 540 spawn rails, pickups, pedestrians: spent
  at the start, SetInitialPulses 1). Without it the skater floated at the top. Not play-checked headless.
- Lights (`render_scene.cpp` `kLevelLights`, rows 10..12): copies of rows 1 and 0; the THPS1 rows use the model's own lights, as PARTYMOD. Nothing looked wrong.

### T3 facts (2026-12-11)

- **Since 2026-12-21 FREE SKATE and SINGLE SESSION are four pages** (THPS2, THPS1, THPS3, THPS4: `docs/ARCADE_MODE.md` "Level pages"); speed run, competition and career keep the one list below.
- **One list, scrolled** (the person, 2026-12-11: no hidden page): RANDOM, THPS2's levels less Downhill Jam (10) and Warehouse (12), a "- THPS1 LEVELS -" heading, THPS1's
  ids 14..22 (`arcade_lists.hpp level_list(mode, thps1)`). Free skate/single 22 lines, speed run 13, competition 16. A list over 14 lines shows 13 at a time
  (`window_top`, the cursor kept a line off the window's edges; up from the first line goes to the last and back). The heading stays an enabled CMenu line: a disabled
  line at the window's edge made CMenu skip it and wrap inside the window; the update steps the cursor over it. THPS1 speed runs: rows 0,1,2,4,5,7; competitions 3,6,8.
  `host_options().thps1_levels` (Arcade, 64-bit only: `!arena::kFlat`); the 32-bit build keeps the old lists. With Extended font characters enabled, Arcade's Career line shows THPS1 progress as `GOALS x/6`; otherwise it says `GOALS x OF 6`.
- **Ids:** THPS1 row k = id 14+k in the lists, the score file in memory (`scores::kThps1First`), the stats file (written 14..22 as is) and the boards. The set swaps in
  `options_each_poll` when a list's pick reaches `quick_next_level` (`level_set_apply`), both ways, as T1's swap; the level in play's id is `arcade::level_id(row, set)`.
- **Speed run on THPS1:** target = goals with type >= 0 and not 7 (mask 0x1f: High, Pro, S-K-A-T-E, the five things, the tape); `cash` off for the target, written as
  `speedrun_cash` (the one board). `type >= 0` added for THPS1's -1 rows 6..9; THPS2's rows all have ten types.
  The launcher's Progress cards and level pages show the SPEED RUN tile by `board_speed_run_level` (core/settings.cpp: THPS2's five, THPS1's rows 0,1,2,4,5,7 at
  14 + row; 2026-12-12). `speed_run_level` itself stays THPS2-only: the game passes it set-local ids.
- **highscores.tsv v2:** `set` column (14th), only on THPS1 lines; non-career THPS2 lines on 10/12 read as THPS1's Jam/Warehouse. Leaderboard list: All, THPS2's 13,
  Custom park (if any), "THPS1 Warehouse" ... Last run card, results, splits, TO BEAT, in-game High Scores (THPS2's boards then THPS1's) all by id.
- Played headless (`scripts/play/thps1/arcade.py`): speed run THPS1 Warehouse (goals given by `OT_SPEED_RUN_TEST`; line `speedrun_cash 0 Warehouse ... thps1`,
  results with five splits), competition Roswell (own thresholds), free skate scrolled to Roswell and to Mall, CHANGE LEVEL THPS1 Mall -> The Hangar (set back).
  Not checked by play: a real THPS1 speed run's goals (School, Mall, Jam count goals: T1's open item), in-game High Scores pages for THPS1, the Leaderboard.
- Not done: the game's own score tables (eight a row) for THPS1 runs (file runs merge only into THPS2's tables, `< kLevelCount`); the stats page by set (T5).

### T4 facts (2026-12-11)

- **The page's list** (`settings.hpp kSplitLevelIds/kSplitLevelNames`): THPS2's 0..9, then THPS1's ids 14..22 named "THPS1 Warehouse" ..; Jam (10), Skatepark Chicago (11) and Warehouse (12) only as
  THPS1's, as Arcade. `[SplitScreen] Level` is the id; `split_level_id` reads an old 10 as 19, 11 as 17 and 12 as 14. Shuffle draws from all 20. A THPS1 id launches with
  `OT_LEVEL_SET=thps1` and `OT_QUICK_START=row` (every other launch sets `OT_LEVEL_SET` empty). `write_round` writes 14 + row in the THPS1 set; the Last run card names it.
- **No in-game level change in Split Screen:** its end menu's Level Select stays greyed (quick_levels 0, by the Split Screen's own design: players and rules are chosen
  for the level in the launcher); Retry replays the level. The plan's "in-game level change" had nothing to extend.
- Played (`scripts/play/thps1/split.py`): one-minute Trick Attack on THPS1 School, Skate Park, Streets, Roswell: both players spawn and ride, rounds `round 5 15/17/21/22 ...`.
  Player two's start on THPS1 levels is the generic `RE_2P`-or-step-ahead rule; not looked at per level.

### T5 (THPS1 Career): reverted 2026-12-11 on the person's call

The code is commit e1d1d68 (`git show e1d1d68`); read it before any second attempt. Addresses it found: save prefixes 0x00532c34 / 0x00532c24
("THPS1 CAREER- " / "THPS1 REPLAY- "); game cleared at 36 tapes in `game_cleared` (Value's 0x0041674f cmp, the three `je` at 0x00416763/69/6f);
stat steps `kStatLevels` 0x0053a4fc (own capped at 9: PARTYMOD reads past the table at 10); the career record's +0x34 is the deck word. Played
headless only to one Warehouse goal set; checklists, medals, Roswell on the globe, completion and the save file were never checked.

