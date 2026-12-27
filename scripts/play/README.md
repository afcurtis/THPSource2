# scripts/play: the helper scripts of the working loop

Headless runs, pictures, replays, fuzzing, timing, Wine housekeeping, and the probes, captures and diffs used to port a retail function,
in one folder per topic. `docs/WORKING.md` and its sections name them; this file is the index.

- **Run from the repository root:** `.tools/venv/bin/python scripts/play/qs/run.py ...`, `bash scripts/play/shots/hours.sh ...`.
- **Outputs go in `build/play/<topic>/`** (logs, runs, pictures, dumps); each script makes its folder when it runs.
- **A new helper you will use again** goes in the folder of its topic, with a line below. A one-off probe may sit in `build/play/<topic>/`
  (untracked), but a file that a doc, a code comment, a fixture or another script names must be tracked here: `build/` gets cleaned, and
  2026-12-09 found a dozen named helpers gone. `tests/test_repo_paths.py` fails on a named `scripts/`, `re/` or `tests/` path that does not
  exist and on any `build/<code with a digit>/` folder.
- **Old paths:** until 2026-12-09 the scripts sat in folders named after milestone codes, and docs named scratch files under
  `build/<milestone code>/`; that day the scripts were sorted into these topics, the one-offs of finished milestones were deleted, and every
  reference was rewritten (a scratch file nobody kept is named with "lost"). For an old path in a note, `git log --diff-filter=RD --stat --
  scripts/play` shows where a script went or the commit that deleted it; `git show <that commit>^:<old path>` brings a deleted one back.
- **Recovering an untracked file:** Claude transcripts (`~/.claude/projects/*/*.jsonl` and `/mnt/c/Users/<user>/.claude/projects/*/`, about 30
  days kept) hold every Write/Edit and heredoc, and the output of every `cat`. 2026-12-09 rebuilt `capture/run_gdb_level.py` and
  `capture/capfn.sh` from them; replaying them in order is a short script.
- **Rewritten:** `capture/trg_trace.py` (2026-12-09, from `capture/traffic_update_trace.py`): replays clean against the TRG fixtures but is not
  byte-identical to them (real-time frame steps; what differs: `scripts/make_trg_interpreter_fixture.py` docstring).
- **Still lost:** a menu's
  picture at any aspect (boot with SDL video under xvfb, Enter at polls 500 and 600), the camera ride and capture-diff tools, the HUD build
  script of Phase 4.10, Phase 4's `p410*`/`p411*` probes and the Phase 4.4 to 4.7 trace probes the `scripts/make_*_fixture.py` docstrings name.

## qs/: headless quick starts and career

