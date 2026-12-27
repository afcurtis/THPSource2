# Cheats

Agent notes (plan Cheats.md, 2026-12-27). Classic Mode only (a Quick Start is Classic); any cheat on keeps scores, records and trophies from counting, except Stud, All stats up to 10, No blood and All skaters.
Settings: `docs/launcher/settings.md` (grep `OT_CHEATS`, `OT_UNLOCK`, `OT_CHEAT_BANNER`). The banner's drawing: `docs/launcher/trophies.md`.

## The original's cheats

**Earning.** Options > Cheats is greyed until one cheat is earned. One is earned for each career finished 100% with a skater (`game_cleared`: 50 goals, 3 golds): Tony Hawk 0, a created skater 1, the other pros the next free one from 2 on, the three hidden skaters 14, 15, 16 (`Career::new_cheat`; `front_load.cpp:347`, `front_update_screens.cpp:279`). Earned means listed, still off. The pause codes need nothing earned and earn nothing.

**The list cheats.** `0x0056a374`, 17 entries of 4 bytes: earned, by whom, value at +2. Order as on screen: 0 McSqueeb, 1 Spider-Man, 2 Officer Dick, 3 Skip to restart, 4 Kid mode, 5 Perfect balance, 6 Always special, 7 Stud, 8 Weight (50 to 150, 100 normal; 0 = not set up), 9 Wireframe, 10 Slow-nic, 11 Big head, 12 Sim mode, 13 Smooth, 14 Moon physics, 15 Disco mode, 16 Level flip. `Career::set_cheat` / `toggle_cheat` / `cheat_type` in `src/runtime/career.cpp` (about 756 to 1000). Big head and Kid mode exclude each other. `launch_game` (`core_display.cpp` about 512) puts 3, 7, 15, 16 into their words at each level start.

**The pause codes.** `src/runtime/bit_cheat.cpp`: the game hashes the buttons pressed with L1 held in the pause menu (`front_update.cpp:328`, argument 1) or on the main menu's wheel (`mainmenu_screens.cpp:126`, argument 0) and compares. Besides the list cheats:

| Hash | Does | Word | Cleared by loading a career |
|---|---|---|---|
| d7dda9e0 | trick points x10 | `0x0056b760` | yes |
| 5df28f1e | jetpack (the pad steers in the air) | `0x0056b7f0` | no |
| 943ed118 | gravity a quarter | `0x0056b7ec` | no |
| fb29f028 | game speed 125% | `0x0056a948` | no |
| 45a930ef | blood on / off (1 = on, the default) | `0x00533fa0` | set to 1 |
| 5b445bb0 f4301a14 17b941b1 522a8b6c ab93b12c 763a0dae | all stats 5, 6, 7, 8, 9, 13 | `0x0056b7f4` (Stud writes 10) | yes |
| 8112bf6a | all levels | `0x0056a8e4` | yes |
| 317f1f9d | all skaters (main menu only) | the skater rows | yes, then the earned ones again |
| 0517f426 | $5,000 | career record | no, in the save |
| b130bfc4 | all gaps | `0x0056a23c` | in the save |
| 2ab86343, a8a606ad | career finished: this skater (career mode only), everyone | career records | in the save |
| 33523575, c0a8f966 | fatter, thinner (in a level) | the skater | |
| 6083c9b6 | ends the run with 100,000 points (in a level) | `+0x16c` | |
| 70153315 | developer mode (below) | `0x0056a86c` | yes |
| 9b70c632 | secret names for created skaters (`kPresetsEnabled`) | `0x0056a904` | yes |

## Our table, scores and the banner

