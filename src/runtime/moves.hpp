// The moves of other games in play (plans PSXAssets.md A7, A8; the switches: moves_presets.hpp). Not retail. The state is kept here, not in the game's memory, and the
// ported functions reach it from a few marked places, each behind `on(bit)`: with THPS2's moves nothing of it runs. The bodies are in skater_moves.cpp.
//
// Revert (THPS3 SLUS_013.74, THPS4 SLUS_014.85, the same design): a landing from vert does not end the combo at once but opens a window (THPS4 30 ticks of the 60 Hz
// clock, THPS3 10). The right trigger within 14 ticks of the landing, before or after, turns the skater (THPS2's own half-turn animation 0x82) for 100 points; the
// combo is held until the turn ends, and a manual pressed by then carries it on. Each revert of a combo takes more speed.
// Level out (THPS4 0x80014678): a trigger held in the air rights the skater in 8 frames of 1/30 s, once an air; off a ramp's wall while rising it leaves the wall.
// Spine transfer (the same function's other branch): with the wall of another ramp behind the one the skater rises over, the trigger carries him across it in 16 frames,
// over the top onto that wall, for 1000 points. Pivot (THPS4 0x80017c70): the right trigger in a manual turns the skater (THPS4's own animations) into the other manual.
// Grind extension (THPS4 0x800137f0, 0x80017330), lip extension (0x800235a0, the balance 0x8001bae4), double and triple flips (0x80013ac0, the script's commands 0x80022ea0): docs/MOVES.md.
#pragma once

#include "host_options.hpp"

#include <cstdint>
#include <unordered_map>

namespace opentony::runtime::moves {

inline bool on(std::uint32_t bit) noexcept { return (host_options().move_bits & bit) != 0; }

// A double or triple flip as it is drawn: the board turns `count` times while the animation runs to the frame `end`, where the trick is over
struct Spin {
    int count = 0;
    std::uint16_t animation = 0;
    int end = 0;
};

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
    // the trick script that runs, and since when
    std::uint32_t script = 0, script_clock = 0;
    // double and triple flips: taps taken together (0, 2 or 3), from the wait for the next tap to the trick's end
    int flips = 0;
    std::uint32_t flip_script = 0;
    Spin spin{};
    // on a lip: held (the balance runs), the lip trick to go on with, THPS4's balance (+0x1aa4..+0x1ab4: as a rail's +0x2eec..+0x2efc)
    bool lip_held = false;
    std::uint32_t lip_next = 0;
    std::uint32_t lip_ready = 0;
    std::int32_t lip_bar = 0, lip_swing = 0, lip_time = 0;
    // How many were done, for a goal to compare with an earlier look: they only go up, through a bail and another run too
    std::uint32_t spines = 0, pivots = 0, nose_pivots = 0, grind_extensions = 0, lip_extensions = 0, doubles = 0, triples = 0;
};

struct States {
    State slot[2];
    int last = 0;                  // the one asked for last
};
inline States& states() noexcept {
    static States all;
    return all;
}
// A skater's state, null for one that has none (any model that is drawn asks)
inline const State* find(std::uint32_t skater) noexcept {
    for (const State& s : states().slot) {
        if (s.skater == skater && skater != 0) {
            return &s;
        }
    }
    return nullptr;
}
// The same, made when there is none. A level's skaters are at new addresses: they take the place of the one asked for longest ago
inline State& of(std::uint32_t skater) noexcept {
    States& all = states();
    if (all.slot[all.last].skater == skater) {
        return all.slot[all.last];
    }
    all.last ^= 1;
    State& s = all.slot[all.last];
    if (s.skater != skater) {
        s = State{};
        s.skater = skater;
    }
    return s;
}
// All but the counts forgotten: a bail, another run
inline void clear(std::uint32_t skater, std::uint32_t clock) noexcept {
    State& s = of(skater);
    s = State{.skater = skater, .clock = clock, .spines = s.spines, .pivots = s.pivots, .nose_pivots = s.nose_pivots, .grind_extensions = s.grind_extensions,
              .lip_extensions = s.lip_extensions, .doubles = s.doubles, .triples = s.triples};
}

// Watch Replay: the spins of the frames recorded, by the bit each frame's animation is at in the recording (video_frame.cpp). Empty until there was one
inline std::unordered_map<std::uint32_t, Spin>& recorded_spins() {
    static std::unordered_map<std::uint32_t, Spin> spins;
    return spins;
}
inline void record_spin(std::uint32_t at, const Spin& spin) {
    auto& spins = recorded_spins();
    if (spin.count > 1) {
        spins[at] = spin;
    } else if (!spins.empty()) {   // the recording comes round over an older frame
        spins.erase(at);
    }
}
inline Spin played_spin(std::uint32_t at) {
    const auto& spins = recorded_spins();
    const auto found = spins.find(at);
    return found == spins.end() ? Spin{} : found->second;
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

// The moves that go on from a trick script
inline bool scripts() noexcept { return on(kGrindExtend | kLipExtend | kMultiFlip); }

// THPS4's animations of the moves, where HostOptions::extra_animations has their numbers in the bank in play (0: not there, the move goes without)
enum Animation { kNosePivotAnimation, kPivotAnimation };

}  // namespace opentony::runtime::moves
