# THPSource2 launcher

`THPSource2.exe` is the program a player starts. It sits in front of `opentony.exe`, which still does the first-run reads, the
run logs and the hang watchdog (docs/RUN_LOGS.md):

## The install folder

The root holds the launcher and `README.md`; everything else is in a folder of its own (`src/launcher/layout.hpp` is the one place that names them,
shared by the launcher and `opentony.exe`; `tony release install` makes the folder, docs/BUILDING.md). It can be anywhere, also under a path with letters outside
the system's code page (`C:\Users\Дмитрий\...` on a Western Windows): `THPSource2.exe`, `opentony.exe` and the x86-64 `opentony_spike.exe` run with the UTF-8 code page
(`src/hooks/kits/utf8.manifest`, Windows 10 1903 and later), and the paths the game hands to FFmpeg and SDL are UTF-8:

| Folder | Holds | Read or written by |
|---|---|---|
| `Build\` | `opentony.exe`, `opentony_spike.exe`, `opentony_standalone.dll`, `opentony_spike_video.dll`, `SDL3.dll`, the FFmpeg DLLs | the launcher starts `Build\opentony.exe`, which starts the rest |
| `Config\` | `THPSource2.ini`, `TH2_OPT.CFG`, `TrickSets.ini`, `Presets.ini` (the player's own presets) | the launcher; the game (`OPENTONY_SETTINGS`, `OPENTONY_CONFIG_DIR`) |
| `Data\Game\` | `THawk2.exe`, `ALL.PKR`, `Music\`, `med\Movies\` (or the installed game elsewhere, `[Launcher] GameDir`) | the launcher's import; `opentony.exe` (`--game-dir`, `OPENTONY_GAME_DIR`, `OPENTONY_MEDIA_DIR`) |
| `Data\Unpacked\` | `thawk2_static.img`, `data\` (ALL.PKR unpacked), stamps: made by `opentony.exe --prepare`, safe to delete | `opentony.exe`, the game (`OPENTONY_DATA_DIR`) |
| `Data\TextureDump\` | the game's own textures as `<key>.png` + `index.tsv`, `seen.tsv` (the texture census): safe to delete | `opentony.exe` with `OT_TEXTURE_DUMP` (set by Debug mode); the upscaler reads it |
| `Data\TrueColour\` | the PC port's 24-bit bitmaps in all 8 bits a channel, `<key>.png` + `stamp.txt`: safe to delete | the launcher makes it at the first PLAY after an import (seconds); the game reads it (`OT_TEXTURE_PACK`) |
| `Data\VectorFonts\` | the game's 754 font glyphs drawn from vectors at the screen's scale (`<key>.png` + `stamp.txt`: version, scale, the fonts' hash): safe to delete | the launcher makes it at the first PLAY with Vector fonts on, or with Graphics > "Upscale fonts..." (disabled while the stamp is current; `core/vector_font.cpp`, plans fonts.md); the game reads it first in `OT_TEXTURE_PACK` (`docs/launcher/fonts.md`) |
| `Data\Upscaled\` | the upscaled set, `<key>.png` + `stamp.txt`: safe to delete | the upscaler writes it; the game reads it (`OT_TEXTURE_PACK`) |
| `Data\Upscaler\` | `upscayl-bin.exe`, `models\`, `texture_classes.tsv` (downloaded, not shipped: `re/config/upscaler.yml`) | the upscaler |
| `Saves\` | `*.SAV`, `*.PRK`; `highscores.tsv` (every finished run, "Scores" below); `stats.tsv` (what the game collects as you skate, "Stats" below); `trophies.tsv` (the trophies earned) | the game (`OPENTONY_SAVES_DIR`; `OT_SCORES_FILE`; `OT_STATS_FILE`; `OT_TROPHIES`); the launcher reads them |
| `Mods\` | loose files that replace the game's (docs/HOOKS.md) | the game (`OPENTONY_MODS`) |
| `Screenshots\` | screenshot hotkey (F8) pictures | the game (`OT_SCREENSHOTS`) |
| `Logs\` | `runs\`, `sessions.txt`, `reports\`; with Debug mode also `notes.txt`, `crashes.txt` | `opentony.exe`; the launcher (`reports\`) |
| `Licenses\` | `THIRD_PARTY_NOTICES.md` and the licence texts | nothing: for the reader |

The game still builds the names of its saves, parks and options file from the folder it runs in (the game folder, its working directory). The standalone
answers for exactly those names (`*.SAV`, `*.PRK`, `TH2_OPT.CFG` of the working directory) from `Saves\` and `Config\`, in one place:
`user_path` in `src/hooks/kits/standalone_userdata.hpp`, used by the file backend and by the host's stat, find and remove calls (so the memory card's scan of
`*.SAV` looks in `Saves\`). Unset, the variables leave everything where retail put it. `opentony.exe` sets them.

The launcher itself sits in the root while `SDL3.dll` is in `Build\`: `SDL3.dll` is delay-loaded (`-Wl,--delayload=SDL3.dll`), `main()` points the DLL search at
`Build\` before the first SDL call, and `SDL_MAIN_HANDLED` keeps SDL's own `WinMain` (which would call `SDL3.dll` first) out.

**What is there is never written over unread or half.** `IniFile::load` of a file that is there and cannot be read gives `unreadable()` and `save` then refuses (the launcher keeps nothing of that
session's settings, trick sets or presets and says so); the INI and career files are written to a temporary and renamed over the old one after a flush; an append to `highscores.tsv`, `stats.tsv` or
`trophies.tsv` that fails puts the file back to its length (`scores.hpp` `take_back`). Checked in `test_files_kept` with a file size limit as the full disk.

**One launcher a folder** (`claim_folder`, `app/platform.cpp` and `platform_posix.cpp`; a named mutex, on Linux an abstract socket, by the folder's file id): a second start has the first bring its window
forward (`--play` also starts the game) and ends; with the game running it brings the game's window forward (Windows). One that is closing or still starting is waited for, 40 s at most. A `--screenshot` and `--upscale-textures` do not ask.

**One older good copy** (`src/launcher/spare_copy.hpp`, `NAME.bak` beside the file): `arcade_career.tsv`, `arcade_career4.tsv` and `THPSource2.ini` (`IniFile::save(path, true)`). A file that is there and
damaged (empty, zeros, a career file cut off) is replaced from it as it is loaded, by the game or the launcher; one that cannot be read is left alone; one that is missing was taken away on purpose and starts
new, its copy removed at the next save. The copy is a hard link to the file being replaced, taken only when that is a minute old (two writes seconds apart can both be lost in a power cut). "Reset all" removes the settings' copy.

## What the launcher does

1. **Finding the game files**: `docs/launcher/setup.md`.
2. **Settings.** These are kept in `Config\THPSource2.ini`, using PARTYMOD's `partymod.ini` layout (sections `[Window]`, `[Graphics]`,
   `[Gamepad] MovementStick`) plus `[Game]` and `[Launcher]` sections of its own. The launcher does not import a `partymod.ini`.
   A file without `[Launcher] SettingsVersion=2` is from before the graphics options did anything: its `UsePSXTextures`, `TextureFilter` and
   `InternalResolution` were placeholders, and read as the enhanced defaults.
3. **Bindings.** These are the game's own `[KEYBOARD]` and `[JOYPAD]` sections, in the same file: there is one settings file, and the game reads it
   (`OPENTONY_SETTINGS`; its other sections are `[VERSION]`, `[VIDEO]`, `[NETWORK]`). Its Options menu writes them there too. The launcher's editor keeps
   every line it does not own, so each side leaves the other's sections as they are.
4. **Play.** The launcher saves, sets the environment below, runs `Build\opentony.exe --root <install> --game-dir <game> [--movies]`, hides itself while the
   game runs, and comes back with the run's `sessions.txt` line.

Sources: `src/launcher/thpsource2/`. The `core/` folder is portable, with no SDL or Windows code: the INI editor, settings, bindings,
ISO 9660 reader, game-file checks and import. It is tested natively as `opentony_launcher_core_test`. `app/` holds the SDL3 and Dear
ImGui window, and the Windows process and Explorer calls. The launcher is built with the 64-bit kits
(`./tony.sh hooks build --arch 64` → `build/hooks/kits64/THPSource2.exe`). Dear ImGui is pinned in `re/config/imgui.yml`.

## What the game reads

Every setting is wired. Every run sets every variable in the list; an empty value unsets it, so nothing leaks from one run into the next. The
standalone logs what it made in `run.txt` (`video: window ...`, `video: picture 1280 x 720, rendered at ...`, `options: ...`), including one `video: GPU <vendor> | <renderer> | OpenGL <version>` line (with the video memory where the driver reports it: NVIDIA's and AMD's extensions only) that names the GPU a crash report's DLL belongs to.

The full table of settings, INI keys and variables is in `docs/launcher/settings.md`.

## Where each area is documented

Other docs cite this file by a section or paragraph name (`docs/LAUNCHER.md`, "Updates"): the name is in the file below, unchanged.

| Area | File | Sections and paragraphs |
|---|---|---|
| Setup and import | `docs/launcher/setup.md` | Finding the game files |
| Every setting, its INI key and env var | `docs/launcher/settings.md` | the settings table, defaults of a new file, Presets, Original PSX, the launcher's tabs |
| The home page and Arcade Mode | `docs/launcher/home.md` | Writing the launcher's text, The home page (the four doors, Settings > Player, Arcade Mode in the game), Movies (the films), Music (the music player), Controller moves on the home page, Starting camera, Quick start, Goals Speed Run and Competition, Quick play keeps the save file safe, Level Select in a quick start |
| Graphics | `docs/launcher/graphics.md` | Supersampling and the downsample, The picture's shape, The 2D layer, The in-level HUD's layout, The render target, PSX colour, PSX textures, Fog, Unlocks, All movies, Frame rate |
| Controls | `docs/launcher/controls.md` | Camera stick, Hotkeys, Rumble, The binding rules |
| Audio | `docs/launcher/audio.md` | Volume, Custom soundtrack, Vehicle sounds |
| Crash panel and updater | `docs/launcher/updater.md` | The crash panel, Updates |
| Debug mode and diagnostics | `docs/launcher/diagnostics.md` | Debug mode, Diagnostics (the FPS log, scenes, slow frames, the driver's messages, the light profile, which build) |
| Console mode ("Fullscreen launcher" to the player) | `docs/launcher/console.md` | Console mode |
| Split Screen | `docs/launcher/split-screen.md` | Split Screen |
| Moves (Settings > Player, the Split Screen page) | `docs/MOVES.md` | The setting, presets, the score tag |
| Trick sets | `docs/launcher/trick-sets.md` | Trick sets |
| Upscaler and texture modes | `docs/launcher/upscaler.md` | Upscaled textures, The button, The checkbox, True-colour textures |
| Vector fonts and launcher titles | `docs/launcher/fonts.md` | The redrawn set, styles, hints, faithful measure and the optional game lettering in launcher titles |
| Scores and the Leaderboard | `docs/launcher/scores.md` | Scores, What is recorded, Combos, Initials, The game's own tables, The Leaderboard page |
| Stats | `docs/launcher/stats.md` | Stats |
| Trophies | `docs/launcher/trophies.md` | The table and how to add one, The rules, The log, In the game (the card, the chime), The page, Checking |

"How each one works" is split across the area files: each has its own section of that name. "Atmosphere" and "Gaps in the game" are rows of the settings table.

## Not done

- PARTYMOD's per-level depth-bias and push-back tables (`gfx_hacks.c`, model-id and texture-checksum lists): they correct z-fighting of PARTYMOD's own
  Vulkan renderer; nothing of the kind has been seen here. Compare against its list if a level shows it.
- The other mod folder's level sets (THPS3/4, Mat Hoffman levels: file replacements plus exe patches that need mapping to the
  Value build).

## Checking it

- `ctest --test-dir build/native -R launcher_core` runs the core test (the trick catalog's checks with `build/assets/all-pkr/files/data/TRICKS.BIN`, or `OPENTONY_TRICKS_BIN`). Set `OPENTONY_THAWK2_EXE=<THawk2.exe>` and
  `OPENTONY_DISC_IMAGE=game/THPS2.img` to add the checks on the real exe and disc.
- `THPSource2.exe [--size W,H] [--hover X,Y] --page home|settings|display|graphics|audio|controls|gameplay|quickstart|speedrun|banner|session|lastrun|scores|combos|stats|stats-levels|...|tricks|specials|system|reset|setup --screenshot shot.bmp` draws the page, saves the
  picture and quits (`home` and `quickstart` the home page; `settings` the settings on Display; `banner` the Leaderboard button's new-best dot; `lastrun` the home page's Last run card with the file's last run taken as the session's; `lastsplit` the card after a Split Screen, from `Logs\splitscreen.txt` as it is; `console` the home page in Console mode's sizes in the window as it is (never full
  screen, not remembered) and `consolepad` as a controller (Xbox) was used last, both with `:<page>` for another page (`consolepad:settings`); `gamepad`, `keyboard`, `player2` and `hotkeys` open that page of Controls; `split` the Split Screen page; `tricks` and `specials` Edit Tricks on its first tab and on Specials; `trophies` the Trophies page, `trophies-thps3` on a set, `trophies-earned`, `trophies-open-ID` with a row opened (`app/trophies_page.cpp`, `core/trophy_board.hpp`); `movies` the films, `film:3:hawk:6` one playing, `music:3:2:5` the music player (`docs/launcher/home.md` "Movies", "Music"); the old `game`, `sound` and `files` still work; `--size W,H` is the window's size, `--hover X,Y` puts the pointer there, so a tooltip can be seen; `--keys dds` presses keys first, one after another (u d l r arrows, s Space, e Enter, x Esc; U D L R A B a controller's); `scores:moves` the Leaderboard with its Moveset list open, `scores:thps3` with that moveset; `reset` shows the Reset all question; `session` the Leaderboard page with the file's last run taken as the session's; `combos` the Leaderboard page on its Combos board; `scores-level-N` (`combos-level-N`) the Leaderboard on board level N's table; `stats` the Stats page (its Levels); `stats-levels`, `stats-skaters`, `stats-tricks`, `stats-you` its sub-pages).
- `THPSource2.exe --play` starts the game at once with the saved settings. It also works as a desktop shortcut that skips the
  launcher's page.
