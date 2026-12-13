// Arcade Mode's level lists (plans ArcadeMode.md, A3): what each mode offers, in the order its menu shows it. Host-side choices, no game state.
#pragma once

#include <iterator>
#include <vector>

namespace opentony::runtime::arcade {

enum Mode : int { kFreeSkate, kSingle, kSpeedRun, kCompetition, kCareer, kModes };   // as standalone_options.hpp QuickMode (CAREER: A11)
constexpr int kBoardModes = 4;   // High Scores' modes: the first four (a CAREER run's score is on the Single Session board)
constexpr int kRandom = -1;    // the RANDOM line: one of the list's levels
constexpr int kDivider = -2;   // a line that cannot be chosen (no list has one since A3b)
constexpr int kLevels = 13;    // the game's levels 0..12 (no park editor level)
constexpr int kNewYork = 3;
// THPS1's nine levels (plans thps1.md): ids kThps1First + row (row 0..8 in THPS1's career order, the rows the THPS1 set plays them on), as the score file's
// board levels (scores.hpp kThps1First); THPS2's Downhill Jam (10), Chicago Skate Park (11, THPS1 Skate Park) and Warehouse (12) are those files, listed once, in THPS1's page
constexpr int kThps1First = 14;
constexpr int kThps1Levels = 9;
enum Set : int { kThps2Set, kThps1Set };
[[nodiscard]] constexpr bool thps1_level(int id) { return id >= kThps1First && id < kThps1First + kThps1Levels; }
[[nodiscard]] constexpr int set_of(int id) { return thps1_level(id) ? kThps1Set : kThps2Set; }
// THPS1's goal levels (Warehouse, School, Mall, Downtown, Downhill Jam, Streets) and its three contests (Skate Park, Burnside, Roswell), by row
[[nodiscard]] constexpr bool thps1_contest_row(int row) { return row == 3 || row == 6 || row == 8; }

// The goal levels, where a Goals Speed Run stays one (standalone_challenge.cpp speed_run_level)
[[nodiscard]] constexpr bool speed_run_level(int level) { return level == 0 || level == 1 || level == 3 || level == 4 || level == 6; }
// The three contest levels (Marseille, Skatestreet, The Bullring): the rest are OPEN contests judged by The Bullring's rules
[[nodiscard]] constexpr bool contest_level(int level) { return level == 2 || level == 5 || level == 7; }

// CAREER's two chains of goal levels (A11; kits/arcade_career.hpp keeps the same lists and what is open): THPS2's, then THPS1's
constexpr int kCareerThps2[] = {0, 1, 3, 4, 6};
constexpr int kCareerThps1[] = {kThps1First + 0, kThps1First + 1, kThps1First + 2, kThps1First + 4, kThps1First + 5, kThps1First + 7};

// RANDOM first (not CAREER's), then the mode's levels; the Competition list has its three contests, then the other ten (judged by The Bullring's rules), named
// like the rest with no OPEN heading (the person, A3 play): 14 lines of CMenu's 15
[[nodiscard]] inline std::vector<int> level_list(int mode) {
    if (mode == kCareer) {   // no RANDOM: the career is played in order (the person, 2026-12-12)
        return {std::begin(kCareerThps2), std::end(kCareerThps2)};
    }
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

// The list with THPS1's levels on: RANDOM, THPS2's levels for the mode (without Downhill Jam, Chicago Skate Park and Warehouse: THPS1's), then THPS1's levels for the
// mode, one continuous list with no heading (the person, 2026-12-12, ArcadeMode.md A10): speed runs its six goal levels; competitions its three contests (their
// own thresholds), then its other six (judged by Roswell's: standalone_challenge.cpp). Longer than the menu's 15 lines: the front end shows a window of it that
// scrolls (front_update_late.cpp). Without THPS1 (the 32-bit build) the old list.
[[nodiscard]] inline std::vector<int> level_list(int mode, bool thps1) {
    if (!thps1) {
        return level_list(mode);
    }
    if (mode == kCareer) {
        std::vector<int> out = level_list(mode);
        out.insert(out.end(), std::begin(kCareerThps1), std::end(kCareerThps1));
        return out;
    }
    std::vector<int> out;
    for (int level : level_list(mode)) {
        if (level != 10 && level != 11 && level != 12) {
            out.push_back(level);
        }
    }
    for (int pass = 0; pass < 2; ++pass) {   // a competition's contests first, then its other levels; every other mode one pass in row order
        for (int row = 0; row < kThps1Levels; ++row) {
            const bool contest = thps1_contest_row(row);
            if (mode == kCompetition ? contest == (pass == 0) : pass == 0 && (mode != kSpeedRun || !contest)) {
                out.push_back(kThps1First + row);
            }
        }
    }
    return out;
}

// The first line of a window of `visible` lines that shows `line` away from the window's edges where the list allows
[[nodiscard]] constexpr int window_top(int line, int top, int count, int visible) {
    if (count <= visible) {
        return 0;
    }
    if (line <= top) {
        top = line - 1;
    } else if (line >= top + visible - 1) {
        top = line - visible + 2;
    }
    return top < 0 ? 0 : top > count - visible ? count - visible : top;
}

// The id of the level in play: its row, or THPS1's id when the THPS1 set is in (rows 0..8)
[[nodiscard]] constexpr int level_id(int row, bool thps1_set) { return thps1_set && row >= 0 && row < kThps1Levels ? kThps1First + row : row; }

// The line the cursor starts on: the level last played in this mode, else the level in play, else the first level (never RANDOM or the divider)
[[nodiscard]] inline int start_line(const std::vector<int>& list, int last, int current) {
    for (int want : {last, current}) {
        for (int line = 0; line < static_cast<int>(list.size()); ++line) {
            if (want >= 0 && list[static_cast<std::size_t>(line)] == want) {
                return line;
            }
        }
    }
    for (int line = 0; line < static_cast<int>(list.size()); ++line) {
        if (list[static_cast<std::size_t>(line)] >= 0) {
            return line;
        }
    }
    return 0;
}

// A level list's pick in place, with no load: only the level and mode in play, frozen (after a run, from the pause menu), when the pick's Settings draw did not
// change (retail's Retry). The level running under the home menu (New York's free skate) loads again through the shell and the loading screen, as every other
// pick does (the person, 2026-12-13: playing on from the menu kept its camera)
[[nodiscard]] constexpr bool retry_in_place(bool settings_changed, bool same_level_and_mode, bool level_frozen) {
    return !settings_changed && same_level_and_mode && level_frozen;
}

// The end-of-run menu's ways home (2026-12-13, the person): QUIT opens the Arcade menu on its first line (CAREER), so a quick second press does not reach QUIT
// GAME; CHANGE LEVEL opens the run's mode's level list on the level just played (its Back: the Arcade menu on that mode's line). `list_mode` -1: the menu
struct HomeLanding {
    int list_mode = -1;
    int level = -1;
};
[[nodiscard]] constexpr HomeLanding home_landing(bool change_level, int run_mode, int run_level) {
    if (!change_level || run_mode < 0 || run_mode >= kModes) {
        return {};
    }
    return {run_mode, run_level};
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

// High Scores (A8): a mode's boards are its levels in its list's order, without RANDOM (THPS2's, then THPS1's)
[[nodiscard]] inline std::vector<int> board_levels(int mode, bool thps1 = false) {
    std::vector<int> out;
    for (int level : level_list(mode, thps1)) {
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
