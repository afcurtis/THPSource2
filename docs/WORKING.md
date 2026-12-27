# Working on THPSource2

How a session works here. The person prompts in plain English ("do milestone W2 of weather.md") and plays the builds; the AI reads, builds, tests,
installs and commits. Plans and the project log live outside this repository, in the person's plans folder; `AGENTS.local.md` (untracked, per
machine) names it, the test install and any local rules. Read this file whole; read only the section of `docs/working/` the task needs.

## 1. Start of a session

1. The plan the prompt names (a feature plan in `plans\NAME.md` of the plans folder; play-mode fixes: `plans\OPEN_ITEMS.md`).
   Read its status, the one milestone asked for, and its Constraints and Standing facts. Do not read the milestone log or `[complete]` plans unless
   the milestone points there.
2. The section for the kind of work:

| Work | Read |
|---|---|
| A feature or a fix a player sees: launcher, graphics, sound, HUD, options, mods, packaging | `docs/working/FEATURES.md`, then the area's doc (`docs/HAL.md`, `docs/HOOKS.md`) |
| The launcher: a setting, a page, setup and import, updates, Console mode, Split Screen, trick sets, the upscaler, scores, stats, trophies, diagnostics | `docs/working/FEATURES.md`, the index `docs/LAUNCHER.md` (layout, how settings become `OT_*` variables, which file has which area), then only that area's file in `docs/launcher/` (the settings table: `settings.md`) |
| Porting or changing a retail function's port (`src/runtime/`), a scenario that diverges | `docs/working/RECONSTRUCTION.md`, `docs/SLICE_WORKFLOW.md` |
| `match/`, `re/` | `docs/SLICE_WORKFLOW.md`, `match/POLICY.md` |
| Arcade Mode: the game's Arcade menus, results, boards and CAREER, the launcher's Arcade tile | `docs/working/FEATURES.md`, then `docs/ARCADE_MODE.md` (code facts), `docs/launcher/home.md` |
| THPS1 levels in Arcade, Split Screen and the Competition lists (`OT_LEVEL_SET=thps1`) | `docs/working/FEATURES.md`, then `docs/THPS1_LEVELS.md` (code facts) |
| THPS3's and THPS4's levels from the PSX discs: import, goals, gaps, sound; THPS4's career | `docs/working/FEATURES.md`, then by section `docs/THPS34_LEVELS.md`, `docs/THPS4_CAREER.md` (code and disc facts), `docs/ARCADE_MODE.md` |
| Songs, skaters, decks, tricks, pictures, pick-ups and films of THPS1's Dreamcast disc and the THPS3 and THPS4 PSX discs | `docs/working/FEATURES.md`, `docs/PSX_ASSETS.md`, `docs/launcher/setup.md` |
| Moves of THPS1, THPS3 and THPS4 on the THPS2 skater (`[Game] Moves`): revert, level out, the next ones | `docs/SLICE_WORKFLOW.md`, `docs/MOVES.md` |
| Cheats: the game's Cheats menu, the pause codes, the launcher's cheats, what a save keeps of them | `docs/CHEATS.md`, for a port `docs/SLICE_WORKFLOW.md` |
| The golf cart and what Arcade's Free Skate is ridden on (`[Arcade] Ride`, `runtime/ride.hpp`, `kart_*`) | `docs/working/FEATURES.md`, `docs/ARCADE_MODE.md` "Kart" |
| The park editor and the park file | `docs/CUSTOM_PARKS.md` |
| A gate or test fails for a reason the change does not explain, gate timing, freeing disk | `docs/working/HARNESS.md` |

   **Read big docs by section.** `HOOKS.md`, `HAL.md`, `ARCADE_MODE.md`, `THPS1_LEVELS.md`, `THPS34_LEVELS.md`, `THPS4_CAREER.md`, `launcher/home.md`, `launcher/stats.md` and
   `launcher/settings.md` are 20 to 65 KB: their outline first (`grep -nE '^(#|- \*\*|\*\*)' FILE | cut -c1-100`: headings and bold
   leads; `ARCADE_MODE.md` also has a topic index at its top), then `sed -n` only the sections the task needs.
   `launcher/settings.md` is one table: grep the `OT_*` variable or the INI key. A whole read stays in every later call of the session.
