# THPSource2 launcher: Controls: camera stick, hotkeys, rumble, bindings

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## How each one works

- **Camera stick.** The stick that does not move the skater swings the camera round the skater (left and right, up and down) and springs back when let go; the
  skater's controls do not change. With the movement stick on the right, the left stick looks; with the left or none, the right one. The look stands down where the
  game owns the camera (end-of-run swing, replays, level intros, bails). Plan and facts: plans folder `plans/Complete/Enhancements/camera[complete].md`.

- **Button icons (LaunchFixes M4c).** Arcade Mode's alone since 2026-12-24 (the person: no button swaps in Classic Mode for now): `launch_environment` sends `OT_BUTTON_ICONS=off` to every other launch unless the file has `[Gamepad] ClassicButtonIcons=1` (written as 0, no control in the launcher). The game's texts that name a key name the button that does it on the device used last, a pad's as a picture, and Arcade's menus have a line of buttons (`docs/ARCADE_MODE.md`,
  "The line of buttons"). The one answer to "the prompt for this action on this device" is `standalone_prompts.cpp` (`token`): the action's chord in the control mode in force (`kSlots`) or its `[JOYPAD]` button, so the
  player's mapping counts; the pad's kind is `OtHalGamepadState::kind`; in a Split Screen the player who pressed last. Names, sets, picture numbers and retail's lines are in `src/runtime/button_prompts.hpp`, the
  drawings in `button_art.hpp` (code, no files; look at them with `scripts/play/shots/button_sheet.sh`). A picture is one character of a text (0x90 on): `FontTools` swaps a line as it measures or draws it
  (`prompted`) and queues a 0xb0 polygon for a picture; `DrawKit::button_polygon` draws it at its exact size in pixels, in its own colours, fading with its text. The trick screens' symbol fonts (13 glyphs) take pictures for
  their four button letters. A line whose action has no button on the pad stays as retail wrote it, whole. The shell's and the park editor's keys are fixed, so a keyboard always reads retail's words there. Off: no
  hook is set, every text is retail's. The launcher's hint bar shows the chosen set (Off: the controller's own; Original PSX: PlayStation's drawings).
- **Menu Back button (LaunchFixes M4c3).** `OT_MENU_BACK=east` (the default the launcher sends; `north`, or unset, is the original): B / circle is Back in every menu, Y / triangle too. `src/hooks/kits/menu_back.hpp`
  settles what a press is as it goes down (ctest `opentony_menu_back_test`); `standalone_platform.cpp` hides the button from the game's `[JOYPAD]` read and puts Back's bit (0x10) in the pending mask, player two's in
  `standalone_split.cpp`. A menu: the shell (control mode 1), a level's status other than 0, the park editor with `HostOptions::editor_menu`. Status 0 is play, replays and THPS4's pages ("PRESS ... TO GO ON"), so grab
  there. Held from play it closes nothing; the press that closed a menu is nothing until let go. It keeps its own job (`HostOptions::pad_circle_job`, Back is Y there) on Classic's career level select (GOALS), the
  skate shop (SET TRUCKS / SET DECKS) and the created skaters' list (LOAD), and in the pause menu with L1 held (the cheat codes). Skater screens turn the skater with X / square alone. Only while the button is on Grab
  or on nothing: bound to Jump, Grind, Kick, a shoulder's action or Pause it stays that, and the prompts name Y's. `Action::kMenuBack` is what goes back, `kGrind` the tricks' triangle. `OT_INPUT_TRACE=1` logs each press.
