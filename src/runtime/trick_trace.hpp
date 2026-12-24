// Not retail: what the run's log says about tricks that did not come, for a player's report (plans LaunchFixes.md M4a). Two lines, each only when something went wrong in the player's eyes,
// at most kMostLines a run:
//   trick input: grab pressed in the air, no trick in 0.5 s: direction 0, state 1, trick on 0, waiting 0 | 1d-40 1u-12 9d-0
//   trick: {casper} over after 21 ticks without points, state 1
// The history is the pad ring as the matcher saw it (docs/HOOKS.md OT_INPUT_LOG has the keys): the code (1..4 up down left right, 5..8 the diagonals, 9 grab, 10 flip, 11 jump, 12 grind;
// 0 taken by a trick), d or u, and the ticks (60 a second) before the press. SkaterKit::trick_script_update calls it, and only in the game (not in a replayed fixture).
#pragma once

#include "guest_view.hpp"
#include "retail_memory.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace opentony::runtime::tricktrace {

inline constexpr int kMostLines = 200;
inline constexpr std::uint32_t kWait = 0x1e;                // ticks a press may wait for its direction (the longest window of an air trick is 25)
inline constexpr std::uint32_t kSeen = 6;                 // ticks a trick must have run: a manual gives way to a special one after 2 or 3
inline constexpr std::uint32_t kNoName = 0x00536bc0;        // the name trick_script_start leaves until the script gives one
inline constexpr std::uint32_t kFull = 200;                // a full stack (hud_panel.hpp kStackSlots) drops its oldest trick for a new one

struct Trace {
    std::uint32_t skater = 0;
    std::uint32_t slot = 0x20;     // the ring record of the press that waits, 0x20 none
    std::uint32_t pressed = 0;     // its clock
    std::string waiting;           // its line
    bool running = false;          // a trick script runs
    bool paid = false;             // and has given its points
    std::uint32_t started = 0, stack = 0, name = kNoName;
};

inline Trace& of(std::uint32_t skater) {
    static std::array<Trace, 2> all;
    static int last = 0;
    if (all[static_cast<std::size_t>(last)].skater != skater) {
        last ^= 1;
        if (all[static_cast<std::size_t>(last)].skater != skater) {
            all[static_cast<std::size_t>(last)] = Trace{};
            all[static_cast<std::size_t>(last)].skater = skater;
        }
    }
    return all[static_cast<std::size_t>(last)];
}

// After the ring took this frame's changes, before the matcher: `write` is where the ring stood before them
inline void pressed(Trace& t, const RetailMemory& m, std::uint32_t skater, std::uint32_t write, std::uint32_t direction, std::uint32_t clock) {
    const std::uint32_t state = guest::read_scalar<std::uint32_t>(m, skater + 0x30b8);
    if (state < 1 || state > 3 || guest::read_scalar<std::uint32_t>(m, skater + 0x2f64) != 0) {
        return;
    }
    const auto at = [&](std::uint32_t slot) { return skater + 0x2a14 + 8 * (slot & 0x1f); };
    for (std::uint32_t slot = write & 0x1f; slot != (guest::read_scalar<std::uint32_t>(m, skater + 0x2b14) & 0x1f); slot = (slot + 1) & 0x1f) {
        const std::uint32_t code = guest::read_scalar<std::uint8_t>(m, at(slot));
        if ((code != 9 && code != 10) || guest::read_scalar<std::uint8_t>(m, at(slot) + 1) == 0) {
            continue;
        }
        t.slot = slot;
        t.pressed = clock;
        t.waiting = std::string("trick input: ") + (code == 9 ? "grab" : "flip") + " pressed in the air, no trick in 0.5 s: direction " + std::to_string(direction) + ", state " + std::to_string(state) +
                    ", trick on " + std::to_string(guest::read_scalar<std::uint32_t>(m, skater + 0x2c68)) + ", waiting " + std::to_string(guest::read_scalar<std::uint32_t>(m, skater + 0x2bd8)) + " |";
        for (std::uint32_t back = 8; back-- > 0;) {
            const std::uint32_t record = at(slot - back);
            t.waiting += " " + std::to_string(guest::read_scalar<std::uint8_t>(m, record)) + (guest::read_scalar<std::uint8_t>(m, record + 1) != 0 ? "d-" : "u-") + std::to_string(clock - guest::read_scalar<std::uint32_t>(m, record + 4));
        }
    }
}

// At the end of the frame's trick update: the line to log, or nothing
inline std::string ended(Trace& t, const RetailMemory& m, std::uint32_t skater, std::uint32_t clock) {
    std::string line;
    const bool bail = guest::read_scalar<std::uint32_t>(m, skater + 0x2f64) != 0;
    if (t.slot < 0x20) {
        const std::uint32_t record = skater + 0x2a14 + 8 * t.slot;
        if (bail || guest::read_scalar<std::uint8_t>(m, record) == 0 || guest::read_scalar<std::uint32_t>(m, record + 4) != t.pressed) {   // taken by a trick, or written over
            t.slot = 0x20;
        } else if (clock - t.pressed > kWait) {
            line = t.waiting;
            t.slot = 0x20;
        }
    }
    const std::uint32_t stack = guest::read_scalar<std::uint32_t>(m, skater + 0x2858);
    const std::uint32_t name = guest::read_scalar<std::uint32_t>(m, skater + 0x29c4);
    const bool pays = stack > t.stack || stack >= kFull;   // than a frame ago
    const bool on = !bail && guest::read_scalar<std::uint32_t>(m, skater + 0x2c68) != 0 && guest::read_scalar<std::uint32_t>(m, skater + 0x29c8) != 0;
    if (t.running && !bail && t.name != kNoName && !t.paid && !pays && clock - t.started >= kSeen && (!on || name != t.name)) {
        line += (line.empty() ? "" : "\n") + ("trick: " + m.cstring(t.name, 0x40) + " over after " + std::to_string(clock - t.started) + " ticks without points, state " + std::to_string(guest::read_scalar<std::uint32_t>(m, skater + 0x30b8)));
    }
    if (!on) {
        t.running = false;
    } else if (!t.running || (t.name != kNoName && name != t.name)) {   // a script starts, or one in another's place
        t.running = true;
        t.paid = pays;
        t.started = clock;
        t.stack = stack;
        t.name = name;
    } else {
        t.name = name;
        t.paid = t.paid || pays;
    }
    t.stack = stack;
    return line;
}

}  // namespace opentony::runtime::tricktrace
