// Arcade Mode's PROGRESS (arcade_progress.hpp): a skater's totals, the SKATERS page, the submenu's two lines.

#include "arcade_progress.hpp"

#include <cstdio>
#include <string>
#include <vector>

static int g_failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

namespace ap = opentony::kitdll::arcade_progress;
namespace ac = opentony::kitdll::arcade_career;

namespace {
bool has(const std::vector<opentony::kitdll::arcade_results::Text>& lines, const std::string& text) {
    for (const auto& t : lines) {
        if (t.text == text) {
            return true;
        }
    }
    return false;
}
}  // namespace

int main() {
    {   // a skater with nothing: zeros of the whole career's, the contests' purses apart (THPS2's three pay $7,000, $19,000, $62,500; THPS1's none)
        const ap::Totals t = ap::totals(nullptr, true);
        CHECK(t.goals == 0 && t.goals_of == 5 * 10 + 6 * 6 && t.levels == 0 && t.levels_of == 11);
        CHECK(t.career_cash == 0 && t.career_max == ac::max_cash(true) - 88500 && t.contest_cash == 0 && t.contest_max == 88500 && t.contests == 6 && !t.any());
        const ap::Totals two = ap::totals(nullptr, false);
        CHECK(two.goals_of == 50 && two.levels_of == 5 && two.career_max + two.contest_max == ac::max_cash(false) && two.contests == 3);
        const auto lines = ap::skater_lines("Tony Hawk", t, 0, 20, false);
        CHECK(lines[0].text == "SKATERS" && lines[2].text == "TONY HAWK" && has(lines, "1 OF 20"));
        CHECK(has(lines, "$0 OF $88,500") && has(lines, "CONTESTS") && !has(lines, "COMPETITION") && has(lines, "GOLD 0   SILVER 0   BRONZE 0") && has(lines, "TOTAL CASH") && has(lines, "$0"));
        CHECK(has(ap::skater_lines("Tony Hawk", t, 2, 20, true), "3/20"));
    }
    {   // goals, a complete level, medals, cash
        ac::Progress career;
        career.merge(0, 0x3ff, 0, 0);   // the Hangar complete
        career.merge(1, 0x007, 0, 0);   // School II, three
        career.award(17, ac::kGold);    // Skatepark Chicago gold: no purse
        career.award(2, ac::kBronze);   // Marseille bronze, $2,000
        const ap::Totals t = ap::totals(&career, true);
        CHECK(t.goals == 13 && t.levels == 1 && t.career_cash == career.cash_total(true) - 2000 && t.career_cash > 0);
        CHECK(t.gold == 1 && t.silver == 0 && t.bronze == 1 && t.contest_cash == 2000 && t.any());
        CHECK(t.cash() == career.cash_total(true));   // the purses counted once
        const auto lines = ap::skater_lines("Bob Burnquist", t, 4, 20, true);
        CHECK(has(lines, "GOALS 13/86   LEVELS COMPLETE 1/11") && has(lines, "GOLD 1   SILVER 0   BRONZE 1") && has(lines, ac::dollars(t.cash())));
        ap::Totals four = t;   // with THPS4's career (THPS4career.md F6): its own line, none without it
        four.thps4 = true, four.thps4_goals = 5, four.thps4_goals_of = 196, four.thps4_medals = 2, four.thps4_points = 7;
        CHECK(has(ap::skater_lines("Bob Burnquist", four, 4, 20, false), "THPS4 GOALS 5 OF 196   MEDALS 2   POINTS 7") && ap::skater_lines("Bob Burnquist", four, 4, 20, true).size() == lines.size() + 1);
        const ap::Totals none = ap::totals(nullptr, true);
        CHECK(ap::levels_preview("Tony Hawk", t, {t, none}, false) ==
              "TONY HAWK  GOLD 1 OF 6   GOALS 13 OF 86\nALL  GOLD 1 OF 12   GOALS 13 OF 172");
        CHECK(ap::levels_preview("Tony Hawk", t, {t, t}, true) == "TONY HAWK  GOLD 1/6   GOALS 13/86\nALL  GOLD 2/12   GOALS 26/172");
        const std::string m = ac::dollars(none.career_max + none.contest_max);
        CHECK(ap::skaters_preview("Tony Hawk", none, {none, none}) == "TONY HAWK CASH $0 / " + m + "\nALL CASH $0 / " + ac::dollars(2 * (none.career_max + none.contest_max)));
        ap::Totals full = none;
        full.career_cash = full.career_max, full.contest_cash = full.contest_max;
        CHECK(ap::skaters_preview("Tony Hawk", t, {t, full, none}).find("   1 COMPLETE") != std::string::npos);
        CHECK(ap::skaters_preview("Tony Hawk", t, {t, none}).find("COMPLETE") == std::string::npos);
    }
    if (g_failures != 0) {
        std::printf("%d failures\n", g_failures);
        return 1;
    }
    std::printf("arcade_progress_test: ok\n");
    return 0;
}
