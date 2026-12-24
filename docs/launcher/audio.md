# THPSource2 launcher: Audio: volume, custom soundtrack, vehicle sounds

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## How each one works

- **Volume.** Attenuation in millibels added to what the game asks of the HAL: effect voices get master x effects (`params_of`), the CD music master x music and a
  movie's sound master x movies (one Bink stream, `BinkSetVolume`). The game's own Options > Sound levels (`0x0055fb3c` / `0x0055fb40`, 0..12) and their mixer words (`0x0052be44` / `0x0052be48`) are set to the maximum once, after the options are read, so a player who never opens the menu hears the launcher's levels; the menu's sliders still move them and multiply with these.
- **Custom soundtrack.** Every folder under `Mods\Music` (and the folder itself) that holds a `.bik` file is a pack with a tick box; a RETHAWED music pack works as it
  comes (its `pack.ini` names each file's band and title, `[PackInfo] Name` the pack). The game chooses its tracks as it always does (`redbook_next`, `0x004abcb0`, at a song's
  end, a level's start and on the pause menu's Sound > TRACK line). When it asks the music seam for a level song (`LTIX16`..`LTIX31`) while the level loop
  (`0x0046a3a0`, marked by the resolver) runs, the seam opens the playlist's song in its place: the game's fades, volume and pause apply, and the end of the file is the end of
  the song (`xa_done`). Which way to move is read from the game's own walk: the track before the one it last asked for is a step back, the same one is the same song (a song
  restarted after a cut scene), and anything else is a step on, so TRACK skips through any number of songs (the line reads just SKIP TRACK, no number: it would name the disc track a song replaced; with the custom soundtrack off it shows the game's number, or `---` with the music level at 0). Shuffle plays a new random order each time round, never starting
  with the song that ended the last. With the game's soundtrack included, its level songs are entries in the same list. Menus, the credits and the level's ambience (`LTIX00`..`09`,
  what plays with the music level at 0) stay the game's. A new song puts its band and title up (Display > HUD > Song title, with the custom soundtrack on or off) through the game's message layer (`Mess_AddMessage`,
  `0x004736f0`): its own font and its gap messages' pop (`0x00534ec8`), at the bottom left, small, about four seconds, once the level is back on screen (not under the pause
  menu, not with the HUD hidden). The font has letters, digits and a few marks: an accented letter is drawn plain, `&` as AND, anything else is left out. The game's own songs
  have no names in their files; `kGameSongs` names `LTIX16`..`LTIX30` from the soundtrack's published track list, by order (the files' lengths agree with that order: nine
  of the fifteen within three seconds of the list's, the rest within twenty-one). With the custom soundtrack off the seam only reads which level song the game asked
  for (the game's own file still plays) and names it once per level when it changes; the pause menu's TRACK line names the song it lands on.
- **The discs' soundtracks** (`src/launcher/disc_music.hpp`, `standalone_music.cpp`). An imported THPS1, THPS3 or THPS4 disc with songs puts its soundtrack in the same playlist, on from the import and with or
  without the custom soundtrack: Audio > Soundtracks has Shuffle, Match songs to levels (both only then), and a tick a game (THPS2 = the original songs, `disc_music.hpp` `kGameSongs`, `disc:THPS2/ltix16`) and a song (Choose songs). With no disc and no custom soundtrack a THPS2 song switched off makes the others a playlist in the game's order (`any_game_song_off`: `OT_MUSIC_DEFAULT` with `OT_MUSIC_FOLDERS_OFF`); with none off the game plays its own music as retail. The launcher passes
  `OT_DISC_MUSIC` only when a disc's songs are there, so without one nothing changes. Switched-off names go in `MusicFoldersOff`: `disc:THPS3`, `disc:THPS3/song16.xa` (a colon: never a folder of `Mods\Music`; THPS1's `.adx` files keep the `.xa` names of its PSX disc, `song_key`: `disc:THPS1/dk.xa`).
  Two settings stand for Shuffle and the original songs while the custom soundtrack is off (`DiscMusicShuffle`, `DiscMusicOriginal`, both on): the older two were stored off by everyone who never used
  them. With the custom soundtrack on the older two count, so a player who plays only his packs keeps that, plus the disc's songs. The page sets both together.
  **By level** (`OT_MUSIC_BY_LEVEL`): a playlist a game, each keeping its place; the game is the level set's, and THPS1 for rows 10 to 12 of THPS2's table; the player's own packs play everywhere, and a game with
  no song switched on plays them all.
- **Vehicle sounds.** Retail's emitters of one looping sound share its voice (`Audio_PlaySound` plays a slot on its first buffer). A car out of range asks `Audio_SetVoiceVolume`
  for silence, which stops the voice and clears its "playing" flag; the next car in range sees the flag clear and starts it again from sample 0, so two cars repeat the first
  slice of the sound every frame. PARTYMOD's fix (`sfx.c`) lets only the nearest emitter move the sound. Here the host's voice layer does it without knowing the emitters: per
  slot and tick (frame counter + animation clock) the loudest call wins (the level comes from the distance), and a silent call on a playing loop only mutes it, the stop
  happening when a whole tick passes with nobody wanting the voice. One-shots are untouched.
