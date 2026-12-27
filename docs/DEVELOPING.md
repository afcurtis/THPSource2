# Developing THPSource2

How the code is laid out, and where to read more. To build and run the game, start with [BUILDING.md](BUILDING.md). For pull requests, see
[CONTRIBUTING.md](../CONTRIBUTING.md).

## How it works

THPSource2 is the PC version of THPS2 with its code rewritten in C++, function by function, from the original `THawk2.exe`. It has three parts:

- **The launcher** (`THPSource2.exe`) holds the settings, imports the player's game files and starts the game. It passes settings to the game as `OT_*`
  environment variables.
- **The game** (`opentony.exe` and the files beside it in `Build`) is the rewritten code. It reads its tables and text once from the player's
  own `THawk2.exe`, and its levels and models from `ALL.PKR`.
- **The platform layer** handles the window, graphics, sound and controllers, on SDL3 and OpenGL.

New features sit behind options, so with them off the game can still be compared with the original, frame by frame.

The project grew out of OpenTony, so some names remain: `opentony.exe`, the `tony` command, `OT_*` and `OPENTONY_*`.

## Layout

| Folder | |
|---|---|
| `src/runtime/` | the game's code |
| `src/launcher/` | the launcher |
| `src/hal/` | the platform layer: video, sound, input |
| `src/hooks/` | the game's programs, options and mods, and the test build that runs inside the original game |
| `src/platform/`, `src/linux/` | what the Linux build needs |
| `match/` | sources that must compile to the original's exact bytes |
| `re/` | what is known about the original: addresses, types, evidence, pinned tool versions |
| `tony/` | the `tony` command, in Python |
| `tests/` | the Python tests. C++ tests sit beside the code they test |
| `scripts/play/` | helper scripts for screenshots, replays and profiling |
| `game/` | your own game files. Never committed |
| `build/`, `.tools/` | build output and downloaded tools. Never committed |

## Which doc to read

Apart from this page and the build guide, these are detailed working notes. Search them for what you need rather than reading them through.

| Working on | Read |
|---|---|
| The launcher | [LAUNCHER.md](LAUNCHER.md), an index to `docs/launcher/` |
| A new option or feature | [working/FEATURES.md](working/FEATURES.md) |
| Graphics, sound, input | [HAL.md](HAL.md) |
| Mods, and how the game is put together | [HOOKS.md](HOOKS.md) |
| Arcade Mode, the golf cart | [ARCADE_MODE.md](ARCADE_MODE.md) |
| The other games' levels | [THPS1_LEVELS.md](THPS1_LEVELS.md), [THPS34_LEVELS.md](THPS34_LEVELS.md), [THPS4_CAREER.md](THPS4_CAREER.md) |
| Decks, skaters, songs and movies from the discs | [PSX_ASSETS.md](PSX_ASSETS.md) |
| Movesets | [MOVES.md](MOVES.md) |
| The park editor | [CUSTOM_PARKS.md](CUSTOM_PARKS.md) |
| Linux | [LINUX.md](LINUX.md) |
| 64-bit | [PORT64_AUDIT.md](PORT64_AUDIT.md) |
| Run logs and crashes | [RUN_LOGS.md](RUN_LOGS.md) |
| The game's own code (`src/runtime/`, `match/`, `re/`) | [SLICE_WORKFLOW.md](SLICE_WORKFLOW.md), then [RECONSTRUCTION_WORKFLOW.md](RECONSTRUCTION_WORKFLOW.md) |
| Test gates and known traps | [WORKING.md](WORKING.md) |

## Reverse-engineering setup

You only need this to study the original game or compare against it. It sets up Ghidra, Wine and the original game.

1. Put your own disc image of the Activision Value re-release at `game/THPS2.img`. Every address in `re/` belongs to that build. The image is
   never changed: everything made from it goes in `build/`.
2. Install the tools. The script supports Ubuntu, Linux Mint and Arch, and uses `sudo` for system packages. For other systems, see
   [TOOLING.md](TOOLING.md).

   ```bash
   ./scripts/bootstrap-linux.sh
   source .tools/venv/bin/activate
   ```

