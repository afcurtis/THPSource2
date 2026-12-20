// Arcade Mode's level lists (arcade_lists.hpp; plans ArcadeMode.md, A3): what each mode offers, where the cursor starts, RANDOM's pick.

#include "arcade_lists.hpp"

#include <cstdio>
#include <vector>

static int g_failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

namespace ar = opentony::runtime::arcade;

int main() {
    {   // Free Skate and Single Session: RANDOM, then all 13 levels in the game's order
        for (int mode : {ar::kFreeSkate, ar::kSingle}) {
            const std::vector<int> list = ar::level_list(mode);
            CHECK(list.size() == 14);
            CHECK(list.front() == ar::kRandom);
            for (int level = 0; level < 13; ++level) {
                CHECK(list[static_cast<std::size_t>(level) + 1] == level);
            }
        }
    }
    {   // Goals Speed Run: the five goal levels (Hangar, School II, NY City, Venice Beach, Philadelphia)
        const std::vector<int> list = ar::level_list(ar::kSpeedRun);
        CHECK((list == std::vector<int>{ar::kRandom, 0, 1, 3, 4, 6}));
    }
    {   // Competition (2026-12-18; reordered 2026-12-20, the three contests first): the ladder, easiest first, no RANDOM; without THPS1 THPS2's Warehouse, Skatepark Chicago and Downhill Jam stand in: 13 lines
        const std::vector<int> list = ar::level_list(ar::kCompetition);
        CHECK((list == std::vector<int>{2, 5, 7, 12, 0, 11, 1, 4, 10, 3, 6, 8, 9}));
        CHECK(ar::competition_step(2) == 0 && ar::competition_step(12) == 3 && ar::competition_step(14) == 3 && ar::competition_step(9) == ar::kCompetitionSteps - 1 && ar::competition_step(13) == -1);
        int last = 0;
        for (const ar::CompetitionStep& step : ar::kCompetitionLadder) {
            CHECK(step.top > last);   // harder at every step
            last = step.top;
            CHECK(step.stock == ar::contest_level(step.id));   // THPS2's three contests keep their own judging
        }
    }
    {   // the cursor: the mode's last level, else the level in play, else the first level; never RANDOM or the divider
        const std::vector<int> comp = ar::level_list(ar::kCompetition);
        CHECK(ar::start_line(comp, 7, 3) == 2);
        CHECK(ar::start_line(comp, -1, 3) == 9);
        CHECK(ar::start_line(ar::level_list(ar::kSpeedRun), -1, 2) == 1);   // Marseille has no speed run: the Hangar
        CHECK(ar::start_line(ar::level_list(ar::kFreeSkate), -1, 3) == 4);
    }
    {   // RANDOM picks a level of the list, never the divider
        const std::vector<int> comp = ar::level_list(ar::kCompetition);
        for (unsigned roll = 0; roll < 40; ++roll) {
            const int level = ar::random_level(comp, roll);
            CHECK(level >= 0 && level < 13);
        }
        for (unsigned roll = 0; roll < 20; ++roll) {
            CHECK(ar::speed_run_level(ar::random_level(ar::level_list(ar::kSpeedRun), roll)));
        }
    }
    {   // High Scores (A8): the boards are the list without RANDOM; the first shown is the mode's last level, else the level on screen, else the first
        CHECK((ar::board_levels(ar::kSpeedRun) == std::vector<int>{0, 1, 3, 4, 6}));
        CHECK(ar::board_levels(ar::kCompetition).front() == 2);
        CHECK(ar::board_levels(ar::kFreeSkate).size() == 13);
        CHECK(ar::board_start(ar::board_levels(ar::kSpeedRun), 4, 3) == 3);
        CHECK(ar::board_start(ar::board_levels(ar::kSpeedRun), -1, 3) == 2);
        CHECK(ar::board_start(ar::board_levels(ar::kSpeedRun), -1, 2) == 0);   // Marseille: no speed run board, the first
    }
    {   // THPS1's levels (plans thps1.md T3): one continuous list, THPS1's straight after THPS2's with no heading (ArcadeMode.md A10); Downhill Jam, Skatepark Chicago
        // and Warehouse only there
        const std::vector<int> free = ar::level_list(ar::kFreeSkate, true);
        CHECK(free.size() == 20 && free[0] == ar::kRandom && free[10] == 9 && free[11] == 14 && free.back() == 22);
        for (int mode = 0; mode < ar::kModes; ++mode) {
            for (int level : ar::level_list(mode, true)) {
                CHECK(level == ar::kRandom || level >= 0);   // no heading or divider anywhere
            }
        }
        CHECK(ar::level_list(ar::kSpeedRun, true) == (std::vector<int>{ar::kRandom, 0, 1, 3, 4, 6, 14, 15, 16, 18, 19, 21}));
        // competition: the ladder, THPS2's and THPS1's levels mixed, 19 lines
        CHECK(ar::level_list(ar::kCompetition, true) == (std::vector<int>{2, 5, 7, 14, 0, 17, 15, 1, 20, 22, 16, 4, 18, 19, 3, 21, 6, 8, 9}));
        CHECK(ar::level_list(ar::kSingle, false) == ar::level_list(ar::kSingle));   // the 32-bit build: no THPS1
        CHECK(ar::start_line(free, -1, 17) == 14 && ar::start_line(free, -1, 3) == 4);
        CHECK(ar::level_id(3, true) == 17 && ar::level_id(3, false) == 3 && ar::level_id(10, true) == 10);
        // the window: 13 of 22 lines, the cursor kept off its edges
        CHECK(ar::window_top(0, 0, 22, 13) == 0 && ar::window_top(5, 0, 22, 13) == 0 && ar::window_top(12, 0, 22, 13) == 1);
        CHECK(ar::window_top(21, 0, 22, 13) == 9 && ar::window_top(9, 9, 22, 13) == 8 && ar::window_top(16, 0, 22, 13) == 5 && ar::window_top(3, 0, 10, 13) == 0);
        const std::vector<int> boards = ar::board_levels(ar::kSpeedRun, true);
        CHECK((boards == std::vector<int>{0, 1, 3, 4, 6, 14, 15, 16, 18, 19, 21}));
    }
    {   // CAREER (A11): RANDOM, THPS2's goal levels in career order, then THPS1's
        CHECK((ar::level_list(ar::kCareer) == std::vector<int>{0, 1, 3, 4, 6}));
        CHECK((ar::level_list(ar::kCareer, true) == std::vector<int>{0, 1, 3, 4, 6, 14, 15, 16, 18, 19, 21}));
        CHECK(ar::kCareer == 4 && ar::kBoardModes == 4);
    }
    {   // a pick in place (retail's Retry) only for the level and mode in play, frozen, with the same Settings draw; the home's New York free skate (running) loads again
        CHECK(ar::retry_in_place(false, true, true));
        CHECK(!ar::retry_in_place(false, true, false));   // New York's free skate picked from the home: the shell trip and the loading screen
        CHECK(!ar::retry_in_place(true, true, true));
        CHECK(!ar::retry_in_place(false, false, true) && !ar::retry_in_place(false, false, false));
    }
    {   // the end menu's ways home: QUIT the Arcade menu (on CAREER), CHANGE LEVEL the run's mode's list on the level played, whatever the level in play (New York)
        CHECK(ar::home_landing(false, ar::kSpeedRun, 4).list_mode == -1);
        for (int mode = 0; mode < ar::kModes; ++mode) {
            for (bool thps1 : {false, true}) {
                const std::vector<int> list = ar::level_list(mode, thps1);
                for (int level : list) {
                    if (level < 0) {
                        continue;
                    }
                    const ar::HomeLanding to = ar::home_landing(true, mode, level);
                    CHECK(to.list_mode == mode && to.level == level);
                    const int line = ar::start_line(list, to.level, ar::kNewYork);
                    CHECK(list[static_cast<std::size_t>(line)] == level);
                }
            }
        }
        CHECK(ar::home_landing(true, -1, 3).list_mode == -1 && ar::home_landing(true, ar::kModes, 3).list_mode == -1);
    }
    if (g_failures == 0) {
        std::printf("arcade_lists_test: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