3. **One item a session.** Each call re-reads the whole conversation, so the cost grows with calls × context: a 300-call session costs about
   30 times what a 40-call one does. Once an item is installed and committed, say so and suggest the person `/clear` before the next ask,
   rather than taking more work into the session. With that suggestion, give a short prompt to paste after `/clear` for the next step (in a
   code block: what to do, the plan or doc to read, what this session found that it needs), since the new session starts with none of it. Two or three small asks in one area, in one prompt, are fine together.
4. Helper scripts are in `scripts/play/`, a folder per topic (`qs/`, `shots/`, `replay/`, `fuzz/`, `perf/`, `wine/`, `retail/`, `port/`,
   `capture/`; index: `scripts/play/README.md`). A script path in an old note (a milestone folder under `build/` or
   `scripts/play/`) predates the 2026-12-09 sort: the README's "Old paths" says how to find where it went.

## 2. Running commands

The tools (Bash, Grep, Read) run inside WSL on `~/THPSource2` directly (VS Code Remote-WSL). Long runs (> 1 minute: builds, gates, fuzzing,
pytest) go in a `run_in_background` call.

- **Python and tony:** `.tools/venv/bin/python`, `.tools/venv/bin/tony` (or `bash tony.sh ...`; a Windows-side edit can drop its executable bit:
  `git checkout` the mode). Same for `run.sh`. There is no `python`/`pytest` on WSL's PATH.
- **Line endings:** the index is LF except a few CRLF files (`git ls-files --eol | grep i/crlf`); keep each file's own. A script that rewrites a
  file in text mode turns CRLF into LF: open with `newline=''`. `tony hooks generate` may rewrite `kit_abi.h` with CRLF (`git checkout` it).
  `scripts/play/repo/eol.sh` lists files that differ only by line endings; the pre-commit hook refuses a whole-file change (section 5).
- **Killing:** by PID only. `pkill -f NAME` inside `bash -c` kills its own shell and `while pgrep -f NAME` matches itself: wait on a done-file.
  A script named `dis.py` / `bisect.py` shadows a module: pick another name.
