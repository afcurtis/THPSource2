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
| The launcher: a setting, a page, setup and import, updates, Console mode, Split Screen, trick sets, the upscaler, scores, stats, diagnostics | `docs/working/FEATURES.md`, the index `docs/LAUNCHER.md` (layout, how settings become `OT_*` variables, which file has which area), then only that area's file in `docs/launcher/` (the settings table: `settings.md`) |
| Porting or changing a retail function's port (`src/runtime/`), a scenario that diverges | `docs/working/RECONSTRUCTION.md`, `docs/SLICE_WORKFLOW.md` |
| `match/`, `re/` | `docs/SLICE_WORKFLOW.md`, `match/POLICY.md` |

3. Helper scripts are in `scripts/play/`, a folder per topic (`qs/`, `shots/`, `replay/`, `fuzz/`, `perf/`, `wine/`, `retail/`, `port/`,
   `capture/`; index: `scripts/play/README.md`). A script path in an old note (a milestone folder under `build/` or
   `scripts/play/`) predates the 2026-12-09 sort: the README's "Old paths" says how to find where it went.

## 2. Running commands

The tools (Bash, Grep, Read) run inside WSL on `~/THPSource2` directly (VS Code Remote-WSL). Long runs (> 1 minute: builds, gates, fuzzing,
pytest) go in a `run_in_background` call.

- **Python and tony:** `.tools/venv/bin/python`, `.tools/venv/bin/tony` (or `bash tony.sh ...`: it is committed executable, but a Windows-side edit can drop the bit, so never commit a mode change
  to it). Same for `run.sh`. There is no `python`/`pytest` on WSL's PATH.
- **Line endings:** the index is LF. Check `git diff --ignore-space-at-eol` and `git ls-files --eol` before a commit; `tony hooks generate` may rewrite
  `kit_abi.h` with CRLF (`git checkout` it). `scripts/play/repo/eol.sh` lists files that differ only by line endings. A script that reads and rewrites a file in text mode turns a CRLF file into LF (check `git ls-files --eol` first: `standalone_options.cpp` was CRLF once, LF since): open with `newline=''`, and check `git ls-files --eol -m` and `git diff --stat` for a whole-file change.
- **Killing:** by PID only. `pkill -f NAME` inside `bash -c` kills its own shell and `while pgrep -f NAME` matches itself: wait on a done-file.
  A script named `dis.py` / `bisect.py` shadows a module: pick another name.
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
  Disk (12-09): build/ 21 -> 9 GB by deleting the gate workers' F9 screenshots (`SCR*.bmp`, 11 GB; `session_run` now clears them before each run)
  and 867 one-off `build/sessions/runs/` folders (1.2 GB) that no code names, older than 2 days. Safe again the same way: a run folder whose label no
  tracked file names and no scenario prefixes. Keep `spike-*`, `standalone-*-retail`, `mod-overlay-test` (tests read them).
  `build/xref/features-canonical.json` (`tony xref features`, 14 s) is what `test_xref_scope`, `test_oos_seams`, `test_neighbour_scan` read: rerun it
  after the Ghidra project changes; a function no unit claims then fails `test_xref_scope` (place it in `re/xref/milestones.yml` ranges).
- **A helper you will use again** goes in `scripts/play/<topic>/` with a line in its README. A recurring check becomes a test or a `tony` command.
- **Knowledge** that outlives the session goes in the plan's Standing facts, in this file's sections (a trap that generalises), or in the
  area's doc in `docs/`. Not in chat only.

## 5. Finishing a milestone

