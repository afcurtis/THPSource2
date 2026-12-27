# THPSource2 launcher: Debug mode and diagnostics

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## How each one works

- **Debug mode** (System > Detailed logging, `[Launcher] DebugMode`, off by default; the launcher sets `OPENTONY_DEBUG=1`, `opentony.exe` reads it). On: `Logs\runs` keeps the newest 100 normal and 200 crashed
  folders, and the game runs with `OT_TEXTURE_DUMP=Data\TextureDump`
  (every texture it draws, and the census), `OT_TEXTURE_PACK_LOG=1` (run.txt: which textures a pack replaced or missed; a key logged `missed` and then `replaced` got its picture from the worker thread a few frames late) and `OT_DIAG=1` (the frame times by scene, slow frames, scene summaries, the driver's messages, the light profile: "Diagnostics" below). Off: the newest 10 of each
  are kept and the game runs with `OT_DIAG=light` (Windows; below). `sessions.txt` gets a line for every run in both; `notes.txt` and `crashes.txt` are no longer written (2026-12-27). Both modes
  write `run.txt`, `opentony.log`, `input.txt`, `build.txt`, `result.txt` and, on a hang, `watchdog.txt` and `hang.dmp` (`hang.txt` on Linux, docs/LINUX.md) to the run's folder. A variable already set in the environment (`OT_TEXTURE_DUMP`) still wins.

- **Tricks that did not come** (always on, at most 200 lines a run, `src/runtime/trick_trace.hpp`): `trick input: grab pressed in the air, no trick in 0.5 s: ...` with the direction, the state and the
  pad history as the matcher saw it, and `trick: NAME over after N ticks without points` for a trick whose animation started and that ended before its points (a special manual left inside its first 0.6 s, as in
  retail). In `run.txt`; the keys themselves are in `input.txt`. For a player's "nothing happens" or "no points": ask for both files.

## Diagnostics

With Debug mode on, `opentony.exe` sets `OT_DIAG=1` and the game writes what a performance or troubleshooting question needs into the run's folder, so one played
session answers it without a second run with a timer added (`src/hooks/kits/standalone_diag.cpp`; the rules, testable on their own, `diag_frames.hpp` and
`opentony_diag_frames_test`). It reads the game's words and never writes one, so the run is the same run. `scripts/play/perf/session_report.py <run folder>` sums it up.

- **`OT_DIAG=light`**, every run without Debug mode: the scenes, slow frames and summaries below, and a `diag: N fps` line every 10 s; not the half-second lines (4 to 9 MB
  an hour; the frame counter's `OT_FPS=1` adds none here, `OT_FPS=log` does), the driver's messages (never measured on a weak PC's driver) or the profile, and no clock around each draw: the draws' time is in `game drawing`, not `video calls`, and `longest call` never names one. `OT_DIAG=0` turns it off.
- **The FPS log** (the `video: fps` and `video: frame split` lines every half second, as `OT_FPS=log`; "Frame rate" above) without the counter drawn, each `video: fps`
  line ending in `| scene <label>`.
- **Scenes.** What a frame rate is judged against: `menu` (the front end, 30 fps by design), `loading`, a level being played (`School II single`, `Hangar career`,
  `New York City free skate`, with `demo`, `replay` or `(2 players)` when so). From the stats collector's words (`0x0056a8d0` the loop's exit, `0x0056a858` the player,
  `0x0056a898` the level, `0x00533f38` the mode; read through `ot_standalone_scene_words`). A pause is not a new scene: its frames are counted apart (the pause menu
  runs at the menus' 30 fps). A `diag: scene N: <label>` line at each change gives the frame number, the seconds since the start, the scene's first frame (a load ends
  in it) and the memory: the video memory where the driver says (`GL_NVX_gpu_memory_info`: free of total, evictions; `GL_ATI_meminfo`: free) and the process's commit
  charge and peak working set. The video memory is a `glGet`, which waits for the driver's thread, and that thread is 50-120 ms behind just after a load, the very frame a scene changes in: it is read every 2 s in an ordinary frame at least 60 frames into a scene, and a scene line shows the last reading with its age (`read 1.2 s before`). (Asked at the scene change, it made the 50-60 ms "game update" the diagnostics reported after every level's load until 2026-12-01.)
- **Slow frames.** A played frame that took at least twice the median of the last 64 played frames, and at least 16.7 ms (at 120 fps: 16.7 ms; in the menus 67 ms),
  and every scene's first frame over 16.7 ms, gets a `diag: slow frame` line: the game's update (and the limiter's wait), its drawing, the backend's calls (the
  texture calls, textures made and updated, draws), the present and the swap, **the backend call that took longest** (`texture_create`, `draw`, ...), what the
  backend did in it (mip chains, pack pictures, shaders compiled, driver messages, with their times) and the 12 frames before it. At most 60 a scene; the rest are
  counted in the summary.
- **A scene's summary** when it ends and at exit (`diag: scene N end`): the frames and seconds (played, paused), the played frames' median, 95th and 99th percentile
  and longest, how many took over 8.8 ms (a 120 fps frame and its jitter), 16.7 ms and 33 ms; the mean split of a played frame and the GPU's time; the first frame,
  the slow frames, textures made and updated, mip chains, pack pictures, shaders and driver messages in the scene; the memory at its start and its end. A scene of
  under 30 frames with nothing slow gets its first line only.
- **The driver's messages** (`KHR_debug`, or `ARB_debug_output`, which speaks only in a debug context): asked for asynchronously, so the game never waits for them
  (`GL_DEBUG_OUTPUT_SYNCHRONOUS` would take NVIDIA's threaded optimisation away), every severity but the notes (NVIDIA sends a note for each buffer it places). Each
  is counted (errors and performance warnings apart); the first of each kind is printed as `diag: driver message (frame N, <scene>): <type> <severity> #<id>: <text>`.
  The backend sends one message of its own at the start (`marker low #1: THPSource2: the driver's messages reach run.txt`), so a run shows the way works.
  `glGetError` is never asked per frame: it waits for the driver too.
- **The light profile.** The game's thread sampled every 10 ms (`OT_DIAG_PROFILE=<ms>`; the `OT_PROFILE` sampler, "Frame rate" above), each stack counted under the
  scene it was taken in, and written to `profile.txt` in the run's folder as each scene ends (by the sampler's own thread), with a `profile:` line in run.txt giving
  the time the sampling held the game's thread (its own cost) and the leaf's share by module (the game's DLL, the GL driver, ntdll). `scripts/play/perf/profile.py <run>\profile.txt --dir <the Build folder of the same build> --scene "School II"`
  names the functions (the shipped DLLs keep their symbols). `OT_PROFILE=<file>` (every sample, 1 ms apart) replaces it.
  The sampler suspends the game's thread, so code on that thread ends the process with `leave_process` (`standalone_exit.hpp`), never `ExitProcess`: a sampler ended
  in mid-sample left a windowless process that taskkill could not end.
- **Which build.** `tony hooks build` writes `build_info.txt` beside the programs (the commit, how many tracked files had changes, the time); the release ships it in
  `Build\`, and `opentony.exe` copies it into every run's `build.txt`, followed by the game's environment: every `OT_`, `OPENTONY_` and `XTR_` variable it ran with,
  the user's profile folder written as `%USERPROFILE%` (on Linux the home folder, as `~`).

The cost: every frame is timed (the FPS log's timers) and the scene's words are read; the times include it. Measured headless (School II at 120 fps under Wine
and llvmpipe, `perf/compare.py` over the heavy half seconds, two rounds each): the FPS log alone 8.56 and 8.75 ms a frame; the diagnostics without the light profile
8.52 and 8.66, without it and the driver's messages 8.69 and 8.82 (no cost that the noise shows); with the light profile every 4 ms 9.30 and 9.51 (a sample under
Wine suspends the thread through the wineserver, about 0.3 ms), hence 10 ms. On the real GPU (Windows 11, RTX 5070 Ti, School II at 120 fps in a 1280 x 720
window with the texture pack, `perf/windows_rig.sh`, the busy part of a frame by `perf/windows_compare.py`): the FPS log alone 2.72 and 2.72 ms of the 8.33, the
diagnostics 2.96 and 2.76, with the profile every 4 ms 2.97; still 120 fps with 5.3 ms of the limiter's wait left. A sample holds the game's thread about 0.05 ms
there: 0.46% of a scene at 10 ms, 0.95% at 4 ms. Numbers taken with Debug mode on are comparable with each other and with an `OT_FPS=log` run.

## `game: ASSERT` lines

The game's own assertion helper (`M3dUtils_InBetween`) logs and carries on. The original's own:

- every run: `trig.cpp(2814): Failed to turn reverb on` (retail's reverb switch 0x004e8c10 is a stub that returns 0) and
  `trickdb.cpp(1335): %s not four bits!` (also in `boot-career-hangar`, which the gates hold equal to retail);
- on those levels (checked against retail's log, 12-03): `powerup.cpp(329): Bad powerup type` loading Warehouse (3) and Downhill Jam (11), their
  first-game pickup types 0x15..0x17 that this game's switch has no model for (hidden in both); `Playing unloaded sound N`, a sound number empty in
  the level's bank table, which the original cannot play either (a surface's roll sound the level's banks leave out repeats it every frame: 33 in
  School II, 0 in Chopper Drop).

Retail writes its prints, numbers filled, to `THPCERR.LOG` beside the exe (`build/disc/files/SETUP/data`, each gate worker's
`build/gw/NN/disc/SETUP/data`): `scripts/play/retail/level_log.sh`; a level's sounds: `scripts/play/retail/bank_table.py`. Our log fills a format's
numbers only when the port passes them (`log_line(format, value)`, as `SFX_PlayX` does). The file and line are the last ones stamped, not always the
assertion's own: `m3dcolij.cpp(613): Divide by zero in CQuadBit::OrientUsing` was the shadow quad (`Object_SpriteUpdate`).

## The launcher's own frames

`THPSource2.exe --page PAGE [--keys dd] [--pace 60] --time-frames SECONDS FILE` writes a summary line (work: all of a frame but the wait for the screen; CPU of one core) and a line a frame,
the first two seconds left out of the summary (`app/frame_times.hpp`); `--keys` come one a second. On Windows from WSL: `scripts/play/perf/launcher_times.sh`. A locked PC shows about four frames
a second: `PACE=60` there.

Measured 2026-12-26 (i5-12600, RTX 5070 Ti, PC locked, so paced at 60): Home 1.4 ms of work a frame and 11 % of one core, Settings > Player 1.2 ms, the deck page 0.6 ms, Progress 3.3 ms. File lookups
(`ps1_levels_imported` 8 times a frame on Home, `skater_model_file`, `skater_styles`, `describe_deck`) are about half of Home's 1.4 ms: 0.05 to 0.2 ms each on Windows, and only slow under Wine with
`Data` on `/mnt/c`. **Not cached on purpose:** nothing to gain a player sees, and a stale skater, style or deck to lose. Opening a page costs once: the deck page 0.17 s (`load_decks`), Progress 0.09 s.