- **Pictures cost tokens for the rest of the session** (a 4K screenshot ~5k, every later call). Before reading a screenshot, a test-install
  `Screenshots\` file or a captured frame, shrink it: `.tools/venv/bin/python scripts/play/shots/fit.py IN [--box X0,Y0,X1,Y1] [--width 1280]`
  (`build/play/shots/fit/<name>.png`); crop to the part in question when there is one. Full size only to check pixel detail, and then a `--box`.
  A sheet of many frames beats reading frames one by one.
- **Never edit a generated file** (`*_generated.*`, `standalone_natives.yml`): change its source and regenerate. A new ctest or a deleted
  fixture needs `cmake -S . -B build/native` first (CMake globs).

## 3. The machine

i5-12600 (12 threads), 15 GB in WSL. pytest runs `-n auto`; builds and ctest take `-j"$(nproc)"`.

- Gates use `min(cores/2, RAM/1.5 GB)` = 6 Wine workers (`.tools/wineprefix-head-w00..w05`, `build/gw/00..05`) and 3 CPU jobs.
- **Never at once:** two `gates full`; a retail run, a capture or gates while fuzz jobs run (they share `.tools/wineprefix-headless`, and a
  retail run's `wineserver -k` kills the others); an edit of `tony/` or a source while a gate or a mutation run is going.
- Every Wine run fails: a leftover `THawk2.nocd.exe` or Wine processes from a crashed run (`scripts/play/wine/kill_trace.sh`,
  `scripts/play/wine/killgates.sh`, `scripts/play/wine/kill_probe.sh`).

## 4. Where files go

- **`build/`** is generated output: the native and hook builds, gate state (`build/gw`, `build/gates`), session runs and images the tests read
  (`build/sessions`, `build/standalone-*`), the extracted disc and assets, the helper scripts' outputs (`build/play/<topic>/`), and one-off
  probes in `build/<name>/`. Delete only what you made this session; never clear `build/` or `.tools/` wholesale.
  Two caches are always safe to delete: `build/pytest-cxx/` (the objects and tools the tests compile, `tests/cxx_cache.py`) and
  `build/objdump-cache/` (the retail disassembly `hooks verify` and its tests read, `tony/hooks.py`).
  Freeing disk, and which `build/` folders the tests read: `docs/working/HARNESS.md`.
- **A helper you will use again** goes in `scripts/play/<topic>/` with a line in its README. A recurring check becomes a test or a `tony` command.
- **Knowledge** that outlives the session goes in the plan's Standing facts, in this file's sections (a trap that generalises), or in the
  area's doc in `docs/`. Not in chat only.

## 5. Finishing a milestone

1. Narrow checks while working: the unit test of what changed, `tony hooks smoke` (~35 s after a hook build), `launcher_core` ctest for launcher work.
2. **Gate depth follows the change.** Players run only the x86-64 build; the 32-bit build exists because retail `THawk2.exe` is 32-bit, so it is
   the harness that checks ported functions inside the retail process.
   - `tony gates feature` (~1.5 min; 30 s with nothing to rebuild): a player-facing change behind an option that is off by default (the launcher,
     the GL backend `src/hal/`, HUD, sound, options, docs). It builds, installs and plays the 64-bit release under Wine with the defaults and, with
     `--env OT_X=value ...`, with the new option on; compares the 64-bit standalone with retail on one boot and one Warehouse run; ctest, the
     changed tests, Linux.
   - `tony gates quick` (~1.5 min) while porting: the 32-bit hooked build in the retail process.
   - `tony gates full` (~9 min) when a ported function in `src/runtime/`, a `match/` or `re/` file, or anything that changes the draw stream changed.

   Start it with `run_in_background` and watch `build/gates/status.txt` for `exit [1-9]`, `aborted`, `DONE` (the `fault-*` controls print `exit 1`
   by design; the parent step counts). A step that fails: `docs/working/HARNESS.md` (known flakes, `--only PREFIX` reruns, where the time goes).
3. Before committing matching work: `tony verify --all` and `pytest -q` (`docs/SLICE_WORKFLOW.md`). `pytest -q` skips the Wine tests
   (`OPENTONY_WINE_TESTS=1`: `docs/working/HARNESS.md`).
4. **Install to the person's test install, unasked, at the end of every finished item** (any change, not only one a player sees; a gate's own
   install does not count), and say so in the final message: `bash tony.sh release install --to <test install>` (the path is in `AGENTS.local.md`).
   It runs `tony hooks build --arch 64` first, as `release package` does (`--no-build` skips that). The launcher must be closed (it holds
   `Build\SDL3.dll`; an install with it open stops half-way). Install replaces `Build\`, `Licenses\`, the launcher and `README.md` and never touches
   `Config`, `Data`, `Saves`, `Mods`, `Screenshots`, `Logs`; an emptied folder is made whole with `--game-files <folder with THawk2.exe, ALL.PKR, Music, med/Movies>`.
5. **Write it down:** the plan's status (replace, do not append) and new Standing facts. For a feature plan, one short line in its own Milestone log.
   Play-mode fixes get no log line: the commit message carries what changed, the checks with their counts and what the person should look at in play
   (`Complete\Original Decomp Plans [complete].md\PHASE_6_LOG[complete].md` is a frozen archive). `plans\OPEN_ITEMS.md` holds open items only (bugs, unbuilt milestones of closed plans, what waits for the person's play): add a line for an unfinished bug or ask, delete it when fixed.
   A trap that generalises goes in the `docs/working/` section it belongs to. Say "waiting for the person's play" when only they can confirm it.
   Facts about code that was reverted: the commit that holds it and only what the code does not say (addresses found, what was never checked).
   **Closing a plan** (the person's close-out play passed): move the Standing facts a later session needs into the area's doc in `docs/` (the
   plans folder is not versioned, so anything only there is lost when the plan is archived), move what it leaves open to `plans\OPEN_ITEMS.md`, then rename the plan `NAME[complete].md` and move it to
   `plans\Complete\`.
6. **Commit unasked** at the end of every session and at any stopping point; push only when the person says so. This repository only: the plans
   folder is not a Git repository (never `git init` it or commit there). Stage files by name; `.claude/`, `AGENTS.local.md` and new fixtures stay out.
   No force-push, no skipped hooks. The pre-commit hook (`scripts/git-hooks/pre-commit`, on through `git config core.hooksPath scripts/git-hooks`)
   refuses those files, a dropped executable bit (`tony.sh`, `run.sh`), a whole-file line-ending change and a Ruff error in staged Python under
   `tony/`, `tests/`, `scripts/`. GitHub's "Python checks" runs `pytest -q` and `ruff check tony tests scripts` on every push: a one-off probe
   script in `scripts/play/` is held to the same rules (`subprocess.run(..., check=False)`, `with open` or `Path.read_bytes`, no bare
   `except Exception`). Before pushing, `.tools/venv/bin/ruff check tony tests scripts` must pass.
