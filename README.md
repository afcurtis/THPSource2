# THPSource2

[![Latest release](https://badgen.net/github/release/afcurtis/THPSource2)](https://github.com/afcurtis/THPSource2/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)
![Platforms: Windows 10/11 and Linux, 64-bit](https://img.shields.io/badge/platform-Windows%2010%2F11%20%7C%20Linux%20(64--bit)-blue)

**A full decompilation of Tony Hawk's Pro Skater 2 rebuilt into a native modern game** [x32|PC|2000] → [x64|PC|Portable]. Any resolution or aspect ratio, up to 240fps, unlimited draw distance, texture upscaling, new game modes and much more. Bring your own copy of the game.

<table>
<tr>
<td width="50%"><img src="docs/images/readme-2.gif" alt="THPSource2 gameplay clip 2"></td>
<td width="50%"><img src="docs/images/readme-3.gif" alt="THPSource2 gameplay clip 3"></td>
</tr>
<tr>
<td><img src="docs/images/readme-1.gif" alt="THPSource2 gameplay clip 1"></td>
<td><img src="docs/images/readme-4.gif" alt="THPSource2 gameplay clip 4"></td>
</tr>
</table>

**[Download the latest release](https://github.com/afcurtis/THPSource2/releases/latest)** · Windows 10/11 or Linux, 64-bit

> **No game files are included.** You need your own copy of the PC game. THPSource2 is a fan project, not affiliated with or endorsed by
> Activision, Neversoft or Tony Hawk. Tony Hawk's Pro Skater is a trademark of Activision.

## The originals, your way

<table>
<tr>
<td width="50%"><img src="docs/images/original-pc.png" alt="The original PC game: 640x480, fog, 4:3"></td>
<td width="50%"><img src="docs/images/original-ps1.jpg" alt="The original PlayStation look: low resolution, dither, a curved CRT screen"></td>
</tr>
<tr>
<td><em>PC preset: 640×480, 30 fps, fog, 4:3.</em></td>
<td><em>PSX preset: 512×240, 30 fps, fog, 4:3 with a curved CRT filter.</em></td>
</tr>
</table>

Both originals are presets in the launcher, so you can still play it exactly the way it was. Every setting can be tweaked, so
you can also keep the look you love and add what you want: a higher frame rate, widescreen, a CRT filter, or anything in between.

## Features

### Graphics and performance

- Up to 240 fps, with physics, timers and the world running at the original speed at any frame rate
- Any resolution and aspect ratio, including widescreen and ultrawide
- Unlimited draw distance: no fog, no pop-in
- Supersampling, anti-aliasing, ambient occlusion and anisotropic filtering
- Full-color textures: drawn from the 24-bit originals instead of the 15-bit versions the game used
- One-button AI texture upscaling, run locally on your PC
- Original PC and Original PSX presets, plus a curved CRT screen filter

### Gameplay

- Arcade Mode: straight into a level from an in-game menu; Career (each game's levels and contests in its own order, opened as the original opened them: cash in THPS2, goals in THPS1 and THPS3, a medal after a contest; THPS4's is its own free-roam career, below), Single Session, Gap Attack, Free Skate and Goals Speed Run, everything unlocked,
  a results screen with your rank, splits and initials, and an in-game Progress menu: every level's best runs and medal, and each skater's cash
- Gap Attack: two minutes to score from gaps alone, each different gap paying its own points once, with every gap glowing where it starts and ends (also in Split Screen's Gap Hunt)
- Classic Mode: the original THPS2 game, with its menus, career and saves, with every new setting applied
- THPS1's nine career levels, from your own THPS2 files: every one in Arcade Mode and Split Screen
- THPS3's and THPS4's levels, from your own PlayStation discs
- THPS4's career: free roam with no two-minute clock, goal icons to ride up to, contests with medals, and goal points that buy the next level. It is
  played with THPS4's own moves and tricks; a few goals out of reach here are made easier
- Your PlayStation discs of THPS3 and THPS4 also bring their decks, outfits, tricks, songs and movies, and four more skaters: Bam Margera, Wolverine, a clown and a chef. Your Dreamcast disc of THPS1 brings its sharper levels and skaters, decks, songs, movies and loading pictures
- Moves of the later games, if you want them: manuals only, reverts, or everything THPS4 has (spine transfers, pivots, double flips). THPS2's own are the default
- Split Screen Multiplayer on one PC: Free Skate, Trick Attack, Graffiti, Tag, Horse, plus the new Combo Duel and Gap Hunt
- Time of day: dawn, midday, sunset, night, or Day to Night
- Weather: Clear, Overcast, Rainy or Snowy, with matching sound
- Six camera views, first person among them, and a free camera on the right stick
- Park Editor: parks up to 100x100, stacks up to 10 high, 32 gaps, undo, and a change of size that keeps your park

### Launcher

- Progress tracking: completion per level and skater, records, top tricks, gaps found and career goals
- Trophies: 184 to earn across five sets, with a card and a chime in the game, and what you have already done counted
- Leaderboard: scores, combos, speed-run times and competition medals for each level
- Native controller support (Xbox, PlayStation and others) with full button and key rebinding, and your controller's buttons shown in the game
- Configurable hotkeys

### Music

- The soundtracks of THPS1, THPS3 and THPS4, from your own discs (THPS1 on Dreamcast, THPS3 and THPS4 on PlayStation), for any level or each on its own game's levels
- Custom soundtrack: add any folder of music (MP3, M4A, FLAC, OGG, WAV, WMA and more); RETHAWED music packs work as-is
- Now-playing titles with an optional music visualiser

### Fixes to the original game

- Stability: memory overflows that could crash the original in busy scenes are fixed
- Accurate timers across every mode and level
- Correct stereo positioning, matching the PlayStation version
- Cleaner world audio, with level sound glitches fixed

### Portable

- Native 64-bit build for Windows and Linux (no Wine)
- One self-contained folder: settings, saves and mods stay with it

## The launcher

<table>
<tr>
<td width="50%"><img src="docs/images/launcher-main.png" alt="The THPSource2 launcher's main page"></td>
<td width="50%"><img src="docs/images/launcher-progress.png" alt="The launcher's Progress page"></td>
</tr>
<tr>
<td><img src="docs/images/launcher-leaderboard.png" alt="The launcher's Leaderboard page"></td>
<td><img src="docs/images/launcher-graphics-settings.png" alt="The launcher's Graphics settings"></td>
</tr>
</table>

## Get playing

1. Download `thpsource2-win64.zip` (Windows) or `thpsource2-linux-x86_64.tar.gz` (Linux) from the
   [latest release](https://github.com/afcurtis/THPSource2/releases/latest) and unpack it anywhere.
2. Run `THPSource2.exe` (Windows) or `THPSource2` (Linux), and drop your game onto the window (or **Choose a file...** / **Choose a folder...**):
   `THawk2.exe` in an installed copy, a disc image (`.iso`, `.bin`, `.cue`), an installer, a `.zip` of any of these, or just the folder you downloaded
   them to: the launcher looks through it and picks the best copy.
3. Pick **Arcade Mode** or **Classic Mode** on the launcher's home page.

**Which copy of the game?** The English PC version of Tony Hawk's Pro Skater 2: the Activision Value re-release or the original 2000 release, as an
installed game, a disc, a disc image or a download of either. The German and Korean releases are not supported yet. The player's guide,
[docs/PLAYING.md](docs/PLAYING.md), has the details.

## Coming soon

- **Network Play**: two players on two PCs, over LAN and then the internet
- **More levels**, and **custom levels**
- **Android build**

## Something wrong? or a good idea?

If the game crashes, the launcher's **Report on GitHub** button zips the logs and opens the bug report form: drag the zip in. Nothing is sent
for you. For anything else, please [open an issue](https://github.com/afcurtis/THPSource2/issues/new?template=bug.md) and attach the logs from
`Logs/runs` in the THPSource2 folder. By default the last two runs and the last three crashes are kept.

Ideas and suggestions are welcome: post them in [Discussions](https://github.com/afcurtis/THPSource2/discussions).

## Credits

- **[OpenTony](https://github.com/tritao/OpenTony)** by João Matos (tritao). THPSource2 is based on it and continues its work.
- **PARTYMOD for THPS2** by PARTYMANX: the launcher's settings, and the THPS1 levels' data, come from it.
- **thps2-tools** by JayFoxRox, the **THPS2 Cumulative Patch** and **thps2-demo-decomp**: research and cross-checks.
- **SDL3**, **Dear ImGui**, **FFmpeg**, **zlib** and **llvm-mingw**.

The full credits are in [docs/DEVELOPING.md](docs/DEVELOPING.md#credits-in-full), and the licenses in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License

THPSource2's own code is MIT ([LICENSE](LICENSE)). The license covers this repository's code only. It gives no right to the game, its data
or its trademarks.
