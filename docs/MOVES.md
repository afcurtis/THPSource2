# Moves of the four games

Agent notes (plan PSXAssets.md A7; next A8 spine transfer and pivot, A9 extensions and double flips, X1 speed and jump, A10 THPS4's CAREER).

## The setting

`[Game] Moves` = `thps1|thps2|thps3|thps4|match|custom`, default `thps2`; `MovesCustom` the switches of Custom. One setting for Arcade and Split Screen (both players); Classic Mode never has it.

| Preset | Moves |
|---|---|
| THPS1 | no manuals. Nothing else goes: its exe has the nollie, fastplant, handplant and wallride; it does not name Boneless, No Comply, Wallie or Fakie Ollie, which stay on |
| THPS2 | manuals: the retail code, word for word |
| THPS3 | manuals, revert |
| THPS4 | manuals, revert, level out |

- **`runtime/moves_presets.hpp`** (launcher, host and runtime): the bits, the table `kMoves` (bit, key, label, tip, the games that have it), `resolve(choice, custom, level's game, forced)` -> `Rules{bits, game, tag}`.
  `game` is whose numbers a move of two games goes by (custom: THPS4's). A custom mix equal to THPS2's is THPS2's, untagged.
- **`hooks/kits/standalone_moves.cpp`**: `moves_install` (`OT_MOVES`, `OT_MOVES_CUSTOM`; Arcade and quick starts), `moves_choose` (Arcade's row), `moves_each_poll` (writes `host_options().move_bits` and
  `moves_game` for the level in play), `moves_tag` (the score file's `rules`). Log line: `moves: thps4 (manual,revert,level_out), numbers of THPS4`.
- **A mode with fixed moves** calls `moves_force(4)` as it starts and `moves_force(0)` as it ends: that preset and its tag, whatever the setting says. Nothing calls it yet.
- **A new move**: a bit, a `kMoves` row, code that asks `moves::on(bit)`. The launcher's switches, `MovesCustom`, the presets and the log follow the table. No row before the move works. An older file's
  `MovesCustom` leaves the new move off.

## In the runtime

State is host-side (`moves.hpp`, `State` a skater), never in guest memory. Bodies: `skater_moves.cpp` (`SkaterKit::moves_*`). The ported functions call them from places marked "Not retail (moves.hpp)", each behind its bit:
`skater_ollie.cpp` (the landing, each ground frame), `skater_trick_input.cpp` (input), `skater_ground_physics.cpp` / `skater_motion.cpp` (manuals), `skater_brake.cpp`, `skater_action_step.cpp` (quick spins),
`skater_air_physics.cpp`, `skater_dispatcher.cpp` (gaps), `skater_trick.cpp` / `skater_misc.cpp` (bail, clear), `core_main.cpp` / `world_trig_commands.cpp` (a run's end waits for the combo).

- **Revert** (THPS3, THPS4). A landing from vert (+0x30c4) does not end the combo at once: it is held 30 ticks of the 60 Hz clock (THPS3 10). Switch (R2) within 14 ticks of the landing, before or after, is the
  revert: 100 points (riding switch 120, THPS2's own bonus), THPS2's half turn 0x82 from frame 10 at 5/3 speed (their trick script on button 16: animation 0x7b, the same 31 frames). The combo ends with the turn (about 14 polls),
  unless a manual was pressed by then. A manual in the window without a revert banks the old combo first. Each revert of a combo takes more speed (THPS4: 1, 3, 12, 20 % a frame above a floor; THPS3: a shift by the time since the last).
- **Level out** (THPS4 0x80014678, second branch). A trigger held in the air, once an air (on vert only until the top, vy <= 0; in any other air at any time): up goes to straight up in 8 frames of 1/30 s, vy -= 0xC000 (so a flat ollie
  gets higher too, as in THPS4's exe), the velocity leaves the wall by 4 x its normal. Clears +0x30c4: no revert after it.
- **Quick spins.** With revert or level out on, THPS2's quick 180s on Nollie / Switch in the air are on Spin Left / Right instead, as THPS3 and THPS4 read them. On the ground both keys are as in THPS2.
- **Left out:** THPS4's dismount off a wallride (0x8001c418), THPS3's full stop at low speed.
- **Keys:** nothing new is bound. Nollie = L2 = numpad 1, Switch = R2 = numpad 3; no other action has them.

## THPS4's exe (SLUS_014.85, load 0x80010000)

- **Skater fields, THPS4 -> THPS2:** 0x1cd4 -> 0x30b8 state, 0x1cdc -> 0x30c0, 0x1ce0 -> 0x30c4, 0x1884 -> 0x2ccc pad, 0x1994 -> 0x2dd4, 0x199c -> 0x2dd8, 0x19a0 -> 0x2ddc, 0x1598 -> 0x29dc, 0x159c -> 0x29e0, 0x1798 -> 0x2bd8,
  0x15d4 -> 0x2a14, 0x16d4 -> 0x2b14, 0x1828 -> 0x2c68, 0x1b38 -> 0x2f64, 0x1c84 -> 0x3064, 0x1c88 -> 0x3068, 0x1c8c -> 0x306c, 0x1940 -> 0x2d88, 0x1950 -> 0x2d98, 0x19bc -> 0x2df8, 0x1a44 -> 0x2e80,
  0x1d10 -> 0x30f4 forward, 0x1d1c -> 0x3100 right, 0x1d28 -> 0x310c up, 0x1a1c -> 0x2e58 matrix, 0x1d60 -> 0x3144.
  Its own: 0x1998 revert active, 0x1954 window start, 0x1db4 window open, 0x1958 reverts, 0x1c44 level / spine active, 0x1c48 used this air, 0x1c4c spine, 0x1c50 last distance, 0x1c54 target up, 0x1c60 landing point, 0x1c6c step, 0x1c78 frames left.
- **Spine transfer** (0x80014678, first branch): state 2, vy <= 0, a trigger held; a line from the position to position - up * 512 (x and z) hits a lip surface (gp+0x130 set, gp+0x13c not). Target up = the hit normal, "Spine Transfer"
  1000 points, kind 0; 16 frames; x/z velocity += normal * 64; steps >> 4 (y >> 3) with y arcing over the top in the first 8; vy -= 0xC000; state 1, 0x30c4 = 0. At the end the ground normal is set and the state is 2; past the
  landing plane the x/z velocity is zeroed. Pivot: 0x80017c70. The states' dispatcher: 0x800204e0. Animation start resets the rate +0x108 to 0x10000.

## Checks

`opentony_moves_test` (presets, revert, level out on made-up memory). In play, headless: `scripts/play/moves/moves.py` (`scripts/play/README.md`). `gates full` plus `gates feature --env OT_MOVES=thps4` when a hook changes.
