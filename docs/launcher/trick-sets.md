# THPSource2 launcher: Trick sets

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## Trick sets

The game's Edit Tricks is a screen of the career's skater select, which a quick start passes over, so the Quick Start page has its own: the home page's Tricks row chooses a set (or
"THPSn Default", below) and Edit Tricks... opens the editor, a page of its own. A set holds what the game's binding block holds
(`re/evidence/functions/trick-database-runtime.md`): a trick for each of the 30 button combinations of the executable's table (`0x00540cb8`) and up to five specials,
each one of the 36 special combinations (`0x00540e30`) with a special trick. One set is used for whichever skater the quick start has; PLAY never passes it and the
career's records are never written in a quick start (the save lock above), so nothing outside the quick start changes.

- **Entry points:** Settings > Player's Tricks row (`open_trick_editor`; Done, Esc and B go back there) and each player's Edit Tricks... on the Split Screen page (`open_split_trick_editor`: sets `split_edit_player` and puts that player's set, or a new one from their skater, in `quick_trick_set` for the editor; `go_home` from the editor then returns to the Split Screen page, and `finish_split_edit` gives the player the set the editor ended on and restores the Quick Start page's `quick_trick_set`). With no set chosen the editor opens on a new "My tricks"; left exactly as it was made it is deleted again (`drop_untouched_set`, 2026-12-24), so a look at the page changes nobody's tricks.
- **The pages** are the game's: Flip tricks (a direction or a double tap with Flip: 12), Grab tricks (with Grab: 12), Lip tricks (a direction with Grind: 4) and
  Specials. The two grinds (Up, Up and Down, Down with Grind, a page the game's menu has a label for, `0x0052e7e4`, but leaves out of its list) are not offered
  (from 2026-12-05): every set has Up, Up + Grind Nosebluntslide and Down, Down + Grind Bluntslide (`apply_fixed_grinds`: on reading a set, a skater's set, a Shuffle
  and the block). The tricks each row offers
  are the menu's (`TrickMenu_BuildPageList`, `0x004c21a0`): the flip and grab pages take every flip and grab trick, the lip page the lip tricks, the grinds page the grinds,
  never a special. A special on a combination ending in Grind is a grind or lip special, on one ending in Flip or Grab an air or manual special (as the game's menu; a manual
  special on Grind was offered for a day on 2026-12-05 and never started: the game keeps a sequence ending in Grind in the grind button's slot, `+0x29dc`
  (`TrickScript_QueueStart`, `0x00492290`), which only a rail or lip starts); a special trick is on one slot only and a
  special combination holds one special. A trick is on one row of the set only: each list greys a trick another row or special holds ("already in set").
- **Load from career...** (2026-12-27, the person's ask; under Start from): one way, `load_career_tricks` reads every `Saves\*.SAV` as the box opens (newest first) and lists only the skaters whose tricks differ from a
  new career's (`TrickCatalog::career_tricks`; which slot a special is in does not count), with a line when there is none. The block is the career record's (`+0xcc`), not the creator's staging copy (image +0x1c68, stale after the first edit); Tony Hawk's third style has its own
  (image +0x1c28, "Style C"). **New set** names it after the skater (a created skater's typed name), **Replace this set** keeps locked tricks. Never a link: Classic's later edits need another load. `--page tricks:career` opens it.
- **Locks**: a padlock left of each dropdown (every Flip, Grab and Lip row and each special slot) locks it: its dropdowns and the slot's X are greyed, and
  Shuffle, Clear and Start from keep it. Stored as the set's `Locked` key (`Up+Flip|Special2`). The game's requirement for the hidden characters' tricks is met by a quick start, which opens every skater, so every trick of
  TRICKS.BIN is offered (105, 54 of them specials); buying does not apply. Each trick shows its base score, "Kickflip (100)", "The 900 (8,000)" (`TrickInfo::points`: the
  word of the first score command, `0x0a`, in the trick's script; the shop's price at `+0x22` is not it), and each section of a list is ordered by it, the most first, then by name.
- **Shuffle**, at the top of each page (`TrickCatalog::shuffle`): every row of the page that has a trick gets another of the page's own kind (Flip tricks only flip
  tricks, though the row also takes grabs; Grab tricks only grabs; lip tricks), none held elsewhere in the set and not the one it had where the list allows. On Specials
  each slot keeps its buttons and gets another special of its kind: an air special (flip or grab) stays air, a grind, a lip trick and a manual stay one; none on two
  slots. An empty row gets a trick, and an empty slot a free special combination and a special of any kind its buttons take: a Shuffle leaves no None. **Clear**,
  beside it, asks "Set every trick on this page to None?" (on Specials, empties every slot). Both are kept at once, like every change (no undo).
- **The data** is the player's own: `core/trick_sets.cpp` reads `Data\Unpacked\data\data\TRICKS.BIN` (made by the first start; until then the row is greyed with a note)
  through the runtime's trick database (`src/runtime/trick_database.cpp`, the same code the game's table builder runs), so the names, the indices and each skater's own set
  ("Start from": `TrickConfig_InitializeCharacter` on the skater's key stream) are the game's. The labels are the launcher's names for the
  actions (Flip, Grab, Grind; the codes 9 to 12 are Circle, Square, Cross and Triangle in the symbol font's order).
- **The file**: `Config\TrickSets.ini`, one section a set; each combination's key (`Up+Flip`, `UpRight+Flip`, `Up,Up+Grind`) names its trick by the database's name (`kickflip`;
  empty: none), `Special1`..`Special5` are `<combination>: <trick>` (`Right,Down+Grab: the 900`). It is written the moment it changes, as the settings are
  (Start from, unless the set is empty or as the last Start from left it, and Delete ask first). A line the game could not take (an unknown name, a trick off its page, a special twice) is listed under the editor and left out.
- **The game's side** (`standalone_options.cpp`, `write_quick_tricks`): with `OT_QUICK_START`, `OT_QUICK_TRICKS` (checked whole: record indices below `0x80` or `0xff`,
  special combinations below 36, each special's two bytes both set or both empty) is written at the quick start's level select, after the skater is chosen, to the binding block
  (`+0xcc`, `0x35` bytes) of all 20 career records and to the alternate block Tony Hawk's third style reads (`0x0056a690`). The level's object set-up builds the player's
  trick table from that block (`CreateObjKit::trick_table_build`, `0x004bcf00`): the skater's other moves (manuals, grinds by direction, the rest of the key stream) stay theirs.

## Imported tricks

The other games' tricks that THPS2 lacks (plans PSXAssets.md A6, A6b), behind THPS2's 105: THPS1's 15 always (120, no disc needed: below), 60 with both discs (165), 54 with THPS3 alone (159). No file holds the
list: launcher and game each make it in memory from `Data\Imported\THPS{3,4}\tricks\{tricks.bin,sk2anim.psx}` and THPS2's own two files, with the same code (`src/runtime/trick_list.{hpp,cpp}`), so any
import works, one from before this too, and removing a disc needs nothing.

- **Merge** (`trick_list::merge`): THPS2's records, scripts and animations keep their numbers byte for byte. A disc's trick is taken when no THPS2 trick has its name (`merged_name`: lower case, the padding
  off, three renamed ones: The Big Hitter II, The Fandangle II, 1 Foot 1 Whl. Nose Man.); its script is copied with all it branches to, its animations mapped to THPS2's number (`kToBase`, 179 of the first
  226) or appended to the bank (218 to 260). Crail Grab and Seatbelt Air stay tricks of their own though they play Indy Nosebone's and Mute's animations. Sound numbers are the same in the three games.
  Left out: the revert (a move: `docs/MOVES.md`; its keys end in 16).
- **Untrusted**: every script is walked within the file (commands, operand ranges, branches, loops that never wait), every animation decoded, the mapped ones' lengths compared; a file with anything wrong gives
  nothing, its reason goes to `TrickCatalog::import_error` (under the editor) and the game's log, and the other disc still counts.
- **Limits, for the merged file only** (`trick_image_merged`: "OTTL" at THPS2's end 33168): records 0 to 0xfe (`kMergedTrickCapacity`), offsets unsigned (the added scripts lie above 0x7fff), animations of nine bits in
  the replay and the pose cache (`HostOptions::wide_animations`). The guest's own trick manager still gets the first 0x80 records only: retail's career Edit Tricks alone reads it, which an Arcade or quick start
  does not reach. The bought-tricks map stays 128 bits: key streams name THPS2's only.
- **To the game**: `OT_QUICK_TRICKS` and `OT_SPLIT_SCREEN`'s `tricks=` may hold records above 104, then `OT_TRICK_LIST=<hash>` (`TrickCatalog::list_id`, "" for a set of THPS2's tricks) goes with them.
  `install_trick_list` (`standalone_trick_list.cpp`, at boot) makes the list; same hash: it serves both files from memory (`provide_file`). Another (a mod's TRICKS.BIN, a damaged or missing disc): the imported tricks are
  taken out of the set (`usable_tricks`), THPS2's files are read. Without `OT_TRICK_LIST` retail's path runs as it is. Classic Mode never passes it.
  THPS4's CAREER is served the list with no such option (`career_trick_list(true)`), and the game's own files again after it; it lends its goals' specials in play only (`THPS4_CAREER.md`).
- **Sets** name tricks as ever: one whose disc is gone shows greyed ("Misty Flip (not available)") and is left out of play. Every trick has its game at the right edge of the list and of its closed row (one in several games: THPS2). `--page tricks:list` opens the first list. Shuffle draws from the whole list.
- **Start from** has a second list, the game, when another has that skater (`skater_games`): THPS1, THPS2, and a disc's (by name in its exe's roster) THPS3, THPS4. `skater_set(skater, game)` reads the disc's key stream; what THPS2's
  buttons cannot take goes to the nearest free ones, said under the row: One Foot Japan (a special in THPS2, a plain grab there) and Caballero's 180 Rock n Roll (a diagonal with Grind: left out). A row nobody fills
  gets THPS2's own trick there.
  A skater of a disc (`docs/PSX_ASSETS.md` "New skaters") has his discs' alone, and with no set chosen plays the first of them (`tricks_game`).
- **THPSn Default** (2026-12-23): `[Game] QuickTrickGame` (1 to 4; 0, the default from 2026-12-24, is **Match level's game**: `default_tricks_text(…, kMatchLevel)` sends each game's tricks as `skater@game` in `OT_NEW_SKATERS` and `new_skaters_host` takes the level's; a Split Screen, whose level the launcher knows, sends that game's tricks as a set, `P1MatchTricks`), one choice for everyone with no set chosen. The Tricks row lists the games the skater has (`skater_games`; with the Skater Shuffle on, everybody's). A skater
  without the chosen game's plays, and the row shows, THPS2's, a new one their first (`tricks_game`). Arcade's launch sends every offered skater whose tricks are not THPS2's in `OT_NEW_SKATERS` (`default_tricks_text`), so one picked in the game or shuffled has them too;
  at the level select `new_skaters_host` writes the skater's into the career record (Tony Hawk's third style's block too) and puts the old ones back at the next. run.txt: "tricks: skater 0 has his own of another game", then the trick table's count. A Split Screen player has "The skater's own" or a set.
- **Stats**: an imported trick joins the trick totals once it was landed. It does not tag a score.
- **Extras** (`trick_list::Extra`): a THPS2 trick's script under another name, with its points, animations and single operands (`numbers`) swapped; appended `Animation`s are packed by `encode` (19 parts a frame, three
  angles and three offsets each, THPS2's skeleton; `decode` reads them). One whose name a disc already brought is skipped. Both callers (`TrickCatalog::load`, `install_trick_list`) must pass the same. Room left with
  both discs: about 90 records, 9 KB of scripts.
- **For moves (A8, A9)**: `kMoveAnimations` are brought though no trick plays them (THPS4's pivots 0xe3, 0xe4); `Merged::animation(game, number)` gives the merged number, and one in `HostOptions::extra_animations` is loaded with
  the level (the loader keeps only what a script or the fixed list names). `install_trick_list` serves the files only with an imported trick in a set; for THPS4's moves `pivot_animations` serves the bank alone (docs/MOVES.md). Without THPS4's disc the merge makes both pivots itself (two animations
  after all others, under the same numbers), so the list's hash without it is not the one before A8.
- **Checks**: `opentony_trick_list_test`, `opentony_trick_list_discs_test` (with the player's files), `launcher_core` (`test_imported_tricks`); in play `scripts/play/moves/tricks.py` (each trick done once, a sheet of frames).

### THPS1's tricks

`src/runtime/trick_list_thps1.{hpp,cpp}`. The PC game's own data has them, so every install does, disc or not.

- **15 tricks.** THPS1 has no scripts, only a table in its exe (name, animation, points, buttons, a grind's hold frames): the facts are in our tables, each trick runs the nearest THPS2 trick's script. THPS2's `sk2anim.psx`
  still holds most of THPS1's special animations, unused by its own tricks. Three it dropped come from the skater files in `ALL.PKR`, all number 63: 540 Board Varial (`hawk.psx`), One Foot 5-0 Thumpin
  (`muska.psx`), Primo Grind (`steamr.psx`).
- **Moving an animation** (`thps1_animation`): turns are not relative to the parent, so they are copied by part; limb offsets are THPS2's constants; only the pelvis is shifted, turned by its own rotation, and the board follows.
  The tracks go by the raw `.psh` names (but for Hawk's chest and stomach), not by `fit_thps1`'s places, which are for the model.
- **Renamed, so not added twice**: Sex Change (Body Varial), Front Foot Impossible, Backflip and Frontflip (Indy ...), One Footed Smith, 360 Shove It Rewind, Kickflip Underflip (Hardflip Late Flip), Ho-Ho Ho. With a THPS3
  disc its Fingerflip, Front-Back Kickflip and Judo Madonna are the ones in the list.
- **Sets** (`thps1_sets`, 12 skaters; `add_thps1_sets`): "Start from" offers THPS1. Its specials on a direction pressed twice go to the nearest free buttons, 360 Flip to Mute is an ordinary trick; both, and the renamed
  tricks, are said under the row. A trick that is not in the list has a stand-in of THPS2's (`thps1_names`).
