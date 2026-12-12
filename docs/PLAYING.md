# THPSource2: Tony Hawk's Pro Skater 2 on its own executable

THPSource2 contains no game data. You need your own copy of the PC "Tony Hawk's Pro Skater 2", either release:

- **The Activision Value re-release**: `THawk2.exe` with SHA-256 `f2c7ca7cbc31abd8f748bd4afdc1e30aa1a6700ce91893b618450fd16172669c` (on the Value disc, in `SETUP\data`).
- **The original 2000 release**: its *unprotected* `THawk2.exe` (SHA-256 `003152194111a3e564c1a458da2a02cc1187a4f47c147a4126f5d37913cfee8a`, 1,460,224
  bytes; the one PARTYMOD and the THPS2 Cumulative Patch use), or the copy-protected `THawk2.exe` of an original disc whose data can be read (the common
  English disc image online is one). One pressing of the original disc has its data encrypted (SafeDisc 2) and cannot be read: import the disc anyway
  (everything else on it is used) and put the unprotected `THawk2.exe` in `Data\Game` in its place.

A `THawk2.exe` is recognised by its data, not the whole file: one that differs only in its code (a no-CD copy) or its build stamps is the same build. The
German and Korean releases are different builds and are not supported yet.

Both play the same game: the levels, music and movies on the two discs are the same files, and THPSource2 reads the original release's tables and text at the
places the re-release keeps them.

## Start

Run **THPSource2.exe** and drop your copy of the game onto the window, or press **Choose a file...**. Any of these will do:

- `THawk2.exe` in an installed game (it is used where it is);
- a disc image: `.iso`, `.bin`/`.img`/`.mdf` (any track, or the `.cue` sheet), read directly with no mounting;
- an installer, such as a download site's "repack" (`Setup.exe` beside `Setup-1.bin`): its game files are read out of it, nothing is installed or run;
- a `.zip` of any of these, read without unzipping it first (a disc image or installer inside it is unpacked for a moment, which needs its size free).

**Choose a folder...** picks the installed game's folder, the disc itself (its drive letter, or a copy of it), or a folder of downloads: the
launcher looks through it and its subfolders, picks the best copy of the game (the Activision Value release first) and lists the others under
**From** to switch to. The launcher copies the game's files into `Data\Game` if needed, unpacks them once, and keeps your settings: window, fullscreen,
resolution, VSync, keyboard and controller bindings. Press PLAY.
`THPSource2.exe --play` starts the game straight away (a desktop shortcut can use it).

**On Linux** the programs have no `.exe` (`THPSource2`, `Build/opentony`), the folders below are written with `/`, and the libraries are `.so` files
(`libSDL3.so.0`, `libavcodec.so.62` ...). It needs glibc 2.39 or later (Ubuntu 24.04, Debian 13, Fedora 40, SteamOS 3.6 or newer) and OpenGL 3.3. The
launcher updates itself as on Windows, with the system's `curl` and `tar`. The rest of this guide is the same.

## The folders

```
THPSource2.exe   the program you start
README.md                 this page
Build\                    the programs the launcher runs: opentony.exe, the game's engine, SDL3.dll, the movie and music decoders
Config\                   THPSource2.ini (the one settings file: the launcher's and the game's own, with your key and pad bindings), TH2_OPT.CFG
Data\Game\                your own game files: THawk2.exe, ALL.PKR, Music\, med\Movies\
Data\Unpacked\            what the first run reads out of them (about 200 MB); safe to delete, it is made again
Data\TextureDump\         the game's own textures, found by "Upscale textures..."; safe to delete
Data\Upscaler\            the upscaler and its model, downloaded by "Upscale textures..."; safe to delete
Data\TrueColour\          the PC textures in full colour, made at the first Play; safe to delete, it is made again
Data\Upscaled\            the upscaled textures (about 710 MB); safe to delete, or use the launcher's "Delete upscaled textures"
Saves\                    career and skater saves (*.SAV), custom parks (*.PRK), highscores.tsv (every finished run, the Leaderboards page)
Mods\                     loose files that replace the game's own files of the same name
  Music\                  your own soundtrack (.bik songs, loose or in folders), switched on in the launcher's Sound page
Screenshots\              F8 saves a picture here
Logs\                     sessions.txt, one folder per run, reports\ (crash zips); with Debug mode also notes.txt, crashes.txt
Licenses\                 THIRD_PARTY_NOTICES.md and the licence texts
```