| Script | Does |
|---|---|
| `qs/run.py NAME LEVEL MODE DELIVERIES [poll:key:hold ...] [VAR=value ...]` | a headless quick start of the **x86-64** standalone (what players run; `OT_ARCH=32` for the 32-bit one) with keys by poll: `build/play/qs/NAME/run.txt`. For a plain "does it run with this option on", `tony release smoke --env OT_X=1` plays the installed 64-bit release |
| `qs/shots.py NAME LEVEL MODE DELIVERIES SHOTS [poll:key:hold ...]` | the same with chosen frames as PNG (xvfb, SDL video); a key may be a DirectInput code (`0x48`: numpad 8, the menus' Back). Frames trail polls by 50 to 100 |
| `qs/career.py NAME DELIVERIES SCORE KEYS` | PLAY's career headless through the real menus (levels unlocked); `ENTERS=4` and `right,right` start Marseille's career contest |
| `qs/gap_save.py NAME [OLD.SAV]` | PLAY's career headless on School II and the Hangar, the skater put through a few gaps' places, Save Career: the gaps completed by name, the "new gap" lines and the save's gap words (how `career_saves.hpp`'s gap order was checked); OLD.SAV: a save in the folder from the start |
| `qs/cheats.py [CASE ...]` | the cheats (plans Cheats.md): pause codes typed headless in Classic (10x points, Stud) and in Arcade, cheats poked into Arcade, no cheat; checks the banner, its picture and whether the run is recorded; ~30 s a case |
| `qs/launcher_cheats.py CASE ...` | the launcher's cheats in the game and what a career save keeps (plans Cheats.md M3): `OT_CHEATS`, `OT_UNLOCK=cheats`, saves over and loaded, prints each save's 17 cheats; ~40 s a case |
| `qs/cheats_menu.py CASE ...` | the game's own Cheats menu (plans Cheats.md M2) through the real menus: every row on and off, the one-time ones with No and Yes, all 17 earned, a level with several on, a save and its load, Secret names; pictures (sheet.png) and the cheats' words; ~45 s a case |
| `qs/cheats_rest.py [CASE ...]` | cheats where the three above do not go (docs/CHEATS.md): hidden skaters and levels, a save loaded by hand, codes over the launcher's, looks, the makers' code, a one-time code in a run, the banner with F8 and a trophy card, Horse, Split Screen, Arcade CAREER; four side by side, ~1 min each |
| `qs/trophies.py [NAME]` | trophies earned headless on Hangar quick starts: a level and a 33,800 point line, not again in a second start, a speed run, a run written as the game closes, a cheat, the preview; the log checked (~90 s) |
| `qs/trophy_kinds.py [CASE ...] [--import DIR]` | one trophy of each kind of rule earned live on made-up saves that lack one last deed: tricks, days, levels, the set's platinum, Arcade CAREER's goals and the three games' contests, a run held on Arcade's results, gaps (four in a combo, a THPS1 level's last, a THPS3 one), THPS4 goals, speed runs, a career with one moveset, zero stats; ~16 min, a case about one (`build/play/qs/trophy-kinds/`) |
| `qs/trophy_card.py NAME IDS [WIDTHxHEIGHT] [poll:key:hold ...] [VAR=value ...]` | the trophy card over a Hangar session, any trophies by id: the window with each card on its way in and in its place (`card_<n>*.png`), the chime lines (~25 s) |
| `qs/level_select.sh NAME [LEVEL] [VAR=value ...]` | a waiting single session through End Run to the end menu's Level Select and the same level: the rules screen after a level select, held (16:9, sunset) |
| `qs/arcade_flow.sh [NAME]` | Arcade Mode (`OT_ARCADE=1`) headless: the skater held still under the menu, a mode change, the Arcade pause and end menus, the end menu's CHANGE LEVEL (home in the mode's list on the level played) and its Back, QUIT (home on CAREER) to a speed run; checks each step's log line and that the left runs wrote no score (~4 min) |
| `qs/arcade_wait.py [CASE ...]` | Arcade's runs wait for PLAY on their loading screens (each mode, a contest, THPS3's and THPS4's pages, the kart), Retry does not; frames of the screens (~45 s a case) |
| `qs/arcade_results.sh [NAME]` | Arcade's results screen (A6) headless: a speed run on New York with `OT_SPEED_RUN_TEST`, the results (status 0x44) with the initials entry, Up and Enter, the run written with the letters chosen, the end menu (~3 min) |
| `qs/arcade_gaps.sh [NAME]` | Arcade's GAP ATTACK headless with `OT_GAP_TEST=14`: menu, run, count, results with the entry, the gaps page (status 0x48), the score lines, RETRY from 0, TO BEAT, no points in the stats (~5 min) |
| `qs/gap_landed.py` | GAP ATTACK on School II, a gap really landed (the count goes up) and one bailed (it does not), and one in Split Screen's Gap Hunt on THPS1's School and THPS3's Skater Island, the skater put through its two boxes by pokes (~1.5 min) |
| `qs/arcade_boards.sh [NAME [VAR=value ...]]` | Arcade's in-game PROGRESS headless: its own score folder (a seeded career, THPS4's too), the page on Tony Hawk, Right and Left through the skaters, Back to the main menu; frames of the page (~70 s) |
| `qs/arcade_two_careers.sh [NAME [SAVES]]` | Arcade's career takes nothing from Classic Mode's: a made `.SAV` beside a copy of SAVES' files, CAREER's page and PROGRESS on seven skaters, the `.SAV` unchanged (~1 min) |
| `qs/arcade_career.sh [NAME]` | Arcade's CAREER (A11) headless: a run on The Hangar given five goals (`OT_CAREER_TEST`), the goals screen and the silent write, `arcade_career.tsv`; a second run reads it and plays School II (~6 min) |
| `qs/career_contests.py [thps2\|thps1\|thps3 ...] [SCORE] [--imported DIR]` | Arcade CAREER's contests (ClassicCareer.md C3): a seeded `arcade_career.tsv` with the game's first contest just open, CAREER, the game's page, the contest played (OT_COMPETITION_TEST, default 60000: gold), the lines, the medal and purse kept, the level it opens, the results lines, the file; THPS3 needs an import with the contests' judges (default `build/play/c3/imported`: `launcher_core_test` with `OPENTONY_PS1_KEEP`); `build/play/qs/career-contest-GAME/` |
| `qs/arcade_settings.sh [NAME]` | Arcade's Settings (A4) headless with a scratch `THPSource2.ini`: each row stepped (skater, style, time, weather; the launcher's deck, trucks and moves ridden and left alone), APPLY writes the file (other lines kept) and reloads the home on the new deck, NY free skate picked from it (~2 min) |
| `qs/arcade_stats.sh [NAME]` | Arcade's stats headless: a scratch `THPSource2.ini` with Tony's stats 0..9 and his deck bonus off; checks the log's stats line and a 0 deck bonus (~1 min) |
| `qs/deck_names.py [OUT.hpp]` | the deck names Arcade's DECK row shows (`src/launcher/thpsource2/core/deck_names_generated.hpp`) from the exe's deck records |
| `qs/career_cash.py [OUT.hpp]` | Arcade CAREER's cash table (`src/hooks/kits/arcade_career_cash_generated.hpp`): each career level's goal cash and cash pickups; rerun when goal cash or a level's TRG changes |
| `qs/levels_spin.py [LEVEL ...]` | the standalone alone on levels, 64 idle frames each: frames recorded and the stop, one line a level |
| `qs/arcade_kart.py [NAME] [--wide] [VAR=value ...]` | the golf cart from Arcade's own menus: SETTINGS > RIDE KART > a paint > APPLY, FREE SKATE > School II, a drive, END RUN, QUIT, back to a skater; checks the log, the file's keys and that scores, stats and career files stay as they were; `build/play/qs/NAME/sheet.png` (~2 min) |
| `qs/kart_hit.py [taxi\|school] [--shots]` | traffic into the standing golf cart: New York's taxi, School II's own cart; how high, how far, over or not, and the drive after; `build/play/qs/kart-hit-CASE/` (~40 s) |
| `qs/movers.py LEVEL RATE ... [--set thps1\|thps3\|thps4] [--all] [--from RUN.txt]` | how evenly traffic (--all: platforms, power-ups too) is drawn at a frame rate: speed, steps a frame, frames that repeat or double, the same of its turn; --from reads a realtime run of the Windows rig (`OT_MOVER_TRACE=N`); ~15 s a run |
| `qs/kart.py NAME LEVEL POLLS [poll:control:value ...] [--shots F,F] [--every N] [VAR=value ...]` | the golf cart (`OT_RIDE=kart`) driven headless by a scripted pad (gas, brake, steer, pitch, hand, boost, hop, reset, select (the view), start (pause), lookx and looky the right stick; a key by its DirectInput code): its `ride:` lines (place, speed, axes, wheels down, line queries, microseconds) and frames as PNG; `OT_RIDE_TRACE=-1` prints only the cost of a frame, averaged; `OT_RIDE_TRACE=2` adds where each frame draws it, the light on it and School II's own cart; `OT_KART_PAINT=red`, `OT_RIDE_AT=x,y,z,degrees` start it elsewhere |
| `qs/kart_sweep.py [SET:ROW ...] [--minutes 3] [--seed 1] [--jobs 4]` | the golf cart driven by random and wall-seeking input over every THPS1 to 4 level (3 and 4 from a launcher import): a line a level with the stop, rescues, rightings, longest fall, longest stay in one place although it tried to leave |
| `qs/lip_walls.py FILE.PSX [...]` | the invisible walls over a level's lips that the golf cart passes and the ones that hold, from the level file alone |
| `qs/first_person.py NAME LEVEL [--shots FIRST:LAST:STEP] [--columns N] STEP ... [VAR=value ...]` | the First person view headless, the steps of `moves/moves.py`: `build/play/qs/fp-NAME/sheet.png` (~30 s); `OT_CAMERA=1`..`5` for the other views |
| `qs/kart_view.py [PAINT ... \| all] [--steer RADIANS] [--head]` | (`--head`: the driver's head close up) the made golf cart's model file without the game: one paint from six sides, or the paints side by side; holes and faces turned the wrong way show |

## shots/: pictures

| Script | Does |
|---|---|
| `shots/level.py TAG LEVEL FRAMES SHOTS [VAR=value ...]` | a level rendered headless (SDL GL under Wine + Xvfb), chosen frames as PNG; `shots/crop.py` crops of them |
| `shots/gaps.py [SET:ROW ...] [--frames A,B,C] [--tag T] [VAR=value ...]` | the gap gates (`OT_GAP_GATES=1`, `src/runtime/gap_gates.hpp`) riding forward in each level given, or all 36: the log's count of gaps and surfaces (with `OT_QUICK_MODE=gaps`, Gap Attack's total too), a sheet `build/play/shots/gapsT.png` |
| `shots/ride.py TAG LEVEL FRAMES SHOTS [VAR=value ...]` | ride forward from a level's start and keep chosen frames as PNG (pop-in) |
| `shots/ab.sh [FRAMES] [LEVEL]` | School II's opening view headless with the player's graphics, one option changed a run (edit its `run` lines): which option changes a picture; `OT_WORLD_DEBUG=distance` shows what reached the depth |
| `shots/atmosphere.py TAG LEVEL FRAME [VAR=..]` | a level headless (32-bit, SDL GL under Wine + Xvfb) with e.g. `OT_ATMOSPHERE=hour=23.5`: `build/play/shots/TAG/frame.png` in the right colours; `--diff A B` (mean and worst step, pixels over 1) and `--sheet OUT COLUMNS TAG..` (a grid of frames) |
| `shots/hours.sh LEVEL PREFIX [FRAME]` | the game's own picture and the four stops of the clock (7, 12.5, 18.5, 23.5 h) of one level, as `build/play/shots/PREFIX_sheet.png` (about 45 s; run levels one after another, not in parallel) |
| `shots/all_hours.sh PREFIX [FRAME] [LEVELS..]` | `shots/hours.sh` over the 13 levels one after another -> `build/play/shots/<PREFIX>_L<n>_sheet.png`, about 11 minutes |
| `shots/paint.py PREFIX [STOP]` | each level's world colour in those frames (lower 45 %, the skater's columns out) and the paint gain toward the open levels' mean (`LevelInfo.paint` in `atmosphere.cpp`); with a stop, how alike that hour looks |
| `shots/weather.sh LEVEL PREFIX [FRAME]` | one level in the game's own picture and each weather (misty, rain, storm, snow, sunny) side by side -> `build/play/shots/<PREFIX>_sheet.png` |
| `shots/ground.sh LEVEL PREFIX [FRAME] [HOUR]` | one level's ground: the game's own picture, rain with the wet ground off, rain with it and snow (2 x 2) |
| `shots/daynight.sh LEVEL PREFIX` | Day to Night: a 30-second day headless (free skate, 30 fps: frame 900 is night), frames 120, 900 and 1800 over the fixed hours 7, 15 and 23.5 (about 2 minutes) |
| `shots/lit_candidates.py DUMPDIR OUTDIR` | contact sheets (`cand_N.png`, the index in each cell) of the dumped world textures that might be light sources, and `cands.json`: how the built-in list `src/hal/sdl/lit_textures.h` is picked by eye |
| `shots/lit_score.py DUMPDIR TAG` | the score behind the candidates (bright share, dark share, warm tint) and what the strict rule calls lit in one run's textures (`pc-L3` = New York, PC set) |
| `shots/pixel_probe.py apply\|remove` (+ `pixel_probe.inc`) | a probe, **not for commit**, in the GL backend: with `OT_PIXEL_PROBE="x,y;x,y"` and `OT_PIXEL_PROBE_FRAMES=a-b` every draw over those pixels is printed (texture key, flags, blend, depth, colour). How the panes and beams of `lit_textures.h` were found; `remove` is a `git checkout` of `sdl_video_gl.cpp` |
| `shots/split_screen.py TAG LEVEL POLLS FRAMES [poll:key:hold ...] [VAR=..]` | a Split Screen launch headless as the launcher makes it (64-bit; `OT_ARCH=32`): give `OT_SPLIT_SCREEN=mode=5,layout=stack,p2=3:0,time=1`, `OT_P1_INPUT`, `OT_P2_INPUT=pad2` or `keys:...`; scripted input with `OT_INPUT_LOG` (`pad2` lines drive the second controller; Enter on `key down 1c`), `OT_SPLIT_TRACE=1` for `split: poll` lines, `OT_INPUT_TRACE=1` for both ports' masks. `build/play/shots/split/TAG/frame_NNNNN.png`, `output.txt`. FRAMES are video frames, the key polls are input polls |
| `shots/split_duel_input.txt` | an `OT_INPUT_LOG` script for `shots/split_screen.py`: both players skate forward on Hangar and land ollie + flip lines (player one on the keyboard, player two on the second pad), then Enter at poll 2100 past a one-minute round's GAME OVER. With `OT_SPLIT_SCREEN=mode=combo,layout=side,p2=1:0,time=1` and `OT_SPLIT_RESULT=Z:<file>` it plays a Combo Duel to its result line |
| `shots/readme_launcher.py [--keep]` | the README's four launcher pictures again, with a made-up player and Windows' font (`--keep`: only to `build/readme_shots/`); build the launcher first |
| `shots/launcher_page.sh TSV\|none PAGE OUT.png [W,H]` | the 64-bit launcher (`cmake --build build/hooks/kits64 --target THPSource2`) draws `--page PAGE` (`stats`, `stats-levels`, `stats-level-N`, `stats-skater-N`, ...) against that stats file under Wine and Xvfb, in a scratch install whose `Data` links to the test install's; `XVFB_SCREEN=1600x2400x24` for a size taller than 1200; `IMPORTED=DIR` as its `Data/Imported`, `CAREER4=FILE` as its `Saves/arcade_career4.tsv`; for `trophies...`: `TROPHIES=FILE`, `SCORES=FILE` (or `none`), `INI=FILE` |
| `shots/stats_tsv.py OUT one\|many` | a made-up `stats.tsv` for it: one visit, or 60 visits over six levels and four skaters |
| `shots/button_sheet.sh [OUTDIR]` | every controller button of the game's prompts (`src/runtime/button_art.hpp`) as tall as a line has them at 720p and at 4K, dark and light: `build/play/shots/buttons/` (seconds, no Wine) |
| `shots/trophy_sheet.sh [OUTDIR]` | contact sheets of the trophies' cups and emblems (`src/launcher/trophy_art.hpp`) at 160, 64 and 32 px, earned and locked, dark and light: `build/play/shots/trophies/` (seconds, no Wine) |
| `shots/bmp2png.py IN.bmp OUT.png` | a `--screenshot` BMP as a PNG (no Pillow needed) |
| `shots/fit.py IN [IN ...] [--width 1280] [--box X0,Y0,X1,Y1] [--out DIR]` | any picture cropped and scaled down to read it: `build/play/shots/fit/<name>.png`. Every frame or screenshot the agent reads goes through it first (`docs/WORKING.md` section 2; Pillow) |