- **The table: `src/runtime/cheats.hpp`** (namespace `opentony::cheats`): `kCheats` (34 rows: `Id`, name, group, kind, one-line text, pause code, hash, word, `stops_scores`, `in_menu`; Developer mode is `in_menu = false`), `kStatCodes`, `kGroupNames`, `row(id)`. The names of the 17 are the game's, "STUD" and "skip to restart" written Stud and Skip to restart. Every code is in it and checked against its hash (`opentony_cheats_test`); none is missing. Codes with a one-word hash may not be the original spelling, but they work.
- **Read:** `read_state(byte, word, levels_opened)`, then `value(state, id)`, `is_on(state, id)`, `on_now(state)` (a bit an id), `stops_scores(state, on)`, `names(state, on)`. In the kits: `cheats_state()`, `cheats_on()`, `cheats_stop_scores()` (`standalone_cheats.hpp`); scores, stats, trophies, THPS4 and the challenges all ask the last.
- **Set:** ids 0 to 16 by `Career::set_cheat(list_index(id), value, apply)`; the others by `set_word(id, value, write)` (No blood is the inverse of the blood word; All stats shares its word with Stud, which writes 10 there). A `Kind::Once` has no state: what does it must also call `host_options().cheat_used(int(id), in_level)`, or the run it was used in still counts.
- **All levels** reads as off while we opened the levels ourselves (`OT_UNLOCK=levels`, Quick Start).
- **Classic only:** `host_options().cheats_off` (Arcade, the launcher's Split Screen): no code works, `get_cheat` answers off, `cheats_each_poll` puts everything back to off at every poll.
- **The banner:** `cheat_banner.hpp` (`Banner`), `OT_CHEAT_BANNER=1` (the launcher sets it always; tests must), not with `OT_HIDE_HUD`. It watches the state at every poll, so a menu or a code needs to call nothing. `cheats_assume(bits)` tells it of cheats the launcher switched on, or it shows in the menus and again at the first level.
- **Test:** `scripts/play/qs/cheats.py [CASE ...]` types codes in the pause menu headless (L1 is numpad 7) and checks banner and score file.

## The game's Cheats menu

- **The list, in order:** the 14 switches of the 17 (from Skip to restart), then 10x trick points, Jetpack, Low gravity, Fast game, No blood, All stats (Own, 5 to 10, 13), All levels, Secret names, All skaters, the hidden skaters' lines (Spider-Man, Officer Dick, Private Carrera, Tony's McSqueeb style; `cheats_show_skaters`: read from the skater rows, "???" while shut, Private Carrera "find all gaps", after the All gaps cheat "play a level", as the game opens her after a run; moved here from the top 2026-12-27, the person's ask), $5,000, All gaps, Finish career, Finish every career, Back. `cheats::menu_row(cheat)` says which rows are added, `changes_career(id)` which ask first, `kStatLevels` / `next_stat_level` the levels. The launcher's list: those with a switch (`switchable`), All skaters as one (`ticked`), and All movies (`OT_UNLOCK=movies`, no cheat of the table). Over the faces "Careers finished": a face is in color when that skater's career is 100%. The menu font has no brackets.
- **Switch:** `host_options().cheats_menu` (`OT_CHEATS_MENU=1`, always sent by the launcher; never with `cheats_off`). In Arcade and Split Screen Options > Cheats is greyed.
- **Code:** `options_controls.cpp`: `cheats_construct` (the "???" test is `0x00416940` there), `cheats_add_rows`, `cheats_add_question`, `cheats_ask`, `cheats_do`; `cheats_refresh` reads the words on each entry to Options, `cheats_store` writes ALL rows on leaving the page and on leaving Options. So nothing may change a cheat's word or byte behind an open Options screen. The rows ("???" or name) are built once per entry to Options.
- **Stud is All stats 10:** changing one moves the other. With Stud not earned, All stats 10 writes the word only and Stud's row stays "???"; any other level switches Stud off.
- **Cleared by the original:** a NEW CAREER or a load clears 10x, stats, All levels, Secret names, All skaters and No blood (`reset_runtime_state`), Jetpack, Low gravity and Fast game stay. Seen: switched on in the menu, then Career: 10x, No blood and All stats were gone at the career's start. Single Session keeps all. The launcher's are laid again after it.
- With one career file in the saves folder the game loads it by itself at start (poll 21 in the runs).
- **Secret names** works: a created skater named after one of 24 makers (table `0x00526bb0`: Kage, Mick West, Joel Jewett ...) gets that person's looks, hometown and age when the name is entered.
- **Developer mode** is code only, and does nothing in our launches (`BitKit::cheat_code`, `cheats_menu`): the original crashes with it too, at the next level's start (a write to address 2 at `0x0046d90e`; the skater's `+0xe0` / `+0xe4` are not made, `world_skater.cpp` 452). Seen in retail under GDB with the word set as the skater is built, 2026-12-27.
- **Fatter, Thinner, End run** are not rows: Options is not reached from a level; their text says so.
- **Test:** `scripts/play/qs/cheats_menu.py CASE ...` (rows, said, earned, level, save, load, names, maker). Pictures are taken by frame, up to 80 polls after the key.
- **Horse** (Classic's two player game) borrows ten words, clears them for the match and puts nine back (`NetGame::stash_career_state`, byte `0x006a3d60`; Low gravity's is not put back, the original's own): 10x, stats, Kid mode, Disco mode, Fast game, Low gravity and Secret names are off in it, the other list cheats stay. Its cleared blood word is not told as "No blood" (`cheats_state`).
- **All skaters** opens Private Carrera too; the three of the list do not. McSqueeb is a style of Tony Hawk (row flag 0x200), not a skater of the select.
- **Options is not reached in Arcade or the launcher's Split Screen**, so the greyed Cheats row there is seen by its ctest only (`opentony_options`).

## The launcher's cheats and the save

**Saves.** The save image is `0x00568a68`, 0x771 dwords, up to `0x0056a82c`: it HOLDS the cheat list (earned and value), the unlock flags `0x0056a68c` and the gaps. It does not hold the words from `0x0056a86c` on. A load runs `reset_runtime_state`, then `apply_cheats` (`career_save.cpp:177`). `prepare_save` is where a save is made ready.

- **INI and variable:** `[Game] Cheats` = `OT_CHEATS` = `perfectbalance,weight=90,allstats=13` (key: the letters and digits of the name), `[Game] UnlockCheats` = `OT_UNLOCK=cheats`; both empty for Arcade and Split Screen. Code: `runtime/cheat_choice.hpp` (`Choice`, `choose`, `parse`, `format`, `tooltip` (no pause codes in it, the person's wish), `Layer`), `cheats_rows` in the launcher's `main.cpp`, `cheats_start` in `standalone_cheats.cpp`.
- **Layer:** the career's own 17 values are kept beside the image and the launcher's laid over them, only when an image is made or loaded (`host_options().career_replaced`), never at a poll. `cheats_chosen` (the Cheats page left, a code's button) makes what changed the player's: a list cheat goes into the career; one with a word of its own that the launcher had on stays as the player left it until they quit. `career_write` puts the career's own values in the image while `MmuKit::save_file` writes.
- **Never the earned bytes:** `cheats_listed` (a bit a cheat) makes `Career::cheat_unlocked` answer yes; `cheat_earned` is the save's byte. The old build wrote all 17 as earned into careers saved with "All cheats unlocked": such a career keeps them (the person's own save has all 17; nothing tells them from earned ones).
- **"???":** a cheat that is on has its name though not earned (a loaded career with one on could not be switched off otherwise).
- **Polls come while `Career::reset_save_image` is still at work** at boot: the image counts as made once Weight's byte is not 0.
- **Trophies and Progress:** a career finished by a cheat, or All gaps, is told by the save alone (`finished_by_cheat`, `gaps_by_cheat` in `career_saves.hpp`: all cash words of levels 0 to 7, or all gap words, full); that skater's goals, medals and cash, or the gaps, are left out. Menu and codes write the same words. Older saves too.
- **Test:** `scripts/play/qs/launcher_cheats.py CASE ...` (name, save, load, own, unlock, finish, quick). Launcher pictures: `launcher_page.sh none consolepad:gameplay`.
- **All skaters** from the launcher (`allskaters`) sets `unlock_skaters` (`cheats_start` answers it): opened again at every poll, never in the save. In the game's menu it is done once and a load or a new career shuts them again.

## Tests

`opentony_cheats_test`, `opentony_options`, `launcher_core`; headless: `scripts/play/qs/cheats.py`, `cheats_menu.py`, `launcher_cheats.py`, `cheats_rest.py` (a case a Wine prefix of its own, four side by side).
