# THPSource2 launcher: Quick Start and the home page

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

**Writing the launcher's text.** Every string the player reads (labels, tooltips, notes, empty states, errors) is written like a shipped game's
settings screen, not a manual: one short line, saying what the option does or what to do next, never how it works inside. A tooltip starts with a verb
or is a noun phrase ("Hide the HUD for screenshots and video.", "Random level each Quick Start."); a blocked option says "Requires <thing>"; an empty
state says what fills it ("No speed runs yet. Try a Goals Speed Run from Quick Start."); a stats card that has nothing yet says "Unlocks after <need>.".
No parentheticals with internals, no reassurance tacked on ("Your save is not changed" only where it is the point), no jokes in labels, no subtitles
under page titles unless the page needs one line of orientation. The detail belongs in this file.

**The home page** is what the launcher opens on (`home_page` in `main.cpp`, `View::Home`), its main menu: the four doors (plans ArcadeMode.md A5, 2026-12-11;
before, Play's three tiles, the four green quick starts and the player's form). Since 2026-12-12 (the person's pick, "two big, two small") a grid in one scrolling area (`##homeall`, width capped at 1180 points and centred): two big cards side by side, **Classic Mode** (the game as it starts, at its title screen, with the save; the old Career tile) and **Arcade Mode** (`start_play(-1, false, true)`, `OT_ARCADE=1`, the modes and levels chosen in the game's own Arcade menu; its line "THPS1+2 Restored", "THPS1+2" dim and "Restored" in the title's ink; "Remake" struck through between them until 2026-12-12; `CardLine` can still strike a word), then two small ones, **Split Screen** (opens its page; no chevron from 2026-12-12) and **Network Play** (greyed, a COMING SOON pill, no keyboard or pad stop), then the **Last run** card at full width after a game. Each card is `mode_card`: the theme's surface, the mode's colour (`kCareer` steel blue, `kArcade` gold, `kSplit` orange) washed in from the left, a strip down the left edge, a drawn icon (`draw_card_icon`: disc, joystick, split screen, linked PCs), the title and line left-aligned; the edge lights on hover or focus. One column when narrower than 760 points. Big cards a fixed 196 points (172 in one column), small ones 100, whatever the window size (from 2026-12-12; they followed the height before, and a short window pushed the icon into the title). No "Play" heading. The player's choices are
**Settings > Player** (the first tab): "You" (Initials), then "Arcade Mode" (from 2026-12-12 Skater and Style with Shuffle and the Tricks row with Edit Tricks... are in it: Arcade alone reads them), its Time of day and Weather (`[Arcade]`, the
keys the game's Arcade Settings write; Real Time and Fast Cycle in its list) and Classic Mode's (`[Atmosphere]`; Split Screen has its own pair on its page, `[SplitScreen] TimeOfDay`, `Weather`, `ShuffleTimeOfDay`, `ShuffleWeather`, from 2026-12-12). After a run the launcher reads
`[Game] QuickSkater/QuickLook/ShuffleSkater` and `[Arcade]` again (`copy_arcade_keys`) before anything saves. The Quick Start buttons are gone from the launcher; the
quick start's variables stay for scripts and the gates. The **Last run** card (the controller's right-side stop 7): a gold strip down its left edge, "LAST RUN · played 12 min" (from the run's `sessions.txt` line) in small gold capitals, the session's last result in large type with its place on its level's table beside it (from 2026-12-07, `scores::placing_text`: "#17 of 20" dim, "Not in top 20" past the table, a gold pill "NEW BEST · #1 of 20" when it is now its level's best; `of` stops at the table's 20) and what it was under it ("Speed run · School II · Tony Hawk"), then under a hairline the runs before it (up to three, newest first, each one's place at the right, gold for a new best) (a Split Screen's: the last round large, the rounds before it and the tally) (redrawn 2026-12-03; `last_card_layout`). The whole card is one button (a click, or A on it, opens Leaderboard on the last run's board); the
round x on its title row (its cross on the pixel grid, centred) puts it away; starting again clears it. The home page has no footer unless there is a status to show (Console mode's hint bar is always there).
**Arcade Mode in the game** (plans ArcadeMode.md; every piece behind `host_options().arcade`, off in the gates' recorded scenarios): `OT_ARCADE=1` boots New York's free
skate with the Arcade menu (`FrontScreens` status 0x41) over the running level, the skater held still and turned to the camera, its pad swallowed
(`CoreKit::game_input_update`). Statuses: 0x41 main menu, 0x42 a mode's level list (TO BEAT line; with `thps1_levels`, the 64-bit build, THPS2's levels less 10, 11 and 12, then THPS1's ids 14..22 with no heading (A10), shown 13 lines at a time and scrolled, `arcade::window_top`; a pick of a THPS1 id swaps the set in `options_each_poll`, `level_set_apply`; plans thps1.md T3), 0x43 Settings, 0x44 the results screen and free skate card,
0x45 High Scores' modes (no longer opened from 2026-12-12), 0x46 a High Scores board: HIGH SCORES opens a level's summary (board mode 4, `kBoardSummary`/`kSummaryMode`: HIGHEST SCORE, HIGHEST COMBO, SPEED RUN, HIGHEST JUDGE SCORE, each board's #1 there or ---; the person found the modes' names confusing), Back to the main menu (the host's lines: `arcade_results.hpp` `summary_view`/`board_view`/`board_lines`, `standalone_scores.cpp` `arcade_board_lines`;
left/right, the wheel, a click on PREV/NEXT through `arcade::board_levels` (Single Session's: every level), the level last played first). The menu-up checks that hold the skater,
autokick and the menu camera list 0x41-0x43 and 0x45-0x46 in `core_main.cpp`, `standalone_options.cpp` and `standalone_platform.cpp` (mouse presses): a new Arcade
status goes in all of them. CHANGE LEVEL (the end menu; taken off the pause menu 2026-12-12: QUIT home picks the level) opens 0x41 with the mode lines alone (`arcade_menu_open(line, true)`, `host_options().arcade_modes_list`: the run's camera kept), then the mode's
list; Back steps back to the pause or end menu, which stay built (`kMenuPaused` is deleted at the level pick). QUIT in the in-run menus (the `kQuit` cell points to "QUIT") goes
home like the old ARCADE MENU; only the main menu has QUIT GAME. The home's loads (`arcade_home`) show `loadingt.bmp`, no caption (`GoalScreens::loading_start`). The main menu's lines are CAREER, SINGLE SESSION, FREE SKATE, SPEED RUN, COMPETITION, SETTINGS, HIGH SCORES, QUIT GAME (`kLineMode` maps a line to its `arcade::Mode`; CAREER is mode 4, `QuickMode::Career`, A11): a career run (front mode 1, the 2-minute clock) on a goal level whose goal and cash words are written from `Saves\arcade_career.tsv` at each run's object set-up and added back every poll (`standalone_challenge.cpp` `career_*`, `kits/arcade_career.hpp`); `host_options().arcade_career_state` greys the locked lines; its end goes to the end menu and results (`switch_on_end_level`), not the goals summary or cash messages; its checklist (`goals_loading.cpp`, the goals/loading screen with PLAY; also `createobj_screen.cpp`) draws no $ column. A level or mode change is the quick start's shell trip (`quick_next_level`/`quick_next_mode`, shell frames held). The code is in
`front_update_late.cpp` (`arcade_*`); the headless checks are `scripts/play/qs/arcade_{flow,settings,results,boards}.sh`.

**Controller moves on the home page**: ImGui's own directional moves walk the grid (all one window, `ImGuiChildFlags_NavFlattened`); `home_nav_fallback` returns at once on the home page since 2026-12-12 (its two-column jumps were for the old form). Up from the top row reaches the header. The Edit Tricks page (the Tricks row's button) is a page of its own with a back
arrow and Done. The header's buttons (Leaderboard was High Scores, then Leaderboards, until 2026-12-03) are, from the right: the cog (hidden on the settings), the TV (Console mode; its power menu there), Leaderboard and Progress,
square icon buttons since 2026-12-12 (`draw_podium`, `draw_bars`; the name is in the tooltip). Trophies (greyed, coming soon) was taken out 2026-12-12. Progress and Leaderboard are on every page, the page's own button lit (pressing it does nothing). The icon and title at the top left go back to the home page from any other
page (a big round back arrow at the far left shows it, the logo and title shifting over, and the group highlights on hover); so do the footer's Done or Back and Esc.
When the game returns after a session that set a new best (`scores.hpp` `new_bests`, a tie does not count), a small gold dot sits at the Leaderboard button's top right
until the page is opened or another run starts, and the button opens that best's board. The Leaderboard page lists the session's runs under its tabs ("This session": up to five, newest first, each with its place on its level's table, "#3 of 20", the table's 20 at most) only the runs that place in its top 20 (from 2026-12-05; before, every run, "#3 of 31"); with none placing the heading is not shown either. The launcher always waits
for the game and comes back when it ends (the old `[Launcher] CloseOnPlay` is ignored): that is when it reads the run's result, the crash panel and the new scores.

## How each one works

- **Starting camera.** The in-level camera choice (`0x0056a860`, flipped by the view button in `CoreKit::display`) is reset to 0 as a level starts; with `OT_CAMERA=2` it is reset
  to 1, the second position.
- **Quick start.** The scenario bootstrap's calls (`standalone_scenario.cpp`), with the free skate's mode (2; the single session's is 3, the timed one), the skater's slot, the
  skater's look (the slot's costume and the remembered one, 0 to 3: only a style the row has and has unlocked) and the rules screen's PLAY pressed. The main menu's answer (`0x26`, straight to the level select) sets the mode itself; set only at the level select it was read too late and every quick start was a single session. It watches calls only until the level has launched. Just before the level loads it also starts the CD music on a random level track (the group
  and track words are set to the one before it, as the next-track step moves on from them) and writes 10 into the ten stat bytes of every character's career record (`+0x38`; `SkaterKit::profile_value` reads those, the skater rows' base stats are only the career's starting point).
- **Goals Speed Run and Competition** (`src/hooks/kits/standalone_challenge.cpp`; the runtime's side behind `host_options.hpp` `speed_run`, `judge_level`, `hold_intro`,
  all off in every gate). Both are the career (front mode 1) on the chosen level, through the same bootstrap and the same save lock as the other quick starts.
  The kit follows one call after the launch, `Game_PrepareVideoMasksWrapper` (`0x00469900`): every run's object set-up calls it just before it reads which goals
  and cash the career has (the letters, tape and pickups from `0x00568a24`, the cash icons from `Career_GotMoney`), so the career record (the slot's character,
  never saved) is set there. **The speed run** takes Hangar, School II, New York City, Venice Beach or Philadelphia (`speed_run_level`, the same list in the
  launcher: the contests have no goals, Chopper Drop and Skatepark Heaven none of their own, and Downhill Jam, Skate Park and Warehouse carry Hangar's rows while
  the game hides every item of levels 10 and up). Each run starts with the level's goal word and its two cash words cleared. The clock counts up with retail's own
  count-up mode: the byte `0x029da3a4` set, `SkaterKit::handle_timer` and `Panel::display_holding` take the skater's `+0x2cc8` as the time itself, and every poll
  writes the animation clock (60 a second of game time, still in the pause menu) less its value at the run's first poll in play, plus one (a 0 there stops the
  trick code). A speed run does not pass its goals screen (free skate and any quick start without `OT_QUICK_WAIT` pulse Enter on it; `standalone_options.cpp` `player_starts_run`) but waits there for the
  player's Play, so the goals can be read, and its clock starts after it (`host_options.hpp` `goals_screen_up`, set while `GoalScreens::goals_run` loops;
  `OT_SPEED_RUN_TEST` keeps the pulse for a headless check). In any quick start the screen's Back sets `quit_to_launcher` rather than leading to the shell.
  The launcher's Single Session and Competition (`OT_QUICK_WAIT` = `1`, from 2026-12-05) wait the same way on their rules screen, at every load (the first, and a level
  from the end menu's Level Select): `GoalScreens::loading_start` gives it PLAY alone in the middle (retail's prompt mode 2, the park editor's), and Esc or the back
  button does nothing there (`host_options.hpp` `quick_wait_play`; the back button's latch `0x005618c8`, which the load would read and leave for the shell, is put back).
  Without the switch (every script and replay) a single session or competition presses PLAY itself as before.
  `Panel::display_holding` drops the countdown's last-ten-seconds flash and beep, which would come in the first ten seconds. The goals are every goal
  of the level, its "100% Goals and Cash" (type 7) too (one speed run from ArcadeMode.md A5; before, a nine-goal "All goals" run too). When the record has them the clock stops, "ALL GOALS 4:05.32"
  ("100% ..." for the 100% run) comes up as a goal message (`Mess_AddMessage` with the career's style), the line is written (`speedrun` or `speedrun_cash`), and
  2.5 seconds later the word is set to 0 with the byte cleared, so the run ends the game's own way; the career run line that end makes is not written. A speed run's end (the
  clock's or the pause menu's End Run) goes as a free skate's does, straight to the end-of-run menu: no statistics screen, no unlock message and no high score entry
  (`FrontScreens::switch_on_end_level`, with `speed_run`, from 2026-12-03: an open-ended run's score would otherwise take a place on the level's table and ask for initials). Retry
  starts again with no goals. **The competition** takes any level 0..12: the level's contest byte (`+0x48`) is set for the session, which gives it the 60-second
  heats, the competition object and its screens; `Competition::judge_score` judges the three contests (Marseille, Skate Street, The Bullring) by their own
  thresholds (`judge_level` -1, as the career does: 50000 / 35000 / 20000, 75000 / 50000 / 25000, 100000 / 70000 / 40000), so a level's board has one set of
  rules, and every other level, Skate Park too (its contest byte is set, its thresholds 0), as The Bullring (`judge_level` 7); on a level whose record has no opening shot (`+0x9c..+0xac` all 0: every level that is not a contest but Chopper Drop)
  `CameraKit::point_mode` holds the shot where its first frame put it, behind the skater, instead of flying in from the world's origin; and
  `GoalScreens::loading_start`, which has a picture only for the three contests and otherwise leaves the screen's lines unset (the goals screen then read address 0:
  retail's own Skate Park contest would too), shows `loadingg.bmp` with the empty lines. Before each heat the record
  gets all ten goals and every cash icon of the level, so no letter, tape, pickup or cash icon appears and no goal message comes (score goals are not checked on a
  contest, count and gap goals test the goal first); at the first heat the level's medal bits are cleared. The kit reads each heat's trick score (`+0x16c`) when
  the judges' screen comes up (status `0x13` / `0x14`), and at the end screen of the third heat (status `0x17`) the player's three judged heats (`0x0055fe28 +
  seat * 0x14 + 0x0e`): the total is the two best, the score the better trick score of the two counted heats, and the medal that of the player's place among the
  eight (first gold, second silver, third bronze, else none: `GoalScreens::comp_results_display` gives it by place), read from the standings' order (`+0xec`)
  once it runs highest total first (each rider's total the two best of their heats; the screen sorts it, and an order in place is one the sort leaves alone, so
  ties come out as the game has them); left or quit before, the place is the number of better totals. A cheat on at any poll of either keeps its line out of the
  file. **The career's own contests** (PLAY, game mode 1 on a level whose contest byte is set, one player) are followed the same way when no quick start session is
  on and the score file is set, and only read: the line goes to the same board (`competition`), with the medal of this place whatever the save already holds. A new record starts at
  another level, or back at the first heat after a written one.
- **Quick play keeps the save file safe.** With `OT_QUICK_START` the player stays in the level and the save file is never written (`HostOptions::quick_play`, off for PLAY
  and for every gate). The end-of-run menu (`FrontScreens::init`, `0x0044be50`) shows Update save file, Save Career and Spend Some Cash (a career's line: the speed run and the competition, which would leave for the shell's screens) greyed (CMenu's own "cannot be
  chosen" byte, `+0x26`: drawn at half brightness, the cursor passes over it), and the replay menus' Save Replay the same. The career's "Save Career?" questions after an
  unlock message (statuses 7 and `0xc`) take their No without being shown. The pause menu gets a Quit line after End Run. Quit there ("really quit ?", status 3) or on the
  end-of-run menu ("Are you sure?", status `0x11`, always asked, also where retail's network test would quit at once) sets `quit_to_launcher` on Yes, and the next input poll
  ends the program with exit code 0, as the Quit hotkey does, so the launcher comes back.
- **Level Select in a quick start** (from 2026-12-05; greyed before) opens a list of the levels in the end menu's own font and colours (the launcher's names, `scores.hpp`
  `kLevelNames`, Hangar to Warehouse, from 2026-12-05, word for word the launcher's dropdowns; the level table's own, "SkateStreet", "Skate Heaven", "Skate Park", before; no custom park; the current level under the cursor; status `0x40`, `front_update_late.cpp`, a CMenu held in the skip-to-restart list's
  variable with 17 lines apart so thirteen fit). A Goals Speed Run lists only the levels with goals (Hangar, School II, NY City, Venice Beach, Philadelphia:
  `speed_run_level`); the other modes list all thirteen. Back (the menus' Back, Triangle / numpad 8) returns to the end menu. A level takes retail's own Level Select way out
  of the level (`0x00561b9c` = 1, status 8) and the shell's level select, which the quick start passes over again with that level (`HostOptions::quick_levels`,
  `quick_next_level`; `options_each_poll` re-arms the pass): the mode, skater, look, trick set, stats, the competition's set-up and judging, the speed run's goals and
  clock, and the time of day and weather all come along, in the same process. The Split Screen keeps the line greyed. Behind the menus the file calls refuse to create, write or delete a `*.SAV` or
  `*.PRK` (`user_file_locked`): the memory card's update opens become read-only, `PCcreate`, `PCwrite`, `PCremove`, the C runtime's write opens and `remove` fail, and
  run.txt logs the first refusal. Every level and skater is opened as `OT_UNLOCK` levels and skaters would, which is safe because nothing reaches the career.
