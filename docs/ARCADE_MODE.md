# Arcade Mode: code facts

The Standing facts of the closed plan ArcadeMode (A1 to A11, 2026-12-09 to 2026-12-12), kept here because the plans folder is not versioned. Milestone
names (A1..A11) are the plan's own. Player-facing behaviour is in `docs/launcher/home.md` and `docs/launcher/scores.md`; the scripts are in `scripts/play/qs/`.

Sections are milestones and later asks: `grep -n '^## ' docs/ARCADE_MODE.md`, then read only the sections the task needs. By topic:
menus, pause and end: A2, A3, A10, "Pause and end menus"; results, entry, recording: A6; boards and PROGRESS: A8, "Progress"; splits and speed runs: A7, "Speed run",
"Unfinished speed run"; career: A11, "CAREER pages", "New York subway"; level pages and parks: "Level pages", "Parks page"; competition: A10, "Competition ladder (retired)"; Arcade Settings: A4, A4b, "Deck and trucks";
the launcher: A5, "Stats editor"; sky, camera, sounds: A3, A3b, "After the plan", "Menu camera"; what is ridden, the golf cart: "Kart".


## A1: what the plan rested on (level change, idle skater, capacity, scores, launcher)

A1, 2026-12-09, read at THPSource2 `9835b34`. The timings are the person's own runs on the RTX 5070 Ti machine (`THPSource2-test\Logs\runs\2026-12-07_*`, diag scene lines); the rest is from reading the source.

- **Mode and level change (step 1).** The route exists: the end menu's Level Select under `quick_play` sets `host_options().quick_next_level` and status 8; `options_each_poll` resets `g_quick.level_select = 0` and the game goes out through the shell, whose level select `options_before_call` answers again (`kLevelSelectScreen`: writes `kFrontMode` from `quick_front_mode()`, the skater, max stats, `challenge_prepare_level()`, the level). The mode is read there, so a **mode change is the same trip**: set `g_options.quick_mode` (and level) before resetting `level_select`. Nothing more is needed in the shell.
  - **Cost, measured:** from leaving the level to the new level's first frame, 1.0 to 1.9 s (NYC to School II 1.6 and 1.9 s, School II to NYC 1.7 s, NYC to Hangar 1.0 s, Hangar to Marseille 1.3 s). A Retry of the same level, in place, is about 0.1 s.
  - **What the player sees:** the shell runs for **2 frames** (diag scene "menu"), then the loading screen for the rest. A2/A3 must cover those 2 shell frames (hold the last level frame, or a black fade) or they flash the main menu.
  - `scripts/play/qs/level_select.sh NAME 3` does **not** reach the level select on NYC (its key polls are timed for level 4): the run ends with no `level select, level N next` line.
- **Idling skater under a menu (step 2).** In-level menus are statuses of `FrontScreens`. `display()` draws by status whatever `0x00561c04` is. `update()` runs in both branches of `core_main.cpp:575` (the front-end object is in the power-up list). Status 0 is play, where `case 0` checks for pause. So a new Arcade status with `0x00561c04` left at 0 draws the menu over a **running** level: traffic and objects move and the skater idles. To do:
  - Swallow the skater's pad while the status is up (the menu reads `poll_buttons()`; the skater reads the action states). A2 does this and checks it.
  - The stats collector counts skating only at `status == 0 && paused == 0 && pause2 == 0` (`stats_collector.hpp:226`). A non-zero Arcade status is not counted as skating.
  - Score: no input, no score.
  - Timer: free skate has none. A timed mode's clock runs while `0x00561c04` is 0, so a menu over a single session mid-run must freeze the world (`0x00561c04 = 1`, retail's frozen look) or hold the clock. After a run the clock has run out already.
  - `CoreKit::display` dims only when `0x00561c04` is set (`core_display.cpp:210`). A live backdrop is not dimmed; "dimmed" in the design means the frozen path or a host dim.
- **Live skater swap (step 3).** No. The skater's model, costume and textures are built during level setup (`core_main.cpp` ~840-950, skater manager). Nothing in the game swaps them in a loaded level. A skater or style change goes through the same shell trip: NYC reload measured at **1.7 s**.
- **Mouse to menu space (step 4).** This is already solved for the shell. `window_to_display` (`standalone_platform.cpp:464`) maps window to display through `shown_rectangle()` (Fit: aspect kept and centred; Stretch: the whole window) and the HUD's middle strip (`Display::hud_width`). For menu space: `menu_x = g_mouse_x * 512 / display.width`, `menu_y = g_mouse_y * 240 / display.height`. Retail's main-menu pointer is at (256, 120) at the centre of a 640x480 display. The shell's main menu hit-tests through `page_mouse_hook`. `pointer_hidden` already hides the pointer while a pad is in use.
- **Capacity (step 5).**
  - `CMenu` takes 15 entries (`front.hpp:25`, `check` in `cmenu_add_entry`). The Competition list (RANDOM, 3 contests, divider, 10 OPEN) is **exactly 15, none spare**.
  - The spacing (`+0x14`) must drop: 15 lines at 17 = 255 > 240. Use 14 or less (210), and leave room for the TO BEAT line.
  - Mess messages are heap nodes (`Mess::alloc_node`) with no fixed count. Per-frame text (`mess_text` in `FrontScreens::display`, as `display_statistics` does) is bounded only by the 240-line layer. The results screen should draw per-frame, not through `Mess_AddMessage`.
- **Scores (step 6).**
  - `placing()` (`scores.hpp:534`): ties go to the earlier run. Rank is 1 + the runs strictly better on the board; `of` counts every run of the level on that board.
  - A speed run knows **only its final time** (`standalone_challenge.cpp` `elapsed`, stopped when the target goal bits are all set; it polls the goal word every poll). For A7, record each goal's `elapsed` there when its bit first appears. Stats' S12 `goal` lines are ms of *skating* into the visit, not the run clock: do not use them for splits.
  - Cheats: `score_recorder.hpp` marks a run dirty for a cheat seen at status 0 or 1. Arcade runs reach it as long as they are modes 1/3 through `switch_on_end_level`. A new Arcade status is not 0 or 1, so a cheat turned on *only* while an Arcade menu is up would be missed. Cheats are typed in the pause menu, so this is fine unless Arcade's pause becomes a new status (then add it to that check).
- **The launcher (step 7).**
  - `settings` is read once, in `init` (`main.cpp:212`). After the game exits (`Task::Kind::Play`, ~`:1354`) only the bindings are re-read. `write_settings` writes every key from memory (`save_settings_only` from `saved_settings`, `:857` from `settings`), so today any later save **overwrites** what Arcade wrote. A5 must re-read `[Game]` and `[Atmosphere]` into `settings` and `saved_settings` there.
  - Readers of the home form's values: `quick_level` (the home page's level hotkey `:579`, the TO BEAT line `:5102-5141`, the speed-run check `:5274`); `quick_skater`/`quick_look` (Edit Tricks' start skater `:5934`, the reset at `:6446`); the Shuffle summary `:4799`; `launch_environment` `settings.cpp:929`.
  - **Split Screen does not read QuickSkater.** P1 has its own `[SplitScreen] P1Skater/P1Look` (`settings.cpp:620`). The A9 checklist line "Split Screen with the Player tab's skater" is wrong as worded: either keep Split's own P1, or have A5 seed it.
  - The Last run card reads `sessions.txt` (`last_session_line`) and the scores file, never the form.

## A2: `OT_ARCADE` and the Arcade menu

- **A2 (2026-12-09).** `OT_ARCADE=1` (host_options `arcade`, `arcade_menu`, `arcade_release`, `menu_mouse`): always level 3, free skate, max stats, unlocks; ignored with `OT_SPLIT_SCREEN`. The menu is status `kStatusArcade = 0x41` in `kMenuRestart`, opened from `FrontScreens::update` case 0 at the first play frame; code in `front_update_late.cpp` (`arcade_menu_open/update`, `menu_mouse`), strings at scratch `0x7ff0fe00`. Menu x is `0x98` (left third): centred, it covered the skater. Greyed lines use `cmenu_disable` (`entry_off` hides them). Pad swallowed by clearing the action states each frame (0x00489670), and after a choice until the buttons are let go. Esc is not the in-level menus' Back: the host turns an Esc press into `menu_mouse.back`. Camera (rejected in play, see A3's fixes): `freelook::hold/release` with three looks (`OT_ARCADE_CAMERA`, `arcade_each_poll` in `standalone_options.cpp`); HUD hidden while the menu is up. Sunset: `OT_ARCADE` with no hour sets 19.0 (atmosphere is parsed before the quick start, so the check reads the flag). No pointer arrow is drawn in a level: hover highlights only. `OT_ARCADE` in the launcher's environment passes to the game (the .bat).

## A3: skater under menus, camera, pointer, level lists, TO BEAT, starting runs, pause and end menus

