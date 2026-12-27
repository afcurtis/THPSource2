# THPSource2

Tony Hawk's Pro Skater 2 on its own 64-bit engine, with widescreen, up to 240 fps, upscaled textures, an Arcade Mode and Split Screen.
No game files are included: you need your own copy of the PC game.

## What you need

A copy of the PC game's `THawk2.exe` from either release:

- **The Activision Value re-release** (SHA-256 `f2c7ca7cbc31abd8f748bd4afdc1e30aa1a6700ce91893b618450fd16172669c`).
- **The original 2000 release**: the unprotected `THawk2.exe` (SHA-256 `003152194111a3e564c1a458da2a02cc1187a4f47c147a4126f5d37913cfee8a`), or the copy-protected
  one on a disc image you can read. If your disc is the SafeDisc 2 pressing, import it anyway and drop the unprotected `THawk2.exe` into `Data\Game`.

A no-CD copy of the same build works too. The German and Korean releases are not supported yet.

## Start

Run **THPSource2.exe**, then drop your game onto the window or press **Choose a file...**. It takes:

- an installed game's `THawk2.exe`
- a disc image (`.iso`, `.bin`/`.img`/`.mdf`, or its `.cue`), with no mounting
- an installer such as a repack's `Setup.exe` (nothing is installed or run)
- a `.zip` of any of these

**Choose a folder...** searches a folder (an installed game, a disc, your downloads) and picks the best copy it finds; the others are listed under **From**.
The first run unpacks the game's files (about 200 MB). Then pick **Arcade Mode** or **Classic Mode**. `THPSource2.exe --play` skips the launcher and starts Classic Mode.

On Linux the programs have no `.exe`. It needs glibc 2.39 or later (Ubuntu 24.04, Debian 13, Fedora 40, SteamOS 3.6) and OpenGL 3.3.

## Playing

The home page has four doors:

- **Arcade Mode** starts in New York, beside a menu: Career, Speed Run, Gap Attack, Single Session, Free Skate, Settings, Progress. Everything is unlocked, every stat is 10 and
  its career is separate from Classic Mode's. Its card shows your skater: press the name to change them. It includes THPS1's nine levels, played with THPS1's moves unless you choose another **Moveset** (below). Career has a page for each game (THPS3's and THPS4's once their discs are added, below):
  its levels and contests in the original order, opened as the original opened them, each contest's best medal kept and its prize paid. Each skater
  has a career of their own.
  THPS4's career works its own way: see **THPS4's career**.
  **Gap Attack** is two minutes to score as many points as you can from gaps alone. Each different gap pays its own points once. Every gap glows where it starts and ends, and near one an arc shows where it leads, with its
  name and points. A gap counts when you land the line it is in, once; bail and it is gone. The count of gaps is shown over your score. The results list the gaps you got and missed.
- **Classic Mode** is the original THPS2 game, with its menus, career and saves, using your settings. A career you load also has the THPS2 goals, medals and cash that skater got in Arcade Mode;
  the save itself changes only when you save.
- **Split Screen** is two players on one PC: Free Skate, Trick Attack, Graffiti, Tag, Horse, Combo Duel and Gap Hunt. Each player picks a skater, style, tricks, handicap and a controller or the second key set.
  Gap Hunt's **Show the gaps** (on to begin with) gives each half of the screen the glow of the gaps that player still needs.
- **Network Play** is coming.

