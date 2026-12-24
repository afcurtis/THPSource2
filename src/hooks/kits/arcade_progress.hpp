// Arcade Mode's PROGRESS (the person, 2026-12-23: how far is this skater in each game?): one page a skater, a row a game with its CAREER's goals and contest
// golds and the gaps landed on all its levels, then COMPLETE n%. Portable, no game memory: standalone_challenge.cpp hands it each skater's progress (arcade_career.hpp, arcade_career4.hpp); the front
// end draws the lines (host_options.hpp arcade_skater_lines). opentony_arcade_progress_test drives it.
#pragma once

#include "arcade_career.hpp"
#include "arcade_results.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace opentony::kitdll::arcade_progress {

namespace ac = arcade_career;
namespace ar = arcade_results;

struct Game {
    const char* name = "";
    int goals = 0, goals_of = 0;
    int gold = 0, gold_of = 0;
    bool gold_in_goals = false;   // THPS4: a contest's gold is one of the goals, so it is no item of its own in the share
    int gaps = 0, gaps_of = 0;    // stats.hpp game_gaps (the host's: no career file has them)
};

// THPS1 (with_thps1), THPS2 and THPS3 (its import in); `career` null: a skater with none
[[nodiscard]] inline std::vector<Game> games(const ac::Progress* career, bool with_thps1) {
    static constexpr const char* kNames[] = {"", "THPS1", "THPS2", "THPS3"};
    static const ac::Progress kNone;
    const ac::Progress& p = career != nullptr ? *career : kNone;
    std::vector<Game> out;
    for (int game = 1; game <= 3; ++game) {
        const std::vector<int> levels = ac::order(game);
        if (levels.empty() || (game == 1 && !with_thps1)) {
            continue;
        }
        Game g{kNames[game]};
        for (const int id : levels) {
            g.goals += p.got(id);
            g.goals_of += ac::total(id);
            g.gold += p.medal(id) == ac::kGold ? 1 : 0;
            g.gold_of += ac::contest(id) ? 1 : 0;
        }
        out.push_back(g);
    }
    return out;
}

// goals, golds and gaps got of them all, rounded down, as a skater's Completion in the launcher (stats.hpp skater_career, game_gaps, percent_of)
[[nodiscard]] inline int percent(const std::vector<Game>& games) {
    int got = 0, of = 0;
    for (const Game& g : games) {
        got += g.goals + g.gaps + (g.gold_in_goals ? 0 : g.gold);
        of += g.goals_of + g.gaps_of + (g.gold_in_goals ? 0 : g.gold_of);
    }
    return of > 0 ? got * 100 / of : 0;
}

// the page: the arrows with the skater's name (the skater `index` of `count`), the three headings, a row a game, COMPLETE
[[nodiscard]] inline std::vector<ar::Text> page_lines(const std::string& name, const std::vector<Game>& games, int index, int count, bool extended_font_characters) {
    constexpr std::int32_t kName = 0x40, kGoals = 0x100, kGold = 0x150, kGaps = 0x1c0, kHeadings = 0x64, kRows = 0x78, kRowHeight = 0x14;
    std::vector<ar::Text> out;
    ar::board_header(out, "PROGRESS", ac::upper(name), extended_font_characters);
    out.push_back(ar::text(ac::count_text(index + 1, count, extended_font_characters), 0x100, 0x4c, 0x98, 0x7a, 0x7a, 0x7a));
    out.push_back(ar::text("GOALS", kGoals, kHeadings, 0x98, 0x9a, 0x9a, 0x9a, 2));
    out.push_back(ar::text("GOLD", kGold, kHeadings, 0x98, 0x9a, 0x9a, 0x9a, 2));
    out.push_back(ar::text("GAPS", kGaps, kHeadings, 0x98, 0x9a, 0x9a, 0x9a, 2));
    std::int32_t y = kRows;
    const auto figure = [&](std::int32_t x, int got, int of) {   // yellow once there is one, grey at none
        const bool any = got > 0;
        out.push_back(ar::text(ac::count_text(got, of, extended_font_characters), x, y, 0xc0, any ? 0xb6 : 0x7a, any ? 0x84 : 0x7a, any ? 0x24 : 0x7a, 2));
    };
    for (const Game& g : games) {
        out.push_back(ar::text(g.name, kName, y, 0xc0, 0xe0, 0xe0, 0xe0, 1));
        figure(kGoals, g.goals, g.goals_of);
        figure(kGold, g.gold, g.gold_of);
        figure(kGaps, g.gaps, g.gaps_of);
        y += kRowHeight;
    }
    const int share = percent(games);
    out.push_back(ar::text("COMPLETE " + std::to_string(share) + "%", 0x100, 0xd0, 0xe0, 0xb6, 0x84, 0x24, 0, share == 100));
    return out;
}

}  // namespace opentony::kitdll::arcade_progress
