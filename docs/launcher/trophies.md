# Trophies

198 trophies in five sets (Skater, THPS1, THPS2, THPS3, THPS4), each set with a platinum of its own. The launcher's Trophies page shows them; the game earns them live, with a card
and a chime. Plan: `plans\trophies.md` (the person's plans folder: the lists as tables, why each number is what it is). What holds everywhere:

- **One table, one evaluator**, `src/launcher/trophies.hpp`, for the launcher and the game: no trophy logic in `main.cpp` or in the video DLL.
- **Trophies change nothing in play**: the game's memory is read, never written; nothing in `src/runtime/` knows of them. `OT_TROPHIES` unset (every gate and scenario): nothing read, started or drawn.
- **Nothing of the THPS3 or THPS4 discs in the source**: a gap is held by id and its name (`{gap}`) comes from the player's `gaps.bin`, a goal by its row, the words are our own.

## The table (`trophy_table.hpp`)

`kRows`: id, `Set`, `Grade`, name, words, `Emblem`, `Rule`. A trophy is its place in `kRows` (`find(id)`); the order is the page's "The list". A `Rule` is data: a `Kind` (what is counted), a target, the levels as
bits, a skater or a range of them, a number (a goal, a gap id, an hour), a `Stat`, up to three names. The `rules::` functions make them (`best(Stat::HighestAir, ...)`, `goal(level, row)`). Words may hold `{gap}`,
`{cannonball}` (the trick, or its stand-in without the disc's tricks) and `{50 m}` / `{42.195 km}` (in the player's units, feet and miles rounded down).

**To add or change one:**

1. A row in `kRows` with a new id. **An id is for ever**: the player's log names it. A name, words, number or place may change; an id never does, and a dropped one is not used again (dropped 2026-12-24, too easy: `sk.everything_bagel`, `sk.steady_hands`, `sk.hang_time`; 2026-12-25: `sk.dropping_in`).
2. A fact nothing records yet: a `Stat` with its key in `stats.tsv` (`docs/launcher/stats.md`; `kLineKeys` for the most in one line), written by `Collector::fill`. A new `Kind`: `World::apply`, and `missing` if it asks for several things.
3. Show that it can be earned: `scripts/play/qs/trophy_kinds.py`, or a record there is. A gap must open to a THPS2 skater; no platinum hangs on a doubtful one.
4. `test_trophies` in `launcher_core_test.cpp` (the counts a set and grade, every gap name known, each rule by the files and as the visit in play).

A new game is a new `Set`; it must not change the count of one already there.

## The rules (`trophy_world.hpp`)

`World` holds the totals; an event is a `Facts` (`World::facts(visit)`, `World::facts(record)` of the score file, `career_facts`, `career4_facts`), put in by `add`. `with(trophy, facts)` lays one event over the World
unchanged: the visit in play. Never `add` a visit still open: sums would count twice.

- **What counts:** single player visits, any game's moves, any skater where the rule names none. Not the custom park, replays, demos or Split Screen.
- **Cheats:** a visit with a cheat on counts for nothing from the moment it is on; what was earned before in that visit stays. Max stats is no cheat (the rule: `runtime/cheats.hpp` `stops_scores`). The saves do not know about cheats, so `build_world` takes a goal
  out of `arcade_career.tsv` or a `*.SAV` when `stats.tsv` shows that skater got it on that level in a cheat visit and in no clean one. A career file marked `# cheats checked`
  is trusted whole: Arcade keeps nothing got with a cheat on since 2026-12-24 (docs/ARCADE_MODE.md "Cheats"). Left open: with `stats.tsv` deleted a `*.SAV`'s cheated goal counts again, and a gap a `*.SAV` holds from a cheat visit counts.
  A career finished by a cheat, or with All gaps, is told by the save itself (`finished_by_cheat`, `gaps_by_cheat` in career_saves.hpp: every cash word, every gap word full, which play cannot do): that skater's goals, medals and cash, or the gaps, are left out, those earned before the cheat too unless `stats.tsv` has them.
- **An imported set is there** only with its gaps and its goals (`Import::there`: `gaps.bin` with `goals.bin`, or `goals4.bin`). Otherwise nothing mentions it; its log lines stay.
- **THPS4:** gap ids below 1000 (the goals' own) and `0x1000` kinds (spine transfers) are not counted (`stats::counted_gap_level`). HORSE and contests go by the goal's type, not its row; a pro's own goal has `skater >= 0`.

- **One moveset** (`Rule::moves`, `with_moves(game, rule)`; 2026-12-26): only what a visit or a run did with that game's moves (`rules` in both files; none: THPS2's). A career file does not say, so its goals count for
  no moveset; a speed run's do, through its visit's `goal` records (`Career::give_goal` sets the word for a speed run too, THPS1's "100% Goals" with the fifth goal). Moves changed within a visit: `rules` 9, nobody's.
  THPS4 has no speed run: a goal a skater has counts for the moves it was first got with. `EachMoves`: a combo with each of the four.
- **Zero stats** (`Rule::zero_stats`): `zero_stats=1` in `stats.tsv`, `zero` in the score file's 16th column `stats`. The collector reads what the skater rides (`zero_stats_now`: the record's ten stat bytes, the skater's
  ten bonus shorts +0x29f8 from the best owned deck, the override word) at every poll; one that is above 0 ends it for the visit. A full special meter's bonus is left out. A career file's medals and goals do not count.
  The launcher: Settings > Player > Stats at 0, Deck bonus off (`trophy_board.hpp how_to` says it under an opened row).
- What such a rule needs of the totals is kept apart in `World` (`goals_[book(rule)]`, `gaps_[1]`).

## The log (`Saves\trophies.tsv`)

UTF-8, tab separated, append only: id, date, `play` or `past`, level, skater (`# THPSource2 trophies v1` first). Date, level and skater can be empty (a save has no date). The first line of an id wins; a line that does not
read, or an unknown id, is passed over and kept. **Earned stays earned**, whatever the records or the table say later. `reconcile(world, log)` gives what the files prove and the log lacks, as `past`, then the platinums
those complete; the launcher does it in `load_trophies` (at the start, before and after the game, after an import, when the page opens), the game once at its start.

## In the game (`src/hooks/kits/`)

- `trophy_watch.hpp` (portable): `load` and `Watch`. Checked when the collector's `happened()` changes and once a second of skating (0.001 to 0.007 ms), when a visit closes, and at each line of the score file. So a gap,
  goal or combo counts the moment it lands; a run's score, a speed run and a contest medal when the score file has them (after the initials; in Arcade when the results are left). Entries are dated to the moment earned.
- `standalone_trophies.cpp`: a worker thread reads the files at the start and writes the log's lines; the queue for the card; run.txt (`trophies: earned ID (Name, Grade)`). Fed by the collector: needs `OT_STATS_FILE`.
  Its queue has no lock: the present is on the thread that polls the input (checked at each hand-over).
- **The card**: `standalone_trophy_card.cpp` in the video DLL, which has the trophies from the runtime DLL's `ot_standalone_trophy_*` exports (the DLLs share no variables). `trophy_cards.hpp` says which is next and
  where it is: slide 0.25 s, hold 4 s, wall-clock; two in a row have a card each, what waits then has one together. `trophy_card_picture.hpp` draws it on a worker thread, uploaded once, and it goes over the
  finished window (`docs/HAL.md`, "A picture over the window"): never in F8's files. Held back in a load, a movie and a black screen.
- **Its look (2026-12-25, THPS2 of 2000):** a square see-through panel, the grade's cup at 26 x 26 pixels without its emblem (`low_cup`; the page's `trophy_art.hpp` is not touched), a name too long for a line on two.
  The letters are NEW GAP!'s (`trophy_card_font.hpp`): INGAME1.FNT from PANEL.PRE, else the loose file, handed over by `ot_standalone_trophy_font` when the first trophy waits; each glyph's `<key>.png`
  from the texture pack's folders (Vector fonts, Upscaled textures) in its place; `OT_HUD_FILTER=sharp` keeps whole texels. No such file: the game's messages say it (`message_in_play`).
