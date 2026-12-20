// Written by scripts/play/qs/career_cash.py: what each goal (by the bit of the career record's goal word) and each cash pickup (by the bit of its two cash
// words) of Arcade CAREER's levels pays. THPS2's goals from the Value exe's level table, THPS1's from scripts/play/thps1/convert.py GOAL_CASH, the pickups from
// the levels' TRGs. Regenerate rather than edit by hand.
#pragma once

#include <array>

namespace opentony::kitdll::arcade_career {

struct LevelCash {
    int id;
    std::array<int, 10> goals;
    int pickup_count;
    std::array<int, 64> pickups;
};

inline constexpr std::array<LevelCash, 11> kLevelCash = {{
    // The Hangar: goals $2000, 8 pickups $500
    {0, {100, 200, 500, 150, 150, 250, 150, 150, 150, 200}, 8, {50, 50, 50, 50, 50, 50, 100, 100}},
    // School II: goals $4250, 12 pickups $750
    {1, {200, 350, 500, 400, 500, 400, 400, 500, 500, 500}, 12, {100, 50, 50, 50, 50, 50, 100, 50, 50, 50, 100, 50}},
    // NY City: goals $9000, 12 pickups $1000
    {3, {750, 1000, 1250, 800, 700, 800, 900, 1100, 1200, 500}, 12, {100, 100, 100, 100, 250, 50, 50, 50, 50, 50, 50, 50}},
    // Venice Beach: goals $13500, 12 pickups $1500
    {4, {1500, 1750, 2000, 1250, 1500, 1250, 1000, 1500, 1250, 500}, 12, {50, 50, 50, 100, 100, 100, 100, 100, 100, 250, 250, 250}},
    // Philadelphia: goals $23000, 13 pickups $2000
    {6, {2500, 3000, 4000, 2000, 2500, 2000, 2000, 2500, 2000, 500}, 13, {250, 250, 50, 50, 250, 250, 250, 250, 100, 100, 100, 50, 50}},
    // warehouse: goals $4000, 0 pickups $0
    {14, {400, 550, 500, 550, 800, 400, 800, 0, 0, 0}, 0, {}},
    // school: goals $5000, 0 pickups $0
    {15, {500, 700, 650, 800, 950, 400, 1000, 0, 0, 0}, 0, {}},
    // mall: goals $6250, 0 pickups $0
    {16, {600, 1000, 800, 1000, 1200, 400, 1250, 0, 0, 0}, 0, {}},
    // downtown: goals $7500, 0 pickups $0
    {18, {800, 1200, 1000, 1200, 1400, 400, 1500, 0, 0, 0}, 0, {}},
    // jam: goals $8750, 0 pickups $0
    {19, {1000, 1400, 1200, 1400, 1600, 400, 1750, 0, 0, 0}, 0, {}},
    // sf: goals $11000, 0 pickups $0
    {21, {1250, 2000, 1600, 1600, 2050, 500, 2000, 0, 0, 0}, 0, {}},
}};

}  // namespace opentony::kitdll::arcade_career
