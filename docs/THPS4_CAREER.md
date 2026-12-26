# THPS4's career: code and disc facts

From the closed plan THPS4career (F1 to F8), moved here 2026-12-22. "F3", "F4b" in the source's comments are its milestones. The page, buying, the file and a run's
end: `ARCADE_MODE.md` "CAREER pages"; the launcher's side: `launcher/stats.md`; levels and discs: `THPS34_LEVELS.md`.

**Since PSXAssets A10** an import that has THPS4's tricks plays the disc's own goals; what F4b, F5 and F8 say of stand-ins below holds for an older import only.
See "Its own goals (A10)".

## Decisions made while building it

- F1: F4 split into F4 and F4b (missing tricks are a job of their own); prerequisites moved from F5 to F4.

- F2: the goals are a file of their own, `goals4.bin`, not a form of goals.bin (THPS3's parser and rows stay untouched). Tables and both model files go in together
  or not at all. The disc's `skmedals.psx` is stored as `sk4medal.psx`: THPS2 has a file of the same name, which the game must go on finding. The free roam's
  opening text (0x800b66f0) is imported too, as F3 showed it (not shown since 2026-12-23: the person does not want it).

- F3: Retry puts the skater back and starts the goal again **in place**, without a run restart, as THPS4 does. Icons of goals that cannot be played yet (types 2,
  3, 4, 5, 10, 12..15) and pro rows stay hidden: `thps4::playable` (`thps4_career.hpp`) opens a type once it works. Every level is at difficulty 0 until F6.
  In free roam the score words are zeroed each frame. What is shown there since 2026-12-25: a landed combo's points for 150 ticks or till the next trick (`Hooks::free_score`, read only by `Panel::display_score`; the words stay 0). The pause menu's own RETRY and SKIP TO RESTART are off in such a run. The switch turns Arcade's FREE SKATE
  picks of THPS4's levels into career runs, and Arcade still calls the mode free skate (`arcade_mode` 0), so no results or scores of CAREER are touched yet.
- F3: the texts are drawn in the game's own font without the disc's colours, and with its button glyphs only while Button icons is on (`plain_lines`, `goal_buttons`; A triangle, B circle, C cross, D square, E left, F right, G up, H down, I up-right, J up-left, K down-left, L down-right, M plus); the prompt names the player's own key and pad button.

- F4: a goal whose trick or gap this game lacks is found at the run's first frame (`find_lacking`: the noun against TRICKS.BIN's names, the gap against the level's
  list) and stays hidden, with whatever needs it. Goals' own gaps (id < 1000) count without a name, points or sound, as in THPS4.
- F4: a lip gap's record lives while the skater climbs the wall (`skater_dispatcher.cpp`). In the original the ground drops it, and what keeps it there was not
  found; without this Kona 3 could not be got (tried), and San Francisco 7's planes lie the same way.
- F4: `OT_THPS4_GOT=BITS` (hex) has rows got from the start, for the probes only.

- F4b: goals that ask for what THPS2 lacks are put as the nearest thing it has, texts and all, in one table (`thps4_standins.cpp`; the list is in Standing facts). No
  move was added to the skater. Extensions became lip tricks landed over the goal's time (a lip trick cannot be carried into a second one here) and grinds in one combo.
- F4b: a spine gap counts as its trigger over the spine is crossed in the air, whichever side is landed on: THPS2's vert air holds the skater to the wall it left, so
  a transfer cannot be done. Such a gap says and scores nothing.
- F4b: triggers and one bar that hang where THPS2's skaters do not get are moved (Sewers 15, Kona 16, London 4) and the text says so (40FT for 60FT).
- F4b: a goal whose flip or grab is on none of the skater's buttons says so in its briefing ("NOT AMONG YOUR TRICKS: SEE EDIT TRICKS").

- F5: pros' rows: any skater may play them once 100 goals are got on all levels; the -2 rows also need one pro's goal, on any level. The 100 count the tape and 100%.
- F5: HORSE: a combo that is too low, a fall, the time (once grounded, no combo) and out of bounds are a letter each; a fall that ends out of bounds is one. The target
  stays after a letter, the clock starts anew after a letter and a beaten target. Five letters fail, five targets get it.
- F5: a contest's rules are THPS2's (three heats, the **best two** count, judges with likes and dislikes), with THPS4's thresholds and bail deduction. The standings use
  THPS2's roster in place of THPS4's riders. Judges' page, then the table, each left with the select button. Gold gets the goal; silver and bronze keep the medal bit,
  the goal fails and its icon stays. The medal is kept from the third heat on, whatever the pause menu is asked for. No sponsor pages.
