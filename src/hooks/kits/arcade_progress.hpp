// Arcade Mode's PROGRESS (the person, 2026-12-20; HIGH SCORES before): a submenu of LEVELS (arcade_results.hpp summary_view) and SKATERS, a page per skater with
// what CAREER holds for that skater, its contests' medals and purses apart (ClassicCareer.md C4), and the line under the submenu for each. Portable, no game memory: standalone_challenge.cpp hands
// it each skater's progress (arcade_career.hpp); the front end draws the lines (host_options.hpp arcade_skater_lines,
// arcade_progress_preview). opentony_arcade_progress_test drives it.
#pragma once

#include "arcade_career.hpp"
#include "arcade_results.hpp"

#include <string>
#include <vector>

namespace opentony::kitdll::arcade_progress {

namespace ac = arcade_career;
namespace ar = arcade_results;

// one skater's figures
struct Totals {
    int goals = 0, goals_of = 0;     // CAREER's goals got, of every career level's
    int levels = 0, levels_of = 0;   // career levels complete, of how many
    int career_cash = 0, career_max = 0;   // the goals' and pickups'
    int gold = 0, silver = 0, bronze = 0, contests = 0;   // the contests' best medals, of how many contests
    int contest_cash = 0, contest_max = 0; // their purses (in CAREER's own cash: apart here, the two add up to it)
    bool thps4 = false;              // THPS4's career is in (its goals and levels are in the figures above; THPS4career.md F6): its own line of the skater's page
    int thps4_goals = 0, thps4_goals_of = 0, thps4_medals = 0, thps4_points = 0;
    [[nodiscard]] int cash() const { return career_cash + contest_cash; }
    [[nodiscard]] bool any() const { return goals > 0 || career_cash > 0 || gold + silver + bronze > 0; }
    Totals& operator+=(const Totals& o) {
        goals += o.goals, goals_of += o.goals_of, levels += o.levels, levels_of += o.levels_of, career_cash += o.career_cash, career_max += o.career_max;
        gold += o.gold, silver += o.silver, bronze += o.bronze, contests += o.contests, contest_cash += o.contest_cash, contest_max += o.contest_max;
        return *this;
    }
};

// every skater's figures added up (the ALL line)
[[nodiscard]] inline Totals sum(const std::vector<Totals>& all) {
    Totals out;
    for (const Totals& t : all) {
        out += t;
    }
    return out;
}

// a skater's totals: `career` null when the skater has none; THPS1's levels count only with_thps1
[[nodiscard]] inline Totals totals(const ac::Progress* career, bool with_thps1) {
    Totals t;
    for (int id : ac::levels(with_thps1)) {
        t.goals_of += ac::total(id);
        ++t.levels_of;
        if (career != nullptr) {
            t.goals += career->got(id);
            t.levels += career->complete(id) ? 1 : 0;
        }
    }
    for (int id : ac::contests(with_thps1)) {
        const int medal = career != nullptr ? career->medal(id) : ac::kNone;
        ++t.contests;
        t.gold += medal == ac::kGold ? 1 : 0;
        t.silver += medal == ac::kSilver ? 1 : 0;
        t.bronze += medal == ac::kBronze ? 1 : 0;
        t.contest_cash += ac::purse_paid(id, medal);
        t.contest_max += ac::purse_paid(id, ac::kGold);
    }
    t.career_max = ac::max_cash(with_thps1) - t.contest_max;
    t.career_cash = (career != nullptr ? career->cash_total(with_thps1) : 0) - t.contest_cash;
    return t;
}

// "6 OF 10", or "6/10" with the font's slash
[[nodiscard]] inline std::string of(const std::string& a, const std::string& b, bool extended_font_characters) {
    return a + (extended_font_characters ? "/" : " OF ") + b;
}

// golds and goals: "GOLD 3 OF 9   GOALS 24 OF 136"
[[nodiscard]] inline std::string gold_goals(const Totals& t, bool extended_font_characters) {
    return "GOLD " + of(std::to_string(t.gold), std::to_string(t.contests), extended_font_characters) + "   GOALS " +
           of(std::to_string(t.goals), std::to_string(t.goals_of), extended_font_characters);
}

// the two lines under the submenu's LEVELS (the person, 2026-12-20: the skater's and every skater's): "TONY HAWK  GOLD 1 OF 9   GOALS 6 OF 136\nALL  GOLD .."
// (`all`: every paged skater's totals; the ALL golds are of the contests times the skaters)
[[nodiscard]] inline std::string levels_preview(const std::string& name, const Totals& t, const std::vector<Totals>& all, bool extended_font_characters) {
    return ac::upper(name) + "  " + gold_goals(t, extended_font_characters) + "\nALL  " +
           gold_goals(sum(all), extended_font_characters);
}

// the two lines under SKATERS (the person, 2026-12-20): the skater's cash of its most, then every paged skater's and how many have all of theirs:
// "TONY HAWK CASH $28,500 / $250,000\nALL CASH $X / $4,750,000   3 COMPLETE"
[[nodiscard]] inline std::string skaters_preview(const std::string& name, const Totals& t, const std::vector<Totals>& all) {
    int complete = 0;
    for (const Totals& x : all) {
        complete += x.career_max + x.contest_max > 0 && x.cash() >= x.career_max + x.contest_max ? 1 : 0;
    }
    const Totals a = sum(all);
    return ac::upper(name) + " CASH " + ac::dollars(t.cash()) + " / " + ac::dollars(t.career_max + t.contest_max) + "\nALL CASH " + ac::dollars(a.cash()) + " / " +
           ac::dollars(a.career_max + a.contest_max) + (complete > 0 ? "   " + std::to_string(complete) + " COMPLETE" : "");
}

// a skater's page: the arrows with the skater's name (the skater `index` of `count`), CAREER (goals and pickups) and CONTESTS, each with its cash, then the total
[[nodiscard]] inline std::vector<ar::Text> skater_lines(const std::string& name, const Totals& t, int index, int count, bool extended_font_characters) {
    std::vector<ar::Text> out;
    ar::board_header(out, "SKATERS", ac::upper(name), extended_font_characters);
    out.push_back(ar::text(of(std::to_string(index + 1), std::to_string(count), extended_font_characters), 0x100, 0x4c, 0x98, 0x7a, 0x7a, 0x7a));
    const auto heading = [&](std::int32_t y, const char* label, int cash, int max) {
        out.push_back(ar::text(label, 0x48, y, 0xa8, 0xe0, 0xe0, 0xe0, 1));
        const std::uint8_t r = cash > 0 ? 0xb6 : 0x7a, g = cash > 0 ? 0x84 : 0x7a, b = cash > 0 ? 0x24 : 0x7a;
        out.push_back(ar::text(of(ac::dollars(cash), ac::dollars(max), extended_font_characters), 0x1b8, y, 0xa8, r, g, b, 2));
    };
    const auto detail = [&](std::int32_t y, const std::string& words) { out.push_back(ar::text(words, 0x50, y, 0x90, 0x9a, 0x9a, 0x9a, 1)); };
    heading(0x68, "CAREER", t.career_cash, t.career_max);
    detail(0x78, "GOALS " + of(std::to_string(t.goals), std::to_string(t.goals_of), extended_font_characters) + "   LEVELS COMPLETE " +
                     of(std::to_string(t.levels), std::to_string(t.levels_of), extended_font_characters));
    if (t.thps4) {
        detail(0x85, "THPS4 GOALS " + of(std::to_string(t.thps4_goals), std::to_string(t.thps4_goals_of), extended_font_characters) + "   MEDALS " +
                         std::to_string(t.thps4_medals) + "   POINTS " + std::to_string(t.thps4_points));
    }
    heading(0x94, "CONTESTS", t.contest_cash, t.contest_max);
    detail(0xa4, "GOLD " + std::to_string(t.gold) + "   SILVER " + std::to_string(t.silver) + "   BRONZE " + std::to_string(t.bronze));
    out.push_back(ar::text("TOTAL CASH", 0x48, 0xc4, 0xa8, 0xe0, 0xe0, 0xe0, 1));
    out.push_back(ar::text(ac::dollars(t.cash()), 0x1b8, 0xc4, 0xb0, 0xb6, 0x84, 0x24, 2, t.cash() > 0));
    return out;
}

}  // namespace opentony::kitdll::arcade_progress
