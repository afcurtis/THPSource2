# Moves of the four games

Agent notes (plan PSXAssets.md A7, A8; next A9 extensions and double flips, X1 speed and jump, A10 THPS4's CAREER).

## The setting

`[Game] Moves` = `thps1|thps2|thps3|thps4|match|custom`, default `thps2`; `MovesCustom` the switches of Custom. One setting for Arcade and Split Screen (both players); Classic Mode never has it.

| Preset | Moves |
|---|---|
| THPS1 | no manuals. Nothing else goes: its exe has the nollie, fastplant, handplant and wallride; it does not name Boneless, No Comply, Wallie or Fakie Ollie, which stay on |
| THPS2 | manuals: the retail code, word for word |
| THPS3 | manuals, revert |
| THPS4 | manuals, revert, level out, spine transfer, pivot |

- **`runtime/moves_presets.hpp`** (launcher, host and runtime): the bits, the table `kMoves` (bit, key, label, tip, the games that have it), `resolve(choice, custom, level's game, forced)` -> `Rules{bits, game, tag}`.
  `game` is whose numbers a move of two games goes by (custom: THPS4's). A custom mix equal to THPS2's is THPS2's, untagged.
- **`hooks/kits/standalone_moves.cpp`**: `moves_install` (`OT_MOVES`, `OT_MOVES_CUSTOM`; Arcade and quick starts), `moves_choose` (Arcade's row), `moves_each_poll` (writes `host_options().move_bits` and
  `moves_game` for the level in play), `moves_tag` (the score file's `rules`). Log line: `moves: thps4 (manual,revert,level_out,spine_transfer,pivot), numbers of THPS4`.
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
- **Spine transfer** (THPS4 0x80014678, first branch; `moves_find_spine`, `moves_air_turn`). A trigger held in vert air (state 2) before the top, over a spine: "Spine Transfer", 1000 points, 16 frames of 1/30 s to the other
  ramp's wall, then held to it as to his own (+0x30c4 back: a revert may follow). Else the level out (with its bit off: nothing). `State::spine` is true from the start until he lands or bails.
  Not THPS4's: up goes over the top evenly (theirs is two thirds of the way in its first frame); a wall that does not face away from his is no spine; the way over (two lines along the arc) must be free and end over a
  ramp (a floor within 6000 units, normal y > -0xe00), else a level out; at the lip's visible part, or when the other lip is higher but he will rise over it, he waits; at the end THPS2's own straightening (+0x2d90, down
  +0x3118) is set for the new wall, or a transfer at an angle lands sideways and bails.
- **Pivot** (THPS4 0x80017c70; `moves_pivot`, in front of `ground_post_collision`). Switch (R2) held in a manual's held pose: he turns round into the other manual, "Pivot" 150 (manual to nose manual) or "Nose Pivot" 100, and
  goes on while it is held. Animations: `HostOptions::extra_animations[moves::kPivotAnimation / kNosePivotAnimation]`, THPS4's 0xe4 / 0xe3, or without its import THPS2's held pose turned round as far in as many frames
  (`trick_list.cpp` `made_pivot`). `HostOptions::before_animations` (`front_load.cpp`, before a level reads `sk2anim`) serves the merged bank for the pivot's bit only: log `moves: the pivots' animations 221 and 222, a bank of B bytes`.
  With THPS2's moves no other bank is made. Moves changed in play: until the next level load the turn is at once, a tap each.
- **For goals:** `moves::of(skater).spines`, `.pivots`, `.nose_pivots` count up, at the transfer's start and the turn's end, and are kept through bails and new runs (compare with the value at the goal's start); or the names in the trick stack.
- **Quick spins.** With revert or level out on, THPS2's quick 180s on Nollie / Switch in the air are on Spin Left / Right instead, as THPS3 and THPS4 read them. On the ground both keys are as in THPS2.
- **Left out:** THPS4's dismount off a wallride (0x8001c418), THPS3's full stop at low speed.
- **Keys:** nothing new is bound. Nollie = L2 = numpad 1, Switch = R2 = numpad 3; no other action has them.

## THPS4's exe (SLUS_014.85, load 0x80010000)

- **Skater fields, THPS4 -> THPS2:** 0x1cd4 -> 0x30b8 state, 0x1cdc -> 0x30c0, 0x1ce0 -> 0x30c4, 0x1884 -> 0x2ccc pad, 0x1994 -> 0x2dd4, 0x199c -> 0x2dd8, 0x19a0 -> 0x2ddc, 0x1598 -> 0x29dc, 0x159c -> 0x29e0, 0x1798 -> 0x2bd8,
  0x15d4 -> 0x2a14, 0x16d4 -> 0x2b14, 0x1828 -> 0x2c68, 0x1b38 -> 0x2f64, 0x1c84 -> 0x3064, 0x1c88 -> 0x3068, 0x1c8c -> 0x306c, 0x1940 -> 0x2d88, 0x1950 -> 0x2d98, 0x19bc -> 0x2df8, 0x1a44 -> 0x2e80,
  0x1d10 -> 0x30f4 forward, 0x1d1c -> 0x3100 right, 0x1d28 -> 0x310c up, 0x1a1c -> 0x2e58 matrix, 0x1d60 -> 0x3144.
  Its own: 0x1998 revert active, 0x1954 window start, 0x1db4 window open, 0x1958 reverts, 0x1c44 level / spine active, 0x1c48 used this air, 0x1c4c spine, 0x1c50 last distance, 0x1c54 target up, 0x1c60 landing point, 0x1c6c step, 0x1c78 frames left.
- **Spine transfer** (0x80014678, first branch): state 2, vy <= 0, a trigger held; a line from position - up * 512 (x and z) to the position hits a lip surface (gp+0x130 set, gp+0x13c not). Target up = the hit normal, "Spine Transfer"
  1000 points, kind 0; 16 frames; x/z velocity += normal * 64; steps >> 4 (y >> 3) with y arcing over the top in the first 8; vy -= 0xC000; state 1, 0x30c4 = 0. At the end the ground normal is set and the state is 2; past the
  landing plane the x/z velocity is zeroed. Pivot: 0x80017c70. The states' dispatcher: 0x800204e0.
  +0x1c4c goes into each trick entry and closes the spine gaps (kind 0x1000, 0x800203b0). Animation start resets the rate +0x108 to 0x10000.

## Spines in the levels

- **Surface flags** are the same in the four games' files: lip = face word 3 >> 16 & 0x40 (THPS2 `0x0056b768`, THPS4 gp+0x130), word 0 & 0x80 (`0x0056b7ac`, gp+0x13c). The loader turns the file's 0x80 (unseen) over: at runtime
  set = the lip's visible strip, clear = the unseen wall over the coping, which is what a transfer looks for. Faces are one-sided. `0x00567c7c` set: a query passes lips.
- **Transfers done headless and landed** (level, his wall x,z): THPS1 Warehouse 4957,12758 and 5407,12538; Skatepark -2037,2326; Burnside -1403,4123 and -2663,2319. THPS2 Marseille -6487,3090, 421,4316 both ways, 251,2242; Skate Street
  -58412,16422; Bullring -1159,256 and 1160,1822; Philadelphia 26084,-1864; Skate Heaven 4006,-2533 and 11121,-2942. THPS3 Foundry 9260,-4755; Rio 8172,-1744 both ways; Skater Island 13072,1718; Tokyo 4045,-8282 and
  -594,-9048. THPS4 College -5878,710; San Francisco 8692,-12596 and -3595,-7188; Alcatraz -2992,10665 (roof to ground); Sewers 9764,-13205; Shipyard -1058,9370; Kona 10728,3966 and 4423,-2720; London -2843,-1506 both ways;
  the ninth 5658,1166.
- **Level outs instead, rightly:** New York -56721,17378 (a wall behind), Suburbia 8600,2304 (flat roof behind), Downtown 2164,6057, Bullring 1160,852 (roof), Shipyard -4475,-7311 (a corner that lies too flat: a transfer bailed),
  Marseille -6487,3000. **Not ridden:** Canada's (1050,5221; 697,3972) and School's (-13952,15934): the probe could not be put there.
- **No spine in the files:** THPS1 Mall, Downhill Jam, Streets, Roswell; THPS2 Hangar, School II, Venice, Chopper Drop; THPS3 Airport, Los Angeles, Downhill.

## Checks

`opentony_moves_test` (presets, revert, level out, spine transfer, pivot on made-up memory). In play, headless: `scripts/play/moves/moves.py` (`scripts/play/README.md`). `gates full` plus `gates feature --env OT_MOVES=thps4` when a hook changes.
