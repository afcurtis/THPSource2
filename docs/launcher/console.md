# THPSource2 launcher: Console mode (player-facing name: Fullscreen launcher)

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## Console mode

Shown to the player since 2026-12-13 as the **Fullscreen launcher** (tooltip, System tab, notices); the code, the INI keys and this doc keep "Console mode".
The launcher as a full-screen front end for a TV, led by a controller (`set_console`, `rescale`, `hint_bar`, `pad_actions`, `arcade_initials` in `main.cpp`).

- **On and off:** the header's fullscreen button (four arrows out to the corners; left of the cog), F11, Alt+Enter, or the controller's View (Back) button held a second (`console_keys`; not while a binding is
  being taken or a box typed in). The window goes full screen, borderless at the desktop's size (`SDL_SetWindowFullscreen` with no mode set); leaving full screen another
  way (Windows' keys, a display change) is back to the desktop window. `[Launcher] ConsoleMode` remembers the mode it was left in, and the launcher opens in it;
  System > Appearance > **Start in fullscreen launcher** (`[Launcher] StartInConsole`) always opens in it. Reset all keeps the mode it is in.
- **Size:** every size and the text are scaled by the screen's height over 720 lines (1080p 1.5, 1440p 2, 4K 3; never below the display's own scale): the style is made
  again at the scale and Dear ImGui 1.92 draws the glyphs at the size (`style._NextFrameFontSizeBase`, as its own style editor sets it mid-frame).
- **The game:** a game started in Console mode plays full screen: the Display tab's Fullscreen as it is, else fullscreen at the desktop's size (that launch only; the
  saved Display setting is not changed). When it ends the launcher is shown full screen again and raised.
- **The header:** the time (HH:MM) left of the Progress icon; the fullscreen button's arrows point inward and a press goes straight back to the desktop window (2026-12-13; a power menu with Return to Desktop Launcher and Quit to Desktop before). Quitting is Esc or B on the home page.
  B or Esc on the home page asks "Quit to Desktop?" (A or Enter quits, B or Esc stays).
- **The hint bar** replaces the footer (always shown, the home page too): at the left the focused item's tooltip text (hover tooltips are off
  while a controller leads: `tooltip` writes the focused item's text instead), the settings' Presets or Split Screen's Start on their pages, where the text has two lines over the bar instead (`help_lines_shown`; with the arrow keys too, `g_key_help`); at the right what the buttons do on the page, drawn
  as the last controller labels them (`SDL_GetGamepadButtonLabelForType`: Xbox's coloured A B X Y, PlayStation's shapes; every other pad has Xbox's by place; LB/RB or L1/R1; LT/RT
  or L2/R2; the menu and view buttons), or as key caps (Enter, Esc, F11) when the keyboard or mouse was used last. The pointer hides while a controller is in use
  and comes back when the mouse moves more than a nudge.
- **A status** (a file not saved, bindings in conflict) has a line of its own over the bar, on every page (`status_line_shown`, 2026-12-24; the desktop's footer the same, its home page in the footer itself).
- **Moving about:** pages and notices are `ImGuiChildFlags_NavFlattened` (2026-12-24): Down walks from the header through a notice and the tabs into the page and on to the presets or Done. A new page or
  notice needs the flag, else the arrows stop on its frame and, once in, cannot leave. The Leaderboard's level list and table keep their frames (flattened, Right never reached the table). The Levels and Skaters cards are buttons under the cards (`##open`, `ImGuiButtonFlags_EnableNav`: an InvisibleButton is passed over without it), so the arrows and a controller walk tabs, game filters and cards; `stats_focus` gives a card the focus when the grid opens or comes back.
- **The controller's shortcuts** (`pad_actions`, in the desktop window too: the launcher had controller support before): B back to the home page (the quit question on
  it, Console mode only), X Progress, Y the Leaderboard, Start the settings (again: back), LB/RB the settings' previous or next tab (six, System the last) or the Leaderboard' board, LB/RB or LT/RT the Progress page (Levels, Skaters, Tricks, You); on the Music page X plays and pauses, LT/RT are the previous and next song (home.md "Music"); a card never skated is skipped, A opens one, B goes back to the grid; on a key's or a hotkey's field X clears it (`clear_asked`)
  (LT/RT no longer change the home page's level, and the hint bar no longer shows them). None while a list, a box, a popup or a binding's capture is open.
- **Initials** are three letter buttons (as the game's own entry screen): A or a click on one begins, up and down change it (A to Z, then a space; held, it repeats),
  left and right move, A, B, Enter or Esc end; a typed letter sets it and moves on. The menu's own D-pad and arrow-key moves are held off meanwhile.
- **Focus:** the way last started (Career or a quick start) has the controller's focus when the home page comes back (after a game, a page, or entering Console mode), so
  A starts it again.