- **Original PSX buttons (M4c2, `src/runtime/button_original.hpp`).** The PlayStation games' own pictures, read in play from the player's THPS2 PC data: `ALL.PKR` still has the PSX version's `s2prmpt0..6.bmp`
  (circle, cross, triangle, square, d-pad left/right, up/down, whole), `s2l1l2.bmp`, `s2r1r2.bmp`, `s2edstar.bmp`, `s2edsele.bmp` and `s2symbol.fnt` (THPS4's glyphs in texts: the single arrows). THPS3's and THPS4's discs
  hold the same bytes (all but `s2prmpt6`), so no disc and no import kind. L3, R3 and the stick pictures were never drawn: `button_art.hpp`'s in as coarse texels, as for any file that is missing. Whole texels with
  blended edges at any size; on a 512 x 240 target (the Original PSX preset) texel for pixel. The set has its own d-pad numbers (`kPsxShared`).
- **THPS4's goal texts (M4c2).** With prompts on, the disc's `^^|F D^^|` groups and `L1 L2 R1 R2` show the player's own buttons (`goal_buttons`, `standalone_thps4.cpp`; a keyboard's key names); a goal whose trick is
  lent or on other buttons shows those, the second line under it too (`lent_line`). Off: left out, as before.

- **Hotkeys.** Watched at every input poll by the host, never by the game's own bindings: a key (with its modifiers) or a set of pad buttons, either fires; a hold time makes a press too short do
  nothing (Quit defaults to L3 + R3 held one second). Screenshot: the video takes the press at the next present. Fullscreen: `SDL_SetWindowFullscreen` (the desktop's size, not an exclusive
  mode). Quit: the game ends with exit code 0, so the launcher comes back with "ended normally". Retry: sets `HostOptions::request` = 2; the front end's update, in a level, puts the pause menu up
  as Start does and takes the Retry choice on its first frame (the pause set-up and tear-down are retail's own); a request made outside a level is dropped. Pause on a lost focus is request 1: the
  pause menu, nothing more (the pause also holds the sound).
- **Rumble.** `PCInput_ActuatorOn` / `Off` (the game's calls, which retail makes through DirectInput) go to the HAL's pad: PARTYMOD's mapping
  (both motors, duration x 66 ms).

## The binding rules

The launcher writes only what the game's reader accepts. That reader is `PadInput::load_bindings` (`0x004e4d10`, in
`src/runtime/pad_input.cpp`); a refused file makes it put every binding back to its defaults. The rules follow from that reader, and
`core/bindings.cpp` simulates it on the retail defaults:

- **Clearing** a key or a hotkey: right-click, Delete, or X on a controller (`clear_asked`). The keys table of Controls > Players is folded away while neither player uses the keyboard.
- **Shown names.** `key_label` (`core/bindings.cpp`) gives every key as on the keyboard (`[`, Enter, Left Shift); the file keeps the retail names below.
- **Key names.** An action has up to three key names, separated by commas with no spaces, matched without regard to case against the
  256-name table at `0x0052eff0`. The launcher reads that table from the player's `THawk2.exe`, or from `opentony\thawk2_static.img`;
  it keeps no game data of its own. Code 3 is named `"2 "`, and `GetPrivateProfileString` trims the trailing space, so the game cannot
  read it back. The launcher refuses that key, as it does any name that comes first under another code.
- **Empty slots.** A slot left out (or written `-?-`) keeps its *default* key, so a binding cannot be cleared by omitting it. A chord
  is read only up to its first empty slot.
- **The "taken" check.** A key counts as taken when another action has it *in a different slot*. Actions read later still hold their
  defaults at that point. Moving a default key (for example `P`, Pause's slot 1) to an action the game reads earlier works only if the
  key is written in the same slot.
- **Spare slots.** The writer fills each spare slot with a repeated key, an empty default, or (only where neither passes the check) an
  inert *filler* key: a name the game knows that no physical key produces (`src/hal/keymap.cpp` never emits it). Fillers are left out
  when reading.
- **Pad buttons.** The `[JOYPAD]` values are button numbers from -1 to 32, none used twice. The standalone reports 12 buttons
  (`standalone_platform.cpp write_joystick`): 0 X, 1 A, 2 B, 3 LB, 4 Y, 5 RB, 6 LT, 7 RT, 8 Back, 9 Start, 10 L3, 11 R3. The d-pad
  and the movement stick move; they are not bindable.