**Leaderboard** (top right) lists every run you finish, and **Progress** shows completion for every level and skater. Both are kept as plain text in `Saves\`.
Progress adds up Classic Mode (its own saves too), Arcade Mode and, where it counts, Split Screen; runs with cheats on do not count.

**Golf cart:** in Arcade Mode's Settings, set **Ride** to Kart, choose a paint and Apply. Free Skate on any level is then a drive (Xbox / PlayStation): `RT` / `R2` accelerates, `LT` / `L2` brakes and reverses, `A` / cross is the handbrake,
`RB` / `R1` boosts, `B` / circle hops (hold it for a higher hop), `X` / square is the horn, `Y` / triangle puts it back on its wheels, View / Select changes the view. On the keyboard the direction keys drive. In the air the left stick flips and spins it. A drive has no score and
is not recorded, and the other modes need Ride on Skater.

A controller (Xbox or anything SDL supports) works without setup. Keys: `F8` screenshot, `N` next song, `[` `]` hour of day, `/` weather. All can be changed in **Controls**.
The game pauses when a controller in use is unplugged.

**Buttons on screen:** in Arcade Mode the messages show the buttons of the controller you are using, and the menus say what each one does. Classic Mode and Split Screen keep the original messages. **Controls > Button icons** has Automatic, Xbox, PlayStation,
Original PSX (the PlayStation game's own pictures; no disc needed) and Off, the original messages.

**Going back in menus:** `B` (Xbox) or circle (PlayStation), and `Y` / triangle still works. A few screens that use `B` / circle for something else (Classic Mode's career level list, the skate shop, the created
skaters' list) go back with `Y` / triangle only. **Controls > Menu Back button** has the original.

**Park editor:** parks up to 100x100, stacks up to 10 high and up to 32 gaps. Undo is `Ctrl`+`Z`, `Backspace`, the left stick pressed in, or the menu's Undo. **Change size** in the menu keeps the park, and asks before it cuts
pieces off. Only risers can be built on. A park with more than 10 gaps does not open in versions before v1.3.0.

## Your THPS1, THPS3 and THPS4 discs

Drop your own disc image on the launcher's window, or use Settings > System > **Add game files...**: THPS1 on **Dreamcast** (American or European: `.chd`, `.gdi` or `.cue` with its tracks, `.iso`, `.cdi`, or a folder of the
disc's files), THPS3 or THPS4 on **PlayStation** (`.chd`, `.cue`/`.bin`, `.iso`, from any region), or a `.zip` of one. THPS1's PlayStation disc is not used. It takes about half a minute, and the image isn't needed afterwards. THPS3's and THPS4's levels are then in Arcade Mode and Split Screen, and Career gets that game's page. THPS4's teleports work in every mode. (THPS1's levels are always there: they come from THPS2. With its Dreamcast disc they and the skaters' THPS1 styles are that disc's sharper ones; Settings > Graphics > **Texture set** on PSX plays THPS2's.)

A disc brings more than levels:

- **Decks.** About 450 more with all three, for any skater: Settings > Player > Deck, and each player in Split Screen.
- **Outfits.** Styles a skater wore in the other games, for that skater only. THPS1's need no disc.
- **New skaters.** Bam Margera and Wolverine from THPS3; the clown and the chef (and Bam) from THPS4.
- **Tricks.** THPS3's and THPS4's, in **Edit Tricks...** beside THPS2's. THPS1's need no disc.
- **Songs.** Audio > Soundtracks: choose the games, or let each level play its own game's songs.
- **Movies.** The **Movies** page plays each disc's, and THPS2's too. They are most of a disc's size (300 to 600 MB). The page's **Music** side plays every game's songs and your own packs, and goes on while you use the other pages: its small player at the top pauses, skips and opens it again.
- **Loading pictures** of each game on its own levels, and THPS1's, THPS3's and THPS4's pick-ups.

When you add a game, **Movies and music too** says whether its songs and movies come with it (untick it to save space). Settings > System lists each game's files, with the space they take under **Storage**, and **Remove** deletes a disc's. If a disc says **Incomplete**, use **Update...** or drop it again; its line says what is missing. Nothing you chose is lost while a disc is
away: the game plays what THPS2 has until it is back. Both of THPS1's discs have ten songs, seven of them the same; adding the other disc puts its songs in place of the first's.

## Moveset

Settings > Player > **Moveset** says which game's moves, speed and jump the skaters have, in Arcade Mode and Split Screen. Classic Mode always has THPS2's.

- **Match the level's game** is the default: the moves of the game the level is from.
- **THPS2** is the game as it was, on every level.
- **THPS1** has no manuals. **THPS3** adds the revert: press the switch button as you land from a ramp, and the combo goes on.
- **THPS4** adds spine transfers and levelling out (a shoulder button in the air), pivots in a manual, grind and lip extensions, and double and triple flips off a ramp (tap Flip again).

This goes for Arcade Mode's Career too: by default THPS1's career has no manuals, and you can choose another moveset to have them. Some of THPS4's goals need THPS4's moves, and its Career page says so when your choice leaves any out.

**Tricks** works the same way: **Match level's game** gives your skater the tricks they had in the game the level is from, or their THPS2 ones if they weren't in it. You can also pick one game's tricks for every level, or a set of your own. Split Screen has the same choice for each player.

Scores made with another choice say so on the leaderboard. The grind balance meter is a HUD option: Settings > Display > HUD.

### THPS4's career

In Arcade Mode, choose Career and turn to the THPS4 page. There is no two-minute clock: you skate freely, and goal icons stand in the level. Ride up to one and press the button
it names to start its goal. Each goal has its own time limit, and the pause menu can retry the last goal, end it, or show the whole list.

- **Goal points open levels.** Every goal pays one point, and a contest up to three (gold). On the THPS4 page, choose a locked level and press Enter (or your controller's button) twice to buy it. You pick the order; levels
  bought later ask for higher scores.
- **Little Big World** has no goals, so it is not in the career. Skate it in Free Skate, Single Session or Gap Attack.
- **The pros' goals** appear once a skater has 100 goals. Any skater can do them.
- **Progress is per skater**, and saved as you get each goal. A run with a cheat on keeps nothing.
- **Decks, music tracks and stat points** lying in the levels only count toward a level's 100%.
- **Some goals need THPS4's moves:** keep Moveset on Match the level's game or THPS4. If a goal needs a special your skater doesn't have, it is lent for that goal, and the briefing shows its buttons.
- **Twelve goals are easier than on the disc** (a nearer line, more time, a smaller spin), because THPS2's skaters don't get as far. Their text says what to do.

The launcher's **Progress** page shows each skater's THPS4 goals, medals and points, and every level's goals with who has them.

## Trophies

**Trophies**, at the top of the launcher, has a set for your skating, one for THPS1 and one for THPS2, and one each for THPS3 and THPS4 once their disc is in. Every set has bronze, silver and
gold trophies, and a platinum for earning all the others. Press a trophy to see what is still to go.

In the game a card slides in at the top right when you earn one, with a chime. Settings > Display > **HUD** turns off the card, and Settings > Audio the chime; you still earn the trophy. What you did before
trophies came counts too. Runs with a cheat on, custom parks and Split Screen don't.

## Settings

Every change is saved as you make it. Hover over an option to see what it does.

- **Display:** window, resolution, aspect ratio, frame rate, V-Sync, HUD.
- **Graphics:** supersampling, anti-aliasing, ambient occlusion and more.
- **Audio:** volume, the games' soundtracks, your own soundtrack.
- **Controls:** controller, button icons, keyboard, hotkeys.
- **Gameplay:** autokick, camera views (**Extended** adds first person and three more; the camera button goes through them), THPS2 Classic Mode's intro movies and cheats.
  The cheats you tick are on from the start of Classic Mode and are never saved; point at one to see what it does and its pause code. With most of them on, scores and trophies don't count. Arcade Mode has none.
- **Player:** your initials, skater, style, deck, tricks, moves, and the time of day and weather.

**Presets** (bottom left): **Enhanced** is the default: widescreen, 60 fps, 2x anti-aliasing and no fog. If your PC can take more, raise the frame rate or turn on
Supersampling (Graphics); if it can't, lower the frame rate. **Original PC** is the game as it ran in 2000. **Original PSX** is the console on a CRT TV, with its button pictures. Change anything and **Save as...** keeps it as your own preset.

**Upscaled textures:** Graphics > **Upscale textures...** downloads an AI upscaler (about 36 MB), and makes sharper textures on your PC. It needs a graphics card with Vulkan and takes
15 to 30 minutes once. Then tick **Upscaled textures**.

**Your own soundtrack:** in Settings > Audio, press Add folder and pick a folder of music (MP3, M4A, FLAC, OGG, WAV, WMA and more). Songs and music packs in `Mods\Music\` are found too. The pause menu's SOUND LEVELS > SKIP TRACK, or `N`, skips a song.

**Mods:** loose files in `Mods\` replace the game's files of the same name.

## Your files

```
THPSource2.exe   the launcher
Build\           the game's engine and its libraries
Config\          THPSource2.ini (all settings and bindings)
Data\            your game files and what is made from them; Unpacked, TextureDump, Upscaler, TrueColour and Upscaled are safe to delete
Saves\           career and skater saves, custom parks, Arcade Mode progress, highscores.tsv, stats.tsv, trophies.tsv
Mods\            replacement files and your soundtrack (Mods\Music)
Screenshots\     F8 saves here
Logs\            run logs and crash reports
Licenses\        third-party licenses
```

Back up `Saves\` before trying a new build.

## Updating

The launcher checks GitHub for a new release when it opens (System > **Check now** does it at once). Press **Update now**, then **Restart and install**. `Config`, `Data`, `Saves`, `Mods`,
`Screenshots` and `Logs` are kept. To update by hand, close the launcher and copy the new release over this folder. Untick **Check at startup** to stop the
check; it sends nothing but your IP address.

## Problems

If the game crashes, the launcher says so in a red panel. **Report on GitHub** zips that run's logs into `Logs\reports` and opens the bug report form: drag the zip in. Nothing is sent for you,
and the zip holds file paths from this PC, so look inside first if you like. For a problem that doesn't crash, quit the game, press
**System > Support > Zip last run**, then **Report a problem**, and drag the zip in. **Detailed logging** records more, if you are asked for it.

## License

Free software under the MIT license, based on **OpenTony** by Joao Matos (https://github.com/tritao/OpenTony). It is a fan project, not affiliated with or endorsed by Activision,
Neversoft or Tony Hawk. Tony Hawk's Pro Skater is a trademark of Activision.

It uses SDL3 (zlib), zlib, Dear ImGui and PARTYMOD's settings layout (MIT), the llvm-mingw runtime, and unmodified FFmpeg 8.1.3 (LGPL 2.1 or later) as the shared DLLs
`avutil-60.dll`, `swresample-6.dll`, `avcodec-62.dll` and `avformat-62.dll` in `Build\`, which you may replace with your own build of the same major versions. License texts and
`THIRD_PARTY_NOTICES.md` are in `Licenses\`.