## replay/: a player's input or a scripted run, again

| Script | Does |
|---|---|
| `replay/play.py SCRIPT [POLLS] [NAME]` | replays a player's run (an `OT_INPUT_LOG` script from `scripts/input_log_to_script.py`) headless with the player's options: `build/play/replay/NAME/output.txt`. `XTR_NAME=value` passes `NAME=value` on (`XTR_OT_FRAME_RATE=120`, `XTR_OT_STATS_FILE='Z:\...\x.tsv'`) |
| `replay/shots.py SCRIPT TAG LEVEL POLLS FRAMES [VAR=..]` | a player's input script replayed in a quick start (32-bit, SDL GL under Wine + Xvfb) with e.g. `OT_ATMOSPHERE=hour=23.5 OT_FRAME_RATE=120`; the frames named come out as `build/play/replay/shots/TAG/frame_NNNNN.png` (about 3.5 minutes for 2,500 polls) |
| `replay/run_folder.sh RUN_FOLDER TAG POLLS FRAMES [VAR=..]` | a player's Quick Start run (its `input.txt`, and level, skater, camera, free look and tricks from its `build.txt`) replayed headless at Night (`OT_ATMOSPHERE=hour=23.5` unless given) through `replay/shots.py`. It drifts from the run, but passes the same places: shoot every 100 frames, pick the screenshot's view |
| `replay/slow.py INPUT.txt FIRST_POLL LAST_POLL LEVEL TAG [--at N] [--rate-scale F] [VAR=..]` | a stretch of a player's run at the player's own uneven frame lengths (`OT_LOCKSTEP_TICKS`: 2 and 3 ticks a poll), headless, no picture, about 7 s: what a slow PC's run does that a lockstep one at 60 or 30 never plays; prints how far the camera was from the skater |
| `replay/lamp_check.py DUMP.tsv OUTPUT.txt` | enhancedlights.md: a level's lamp table (`OT_LAMP_DUMP`, from the level's faces) against the lamps the draws discovered (`OT_LAMP_TRACE`) in the same `shots.py` run: matches, misses by texture key and height, table lamps never discovered |
| `replay/tricks.py RATE NAME EVENTS [FRAMES_TICKS]` | the Warehouse scripted with action masks by game tick, at 30, 60 or 120, logged per delivery with extra skater words: a frame-rate change against another rate at equal ticks |
| `replay/tricks_sweep.py SWEEP` | `replay/tricks.py` over every rate and variant in parallel (4 workers, staggered, retried), one signature a run |

