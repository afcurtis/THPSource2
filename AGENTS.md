# THPSource2 agent instructions

## Start here

Read `docs/WORKING.md` at the start of every session: how a session runs, which doc a task needs (`docs/working/FEATURES.md` for
launcher, graphics, sound, options and mods; `docs/working/RECONSTRUCTION.md` for ported functions), gates, shipping to the test install,
and committing. Then read `AGENTS.local.md` if it exists (untracked, per machine): where this machine keeps the person's plans and project
log, the test install, and any local rules. A prompt like "do milestone W2 of weather.md" means `plans\weather.md` in that plans
folder, that milestone only. Reusable helper scripts are in `scripts/play/` (index in its README).

Commands from the Windows tools into WSL: put anything with `$`, quotes, loops, pipes or heredocs in a script file and run
`wsl.exe -d Ubuntu -- bash /path/x.sh` (inline, `wsl.exe` strips `$VAR` and mangles quotes and backslashes). Search with the Grep and Glob
tools, not a shell `grep -r`/`find`/`du` over `\\wsl.localhost` (minutes). Python is `.tools/venv/bin/python`; tony is `bash tony.sh` or
`.tools/venv/bin/tony`. Never clear `build/` or `.tools/` wholesale: gate state, session images the tests read and one-off probes live there.

## Reconstruction

Before changing `match/`, `re/`, or `src/`, read and follow the operational
quick start in `docs/SLICE_WORKFLOW.md`. Detailed policy lives in
`docs/RECONSTRUCTION_WORKFLOW.md`; exact matching status rules live in
`match/POLICY.md`. Do not redefine those rules elsewhere.

In particular, never mark a naked inline-assembly block as semantic `cpp`; use
the status required by `match/POLICY.md`.

Before committing matching work, run:

```bash
tony verify --all
pytest -q
```

`tony verify --all` must report a byte-identical rebuilt executable and reject
misclassified `vc6_asm`/`cpp` sources.

Gate depth follows the change. Players run only the x86-64 build; the 32-bit build exists
because retail `THawk2.exe` is 32-bit, so it is the harness that checks ported functions inside
the retail process.

- `tony gates feature` (about 4 minutes) for a player-facing change behind an option that is
  off by default: the launcher, the GL backend (`src/hal/`), HUD, sound, options, docs. It builds the
  64-bit release, installs it and plays it under Wine with the defaults and, with
  `--env OT_X=value ...`, with the new option on; it compares the 64-bit standalone with retail on
  one boot and one Warehouse run; ctest, the changed tests, Linux.
- `tony gates quick` (about 2 minutes) while porting: the 32-bit hooked build in the retail process.
- `tony gates full` (about 15 minutes) when a ported function in `src/runtime/`, a
  `match/` or `re/` file, or anything that changes the draw stream changed.

The retail fixtures (`re/evidence/fixtures/`) are not tracked: never `git add -f` one (`re/evidence/fixtures/README.md`).

Use the whole machine for verification: `pytest` runs on all cores by default
(`-n auto` in `pyproject.toml`; `-n 0` for a serial debug run), and native
builds and `ctest` take `-j"$(nproc)"`. Run long verification in the
background alongside other work.