- F5: goal points: one a goal; a contest 1, 2 or 3 in all for its best medal (gold's third point is the goal's own): `goal_points(got)`.
- F5: decks, tracks and stat points only count for 100%: they open no deck or track and give no stat point (THPS2 has its own of each). F6 or F7 may say so.
- F5: where a pro's goal asks for a special, the special still does, and a trick everyone has does as well. Lines this game's skaters do not reach are brought nearer, a
  manual longer than one lasts here became one at each end, and three times are longer (Standing facts, F5's stand-ins).
- F5: `OT_THPS4_TOTAL=N[,1]` (goals, and a pro's goal, got elsewhere) and `OT_THPS4_ITEMS=BITS` for the probes only.

- F6: levels are **bought** with goal points, in any order, for the disc's prices (0, 10, 10, 30, 30, 10, 20, 100). Enter on a locked line asks, a second Enter buys (not
  within 10 frames of the first); Back or moving off drops the question. The number of levels bought before one is its difficulty (`Career::begin`).
- **Little Big World is no career level** (the person, 2026-12-24: levels without goals are in no career; until then it was sold last, for the 100 points left). `kCareerLevels` 7
  (`arcade::kThps4CareerLevels`). Its row in the file is read and written back; the points an older build took for it count as in hand. All 210 points still buy the other seven.
- F6: progress is per skater (THPS4 shares it), in a file of its own, `Saves\arcade_career4.tsv`: older builds do not know it and leave it alone. Written as a goal,
  medal or item is got and as a level is bought. A run in which a cheat was on keeps nothing, and its last page says so.
- F6: leaving a run shows a page of its new goals and points, then RETRY / CHANGE LEVEL / QUIT. THPS4 career runs go on no score board (the score words are zeroed).
- F6: FREE SKATE and SINGLE SESSION on THPS4's levels are plain. `OT_THPS4_CAREER` is a quick start's switch only and keeps its progress for the session.

- F7: a skater's Completion in the launcher counts THPS4's 196 goals once an import has them (105 items before), as the game's PROGRESS adds them: the percentage drops on the new
  import. A level's counts each goal with each skater there is (19, 23 with every disc), as THPS1's and THPS2's. "Career: N / 105" stays THPS1's and THPS2's; THPS4 has a block of its own under it.
- F7: a line of the save that does not read is passed over without a word in the launcher (the game keeps it in the file). (F8: Lifetime's "Career goals completed" counts THPS4's too.)

- F8: THPS4's gap conditions (its cancel bits) hold on THPS4's levels in **every** mode, not only in its career: with THPS2's reading, kicker and manual gaps there could not be
  landed or were given for nothing. A spine gap still says nothing. THPS2, THPS1 and THPS3 levels are untouched (`thps4::gap_rules`).
- F8: three more stand-ins, all for reach: San Francisco 16 (25 s for the ten sardines), Sewers 8 (40 s for the three halls), Sewers 9 (its second line moved before the rail's end, which
  drops 2000 units and throws a THPS2 skater). Their texts say so. No goal was made easier that could be got as it is; the long combo tours (COMBO-hard) stay.
- F8: "Career goals completed" and the visit's goals count THPS4's; "Most gaps in a run" leaves its career out (no clock); the gap list leaves out what the game never names.
- F8: outside its career a THPS4 level's gaps no longer go to the career's gap record (its rows have no gap range: every gap failed an assert there and set the list's first bit; nothing
  read it). "NOT AMONG YOUR TRICKS" no longer shows for grinds, which everyone has (Shipyard 19, London 21: only the specials are in the trick table).
- F8: an import over an old one sets the old folder aside and puts it back if the new one cannot take its place (it could be left half deleted: "Access denied").

## Its own goals (A10)

- **Moves**: a career run plays by the Moveset setting (2026-12-24; forced to THPS4's before). The Arcade page warns when the choice lacks a THPS4 move (`docs/MOVES.md`).
  FREE SKATE and the others on THPS4's levels follow Settings > Player > Moves.
- **Tricks**: the run always gets the merged list (`standalone_trick_list.cpp`), whatever the sets' switch says. An import counts as "with tricks" when its list has every name of
  `thps4::kDiscTricks`; game and launcher ask the same (`thps4::settle(goals, disc_tricks)`: true = `apply_reach`, false = `apply_stand_ins`). Goals got are bits by row, so both keep them.
- **Older import**: stand-ins as before, and the session's first career run says to import the disc again.
- **Lending** (`src/runtime/thps4_lend.*`, `standalone_thps4.cpp`): a goal whose special is on none of the skater's buttons puts it into the trick table in play (0x00568a50) at its start; the player's own table
  comes back at its end, or (`drop_lent`) before the next run or level: END RUN and RETRY keep the old table. The set's own bytes are never touched. The briefing shows trick and buttons; `Hooks::lent_scripts` has the level load its animation.
- **Extensions** are counted from the moves layer (`Tick::lip_extensions`, `grind_extensions`), all in one landed combo. The landed text's button braces are taken off before a noun is looked for
  (`unmarked`). A spine gap closes on a real transfer (`moves::of(self).spine`) in any mode with the preset's transfers.
- `career4.py`: `special` fills the meter (it starts empty in THPS4's career), `bar:N` holds rail and manual balance. Shipyard: wait 90 polls after a goal's start before a `ride`.

**Changed rows, goal by goal** (skater placed at the run-up with a speed, meter and balance poked, then keys only, through the goal's own triggers)
| Row | Disc | F4b/F5/F8 | Now | Got by |
|---|---|---|---|---|
| College 8 | revert at the quarterpipe | any trick landed | disc | revert |
| College 9 | fingerflip over the grass | varial heelflip | disc | special in air |
| College 10 | pivot across the bridge | manual across | disc | manual and pivot |
| College 17 | 2 lip extensions | 2 lip tricks | disc | one lip trick, extended twice |
| College 21 | The 900 across the roof gap | 540 along the pipe | **The 900, line 1100 nearer** (the gap is 3466 along the wall) | special from 340000 |
| San Francisco 8 | 2 grind extensions | 2 grinds in a combo | disc | extended twice |
| San Francisco 16 | 10 s for the sardines | 25 s | **25 s** (17412 units: 12.4 s at a push's top speed) | ridden blind from the icon on the ground: 6 in 10.7 s, 7 in 13.9 s; the last three at the pier's end not in one go |
| San Francisco 19 | one-foot nose manual, cone to cone | nose manual, both ends | **nose manual at the first cones, one-foot at the last** | two manuals |
| San Francisco 20 | kickflip backflip to the other pier | 360 kickflip, nearer line | disc | special |
| San Francisco 22 | 5 s to the fries | 12 s | **12 s** (8847 units: 6.3 s; 9420 by the ground the level has, 6.7 s) | time by arithmetic |
| Alcatraz 10 | 5 grind extensions | 5 grinds | disc | one combo |
| Alcatraz 20 | 12 grind extensions | 6 grinds | disc | one combo, put back on the rail twice |
| Alcatraz 21 | anti casper down the path | casper, both ends | disc | one manual |
| Sewers 4 | kickflip spine transfer | kickflip over the spine | disc | transfer |
| Sewers 8 | 30 s for the three halls | 40 s | disc | one go |
| Sewers 9 | blunt, both lines | second line nearer | disc | on the rail |
| Sewers 15 | lip, transfer, grind at the light | at the spine | **at the spine** (the light is 1240 over the lip, a jump 760 to 900) | all three |
| Sewers 20 | Christ Air to the pool | Christ Air or melon, first line | **Christ Air, first line** | special |
| Sewers 22 | 10 s for three wrenches | 40 s | **40 s** (27534 units: 19.7 s) | time by arithmetic |
| Shipyard 5 | 540 spine transfer | 540 over the spine | disc | transfer |
| Shipyard 8 | 360 cannonball | 360 Rocket Air | disc | grab |
| Shipyard 9 | 5 lip extensions | 3 lip tricks | disc | in 30 s |
| Shipyard 19 | coffin grind | feeble, smith | disc | special |
| Kona 4 | nosegrab spine transfer | nosegrab over the spine | disc | transfer |
| Kona 7 | cannonball transfer | Rocket Air over it | disc | transfer |
| Kona 15 | triple kickflip | 360 flip | disc | three taps |
| Kona 16 | 60FT | 40FT | **40FT** (1206 seen of 1499) | air |
| Kona 20 | 900 hardflip late flip | 360 or more hardflip | **540 or more, the special** (a 900 needs 65 polls of air, 44 to 52 here) | special |
| Kona 21 | 900 air casper flip | 360 varial heelflip | **540 or more, the special** | special |
| London 4 | cannonball transfer | Rocket Air, line 400 nearer | **cannonball transfer, line 400 nearer** | transfer |
| London 6 | 720 spine transfer | 540 over the spine | disc | from 340000 |
| London 21 | handstand nosegrind, 5 s | nosegrind, 15 s | **the special, 15 s** (11000 units from the icon: 8 s; 14300 by the way up over the roofs, 10.2 s) | wire ridden, not the way there |
All 189 goals were got again with the disc's own goals (sweep in parts of four rows, `--only`, side by side: a whole level is too long), the tape and 100% on each level too; College's also with an
older import's stand-ins. Rides: `build/play/thps34/rides10.txt` (own goals) and `rides10_standins.txt`, for `sweep4.py --rides`; both also in A10's commit message. With THPS4's numbers a lip trick is
held till a jump or its balance ends it, so F8's lip rides (`rides4.txt`) need `key:0x50:3` after the plant. Shipyard's row 15 stands behind the door that row 4 opens: `OT_THPS4_GOT` needs both.

## Facts

THPS4 PSX, read in code or data by F1 unless marked **guess**. Static only. Exe addresses 0x800xxxxx; "ov" = the overlay below.

**Files and tools.** Exe `thps34-gaps/t4.exe` (load 0x80010000, file +0x800, gp 0x800d51b4). Overlay: CD.WAD entry with HED hash 0x9eb19417,
`thps34-gaps/ov_9eb19417.bin` (base 0, pointers are offsets), the same file as the gap table. `thps4-career/`: `tables.txt` (every row of all
tables, texts), `icons.txt` (every icon and what it is linked to), `exe.s`/`ov.s` (annotated listings), `fn.py ADDR` (one function; `-x` callers, `-r LO HI`
references, `-o` overlay). In the repository: `scripts/play/thps34/goals4.py`.

**Goal tables** (ov 0x308 copies one to exe 0x800bbd88): 28 rows x 0x2c. College 0x85b0, San Francisco 0x9080, Alcatraz 0x9904, Sewers 0xa258, Shipyard
0xac18, Kona 0xb490, London 0xbd00, Little Big World 0xc1d0 (28 rows of type 8: **no goals**). No ninth level (Zoo: only gaps are left).
Row: +0 type, +4 argument, +8 noun (type 10: a **count**, not a string), +c 1, +10 HUD text, +14 list name, +18 1 = also gives a stat point, +1c briefing,
+20 seconds, +24 skater (-1 any, -2 after the pro goals, else a skater), +28 prerequisites (a bit per row, all must be got).
Texts: `^^|A^^|` button glyphs, `[ ]` `{ }` `~ ]` colours, `%d,000` score. Rows 0..25 have exactly one icon each on all 7 levels; 26 tape and 27 100% none.

**Types**
| Type | Goal | Got when |
|---|---|---|
| 0 | score | score + combo >= target as a combo is banked. Argument < 8: index into the level's difficulty row; else thousands directly |
| 1 | S-K-A-T-E | all letters |
| 2 | gap (id) | gap closed and the combo landed |
| 3 | collect | argument = checksum of the model of the kind-0x21 power-ups (in the level's `_o.psx`); the count is a u16 at the nodes' end |
| 4 | count | 0x42c0 run argument times. 0x42c0's own number is **ignored**: it counts for the active goal |
| 5 | trick (noun) over gap (id) | gap in the combo and a trick whose "<spin> <name>" contains the noun, at landing |
| 6 / 7 / 8 | tape / 100% / empty row | |
| 9 | C-O-M-B-O | the first letter starts it; the combo ending, by landing or bail, without all five fails |
| 10 | gaps id .. id+count-1 | all, any order, over several combos |
| 11 | one combo's score (index < 3) | banked combo >= target |
| 12 | HORSE | five targets in turn, clock reset each; a miss (low, bail, time) is a letter, five letters fail |
| 13 / 14 | lip / grind extensions | that many in one banked combo |
| 15 | contest | gold only (below) |

**Thresholds** (exe, u32 thousands, row = the level's difficulty 0..6): score 0x800bb468 7x8, combo 0x800bb568 7x3, HORSE 0x800bb5c8 7x5. Judges 0x800c4c28
7x3 bytes x 5000 (gold, silver, bronze). Bail deduction 0x800d9d10, 7 byte pairs: a judge takes
bails x (first byte + a random number below the second), at most 300 (read in 0x800818c0). Items per level 0x800b43f0 (7 entries).

**Level table** 0x800bb668, stride 0x68, 8 levels in page order (College, San Francisco, Alcatraz, Sewers, Shipyard, Kona, London, Little Big World), row 8 park,
9 empty. +28 price in goal points: 0, 10, 10, 30, 30, 10, 20, 100. +2c 0,1,1,4,4,1,3,7: **guess**, a display group. +5c/+60 gap id range.
**Unlock** (ov 0x5580..0x577c): bought by the player; the price is **taken** from the spendable points. London also needs 2 of San Francisco, Alcatraz, Kona.
Difficulty = 1 + the highest so far, so the order of opening (College 0). Progress is copied to all skaters (0x8002959c).
**Record** (0x80027abc): +0 u8 points, +1 stat-point byte, +3 contests with gold, +c[8] goals got (bits 28/29/30 = gold/silver/bronze), +2c[8] started,
+54[8] difficulty (0 = closed but College), +6c[8][2] items.
**Points**: +1 for every goal incl. tape, 100% and pro. Contest: bronze 1, silver 2, gold 3 in all (2 + the goal's 1); a better medal pays the difference.
**Contest**: 3 heats of 60 s, 5 judges, highest and lowest dropped, THPS2's formula. Below gold the goal fails and its icon stays.
**100%**: all rows 0..26 with skater -1 got, and the level's items (kinds 0x18 deck, 0x19 music, 0x1a stat point).
**Pro rows**: only for that skater, once 100 goals are got. -2 rows: also one pro goal got. Skaters: 0 Hawk, 1 Caballero, 2 Campbell, 3 Glifberg, 4 Koston,
5 Lasek, 6 Mullen, 7 Muska, 8 Reynolds, 9 Rowley, 10 Steamer, 11 Thomas, 12 Burnquist, 17 Bam.

**goals4.bin** (F2, `src/runtime/thps4_goals.{hpp,cpp}`, namespace `thps4`, no engine calls; header comment = the layout): "OTG4", version 1, 8 levels x 28 rows with every
field and text, level table, thresholds in thousands, judges in points, bail pairs, items per level, free roam text. `read_disc(overlay, exe, why)`, `write_goals`,
`parse_goals` (empty unless whole and of this version), `trg_powerups(bytes)` (node, kind, position, last word, links), `icon_kind`. A changed layout: raise `kVersion`,
older imports are then asked for again. In the game: `level_set_thps4_goals()` (`standalone_options.hpp`; empty without the file or a model),
`host_options().career_thps4` (set under Arcade only). Row k of the set = `levels[k]`. Launcher: `ps1_levels_goals(root, kThps4)`.
**The import copies TRGs byte for byte** (compared with the disc's files), so every kind, last word and opcode reaches the game. There, today: opcodes 0x12c/0x12d/0x12e
are stepped over with their operands (`imported_opcode_operands`), power-ups of all kinds are created and hidden on THPS4 rows
(`world_trig_nodes.cpp` `powerup_construct`; it gets kind and node number, not the last word: read that from the TRG node, or `trg_powerups`). The game opens
`sk4items.psx` and `sk4medal.psx` by name in the THPS4 set only (`imported_file`); **no code loads them yet**.
On all 7 levels: two of each letter (1, 3, 7, 4, 5, 6, 10, 15), four of kind 2, one tape; kinds 0x18..0x1a add up to the item table. Kind 0x21's last word is
the count its goal needs (College 5, Shipyard 5 and 35, San Francisco 10, 5 and a lone 1). Only 1 and 9 (letters) are sure to have links; score and most gap icons have none.
`sk4medal.psx`: 3 models, the same checksums as THPS2's medals (54636518, ba6d0434, 2364558e), 9 textures. `sk4items.psx` also has abe06889 (use not known).
**Import to test with:** `build/thps4-import` (`THPS3` and `THPS4`, from the .chd files by `launcher_core_test`, `OPENTONY_PS1_DISCS` + `OPENTONY_PS1_KEEP`); without goals:
`build/play/c3/imported`. `thps4-career/dump.cpp` prints a goals4.bin like `tables.txt` (`parsed.txt`).

**Icon node**: TRG type 5: u16 5, u16 kind, u16 link count, links, align 4, i32 pos[3], u16 0, u16 1, **u16 goal row at pos+16** (0xffff none).
Tints 0xBBGGRR: 0x15 green 108010, 0x16 yellow 108080, 0x17 red 101080, 0x11 blue 801010 (pro); purple 801080 on -2 rows.
**Models** (`sk4items.psx`, WAD offset 698368, 38,452 bytes, HED 4fcb2156; reads with `tony.assets.PsxArchive`, 15 models, 8 textures; `skmedals.psx` HED
6db87050 not opened). Kind -> model: icons bff3c824 (a 2-face card), 1 C 1a9a0cd3, 2 O 132c40f8 (two of them), 3 M fd2221d4, 7 B 6d9d3c45, 4 S 2328a71c,
5 K 311d55d4, 6 A 2ebf22ca, 10 T 29b68a16, 15 E 34524351, 0x10/0x12 tape d5108e8c, 0x18 b053c9c8, 0x19 ba297025, 0x1a df4700de.

**Flow**
- Icon (0x80039340): hidden while a goal is active, when got, or when its prerequisites or pro rules are unmet. Distance < 600 (unit to be checked in
  play), skater on the ground or in a manual, no combo: "NAME / Press circle to select". Circle starts it: **no confirm box, the skater is not moved**.
- Start (0x80028d14): saves position and facing for a retry; zeroes score, combo, special, letters, counters; ignores 0x42c0 for 100 frames; **pulses the
  icon node's links**. Briefing shown, clock held at seconds x 60 + 30 until the skater moves; then the HUD text and clock run.
- End: got (0x80028be8), failed (0x800289a8) or menu (0x80028c9c, silent): **signals the links** (0x80050054), letters and goal cleared. Got removes the
  icon and clears "last goal". Time up (0x8002108c) waits for the skater to be on the ground and out of a combo.
- A bail fails only COMBO and gives HORSE a letter. A reset out of bounds fails 9 and 11, gives HORSE a letter. Other goals go on.
- Free roam: no clock; the score counts only inside a goal. Its opening text is at 0x800b66f0. THPSource2 does not show it.
- Pause menu (0x80032dfc): Continue, Retry Last Goal (skater back to the saved place, level reset, start), End Current Goal, END HEAT, VIEW GOALS (7 lines, scrolls).

**Level side.** An icon's links are pairs of command points: "wait 5 frames, pulse my list" (creates letters, collectables, targets, bars) and "wait for a
signal (0x4281), then pulse a 0x12e" (removes them). Each level has two sets of each letters, for the easy and the hard goal.
- 0x12e = THPS2's 0x0b (kill the linked nodes). 0x12d N: ends the active goal as failed if N == its row or N >= 0x21 ("you left the goal area"): a surface
  trigger, on College 20, San Francisco 19, Sewers 19, Shipyard 20, Alcatraz 0xffff. 0x12c: teleport to link 1, facing link 2 (College 2, San Francisco 2,
  Alcatraz 7, London 3). 0x4123 N and 0xcd N ask whether row N is got on this level (nodes: under F4's code).
- Every gap id the goals use is opened by a 0xc9 in its level's TRG.

**The PC engine** has score, SKATE, tape, gaps and trick-in-combo matching, 0x42c0, pulses/signals, 0x4280/0x4281/0x42b1, THPS2's judges, kind 0x21.
Lacks: free roam, icons and prompt, the goal states, kinds 1, 2, 3, 7, 0x12c/d/e actions, over 10 goal rows, extensions, revert, pivot, spine transfers, spins in
trick names. Nouns searched in THPS2's TRICKS.BIN/ALLTEXT.TXT (text search only, not the live trick tables): **found** 50-50, FINGERFLIP (as Fingerflip
Airwalk), 900 (The 900), HEELFLIP, KICKFLIP, MELON, SLIDE, BLUNT, CHRIST (Christ Air), NOSEGRAB, VARIAL, TRIPLE, FEEBLE, HARDFLIP LATE; **not found** REVERT,
ANTI CASPER, CANNONBALL, COFFIN, HANDSTAND, KICKFLIP B, AIR C, "1 FOOT 1 WHL. NOSE MAN."; PIVOT only inside "Nosegrind to Pivot".

**F3's code.** `src/runtime/thps4_career.{hpp,cpp}`: `thps4::Career`, the rules, no engine calls (ctest `opentony_thps4_career_test`). `src/runtime/thps4_hooks.hpp`:
`thps4::hooks()`, a table of function pointers, **null in every other run**; the ported functions ask it (physics frame `SkaterKit::handle_timer`, `powerup_construct`,
`powerup_take_effect`, the trigger interpreter's 0x12d/0x12e, `Panel::display_holding`, `FrontScreens` display/pause menu/end of level, `GameLoad` for `sk4items`).
`src/hooks/kits/standalone_thps4.cpp`: the host's side: `thps4_prepare` (level select), `thps4_run_begins` (0x00469900, each run's objects), `frame`, `act` (what
each event does), `lines` (all texts, 512x240 space), `pause_line`/`pause_chosen`. Goals got: `g.got[level]`, for the program's life.
Probe: `scripts/play/thps34/career4.py K STEP ...` (its docstring has the steps); prints the game's `thps4:` lines, frames in `build/play/thps34/career4/NAME/`.
A frame's number is about the poll minus the poll the skater appeared at; it drifts by some frames, so take two or three.
**Skater fields used**: position +0x08 (Q12), angles +0x14, velocity +0x4c, score +0x16c, landing sum +0x2a8 (score and it both rise at a banked combo), falls half
+0x174, input record pointer +0x2ccc, stick +0x31a1/2, state +0x30b8 (0 ground, 7 brake), combo flag +0x2ddc, trick stack count +0x2858, run deadline +0x2cc8 on
the animation clock 0x005685f4 (60 a second; written each frame from the goal's clock, so the HUD's clock, flash and beeps are the game's), special +0x2f6c/+0x2f70.
**The keyboard's names are crossed in the game**: the pairs at 0x0054ae28 are {name pointer, *pointer to* the key codes}; `GRAB`'s keys (numpad 4) do the flip and
`KICK`'s (numpad 6) the grab (seen: numpad 4 + left = Kickflip). The prompts name the pad's button, or the key alone after a key press (`keyboard_used_last`, `standalone_platform.cpp`). The pad's variables are right (GRAB 0x0054ae0c = B). Input record: +0x10 flip, +0x20 grab.
**THPS4, corrected or added**: "level reset" on a retry is wrong (0x80056f34 is only a key-off): retry = end (0x80028c9c), place (0x80011b6c: position, facing,
no velocity), start. The reach is 600 in level units (checked in play). COMBO's first letter taken on the ground outside a combo fails the goal at once, all four
kinds alike. The two Os of COMBO fill in the order taken. The briefing ends when the braked skater pushes, jumps or kicks off. Time up plays sound 0xa0.

**F4's code.** `Career`: `lack(rows)`, `collectable`/`collect`, `count`, `gap(id)`, `landed(tricks)`, `out_of_bounds`, `progress()` ("2 OF 5 TAGS"). What a trigger or the panel
reports reaches the state machine at once; what it answers waits in `g.later` for the next frame (an end runs the level's commands while the interpreter is still in its
own). Hooks added: `powerup_model(.., own)`, `out_of_bounds`, `teleport`, `counted`, `goal_got`, `gap_done`, `landed`, the `lip_*` fields. TRICKS.BIN is loaded only after
`thps4_run_begins`. Probes: `gaps4.py K [ID]` (a gap's planes; `--teleports --areas --resets`); career4.py's `to:`, `ride:`, `push:` (vert: `ride` at 260000 on the flat).
**Gap kinds** (gaps.bin's first word). The record is dropped by 0x1 ground, 0x2 rail, 0x4 wallride, 0x10 manual, 0x20 air over a ramp (state 2), 0x100 plain air (state 1).
0x8 closes only on a rail, 0x40 only in a manual, 0x200 opens only on a rail, 0x400 only in a manual; 0x800 lip (one trigger, closes in state 8), 0x1000 spine transfer
(one trigger, closes on THPS4's spine flag +0x1c4c: F4b). THPS2 uses 0x20 for states 1 **and** 2, so outside a career run THPS4's kicker gaps (0x37, 0x3d ..) probably
never close in FREE SKATE / SINGLE SESSION: read, not tried, not changed (F8). On the ground THPS4 keeps gaps while +0x1ce0 (just out of vert air) or +0x1db4 (30 ticks
after such a landing, the revert window) is set: not copied, wanted for reverts (F4b).
**Goal rules** (exe). Closing 0x800268d4, landing 0x8006acf8. A gap goal is got when a combo with at least one trick is landed; a bail drops it. A second gap of a set in
one combo counts the first at once. Type 5 looks for the noun in "<n*180> name" of each stack entry. Type 3 needs the last kind-0x21 node's last word. Type 4's 100 frames
are at 30 a second = 200 ticks. 0x98 (reset) fails 9 and 11. 0x12e runs with the player as owner (else a prop's bounce crashes on a null owner). 0x12c: link 1, the same
height over the ground, facing link 2, speed kept; done at the next frame here (the ground physics writes the old heading back).
**"Illegal Goal"** was 0xcd N (not 0x4123) with row > 10: Alcatraz node 1135 (row 15: the trap door to the cells). Also Shipyard 855 (row 4), London 1115/1117 (row 3:
teleports 1114/1116). Answered in a career run.
**0x12d** exists only for pro and contest rows (College 20, San Francisco 19, Sewers 19, Shipyard 20) (seen in F5, below).
**Rows hidden for want of a trick or gap** (as of F4; F4b gave all but the pro ones a stand-in): College 8, 10; San Francisco 19, 20 (pro); Alcatraz 21 (pro); Sewers 4, 15; Shipyard 5, 8, 19 (pro); Kona 4, 7, 20, 21 (pro);
London 4, 6, 21 (pro). Behind them: Kona 15 (needs 7), Shipyard 14 (needs 8). **Only as specials in THPS2**: FINGERFLIP (College 9), TRIPLE (Kona 15). "Nosegrind to
Pivot" is not taken for PIVOT.
**Skater fields**: +0x2dd4 manual, +0x2f64 down, +0x3014/+0x3018 rail/ground gaps waiting, +0x2f74 20 gap slots, +0x2fc4 their list indexes, +0x30c4 last in vert air, +0x2e58
orientation (3x3 shorts, columns **left, up, backward**). State 8 = a lip trick (script op 0x49; grind + a direction near the coping while rising). Gap list 0x0056dd58
(0x2c each), TRICKS.BIN 0x0056a894.

**F4b's code.** `apply_stand_ins(Goals&)` (`src/runtime/thps4_standins.cpp`), called by `level_set_thps4_goals()`: the game sees the changed rows; `goals4.bin` stays the
disc's, so the launcher does the same before it shows names (both through `settle` since A10). New in `Goal`: `nouns()` ("A|B": either will do), `crossed` (its gap counts at the first trigger, in
the air), `moves` (triggers put elsewhere at the run's first frame, `move_triggers`; what the goal's links show at that height goes with them while it runs). A trigger may
move up or down freely, but across only inside its blockmap cell (London 2294 units wide): outside it the collision query misses it (tried). `Hooks::gap_crossed`. `trg_gap_triggers(trg, id)`.
`Tick::lip` (state 8), `Tick::grind` (state 4, 8 ticks at least), `Career::in_hand()`. A trick over a gap closed with no combo running is no longer kept for the next combo.
**Stand-ins** (level row: the original -> here)
| Row | THPS4 | Here |
|---|---|---|
| College 8 | revert at the quarterpipe | any trick landed out of it |
| College 9 | fingerflip over the grass | varial heelflip (all skaters start with it) or a fingerflip |
| College 10 | pivot across the bridge | manual across it |
| College 17, Shipyard 9 | 2, 5 lip extensions | 2, 3 lip tricks in the time (Shipyard has 30 s) |
| San Francisco 8, Alcatraz 10 | 2, 5 grind extensions | 2, 5 grinds in one combo |
| Alcatraz 20 (Koston, hidden till F5) | 12 | 6 grinds in one combo |
| Sewers 4, Kona 4 | kickflip, nosegrab spine transfer | the same trick in the air over the spine |
| Sewers 15 | lip, transfer, grind at the light 1100 over the spine | the same three at the spine itself (triggers lowered 1250, 1040, 1177) |
| Shipyard 5, London 6 | 540, 720 transfer | 540 or more over the spine (a 720 needs all of the longest air: 3 half turns in 60 frames seen) |
| Shipyard 8 | 360 cannonball | 360 or 540 Rocket Air |
| Kona 7, London 4 | cannonball | Rocket Air; London's far plane 400 nearer (1884 of air is too wide at 285000 speed) |
| Kona 15 | triple flip | 360 flip (or a triple) |
| Kona 16 | 60FT | 40FT (bar and triggers 672 lower; the highest air seen is about 1260 over the coping, 60FT is 1574) |
Rocket Air is on Hawk's and Caballero's buttons only (as in THPS3goals), 360 flip on 16 of 20 skaters', nosegrab 16, melon 18: the briefing's line covers the rest.
**Vert here**: speed 322000 is the cap of a full speed stat ((stat + 390) x 45 / 280 x 4096), 283000 of a 4. Coping over 940 units of air at 260000 with an ollie.
**Trick flags** (TrickRecord::flags as the game sets them): flip 0x200, grind 0x800, manual 0x2000, lip 0x4000 (`trick_sets.cpp`), not as `trick_database.hpp` names them.
**Teleports** (0x12c, every mode, each player, the kart; 2026-12-25). `thps4::teleports()` (`thps4_hooks.hpp`) is set at every quick start's level select; the interpreter asks for the
trigger's owner, and `SkaterKit::handle_timer` (the kart: `KartPlay::frame`) does it. Before, only a career run had them; elsewhere the skater went on into the wall behind (College's
clock tower: 196 units). `doors_open`: outside the career 0xcd answers "got" on THPS4's levels (it read THPS2's goals of that row): London's two in the street (1114, 1116), Alcatraz's
cells, Shipyard's 857 are open there; in the career London's two still wait for goal 3. All 14 ridden: `teleports4.py`. THPS3 has none: only 0x98, back to a restart (Suburbia 1,
Canada 3, Downhill 3, Foundry 4, Los Angeles 2).
**Alcatraz's prison** is a separate block in the air over the bay (115 objects, z 20934 and up; all else 14873 at most), in plain sight with the fog pushed out. `level_set::far_room_hidden`:
`cull_objects_to_view` skips objects past z 18000 while the view's camera is short of it (each Split Screen view by its own camera; drawing only). No other THPS4 level has such a block.
**Rides that work** (career4.py; `trace` prints the skater, `hold:` a key under other steps; spin = numpad 7, 0x47): in the message of commit 281b648; helpers `pk.sh`, `v.sh`, `faces.py K X0,Z0,X1,Z1`, `rails.py K` in `thps4-career/`.

**F5's code.** `Career`: phases `kJudged`, `kStandings`; events `kBeaten`, `kLetter`, `kHeat`; `elsewhere(goals, pro)`, `taken(bits)`, `item(node)`, `items()`, `end_heat()`, `seed()`,
`pros_open()`; `complete()` gives row 27 by itself. **What F6 saves a level**: `got()` (rows bits 0..27, medals gold 28, silver 29, bronze 30) and `items()` (a bit an item, in
node order: 5 on San Francisco). `goals_got`, `medal_got`, `goal_points`, `pro_got` are free functions of those words. The host has them as `g.got[level]`, `g.taken[level]`,
and `elsewhere` is counted from `g.got` at the run's start; difficulty is still 0 everywhere. `Contest` (`thps4_contest.hpp`) is engine-free. `Hooks::page_shown` hides the score panel
under a contest's page. Medal pictures: `host_texts_display` draws the Arcade medals before a text with `.medal`, in a career run only.
`Goal::kind_off`: conditions taken off its gap's kind in the level's list at the run's first frame. `trg_gap_triggers` lists only triggers that open a gap: one with a single
opener has no closer to move (`moves`), so its opener is moved and `crossed`.
**0x12d** seen failing its goal on San Francisco 19 and Sewers 19; College 20 and Shipyard 20 too (F8). Alcatraz has none.
**A manual here** loses 0.66% of its speed a frame on the flat (46 units a frame from a push: 7000 units to a stop), and a crest or a ramp's top at 150000+ throws it into the air.
A push from standing tops out at 190000..194000 (about 1400 units a second).
**F5's stand-ins** (level row: the original -> here; each got headless through its own triggers but the ones marked)
| Row | THPS4 | Here |
|---|---|---|
| College 21 (Hawk) | The 900 across the roof gap | a 540, 720 or The 900 along the roof's quarterpipe (line 1100 nearer; the skater is held to the wall it left) |
| San Francisco 19 (Thomas) | one-foot nose manual, cone to cone | nose manual through the first cones and again through the last; ground and air between are free |
| San Francisco 20 (Campbell) | kickflip backflip to the other pier | 360 or 540 kickflip (or a kickflip special); the far line 800, 700 nearer, over the pier's edge |
| San Francisco 22 | 5 s to the fries | 12 s (8800 units; **not ridden whole**) |
| Alcatraz 21 (Mullen) | anti casper down the path | casper or nose manual over the first line and again over the last |
| Sewers 20 (Glifberg) | Christ Air to the pool | Christ Air or melon off the quarterpipe's end (the first line, 500 on, crossed) |
| Sewers 22 | 10 s for three wrenches | 40 s (**not ridden whole**) |
| Shipyard 19 (Steamer) | coffin grind on a bar | feeble or smith (or layback) |
| Kona 20 (Reynolds) | 900 hardflip late flip | 360, 540 or 720 hardflip, or the special |
| Kona 21 (Rowley) | 900 air casper flip | 360 or 540 varial heelflip, or half flip casper |
| London 21 (Muska) | handstand nosegrind, 5 s | nosegrind, 15 s (the wire was ridden; the 11000 units from the icon to it were not) |
**Rides that work for F5's**: in the message of F5's commit. Helpers in `thps4-career/`: `pro.sh K ROW STEPS`, `sg.sh` (San Francisco), `ship.sh`, `sew.sh`, `heat.sh K ROW S1 S2 S3`
(a contest by END HEAT), `faces2.py K X0,Z0,X1,Z1`, `objs.py K NODE..`, `rnear.py K X0,Z0,X1,Z1` (rails), `reg.sh` (THPS4 levels outside a career: only the random music line may differ).

**F6's code.** `src/hooks/kits/arcade_career4.hpp` (engine-free: `Progress`, prices, `for_sale`, `buy`, the texts, the file; test beside it: made-up tables, and every order of
buying on a real import with `OPENTONY_THPS4_GOALS=.../THPS4/goals4.bin`). File lines: skater, level 0..7, bought (place in the order), paid, goals (`got()`), items; unreadable lines are kept as
they are. Host side: `standalone_thps4.cpp` (`saved()`, `keep()`, `goal_page`, `thps4_career_state/text/buy`, `thps4_totals`, `thps4_level_goals`), called from
`standalone_options.cpp`, `standalone_challenge.cpp` (rows 32..39), `arcade_progress.hpp` (the game's PROGRESS). Page and purchase: `front_update_late.cpp`; page lists:
`arcade_lists.hpp` (`kCareerPages` 4, `kSpeedRunPages` 3). `OT_THPS4_GOT/ITEMS` are lent for the run and never saved.
**Probe**: `scripts/play/thps34/arcade_career4.py` (menus with keys, frames, a progress file to start from; steps in its docstring). Frame numbers lag polls: take wide `shots:N:STEP`.
**Stale before F6**: `qs/arcade_career.sh` (2 lines: $100,000, GET 5 FOR NY CITY) and `qs/arcade_flow.sh` (ladder 40000; it is 110000) expect texts from before ClassicCareer C3.

**F7's code.** `src/launcher/thps4_progress.hpp` (`Progress::load(goals4.bin, Saves)`, rows, totals; test in `launcher_core_test`) over the game's `arcade_career4.hpp`, whose `totals(goals, progress)`
now serves both PROGRESS pages. In `main.cpp`: `stats_thps4_goals`, `stats_thps4_career`, `level_completion`, `no_thps4_goals`. Facts: `docs/launcher/stats.md` "THPS4's own career".
Pictures: `IMPORTED=DIR CAREER4=FILE scripts/play/shots/launcher_page.sh STATS PAGE OUT.png`. A copy of the test install's old import: `build/play/thps34/oldimport`.
A THPS4 career run writes stats visits (mode career, level 32..39), so the level cards open.

**Goal by goal (F8)**: how each of the 196 was checked, in play, headless, through `sweep4.py` / `career4.py` (icon asked, button, started, got). None of the 189 is "only started" or "unit test only"; four of the seven 100% rows are unit test only.
How "got": **R** a scripted ride through the level's own triggers with the trick asked for (the skater is put at the run-up with a speed, then keys only); **S** the skater put on each
letter, item or tape; **W** the score word written, the goal's own check passes (three heats closed by END HEAT for a contest; HORSE's five targets); **A** given by itself.
| Level | R | S | W | A (100%) |
|---|---|---|---|---|
| College | 4 5 8 9 10 17 21 | 1 2 3 12 13 26 | 0 6 7 11 14 15 16 18 19 20 22 23 24 25 | 27 |
| San Francisco | 4 7 8 9 19 20 | 1 2 3 11 12 16 22 26 | 0 5 6 10 13 14 15 17 18 21 23 24 25 | 27 |
| Alcatraz | 3 4 8 9 10 15 20 21 | 1 2 5 12 13 26 | 0 6 7 11 14 16 17 18 19 22 23 24 25 | 27 |
| Sewers | 3 4 5 8 9 15 20 | 1 2 11 12 22 26 | 0 6 7 10 13 14 16 17 18 19 21 23 24 25 | 27 |
| Shipyard | 3 5 8 9 14 19 | 1 2 4 11 12 22 26 | 0 6 7 10 13 15 16 17 18 20 21 23 24 25 | 27 |
| Kona | 3 4 7 8 9 15 16 20 21 | 1 2 11 12 26 | 0 5 6 10 13 14 17 18 19 22 23 24 25 | 27 |
| London | 4 6 9 15 17 20 21 | 1 2 3 5 11 12 26 | 0 7 8 10 13 14 16 18 19 22 23 24 25 | 27 |
50 R, 45 S, 94 W, 7 A (3 seen). Not all in one run a level: some rows by `--only` or alone. 27 came by itself in one whole run on the Sewers and Shipyard (F5: College with its last item); elsewhere its parts