1. Narrow checks while working: the unit test of what changed, `tony hooks smoke` (~35 s after a hook build), `launcher_core` ctest for launcher work.
2. **Gate depth** (`AGENTS.md`): `tony gates feature` (~1.5 min; `--env OT_X=1` plays the release with the new option on as well) for the launcher, the GL
   backend, HUD, sound, options or docs behind an off-by-default option; `tony gates quick` (~1.5 min) while porting; `tony gates full`
   (~9 min) when a ported function in `src/runtime/`, `match/`, `re/` or the draw stream changed. Start it with `run_in_background` and watch
   `build/gates/status.txt` for `exit [1-9]`, `aborted`, `DONE` (the `fault-*` controls print `exit 1` by design; the parent step counts).
   - Where the time goes (12-09, `gates full` 546 s): the Wine lane is the floor, ~3,100 worker-seconds on 6 workers (5 sessions x 7 variants, 9 parity
     scenarios x 5, 7 standalone64 boots, 9 standalone64 Warehouse runs); the CPU lane (pytest ~100 s, replay32 110-280 s, selftest, verify-all) ends
     first. A step's start time is its log's mtime (`build/gates/logs/`) less its seconds in `build/gates/summary.json`. Fixed 12-09: linux-build
     recompiled everything each run (280 s, the critical path of `feature` and `quick`; now ~5 s), and the hooks chain waited behind ctest for a
     CPU slot (Wine lane began at 52 s). Not taken (needs the person): one `fault-*` control per tier instead of one per scenario (~14 runs of
     ~40 s), and reusing a retail reference run across steps when the hooks DLL and scenario are unchanged.
   - Known flakes: `could not translate path for Wine`, a `fault-*` control: rerun with `--only PREFIX`.
   - `timed out waiting for Xvfb display metadata`, `no session.done` over a run of `session/` steps: rerun with `--only PREFIX`. **Seen before 12-09; delete if not seen again by 2026-12-23.**
   - `gates full` in one go stopped at `smoke/session` now and then from 11-17 to 11-19; it passed in one go 4 times out of 4 on 11-27. A failed smoke attempt now
     keeps its run folder, the processes and the X lock files in `build/gates/smoke-failures/<time>-<attempt>`, and the step tries once more (a hook that crashes the
     front end fails both). A `WARNING smoke/session passed only on a later attempt` in `build/gates/logs/smoke_session.log` is that intermittent failure: look at
     the kept folder. If it fails in one go every time again, run the two lanes apart, `gates full --only smoke session standalone parity` and
     `gates full --only native-build ctest verify-all pytest selftest replay32 hooks-build-64`. **Seen before 12-09; delete if not seen again by 2026-12-23.**
   - Until 12-09 the stopped-step tests of `tests/test_gates.py` ended the **real** worker 00 (`wineserver -k` in its prefix, `pkill Xvfb :99`) whenever pytest ran
     beside the Wine lane (every `gates full`; `quick`/`feature` when `tony/gates.py` changed): a step on worker 00 failed at once or with `no session.done`. The
     tests now replace `workers.release`. A flake above that comes back after 12-09 is something else.
   - `xvfb-run: _XSERVTransSocketCreateListener: failed to bind listener` and `Mode of /tmp/.X11-unix should be set to 1777` in an Xvfb log are WSL's read-only
     `/tmp/.X11-unix` (WSLg): harmless, Xvfb listens on the abstract socket. Runs outside the workers take displays from `:100` up (`workers.xvfb_display_args`).
   - Orphaned Wine `services.exe` from an earlier run can fail `smoke/session` repeatedly: kill them by PID, rerun. **Seen before 12-09; delete if not seen again by 2026-12-23.**
   - `linux-smoke` with `CRASH ... access of (nil)` in `MathKit::matrix_set_translation` after `NETGAME_SetupPlayer` (12-07): passed on an `--only linux-smoke` rerun.
   - `native-default DIVERGE ... first block 2 @ 00544000 record 3` in all four `session/boot-*` steps at once, every other variant MATCH (12-05, a change gated only above 30 fps): passed on `--only` reruns.
3. Before committing matching work: `tony verify --all` and `pytest -q` (`AGENTS.md`).
   - `pytest -q` skips the Wine tests. With `OPENTONY_WINE_TESTS=1` they run under `-n auto` on one shared headless prefix at once, and the
     `boot-*` cold-boot comparisons fail with `no session.done` or diverge from delivery 2: run them `-n 0`, or a file at a time.
     `test_standalone_spike.py::test_a_process_without_the_retail_image_answers_like_retail_on_a_career_image` fails at HEAD (`0 refused`, 11-25).
4. **Ship to the person's test install** when the player can see the change: `bash tony.sh release install --to <test install>` (it runs
   `tony hooks build --arch 64` first, as `release package` does; `--no-build` skips that) (the path is in `AGENTS.local.md`). The launcher must be closed (it holds `Build\SDL3.dll`; an install
   with it open stops half-way). Install replaces `Build\`, `Licenses\`, the launcher and `README.md` and never touches `Config`, `Data`, `Saves`,
   `Mods`, `Screenshots`, `Logs`; an emptied folder is made whole with `--game-files <folder with THawk2.exe, ALL.PKR, Music, med/Movies>`.
5. **Write it down:** the plan's status (replace, do not append) and new Standing facts. For a feature plan, one short line in its own Milestone log.
   Play-mode fixes get no log line: the commit message carries what changed, the checks with their counts and what the person should look at in play
   (`Original Decomp Plans [complete].md\PHASE_6_LOG[complete].md` is a frozen archive). `plans\OPEN_ITEMS.md` holds open items only: add a line for an unfinished bug or ask, delete it when fixed.
   A trap that generalises goes in the `docs/working/` section it belongs to. Say "waiting for the person's play" when only they can confirm it.
6. **Commit unasked** at the end of every session and at any stopping point: this repository, and the plans folder when its docs changed. Stage
   files by name; `tony.sh` (mode only), `.claude/`, `AGENTS.local.md` and the fixtures stay out. No force-push, no skipped hooks.