## fuzz/: random input

| Script | Does |
|---|---|
| `fuzz/hangar.py [FIRST_SEED [COUNT [FRAMES]]]` | random Hangar riding (`LEVEL=N` another level; `EXTRA=camera,switch,pause,menu\|all`), resolver trace on: `build/play/fuzz/sSEED/` |
| `fuzz/career.py [FIRST_SEED [COUNT [POLLS]]]` | random keys through the career's real menus |
| `fuzz/mixes.py [FIRST_SEED [COUNT [POLLS]]]` | random keys through Arcade's real menus, each seed another mix of skater, moves, styles, ride, frame rate and missing discs (`OT_NEW_SKATERS` as in the install's `env.txt`; one `OPENTONY_WORKER` a process) |
| `fuzz/soak.py KIND [FIRST_SEED [COUNT [POLLS]]] [--gl]` | random play over all a launch can be: KIND quick (four games' levels, modes, First person, cart, 30 to 240 fps, trophy cards), split, classic, park, quit; a run that stops or hangs is said with its exit code; `--gl` draws (software: minutes a seed) |
| `fuzz/damaged.py WHOLE_SAVES [FIRST_SEED [COUNT]] [--only WAY]` | a copy of a saves folder damaged file by file (missing, empty, cut, zeros, noise, huge, a folder in its place, read-only), then random keys through Saved Data, the Park Editor, Arcade or a quick start |
| `fuzz/levels.sh`, `fuzz/wide.sh "LEVELS" TAG ...` | `fuzz/hangar.py` over many levels -> `build/play/fuzz/wide_TAG.txt` |
| `fuzz/rerun.sh LEVEL SEED [FRAMES]` (`fuzz/rerun_seed.py`), `fuzz/wide_redo.sh` | rerun one seed with its exit code, or every run a wineserver kill ended early |
| `fuzz/compare.sh SEED...` (`fuzz/to_yml.py`) | a fuzz seed against retail (untracked scenario files, removed after) |

## perf/: timing (the FPS log's `video: frame split` and `video: atmosphere per frame` lines: `docs/LAUNCHER.md`, OT_FPS)

| Script | Does |
|---|---|
| `perf/run.py TAG LEVEL POLLS [SCRIPT] [VAR=value ...]` | a headless quick start of the x86-64 build with the FPS log (no frame stream kept, as in the player's run); `OT_PROFILE=1` also writes `build/play/perf/TAG/samples.txt`. The GPU numbers are llvmpipe's and mean nothing; the game's own CPU time (update, drawing) does |
| `perf/cpu_ab.py ROUNDS NAME=FOLDER ... [VAR=value ...]` | the game's update and drawing of builds (copies of `build/hooks/kits64`'s spike and DLLs) in New York at 3000+ draws, in alternating turns, about 15 s a run; the A/B for processor work (`compare.py` on runs taken minutes apart was a fifth out: the PC's own speed moves) |
| `perf/compare.py TAG ...` | the mean `frame split` of each run's heavy half-seconds (3000+ draws a frame): the A/B for a CPU speed-up (same scene, old build then new) |
| `perf/profile.py SAMPLES [--charge] [--callers TEXT] [--scene TEXT] [--scenes] [--frames A:B]` | names an `OT_PROFILE` samples file, or a run's light profile (`profile.txt`, Debug mode; `--dir` the Build folder of that build, `--scene` one level), with the DLL's symbols: self and inclusive time by function (callers of one function with `--callers`). `--charge`: a sample in Windows' heap, printf or the driver counts for the function of ours that called it (without it half of a slow frame is only "elsewhere"). `--frames`: a raw profile's samples of those frames only (its `# frame N` lines, numbered as the diagnostics' slow-frame lines; the raw profile also writes `SAMPLES.times`, each sample's time in microseconds) |
| `perf/launcher_times.sh setup \| LABEL [PAGE[+KEYS] ...]` | the launcher's own frame times and CPU use on Windows, a page at a time, on a copy of the test install (`setup` makes it, about 3 GB); `PACE=60` while the PC is locked, `SIZE=3840,2160` with `console:PAGE` for a 4K screen's sizes |
| `perf/session_report.py RUN [--scene TEXT] [--slowest N]` | one summary of a played run's diagnostics (Debug mode, `OT_DIAG`: docs/LAUNCHER.md "Diagnostics"): the build, each scene's summary, the slowest frames and their longest call, the driver's messages, the light profile's shares by module, the game's assertions by message (the ones the original prints too marked `*`). RUN is a run folder or a `Logs` folder (its newest run) |
| `perf/intel.py setup TAG` / `run TAG [--level N] [--look laptop\|nofx\|plain] [--zink] [VAR=value ...]` / `show TAG` | the Linux build timed on this PC's Intel graphics from WSL (Mesa's D3D12 driver, offscreen): a weak GPU's numbers, an old and a new build side by side. `--zink`: the driver's processor cost, in a window on an Xvfb display (offscreen, reading the GPU timers waits for the drawing and is most of `video calls`), with each thread's processor time a frame (`--draws N`: heavy scenes only); compare `video calls` + `swap`, builds in turn, `--frames 450` is enough (about 10 s). Cap it above what it reaches (`OT_FRAME_RATE=240`) and read `frame`: under the cap the GPU number includes waiting. A laptop's UHD 620 took about 2.8 times as long (2026-12-25) |
| `perf/intel_ab.py LEVEL ROUNDS SECONDS NAME=TAG[+VAR=value ...] ...` | builds or options timed against each other on that graphics chip: the same half seconds of play, turns alternated, a warm-up run (about 40 s for two variants, 2 rounds of 5 s; within 3%) |
| `perf/slow_ab.sh LEVEL ROUNDS TAG[+VAR=value] ...` | `intel.py` builds timed in turn through zink with the processor held slow for the game's and Mesa's threads only (`slow_threads.c`, `SLOW=87` percent): the split of a laptop on battery (update 8, video calls 5, swap 6.5), about 25 s a run. For what waits on what; not for caches |
| `perf/looks_ab.py gpu\|cpu LEVEL TURNS LOOK ... [VAR=value ...]` | what launcher options cost a weak PC: Enhanced, `least` (without its dear parts), or Enhanced less a part (`enhanced-ao`), on this PC's Intel graphics (`gpu`) or with the processor held slow (`cpu`), over the same half seconds of play; about 12 to 25 s a run, one set at a time |
| `perf/held_swap.py TAG NAME [--level N] [--slow PERCENT] POLL:key:NAME ... SECONDS:size:WxH ...` | pause, resume, retry, level change, resize, fullscreen and quit while Mesa's swaps are held: pictures of the X display twice a second, the stop, the longest still picture (about 20 s) |
| `perf/linux_shots.py TAG NAME LEVEL FRAMES [VAR=value ...]` | pictures of a Linux build laid out by `intel.py setup` (lockstep, llvmpipe, about 10 s, four at once), for `same_frames.py` between two builds; `build/play/perf/shots/NAME/TAG` |
| `perf/same_frames.py DIR_A DIR_B [--except X0,Y0,X1,Y1]` | the pixels that differ between two runs' `frame_NNNNN.png` (exit 1 if any; their box is printed): a rendering speed-up that must not move a pixel, checked by replaying one input with the old and the new build, or with `OT_GL_BATCH=0` on the same build (`replay/shots.py`, same frames, e.g. with `OT_MSAA=4 OT_ALPHA_TO_COVERAGE=1 OT_AMBIENT_OCCLUSION=high`, `OT_TEXTURE_FILTER=smooth OT_ANISOTROPY=16 OT_HUD_FILTER=sharp OT_INTERNAL_RESOLUTION=960`, `OT_INTERNAL_RESOLUTION=psx` as well). With `OT_FPS` on, the counter's digits differ between any two runs: `--except 600,0,639,20` at 640 x 480 |
| `perf/windows_rig.sh setup [--repo]` (`--repo`: the repository's last 64-bit build, not the test install's) / `run LABEL [VAR=value ...]` | timing runs on the person's real GPU from WSL, one at a time: a windowed copy of the test install beside it (`diagtest`: its own Build, Config, Logs; Data a junction to the test install's), a School II quick start with the sound off, ended by `OT_SPIKE_FRAMES` (9000: about 75 s at 120 fps), each run's folder kept in `diagtest/keep/LABEL`. `setup` again after each install. Sound on the real device: `OT_AUDIO= OT_AUDIO_TAP=C:\...\x.f32 OT_AUDIO_LOG=1` (docs/HAL.md Audio). Never `rm -rf` the rig from WSL (Data is a junction) |
| `perf/windows_soak.py KIND [SEED [COUNT]] [--look person\|enhanced\|lowest\|everything] [--level SET:ROW] [--seconds N] [--affinity HEX] [--plan STEPS] [--sound] [VAR=value ...]` | random and measured play of the Windows build in the rig (after `windows_rig.sh setup`): fuzz/soak.py's draws, Arcade, one level ridden the same way each time (`ride`: before/after), the menus, level after level, a full 100x100 park; its own saves and settings; memory, handles and video memory each second (`samples.csv`), window steps, one verdict line and a line a level; `diagtest/soak/LABEL/` |
| `perf/windows_slow_cpu.sh PERCENT COMMAND...` | COMMAND with the processor held at PERCENT of its base clock (power plan, put back on any exit): a weak PC, with `windows_soak.py --affinity 5` |
| `perf/windows_focus.ps1 -plan "7:esc,9:alttab,20:close"` | on Windows, in the rig: is the game "Not Responding" (`IsHungAppWindow` each second) through Alt+Tab, minimize, restore and close; how to run it is at its top |
| `perf/windows_compare.py LABEL ...` | the busy part of a frame (update, drawing, video calls, present less the swap: at a cap every frame takes the cap's time) of each kept rig run: the A/B on the real GPU |

## crash/: a player's crash

| Script | Does |
|---|---|
| `crash/name.sh RUN_FOLDER [DLL]` | a player's crash (`Logs\runs\..._CRASH-...`): the crash place and each `caller` word named with the 64-bit DLL's functions (`build/hooks/kits64`; warns when it is not the installed DLL's bytes) |
| `crash/sym.py [--dll PATH] ADDR...` | names the addresses of a `CRASH c0000005` report |

## wine/: Wine housekeeping and odd setups

| Script | Does |
|---|---|
| `wine/killgates.sh`, `wine/kill_trace.sh`, `wine/kill_probe.sh` | stop a stuck gates run / capture trace chain / retail GDB probe and its leaked Xvfb and Wine (by PID) |
| `wine/umedia.py TAG [custom]` | a Hangar idle run whose media folder has a name that is not ASCII (a linked folder named `Gäme`) |
| `wine/badmusic.sh` (`wine/badmusic.py`) | unplayable songs in the custom soundtrack: the game's own music must still play |
| `wine/gui.py K OUT STEP ... -- PROGRAM.exe [ARGS]` | the launcher or a game it starts, used as a player does on a screen of its own (Xvfb: mouse, keys, pictures, steps followed from a file); no input script, so the real pointer and the launcher's own starts can be seen |

## retail/: the original game

| Script | Does |
|---|---|
| `retail/level_log.sh SECONDS LEVEL...` | retail headless into each level (no input): its own `THPCERR.LOG`, the game's prints with their numbers filled, kept as `build/play/retail/levelN.LOG` (the original's side of a `game:` line in a run.txt) |
| `retail/play_level.py LEVEL` | retail into a level headless under GDB, as `tony play --level` does, without its ISO mount |
| `retail/bank_table.py LEVEL OUT [SOUND ...]` | retail's sound bank table at the level's first skater frame: which sound numbers the level has (a `Playing unloaded sound N` that is empty there is the original's too) |
| `retail/gap_totals.py [IMAGE] [--cpp]` | each level's gaps: THPS2's from the retail gap checklist in a static image, THPS1's from each level's TRG; `--cpp` writes `src/launcher/gap_names.hpp` (`kLevelGapTotals`, Progress > Levels) |
| `retail/goal_names.py [IMAGE]` | each level's ten career goals as the level table words them, from a static image (the launcher's `level_goals`) |
| `retail/watch.py LABEL SESSION DELIVERIES ADDR:BYTES[,...]` (`retail/watch.sh`) | a retail session run with `OPENTONY_SESSION_WATCH`: every call through those addresses with its delivery and poll |
| `retail/idle_watch.sh ADDR:BYTES,... [N]` | the same on the Warehouse idle scenario (`tony standalone warehouse`), the watch lines from `build/hooks/runtime/opentony.log` |

## port/: porting a retail function (`docs/working/RECONSTRUCTION.md`)

| Script | Does |
|---|---|
| `port/bytes.sh ADDR N`, `port/dis.sh ADDR LEN`, `port/decomp.sh ADDR...` | disassembly of the retail `.text` (`dis.sh` across the 64 KB module files); Ghidra's decompilation into `build/play/port/ADDR.c` |
| `port/gen.sh` | standalone rows, `hooks generate`, DLL build (log `build/play/port/gen.log`) |
| `port/next.sh [SESSION] [SECONDS]` | `port/gen.sh`, then `port/respin.sh`: build and spin the standalone, print the next FATAL |
| `port/respin.sh [NAME] [SECONDS]`, `port/spin.py NAME SECONDS [VAR=..]` | the standalone cold boot of a session for a short time (`build/play/port/spin.txt`) |
| `port/nb.sh [TARGET...]` | native build of the given targets (default: the runtime library) |
| `port/lk.sh SESSION` (`port/lk.py`) | symbolise a standalone run's crash address and caller words |
| `port/realdiff.py A B`, `port/ddiff.py A B [--zones auto]` | `.data` diffs of two dumps (`realdiff` with the masks applied) |
| `port/heap_diff.py A.heap B.heap [ADDR]`, `port/zdiff.py`, `port/zones.py`, `port/arena.py`, `port/vertices.py` | zone-memory diffs and readers of two `session_N.heap` dumps |
| `port/career_data.sh`, `port/career_vertices.sh`, `port/career_arena.sh` | those readers on the career session's dumps |
| `port/resolver_watch.sh DELIVERIES ADDRS`, `port/standalone_watch.py NAME DELIVERIES PREFIXES VAR=..` | the standalone with `OT_RESOLVER_WATCH`: the calls through those addresses |
| `port/arity.py` | live `ServiceFault` sites, classified by the resolver's rules |
| `port/rowless.py` | the functions a retail Hangar frame runs that the standalone cannot call |
| `port/vtscan.py FROM TO` | the vtable methods in a range without a native |
| `port/crashbis.py SCENARIO` | which new hook rows crash a session (bisection; `tony gates` names it when `smoke/session` fails every attempt) |

## capture/: retail captures to fixtures, and their replays (`re/evidence/fixtures/README.md`)

All run retail THawk2 headless under GDB in Wine (`tony debug`); one at a time (they share the GDB port); `wine/kill_probe.sh` stops one.

| Script | Does |
|---|---|
| `capture/forced_calls.sh GROUP ADDRESS [CASES] [SEED] [OUT]` | the forced-call capture of one probe group (`re/gdb/probes/*_specs*.py`) |
| `capture/run_gdb_level.py PROBE.py` | the runner: retail on level `$P44_LEVEL` (default 12, Warehouse) under GDB, PROBE sourced, ends when the probe stops |
| `capture/run_front.py PROBE.py` | the same in the frontend (no level launch; movies skipped), for `re/gdb/probes/frontend_trace.py` and `frontend_netflag.py`. Check: the recipe of `re/evidence/functions/frontend-capture-harness.md` reproduces `frontend-calls-trace-mainmenu.txt` below its title line (3 min) |
| `capture/run_calls.sh GROUPS CASES OUT`, `capture/capfn.sh` | one forced-call capture of `re/gdb/probes/frontend_calls.py` (the P410_* probe); `capfn.sh`'s `run()` adds the settings and is what `forced_calls.sh` sources. Check: `forced_calls.sh bit3 405e60 500 91 OUT` then `scripts/make_career_calls_fixture.py OUT FIX --title "Retail forced calls (12 s5): CWobblyGlow_Move" --curated` equals `re/evidence/fixtures/bit-calls-wobbly-move.txt` (80 s) |
| `capture/skater_grind.sh`, `capture/bit_move.sh`, `capture/hud_gap.sh` | captures of a skater, a bit-class and a HUD panel function into their fixture: copy one for a new function |
| `capture/replay_world.sh NAME...`, `capture/replay_world_all.sh`, `capture/replay_bit.sh` | build a replay test and replay fixtures |
| `capture/mutate.py SRC FIXTURES MUTANTS.py` (+ `capture/mutants_example.py`) | replay over single-edit mutants of a port: each must fail |
| `capture/*_trace.py` | GDB trace probes of retail functions over a level (`ob_ai_trace.py` a loop, `anim_start_trace.py` a leaf, `powerup_trace.py` two functions, `construct_trace.py`, `list_trace.py`, `trick_table_trace.py`, `enviro_trace.py`, `script_size_trace.py`, `traffic_update_trace.py` the traffic car's update); run one with `M10_OUT=... P44_LEVEL=N python scripts/play/capture/run_gdb_level.py scripts/play/capture/X_trace.py`; `scripts/make_trg_interpreter_fixture.py` turns their output into a fixture |
| `capture/ob_ai.sh`, `capture/ob_ai_all.sh`, `capture/ob_ai_fixtures.sh`, `capture/ob_ai_replay.sh` | the Ob_AI chain: one level, all levels, fixtures, replay |
| `capture/trg.sh`, `capture/trg_both.sh`, `capture/trg_levels.sh`, `capture/trg_all.sh` | the TRG interpreter traces over level loads (`capture/trg_trace.py`; all: 23 min) into `build/play/capture/trg_*.ndjson`, fixtures by `scripts/make_trg_interpreter_fixture.py` |

## thps1/: the THPS1 levels (plans thps1.md)

| Script | Does |
|---|---|
| `thps1/pkr_compare.py [A.PKR] [B.PKR]` | the THPS1 level files (PSX, TRG and variants) of two `ALL.PKR`: same bytes? Default: the test install's against the original 2000 release's |
| `thps1/map_addrs.py [ADDR[:LEN] ...]` | PARTYMOD's original-2000 addresses (its `patchTHPS1Career` list by default) on the Value build: the instruction found again (calls by their mapped target), both sides' bytes, the function and the first `src/runtime` line naming it; data through `re/xref/original_2000.yml` |
| `thps1/rows.py dump\|pokes K ROW [POLL]\|restore ROW POLL` | PARTYMOD's nine THPS1 rows (`level.c`) in the Value level-table layout; `pokes`: the `OT_POKE_AT_POLL` text writing THPS1 level K over a row (strings in rows 1..9's name fields, so ROW is 0 or >= 10); `restore`: the Value rows back |
| `thps1/boot.py [K ...] [--set] [--mode M] [--seed N]` | each THPS1 level over row 0 in a 64-bit quick start, seeded random riding for about two minutes, frames, the power-up kinds made and the asserts: `build/play/thps1/boot/K/` (about 2.5 minutes a level). `--set`: the game's own THPS1 set instead of pokes (`OT_LEVEL_SET=thps1`, row K): `build/play/thps1/set/K/` |
| `thps1/convert.py [OUT.cpp]` | PARTYMOD's `level.c`, `gap.c`, `vab.c` as `src/runtime/thps1_data.cpp` (the THPS1 set's rows, gaps, banks); rerun when PARTYMOD's data changes |
| `thps1/swap.py [A [B]]` | one Arcade run: New York, THPS1 A on row 0, School II, THPS1 B on row 0 (CHANGE LEVEL), the level's words watched: the set swap between levels |
| `thps1/sheet.py OUT.png COLUMNS IN.png ...` | PNG frames side by side at half size (no PIL): a contact sheet of a probe's frames |
| `thps1/goals.py [K ...]` | a career (mode 1) on a THPS1 level over row 0: the skater put on each letter, the tape and each count-goal object by pokes; the award calls watched. `SET=1 ... 0`: Warehouse in the THPS1 set, the goal word watched for the 100% bit |
| `thps1/arcade.py MODE DOWNS [--speed] [DELIVERIES]` | Arcade headless: the menu -> mode MODE (0 free skate, 1 single session, 2 speed run) -> DOWNS presses of down in its level list (it scrolls; THPS1's levels after its heading) -> enter; `--speed` gives the goals at 10 s; prints the set swap, challenge and score lines and the run's own score file (`build/play/qs/thps1-arcade-MODE-DOWNS/`) |
| `thps1/split.py ROW [ROW ...]` | Split Screen on THPS1 row ROW as the launcher starts it (`OT_LEVEL_SET=thps1`), a one-minute Trick Attack: the set and split lines, the round line (level 14 + row), a frame (`build/play/qs/thps1-split-ROW/`) |

## thps34/: the THPS3 and THPS4 PSX discs' levels (plans THPS3+4.md)

The discs are the person's (`/mnt/c/VSCode/THPS2/Reference/THPS3+4/*.chd`): what is read out of them stays in `build/play/thps34/disc/`, never in Git or `tests/`.
A `.chd` becomes a `.bin` through chdman unpacked from Ubuntu's `mame-tools` deb (`docs/THPS34_LEVELS.md`; `build/play/thps34/disc/chdman/`).

| Script | Does |
|---|---|
| `thps34/extract.py IMAGE OUT [--all]` | a raw `.bin` or `.iso`: the disc id from the ISO root, `CD.HED`/`CD.WAD`, the name hash; writes each level's `.psx`/`_l`/`_o`/`_2`/`_g`/`_t.trg` and the `.vab` banks to OUT, every HED entry to `OUT/names.txt` (`--all`: the unnamed ones too) |
| `thps34/inspect_levels.py DIR [BASE ...]` | per level: world objects, models, vertices, faces, face-flag words, the `_l`/`_o`/`_2` files, TRG node counts by type. Works on `build/assets/all-pkr/files/data` (BASE like `SKWARE`) for comparison |
| `thps34/boot.py DIR BASE [--seed N] [--deliveries N] [--poke ...]` | the level over row 0 in a 64-bit quick start (its files in a mod under their own names, row 0's TRG pointer at "BASE_T" by pokes), `thps1/boot.py`'s seeded riding, frames, the files the mod served and the asserts: `build/play/thps34/boot/BASE/` (about 3 minutes) |
| `thps34/boot.py --set thps3\|thps4 K [--seed N] [--deliveries N] [--import DIR]` | the game's own set (L2): `OT_LEVEL_SET` and a quick start into row K, files served from `OT_IMPORT_DIR=build/play/thps34/disc/imported` (`THPS3`/`THPS4` link to `files3`/`files4`; no sound of their own), or `--import DIR` (a launcher import, with the levels' sound: L6); `build/play/thps34/set/<set>-K/`; the run's "THPS3 sound:" line says which banks played |
| `thps34/coplanar.py run TAG SET ROW F:L:S [--ride] [VAR=value ...]` / `paint TAG ...` / `diff TAG TAG` | faces in one plane that flicker (College's road lines): pictures of a scripted run on the real GPU through `perf/windows_rig.sh` (llvmpipe hides it), the yellow paint a frame, two builds' frames compared |
| `thps34/split.py thps3\|thps4 ROW [ROW ...] [--import DIR]` | Split Screen on the set's rows (L3) as `thps1/split.py` does THPS1's: a one-minute Trick Attack, `OT_FILES_LOG`; prints the level set and split lines, the round, the `.psx`/`.trg` files opened, the asserts; `build/play/thps34/split/<set>-ROW/` |
| `thps34/arcade.py PAGES [--none] [DELIVERIES] [--import DIR]` | Arcade FREE SKATE's pages (L5b): right PAGES times, frames of each page, Enter on its first level (1: Foundry, 2: College; the order THPS1 THPS2 THPS3 THPS4); `--none` an empty import folder (THPS3/THPS4 greyed); `build/play/qs/thps34-arcade-PAGES[-none]/` |
| `thps34/goals.py [DIR]` | THPS3's Foundry in a career run (THPS3goals.md G1): Arcade CAREER on row 0 with Foundry's files over it (boot.py's mod) and Foundry's goal rows poked in (texts in rows 1..12's name fields); the checklist shows them; then the skater put on each letter, the tape and the 0x42c0 nodes; frames to the end screens; `build/play/thps34/goals/`. The teleports do not move the Arcade CAREER skater (2026-12-21): the checklist frame is what it shows |
| `thps34/goals4.py DIR [BASE ...] [--table OVERLAY] [--all]` | static (THPS4career.md F1): per THPS4 level each goal's icon node and what it is linked to, two deep; `--table` adds the goals' names from the goal overlay, `--all` the other power-ups and the uses of 0x42c0, 0x4123 and 0x12c..0x12e |
| `moves/moves.py LEVEL [--name N] [--every N] STEP ... [VAR=value]` | the moves of other games in play (docs/MOVES.md): a free skate on LEVEL, keys and pokes by poll, the skater's place, state, manual, trick stack, animation and score printed as they change, e.g. `0 from:258 key:0x51:3 from:264 key:0xc8:3 key:0xd0:3 OT_MOVES=thps4` (The Hangar: a revert into a manual); `build/play/moves/N/run.txt` |
| `moves/timing.py TAG RATE LEVEL TRIES.json [--at X,Y,Z] [--ride DX,DZ[:V]] [--every MS] [--phase MS] [--kits DIR]` | trick input by timing: hundreds of tries in one headless run at a frame rate, key times in ms (grab, diagonals, wall rides, specials), what each gave; `--kits` a release's `Build/`, to compare versions; `build/play/moves/timing/TAG/result.json` |
| `moves/tricks.py TAG LEVEL [--at X,Y,Z] [--ride DX,DZ[:V]] [--hang N] [--jump 0] TRICK ... [VAR=value]` | tricks of the merged list by name (docs/launcher/trick-sets.md "Imported tricks"), up to five specials a run, each done once: score, animation and state by poll, frames, and a sheet with a row a trick (`build/play/moves/TAG/sheet.png`) |
| `thps34/career4.py K [--import DIR] [--name NAME] STEP ...` | THPS4's own career in play (THPS4career.md F3): `OT_THPS4_CAREER=1` on level K, steps by poll (the skater put on a goal's icon, a letter, the tape; keys; the score poked; put anywhere, ridden or pushed: F4), a frame at each `shot`; `OT_LEVEL_SET=thps3 OT_THPS4_CAREER=0` plays THPS3's level K (with `OT_QUICK_MODE=speedrun OT_SPEED_RUN_TEST=999999` its goals and pick-ups); prints the `thps4:` lines; `build/play/thps34/career4/NAME/` |
| `thps34/sweep4.py K [--only ROW,ROW] [--rides FILE]` | every goal of a THPS4 level in one career run through `career4.py` (THPS4career.md F8): asked, started and got, by its items, the score word or a ride from FILE (untracked, `build/play/thps34/rides4.txt`; the rides are in the message of F8's commit); a line a goal |
| `thps34/gaps4.py K [ID ...] [--teleports] [--areas] [--resets] [--import DIR]` | static (THPS4career.md F4): where a THPS4 level's gaps open and close (node, place, box), its 0x12c teleports, 0x12d goal areas and 0x98 resets, to ride them in career4.py |
| `thps34/career.py [IMPORT_DIR]` | THPS3's goals in play (THPS3goals.md G3): the THPS3 set (`OT_LEVEL_SET=thps3`, the launcher import), PLAY's career through the menus to row 0 (Foundry, goals.bin's rows), the skater put on each letter, the tape and the 0x42c0 N nodes (count 0 primed at 4 of 5), the score past SICK; prints row 0's goal word and the set's counters; `build/play/thps34/career/run.txt` |
| `thps34/teleports4.py K [free\|single\|career] [NODE ...] [OT_RIDE=kart]` | each of a THPS4 level's 14 teleports (0x12c) ridden into through `career4.py`: where it lands, its heading and speed |
| `thps34/arcade_career4.py NAME [--file LINES] [--keep] STEP ...` | Arcade CAREER's THPS4 page through the real menus (THPS4career.md F6): keys, a pad, the pointer, `level` (waits for the picked level's skater), the skater put on a power-up or a goal's icon, any word poked; the progress file seeded or kept from the last run; `sheet_NN.png` and the file in `build/play/thps34/arcade4/NAME/` |
| `thps34/arcade_career.py [IMPORT_DIR]` | Arcade CAREER on THPS3's levels (THPS3goals.md G4, C3's rule): THPS3's page, a Foundry run with five goals given, the file; then Los Angeles opened (4 goals) and played; then no import (greyed page); default import `build/play/c3/imported`; frames in `build/play/qs/thps3-career-N/` |
| `thps34/arcade_speed.py [IMPORT_DIR]` | Arcade SPEED RUN on THPS3's levels (THPS3goals.md G5): THPS3's page, a Foundry run with every goal at 1 s (results, the `speedrun_cash` line, ten splits); then an unfinished Foundry run whose two goals beat it (the unfinished screen); frames in `build/play/qs/thps3-speed-N/` |
| `thps34/skies.py thps3\|thps4\|thps2 ROW TAG [--looks "class;hour=own;hour=7;.."] [--frames ..] [--ride SEED]` | a level at hours and in weathers, one sheet: a row a look, a column a frame, turning on the spot or riding; `class` shows in magenta what the level draws as its sky (FixBatchDec22 B4); four at once, started 2 s apart, work; `build/play/thps34/skies/TAG.png` |
| `thps34/paint.py PREFIX ...` | each THPS3/THPS4 level's paint gain (`LevelInfo.paint`) against THPS2's open levels, from skies.py's `hour=own` rides (the indoor ones too) |

## dc/: THPS1's Dreamcast disc (plans dreamcastTHPS1.md)

| Script | Does |
|---|---|
| `dc/list_disc.py DISC.gdi\|DISC.chd OUT.sha256 [--unpack FOLDER]` | every file of the disc with its size and SHA-256, read without the launcher's code; ctest `opentony_launcher_core_test` compares with it: `OPENTONY_DC_DISCS="IMAGE=OUT.sha256\|IMAGE=..."`, an image in any form the launcher takes, and imports it; `OPENTONY_DC_KEEP=DIR` keeps the imports, an `OT_IMPORT_DIR` a region (`DIR/America`, `DIR/Europe`) |
| `dc/styles.py TAG ROW:STYLE ROW:STYLE [pc]` | two skaters in THPS1 styles from the disc in Split Screen (Warehouse): ollies, grabs, flips, bails; a sheet of both in `build/play/dc/styles/` (a minute) |
| `dc/tricks.py TAG ROW[:STYLE] ROW[:STYLE]` | two skaters in Split Screen do a flip, a grab, special ones, a grind, a special grind, a manual, a special manual and a fall at the same moments (Warehouse): the disc's skater beside THPS2's own (`hawk 0:hawk 0`), joints, a deck's underside; `build/play/dc/tricks/TAG.png` (two to six minutes) |
| `dc/places.py ride\|look pc\|dc [K] [--at X,Y,Z ...] [--settle N,N]`, `sheet [K]` | a THPS1 level with the PC's files or the Dreamcast disc's, from the import `OPENTONY_DC_KEEP=build/dc/imported` makes (`list_disc.py` above): seeded riding, then the skater put on ten places; heap, asserts, side-by-side sheets in `build/play/dc/K/` |

## films/: the launcher's Movies page (plans PSXAssets.md A13)

| Script | Does |
|---|---|
| `films/check.sh build \| play IMPORTED MOVIES \| compare IMPORTED FFMPEG \| sofdec IMPORTED FFMPEG FILES` | after `tony linux build`: `play` runs every film's start, middle and end through the launcher's player on SDL's dummy screen and sound (`check.cpp`; 45 s), `compare` holds every picture and sample of the discs' films against an FFmpeg with the `psxstr` demuxer (`raw_sectors.py` makes the sectors it reads; 20 s), `sofdec` THPS1's Dreamcast films as imported against another FFmpeg on the disc's own files (`dc/list_disc.py --unpack`) |

## songs/: the launcher's music player (plans LauncherMusic.md M2)

| Script | Does |
|---|---|
| `songs/enc.sh`, `songs/samples.py` | the custom soundtrack's test files, every format and some damaged ones, in `build/play/songs/samples` (`enc.sh` once: the encoders) |
| `songs/files.sh [win]` | those files through the build's decoder (length, pitch, jumps, tags), the Linux build's or the Windows one's under Wine; `damaged middle.mp3` is the one LOOK |
| `songs/game.sh NAME DIRS SHOTS DELIVERIES [VAR=value ...]` | a headless Hangar run that plays them (`OT_TEST_INSTALL` set): the music lines, pictures with the songs' names |
| `songs/check.sh INSTALL` | after `tony linux build`: every song (disc, game, packs) read whole against its listed length, then its start, jumps, pause and end through the launcher's player on SDL's dummy sound (`check.cpp`; about a minute) |

## fonts/: the game's fonts (plans fonts.md)

| Script | Does |
|---|---|
| `fonts/glyph_keys.py FNT_DIR [--check DUMP \| --census OUT]` | every glyph's texture key computed from the `.FNT` files alone (the 15 fonts the PC game loads); `--check`: how many a texture dump holds, per font; `--census`: different glyphs drawn per font in each run of a texture census (`scripts/texture_census.py OUT --only ...`) |
| `fonts/sheet.sh [FNT_DIR OUT]` | the vector-font tracer on every glyph of the 14 traced fonts: "N of M exact", a sheet per font (1x original, 1x vector, 8x original, 8x vector) and `glyphs.tsv`, in `build/play/fonts/sheet/`; a font with hints (F4: INGAME1) also redrawn: its measured style, the faithful measure's worst ten, `<FONT>_redraw.png` (6x original above 6x redrawn) `<FONT>_fit.txt` (the vertices `font_hints/<FONT>.txt` names) and `<FONT>_text.png` (lines of text set on their baselines as the game sets them, original above the set's picture) |
| `fonts/zoom.sh FONT OUT.png INDEX...` | a hinted font's glyphs at 24x: the fitted outline and the vertices hints name over the pixels, beside the redraw; the vertices on stdout (for writing `font_hints/<FONT>.txt`) |
| `fonts/outlines.py [--print]` | INGAME1's letters drawn (F4c): the design (stems, bars, corner radii, one function per glyph) that writes the `draw` lines between `# BEGIN outlines` and `# END outlines` of `font_hints/INGAME1.txt`; change a letter here, never in the hints file, then `sheet.sh` |
| `fonts/family.py [FONT...] [--report]` | the glow fonts (F5: S2FONT2, S2FONT3, S2SKATA1, S2PARK1) drawn from INGAME1's designs: measures each font's frame (top, baseline, width, slant) from its bright core, fits each glyph's place and width, writes `font_hints/<FONT>.txt` whole (glyphs that do not fit: `exact`); needs numpy in the venv (`.tools/venv/bin/python -m pip install numpy`), ~25 s a font |

## repo/

| Script | Does |
|---|---|
| `repo/eol.sh` | which modified tracked files differ from HEAD only by line endings |
