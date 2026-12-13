# The native Linux build (x86-64)

The game and the launcher built as Linux programs, from the same sources as the Windows 64-bit build: no Wine. It needs the same game files as Windows
(docs/BUILDING.md: the Activision Value re-release's or the original release's `THawk2.exe` and `ALL.PKR`; the music and movies are optional).

## Playing it

The release is `thpsource2-linux-x86_64.tar.gz`, beside the Windows zip on the [releases page](https://github.com/afcurtis/THPSource2/releases/latest). It runs on
any x86-64 distribution with **glibc 2.39 or later** (Ubuntu 24.04, Debian 13, Fedora 40, SteamOS 3.6, Arch and newer) and an OpenGL 3.3 driver; SDL3 and
FFmpeg come with it, so nothing else needs installing. Unpack it anywhere and start `THPSource2`:

```bash
tar -xzf thpsource2-linux-x86_64.tar.gz -C ~/Games
~/Games/thpsource2-linux-x86_64/THPSource2
```

The launcher finds or imports the game's files (an installed game, the disc folder, a disc image, an installer or a zip, through the desktop's file
dialog or dropped on its window), keeps every setting in
`Config/THPSource2.ini`, and PLAY starts the game, as on Windows (docs/PLAYING.md, docs/LAUNCHER.md). The game alone, without the launcher:

```bash
~/Games/thpsource2-linux-x86_64/Build/opentony --game-dir <folder with THawk2.exe, ALL.PKR, Music, med/Movies>
```

The first run checks `THawk2.exe`, writes `Data/Unpacked/thawk2_static.img` and unpacks `ALL.PKR`; `--prepare` does only that. Every environment option of
docs/LAUNCHER.md works the same. The window and sound go through SDL3: X11 or Wayland, and PipeWire, PulseAudio or ALSA, whichever the desktop has
(`SDL_VIDEODRIVER`, `SDL_AUDIO_DRIVER` choose).

## Building it

From a checkout (docs/BUILDING.md, section 1, for the venv), on any recent x86-64 Linux or WSL2, with clang, lld, CMake, Ninja, make and `dpkg-deb`
(`sudo apt-get install clang lld cmake ninja-build make dpkg`). No root and no `-dev` packages: everything else is pinned.

```bash
./tony.sh setup linux                         # once: the Ubuntu 24.04 sysroot, SDL3 and FFmpeg (re/config/linux.yml), about 5 minutes
./tony.sh linux build                         # build/linux: THPSource2, opentony, opentony_spike, opentony_standalone.so, opentony_spike_video.so
                                              # (incremental: 0.2 s with nothing changed; until 12-09 every build recompiled all 416 objects, 280 s: tony/linux.py _link_include)
./tony.sh release package --arch linux64      # build/release/thpsource2-linux-x86_64/ and .tar.gz (+ .sha256)
./tony.sh release install --arch linux64 --to ~/Games/thpsource2 [--game-files <game folder>]
./tony.sh linux smoke                         # the release, installed in build/linux-smoke, plays a Hangar quick start headless
```

- **The sysroot** (`tony setup linux`): the Ubuntu 24.04 packages of `re/config/linux.yml` (glibc, libstdc++ 13, and the X11, Wayland, GL and sound headers
  SDL3 builds against), each `.deb` downloaded from a dated `snapshot.ubuntu.com` and checked against `re/config/linux_sysroot.lock.yml`, unpacked into
  `.tools/linux/sysroot-noble`. The host's clang and lld compile against it (`cmake/toolchains/linux-x86_64.cmake`), with libstdc++ and libgcc linked
  statically, so the programs need glibc 2.39 whatever the building machine runs. To move a pin: edit `re/config/linux.yml`, run
  `scripts/linux/make_sysroot_lock.py`, then `tony setup linux`.
- **SDL3** 3.4.16 from its release source (the version the Windows build ships), with the X11, Wayland (libdecor), KMSDRM, PipeWire, PulseAudio and ALSA
  backends, each loaded at run time. **FFmpeg** 8.1.3 from the pinned source of `re/config/ffmpeg.yml`, the same decode-only LGPL options as Windows.
  Both go in the release's `Build/`; a player can replace them with builds of the same major versions.
- **The sources** are one list for both builds (`cmake/opentony_standalone_sources.cmake`): a file added there is built on both. A platform-only file goes in
  the build's own CMake (`src/hooks/kits/CMakeLists.txt` for Windows, `src/linux/CMakeLists.txt` for Linux).
- **The gates** build and smoke-test Linux in both tiers (`linux-build`, `linux-smoke`; skipped with the reason on a machine without `tony setup linux`).
  A change to shared code that does not compile with GCC's libstdc++ 13 or uses a Win32 call outside `#ifdef _WIN32` fails `linux-build`.

## How it differs from Windows

