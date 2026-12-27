# Run logs

Agent notes: what the launcher and `opentony.exe` write to `Logs\`. The player-facing README is `docs/PLAYING.md`.

All in `Logs\`. By default the newest 10 normal and 10 crashed or hung run folders are kept; **Detailed logging** (the launcher's System tab, Debug mode) keeps 100 and 200. `sessions.txt` lists every run.
System > Support > Zip last run zips the newest run's folder into `Logs\reports\`. A run that crashes or hangs is zipped into `Logs\reports\` from the launcher's red panel, with a box for what you were doing.

| File | What it holds |
|---|---|
| `sessions.txt` | one line per run: time, NORMAL QUIT / CRASH (exit code) / HANG SUSPECTED, seconds played, the build's date, its folder, and the last error line |
| `runs\<date_time>_NORMAL-QUIT`, `_CRASH-<exit code>`, `_HANG-SUSPECTED-then-quit` | one folder per run (below) |

Inside a run folder:

- `run.txt`: everything the game printed
- `run.txt`'s `screen:` lines (`src/hooks/kits/screen_trace.hpp`), for a screen that flickers or goes black: the display, its rate, HDR, full screen or not, the swap interval
  in force; the programs that started the game; overlays loaded into it; the frame rate each time it changes by half; at exit the frames shown, late and held back
- `input.txt`: every key, pad button and window event (focus, full screen, size, display and HDR changes) with its time in seconds and the input poll it fell in (the evidence of what was pressed; `scripts/input_log_to_script.py` turns it into a headless replay)
- `build.txt`: date and size of the program files that ran, the commit they were built from, and the game's settings as it read them (the `OT_` variables)
- `profile.txt`: (Debug mode) where the game's time went, level by level; `run.txt` then also has the half-second frame lines and the driver's messages; the frame rate every 10 s, slow frames and a summary of each level are in every run on Windows (docs/LAUNCHER.md, "Diagnostics")
- `result.txt`: this run's `sessions.txt` line
- `watchdog.txt`, `hang.dmp`: only after a hang (the game pumped no events for 60 s); `hang.dmp` (a minidump) holds every thread's stack. The game is left running.

With Debug mode, set `OPENTONY_KEEP_LOGS=0` to keep none of the normal folders. Please also note the screen and time of
anything odd that does not crash or hang.