3. Unpack the disc and check the game's files:

   ```bash
   tony media identify --record
   tony media extract                  # to build/disc/files
   tony assets extract-pkr build/disc/files/SETUP/data/ALL.PKR --output build/assets/all-pkr
   ```

4. Install the game under `game/installed/`, then record its executable. [game/README.md](../game/README.md) says which one is accepted.

   ```bash
   tony exe identify game/installed/<GAME.EXE> --record
   tony verify
   ```

5. Create the Ghidra project from the main checkout, set up Wine, and check that everything is there:

   ```bash
   tony prerequisites bootstrap
   tony wine init
   tony doctor
   ```

Then `tony play` mounts the disc and runs the original game in a window. It uses a copy of the executable with the CD check removed, and leaves the
original file alone. `tony wine unmount-disc` cleans up.

In another Git worktree, run `./tony.sh worktree prepare` instead of the bootstrap.

## The tony command

`./tony.sh <command>` works without activating the environment. `--help` works on every command.

| Command | |
|---|---|
| `tony doctor` | check that the tools are installed |
| `tony hooks build`, `tony linux build` | build the game for Windows or Linux |
| `tony release package`, `tony release install` | make a release, or install one to a folder |
| `tony gates feature`, `quick`, `full` | the test gates |
| `tony play`, `tony debug` | run the original game, or debug it |
| `tony record`, `tony replay`, `tony scenario` | record the original game and compare against it |
| `tony ghidra decompile <address>` | decompile one of the original's functions |
| `tony media`, `tony assets` | read disc images and the game's archives |
| `tony split`, `tony verify --all` | byte-matching work |

Recordings, debugging, the asset explorer and tool versions are covered in [TOOLING.md](TOOLING.md).

## Credits in full

- **OpenTony** by Joao Matos ([tritao](https://github.com/tritao/OpenTony)). THPSource2 is based on it and continues its
  reconstruction, tools and recorded knowledge.
- **PARTYMOD for THPS2** by PARTYMANX (MIT): the launcher's settings are ported from it (`THIRD_PARTY_NOTICES.md`).
- **OpenAladdin** and **Quicky**, both by tritao: the workflow ideas this workspace follows. From OpenAladdin: a single discoverable
  workflow frontend (`tony`), pinned and SHA-verified Ghidra provisioning, PyGhidra as a native CPython integration, generated Ghidra
  projects instead of a local `.gpr` as the source of truth, tracked experiment definitions with a versioned trace format, and the
  original-vs-reimplementation differential tests. From Quicky: exact binary provenance and hashes before giving addresses a meaning,
  a strict separation of observation, inference and confirmation, controlled experiments on copies (never on the canonical inputs),
  and reproducible command lines with small validation tools. No game-specific code or tools are copied from either project.
- **The Linux build**: ported by **ellisgl** ([ellisgl/THPSource2](https://github.com/ellisgl/THPSource2), branch `linux-native`, merged with its
  history): `src/platform`, the POSIX paths of the shared sources, `src/linux` and the Linux launcher. **sxdot**
  ([sxdot/THPSource2](https://github.com/sxdot/THPSource2), PR #9) made the first native Linux host and the SDL fix that lets a sound effect play
  to its end (`src/hal/sdl/sdl_audio.cpp`). docs/LINUX.md.
- **thps2-tools** by JayFoxRox: file-format research, and the independent extractor `tests/test_pkr_crosscheck.py` checks against.
- The **THPS2 Cumulative Patch** and **thps2-demo-decomp**: reference only. Names, addresses and struct facts were cross-checked
  against them; none of their code is included.
- **SDL3**, **Dear ImGui**, **FFmpeg** (decode-only, LGPL), **zlib** and the **llvm-mingw** runtime: the libraries the programs
  use, with their licences in `THIRD_PARTY_NOTICES.md` (and `Licenses\` in a release).
