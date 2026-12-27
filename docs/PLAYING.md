# THPSource2 player's guide

Tony Hawk's Pro Skater 2 on modern Windows and Linux, with the levels of THPS1, THPS3 and THPS4 if you own those discs.
No game files are included: you need your own copy of THPS2 for PC.

[Setup](#setup) · [Modes](#modes) · [Controls](#controls) · [Adding THPS1, THPS3 and THPS4](#adding-thps1-thps3-and-thps4) ·
[Moves and tricks](#moves-and-tricks) · [THPS4's career](#thps4s-career) · [Scores and trophies](#scores-and-trophies) ·
[Settings](#settings) · [Music and mods](#music-and-mods) · [Your files](#your-files) · [Updating](#updating) · [Problems](#problems)

## Setup

1. Run **THPSource2.exe** (**THPSource2** on Linux).
2. Drop your copy of THPS2 onto the window, or press **Choose a file...**
3. Wait for it to unpack (about 200 MB, once), then pick **Arcade Mode** or **Classic Mode**.

It takes any of these:

- an installed game's `THawk2.exe`
- a disc image: `.iso`, `.bin`, `.img`, `.mdf` or `.cue`
- an installer, such as a repack's `Setup.exe` (it is only read, never run)
- a `.zip` of any of these

Not sure where your copy is? **Choose a folder...** searches a folder or drive and picks the best copy it finds.

**Which version:** the English PC game, either the original 2000 release or the Activision Value re-release. A no-CD copy of either works. The
German and Korean releases don't yet.

**If your original disc is refused**, its `THawk2.exe` is copy-protected (SafeDisc 2). Import the disc anyway, then put an unprotected
`THawk2.exe` of the same release in `Data\Game`.

**Linux** needs OpenGL 3.3 and glibc 2.39 or later: Ubuntu 24.04, Debian 13, Fedora 40, SteamOS 3.6 or newer.

To skip the launcher, `THPSource2.exe --play` starts Classic Mode directly.

## Modes

### Arcade Mode

Pick a level from any game you have and go. Everything is unlocked, and every stat starts at 10.

- **Career:** a page for each game, with its levels and contests in the original order. Each skater has their own career. THPS4's works
  differently: see [THPS4's career](#thps4s-career).
- **Speed Run:** get every goal on a level as fast as you can, with split times against your best.
- **Gap Attack:** two minutes, and only gaps score. Every gap glows at both ends, and an arc shows where a nearby one leads and what it pays.
  Each gap counts once, when you land the line it is in. Bail and you lose it.
- **Single Session** and **Free Skate:** a two-minute run, or no clock at all.

To change skater, press the name on the Arcade Mode card in the launcher.

### Classic Mode

The original THPS2, with its own menus, career and saves, using your settings. Its career is separate from Arcade Mode's: goals, medals and
cash don't carry over.

### Split Screen

Two players on one PC: Free Skate, Trick Attack, Graffiti, Tag, Horse, Combo Duel and Gap Hunt. Each player picks a skater, style, tricks,
handicap, and a controller or a set of keys.

### Golf cart

In Arcade Mode's Settings, set **Ride** to Kart, choose a paint and Apply. Then start Free Skate on any level. Drives aren't scored or recorded,
and the other modes need Ride set back to Skater.

| | Xbox | PlayStation |
|---|---|---|
| Accelerate | RT | R2 |
| Brake, reverse | LT | L2 |
| Boost | RB | R1 |
| Handbrake | A | Cross |
| Hop (hold to go higher) | B | Circle |
| Horn | X | Square |
| Back on its wheels | Y | Triangle |
| Change view | View | Select |

The left stick flips and spins the cart in the air. On the keyboard, the direction keys drive.

### Park editor

Parks go up to 100x100, with stacks up to 10 high (only risers can be built on) and up to 32 gaps.

- **Undo:** `Ctrl`+`Z`, `Backspace`, a press of the left stick, or the menu.
- **Change size** keeps your park, and asks before cutting anything off.
- A park with more than 10 gaps doesn't open in versions before v1.3.0.

## Controls

Xbox, PlayStation and most other controllers work without setup. The game pauses if yours is unplugged. Everything can be changed in
**Settings > Controls**.

| Key | |
|---|---|
| `F8` | Screenshot |
| `F5` | Restart the run |
| `Alt`+`Enter` | Fullscreen or window |
| `N` | Next song |
| `[` `]` | Time of day |
| `/` | Weather |

The time and weather keys work once you have chosen a time of day or weather in Settings > Player. On a controller, hold both sticks in for a second to quit to
the launcher.

- **Button icons:** Arcade Mode shows your controller's buttons, or choose Xbox, PlayStation, Original PSX or Off. Classic Mode and Split Screen
  keep the original messages.
- **Going back in menus:** `B` / circle, or `Y` / triangle as in the original. A few Classic Mode screens (the career level list, the skate shop,
  the created skaters) use only `Y` / triangle. **Menu Back button** restores the original everywhere.

## Adding THPS1, THPS3 and THPS4

Drop a disc image onto the launcher at any time, or use Settings > System > **Add game files...** It takes about half a minute, and you don't
need the image afterwards.

| Game | Disc | Formats |
|---|---|---|
| THPS1 | Dreamcast, American or European | `.chd`, `.gdi`, `.cue`, `.iso`, `.cdi`, a folder of the disc's files, or a `.zip` |
| THPS3, THPS4 | PlayStation, any region | `.chd`, `.cue`/`.bin`, `.iso`, or a `.zip` |

THPS1's PlayStation disc can't be used. THPS1's nine levels are playable without a disc, because they are part of THPS2 on PC; the Dreamcast
disc adds sharper versions of them. Settings > Graphics > **Texture set** switches between the two.

Between them, the discs add:

- **Levels** for Arcade Mode and Split Screen, and THPS3's and THPS4's careers
- **Skaters:** Bam Margera and Wolverine from THPS3; Bam, the clown and the chef from THPS4
- **Outfits** that THPS2's skaters wore in the other games (THPS1's need no disc)
- **About 450 decks**, for any skater
- **Tricks** from THPS3 and THPS4 (THPS1's need no disc)
- **Songs and movies**, on the launcher's **Movies** page and in the game

Songs and movies are most of a disc's size (300 to 600 MB). Untick **Movies and music too** when adding a disc to leave them out.

Settings > System lists what you have and the space it takes, and can **Remove** a game. If one says **Incomplete**, press **Update...** or drop
the disc again.

## Moves and tricks

**Moveset** (Settings > Player) sets the moves, speed and jump in Arcade Mode and Split Screen. Classic Mode always plays as THPS2.

| Moveset | |
|---|---|
| **Match the level's game** | The default: each level plays like the game it came from |
| **THPS1** | No manuals |
| **THPS2** | The game as it was |
| **THPS3** | Adds reverts: press the switch button as you land from a ramp to keep the combo going |
| **THPS4** | Adds spine transfers and levelling out (a shoulder button in the air), pivots in a manual, grind and lip extensions, and double and triple flips off a ramp (tap Flip again) |

Each moveset has its own leaderboards.

**Tricks** works the same way: match the level's game, pick one game's tricks for every level, or make your own set in **Edit Tricks...**

## THPS4's career

There is no two-minute clock. Skate around, ride up to a goal icon and press the button it shows. Each goal has its own time limit. From the pause
menu you can retry the last goal, end it or see the whole list.

- **Goal points buy levels.** A goal pays one point, and a contest up to three. Choose a locked level on the THPS4 page and press Enter, or your
  controller's button, twice. You can buy them in any order, but levels bought later ask for higher scores.
- **Pro goals** appear once a skater has 100 goals. Any skater can do them.
- **Some goals need THPS4's moves.** Keep Moveset on Match the level's game or THPS4. If a goal needs a special you don't have, it is lent to you.
- **Decks, music tracks and stat points** lying in a level count only toward its 100%.
- **Little Big World** has no goals, so it isn't in the career. You can still skate it in the other modes.
- **Twelve goals are a little easier** than in THPS4, because THPS2's skaters don't jump and spin as far.

Progress is kept per skater and saved as you get each goal.

## Scores and trophies

At the top of the launcher:

- **Leaderboard** lists every run you finish.
- **Progress** shows what is done and what is left, by level and by skater.
- **Trophies** has nearly 200, with a platinum for each set. Press one to see what is still to go. THPS3's and THPS4's sets need their discs.

What you did before trophies were added counts too. Runs with cheats on don't count toward Progress or trophies, and neither do custom parks or
Split Screen toward trophies. You can turn off the trophy card in Settings > Display > HUD, and its chime in Settings > Audio.

## Settings

Changes are saved as you make them. Point at an option to see what it does.

**Presets** (bottom left) are the quickest way to change the whole look:

- **Enhanced** (default): widescreen, 60 fps, 2x anti-aliasing, no fog
- **Original PC:** the game as it ran in 2000
- **Original PSX:** a PlayStation on a CRT TV
- **Save as...** keeps your own

**Performance:** lower the frame rate if the game struggles. With power to spare, raise it or turn on Supersampling (Graphics).

**First person:** set Gameplay > **Camera views** to Extended, then press the camera button to go through the six views.

**Upscaled textures:** Graphics > **Upscale textures...** downloads an AI upscaler (about 36 MB) and sharpens the game's textures on your PC. It
takes 15 to 30 minutes, once, and needs a graphics card with Vulkan. Then tick **Upscaled textures**.

**Cheats** (Gameplay) are for Classic Mode only and are never written to your save. With most of them on, scores and trophies don't count.

## Music and mods

- **The games' songs:** Settings > Audio > Soundtracks. Mix the games you have, or let each level play its own game's songs.
- **Your own music:** Settings > Audio > **Add folder** (MP3, M4A, FLAC, OGG, WAV, WMA and more), or put it in `Mods\Music`.
- **Mods:** files in `Mods` replace the game's files of the same name.

## Your files

```
THPSource2.exe   the launcher
Build\           the game engine
Config\          settings and controls
Data\            your game files, and what is made from them
Saves\           careers, skaters, parks, scores and trophies
Mods\            your mods and music
Screenshots\
Logs\            run logs and crash reports
Licenses\        third-party licenses
```

Back up `Saves` now and then. To free up space, you can delete `Unpacked`, `TextureDump`, `Upscaler`, `TrueColour` and `Upscaled` inside `Data`.
Upscaled textures then have to be made again.

## Updating

The launcher looks for a new release on GitHub when it opens. Press **Update now**, then **Restart and install**. Your settings, saves, mods,
screenshots and game files are kept.

To update by hand, close the launcher and copy the new release over this folder. To stop the check, untick **Check at startup** in Settings >
System.

## Problems

- **The game crashed:** press **Report on GitHub** in the launcher's red panel. It zips the logs and opens a bug report. Drag the zip in.
- **Anything else:** quit the game, then in Settings > System > Support press **Zip last run**, then **Report a problem**. Drag the zip in.

Nothing is sent until you post it. The logs include file paths from your PC, so look inside the zip first if that matters to you.

## Supported THawk2.exe files

| Release | SHA-256 |
|---|---|
| Activision Value re-release | `f2c7ca7cbc31abd8f748bd4afdc1e30aa1a6700ce91893b618450fd16172669c` |
| Original 2000 release, unprotected | `003152194111a3e564c1a458da2a02cc1187a4f47c147a4126f5d37913cfee8a` |

## License

THPSource2 is free software under the MIT license, based on **OpenTony** by João Matos (https://github.com/tritao/OpenTony). It is a fan project,
not affiliated with or endorsed by Activision, Neversoft or Tony Hawk. Tony Hawk's Pro Skater is a trademark of Activision.

It uses SDL3, zlib, Dear ImGui, the llvm-mingw runtime and PARTYMOD's settings layout. It also uses FFmpeg 8.1.3, unmodified, under the LGPL 2.1 or
later. FFmpeg's libraries (`avutil`, `swresample`, `avcodec` and `avformat` in `Build`) are separate files that you may replace with your own build
of the same major versions. The license texts and `THIRD_PARTY_NOTICES.md` are in `Licenses`.
