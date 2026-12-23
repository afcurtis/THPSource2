// The physics numbers of the four games that are not the same (plan PSXAssets.md X1; where each was read, in all four: docs/MOVES.md, "Speed and jump of the game"). One row a game. The ported
// functions take these from the row in play, `moves::numbers()`; THPS2's row is what their machine code has, so with it they are retail's to the bit. What is not here is the same in all four games,
// or a difference of method. Stats are THPS2's tenths of a level: a THPS1 level is 10.
#pragma once

#include "host_options.hpp"

#include <cstdint>

namespace opentony::runtime::moves {

struct Numbers {
    // the height
    std::int32_t hangtime;         // vert air: gravity x (500 - hangtime stat x this) / 500
    std::int32_t vert_jump_base;   // the jump off a wall: (air stat + base) x scale / 10000 (off the flat: ollie stat + 540, x 5000, in all four)
    std::int32_t vert_jump_scale;
    bool vert_jump_boost;          // more for a fast jump high up a tall ramp
    std::int32_t drop_step;        // a fall this much further for each step the charge lacks bails; 0: no bail from a height
    // the speed
    std::int32_t soft_limit;       // (speed stat + this) x 0x2d000 / 280: above it he is slowed
    std::int32_t soft_drag;        // by this / 4096 of all of it a frame, wherever he is
    std::int32_t soft_brake;       // and by this / 4096 of the speed ahead, on the ground, in place of auto-kick's 8
    std::int32_t rail_kick_base;   // a rail's start: the speed along it + (speed stat + base) x scale / 10000 tenths of its direction
    std::int32_t rail_kick_scale;
    // the turns
    std::int32_t spin_base;        // the air's turn: (spin stat x per_stat + base) x 25 / 10000
    std::int32_t spin_per_stat;
    std::int32_t spin_loss;        // less, in 1/100, for each half turn done
    std::int32_t turn[3];          // the ground's: how fast the lean grows, by the trucks (Tight, Medium, Loose)
    // a rail's balance
    std::int32_t rail_less;        // taken off the time balanced (Q12) on another rail
    std::int32_t rail_start_base, rail_start_per_stat;   // the swing kept at its start, 1 / 1,000,000
    std::int32_t rail_swing_base, rail_swing_per_stat;   // the bar's own fall: bar x 10000 / this
    std::int32_t rail_time_base, rail_time_per_stat;     // and all of it x (time + 60) / (this / 5)
    std::int32_t rail_reseed_per_stat;                   // the new swing of a steady bar: 80 - stat x this / 10000
    bool rail_shake;               // a random tenth of the swing each frame
    // the stats
    const std::int32_t* special;   // a full special meter adds 30 x this / 100, by stat; null: the game's own table (0x005368ac)
    const std::int32_t* limit;     // the highest value, by stat; null: the game's own table (0x005368d4)
    bool facing;                   // riding switch costs stats, by the switch stat
};

inline constexpr std::int32_t kAllOfSpecial[10] = {100, 100, 100, 100, 100, 100, 100, 100, 100, 100};
// THPS1 has no limit; its best skaters with their best decks have 10 levels, and 3 more with the special meter. (The charge a jump needs is 15 - two stats / 20: it must stay above 0)
inline constexpr std::int32_t kThirteenLevels[10] = {130, 130, 130, 130, 130, 130, 130, 130, 130, 130};

inline constexpr Numbers kThps2Numbers{
    .hangtime = 1, .vert_jump_base = 900, .vert_jump_scale = 3000, .vert_jump_boost = true, .drop_step = 60,
    .soft_limit = 0x186, .soft_drag = 100, .soft_brake = 0, .rail_kick_base = 100, .rail_kick_scale = 5000,
    .spin_base = 300, .spin_per_stat = 1, .spin_loss = 9, .turn = {0x3c, 0x78, 0xb4},
    .rail_less = 0x28000, .rail_start_base = 300000, .rail_start_per_stat = 1800, .rail_swing_base = 400000, .rail_swing_per_stat = 2100, .rail_time_base = 350, .rail_time_per_stat = 1,
    .rail_reseed_per_stat = 3300, .rail_shake = true,
    .special = nullptr, .limit = nullptr, .facing = true};

inline constexpr Numbers kThps1Numbers{
    .hangtime = 0, .vert_jump_base = 540, .vert_jump_scale = 5000, .vert_jump_boost = false, .drop_step = 0,
    .soft_limit = 0x186, .soft_drag = 0, .soft_brake = 0x52, .rail_kick_base = 50, .rail_kick_scale = 10000,
    .spin_base = 400, .spin_per_stat = 0, .spin_loss = 0, .turn = {0x28, 0x3e, 0x78},
    .rail_less = 0x1e000, .rail_start_base = 1000000, .rail_start_per_stat = 15000, .rail_swing_base = 280000, .rail_swing_per_stat = 3000, .rail_time_base = 400, .rail_time_per_stat = 0,
    .rail_reseed_per_stat = 3000, .rail_shake = false,
    .special = kAllOfSpecial, .limit = kThirteenLevels, .facing = false};

constexpr Numbers thps3_numbers() {
    Numbers n = kThps2Numbers;
    n.drop_step = 200;
    return n;
}
constexpr Numbers thps4_numbers() {
    Numbers n = kThps2Numbers;
    n.drop_step = 0;
    n.soft_limit = 0x172;
    return n;
}
inline constexpr Numbers kNumbers[4] = {kThps1Numbers, kThps2Numbers, thps3_numbers(), thps4_numbers()};

// The row in play
inline const Numbers& numbers() noexcept {
    const int game = host_options().physics_game;
    return kNumbers[game >= 1 && game <= 4 ? game - 1 : 1];
}

}  // namespace opentony::runtime::moves