- **The cheats' banner** (`OT_CHEAT_BANNER=1`, every launch; 2026-12-27) is a card of the same queue, after the trophies waiting, with no cup and no chime: `cheat_banner.hpp` (when, the words), `standalone_cheats.cpp`
  (`ot_standalone_cheat_banner_*`). It comes with the trophy cards switched off too, not with `OT_HIDE_HUD`. `scripts/play/qs/cheats.py`.
- **The chime**: `trophy_chime.hpp`, made at the start, played by `audio_chime` as a host's sound at the game's effects volume: no voice of the game's is cut.
- Settings: `docs/launcher/settings.md` ("Trophies earned in play", "Trophy card and chime", "Trophies looked at").

## The page (`app/trophies_page.cpp`, `core/trophy_board.hpp`)

`Board` has what is shown without the drawing: counts, rows by filter and order, nearly there, new since `[Launcher] TrophiesSeen`; `how_far` and `to_go` the words. `TrophiesPage` draws; its look and its links come from
`App::trophies_look()`. Left: the sets with a ring each. Right: the platinum, "Nearly there" (up to three, at least half done), filter and sort, the rows; a row opens on when it was earned or what is still to go, with
ways to Progress and the Leaderboard. LB and RB change the set. The past play's card is there on the first opening after it was credited. The header's button and its gold dot: `docs/launcher/home.md`; the Last run card's
line is `trophies_line` in `main.cpp`.

