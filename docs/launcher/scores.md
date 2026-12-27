# THPSource2 launcher: Scores

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## Scores

Plan: `plans/Complete/Enhancements/highscores[complete].md` (plans folder). The game keeps its score tables in the save image, so without a loaded save they are lost. The score file
keeps every finished run instead, with no save: `<install>\Saves\highscores.tsv`, UTF-8, tab separated, one line a run, appended by the game the moment a run
ends and never rewritten. The format, the writer and the reader are one header, `src/launcher/scores.hpp` (standard library only: the launcher and the game's DLL
include it):

    # THPSource2 scores v1
    date	mode	level	level_name	skater	skater_name	initials	score	time_ms	judged	medal	tricks
    2026-11-15 21:04:33	single	12	Warehouse	0	Tony Hawk	AFC	48210
    2026-11-20 18:02:10	speedrun	0	Hangar	0	Tony Hawk	AFC	912400	245320
    2026-11-20 18:20:41	competition	3	New York City	0	Tony Hawk	AFC	151230		1786	gold
    2026-12-01 20:11:05	combo	12	Warehouse	0	Tony Hawk	AFC	24560				7

**v2 (plans thps1.md T3):** a 14th column `set`, `thps1` for a run on one of THPS1's nine levels (`level` then its row 0..8: Warehouse, School, Mall, Skatepark Chicago, Downtown, Downhill Jam, Burnside, Streets, Roswell), written only on those lines (empty columns up to it); empty or missing is THPS2. In memory (`scores.hpp`) a THPS1 run's level is 14 + its row (`kThps1First`, `level_label` "Warehouse (THPS1)"), so boards, lists and the stats file (which writes 14..22 as they are) keep one number a level. A THPS2 line on level 10, 11 or 12 (Downhill Jam, Skatepark Chicago, Warehouse), in any mode, reads as THPS1's level (`as_thps1`; the person 2026-12-13: THPS2 only carried them in its tables), and `make_record` writes a run on those rows as THPS1's; the Leaderboard does not list 10..12 (`thps2_copy`). Older names in a file (Skate Park, Vans Skatepark, Chicago Skate Park) read as Skatepark Chicago. A file whose column line lacks `set` gets the column line again before its first THPS1 run. The Leaderboard's level list gives every level a consistent game suffix, for example "Warehouse (THPS1)" or "NY City (THPS2)", in the order THPS1, THPS2, THPS3, THPS4 under a small heading a game (2026-12-24).

**The `rules` column (plans PSXAssets.md A7):** a 15th, last on the column line: `thps1`, `thps3` or `thps4` for a run played with those moves (`docs/MOVES.md`), written only on those lines; empty or missing is THPS2's. Imported tricks alone never tag a run. A new best, a placing and TO BEAT count runs of the same moves only (`with_rules`, `new_bests`). The game's boards show the moves chosen now, the launcher's Leaderboard opens on All movesets (every run ranked together, a Moves column says whose; `board_rules` none) and has a list for one game's alone, always there with every choice whatever runs there are (`moves_offered`: THPS1, THPS2, THPS3, THPS4; one with no runs says so; 2026-12-25). An older build passes the column by (it shows a tagged run among the rest). A file without it gets the new column line before the next line written.

**The `stats` column (2026-12-26):** a 16th: `zero` for a run ridden with every stat at 0 and no deck bonus (the trophies, `docs/launcher/trophies.md`), written only on those lines; no board goes by it.

`date` is local time; `mode` is `career`, `single`, `speedrun` (a Goals Speed Run to every goal but the 100% one), `speedrun_cash` (one to 100%),
`competition` or `combo`; `level` 0 to 12, 13 for a park editor level ("Custom park"); `skater` is the game's character number; 20 on are the discs' skaters (docs/PSX_ASSETS.md "New skaters"); `initials` keep their spaces. A speed run's
`time_ms` is its game time and its `score` the trick score when it ended; a competition's `judged` is the judges' total in tenths (178.6), `medal` gold, silver,
bronze or none, and `score` its better counted heat. A speed run's `splits` (ArcadeMode.md A7) are each goal's run time as it was got, `goal:ms;...` in the order got (goal 0..9); a line with
splits writes an empty `tricks` first. In Arcade a finished run is held (`Recorder::set_hold`) until its results screen closes, then written with the initials
chosen there; a held run is written with its starting letters if the next run ends or the game closes. A combo's `score` is the points of a visit's biggest combo and `tricks` how many tricks it had (a line
without the count still reads, shown "-"). Career and single lines stop at `score`. The column line is read by name, so later versions can add columns
(unknown ones are passed by); a file whose column line has not the last four gets the column line again before its first speed run, competition or combo. A line that
cannot be read (another mode, a level or score that is not a number in range, too few columns, a speed run without its time, a competition without its total) is
skipped and counted; `#` lines are comments. The file is the player's: they may edit or delete it. The memory card's scan of `*.SAV` passes it by.

