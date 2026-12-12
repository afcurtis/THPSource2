# THPSource2 agent instructions

THPSource2 runs Tony Hawk's Pro Skater 2 (PC) on its own executable: the retail `THawk2.exe`'s functions ported to C++ in `src/runtime/`, on
an SDL3 platform layer, started from a launcher. The person prompts in chat and plays the builds; they do not read the code or these docs.

Read `docs/WORKING.md` whole at the start of every session: how a session runs, which doc the task needs, gates, shipping to the test
install, committing. Then `AGENTS.local.md` if it exists (untracked, per machine): the plans folder, the test install, local rules.

The tools run inside WSL on `~/THPSource2`. Python is `.tools/venv/bin/python`; tony is `bash tony.sh` or `.tools/venv/bin/tony`.
Never clear `build/` or `.tools/` wholesale: gate state, session images the tests read and one-off probes live there.

`match/`, `re/` and `src/runtime/` have their own rules: `docs/SLICE_WORKFLOW.md` before changing them.