The programs and their process layout are the Windows build's: `opentony` (the first-run reads, then the game) starts `opentony_spike`, which reserves the
4 GiB guest arena and loads `opentony_standalone.so` (the Kits) and `opentony_spike_video.so` (SDL3: window, input, sound) beside it. The OS differences
are in `src/platform`:

| | |
|---|---|
| `posix_compat.h` | forced include: the Microsoft keywords (`__cdecl`, `__declspec(dllexport)`, ...); x86-64 has one calling convention |
| `ot_os.hpp` | address space (`mmap`/`mprotect`, `/proc/self/maps` for the probes), `dlopen`, case-insensitive file names |
| `win32_posix.h` | the plain Win32 calls the host sources make (strings, clock, environment, file attributes and searches, INI files, the MSVC `_stat`/`_findfirst` layouts) |
| `sha256.hpp` | the executable's identification (bcrypt on Windows) |
| `path_separator.h` | the separator host paths are joined with |

The game names its files as a case-insensitive file system lets it (`data\tricks.bin` for `DATA/TRICKS.BIN`): every open of a game file resolves the name
without regard to case. Crashes and `OT_HANG_DUMP` are reported from signal handlers with the same `CRASH`/`HANG:` lines; the runner's hang watchdog uses a
POSIX shared memory heartbeat. In place of the Windows minidump (`hang.dmp`), a hang leaves `hang.txt` in the run's folder: every thread of the game
with its state and the kernel function it waits in (from `/proc`: a thread stuck in the graphics driver, as after a GPU hang, shows there), then every
thread's stack from `gdb`, else `eu-stack`, when one is installed (the game lets the launcher's children attach, `PR_SET_PTRACER`; the debugger detaches
and the game goes on). `build.txt` writes the home folder as `~` where Windows writes `%USERPROFILE%`.

The OpenGL driver: on an Intel GPU, `opentony` runs the game's OpenGL through Mesa's zink (on Intel's Vulkan driver) in place of iris
(`choose_gl_driver` in `src/launcher/opentony_launcher.cpp`). On a Tiger Lake laptop (Mesa 26.2.4), iris hung the GPU in the park editor's menus (Load,
Delete and its confirmation): the kernel reset the render engine for a stopped heartbeat, the reset itself timed out, and the whole desktop froze. The
game's draws, textures and rectangles were all valid (checked on the software renderer), the hang came with every graphics option off, and the same steps
through zink did not hang. The launcher leaves the driver alone when the player chose one (`MESA_LOADER_DRIVER_OVERRIDE`, `GALLIUM_DRIVER`,
`LIBGL_ALWAYS_SOFTWARE`) and when zink or Intel's Vulkan driver (`intel_icd*.json`) is not installed; `OT_INTEL_ZINK=0` keeps iris, `OT_INTEL_ZINK=1`
asks for zink on any GPU. `build.txt` lists these variables with the `OT_` ones.

The launcher: fonts are the system's Noto Sans, Ubuntu, DejaVu Sans or Liberation Sans (Segoe UI on Windows); "show in folder" asks the desktop's file
manager over D-Bus, else opens the folder; a crash report is zipped with `zip` or `bsdtar`; the texture upscaler downloads upscayl-bin's Linux build
(pinned in `core/upscale_tables.inc`) and needs `curl`, `unzip` (or `bsdtar`) and a Vulkan driver.

The update notice's Update now (docs/LAUNCHER.md, "Updates") works on an install folder (`THPSource2` beside `Build/`): it downloads
`thpsource2-linux-x86_64.tar.gz` and its `.sha256` with the system's `curl`, checks the size and hash, unpacks it with `tar`, and Restart and install runs
`Data/Update/apply.sh <pid>` (`update::apply_shell_script`, `/bin/sh` in a session of its own). The script waits for the launcher to close, copies
`Build/` and `Licenses/` in beside the old ones and swaps them (a failed copy leaves the old folder whole), renames the new launcher over the old one, and
starts it again; `Logs/update.txt` and `Data/Update/failed.txt` as on Windows. A release without the Linux package (v0.9.2 and before) fails at its
checksum file with a message, and the Release page button still works.

## Not yet

- The diagnostics and the sampling profiler (`OT_DIAG`, the launcher's Debug mode, and `OT_PROFILE`): `standalone_diag.cpp` samples the game's thread
  with `SuspendThread`/`GetThreadContext`, so the Linux build has `standalone_diag_stub.cpp` instead, which says so in run.txt and leaves them off.
- The recorded scenarios (`tony gates full`'s session and parity steps) run the Windows build under Wine; the Linux build has the smoke test only, not a
  trace comparison with retail.

## Credits

The port is **ellisgl**'s ([ellisgl/THPSource2](https://github.com/ellisgl/THPSource2), branch `linux-native`): `src/platform`, the POSIX paths of the
shared sources, `src/linux` and the Linux launcher, merged with its history. **sxdot** ([sxdot/THPSource2](https://github.com/sxdot/THPSource2), PR #9)
made the first native Linux host and found the SDL sound-effect fix both builds use.