**What is recorded** (`src/hooks/kits/score_recorder.hpp`, fed by `standalone_scores.cpp`). `FrontScreens::switch_on_end_level` (`0x0044e0f0`) calls a host hook
(`runtime/score_hooks.hpp`, null unless `OT_SCORES_FILE` is set) after it has entered a run of game mode 1 (a career level that is not a contest) or 3 (a single
session) in the level's table of eight: the timer running out, End Run, a quick start's run too. A line is written when the run had one player, a score above 0
(player `+0x16c` at the call, the number the table got), and no cheat on at any poll in a level (status 0 or 1) since the previous run ended: `cheats_stop_scores()`
(`standalone_cheats.cpp`; the table and the rule: `runtime/cheats.hpp`), the list `0x0056a374`, the pause codes' own words and the one-time codes used in the visit. Stud, All stats up to 10, No blood and the skater unlocks are allowed. A second end with
no play between is ignored (one run, one line). Arcade's Competition ladder (2026-12-18, retired 2026-12-22) moved the
`competition` rows from before it to `Saves\highscores_competition_before_ladder.tsv` at its first run; nothing moves rows any more, and the ladder's own rows stay on the boards. Free skate, contests (their judged result is a competition line instead), two players, the horse game and replays are never recorded here. `run.txt` says why a run was not.
The quick start's speed runs and competitions, and the career's own competitions, are written by the kit itself when they finish (`Recorder::session`, with the
remembered initials: there is no entry screen), and a speed run's own career run ends are not.
**Combos** come from the stats collector (`stats_collector.hpp`, "Stats" below): when a visit to a level closes (the level left, a Retry, the program ending),
its biggest combo (the skater's best line, `+0x178` points, `+0x176` tricks) is written as one `combo` line with the remembered initials (`Recorder::combo`, through
`scores_combo` in `standalone_scores.cpp`), in any mode the collector counts (career, free skate, single session, the quick start's speed runs and competitions
in those modes), unless a cheat was on at any poll of the visit. A checkpoint writes none, so one visit gives one line however long it is.

**Initials.** A run that placed is held until the entry screen's accept (status `0x2e`, a second hook before the place `0x0052bf34` is reset), so the line has the
letters the player chose. If the entry is left another way (the place reset without an accept, the next run ending, the program ending: the window closed, Quit,
the game's exit, `ExitProcess` through the DLL's exit list) the run is written with the letters it started from. A crash loses at most that one held run.

**The game's own tables** (`OT_SCORES_IN_GAME`). The file is read once at the first poll; each table keeps its 16 best runs (and this session's as they are written).
At every poll with no entry going on (the place -1, the status not `0x2e`, no run held), each table already set up (any score not 0) becomes the best eight of its
own rows and the file's runs for that level (career and single together, as the game keeps one table a level; never a speed run or a competition), table rows first on a tie; a run already in the table (the
same letters, skater and score: the game's own insert, or a save that holds it) is not put in twice. So the boot's reset, a new career and a loaded save all get the
file's runs back at the next poll, with no hook on them. Only bytes that differ are written; no game function is called and the random number generator is not
touched. A run whose skater number is not 0..19 or whose score is above `0x70000000` is left out; letters other than A to Z become spaces. Side effects: a career
saved now keeps the merged tables in its `.SAV` (loading it later matches them, nothing doubles); a run must beat the merged table to reach the entry screen, so
fewer runs do than against the game's random default names; those names stay below the player's runs until pushed out.

