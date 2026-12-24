# Harness: a gate or test fails, gate timing, disk

Read when a gate step or a test fails for a reason the change does not explain, to speed up the gates, or to free disk. `docs/WORKING.md`
section 5 says which gate to run.

## A gate step fails

Rerun the step alone with `tony gates <tier> --only PREFIX` before reading code. Known causes:

| Symptom | Cause / do |
|---|---|
| `could not translate path for Wine`; a `fault-*` control fails | flake: `--only PREFIX` |
| `Xvfb failed to start`, `Server is already active for display 9N`, `timed out waiting for Xvfb display metadata`, `no session.done` over a run of `session/` steps | a leftover Xvfb of an earlier run holds a worker's display (94 to 99; seen 2026-12-23, a day old: 117 steps down): with no gate running, `pgrep -a Xvfb`, kill it by PID, then `--only PREFIX` |
| `WARNING smoke/session passed only on a later attempt` in `build/gates/logs/smoke_session.log` | the intermittent smoke failure of 11-17..11-19 (4/4 clean on 11-27). A failed attempt keeps its run folder, processes and X lock files in `build/gates/smoke-failures/<time>-<attempt>`; the step tries once more (a hook that crashes the front end fails both). Fails in one go every time: run the lanes apart, `gates full --only smoke session standalone parity` and `gates full --only native-build ctest verify-all pytest selftest replay32 hooks-build-64`. **Seen before 12-09; delete this row if not seen again by 2026-12-23.** |
| `smoke/session` fails repeatedly | orphaned Wine `services.exe` from an earlier run: kill them by PID, rerun. **Seen before 12-09; delete this row if not seen again by 2026-12-23.** |
| `linux-smoke`: `CRASH ... access of (nil)` in `MathKit::matrix_set_translation` after `NETGAME_SetupPlayer` | seen once 12-07; passed on `--only linux-smoke` |
| `native-default DIVERGE ... first block 2 @ 00544000 record 3` in all four `session/boot-*` at once, every other variant MATCH | seen once 12-05; passed on `--only` reruns |
| `warehouse-idle: DIVERGE`, 0 frames differ, only `block   2 @ 00544000` from record 0 | the retail side varies from run to run (41 bytes of its image differed between two captures, the standalone's none; 2026-12-24, twice, with other sessions building); rerun the step with `--only` |
| Every run of one worker fails, Xvfb says `Server is already active for display 97` | a program that is not the gate's holds that display (workers take `:99` down to `:94`): leave it, and run the gate with `OPENTONY_LAST_DISPLAY=90` (displays `:90` down to `:85`). |
| Xvfb log: `_XSERVTransSocketCreateListener: failed to bind listener`, `Mode of /tmp/.X11-unix should be set to 1777` | harmless: WSLg's read-only `/tmp/.X11-unix`; Xvfb listens on the abstract socket. Runs outside the workers take displays from `:100` up (`workers.xvfb_display_args`) |
| A step on worker 00 fails at once or with `no session.done` | was `tests/test_gates.py` ending the real worker 00 while pytest ran beside the Wine lane; fixed 12-09 (the tests replace `workers.release`). Back after 12-09: a different cause |

## A test fails

- **Wine tests:** `pytest -q` skips them. With `OPENTONY_WINE_TESTS=1` under `-n auto` they share one headless prefix and the `boot-*` cold-boot
  comparisons fail with `no session.done` or diverge from delivery 2: run them `-n 0`, or a file at a time.
  `test_standalone_spike.py::test_a_process_without_the_retail_image_answers_like_retail_on_a_career_image` failed at HEAD on 11-25 (`0 refused`).
- **`test_xref_scope`, `test_oos_seams`, `test_neighbour_scan`** read `build/xref/features-canonical.json` (`tony xref features`, 14 s): rerun it after
  the Ghidra project changes. A function no unit claims then fails `test_xref_scope`: place it in a `re/xref/milestones.yml` range.

## Where the gate time goes

`gates full`, 12-09: 546 s. The Wine lane is the floor, ~3,100 worker-seconds on 6 workers (5 sessions x 7 variants, 9 parity scenarios x 5,
7 standalone64 boots, 9 standalone64 Warehouse runs); the CPU lane (pytest ~100 s, replay32 110-280 s, selftest, verify-all) ends first. A step's
start time is its log's mtime (`build/gates/logs/`) less its seconds in `build/gates/summary.json`.

Decided 12-12, not doing: one `fault-*` control per tier instead of one per scenario (saves ~14 runs of ~40 s; each control proves its own
scenario's comparison can fail, and masks differ by scenario), and reusing a retail reference run across steps when the hooks DLL and scenario are
unchanged (the cache would have to key on every input of a retail run: prefix, environment length, disc). Revisit only if `gates full` time
starts to limit work.

## Disk

`build/` holds the gates' state and images the tests read: delete only what you made, or what is listed safe here.

- Always safe: `build/pytest-cxx/` (`tests/cxx_cache.py`), `build/objdump-cache/` (`tony/hooks.py`).
- `build/sessions/runs/` folders whose label no tracked file names and no scenario prefixes, older than 2 days. Keep `spike-*`,
  `standalone-*-retail`, `mod-overlay-test` (tests read them).
- Gate workers' F9 screenshots (`SCR*.bmp`) were 11 GB on 12-09; `session_run` now clears them before each run.
