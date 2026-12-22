// The moves of other games in play (plans PSXAssets.md A7, A8; the switches: moves_presets.hpp). Not retail. The state is kept here, not in the game's memory, and the
// ported functions reach it from a few marked places, each behind `on(bit)`: with THPS2's moves nothing of it runs. The bodies are in skater_moves.cpp.
//
// Revert (THPS3 SLUS_013.74, THPS4 SLUS_014.85, the same design): a landing from vert does not end the combo at once but opens a window (THPS4 30 ticks of the 60 Hz
// clock, THPS3 10). The right trigger within 14 ticks of the landing, before or after, turns the skater (THPS2's own half-turn animation 0x82) for 100 points; the
// combo is held until the turn ends, and a manual pressed by then carries it on. Each revert of a combo takes more speed.
// Level out (THPS4 0x80014678): a trigger held in the air rights the skater in 8 frames of 1/30 s, once an air; off a ramp's wall while rising it leaves the wall.
// Spine transfer (the same function's other branch): with the wall of another ramp behind the one the skater rises over, the trigger carries him across it in 16 frames,
// over the top onto that wall, for 1000 points. Pivot (THPS4 0x80017c70): the right trigger in a manual turns the skater (THPS4's own animations) into the other manual.
#pragma once

#include "host_options.hpp"

#include <cstdint>

namespace opentony::runtime::moves {

inline bool on(std::uint32_t bit) noexcept { return (host_options().move_bits & bit) != 0; }

struct State {
    std::uint32_t skater = 0;
    std::uint32_t clock = 0;       // of the last frame seen: gone back or jumped, the run is another one
    // the revert
    bool window = false;           // landed from vert, the combo not ended yet
    bool reverting = false;        // the turn
    bool carry = false;            // the turn is over and a manual waits to start
    std::uint32_t landed = 0;      // when the window opened
    std::uint32_t trigger = 0;     // when the right trigger went down, 0 none unused
    std::uint32_t last = 0;        // when the combo's last revert started
    int count = 0;                 // the combo's reverts
    int drag = 0;                  // THPS3's: the shift the speed goes down by
    // the level out
    bool leveling = false;
    bool leveled = false;          // in this air
    std::int32_t left = 0;         // frames of 1/30 s, Q8
    std::int32_t target[3] = {};
    std::int32_t step[3] = {};
    std::int32_t distance = 0;     // from the target, of the last frame
    // the spine transfer: a turn as the level out's, onto the wall `target` is the normal of
    bool spine = false;            // in this air, until the landing (THPS4's +0x1c4c)
    std::int32_t from[3] = {};     // the up vector it started with
    std::int32_t wall[3] = {};     // a point of that wall
    // How many were done, for a goal to compare with an earlier look: they only go up, through a bail and another run too
    std::uint32_t spines = 0, pivots = 0, nose_pivots = 0;
};

inline State& of(std::uint32_t skater) noexcept {
    static State states[2];
    for (State& s : states) {
        if (s.skater == skater) {
            return s;
        }
    }
    State& s = states[states[0].skater != 0 && states[1].skater == 0 ? 1 : 0];
    s = State{};
    s.skater = skater;
    return s;
}
// All but the counts forgotten: a bail, another run
inline void clear(std::uint32_t skater, std::uint32_t clock) noexcept {
    State& s = of(skater);
    s = State{.skater = skater, .clock = clock, .spines = s.spines, .pivots = s.pivots, .nose_pivots = s.nose_pivots};
}

// The skater stands on the ground with a combo that has not ended, outside a manual: what asks "is the run's last combo down" or ends one on the ground waits
inline bool combo_open(std::uint32_t skater) noexcept {
    if (!on(kRevert) || skater == 0) {
        return false;
    }
    const State& s = of(skater);
    return s.window || s.reverting || s.carry;
}
inline bool reverting(std::uint32_t skater) noexcept { return on(kRevert) && (of(skater).reverting || of(skater).carry); }
inline bool leveling(std::uint32_t skater) noexcept { return on(kLevelOut | kSpine) && of(skater).leveling; }
// The triggers in the air are the moves', and the quick spins THPS2 has on them are on the spin buttons (L1 and R1), as THPS3 and THPS4 have it
inline bool air_triggers() noexcept { return on(kRevert | kLevelOut | kSpine); }

// THPS4's animations of the moves, where HostOptions::extra_animations has their numbers in the bank in play (0: not there, the move goes without)
enum Animation { kNosePivotAnimation, kPivotAnimation };

}  // namespace opentony::runtime::moves