- **A3 (2026-12-09).**
  - **Skater under the menu.** Two causes. (1) `0x00489670` clears only the press latches; the held bytes and sticks stayed. `CoreKit::game_input_update` now keeps both pad blocks in `host_options().arcade_pad` and clears them while status is 0x41/0x42 or `arcade_release`; `FrontScreens::update` puts the copy back for its own read, then saves what it consumed and clears again. The copy is put back before the next poll: clearing the blocks alone wiped the held history, so a held key became a new press every frame (one Enter opened the level list and chose from it). (2) A level starts with the skater rolling and pushing, with no pad at all (6M Q12 per second). Under the menu the skater's velocity (+0x4c) is zeroed and its position (+8) put back each frame. Checked by `scripts/play/qs/arcade_flow.sh`: x and y unchanged over 300 polls of held Left; z wobbles 2 units within a frame.
  - **Camera.** The free-look distance +0x90 and the picture's centre moved right by 30% of half the width (`view_shift_percent`). The shift is applied to the edges' centre (`edges + 0x10`) in `RenderKit::view_matrices`, not to the GTE OFX alone: the 64-bit host drawing (`draw_kit.cpp`) reads the edges' centre. `OT_ARCADE_CAMERA` and the three looks are gone.
  - **Pointer.** The game's own arrow: `engine(0x004dc020, {1})` (Mouse_EnableCursors) when an Arcade menu opens, as the pause menu does. `CoreKit::display` draws it every frame once loaded. The pause and end menus take the mouse in Arcade too. Mouse presses count only at statuses 1, 0xe, 0x41 and 0x42, so the Esc that paused is not the pause menu's Back.
  - **Sky.** No forced Sunset. Level default is the level's own hour (NYC: night).
  - **Level lists.** Status `kStatusArcadeLevels = 0x42` (`arcade_lists.hpp`, ctest `opentony_arcade_lists_test`). Line spacing: 13 for 15 lines, 14 for 14. The list sits 8 lines up, and TO BEAT is drawn at y 0xe2, scale 0xa0. The Competition divider is a greyed "OPEN" heading; its levels are not suffixed. The cursor's "last level played in a mode" is this session's only, not read from the file.
  - **TO BEAT.** `host_options().arcade_to_beat`, set by `standalone_scores.cpp`, re-reads `highscores.tsv` when its time changes. Your rows are those with the launcher's initials. Texts: "NO SCORE YET", "TO BEAT  YOUR BEST v", "TO BEAT  v ABC   YOURS v|NONE".
  - **Starting a run.**
    - Same level and mode, level running (the home's New York free skate): until 2026-12-13 the menu closed and play went on from the menu's view. Now it is a pick like any other (the shell trip below: loading screen, the level's own start; `arcade::retry_in_place`, ctest `opentony_arcade_lists_test`). The home is always THPS2's New York (`arcade_line_go`, the Settings reload), never a THPS1 level.
    - Same level and mode, level frozen (after a run, from pause): retail's Retry in place.
    - Anything else: `quick_next_level` plus `quick_next_mode`, then status 8. `options_each_poll` sets `quick_mode`, `arcade_mode`, `speed_run` and the recorder's speed-run flag. The shell's frames are held: `ot_standalone_hold_present` while `0x0056a8d0` is neither 0 nor 7, so the present is skipped and the window keeps the faded frame.
    - Every speed run is to 100% (`OT_SPEED_RUN_CASH` was removed 2026-12-13).
    - `challenge_prepare_level` under Arcade clears the contest byte it set on an OPEN level earlier, and resets `judge_level` and `hold_intro`.
  - **Pause list.** Built in place of retail's under Arcade. The End Run line is hidden in free skate. CHANGE LEVEL and ARCADE MENU are scratch strings at `0x7ff0fee0` and `0x7ff0ff00` (`arcade_line_chosen`); they delete the pause menu and keep the level frozen.
  - **End menu.** `FrontScreens::init` rebuilds `kMenuEnd` under Arcade (Retry, CHANGE LEVEL, Watch Replay, ARCADE MENU, Quit). Retail's case 0xe handles Retry, Watch Replay and Quit.
  - **Not done in A3.**
    - END RUN still ends a timed run as retail's does: statistics, and a score of more than 0 is recorded. Only CHANGE LEVEL, ARCADE MENU, RETRY and QUIT leave a run without recording it. The person may want END RUN to record nothing too.
    - No headless check of a finished run writing one row: a run is 2 minutes, or goals to complete. The recording path is unchanged; `score_recorder_test` covers it.

## A3b: home, sky, skater pose, quit text, next track

- **A3b (2026-12-09).**
  - **Home.** `HostOptions::arcade_home`: true at the boot and after ARCADE MENU, false once a level list chooses (`arcade_levels_update`). ARCADE MENU (`arcade_line_chosen`) sets `quick_next_level` 3, `quick_next_mode` 0, `arcade_menu`, status 8: the same shell trip as a level list, and the menu opens at the first play frame. The home menu opens on FREE SKATE.
  - **Sky.** Arcade turns the atmosphere on (`hour=own` when no `OT_ATMOSPHERE`; `standalone_video.cpp` sets the sinks for `OT_ARCADE` too). `arcade_each_poll` holds the hour at the PC's local clock and the weather at Clear while `arcade_home`, and puts back the launcher's hour and weather (as read at boot) when it ends.
  - **Skater pose.** Autokick is written 0 while an Arcade menu is up (with no autokick, the held skater stands instead of pushing; the headless check shows about 100 pixels change in the skater's area between frames). The turn: `HostOptions::kArcadeTurn` (0x6c0, about 152 degrees) applied once to the matrix at +0x2e58 (stored as m[row*3+col], col 0 right, 1 up, 2 forward) and the basis words (+0x3100 col 0, +0x310c col 1, +0x30f4 col 2). Both are held every frame and put back when the menu closes into play. **The follow camera does not follow the skater's facing** when the skater stands still: no yaw compensation is needed (a yaw of -turn swung the view away).
  - **Quit text.** The cell 0x0052e970 (`kQuit`) points to a scratch "QUIT GAME" (0x7ff0ff20) under Arcade, so retail's `choice(..., kQuit)` checks still match.
  - **Next track.** Hotkey `NEXT_TRACK` (launcher `Hotkey::NextTrack`, default N 0x31) sets `HostOptions::next_track`. `FrontScreens::update` calls 0x004abcb0(1), the sound page's next track, in a level only (not in the shell).
  - `scripts/play/shots/level.py` takes `OT_ARCH=64`.

## A4: Arcade Settings

- **A4 (2026-12-09).**
  - **Model.** `src/hooks/kits/arcade_settings.hpp` (ctest `opentony_arcade_settings_test`): rows, steps (RANDOM after the last value, round), `from_ini` (the launcher's `read_settings`), `to_ini` (only `QuickSkater`, `QuickLook`, `ShuffleSkater`, `TimeOfDay`, `Weather`, `ShuffleTimeOfDay`, `ShuffleWeather`), `roll` (the launcher's Shuffle draws). The standalone now links the launcher's `core/ini.cpp` and `core/settings.cpp`.
  - **Menu.** Status `kStatusArcadeSettings = 0x43`, in `kMenuRestart`, lines in the quick level names' slots; "LABEL  VALUE" at 3/4 of the menu's scale, left-aligned at x 0x14 (centred at 0x98, "WEATHER LEVEL DEFAULT" ran off the left). Left/right on either pad (the sound page's latches 0x0056b079/b089, 0x0056b1e5/b1f5), select or click steps right; the list is rebuilt each step (STYLE hides for a one-style or RANDOM skater). Back writes the INI (re-read first, only when changed) and opens the main menu on SETTINGS. Level default shows as DEFAULT, Day to Night as DAY TO NIGHT. The 32-bit hooked build has no `arcade_setting`: SETTINGS stays greyed there.
  - **Applying.** `HostOptions::arcade_pick` (called by a level list's choice) rolls RANDOM once per pick; when the roll differs from the level loaded (`g_arcade_settings.loaded`), even the same level and mode go through the shell trip (no Retry in place, no play-on). The trip sets `quick_skater`/`quick_look` and the sky (`arcade_apply_sky`: hour per `time_of_day_hour`, weather, Day to Night's pass with 120 s for a speed run). Retry keeps the roll. Home keeps the clock sky, clear.
  - **Boot.** The INI (`OPENTONY_SETTINGS`) gives the rows; the boot skater is `OT_QUICK_START`'s when given (look from `OT_QUICK_LOOK`, else the file's), else a roll. Arcade with no `OT_ATMOSPHERE` parses the launcher's fixed weather values (intensity 0.4, wind 0, wet 0.6, cover 0.6). Ground mist and `OT_LIT_TEXTURES` still come only from the launcher's env (A5: the Arcade tile should always send them).
  - Checked by `scripts/play/qs/arcade_settings.sh` (11/11) and `arcade_flow.sh` (12/12).

## A4b: live time and weather, Settings keys, menu trims

- **A4b (2026-12-11, the person's asks after A4).**
  - **Live home.** Time and weather steps apply to the sky at once (`arcade_setting` rerolls that row into `loaded`, `arcade_apply_sky`); the home sky is the Settings' (A3b's clear clock sky is gone). A skater or style step waits `kSkaterSettle` (40 frames) and then reloads the home (ARCADE MENU's NYC trip, `HostOptions::arcade_settings_skater`), reopening Settings on the row (`arcade_reopen_settings`); Back with a reload pending reloads and opens the main menu on SETTINGS (`arcade_reopen_main`). APPLY is always the last row (the menu never changes shape): greyed and skipped (`arcade_setting_off`) until a skater or style step waits. Settings is always the menu's view (`arcade_each_poll`).
  - **Keys.** Time and weather are `[Arcade] TimeOfDay/Weather/ShuffleTimeOfDay/ShuffleWeather` (default 3 Sunset, 4 Clear since 2026-12-13, later that day; 1 Dawn, 3 Snowy before); the launcher's `[Atmosphere]` is Career's. Skater stays `[Game] QuickSkater/QuickLook/ShuffleSkater`. Time 5 shows FAST CYCLE (always 120 s in Arcade), 6 REAL TIME (clock hour, kept each poll). Classic Mode's and Split Screen's lists are the same seven from 2026-12-20 (`hour=clock` for Real Time, `day=120` for Fast Cycle).
  - **Menus.** No WATCH REPLAY in Arcade's end and heat menus. TO BEAT is left-justified at x 0x20. The goal/rules loading screen shows PLAY alone in Arcade; since 2026-12-13 its Back (Esc, B) does nothing, as in the launcher's quick starts (`goals_loading.cpp`, the `quick_wait_play` branch; before, it went home through `arcade_open_levels`, which nothing sets now).
  - Checked: gates full 126/126 (`--env OT_ARCADE=1`), `qs/arcade_settings.sh` 16/16 (needs 7000 deliveries: two reloads), `arcade_flow.sh` 12/12.

## A5: launcher home, Player tab, Arcade launch

- **A5 (2026-12-11).**
  - **Home.** `home_page` is Play only: Classic Mode, Arcade Mode, Split Screen, Network Play stacked at one size (from 2026-12-12; docs/launcher/home.md); the Last run card on the right (50/50), level with the tiles. `home_setup`, `home_quick`, `mode_button`, `best_on_level` and the R2/L2 level step are gone. `last_mode` `kLastModeArcade = 5` (nav spot side 1, 6). `--page speedrun` is gone; `--page player` opens Settings > Player.
  - **Player tab.** First of 7 Settings tabs (`player_tab`): You (Initials, Skater + Shuffle, Style, Tricks), Arcade Mode (`[Arcade]` time with Fast Cycle and Real Time, weather), Classic Mode and Split Screen (`[Atmosphere]`). The launcher now reads and writes `[Arcade]` (`Settings::arcade_*`, default Sunset, Clear). Split Screen's P1 stays its own (`[SplitScreen] P1Skater`): not seeded.
  - **Arcade launch.** `Settings::arcade_start` (never stored): `OT_ARCADE=1`, no `OT_QUICK_START`/`OT_QUICK_MODE` (the game reads the skater and sky from the INI), `OT_ATMOSPHERE=hour=own,weather=clear,<fixed weather>[,mist=]` always (Career's `[Atmosphere]` not sent), `OT_LIT_TEXTURES` always, `OT_QUICK_TRICKS` from the Tricks row. Every other launch sets `OT_ARCADE` empty, so the old .bat route of `OT_ARCADE` in the launcher's environment no longer reaches the game.
  - **Re-read.** After the game exits, `copy_arcade_keys` takes `[Game] QuickSkater/QuickLook/ShuffleSkater` and `[Arcade]` from a fresh `read_settings` into `settings` and `saved_settings`.
  - **Count-up byte (2026-12-13).** A speed run left before its end (pause END RUN, CHANGE LEVEL, QUIT) kept `0x029da3a4` set: the next heat or session read its deadline (`+0x2cc8`) as the time, the clock stood at 1:00/1:01 and never ran out. `challenge_prepare_level` clears it before every run; `speed_run_poll` sets it again.
  - **One speed run.** Every THPS2 speed run is to 100%, THPS1's to its other goals (`challenge_prepare_level`: `g.cash = !g.thps1`); `speed_run_cash` and `OT_SPEED_RUN_CASH` were removed 2026-12-13. The Leaderboard's Speed Runs board and the Stats tiles read `SpeedRunsCash` only; the All goals / 100% switch is gone. `speed_run_level` is one list, `src/launcher/speed_run_levels.hpp`, called by both definitions. The `[Game] SpeedRunCash` key is no longer read or written (an old file's line is left alone).

## A6: results screen, initials entry, recording, house rows

- **A6 (2026-12-11).**
  - **Screen.** Status `kStatusArcadeResults = 0x44` (front.hpp). `FrontScreens::update_late` opens it under Arcade at the end-of-run menu (0xe) and the competition's heat menu (0x19) when `host_options().arcade_results_open()` says a run is waiting; Select, Back, a click or Esc leaves it to that status. An Arcade single session's `switch_on_end_level` goes to 0xe, not the statistics 0xd (only with the host's hook: the 32-bit build keeps retail's). The place word 0x0052bf34 is reset on leaving (no 0x2e entry in Arcade).
  - **Content.** `src/hooks/kits/arcade_results.hpp` (ctest `opentony_arcade_results_test`): header, result, status (#N OF M, NEW BEST, CHEATS ON - NOT RECORDED), a 5-row slice (two either side, the top 5 when below 20th or not ranked), vs your best (your rows = the launcher's initials), vs #1, highlights from the stats collector (`Collector::highlights()`, open visit else last; `stats_highlights` in standalone_stats.cpp: best combo, longest grind and manual, gaps with new ones). Lines are drawn per frame (`arcade_results_display`, mess_line); a pulsing line goes between the menu orange and gold. With the optional Extended font characters setting, count separators display as `/`; without it, ratios retain `OF`.
  - **Recording.** Arcade sets `Recorder::set_hold(true)`: a finished single session, speed run or competition is held (`held_`) and its `Outcome` kept for the screen (cheat and score-0 runs too, not written); leaving the screen writes it with the letters chosen (`release`), and a single session's row in the game's table gets them too. A held run is written with its starting letters if the next run ends or the game closes. A speed run's own career `run_end` (ignored) no longer writes the held run.
  - **Entry.** Top 20 opens it (top 10 before 2026-12-20), prefilled with the run's letters: up/down (the menus' held bytes 0x0056b098/0x0056b204, 0x0056b0a8/0x0056b214, edge-triggered; the wheel) change a letter, left/right (the sound page's latches) move. The game's stick reader 0x004ac370 does not see the keyboard in a headless run. The game's 0x0056a408 initials are not changed (that score only).
  - **House rows (2026-12-20, the person's ask).** The game's Score and Combo boards (results screen, High Scores, the level lists' TO BEAT) hold 20 placeholder runs a level, as retail's tables held eight (`Career::reset_save_image`): 20,000 down to 1,000 (Combo 10,000 down to 500) on every level, no scaling (the person), initials from retail's pool (VA 0x00524ed8, `kHouseInitials`), a pro each, fixed per level, board and row (`arcade_results.hpp house_rows`, `board_runs`). Never written to `highscores.tsv`, never the player's (`Record::house`, `is_mine`); a tie goes to the house. Speed run and competition boards have none. The launcher's boards read the file alone. So a 250 session ranks #21 and gets no entry; the person's real runs keep their order among the house rows.
  - **Keys without an entry.** `arcade_results_update` plays the letter (0x11f) and cursor (5) sounds only when `host_options().arcade_results_entry()` says the entry is open (before 2026-12-20 the arrows sounded on a screen with no entry).
  - **Card.** CHANGE LEVEL or ARCADE MENU from a free skate's pause with 30 s or more skated (the visit's skating ticks) shows the card, then the line's action. A top-20 combo's letters go on the visit's combo line when it closes (`set_combo_initials`). RETRY and QUIT from the pause have no card.
  - Checked: `scripts/play/qs/arcade_results.sh` 11/11 (speed run results, entry to VRT, written, end menu; the card, then the level list), `arcade_flow.sh` 12/12 (END RUN in a single session now passes through the results).

## A7: speed run splits

- **A7 (2026-12-11).** `highscores.tsv` column 13 `splits` (`goal:ms;...`, goal 0..9, in the order got; `sc::Split`, `splits_text`/`parse_splits`; bad entries dropped, never the line). A speed run's line with splits writes an empty `tricks` then the splits. Recorded in `speed_run_poll` (`SpeedRun::seen`/`splits`, reset at each run's arm, Retry too) from `elapsed` when a target bit first appears; `SessionResult.splits` -> `Record.splits`. Screen: `Screen::splits` (`split_lines`, matched by goal number against your fastest run on the board = `my_best`; no splits there: times only); with splits the slice, notes and highlights shift left 0x48 and the splits take x 0x148-0x1f4 from y 0x5c, step 0x0b. `OT_SPEED_RUN_TEST` gives every goal at once, so headless splits are all equal.

## A8: High Scores boards

The main menu's line is PROGRESS now ("Progress" below), status 0x46.


- The boards of A8 (statuses 0x45 / 0x46, a mode's Top 10 a level) and the summaries after them are gone since 2026-12-23: the launcher's Leaderboard has them.

## A9: player docs

- **A9 (2026-12-11).** PLAYING.md's Quick Start section is now Arcade Mode; README Gameplay lists Arcade and Classic; home.md has "Arcade Mode in the game" (the
  statuses and where a new one must be added); scores.md the splits column and the Arcade hold. Release notes: written at release time (`build/release/RELEASE_NOTES.md`, untracked).

## A10: QUIT, CHANGE LEVEL, lists, judging, boot screen

- **A10 (2026-12-12).**
  - **QUIT.** Under Arcade the `kQuit` cell (0x0052e970) points to "QUIT" (scratch 0x7ff0ff20, `arcade_write_lines`); the pause list is CONTINUE, RETRY, END RUN, CHANGE LEVEL, QUIT, the end menu RETRY, CHANGE LEVEL, QUIT, and `arcade_line_chosen` takes QUIT (also the heat menu 0x19's) to `arcade_line_go`'s home trip. The ARCADE MENU scratch line (0x7ff0ff00) is gone; the main menu's QUIT GAME is its own text.
  - **CHANGE LEVEL.** Opens status 0x41 with the mode lines alone (`arcade_menu_open(line, true)`; `g_arcade.modes_only`, `via_modes`, `modes_back`). The pause menu (`kMenuPaused`) is kept built for Back (case 0 `check`s it is 0 before a new pause: the level pick deletes it). `host_options().arcade_modes_list` keeps the run's camera and skater (standalone_options.cpp `arcade_each_poll`'s `up`).
  - **Lists.** `kSetLine` is gone; `level_list(kCompetition, true)` = RANDOM, 2 5 7, the other THPS2 rows, THPS1 17 20 22, then 14 15 16 18 19 21 (20 lines, scrolls).
  - **Judging.** `challenge_prepare_level`: `judge_level` 8 (Roswell) in the THPS1 set, 7 in THPS2's. Before, row 7 in the THPS1 set was Streets, all thresholds 0 (`Competition::judge_score` divides by them). THPS1 Skate Park/Burnside/Roswell have their own thresholds (30000/12000/5000, 40000/22000/15000, 40000/30000/25000).
  - **Boot screen.** `GoalScreens::loading_start` under `arcade && arcade_home`: `loading_show(0x0052e0a0 loadingt.bmp, 0x0052e08c no lines, prompts(0))`. The game's own startup screen before it is S2BGD0 (logo and copyright).
  - Checked: `arcade_lists_test`; `qs/arcade_flow.sh` (now with the modes list and its Back), `arcade_results.sh` (card then modes list), `arcade_boards.sh` (19 boards since T3: the script said 13), `arcade_settings.sh`; a THPS1 open contest (Warehouse) judged through heat 1; boot frames 2-4 = loadingt.bmp; gates full `--env OT_ARCADE=1` (pytest's two stale path tests fixed).

## A11: Arcade CAREER

- **A11 (2026-12-12).**
  - **Menu.** `ArcadeLine` order CAREER, SPEED RUN, SINGLE SESSION, GAP ATTACK, FREE SKATE, SETTINGS (`front::kArcadeSettingsLine` 5), PROGRESS, QUIT GAME (COMPETITION, the second line, went 2026-12-22: ClassicCareer.md C4); `kLineMode` gives a line's `arcade::Mode` (CAREER = 4 = `QuickMode::Career`), `mode_line` the reverse. High Scores keeps four modes (`arcade::kBoardModes`). The boot cursor is on CAREER.
  - **List.** `arcade::level_list(kCareer, thps1)`: RANDOM, 0 1 3 4 6, then 14 15 16 18 19 21. `host_options().arcade_career_state(level)` (0 locked, 1 open, 2 complete; null in the 32-bit build, CAREER greyed) greys locked lines (since 2026-12-24 dimmed, not disabled, on every page, a page not imported too: the cursor and the pointer stand on them and the LOCKED text shows; Enter plays the refusal sound). Cursor: last played while open, else first open not complete, else first open. RANDOM picks among open levels.
  - **Run.** Front mode 1 with the retail clock (`quick_front_mode`), waits on its goals screen (`player_starts_run`). `standalone_challenge.cpp`: `challenge_prepare_level` sets the level id; the video-masks call (every run's object set-up, Retry too) writes the record's goal word and both cash words from the progress (overwrite, not OR: a competition earlier set every goal there), snapshots the goals before; `career_poll` (status 0) merges goal word & 0x3ff and the cash words into the progress, saving when changed. `OT_CAREER_TEST=polls[:mask]`.
  - **File.** `Saves\arcade_career.tsv` beside `OT_SCORES_FILE` (`scores_folder()`): `# THPSource2 arcade career v1`, `level goals cash0 cash1`, decimal; whole-file write through `.tmp` + rename; a file that is there and cannot be read is never written over (2026-12-24). Model `kits/arcade_career.hpp` (ctest `opentony_arcade_career_test`): THPS2 counts bits 0-9 (10), THPS1 bits 0-5 (6; bit 5 is THPS1's "100% Goals", given with the other five since 2026-12-13: `career.cpp` `check_clear` takes 5 not 9 on a THPS1 row of the set); needed = half rounded up (3 of 6 as of 5).
  - **End.** `switch_on_end_level`: Arcade + mode 1 + not speed run + not a contest level -> status 0xb, retail's own level-goals screen (2026-12-12: replaces the results board; the strike-out, the cash count and sound 0xbc are `FrontScreens::update_late` case 0xb unchanged), always, even with no goal got this run (retail only enters it with `player+0x31e4` tapes; not the cash unlock messages 0x32 or the statistics 0xd). It reads the record's goal mask (`Career::got`, seeded from the progress at each run's start) and `kGoalsGot` 0x0055fd7c (`just_got`: set by `give_goal` during the run): the goals got this run strike out, earlier ones show plain. Rows whose goal type is -1 (the THPS1 set's 6..9) are skipped: no lone "$0" (not retail; THPS2's rows fill all ten). Accept goes to the end menu 0xe (not "Save Career?" 0xc; place word reset, no initials entry). The run is recorded as a `career` row (Single Session board): `arcade_results_open` (asked at 0xe) takes the outcome, `release`s it with the launcher's letters and returns false, so no results board (log `scores: arcade CAREER run written silently`). `career_result` and `Input::career_*` stay for the board's tests, unused by the game. `OT_CAREER_TEST` also ORs its mask into `kGoalsGot` so the screen strikes them out (its cash total reads low: the test gives no cash).
  - **Cash (2026-12-13).** `arcade_career_cash_generated.hpp` (`scripts/play/qs/career_cash.py`): each career level's goal cash by goal bit (THPS2 from the exe's level table, THPS1 from `convert.py GOAL_CASH`) and its cash pickups by number (kinds 24/25/26 = $250/$50/$100, numbered in TRG node order at the level's load, retail 0x00415510). `Progress::cash_total` sums a skater's got goals and pickups; `max_cash` every level's ($100,000: THPS2's five $57,500, THPS1's six $42,500 of goals at 4,000..11,000 a level; THPS1 has no pickups). Under the CAREER list, `arcade_to_beat(4, level)` returns "GOALS ...\nCASH $X OF $Y": `arcade_to_beat_display` draws the GOALS line `kArcadeCareerCashGap` (0xe) above the TO BEAT row in the yellow and the CASH line on that row in grey (0x80), on RANDOM too (level -1: CASH alone). Each CAREER run's set-up (`challenge_before_call`) writes the record's +0x04 (the goals screen's CAREER TOTAL) and +0x08 from `cash_total`, so that total is the same figure and the run's goals and pickups add to it.
  - **Yellow line.** `arcade_to_beat(4, level)` = `career_text`: "GOALS 6 OF 10", "... COMPLETE", "GOALS 3 OF 10  GET 5 FOR NY CITY" while the next is locked. The chrome font's `/` and a tick were not tried: OF and COMPLETE.
  - Not seen headless: a real goal's message and cash pickup under the seeded words, the goals screen's ticks, the results layout with the two career lines (the highlights may drop to one line). Retail career extras checked only as far as the end path above.
  - Checked: `opentony_arcade_career_test`, `arcade_results_test`, `arcade_lists_test`; `qs/arcade_career.sh` (two runs: 5 goals, School II opens, the file, the second run reads it), `arcade_flow/results/boards/settings.sh` with the new order; a CAREER list frame (School II start, Down skips the locked to Warehouse, locked lines ~30 % darker).


## After the plan: home camera, skater shuffle, goals screen Back, end menu

- **After the plan (2026-12-12, the person's asks).**
  - **Home camera.** The home's first play frame drew the game's own follow view and HUD before the menu's view (freelook hold, turn, shift): a jump into it. `ot_standalone_hold_present` now also holds the present while `arcade_menu` is pending at status 0, or a home menu status is up with `arcade_menu_view` still false (about 3 frames; the loading picture stays). `freelook::hold` sets `held` (`snapping()`): `camera_smooth.cpp` takes a slerp factor of 0 in both branches: the camera stays where the home opened it (0x1000 snapped it behind the skater a few frames in, a violent pivot in play). Headless shots (`OT_VIDEO_SHOTS`) are read back before the present is skipped: they still show that frame; the hold is seen only in a window.
  - **Skater and style shuffle (2026-12-23, the person).** Another level than the last one picked: a different skater (in his normal look), with ShuffleStyle a different style, alone or with him; the same level (a restart, another mode) keeps both; the first pick plays who the home shows (`arcade::pick`, `ArcadeSettingsState::level`). Until then:
  - **Skater shuffle (2026-12-12, replaced).** With ShuffleSkater on, the skater (and style) is drawn once at the launch (`arcade_settings_boot`, `a.loaded`) and held until the game exits to the launcher: `arcade_pick` (a level pick, also the home's trip after a level) copies `a.loaded.skater/look` into `a.next` when `choice.random_skater`, so only time and weather are drawn again (before, each pick drew a new skater, so QUIT home reloaded the level with another one). A skater or style stepped in Settings leaves RANDOM (`arcade::step`) and is the choice itself, applied by APPLY as before. Shuffle off: unchanged. The home's camera after a level exit was checked headless (`qs/shots.py`, shuffled skaters, 30 and 144 fps, QUIT from the pause and the end menu): the same framing as the boot home; a side-on camera seen in play was not reproduced headless and is not tied to the re-shuffle in the code (the camera is the level's, the model turn is drawn only).
  - **Goals screen Back** (gone 2026-12-13: Back does nothing there now). `arcade_open_levels` now goes home at the level's first frame (`arcade_line_go(0)`, QUIT's trip), not the mode's list over the level just loaded. No frame of that level is shown and its song is held: `ot_standalone_hold_present` holds while `arcade_open_levels`, or `arcade_menu` is pending at status 0 or 8 (the trip); `redbook_play` pauses a song started while `arcade_open_levels` (as on the home). Headless shots after the Back match the boot home's view.
  - **End menu.** RETRY, QUIT: no CHANGE LEVEL (the pause lost it in c37b48a). `kArcadeChangeLevel` and the modes-only list stay in code, unused by these menus.

## Pause and end menus, ways home, Settings STYLE, home start sounds

- **Pause and end menus (2026-12-13).** Pause: CONTINUE, RETRY, SOUND LEVELS, END RUN in every mode (retail's sound page 0x2f, Back to the pause; END RUN in a free skate goes to the end menu); no QUIT. End menu: RETRY, CHANGE LEVEL, QUIT; both of the last go home through `arcade_line_go` (the free skate card first, A6), landing as "Ways home" below says (first QUIT on QUIT GAME and CHANGE LEVEL on CAREER). The modes-only list is no longer reached.
  - **Ways home (2026-12-13, later).** The end menu's CHANGE LEVEL opens the home in the run's mode's level list, the level just played highlighted; QUIT (end and heat menus) and (until 2026-12-13) a goal screen's Back open the Arcade menu on CAREER, not QUIT GAME (a quick double press quit the game). `arcade_line_go` takes `arcade::home_landing` (`arcade_lists.hpp`, ctest `opentony_arcade_lists_test`): `host_options().arcade_home_list` (the mode, -1 the menu) and `g_arcade.last[mode]` = the level played (the list's cursor, `start_line`, wins over New York in play); `FrontScreens::update` case 0 opens `arcade_levels_open(mode)` there. A list the home opens in is the menu's view (camera, skater turn, shell music, HUD hidden, start loops held) through `arcade_home`: `arcade_each_poll`'s `up` and `ot_standalone_hold_present`'s `home_menu` take 0x42 with `arcade_home` (before, 0x42 was the menu's view only when opened from one). The pause's END RUN reaches the same end menu, so the same targets. `arcade_each_poll` logs `options: arcade: menu 0xNN on TEXT` as the cursor's line of 0x41/0x42 opens or moves (`qs/arcade_flow.sh` checks it).
  - **Settings STYLE.** Always a row (`arcade::rows` is the four); `arcade::off` greys it for a one-style skater (`HostOptions::arcade_setting_off`, `cmenu_disable`: in place, skipped). `Choice::picked_look` keeps the last style chosen: shown greyed, and a later skater with styles takes it back.
  - **Home start sounds (2026-12-13).** The home's first play frames start the level's start one-shot (sound 180, what the person calls the "revert" sound) and loops (the roll, sound 0 at 73500 Hz; sound 240 at 29400 Hz); the menu opening a frame or two later closes the skater's bank for shell.vab (`arcade_menu_music`) and the held skater's zero speed stops the roll that restarts on the surface's sound (0x38): loops cut 70 to 180 ms in, a low "burp" and a click at the boot and after every QUIT (and the one-shot cut too when the menu opened sooner). Now: `standalone_audio.cpp` `play_sound` starts no looping sound while `arcade_menu` is pending (one-shots play); `skater_sounds.cpp` (`handle_continuous_sounds`) starts nothing and forgets its four voices while `arcade_menu_view` (not stopped: their slots may hold shell.vab's sounds by then), so the roll starts fresh in play; `arcade_menu_music` sets `host_options().arcade_bank_swap` around its bank closes, and `free_sound` then leaves a one-shot still playing to its end on its own samples (`keep_one_shots`, `drain_finished` destroys the sound after). A first try that blocked every sound before the menu removed the one-shot and left the loops' burp (the person). Still heard after that (the person): New York's start script object (`script_object_command` 0x4507, sound 240, a loop at 29400 Hz) plays it and kills it a few frames later, on every New York start, retail's own; at 144 fps that lands just after the menu opens, so loops are now held off until the menu's view has been up 1 s (`host_options().arcade_loops_after`, set in `arcade_each_poll` on the home). Found on the person's PC with `perf/windows_rig.sh run LABEL ... OT_AUDIO= OT_AUDIO_TAP=<file> OT_AUDIO_LOG=1` (their sound and frame-rate settings): headless at 30 fps the loop started before the menu and was already blocked. Measured headless with `OT_AUDIO=disk OT_AUDIO_FILE=... OT_PACING=realtime OT_AUDIO_LOG=1 OT_MUSIC_LEVEL=0` (log lines carry ms since the first call; the video must be on, `OT_VIDEO_SDL`, for the sound to start): the boot's start sound decays to silence, no hard cut. A `qs/run.py` key script whose pause lands on a level's first frames cuts that level's start loops by the QUIT trip: an artifact of the script, not the player's path.

## Menu camera, loading screens, VIEW GOALS

- **Menu camera, PLAY alone, VIEW GOALS (2026-12-13, the person's asks).**
  - **Camera.** While `arcade_menu_view` (every home menu: main, level lists, Settings, High Scores) `CoreKit` case 0 of the viewport set-up (`core_display.cpp`) frames the game's second, far camera (0x182, 0x1e, -0xa0) whatever the player's camera (`OT_CAMERA`, the five views, the view button); the freelook distance and the shift still go on top. Play keeps the player's camera. Headless: the home with `OT_CAMERA_VIEWS=1 OT_CAMERA=3` is the same picture as with the default.
  - **Loading screens.** The career loading screen (`Career_LoadingScreen` 0x00415b30, a CAREER and speed run's) and the level 8/9 pictures go through `prompts()` too: mode 2, PLAY alone at x 0xea (centred), under Arcade and `quick_wait_play`. Not caught by headless shots (the load's frames are not numbered with the level's).
  - **Every run waits for PLAY (2026-12-23, the person's ask).** `player_starts_run` (`standalone_options.cpp`): under Arcade every run picked from a level list stays on its loading screen until PLAY (all modes, parks, contests,
    THPS4's career, the kart); the home (`arcade_home`: boot, QUIT, Settings' reload) does not, and a Retry has no such screen. Logged: `options: arcade: the loading screen waits for PLAY` / `is gone, the run plays`.
    `goals_run` reads the pads several times a frame and looked at the press after one of them: under Arcade every read's press is kept (`keep_press`), or about one Enter in three was lost.
    Headless: `tony/standalone_boot.py` sets `OT_ARCADE_TEST_PLAY=1` (only a speed run and a goals career wait, as before), so scripts' polls hold; `OT_ARCADE_TEST_PLAY=0` waits as a player's game does (`qs/arcade_wait.py`, every mode).
  - **VIEW GOALS.** The pause list under Arcade in CAREER (`arcade_mode` 4) and SPEED RUN (2): CONTINUE, RETRY, VIEW GOALS, SOUND LEVELS, END RUN. Scratch text `front::kArcadeViewGoalsText` 0x7ff0ff00 (ARCADE MENU's old slot, written by `arcade_write_lines`). Status `kStatusArcadeGoals = 0x47` (not in `arcade_status`: the run is paused, 0x00561c04 stays 1): `arcade_goals_display` lists the level's goals as the checklist names them (+0x53c2c4 short text, else +0x53c2c0; stops at an empty name), `Career_Got` ones grey with DONE at the right; any button, click, right click or Esc goes back to the pause (status 1). 0x47 joined the mouse-press statuses in `standalone_platform.cpp`.

## The line of buttons

- **What the buttons do (2026-12-24, LaunchFixes M4c).** With Button icons on (`HostOptions::prompt_token`; `docs/launcher/controls.md`), `FrontScreens::arcade_hints_display` draws one centred line at y 0xe8, scale 0x90,
  after the page (`display_page` is retail's 0x00451740): only what works there, at most four, a pad's button as a picture, a key's name in the yellow. By status: pause SELECT, CONTINUE; end and heat menus SELECT; sound
  levels CHANGE, BACK; home SELECT (its Back only moves to QUIT GAME, so it is not said); level lists SELECT, BACK, PAGE; Settings CHANGE or APPLY, BACK; PROGRESS SKATER, BACK; goals BACK or CONTINUE, MORE; gaps
  CONTINUE, MORE; results CONTINUE, or LETTER, MOVE, DONE (the entry's own hint goes). None in play, on loading pictures, or on the goals screen 0xb, whose own line is there. Back is the pad's B (circle), or Y (triangle) with the original Menu Back button (`docs/launcher/controls.md`); the
  game's menus read the grind button; a keyboard's is Esc. Low lines make room (`arcade_hints`): TO BEAT 0xda, `host_texts_display` lifts a line under 0xdc by 8. It is on the 2D layer, so every window shape has it in the 4:3 middle.

## Deck and trucks

- **Deck and trucks (2026-12-18, the person's ask; the rows DECK, TRUCKS and MOVES gone 2026-12-23: the launcher's alone, the game rides them and writes none of their keys, so what follows on their rows is history).** Settings rows RIDE, SKATER, STYLE (RANDOM with `[Arcade] ShuffleStyle`), TIME, WEATHER, APPLY (`arcade::Row`; the menu takes 8 lines). Each skater keeps its own (`Choice::decks/trucks`, `[Arcade] Decks/Trucks`, `Settings::arcade_decks/arcade_trucks`): every deck of the skater's own set (retail's Skate Shop scope: 8, a created skater's 20 with the 12 extras), all open; names from the exe (`core/deck_names_generated.hpp`, `scripts/play/qs/deck_names.py`). Both rows greyed "SKATER'S OWN" for a RANDOM skater. A deck step is pending like a skater step (`arcade_settings_skater`: APPLY reloads the home); trucks are not seen on the home and wait for the next level (`Run::truck` differs from `loaded`, so `arcade_pick` loads even the same level and mode). Applied at the level select after `options_choose_skater` (`write_arcade_equipment`): the bytes the Skate Shop's Accept writes, per character 0x0055fafa deck / 0x0055fb0e set / 0x0055fb22 trucks, player one's kept 0x0055fb36/38/3a and live 0x0056a2dc/0x0056a688/0x0056a2e0 (log `options: arcade: skater N rides deck D (NAME), X trucks`). Trucks: `SkaterKit::init_stats` copies the live byte to the skater's +0x29b7; the ground turn base is 0x3c/0x78/0xb4 (skater_action_step.cpp). **Stats:** `init_stats` raises the stats from the best deck the character *owns* (the record's +0x34 bits counted; deck n-1's three levels at +0xc/+0x10/+0x14), never the deck ridden, and Arcade owned one before (no bonus). With every deck owned, max stats (10s, 100) would gain: Speed (stat 3, cap 110) +10, Ollie (2, cap 130) +20, Landing (5, cap 130) +20; Air and Hangtime (+20 each) are capped at 100 (`kStatLimit` 0x005368d4: 100,100,130,110,100,130,100,130,130,130). Applied 2026-12-18 (the person's pick): `write_arcade_equipment` makes every character own its own set (0xff a pro, 0xfffff a created skater; never more bits than the set has, or `deck_record` reads past it), so every Arcade skater has the 5/5/5 bonus (shorts +0x29f8.. all 20; log `options: arcade: skater bonus 20 20 20 20 20, trucks N` at the first home menu of each skater object). Checked by `qs/arcade_settings.sh`.

## Competition ladder (retired)

- **Retired 2026-12-22 (ClassicCareer.md C4).** COMPETITION, its 19-level ladder (2026-12-18), its judging (`judge_thresholds`, `judge_bail_percent`), purses and medals are gone from the
  game: the contests are CAREER's ("CAREER pages"). The code is in 2cdb791 (`kits/arcade_competition.hpp`, `qs/arcade_competition.py`). `arcade::Mode kCompetition` (3) stays: the boards' and
  `QuickMode`'s number (the launcher's Quick Start competition is unchanged).
- **Files.** Nothing reads, writes or deletes `Saves\arcade_competition.tsv`. The archive step (`archive_competition_rows`: old `competition` rows to
  `highscores_competition_before_ladder.tsv` when the ladder file was missing) no longer runs; a file it made stays, and the ladder's own rows stay in `highscores.tsv` and on the boards.
- **C5 (2026-12-22):** `kCompetitionLadder` / `competition_step` are gone; the launcher's medals are the nine contest levels' (`launcher/stats.hpp kContestLevels`). `ladder_id` stays for `page_of`.
- **Crowd.** Arcade sets `quiet_crowd` for every run but a CAREER contest, and `crowd_everywhere` for a CAREER contest only: `AudioGame::has_crowd` takes it as the record's +0x3c crowd word.
  Only THPS2's contest banks hold the crowd's WAVs (bank 12 The Bullring: 44 loop `crowdwalaX`, 47, 48, 49, 50, 222; bank 9 Skatestreet: 44 loop `sscrowdwala1`, 47, 48, 49, 50, 222; bank 11
  its own; 46 and 0xed+0x30 exist in no bank, silent in retail too). `standalone_audio.cpp audio_keep_crowd` copies bank 9's six crowd entries into bank 16's unused tail (entries 59..65) before
  the THPS1 set first writes over banks 4..11, and `crowd_borrow` loads the copies whose ids the level's own bank did not load (`bank_has`, not the id map) with any level bank (4..17) while
  `crowd_everywhere`; `free_sound_bank` of that bank frees them (`crowd_return`; log `audio: competition crowd: N of Skatestreet's crowd sounds loaded with bank B`). Skatestreet's, not The
  Bullring's: The Bullring's 49 `mcrowdwhistle2` is at full volume in its first and last 50 ms, a hard cut; every Skatestreet clip fades at both ends.
- **What a medal needs per counted heat** (best two of three): the computer riders' marks are fixed (`kLadder` 0x00525774 975/920/870/820/520), a heat at t_low marks 820, t_high 870, t_mid 920,
  2x t_mid 975. The deduction is `rand * player+0x174` (u16): what +0x174 counts is not known; `competition: heat N trick score X, deduction word W` logs it (0 in headless runs).

## Speed run: no goals screen, no cash

- **Speed run: no goals screen, no cash (2026-12-13, the person's ask).** A speed run that got goals reached retail's level-goals screen (0xb) through `switch_on_end_level`'s `player+0x31e4` (goals got this run) branch, which comes before the speed run's straight-to-0xe branch; that branch now skips `mode 1 && speed_run`, so the run goes to its results and the end menu. Its goal rewards and cash icons (`give_goal`/`give_money` add to the record's +0x04 all cash earned, the goals screen's CAREER TOTAL, and +0x08 cash to spend) are taken back: `challenge_before_call` keeps both words at the run's set-up (once per run, Retry keeps them; `State::cash_record`) and `speed_run_poll` writes them back every poll (log `speed run: the run's cash is not kept`). Applies outside Arcade too. The stats still count it (the person: a speed run's cash counts in the launcher's stats and progress, in no career's cash): what the take-back removes is added per character to `g_cash_taken` (since the game started; `speed_run_cash_taken(character)`, standalone_options.hpp), and `standalone_stats.cpp` samples +0x04 plus that, so the visit's `cash` grows as if kept. Arcade CAREER's CASH line is from `arcade_career.tsv`'s masks, which a speed run never merges. Headless missed it because `OT_SPEED_RUN_TEST` set only the goal word; it now also sets `player+0x31e4` and adds $1000. Checked: `qs/arcade_results.sh` 14/14 (fails both lines with the end switch unfixed; its free skate half updated for the new pause), `qs/arcade_career.sh` 11/11 (Enter on the goals screen added: the run had stopped on it).

## Unfinished speed run, entry letters

- **Unfinished speed run, entry letters (2026-12-13, the person's ask).** END RUN before the last goal: at the end menu 0xe `arcade_results_open` (no outcome held) asks `speed_run_unfinished` (standalone_challenge.cpp; once per run, `SpeedRun::told`, reset at the arm) for the goals so far and opens the results screen only when one split beats the same goal of your fastest run (`arcade_results::beats_best`; `Input::unfinished`/`goals_total`: result `N OF M GOALS`, status `RUN ENDED - TIME NOT RECORDED`, unranked, no entry, nothing written, the board's top 5, `N GOALS FASTER THAN YOUR BEST`). No splits to compare (no run of yours with splits) or a cheat: no screen (log `no goal beat your best`). CHANGE LEVEL and QUIT from the pause do not pass 0xe: no screen. Entry: the letter under the cursor is white at scale 0xd8 (the others 0xb0) and its size pulses (`Text::grow` -> `ArcadeText::grow`, `arcade_results_display` adds up to 0x40), the other two the row's orange, centred at `kLettersX + k*step + step/2`; a key hint `UP DOWN LETTER   LEFT RIGHT MOVE   ACCEPT DONE` at y 0xd8 (the arrow glyphs 0x83 0x84 and 0x80 0x81 in place of the words with Extended font characters, 2026-12-20; highlights stop at 0xcc while the entry is open). The notes (vs best, vs #1, a CAREER run's two) start at 0xb0 a line (0x0e) apart; with more than fit above the hint (last note at 0xca with the entry, 0xda without) they start higher, not above the rows' end, and then closer (at least 0x0a): four notes put the last on the hint before 2026-12-20. Before, the cursor letter pulsed orange to gold beside orange letters: the person could not see which was selected. `qs/arcade_results.sh` covers both cases (`OT_SPEED_RUN_TEST_GOALS=0x3` at 0.5 s and 2 s against the 1 s run).

## Stats editor

- **Stats (2026-12-18, the person's ask).** The launcher's Settings > Player > Stats row opens Edit Stats (`View::ArcadeStats`, `arcade_stats_page`): per skater ten sliders 0..10 (default 10; the person: stop at 0, no negatives, though the record byte is signed and one player has no floor), Original stats (the skater row's base stats at row+0x144, a created skater's row 5 4 5 5 4 4 4 5 4 5 before its build offsets; the sliders greyed showing them), Deck bonus (on: every deck owned as before; off: decks-owned 0x1, no `init_stats` bonus), Default (this skater) and Default for all skaters. The bonus is added on top of any value, capped by `kStatLimit`. Keys: docs/launcher/settings.md. The game: `g_arcade_settings.file` read at boot, `write_arcade_stats` after `write_arcade_equipment` at the level select. No leaderboard tag. Checked by `qs/arcade_stats.sh` 2/2, `qs/arcade_settings.sh` all ok, `opentony_launcher_core_test`, gates feature (`--env OT_ARCADE=1`) failed=0.

## New York subway outside the career

- **New York subway open outside the career (2026-12-20, the person's ask).** The subway is opened by NY node scripts' IfCareerFlag (trigger command 0xcc, flags 5 and 6; SKNY_T.TRG has no IfGoal and no object-script 0x4122 — a raw scan for 0x4122 hits an offset table), set by SetCareerFlag only in game mode 1. `level_set::subway_open_outside_career` makes every NY flag read as set under Arcade (`host_options().arcade`) when the mode is not 1 (Free Skate, Single Session, Competition; Classic stays retail's); Career and Speed Run (both mode 1) keep the goal. Applied in `world_script.cpp` 0x4122 and `world_trig_commands.cpp` 0xcc; not under the THPS1 set.

## Progress

- **PROGRESS (2026-12-23, the person's pick: "how far is this skater in each game?").** The main menu's PROGRESS (`kArcadeProgress`) opens straight on one page for the
  loaded skater, status 0x46 `kStatusArcadeProgress` (`arcade_progress_open` / `_update` / `_display`, drawn by `host_texts_display`). Left / right, the wheel or a click on
  PREV / NEXT changes skater (host `arcade_progress_skaters`: the Settings' `quick_skater_offered` skaters, the discs' and the loaded one); Back is the main menu on PROGRESS.
  - `kits/arcade_progress.hpp` (ctest `opentony_arcade_progress_test`): `games` (THPS1 36 goals, THPS2 50, THPS3 50 when `thps3_in`; the host adds THPS4 from `thps4_totals` when
    its goals are in), `page_lines` (a row a game: GOALS got/of, GOLD got/of its contests, GAPS landed/of all its levels; COMPLETE n%), `percent`: goals + golds + gaps got of all, rounded down; a THPS4 gold is
    already one of its goals and counts once.
  - **GAPS (2026-12-24, the person's picks).** Every gap the skater landed without a cheat in any mode, Classic too (`stats.tsv`: `stats.hpp gaps_by_skater`, `game_gaps`), of all the game's levels
    have, career levels or not. The `.SAV`s' gaps are no skater's in particular and are left out. `level_set_gap_names` reads both imports' gaps.bin, as the home has THPS2's set in. In COMPLETE % and in the launcher's Completion.
  - **Equal to the launcher's Completion of a skater** (`stats.hpp skater_career` + THPS4's + `game_gaps`; checked in `launcher_core_test`) since "One career" below.
  - **One career (2026-12-23, ArcadePolishDec23 M3d).** `career_load` (once a start, Arcade only) joins to every skater's `arcade_career.tsv` lines what Classic Mode's `Saves\*.SAV` hold (goals, best
    medals, cash pickups) and the best medal of each contest in `highscores.tsv` (`launcher/arcade_saves.hpp` `join_careers`), then writes the file if anything was new. A set, so levels open by it and
    cash is paid once; the `.SAV` is only read and nothing goes back into Classic. Goals got only with a cheat on (`stats.tsv`) are not joined.
  - **Cheats (2026-12-24).** From the poll a cheat is on, a CAREER run keeps nothing (`CareerRun::cheat`, as THPS4's); what it got before stays. The goals screen says "A CHEAT WAS ON: GOALS AFTER IT ARE NOT KEPT"
    (`arcade_run_note`). Goals an older build kept are taken out once (`drop_cheat_goals`, then the file says `# cheats checked`) and can be got again; the levels they opened stay open (`# opened` lines).
  - **Not kept.** `kits/career_store.hpp`: a career file that cannot be read or written makes the Arcade menu say "YOUR PROGRESS IS NOT BEING SAVED" (`arcade_notice`); tried again every two seconds of the
    menu, and a file that could not be read is then joined with the session's progress.
  - **A controller unplugged in play** opens the pause menu in every mode, for both pads (`kits/pad_watch.hpp`, `pause_without_pad`, `host_options().request` 1); not for a player who used the keyboard last.
    The one career's log: `career: Classic Mode's saves and the older contests add to it`. Headless: `qs/arcade_one_career.sh`.
  - Read with `Career::find`, never `of()`, so paging gives no skater the v1 file's shared career. Log: `challenge: progress: skater N NAME | THPS1 6/36 0/3 | ... | 5%`.
  - Gone with it: the submenu (0x45, unused now), LEVELS' best scores (`board_view`, `summary_view`, `arcade::board_levels`), SKATERS' cash, the two preview lines.
  - Checked by `scripts/play/qs/arcade_boards.sh` (its own folder, a seeded career, THPS3 + THPS4 imported; pictures of the page).

## Level pages (THPS3+4.md L5b)

- **Level pages (2026-12-21, the person's ask; order and RANDOM from L9).** FREE SKATE and SINGLE SESSION (64-bit, `thps1_levels`) show five pages, left
  and right (the pads' latches 0x0056b079/0x0056b1e5/0x0056b089/0x0056b1f5, or a click on PREV/NEXT or the extended font's arrows; L1/L2 and R1/R2 too, here and in PROGRESS: `Buttons::page`, taken in `poll_buttons` before it clears those latches) round them: THPS1
  (14..22), THPS2 (0..9), THPS3 (23..31), THPS4 (32..39), PARKS ("Parks page" below). `arcade_lists.hpp` `paged`, `page_levels`,
  `page_list`, `page_of`, `page_step`, `kPageTitles`, `kPageSets`; `front_update_late.cpp` `g_arcade.page`, `arcade_page_title_display` (title at y 0x1a,
  arrows at the menu's x -/+ 0x60), the page's lines from y 0x2e at 16 apart, `kArcadePageVisible` = 11 on screen (to y 0xce). The list opens on the page of
  the level last played in the mode (else the level in play: New York's THPS2 at the boot); a page turn puts the cursor on its first level. Speed run,
  career and speed run have pages of their own ("CAREER pages", "SPEED RUN pages").
- **One RANDOM for the levels (L9).** No RANDOM at the top of a level page: `page_list` pads a page with `kDivider` lines (blank, disabled: CMenu's cursor
  passes over them) to `kPageRandomLine` = 10 and puts `kRandom` there, so RANDOM is on the same line (y 0xce, right under THPS2's tenth level) on all four
  pages. It picks from `random_pool(imported_sets)`: every level of THPS1, THPS2 and the imported THPS3/THPS4, never a park.
- **A page not imported** (`host_options().imported_sets`, bit 1 << set, from `level_set_imported` at the Arcade start: every level file in the import
  folder): the level lines disabled (CMenu's half brightness), the cursor on RANDOM (the page's live line: CMenu loops forever when every line is disabled;
  before L9 a NOT IMPORTED first line), Enter on a level does nothing, RANDOM picks as on any page; under RANDOM at y 0xe0/0xec "IMPORT YOUR THPS3 PSX DISC" /
  "LAUNCHER: SETTINGS, SYSTEM" (one line at 0xda with the line of buttons on). (The page title and that hint are drawn by `arcade_to_beat_display`: a run with no score file draws neither.)
- **The set swap** (`options_each_poll`): `arcade::set_of(next)` picks the set, `level_set_apply` swaps, `next -= set_first`; a refused set (files gone)
  goes back to THPS2 and New York. The level in play's id is `arcade::level_id(row, level_set)`.
- **Recording:** scores and stats of THPS3/THPS4 runs are kept (the L5 skips are gone): `scores::set_level(level_set, row)` in `standalone_scores.cpp`
  (run end, combo card, sessions) and `standalone_stats.cpp`. (Until 2026-12-23) PROGRESS's boards (`board_levels(mode, thps1, imported_sets)`) added the imported sets'
  levels to FREE SKATE's and SINGLE SESSION's (and the summary's).
- Checked by `scripts/play/thps34/arcade.py PAGES [--none]` (FREE SKATE, right PAGES times, Enter: Foundry with 1, College with 2).

## CAREER pages (THPS3goals.md G4, ClassicCareer.md C3)

- **Three pages (2026-12-21, the person's choice; THPS4's, the fourth, below).** CAREER (64-bit) shows THPS1 | THPS2 | THPS3 with FREE SKATE's title and arrows, no RANDOM. Since C3 each page
  is its game's whole career order, contests in place (`arcade_lists.hpp` `career_page(page, true)` / `chain_page(mode, page)`; SPEED RUN keeps the goal levels):
  THPS2 Hangar .. The Bullring (0..7), THPS1 Warehouse .. Roswell (14..22), THPS3 Foundry, Los Angeles, Rio, Suburbia, Airport, Skater Island, Canada, Tokyo
  (23..30; Downhill never). The nine contests: 2 5 7, 17 20 22, 25 28 30 (`arcade_career.hpp contest`).
- **Unlocks: each game's own rule** (`arcade_career.hpp`, ctest `opentony_arcade_career_test`; the rule of retail's `level_open_career_mode` 0x00415910): a level
  is open when every row of its game up to it is met; a row with no medals need needs the game's counter, else that many of its contests with a medal. Counter:
  THPS2 its cash (goals + pickups + purses of ids 0..7), THPS1 its tapes (goal bits 0..4 of its goal levels; the 100% row is no tape), THPS3 its goals got on its
  goal levels. Needs: THPS2 `kThps2Needs` (School II $1,000, Marseille $3,000, NY City 1 medal, Venice $15,000, Skatestreet $25,000, Philadelphia 2 medals, The
  Bullring $60,000), THPS1 `kThps1Needs` (PARTYMOD's rows: 2, 5, 8 tapes, 1 medal, 13, 18, 2 medals, 26), THPS3 goals.bin's open goals / open medals (4, 10,
  1 medal, 18, 26, 2 medals, 35). Each game's first level is open at once; no game opens another (the A11 / G4 chains of "5 goals on the previous level" are gone).
- **A contest's medal** is in its own line of `arcade_career.tsv` (no new column, the v2 file reads unchanged), in the goal word as retail's record keeps it:
  0x400 gold, 0x800 silver, 0x1000 bronze, ORed; the best is the lowest bit (`medal_of_word`). `countable()` is 0 for a contest: no goals, `total` 0;
  `complete` = gold. Its purse (`purse_paid`) is retail's steps summed by the best medal: THPS2 Marseille 2,750/2,250/2,000 (gold $7,000), Skatestreet
  $19,000, The Bullring $62,500 (`thps2_purse`); THPS1 none; THPS3 from goals.bin (20,000/7,000/3,000 each: gold $30,000). `cash()` adds it, so the totals,
  `game_max_cash` carry it (THPS2 $146,000, THPS1 $42,500, THPS3 $99,500 with the USA disc).
- **THPS3's stat points and decks** (FixBatchDec22 B3): power-up kinds 0x1a (five a level) and 0x18 (one) in its TRGs, which THPS2 reads as cash. On a THPS3 row
  (`level_set::thps3_row`) they keep the cash icons' bits (`cash0`/`cash1`, the 100% goal needs all six) but pay nothing: `WorldKit::powerup_take_effect` says "STAT POINT 3 OF 5" /
  "NEW DECK" (`thps3_item_text`) and gives `Career::give_money` 0; `imported_writes` points "Cash Icons Cleared" (0x0052e2e8) at "Stats and Deck Cleared";
  `career_import_start` gives them no pay, so totals worked out from old bits drop by them. Models: `sk3items.psx` (same checksums as THPS2's cash, 0xcc4e141f stat, 0x694ed947 deck),
  loaded by GameLoad into its own region (`kSetItemsRegion`; 0xff: THPS2's cash model). Kind 0x19 is in no THPS3 level. Shown only where cash was: a career or speed run on a goal level.
  Headless: `thps34/career4.py K OT_LEVEL_SET=thps3 OT_THPS4_CAREER=0 OT_QUICK_MODE=speedrun OT_SPEED_RUN_TEST=999999 kind:1a:N ...`.
- **Lines under the list** (2026-12-23: one layout in all four games). Yellow, `Progress::text`: this level, then the game's next locked level (`next_locked`, the first row not
  met) with its own rule: "GOALS 3/10   NEXT: MARSEILLE, $3,000", "SILVER   NEXT: VENICE BEACH, $15,000", "NO MEDAL   NEXT: NY CITY, A MEDAL" ("1 MORE MEDAL" when one is got),
  "COMPLETE", "LOCKED   NEEDS $1,000" (seen only when nothing is open). Grey, `total_text(game)`: "TOTAL  GOALS 12/50  GOLD 1/3   $12,450" (cash THPS2 only). THPS1's total is of
  36, as PROGRESS and the launcher have it; its levels open by its 30 tapes (`counter`), which NEXT's "8 GOALS" means. THPS4's (`arcade_career4.hpp text`, `second_text`): NEXT is the cheapest level points alone open;
  "LOCKED   PRESS TO BUY, 10 POINTS", then "PRESS AGAIN TO BUY, 10 POINTS" (with the accept button after PRESS while Button icons is on) over "YOU HAVE 13 POINTS   THIS CANNOT BE UNDONE"; "LOCKED   NEEDS 30 POINTS", "NEEDS 2 OF SAN FRANCISCO,
  ALCATRAZ, KONA" (the longest: ends at 600 of 640), "NEEDS EVERY OTHER LEVEL, 100 POINTS". " OF " for "/" without the extended font. The results screen keeps `opens_text`.
  Each goal run's CAREER TOTAL (+0x04) is the level's game's cash (`game_cash`), no longer the whole career's.
- **A contest pick** (`standalone_challenge.cpp`): front mode 1 on the contest row, as the quick start's competition. `challenge_prepare_level` sets `g.contest` (Arcade, a contest
  id, the row's contest byte set) and takes the competition set-up: `judge_level` -1 (the row's own +0x50..,
  the games' defaults), the held opening shot when the row has none, `crowd_everywhere` and not `quiet_crowd` (THPS1's and THPS3's contests borrow
  Skatestreet's crowd; THPS2's play their own). `challenge_before_call` at heat 0 puts the skater's stored medal bits in the record's level mask (retail's prize
  screen then pays only an upgrade's steps) and +0x04/+0x08 = the game's cash. `competition_poll` follows the heats; `competition_write` calls `career_award`:
  `Progress::award` keeps a better medal, the file is saved, the outcome goes to the results screen through `g_contest_result` (`improved`, `hint`).
  `scores_session` writes the `competition` row as before (stock judging: the boards stay valid). Results (`arcade_results.hpp` `comp_*`): "NEW BEST MEDAL
  GOLD  +$7,000" (THPS1: no cash), "YOUR BEST STAYS SILVER", "NO MEDAL  MEDAL OPENS NY CITY", then "NEXT LEVEL OPEN  NY CITY" (the first level of the game the
  medal opened).
- **THPS3's contests need an import with their judges** (C3): goals.bin is "OTG2" (each level + judges[3] + purses[3], THPS3 +0x18..+0x2c read by the launcher's
  `ps1_exe_goals`); "OTGL" (G2) still reads, judges 0. `imported_writes` makes a judged contest row a contest (+0x48 1, +0x50.. judges, +0x5c.. purses, crowd 1).
  `career_import_start` returns 2 (all: `career_thps3_contests`, CAREER's THPS3 page), 1 (an OTGL import: SPEED RUN's page only, `career_thps3`; CAREER's says
  "IMPORT YOUR THPS3 PSX DISC AGAIN") or 0. The launcher's Settings counts an OTGL import as "no goals: drop the disc again" (`ps1_levels_goals`).
  `launcher_core_test` with `OPENTONY_PS1_KEEP=<dir>` imports the three USA discs there (an `OT_IMPORT_DIR` for headless runs).
- **The page it opens on:** the last level played in CAREER, else the first of THPS2, THPS1, THPS3 with a level open and not complete, else THPS2.
- **A page with nothing open** (THPS3's not imported) keeps its first line live: CMenu loops forever with every line disabled; the import hint shows.
- **The run:** `career_id` is `arcade::level_id(row, level_set)`; the seed at each run's set-up and the merge every poll cover ids 23..31 as THPS1's (record
  rows 0..8 are overwritten). The goals screens show THPS3's rows and texts as they are.
- Checked: `opentony_arcade_career_test`, `opentony_arcade_lists_test`, `opentony_arcade_results_test`, `opentony_level_set_test`, `launcher_core_test` (with
  the USA discs); `scripts/play/qs/career_contests.py` (a gold on Marseille, Skatepark Chicago and Rio from a seeded file); `scripts/play/thps34/arcade_career.py`.

- **The fourth page, THPS4's own career (THPS4career.md F6, 2026-12-22).** `kCareerPages` 4 (SPEED RUN `kSpeedRunPages` 3), `career_page(3, true)` = 32..39 in the disc's
  order; closed without `host_options().career_thps4` (goals4.bin). `kits/arcade_career4.hpp` (ctest `opentony_arcade_career4_test`) has the rule, the lines and the
  file; `standalone_thps4.cpp` owns the progress; `career_state` / `career_text` / `career_total_text` / `progress_games` send ids 32..39 there.
  - **Buying.** Locked lines are dimmed but not disabled (the cursor stands on them). Enter: `arcade_career_buy(level, false)` 1 = ask (`arcade_career_asking`, the two
    lines say so; Back, another line or another page drops it), the second Enter at least 10 frames later buys (2); 0 = not for sale (the lines say why). Price and points
    from the import; London needs two of San Francisco, Alcatraz, Kona; Little Big World is not on the page (no goals; 2026-12-24). Difficulty = the order among the bought goal levels.
  - **File.** `Saves\arcade_career4.tsv`: skater, level 0..7, bought (order), paid, goals (bits 0..27, medals 28..30), items. Its own file because an older build rewrites
    `arcade_career.tsv` without what it cannot read. Written at each goal, medal, item and purchase; nothing from a run in which a cheat was on.
  - **A run** ends (`switch_on_end_level`, `arcade_goals_after_run`) in the VIEW GOALS status 0x47 as a page of the new goals and points (`Hooks::goal_page`, `after`), then the end menu.
    VIEW GOALS shows ten of up to 28 rows, up / down / the wheel scroll. The run is on no score board (`on_run_end`). FREE SKATE and SINGLE SESSION on THPS4 are plain runs. Since F8 THPS4's gap
    kinds count in every mode on its levels (`thps4::gap_rules`): kicker gaps and lip gaps are landed in FREE SKATE and SINGLE SESSION too.
  - PROGRESS counts it (`thps4_totals`: `arcade_career4.hpp totals`, also the launcher's Progress pages': `docs/launcher/stats.md` "THPS4's own career").
  - An import from before the goals (no `goals4.bin`, its manifest without `[goals]`): the page is greyed with "IMPORT YOUR THPS4 PSX DISC AGAIN".
  - Checked: `scripts/play/thps34/arcade_career4.py`.

## SPEED RUN pages (THPS3goals.md G5)

- **CAREER's three pages** (2026-12-21): SPEED RUN shows THPS1 | THPS2 | THPS3, each the game's goal levels = its career chain (`arcade::chain_pages`, `career_page`),
  no RANDOM (the old list's RANDOM is gone). It opens on the page of the level last played in it, else of the level in play (a THPS4 level or a park: THPS2's).
  THPS3's page is greyed without goals.bin (`career_thps3`, as CAREER: the import hint, "AGAIN" for an import with no goals).
- **The run:** a THPS3 row takes THPS2's set-up (`g.thps1` is THPS1's set only): goals.bin gives each goal level ten typed rows, so the target is every goal and
  the cash (mask 1023, the speedrun_cash board; THPS3's 100% is THPS2's rule, G3a). Splits, the unfinished screen and the board use `scores::set_level`: ids 23..31.
- **Boards:** the launcher's `board_speed_run_level` takes the same five.
- Checked: `opentony_arcade_lists_test`, `launcher_core_test`; `scripts/play/thps34/arcade_speed.py` (a finished run on Foundry, an unfinished one on LA).

## GAP ATTACK (gapattack.md, 2026-12-23)

- **What.** Mode 5 (`arcade_lists` `kGapAttack`, `QuickMode::GapAttack`; `OT_QUICK_MODE=gaps`): a single session (game mode 3, two minutes, its pause and end menus) whose score is the points of the
  different gaps landed, each its own once, no multiplier (the count until later on 2026-12-23). 64-bit only (the gates are). Its list has the four games' pages, RANDOM, no PARKS. TO BEAT: `HIGH SCORE n`.
- **Where gaps are.** Only type-6 TRG nodes carry the gap command 0xc9 (always the script's first: no condition on any level). A command point's key is a level model's name checksum: crossing
  that invisible trigger face runs it. A gap starts on the opener's own face and ends on the one whose checksum it opens. THPS2's lip gaps have no end face: the checksum is a trick
  object's, on a rail. THPS4's lip gaps (kind 0x800) open on a face and a landed lip trick completes them.
- **Gates** (`src/runtime/gap_gates.hpp/.cpp`, `gap_gates_guest.cpp`, ctest `opentony_gap_gates_test`; `OT_GAP_GATES=1` in any run): each level's landable gaps, one a name,
  drawn by `DrawKit::gates_pass`, labels by `FrontScreens::gap_labels_display`. `set_state(player, name, open|pending|done)`. `current(kit_memory())` is null during a load, under
  the Arcade menu and with the switch off. Streets has 22: KICKER GAP (3320) stands only in `SKSF_2.PSX`, retail's two-player level, never loaded (`gap_totals.py NOT_LOADED`).
  The totals equal the launcher's level pages'. Split Screen's Gap Hunt uses them too (docs/launcher/split-screen.md).
- **Run** (`src/hooks/kits/standalone_gaps.cpp`, `gap_attack_each_poll`, before the stats' poll). The list and total are a copy of `gap_gates::current(kit_memory())->gaps`, taken at the first poll of the run.
  `splitrounds::GapCounter` (shared with Gap Hunt; `only` limits it to those names, `pending`, `landed_gaps`, `last_new_ms`) runs each poll and before each draw, feeds `gap_gates::set_state` and the score word +0x16c.
  New run = `LoopExit` not 0 (a load or RETRY). Gates off from the run's end; on in the pause. Letter sound 0x14 at each new one.
- **Points.** The score word is the gaps' own points (`GapCounter::worth`, `points`; the count is `hud_gaps_found`, "14 OF 38 GAPS" over the score), so whoever wants the tricks' points asks `gap_attack_points` (the pool +0x2a8's and the word's gains); it still answers after the mode is left, until the next level loads.
- **Gap names** of THPS1, THPS3 and THPS4 levels lie in the level set window (`level_set::kWindow` 0x7ff10000): `gap_stack_entry` reads them. Gap Hunt's old reader refused them, so it never counted there.
- **Results.** `RunEnd.gaps`; `4,250   14 OF 38 GAPS`, then status `kStatusArcadeGaps` 0x48 (`HostOptions::arcade_gaps_page`, `arcade_results::gap_page`: 11 rows x 2, got first, then missed), then the end menu.
  Not recorded with cheats. Score line: mode `gaps`, score = points, `tricks` = the count, `time_ms` = the last new gap (ranked in that order). On no other board; combos go on the Combo board. PROGRESS had a line with a skater's best until 2026-12-24 (GAPS a game instead).
- **Launcher.** The Leaderboard's Gap Attack tab (`sc::Board::Gaps`) and its new bests; `--page gaps`.
- **Checks.** `OT_GAP_TEST=N`, `qs/arcade_gaps.sh`, `qs/gap_landed.py` (a gap landed, one bailed, one in Gap Hunt), `shots/gaps.py` (all levels: add `OT_QUICK_MODE=gaps`).

## Parks page (THPS3+4.md L9)

- **What it lists.** The game's 50 pre-made parks: `PARK0.PRK`..`PARK49.PRK` in ALL.PKR `data/` (all retail format 0x4e25), named by `CDPARKS.TXT`
  (`N<TAB>$Name`, the game's own labels; LevelEditor::load_labels). Ids `arcade::kParkFirst` (64) + index (`park_level`, `scores::is_park`). Page lines:
  RANDOM PARK (`kRandomPark` -3: one of the 50), a blank `kDivider`, the parks; 11 on screen, scrolled with `window_top`; names at 3/4 of the menu's size
  (COMPETITION's scaling) so "THE MILVE RACEWAY" fits highlighted. Not the player's saved parks.
  PARK9 "Montana" is left out (`kLeftOutPark`: a near-empty lot; the person, 2026-12-21): 49 on the page and in RANDOM PARK.
- **Names.** The host reads `CDParks.txt` at the first level select (`standalone_options.cpp` `park_names_load`; the editor's block is free then) into
  `host_options().park_names`; none read: "PARK n".
- **Boot.** Retail's Pre-made parks route, done by the host at the skipped level select (`arcade_park_answer`, from `options_before_call`): the file name at
  0x7ff0ffc0, FileIO_OpenResource 0x00449030 / LoadResource 0x00449230 / SyncResource 0x00449660 into the park editor's block `*(*0x005614cc)` (made by the
  front shell's `alloc_maps`), map state 0x005614bc = 3 (LevelEditor::load_buffer parses it at the load and sets 2; Retry builds from the parsed cells), the
  custom-park byte 0x005614c4 = 1 (score table 13, the HUD, the end menus), 0x00561450 = 0, the name at 0x0053d7b4; the answer is level 0xd.
  `host_options().arcade_park` holds the index; the next level select first puts 0x005614c4 back to 0 and `arcade_park` to -1. A park pick goes through
  `options_each_poll`'s set swap as THPS2's (`set_of` of a park id is THPS2's set). `current_level_id(0xd)` is the park's id while `arcade_park` is set.
- **Scores.** `on_run_end` and the combo card name a park run's level `kParkFirst + index`; the score file writes it with set word `park` and the index in the
  level column (`scores.hpp` `format_line`/`parse_line`). The game's end-of-run board (results screen, card) is the park's own, titled with its name
  (`arcade_results::Input::level_title`); house rows as on any level. The launcher drops those rows (`load_scores`: `is_park`), as it drops custom park runs.
- **Stats.** A park visit is level 13, as a custom park's (`standalone_stats.cpp`). The launcher keeps level-13 visits (before L9 it dropped them): they
  count in the lifetime totals (time, distance, tricks) and set no record, name no home turf or nemesis, have no card (`stats.hpp` `park_visit`).
- Checked by `scripts/play/thps34/parks.py [DOWNS]` (FREE SKATE, left twice, DOWNS, Enter: park DOWNS). Facts: `docs/THPS34_LEVELS.md` "L9 step 2 facts".

## Kart

- **What it is (plan golfcart.md, 2026-12-23).** Settings' top row RIDE: SKATER / KART. KART is School II's golf cart, driven in FREE SKATE on every level the list offers, 64-bit only. Nothing differs without it.
- **The choice.** `runtime/ride.hpp`: `Ride` (one value, BMX to come), `kRideNames`, `has_mode` (the kart: the free skate alone), `drives()` (chosen and its model loaded in this level: the seams' one question), `own_hud`, `records`.
  A new ride adds a word there and its lines in `arcade::rows`. `standalone_ride.cpp`: `choose_ride` (from `g_arcade_settings.loaded`, at the boot and as `options_each_poll` answers the next level), `model_file` (null: the skater;
  asked at each level's load by `front_load.cpp`), the controls (`ride_each_poll`: analog from the HAL's pad, the rest from the game's action mask 0x006a3f1c, which `qs/run.py`'s scripted keys do not reach: `OT_INPUT_LOG` does).
  `OT_RIDE=kart`, `OT_KART_PAINT`, `OT_RIDE_AT`, `OT_RIDE_TRACE` are for tests (a quick start's free skate, or where Arcade's RIDE starts; not written to the file); the launcher sends none, so its other ways to start never have a kart.
- **Settings.** On SKATER: RIDE, the seven rows of before, APPLY (nine lines; the menu has 13 slots). On KART: RIDE, PAINT, TIME, WEATHER, APPLY. RIDE and PAINT wait for APPLY as a skater does (`Run::ride`, `Run::paint`,
  `arcade::mount`, `arcade_settings_skater`); Back drops them. `[Arcade] Ride` keeps a word it does not know (`bmx`) until RIDE is stepped. RANDOM and Shuffle never touch either.
- **Menu.** `arcade_wired` greys each mode line whose `kLineMode` the ride does not have (a later mode too); the cursor passes over them, so the menu opens on FREE SKATE. The level list has no BEST COMBO line.
- **Home.** `kart_play.cpp place_at_skater`: placed while `arcade_home`, the cart itself stands turned by `kArcadeTurn` (`home_turned`) and the hidden skater keeps the level's facing, which the camera follows; so
  `game_input_update`'s hold of the skater is off with a ride. `arcade_each_poll` frames it from farther back (`kMenuRideLook`, shift 38 %).
- **Nothing recorded.** `ride::records()` is false: `on_run_end` and the free skate's card return (`standalone_scores.cpp`), and `stats_each_poll` samples a demo, so no visit, combo or gap.
- **Files.** `kart_physics.*` (engine-free; every number in `Tuning`; fixed steps of 120 Hz, drawn between two), `kart_camera.*` (three views; a session starts on the far one), `kart_model.*` (the parts and paints made from the player's own `C_KART.PSX`, served as
  `ot_kart.psx`), `kart_marks.*` (tyre marks, smoke, shadow, glow; `DrawKit::ride_pass`), `kart_play.*` (the glue). Sounds: `standalone_audio.cpp ride_sounds`, outside the game's banks. ctests `opentony_kart_physics_test`, `opentony_kart_model_test`.
- **Seams** (one `if` each): `skater_update` (world_skater_effects), `bail` (skater_trick), `render_stage` and the view button (core_display), `display_speed` (hud_display), the model's region (front_load), `game_input_update` (core_main).
- **The skater is kept, hidden and carried:** position +0x08, last position +0xbc, speed +0x4c, facing +0x2e58 and its copies +0x3100 left, +0x310c up, +0x30f4 back, state 0, then 0x0049d740 fires the level's triggers. A position the cart did not
  write means the level moved him: the cart is placed there. His origin is 30 above the ground, the cart's 110.
- **Collision** is line queries only (0x004624d0, 0x004660b0). Line ends are cut to whole units (the exact line is cut again with the returned plane), faces are one-sided, some starts are in the air or on a steep drop-in.
- **The disc's cart:** 1 mesh, 185 vertices, 140 faces, front at -z, units 1/16; texture coordinates of a version 4 face are four u,v pairs (`tony/assets.py` reads them wrongly for its OBJ export). Materials are shared by texture checksum over
  models, so a repainted texture has a checksum of its own, or School II's own cart (traffic 0xd9) changes too.
- **Units.** 1 m is 120 units, mph = units a second x 0.0186. Top 40 mph, boost 54. The speedometer reads KMH with `OT_SPEED_UNITS=metric` (`ride::State::metric`; the launcher's Units).
- **Hit by traffic** (`Kart::smash`, `Tuning::smash_*`; `kart_play.cpp` reads the car's own speed, +0x4c, from the car in the skater's +0x29b8). Cars go about 2400 units a second. Met faster than 420 it is thrown along the
  car's way and up (a taxi: 550 up, 1.6 s, 2 turns over), tumbles freely for 62 % of the flight, then the air's help brings it onto its wheels, and landing takes half its way; slower is a push. Not by the same car again until
  0.7 s after it is down. A ride is met 70 units out from its middle, a skater 20 (`traffic_interaction`). `OT_RIDE_TRACE=1` prints `ride hit:`, `=2` the traffic (`traffic:`).
- **Scripts.** `qs/kart_hit.py` (a taxi and School II's cart into the standing cart), `qs/arcade_kart.py` (the menus, home, a drive, the record files), `qs/kart.py` (a scripted drive), `qs/kart_sweep.py` (every level), `qs/kart_view.py` (the model).
