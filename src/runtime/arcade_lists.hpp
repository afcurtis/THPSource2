// Arcade Mode's level lists (plans ArcadeMode.md, A3): what each mode offers, in the order its menu shows it. Host-side choices, no game state.
#pragma once

#include <iterator>
#include <vector>

namespace opentony::runtime::arcade {

enum Mode : int { kFreeSkate, kSingle, kSpeedRun, kCompetition, kCareer, kModes };   // as standalone_options.hpp QuickMode (CAREER: A11)
constexpr int kBoardModes = 4;   // High Scores' modes: the first four (a CAREER run's score is on the Single Session board)
constexpr int kRandom = -1;    // the RANDOM line: one of the list's levels
constexpr int kDivider = -2;   // a line that cannot be chosen: blank on the level pages (the room above the floating RANDOM and under the parks' RANDOM)
constexpr int kRandomPark = -3;   // the PARKS page's RANDOM PARK: one of the pre-made parks (THPS3+4.md L9)
constexpr int kLevels = 13;    // the game's levels 0..12 (no park editor level)
constexpr int kNewYork = 3;
// THPS1's nine levels (plans thps1.md): ids kThps1First + row (row 0..8 in THPS1's career order, the rows the THPS1 set plays them on), as the score file's
// board levels (scores.hpp kThps1First); THPS2's Downhill Jam (10), Skatepark Chicago (11) and Warehouse (12) are those files, listed once, in THPS1's page
constexpr int kThps1First = 14;
constexpr int kThps1Levels = 9;
// THPS3's nine and THPS4's eight (plans THPS3+4.md L5b: imported from the player's PSX discs): ids 23 + row and 32 + row, as Split Screen and the score file
constexpr int kThps3First = kThps1First + kThps1Levels;
constexpr int kThps3Levels = 9;
constexpr int kThps4First = kThps3First + kThps3Levels;
constexpr int kThps4Levels = 8;
enum Set : int { kThps2Set, kThps1Set, kThps3Set, kThps4Set };   // runtime/level_set.hpp's numbers
// The game's 50 pre-made parks (THPS3+4.md L9: PARK0..PARK49.PRK in ALL.PKR, names in CDPARKS.TXT): ids kParkFirst + index, played as the park editor's level 0xd
// (the host loads the file as retail's Pre-made parks menu does). Their runs keep their own boards in the score file, never shown by the launcher
constexpr int kParkFirst = 64;
constexpr int kParks = 50;
constexpr int kParkLevel = 0xd;
constexpr int kLeftOutPark = 9;   // PARK9 "Montana": a near-empty 30x30 lot (7 pieces), off the list and RANDOM PARK (the person, 2026-12-21)   // the game's row of a park
[[nodiscard]] constexpr bool park_level(int id) { return id >= kParkFirst && id < kParkFirst + kParks; }
[[nodiscard]] constexpr bool thps1_level(int id) { return id >= kThps1First && id < kThps1First + kThps1Levels; }
[[nodiscard]] constexpr int set_first(int set) { return set == kThps1Set ? kThps1First : set == kThps3Set ? kThps3First : set == kThps4Set ? kThps4First : 0; }
[[nodiscard]] constexpr int set_levels(int set) { return set == kThps1Set ? kThps1Levels : set == kThps3Set ? kThps3Levels : set == kThps4Set ? kThps4Levels : 0; }
[[nodiscard]] constexpr int set_of(int id) {
    return thps1_level(id)                                          ? kThps1Set
           : id >= kThps3First && id < kThps3First + kThps3Levels   ? kThps3Set
           : id >= kThps4First && id < kThps4First + kThps4Levels   ? kThps4Set
                                                                    : kThps2Set;
}
// THPS1's goal levels (Warehouse, School, Mall, Downtown, Downhill Jam, Streets) and its three contests (Skate Park, Burnside, Roswell), by row
[[nodiscard]] constexpr bool thps1_contest_row(int row) { return row == 3 || row == 6 || row == 8; }

// The goal levels, where a Goals Speed Run stays one (standalone_challenge.cpp speed_run_level)
[[nodiscard]] constexpr bool speed_run_level(int level) { return level == 0 || level == 1 || level == 3 || level == 4 || level == 6; }
// The three contest levels (Marseille, Skatestreet, The Bullring): the rest are OPEN contests judged by The Bullring's rules
[[nodiscard]] constexpr bool contest_level(int level) { return level == 2 || level == 5 || level == 7; }

// CAREER's two chains of goal levels (A11; kits/arcade_career.hpp keeps the same lists and what is open): THPS2's, then THPS1's
constexpr int kCareerThps2[] = {0, 1, 3, 4, 6};
constexpr int kCareerThps1[] = {kThps1First + 0, kThps1First + 1, kThps1First + 2, kThps1First + 4, kThps1First + 5, kThps1First + 7};
// and THPS3's (plans THPS3goals.md G4), on its own page: Foundry, Los Angeles, Suburbia, Airport, Canada
constexpr int kCareerThps3[] = {kThps3First + 0, kThps3First + 1, kThps3First + 3, kThps3First + 4, kThps3First + 6};
// CAREER's pages (ClassicCareer.md C3): each game's whole career order, its contests in place (SPEED RUN keeps the goal levels above)
constexpr int kCareerOrderThps2[] = {0, 1, 2, 3, 4, 5, 6, 7};
constexpr int kCareerOrderThps1[] = {kThps1First + 0, kThps1First + 1, kThps1First + 2, kThps1First + 3, kThps1First + 4,
                                     kThps1First + 5, kThps1First + 6, kThps1First + 7, kThps1First + 8};
constexpr int kCareerOrderThps3[] = {kThps3First + 0, kThps3First + 1, kThps3First + 2, kThps3First + 3,
                                     kThps3First + 4, kThps3First + 5, kThps3First + 6, kThps3First + 7};

// COMPETITION's ladder (the person, 2026-12-18): every level once, easiest first, each opened by any medal on the one before (kits/arcade_competition.hpp). `top` is
// the judges' first score threshold (Competition::judge_score's t_mid; the other two 75% and 50% of it): about what a counted heat needs for gold, 75% silver, 50%
// bronze; the person, 2026-12-20: harder for veterans, the stock contests first, then ~14% a step to 750000). THPS2's three contests (Marseille, Skatestreet, The Bullring) keep their own thresholds and deduction rule (`stock`), so a Classic Mode career contest
// and an Arcade one are judged alike and share their boards; they sit where their difficulty falls. THPS1's contests (Skate Park, Burnside, Roswell) are judged
// by the ladder (Classic Mode never plays them). Ids are the score file's (THPS1 14..22).
struct CompetitionStep {
    int id;
    int top;
    bool stock;
};
constexpr CompetitionStep kCompetitionLadder[] = {
    {2, 50000, true},                   // Marseille (50000/35000/20000)
    {5, 75000, true},                   // Skatestreet (75000/50000/25000)
    {7, 100000, true},                  // The Bullring (100000/70000/40000)
    {kThps1First + 0, 110000, false},   // Warehouse
    {0, 125000, false},                 // The Hangar
    {kThps1First + 3, 140000, false},   // Skatepark Chicago
    {kThps1First + 1, 160000, false},   // School
    {1, 185000, false},                 // School II
    {kThps1First + 6, 210000, false},   // Burnside
    {kThps1First + 8, 235000, false},   // Roswell
    {kThps1First + 2, 270000, false},   // Mall
    {4, 305000, false},                 // Venice Beach
    {kThps1First + 4, 350000, false},   // Downtown
    {kThps1First + 5, 395000, false},   // Downhill Jam
    {3, 450000, false},                 // NY City
    {kThps1First + 7, 510000, false},   // Streets
    {6, 580000, false},                 // Philadelphia
    {8, 660000, false},                 // Chopper Drop
    {9, 750000, false},                 // Skatepark Heaven
};
constexpr int kCompetitionSteps = static_cast<int>(std::size(kCompetitionLadder));
// Without THPS1's levels (the 32-bit build): THPS2's own files of three of them take their places (Warehouse 12, Skatepark Chicago 11, Downhill Jam 10); the others
// are left out. -1: none
[[nodiscard]] constexpr int thps2_stand_in(int id) {
    return id == kThps1First + 0 ? 12 : id == kThps1First + 3 ? 11 : id == kThps1First + 5 ? 10 : id >= kThps1First ? -1 : id;
}
// a list id as the ladder (and the progress file) knows it: THPS2's 10..12 are THPS1's levels
[[nodiscard]] constexpr int ladder_id(int id) { return id == 12 ? kThps1First + 0 : id == 11 ? kThps1First + 3 : id == 10 ? kThps1First + 5 : id; }
// the step of a level on the ladder (any list id), -1: not on it
[[nodiscard]] constexpr int competition_step(int id) {
    const int want = ladder_id(id);
    for (int k = 0; k < kCompetitionSteps; ++k) {
        if (kCompetitionLadder[k].id == want) {
            return k;
        }
    }
    return -1;
}
// COMPETITION's list: the ladder in order, no RANDOM (the person, 2026-12-18: played in order)
[[nodiscard]] inline std::vector<int> competition_list(bool thps1) {
    std::vector<int> out;
    for (const CompetitionStep& step : kCompetitionLadder) {
        const int id = thps1 ? step.id : thps2_stand_in(step.id);
        if (id >= 0) {
            out.push_back(id);
        }
    }
    return out;
}

// RANDOM first (not CAREER's or COMPETITION's), then the mode's levels
[[nodiscard]] inline std::vector<int> level_list(int mode) {
    if (mode == kCareer) {   // no RANDOM: the career is played in order (the person, 2026-12-12)
        return {std::begin(kCareerThps2), std::end(kCareerThps2)};
    }
    if (mode == kCompetition) {
        return competition_list(false);
    }
    std::vector<int> out{kRandom};
    for (int level = 0; level < kLevels; ++level) {
        if (mode != kSpeedRun || speed_run_level(level)) {
            out.push_back(level);
        }
    }
    return out;
}

// The list with THPS1's levels on: RANDOM, THPS2's levels for the mode (without Downhill Jam, Skatepark Chicago and Warehouse: THPS1's), then THPS1's levels for the
// mode, one continuous list with no heading (the person, 2026-12-12, ArcadeMode.md A10): speed runs its six goal levels; COMPETITION and CAREER are their own
// lists (the ladder, the chains). Longer than the menu's 15 lines: the front end shows a window of it that scrolls (front_update_late.cpp). Without THPS1 (the
// 32-bit build) the old list.
[[nodiscard]] inline std::vector<int> level_list(int mode, bool thps1) {
    if (!thps1) {
        return level_list(mode);
    }
    if (mode == kCareer) {
        std::vector<int> out = level_list(mode);
        out.insert(out.end(), std::begin(kCareerThps1), std::end(kCareerThps1));
        return out;
    }
    if (mode == kCompetition) {
        return competition_list(true);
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

// The id of the level in play: its row, or the set's id when THPS1's, THPS3's or THPS4's set is in (its rows)
[[nodiscard]] constexpr int level_id(int row, int set) { return set != kThps2Set && row >= 0 && row < set_levels(set) ? set_first(set) + row : row; }

// FREE SKATE's and SINGLE SESSION's lists with THPS1's levels on (the person, 2026-12-21: THPS3+4.md L5b, L9): five pages, left and right round them, a title
// naming each: THPS1's nine, THPS2's levels (less Downhill Jam, Skatepark Chicago and Warehouse: THPS1's), THPS3's nine, THPS4's eight, then the pre-made PARKS.
// The four level pages have no RANDOM at the top: one RANDOM sits below the list at the same line on all four (kPageRandomLine, under THPS2's tenth level; the
// shorter pages fill the room with blank lines the cursor passes over) and picks from every level of the four games the player has (never a park). PARKS has
// its own RANDOM PARK at the top, a blank line under it, then the 50 parks, scrolled. THPS3's and THPS4's pages are greyed until the player imports that disc.
constexpr int kPages = 5;
constexpr int kParksPage = 4;
constexpr const char* kPageTitles[kPages] = {"THPS1 LEVELS", "THPS2 LEVELS", "THPS3 LEVELS", "THPS4 LEVELS", "PARKS"};
constexpr int kPageSets[kPages] = {kThps1Set, kThps2Set, kThps3Set, kThps4Set, kThps2Set};
constexpr int kPageRandomLine = 10;   // the levels' RANDOM: the eleventh line of every level page
// CAREER has the first four (the person, 2026-12-21: THPS3goals.md G4; THPS4's: THPS4career.md F6): each its game's levels in order, no RANDOM. SPEED RUN the
// first three (G5): its goal levels are the chains' levels
constexpr int kCareerPages = 4;
constexpr int kSpeedRunPages = 3;
[[nodiscard]] constexpr bool chain_pages(int mode) { return mode == kCareer || mode == kSpeedRun; }
[[nodiscard]] constexpr bool paged(int mode, bool thps1) { return thps1 && (mode == kFreeSkate || mode == kSingle || chain_pages(mode)); }
[[nodiscard]] constexpr int page_count(int mode) { return mode == kCareer ? kCareerPages : mode == kSpeedRun ? kSpeedRunPages : kPages; }
// the page a level is on (THPS2's 10..12 are THPS1's levels; a park PARKS); THPS2's for anything else
[[nodiscard]] constexpr int page_of(int id) {
    if (park_level(id)) {
        return kParksPage;
    }
    const int set = set_of(ladder_id(id));
    return set == kThps1Set ? 0 : set == kThps3Set ? 2 : set == kThps4Set ? 3 : 1;
}
// a page's levels in order (no RANDOM)
[[nodiscard]] inline std::vector<int> page_levels(int page) {
    std::vector<int> out;
    if (page == kParksPage) {
        for (int k = 0; k < kParks; ++k) {
            if (k != kLeftOutPark) {
                out.push_back(kParkFirst + k);
            }
        }
        return out;
    }
    if (page == 1) {
        for (int level = 0; level < 10; ++level) {
            out.push_back(level);
        }
        return out;
    }
    const int set = kPageSets[page >= 0 && page < kPages ? page : 1];
    for (int row = 0; row < set_levels(set); ++row) {
        out.push_back(set_first(set) + row);
    }
    return out;
}
// SPEED RUN's page: its game's goal levels; CAREER's (`contests`, C3): its game's whole career order
[[nodiscard]] inline std::vector<int> career_page(int page, bool contests = false) {
    if (page == 3) {   // THPS4's, in the disc's order (its contests are goals inside its levels)
        std::vector<int> out;
        for (int row = 0; contests && row < kThps4Levels; ++row) {
            out.push_back(kThps4First + row);
        }
        return out;
    }
    if (page == 0) {
        return contests ? std::vector<int>(std::begin(kCareerOrderThps1), std::end(kCareerOrderThps1)) : std::vector<int>(std::begin(kCareerThps1), std::end(kCareerThps1));
    }
    if (page == 2) {
        return contests ? std::vector<int>(std::begin(kCareerOrderThps3), std::end(kCareerOrderThps3)) : std::vector<int>(std::begin(kCareerThps3), std::end(kCareerThps3));
    }
    return contests ? std::vector<int>(std::begin(kCareerOrderThps2), std::end(kCareerOrderThps2)) : std::vector<int>(std::begin(kCareerThps2), std::end(kCareerThps2));
}
// a chain mode's page: CAREER's with its contests, SPEED RUN's without
[[nodiscard]] inline std::vector<int> chain_page(int mode, int page) { return career_page(page, mode == kCareer); }
// The page CAREER opens on: the level last played in it (`last`, -1 none) while open, else the first of THPS2's, THPS1's, THPS3's and THPS4's with a level open and not
// complete, else THPS2's. `state` as host_options().arcade_career_state: 0 locked, 1 open, 2 complete
template <typename State>
[[nodiscard]] int career_start_page(int last, State state) {
    if (last >= 0 && state(last) != 0) {
        return page_of(last);
    }
    for (const int page : {1, 0, 2, 3}) {
        for (const int level : career_page(page, true)) {
            if (state(level) == 1) {
                return page;
            }
        }
    }
    return 1;
}
[[nodiscard]] inline std::vector<int> page_list(int page) {
    std::vector<int> out = page_levels(page);
    if (page == kParksPage) {
        out.insert(out.begin(), {kRandomPark, kDivider});
        return out;
    }
    while (static_cast<int>(out.size()) < kPageRandomLine) {
        out.push_back(kDivider);
    }
    out.push_back(kRandom);
    return out;
}
// the levels' RANDOM's pool: every level of the four games' pages the player has (`imported`: bit 1 << set; THPS1's and THPS2's always), never a park
[[nodiscard]] inline std::vector<int> random_pool(unsigned imported) {
    std::vector<int> out;
    for (int page = 0; page < kParksPage; ++page) {
        const int set = kPageSets[page];
        if (set < kThps3Set || (imported & (1u << set)) != 0) {
            const std::vector<int> levels = page_levels(page);
            out.insert(out.end(), levels.begin(), levels.end());
        }
    }
    return out;
}
// the next page left (-1) or right (1), round the mode's
[[nodiscard]] constexpr int page_step(int page, int step, int pages = kPages) { return ((page + step) % pages + pages) % pages; }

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

// High Scores (A8): a mode's boards are its levels in its list's order, without RANDOM (THPS2's, then THPS1's), then for FREE SKATE and SINGLE SESSION THPS3's and
// THPS4's when imported (`imported`: bit 1 << set)
[[nodiscard]] inline std::vector<int> board_levels(int mode, bool thps1 = false, unsigned imported = 0) {
    std::vector<int> out;
    for (int level : level_list(mode, thps1)) {
        if (level >= 0) {
            out.push_back(level);
        }
    }
    if (mode == kSpeedRun && paged(mode, thps1) && (imported & (1u << kThps3Set)) != 0) {
        out.insert(out.end(), std::begin(kCareerThps3), std::end(kCareerThps3));   // THPS3's goal levels (G5)
    } else if (!chain_pages(mode) && paged(mode, thps1)) {
        for (const int set : {kThps3Set, kThps4Set}) {
            for (int row = 0; (imported & (1u << set)) != 0 && row < set_levels(set); ++row) {
                out.push_back(set_first(set) + row);
            }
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
