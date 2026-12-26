# THPSource2 launcher: Split Screen

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## Split Screen

Two players on one PC, the screen divided, each with their own keyboard or controller: the game's own two-player modes, which the PC game has but never reaches (its
Multiplayer goes to the network lobby, which stays as it is). The plan and the facts it rests on: the plans folder's `plans/Splitscreen.md`.

- **The launcher.** Under the home page's four quick starts, a **Together** heading and the orange **Split Screen** tile (a chevron: it opens a page). The page (back
  arrow and Back (Done until 2026-12-26), like Edit Tricks; `View::Split`, `split_page` in `main.cpp`) has its own copies of everything; the home page's form does not drive it. Game: Mode (Free
  Skate, Trick Attack, Graffiti, Tag, Horse, then the new modes Combo Duel and Gap Hunt, with a line on how each is played), Time limit (Trick Attack, Graffiti, Tag and
  the new modes: the game's four), Word (Horse), Level with
  Shuffle (THPS2's levels, then THPS1's nine as "THPS1 Warehouse" .. "THPS1 Roswell", plans thps1.md T4: Downhill Jam, Skatepark Chicago ("THPS1 Skatepark Chicago") and Warehouse are listed once, as THPS1's; Shuffle
  draws from both; the setting is the id, 14..22 for THPS1's, an old file's 10 and 12 read as THPS1's Jam and Warehouse; a THPS1 level launches with
  `OT_LEVEL_SET=thps1` and its row in `OT_QUICK_START`, and its rounds are written as 14 + row; THPS3's and THPS4's levels follow when imported from a PSX disc, "THPS3 Foundry" .., ids 23 + row and 32 + row, `OT_LEVEL_SET=thps3|thps4`, plans THPS3+4.md L5: `split_level_list`; a removed set's id launches The Hangar); Time of day and Weather (experimental), each with Shuffle, the home page's choices but the page's own.
  Always side by side (Top / bottom was taken out 2026-12-03); Horse takes turns on one full screen. The page's layout (2026-12-12): the shared Game rows (full width), then **Player 1 (left) and Player 2 (right) side by side** in two equal columns (an ImGui table; each column its own form, `form_label` / `form_control` narrowed to the column), then the warnings and Start, centred under the width the two columns span (at every size, Console mode's included). At the 480-point minimum the page scrolls. Player 1 and Player 2: Skater, Style, Tricks (a set of Edit Tricks or the skater's own, with that player's own **Edit Tricks...** button beside the dropdown: it opens the trick-set editor on the player's set, or on a new "My tricks" from their skater when they play with their own; Done, Esc or the back arrow returns to this page with the set the editor ended on given to that player, and the Quick Start page's own choice put back (`open_split_trick_editor`, `finish_split_edit`); a set is written to the skater's career record, so with the same skater for both, player one's set is the one both get), Handicap (-7..0, shown as Max
  at 0: every stat starts at 10, as a Quick Start's, and the handicap takes from each; two players' stats are (level + 2 + handicap) x 10 with a floor of 30, so -7 is
  the lowest that still changes them), and what each plays with, with Change... to the Controls page
  that sets it. Start (violet, as its card) is in the bottom bar, always in view (`split_start_button`; the reason it is greyed over the bar, `split_blocked`), greyed while one controller is given to both players. Controls has a **Player 2** page: the device and the **second key set** (up to
  three keys an action; Reset keys gives the arrows and the keypad's tricks, the right-hand half of the game's own keys, so player one keeps W A S D, Space, C, V, B,
  P, O; with both on one keyboard a key in both sets is player two's). Player one's device is a row of the Controller page. The Split Screen is for this launch only:
  no Quick Start mode; nothing is saved.
- **The launch** (`standalone_split.cpp`, `split_level_select`): the quick start's bootstrap, with the mode as the shell's front mode, the two-player byte (`0x00561c70`)
  1 for Free Skate and Horse and 0 for the rest (with it set Trick Attack, Graffiti and Tag go to the network's Host form), player two's slot
  (`SkaterManager_SelectCharacterChecked(skater, 1)`, then the style in slot 1's costume word), max stats (every character's ten two-player stat levels, `0x0053a4fc` + 0x170 a
  character, at 8, the highest any skater has: `OT_MAX_STATS` writes the career records, which only one player reads), the handicaps (`0x0056a2f0` / `+4`), each player's trick set to their own
  skater's record. The game's own skater select and handicap screens are not shown.
- **The level** (from 2026-12-06): a two-player game plays the full one-player level, no option. Retail loads cut-down two-player levels (`<Level>_2` geometry, about
  half; most objects and the vehicles gone; nearer fog) through the trigger file: the type-15 autoexec, `SetRestart2` (`0xb2`) to a two-player start, and Horse's `Ho_`
  restarts. Here (`WorldKit`, world_trig.cpp, world_trig_commands.cpp): the type-4 autoexec runs, `0xb2` is passed over (not in Horse), so player one starts at the
  one-player start with its fog and visibility boxes, and player two at the level's `RE_2P` marker when it is within 1,024 units of that start (68 to 685 units on the levels that put it beside),
  else a step ahead (retail's fallback: Bullring, Burnside, Downtown, Philadelphia, School, San Francisco, Warehouse); a Horse home restart loads the one-player
  start's files instead of its `_2` / `_H` ones. `Db_Init` gives a two-player game at least the 4x polygon arena (retail's two-player size overflows on the full level).
  `OT_RETAIL_2P_LEVELS=1` (not in the launcher) keeps retail's cut-down levels, for comparisons.
- **The draw** (`CoreKit::display`): retail writes layout 0 to the viewport word (`0x0056a928`) every frame, which is what switches the split screen off; with
  `HostOptions::split_screen` it keeps the word `LaunchGame` set: 1 side by side or 2 top / bottom where retail sets 1 (two players, not Horse). Horse keeps 0: it
  has one skater, and a second view of a null player faults.
- **The music** (`CoreKit::game_level_loop`): retail stops the music at the start of a two-player mode's level (game modes 5..9 call `Redbook_Stop`) and never runs its per-frame update (`Redbook_Update`: the fade, the next song); with
  `HostOptions::split_screen` both run as in a single session (`CoreKit::game_display` too), so the music level, the custom soundtrack, Shuffle and Now Playing all apply.
  A two-player game reached any other way keeps retail's silence.
- **The rules** (`CoreKit::split_rules`, in `LaunchGame` where it clears their flags): the time goes to `0x005685fc` and both skaters' `+0x2cc8` with the time
  select's flag `0x00568618` set, so the in-level time select (GStatus `0x33`) is not shown; Horse's word to `0x0056a478`, `0x0055fccc` and the two lengths with
  `0x0056a8c0` set, so the word entry (`0x2b`) is not. Over Two Minutes the end menu has no Watch replay, as the time select would have made it.
- **The round's end.** Trick Attack and Graffiti show the game's GAME OVER (player one's and two's scores, the winner); Enter there goes to the end-of-run menu
  (`front_update_late.cpp` case 0xd: retail leaves for the shell, which a quick play never reaches) with the time select's flag set again. Tag runs its chase here (`tag_versus_update`: retail starts it by a network message; 600 ticks in, the one with fewer points is "it", and more time left wins). It goes to the end menu
  as the game does. Horse's results are its own, between turns. On the end menu Retry plays again (same mode, rules, skaters and level) and Quit comes back to the
  launcher's page; Level Select and Main Menu are greyed (the quick start's level list is not offered there).
- **The new modes** (`mode=combo`, `mode=gaps` in `OT_SPLIT_SCREEN`; `split_each_poll` in `standalone_split.cpp`; the plan's SS5 and SS6) are Trick Attack (the
  game's mode 5: its clock, HUD, GAME OVER and end menu) with another measure in each skater's score word (`+0x16c`), written at each poll when it differs and
  again just before each frame's draw (`HostOptions::before_level_draw`, called by `CoreKit::game_display`: the frame's play comes after the poll and adds a landed
  line's points, which the HUD would otherwise show for one frame), so the game's own HUD shows it and its GAME OVER judges it. The HUD's score adds a landed line's
  points (`+0x2a8`) a step a frame after that; with `HostOptions::hud_score_kept` it lets them run out without adding them (the trick's points under its name show as
  ever), or the number would climb and fall back at each landing. Gap Hunt's score block reads **GAPS** (`HostOptions::hud_gaps_label`: text in the messages' copy of
  the tricks font where the SCORE sprite goes; the score font has no letters, it draws bars). **Combo Duel:** the score is the skater's best combo (`+0x178`, the game's own BEST COMBO), so the biggest single
  combo wins. **Gap Hunt:** the score is the number of different gaps the player has landed (`splitrounds::GapCounter`, `src/launcher/split_rounds.hpp`: a gap counts when
  its line lands, as the stats collector reads the trick stack; the same gap twice counts once; a bailed line's gap is lost). A Retry starts both over.
  **Show the gaps** (`[SplitScreen] ShowGaps`, on to begin with, seen with Gap Hunt only; `gates=1`; 64-bit): the gap gates (`runtime/gap_gates.hpp`), each view with
  its own player's gaps in the combo and landed (`tell_split_gates`), off over the results. `OT_GAP_TEST=N` gives player one N gaps (pictures).
- **The rounds** (`src/launcher/split_rounds.hpp`): each round that reaches the game's results (Trick Attack, Graffiti, Tag and the new modes; not Free Skate, and
  not Horse, whose results come between turns) is a line `round <mode> <level> <p1> <p2> <winner>` in the file `OT_SPLIT_RESULT` names, `Logs\splitscreen.txt` (Saves\ until 2026-12-20; the launcher deletes the old one),
  which the launcher empties at each Split Screen start (every other launch sets the variable empty). The home page's **Last run** card then lists the rounds
  ("Combo Duel, Hangar: Player 1 wins, 2,150 to 900", the last four) and, after more than one, the tally. Points, gaps and Graffiti's objects are the round's numbers; Tag
  has only its winner (`0x006a3d48`).
- **Wide pictures:** top / bottom fills the width, each half's HUD anchored to the picture's edges. Side by side (SS4) also fills it: each player's view is half the
  wide screen, where the game lays it out, instead of being fitted into the 4:3 middle (`split_half_view`, `render_presentation.hpp`: neither `fit_viewport` nor
  the part-width views' polygon shift touch a view from one edge to the middle), so each half is wider than 4:3, Hor+ like the one-player view, and its projection
  centre is the half's middle. Each player's HUD (`Panel::display`'s side-by-side cases, recorded with `HudGroup::half`) is placed within its own half
  (`place_hud_group`): squeezed to 4:3 proportions about the half's middle and, with the anchor, held to the half's outer and inner edges. The clock is at the bottom of the divider (Tag's two clocks at the bottom of each half): retail puts it at the top, between the score blocks.
- **Time of day and weather** (`DrawKit::split_view_ends`, `split_view_begins`): the game draws both views in one scene and the camera words hold the second view's when the
  scene starts, so with `split_screen` the backdrop, the sky pass (sun, moon, stars, clouds) and the rain or snow are drawn once a view, at the viewport the walk sets for it,
  from that view's own record (`0x0055f7c8 + 0xa4 i`) and edges (`0x00533fa8 + 0x18 (2L - 1 + i)`), and the video is given the look again with that camera (its lamps and
  wet ground); a view's rain is drawn before the next viewport. The grade is the scene's.
- **Input** (`standalone_split.cpp`, `standalone_platform.cpp`). Port 0 is player one's (the game's own bindings on the keyboard and on player one's controller, which
  the joystick wrapper is filled from); while a player skates (control mode 0), the keys that are not player one's are hidden from the game's chords for the length of
  `PCInput_BuildActionMask`: all of them when player one is on a controller only, player two's set when player two is on the keyboard. After it, port 1's mask is
  player two's: the second key set, or player two's controller read through the game's own `[JOYPAD]` bindings and stick. Horse: the one skater reads port 0 and the
  game copies port 0 to both pads, so on player two's turn (`0x0056a854`) port 0 is player two's. The menus in a level take either player's accept and back. A
  controller's rumble goes to its player's controller. The camera stick is off in a split game. `OT_SPLIT_TRACE=1` prints the words a two-player run goes through
  (`split: poll ...`); scripted input (`OT_INPUT_LOG`) has `pad2` lines for the second controller. Headless: `scripts/play/shots/split_screen.py`.