**Focus between two child windows** (Dear ImGui 1.92): `SetKeyboardFocusHere` is cancelled when the item that has the focus is drawn later in the same frame in another child, so the right side is drawn with
`ImGuiItemFlags_NoNav` for that frame. An `InvisibleButton` needs `ImGuiButtonFlags_EnableNav` to be reached by keys.

**The cups** (`trophy_art.hpp`): drawn in code, pure functions, any thread. Ask for the exact pixel size; below about 28 px pass `std::nullopt` for the emblem. Nothing is cached in it: the page's `CupTextures` keeps them.

## Checking

| What | With |
|---|---|
| The table, rules, log, page logic | ctest `opentony_launcher_core_test` |
| Earning, the card's order and picture, the art | ctest `opentony_trophy_watch_test`, `opentony_trophy_card_test` (`--sounds DIR` writes the chimes, `--cards FNT DIR` cards of each kind as PPMs, no game needed), `opentony_trophy_art_test` |
| Earned live, logged once | `scripts/play/qs/trophies.py` (~90 s) |
| One of each kind of rule, THPS3 and THPS4 too | `scripts/play/qs/trophy_kinds.py [CASE...] [--import DIR]` (~12 min for all) |
| The card over the game | `scripts/play/qs/trophy_card.py NAME IDS [WxH]` (~25 s) |
| The page | `scripts/play/shots/launcher_page.sh` with `trophies`, `trophies-thps4`, `trophies-open-ID`; `TROPHIES=`, `SCORES=`, `INI=`, `IMPORTED=` |
| The cups | `scripts/play/shots/trophy_sheet.sh` |

Tests' variables: `OT_TROPHY_PREVIEW=POLL[:id,...]` (shown, not logged), `OT_TROPHY_FONT=none` (as if the font file were not there: the messages), `OT_TROPHY_SHOTS=DIR` (the window with each card). The card's clock is the wall's and the polls are
not: `OT_PACING=lockstep` for a card at a given poll. The chimes are in `OT_AUDIO_TAP`.