Keep a copy of `Saves\` before you try a new build; a save the program cannot read shows as a message on the main menu.

## Options

The launcher's tabs: **Display** (window, resolution, aspect ratio, frame rate up to 240, V-Sync, HUD), **Graphics** (every setting on its own),
**Audio** (volume, your own soundtrack), **Controls** (controller, keyboard, hotkeys), **Gameplay** (autokick, camera, unlocks),
and **System** (game files, logs). Hover over an option to see what it does. Every change is saved as you make it; there is no Save button. The first Settings tab,
**Player**, holds you: initials, skater and style (each with Shuffle), tricks, and the time of day and weather for Arcade Mode and for Classic Mode and Split Screen.
The gold **Leaderboards** button at the top right shows every run you finished; when the game returns after a run that set a new high score, it pulses and names the
score beside it for a few seconds.

The home page has four doors: **Arcade Mode** (the large gold tile), **Classic Mode** (the original game: career, saves, its own menus, with your Settings applied),
**Split Screen** and **Network Play** (coming soon). The **Last run** card on the right shows your last run and how it placed.

**Arcade Mode** starts straight in New York with your skater idling beside the Arcade menu: Career, Single Session, Free Skate, Speed Run, Competition,
Settings, High Scores and Quit Game. The mouse works in every Arcade menu (hover, click, right click for Back, the wheel). Pick a mode, then a level (or RANDOM); the
line under the list shows the level's best on that board. Everything is unlocked, every stat is 10, and nothing touches your save.
- **THPS1's levels** (Warehouse, School, Mall, Skate Park, Downtown, Downhill Jam, Burnside, Streets, Roswell) follow THPS2's in every list, one continuous list that scrolls. They play with THPS2's moves and THPS1's goals, gaps and contests. Speed Run on THPS1's six goal levels is the five goals (no cash); Competition takes all nine: its three contests use their own judging, the other six are judged as hard as Roswell.
- **Career:** the original's two-minute runs on the goal levels, in two chains: The Hangar, School II, NY City, Venice Beach, Philadelphia, and THPS1's
  Warehouse, School, Mall, Downtown, Downhill Jam, Streets. The first of each is open; half a level's goals (5 of 10, 3 of 5 on THPS1's) opens the next. Goals you
  got stay got, run after run. The line under the list shows the level's goals ("GOALS 6 OF 10", COMPLETE at all of them) and what the next level needs; locked
  levels are greyed. Progress is kept in `Saves\arcade_career.tsv` (delete it to start again); a Career run's score goes on the Single Session board.
- **Free Skate:** all 13 levels, no clock. Leaving after 30 seconds or more shows a card: time skated, best combo (with its place on the Combos board), gaps, longest grind.
- **Single Session:** two minutes on any level, as in the original.
- **Speed Run:** The Hangar, School II, NY City, Venice Beach or Philadelphia from scratch, every goal and every cash icon; the clock counts up and stops at 100%.
  The level waits on its goals screen until you press PLAY.
- **Competition:** three one-minute heats on any level. Marseille, Skatestreet and The Bullring are judged by their own rules; every other level is judged as hard as The Bullring.
- **Settings:** skater, style, time of day and weather (RANDOM rolls again at each level you pick). They are written back to the launcher's Player tab.
- **High Scores:** pick a mode, then left and right (or the PREV and NEXT words, or the wheel) go through its levels' Top 10. Your rows pulse orange.

After a run the results screen shows your place on the level's board, the rows around you, how far you are from your best and from #1, and the run's highlights;
a speed run also lists each goal's time, green or red against the same goal in your fastest run. A top-10 run asks for initials (up and down change a letter, left and
right move, Enter accepts; the change is for that run only). The pause menu has Retry, End Run, Change Level and Quit: Change Level lists the modes first, then
the mode's levels, so you can switch mode and level in one go (Back steps back to the pause menu); Quit returns to the Arcade menu, whose Quit Game closes the game.
Leaving a timed run early by Change Level or Quit records nothing. A run with a cheat on is played but not recorded. `N` skips to the next song.

The skater list has Custom Skater A, B and C after the pros: the skaters you created, taken from your newest career save. Arcade's own trick sets: the Player
tab's **Tricks** row chooses a set (or each skater's own), and **Edit Tricks...** opens the editor. A set is the trick on every button combination (Flip tricks, Grab
tricks, Lip tricks, Grinds) and up to five specials, any trick of the game on any skater; "Start from" fills it with a skater's own tricks. Sets are kept in
`Config\TrickSets.ini`; Classic Mode and your career never use them.

Scores: every career level, single session, speed run and competition you finish is written to `Saves\highscores.tsv` the moment it ends, with no save needed
(Arcade's runs too, and the career's own contests on Marseille, Skatestreet and The Bullring; not free skate, and not a run with a cheat on). The Leaderboards page has four boards: Scores (career levels and single sessions), Combos (the biggest combo of each run), Speed Runs
(the fastest times to every goal and the cash; older "All goals" times stay in the file, unshown) and Competitions (the judges' total and the medal of your place; career contests and quick starts together). All on Scores and Combos lists the 20 best runs whatever the level; on Speed Runs and Competitions it lists the best run of every level (click one for that
level's best 20). "Scores in the game" puts your best career and single runs into the
game's own high score tables (Options > Leaderboards) as well. The file is plain text: open it in a spreadsheet, or edit it.

Split Screen: the orange **Split Screen** tile on the home page starts a two-player game on one PC, side by side. Modes: Free Skate, Trick Attack, Graffiti,
Tag, Horse (full screen, one turn at a time), **Combo Duel** (the biggest single combo wins) and **Gap Hunt** (the most different gaps landed wins). Each player
picks a skater, style, tricks, handicap and device: a controller, or the second key set (Controls > Players). The page has its own time of day and weather.
Its level list has THPS1's nine after THPS2's (Shuffle draws from both).
Each round is kept in `Saves\splitscreen.txt`; the Last run card shows the rounds and the tally. For now it plays the game's own two-player levels, which are
cut-down versions of most levels; the full levels, and Network Play on two PCs, are coming. The game's own main menu Multiplayer is dimmed: start two-player
games from the launcher.

Time of day and weather (Settings > Player, experimental): Morning, Midday, Sunset, Night, or **Day to Night**, which passes from morning to night over the run
(a Single Session's two minutes; a Competition's three heats; in Free Skate the Day length on Settings > Advanced, 10 minutes by default). Arcade Mode has
two more: **Real Time** (your PC's clock, its default) and **Fast Cycle** (morning to night in two minutes). Weather: Overcast,
Rainy, Snowy or Clear. In a level, `[` and `]` move the hour and `/` changes the weather (Controls > Hotkeys).

Progress: every session is recorded in `Saves\stats.tsv`, and the launcher's **Progress** page shows it: completion for every level and skater, records,
top tricks, gaps found, career goals and contest golds.

True-colour textures (Graphics, on by default in Enhanced): the PC version's textures are 24-bit pictures that the game cuts to 15 bits of colour. This draws them as they
are. The first Play after an import takes a few seconds to prepare them.

Upscaled textures: Graphics > "Upscale textures..." downloads an AI upscaler (about 36 MB, from GitHub), finds every texture of your copy of the game, and makes
sharper ones on your PC (a graphics card with Vulkan is needed; 15 to 30 minutes the first time). Then tick "Upscaled textures". The world gets the AI model's
version, the HUD and menus their own pixels at 4x.

Presets (bottom left, beside Save as... and Delete...): **Enhanced** (the default) turns everything up, including 2x supersampling, 4x anti-aliasing, at 60 fps by default for broad compatibility (raise it to 120, 144, 165 or 240 on the **Display** tab if your PC can handle it); on a slower GPU,
lower Supersampling first. **Original PC** is the game as it ran on a PC; **Original PSX** is the console on a TV (its own textures, dither and a CRT picture on a curved screen).
A preset sets the picture, HUD, frame rate, graphics and a few gameplay options (camera stick, autokick, vibration, intro movies), never your window, V-Sync, sound,
controls or unlocks. Change anything and Save as... keeps it as a preset of your own.

Controller: an Xbox (or any SDL-supported) pad works without setup. Set the buttons in the launcher's Controls tab or in the game's own controller options.

Mods: loose files in `Mods\` replace the game's own files of the same name (docs/HOOKS.md, "Mods").

Your own soundtrack: put Bink (`.bik`) songs in `Mods\Music\`, loose or in folders (a RETHAWED music pack works as it comes, its `pack.ini` names the songs),
and switch it on in the launcher's Audio tab. They play in levels in place of the game's songs; each folder has a tick box, and there are Shuffle, "Include original
soundtrack". In a level, the pause menu's Sound > TRACK skips to the next song (left: the one
before). The menus keep the game's music.

Song titles: the launcher's Display > HUD > "Song title" puts the band and title at the bottom left when a song starts in a level, for the game's own
songs as well as your own.

## Updating

When it opens, the launcher checks GitHub for the latest release (System > Updates; **Check now** checks at once). If there is a newer one, a notice at the top shows what
is new in it, with three buttons: **Update now** downloads the release and checks it (nothing changes yet), then **Restart and install** closes the launcher, puts the new
files over this folder and opens it again; **Release page** opens the release on GitHub; **Dismiss** hides the notice until a newer release comes out. `Config\`, `Data\`,
`Saves\`, `Mods\`, `Screenshots\` and `Logs\` are not touched, so your settings, saves, imported game files and screenshots are kept. `Logs\update.txt` says what the
update did. To update by hand instead, close the launcher, unzip the new release and copy everything in its folder over this one, replacing files when asked.

The check is two requests to github.com (the release's page, and its notes) made with Windows' own `curl.exe`; they show your IP address and nothing else. Untick **Check
for updates** and the launcher never touches the network on its own; `--no-update-check` on the command line skips it for one start.

## Reporting a problem

If the game crashes or hangs, the launcher shows a red panel when it comes back. **Report on GitHub** zips that run's logs (with the note you typed in the box,
saved as `what_happened.txt`) into `Logs\reports`, selects the zip in Explorer and opens the bug report form on GitHub in your browser: drag the zip into the form.
Nothing is sent for you. The logs hold file paths from this PC, such as the install folder, so open the zip first if you want to check what is in it. For a
problem that does not crash, **System > Problems > Report on GitHub** opens the same form; turn on Debug logging, reproduce it, and attach the newest folder of
`Logs\runs` zipped.

## Without the launcher

`Build\opentony.exe` does the same work from a command line: `--root <install folder>` (default: the folder above `Build`), `--game-dir <folder with
THawk2.exe and ALL.PKR>` (default: `Data\Game`), `--prepare` (only do the first-run work), `--force` (do it again), `--movies`. The first run reads the static
data out of `THawk2.exe` and unpacks `ALL.PKR` into `Data\Unpacked`. After that `THawk2.exe` is not used any more.

## Licence, credits, and the game

THPSource2 is free software under the MIT licence (`Licenses\THPSource2-LICENSE.txt`). It is based on **OpenTony** by Joao Matos (tritao),
https://github.com/tritao/OpenTony. No file of the game is included: you need your own copy. Tony Hawk's Pro Skater is a trademark of Activision;
THPSource2 is a fan project, not affiliated with or endorsed by Activision, Neversoft or Tony Hawk.

## Third-party software

SDL3 (window, input, sound; zlib licence), zlib, Dear ImGui and the settings layout of PARTYMOD (both MIT), the llvm-mingw runtime, and **FFmpeg** 8.1.3 (the
movie and music decoder; LGPL 2.1 or later). FFmpeg is the unmodified source from https://ffmpeg.org/releases/ffmpeg-8.1.3.tar.xz, built as the three shared
DLLs in `Build\` (`avutil-60.dll`, `avcodec-62.dll`, `avformat-62.dll`); you may replace them with your own build of the same major versions. The licence texts
and `THIRD_PARTY_NOTICES.md` are in `Licenses\`.

## Logs (for whoever debugs this, human or AI)

All in `Logs\`. By default only the active session is kept: its run folder, the one before it and the newest three crashed ones, and `sessions.txt` holds the
last run's line. **Debug logging** (the launcher's System tab) keeps every run instead (the newest 100 normal and 200 other folders), appends to `sessions.txt`, and
writes `crashes.txt` and `notes.txt`. A run that crashes or hangs is zipped into `Logs\reports\` from the launcher's red panel, with a box for what you were doing.

| File | What it holds |
|---|---|
| `sessions.txt` | one line per run: time, NORMAL QUIT / CRASH (exit code) / HANG SUSPECTED, seconds played, the build's date, its folder, and the last error line |
| `crashes.txt` | (Debug mode) the full output of every crashed run, appended |
| `notes.txt` | (Debug mode) yours: the launcher adds a "run started" and a "run ended: <result> -> <folder>" line around every run; whatever you type under them is tied to that run. Type it while playing |
| `runs\<date_time>_NORMAL-QUIT`, `_CRASH-<exit code>`, `_HANG-SUSPECTED-then-quit` | one folder per run (below) |

Inside a run folder:

- `run.txt`: everything the game printed
- `input.txt`: every key, pad button and window event with its time in seconds and the input poll it fell in (the evidence of what was pressed; `scripts/input_log_to_script.py` turns it into a headless replay)
- `build.txt`: date and size of the program files that ran, the commit they were built from, and the game's settings as it read them (the `OT_` variables)
- `profile.txt`: (Debug mode) where the game's time went, level by level; `run.txt` then also has the frame times by level, every slow frame and a summary of each level (docs/LAUNCHER.md, "Diagnostics")
- `result.txt`: this run's `sessions.txt` line
- `watchdog.txt`, `hang.dmp`: only after a hang (the game pumped no events for 60 s); `hang.dmp` (a minidump) holds every thread's stack. The game is left running.

With Debug mode, set `OPENTONY_KEEP_LOGS=0` to keep none of the normal folders. Please also note the screen and time of
anything odd that does not crash or hang.
