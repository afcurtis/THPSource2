// Arcade Mode's level lists (plans ArcadeMode.md, A3): what each mode offers, in the order its menu shows it. Host-side choices, no game state.
#pragma once

#include <vector>

namespace opentony::runtime::arcade {

enum Mode : int { kFreeSkate, kSingle, kSpeedRun, kCompetition, kModes };   // as standalone_options.hpp QuickMode
constexpr int kRandom = -1;    // the RANDOM line: one of the list's levels
constexpr int kDivider = -2;   // a line that cannot be chosen (no list has one since A3b)
constexpr int kLevels = 13;    // the game's levels 0..12 (no park editor level)
constexpr int kNewYork = 3;

// The goal levels, where a Goals Speed Run stays one (standalone_challenge.cpp speed_run_level)
[[nodiscard]] constexpr bool speed_run_level(int level) { return level == 0 || level == 1 || level == 3 || level == 4 || level == 6; }
// The three contest levels (Marseille, Skatestreet, The Bullring): the rest are OPEN contests judged by The Bullring's rules
[[nodiscard]] constexpr bool contest_level(int level) { return level == 2 || level == 5 || level == 7; }

// RANDOM first, then the mode's levels; the Competition list has its three contests, then the other ten (judged by The Bullring's rules), named
// like the rest with no OPEN heading (the person, A3 play): 14 lines of CMenu's 15
[[nodiscard]] inline std::vector<int> level_list(int mode) {
    std::vector<int> out{kRandom};
    if (mode == kCompetition) {
        for (int level = 0; level < kLevels; ++level) {
            if (contest_level(level)) {
                out.push_back(level);
            }
        }
        for (int level = 0; level < kLevels; ++level) {
            if (!contest_level(level)) {
                out.push_back(level);
            }
        }
        return out;
    }
    for (int level = 0; level < kLevels; ++level) {
        if (mode != kSpeedRun || speed_run_level(level)) {
            out.push_back(level);
        }
    }
    return out;
}

// The line the cursor starts on: the level last played in this mode, else the level in play, else the first level (never RANDOM or the divider)
[[nodiscard]] inline int start_line(const std::vector<int>& list, int last, int current) {
    for (int want : {last, current}) {
        for (int line = 0; line < static_cast<int>(list.size()); ++line) {
            if (want >= 0 && list[static_cast<std::size_t>(line)] == want) {
                return line;
            }
        }
    }
    return list.size() > 1 ? 1 : 0;
}

// RANDOM's pick: the levels of the list, `roll` any number (the caller's random draw)
[[nodiscard]] inline int random_level(const std::vector<int>& list, unsigned roll) {
    std::vector<int> levels;
    for (int level : list) {
        if (level >= 0) {
            levels.push_back(level);
        }
    }
    return levels.empty() ? kNewYork : levels[roll % levels.size()];
}

// High Scores (A8): a mode's boards are its levels in its list's order, without RANDOM
[[nodiscard]] inline std::vector<int> board_levels(int mode) {
    std::vector<int> out;
    for (int level : level_list(mode)) {
        if (level >= 0) {
            out.push_back(level);
        }
    }
    return out;
}

// The board shown first: the level last played in the mode, else the level on screen, else the list's first
[[nodiscard]] inline int board_start(const std::vector<int>& boards, int last, int current) {
    for (int want : {last, current}) {
        for (int k = 0; k < static_cast<int>(boards.size()); ++k) {
            if (want >= 0 && boards[static_cast<std::size_t>(k)] == want) {
                return k;
            }
        }
    }
    return 0;
}

}  // namespace opentony::runtime::arcade
