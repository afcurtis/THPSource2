#include <algorithm>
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
        CHECK(ar::level_id(3, ar::kThps3Set) == 26 && ar::level_id(7, ar::kThps4Set) == 39 && ar::level_id(8, ar::kThps4Set) == 8);
        // FREE SKATE's and SINGLE SESSION's pages (THPS3+4.md L5b, L9): THPS1 | THPS2 | THPS3 | THPS4 | PARKS; the levels' RANDOM on line 10 of every level page
        CHECK(ar::paged(ar::kFreeSkate, true) && ar::paged(ar::kSingle, true) && !ar::paged(ar::kSpeedRun, false) && !ar::paged(ar::kSingle, false));
        const int D = ar::kDivider;
        const int R = ar::kRandom;
        CHECK((ar::page_list(1) == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, R}));
        CHECK((ar::page_list(0) == std::vector<int>{14, 15, 16, 17, 18, 19, 20, 21, 22, D, R}));
        CHECK((ar::page_list(3) == std::vector<int>{32, 33, 34, 35, 36, 37, 38, 39, D, D, R}));
        CHECK(ar::page_list(2).size() == 11 && ar::page_list(2)[0] == 23 && ar::page_list(2)[ar::kPageRandomLine] == R);
        const std::vector<int> parks = ar::page_list(ar::kParksPage);
        CHECK(parks.size() == 51 && std::find(parks.begin(), parks.end(), ar::kParkFirst + 9) == parks.end() && parks[0] == ar::kRandomPark && parks[1] == D && parks[2] == ar::kParkFirst && parks.back() == ar::kParkFirst + 49);
        CHECK(ar::page_of(3) == 1 && ar::page_of(12) == 0 && ar::page_of(20) == 0 && ar::page_of(23) == 2 && ar::page_of(39) == 3 && ar::page_of(-1) == 1);
        CHECK(ar::page_of(ar::kParkFirst) == ar::kParksPage && ar::page_of(ar::kParkFirst + 49) == ar::kParksPage && ar::page_of(ar::kParkFirst + 50) == 1);
        CHECK(ar::page_step(0, -1) == ar::kParksPage && ar::page_step(ar::kParksPage, 1) == 0 && ar::page_step(1, 1) == 2);
        CHECK(ar::set_of(ar::kParkFirst + 3) == ar::kThps2Set && ar::park_level(ar::kParkFirst) && !ar::park_level(ar::kParkFirst - 1) && !ar::park_level(13));
        // the levels' RANDOM: THPS1's and THPS2's 19 levels, the imported games' added, never a park
        CHECK(ar::random_pool(0).size() == 19 && ar::random_pool(1u << ar::kThps3Set).size() == 28 && ar::random_pool(0xc).size() == 36);
        for (int level : ar::random_pool(0xc)) {
            CHECK(level >= 0 && !ar::park_level(level));
        }
        CHECK(ar::set_of(31) == ar::kThps3Set && ar::set_of(32) == ar::kThps4Set && ar::set_of(40) == ar::kThps2Set && ar::set_first(ar::kThps4Set) == 32);
        CHECK(ar::board_levels(ar::kSingle, true, 1u << ar::kThps4Set).back() == 39 && ar::board_levels(ar::kSingle, true).back() == 22);
        // SPEED RUN's pages (THPS3goals.md G5): CAREER's three; its boards add THPS3's five goal levels when imported, never THPS4's
        CHECK(ar::paged(ar::kSpeedRun, true) && ar::page_count(ar::kSpeedRun) == 3 && ar::chain_pages(ar::kSpeedRun) && !ar::chain_pages(ar::kSingle));
        CHECK(ar::board_levels(ar::kSpeedRun, true, 1u << ar::kThps4Set) == ar::board_levels(ar::kSpeedRun, true));
        CHECK((ar::board_levels(ar::kSpeedRun, true, 0xc) == std::vector<int>{0, 1, 3, 4, 6, 14, 15, 16, 18, 19, 21, 23, 24, 26, 27, 29}));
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
        // its pages (THPS3goals.md G4): THPS1 | THPS2 | THPS3 | THPS4 (THPS4career.md F6), no PARKS, no RANDOM
        CHECK(ar::paged(ar::kCareer, true) && !ar::paged(ar::kCareer, false) && ar::page_count(ar::kCareer) == 4 && ar::page_count(ar::kSingle) == ar::kPages);
        CHECK((ar::career_page(0) == std::vector<int>{14, 15, 16, 18, 19, 21}) && (ar::career_page(1) == std::vector<int>{0, 1, 3, 4, 6}));
        CHECK((ar::career_page(2) == std::vector<int>{23, 24, 26, 27, 29}));
        CHECK((ar::career_page(1, true) == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7}) && ar::career_page(0, true).size() == 9 && ar::career_page(2, true).size() == 8);
        CHECK((ar::chain_page(ar::kCareer, 2) == std::vector<int>{23, 24, 25, 26, 27, 28, 29, 30}) && (ar::chain_page(ar::kSpeedRun, 1) == std::vector<int>{0, 1, 3, 4, 6}));
        CHECK((ar::chain_page(ar::kCareer, 3) == std::vector<int>{32, 33, 34, 35, 36, 37, 38, 39}));
        CHECK(ar::page_step(0, -1, 4) == 3 && ar::page_step(3, 1, 4) == 0 && ar::page_step(0, -1, 3) == 2);
        CHECK(ar::career_start_page(33, [](int level) { return level == 33 ? 1 : 0; }) == 3 && ar::career_start_page(-1, [](int level) { return level < 32 ? 2 : level == 32 ? 1 : 0; }) == 3);
        CHECK(ar::board_levels(ar::kCareer, true, 0xc) == ar::level_list(ar::kCareer, true));
        // the page it opens on
        const auto fresh = [](int level) { return level == 0 || level == 23 ? 1 : 0; };
        CHECK(ar::career_start_page(-1, fresh) == 1 && ar::career_start_page(23, fresh) == 2 && ar::career_start_page(24, fresh) == 1);
        CHECK(ar::career_start_page(-1, [](int level) { return level < 14 ? 2 : level == 14 || level == 23 ? 1 : 0; }) == 0);
        CHECK(ar::career_start_page(-1, [](int level) { return level < 23 ? 2 : 1; }) == 2 && ar::career_start_page(-1, [](int) { return 2; }) == 1);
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
