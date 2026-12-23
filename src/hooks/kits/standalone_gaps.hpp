// Arcade's GAP ATTACK (plans gapattack.md G2; standalone_gaps.cpp): a single session whose score is the points of the different gaps landed, each once. Nothing runs in the other modes.
#pragma once

#include "../../launcher/split_rounds.hpp"

#include <cstdint>

namespace opentony::kitdll {

// Entry k of a skater's trick stack as the gap counters take it (the Split Screen's Gap Hunt and GAP ATTACK): its name, whether it is a gap
[[nodiscard]] splitrounds::GapCounter::Entry gap_stack_entry(std::uint32_t skater, std::uint32_t k);

// Every input poll (options_each_poll), before the stats': the mode on or off for the run in play, its count, the gates' states, the HUD's number
void gap_attack_each_poll();

struct GapRun {
    int found = 0;
    std::int64_t points = 0;    // their own points, each gap once: the run's score
    int total = 0;              // the level's gaps
    std::int64_t time_ms = -1;  // the run's time at the last new gap
};
// the run ends (standalone_scores.cpp on_run_end): its last landing counted, then the count stands. False: the run is no Gap Attack
[[nodiscard]] bool gap_attack_end(GapRun& out);
// the points the run's tricks made, for the stats: the score word holds the gaps' own points. False: no Gap Attack in play, the score word is the points
[[nodiscard]] bool gap_attack_points(std::uint32_t& points);

}  // namespace opentony::kitdll