**The Contests board** ("Competitions" until 2026-12-23): the nine contest levels (`stats.hpp kContestLevels`) and THPS4's seven (32..38, `is_board_contest`: career goals of type 15, one on every level but Little Big World; `standalone_thps4.cpp record_contest` writes a `competition` line when the third heat is judged, at once in Arcade too (`Recorder::contest`), every time one is skated; a THPS4 level has no Highest combo, its visit being the whole free roam; completion, medal counts and trophies take THPS4's medals from `arcade_career4.tsv` only, so contests before 2026-12-24 have a medal and no line); `load_scores` drops the `competition` runs on any other level (the file keeps them).
Over its table three tiles (`contest_tiles`, `stats.hpp contest_bests`), for all contests or the chosen one, with the moves shown: Highest total, Highest heat (the runs' `score`: the better of the two
heats that count; the dropped heat is not in the file, so a higher one the judges placed last is missed) and Highest combo, from `stats.tsv` (`best_combo` of `career` visits on a contest level: a `combo`
line has no mode, and a `single` visit there can be a plain session). `--page contests`, `contests-level-N`.

**The Leaderboard page** (`app/main.cpp` `scores_page`, `View::Scores`; the header's gold "Leaderboard" button or `--page scores`) reads the file when it first opens and again when
the game returns, and always opens on All. Five boards (tabs; LB/RB): Scores (career levels and single sessions together, by trick score; the mode is not shown), Speed Runs
(by time, the fastest first; `speedrun_cash` rows only since ArcadeMode.md A5: the old `speedrun` rows stay in the file, unshown), Contests (by the judges' total, then the trick score; the
medal and the best heat shown; career contests and quick starts together) and Combos (each visit's biggest combo, by points, with its trick count). A speed run's open-ended score, a competition's one-minute heats and a combo are not on Scores.
The fifth, Gap Attack (`gaps` lines: Arcade's mode, ARCADE_MODE.md "GAP ATTACK"), ranks the points of the different gaps (each its own, once), then their count, then the sooner last gap (columns Points, Gaps and Last gap; the count is the line's `tricks`);
All shows each level's best. `--page gaps`.
Redesigned 2026-12-20 (the person: the old "This session" text lines read as a jumble): under the tabs, `scores_banner` is one gold card in the Last run card's look, shown only while the
session that just ended holds a new best (`new_bests`): "NEW BEST 32,072 Best combo · Burnside (THPS1)", the board in view's first new best else the button's, and "+N more placed this session"
at the right when it fits; a click opens that run's board and level. There is no per-run session list (the home page's Last run card is that). Below, `scores_levels` is the level list at the left:
All levels, THPS2's levels (rows 0..9) and THPS1's nine, no headings (the person, 2026-12-20); on Speed Runs only the levels with goals (`board_speed_run_level`). Never the custom park: `load_scores` drops its runs (the file keeps them), so they are on no board, card or dot (any park can be built for a record). Each row with its best on the board at the right (dim
rows have none), an orange dot on a level whose table got a placing run this session, the chosen one lit with an orange strip; keyboard or controller focus moving onto a row shows that level
(`board_nav_level`, `io.NavVisible`). A window too narrow for a 620 px table drops the list's values. At the right, `scores_table`: the level's name (with its game) and its run count, then the
table: #, Level (All only, the name without its game), Player (initials, then the skater dim), the board's columns, When (`sc::short_date`: "Today 13:10", "Yesterday 21:04", "Dec 15", older
"2025-11-03"; the whole date in the tooltip). Places 1 to 3 are gold, silver and bronze; a run from the session that just ended gets a faint orange row and a NEW pill. All shows, on Scores and
Combos, the top 20 runs whatever the level; on Speed Runs and Contests each level's best, best first (times and placings don't compare across levels); a click on a row opens that level.
A level shows its top 20 (`kBoardRows`; the file keeps every run, so a run's place, "#12 of 40", is still counted on all of them). Esc or B on a level goes back to All, on All home.
`--page scores-level-N` (`combos-level-N`) opens board level N's table, for screenshots. There is no delete: the file (`Saves\highscores.tsv`) is plain text. The initials are on the home page's Player rows.