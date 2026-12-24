// Arcade Mode's PROGRESS (arcade_progress.hpp): a skater's goals and golds a game, the share of it all, the page.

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
    {   // a skater with nothing: no row for a game that is not in
        const std::vector<ap::Game> all = ap::games(nullptr, true);
        CHECK(all.size() == 2 && std::string(all[0].name) == "THPS1" && all[0].goals_of == 36 && all[0].gold_of == 3 && all[1].goals_of == 50 && all[1].gold_of == 3);
        CHECK(all[0].goals == 0 && all[0].gold == 0 && ap::percent(all) == 0 && ap::percent({}) == 0);
        CHECK(ap::games(nullptr, false).size() == 1);
        const auto lines = ap::page_lines("Tony Hawk", all, 0, 20, false);
        CHECK(lines[0].text == "PROGRESS" && lines[2].text == "TONY HAWK" && has(lines, "1 OF 20") && has(lines, "0 OF 36") && has(lines, "0 OF 50") && has(lines, "COMPLETE 0%"));
        CHECK(!has(lines, "THPS3") && !has(lines, "THPS4") && has(ap::page_lines("Tony Hawk", all, 2, 20, true), "3/20"));
    }
    {   // goals and golds, a silver no gold; THPS4's golds counted once
        ac::Progress career;
        career.merge(0, 0x3ff, 0, 0);
        career.merge(1, 0x007, 0, 0);
        career.merge(14, 0x3f, 0, 0);
        career.award(17, ac::kGold);
        career.award(2, ac::kSilver);
        std::vector<ap::Game> all = ap::games(&career, true);
        CHECK(all[0].goals == 6 && all[0].gold == 1 && all[1].goals == 13 && all[1].gold == 0);
        CHECK(ap::percent(all) == 20 * 100 / 92);   // the launcher's 92 items without THPS3 and THPS4 (stats.md)
        all.push_back({"THPS4", 5, 196, 2, 6, true});
        CHECK(ap::percent(all) == 25 * 100 / (92 + 196));
        const auto lines = ap::page_lines("Bob Burnquist", all, 4, 20, true);
        CHECK(has(lines, "THPS4") && has(lines, "5/196") && has(lines, "2/6") && has(lines, "13/50") && has(lines, "COMPLETE 8%"));
    }
    {   // the gaps count too, on every level of the game; the headings' order GOALS, GOLD, GAPS, no line under COMPLETE
        std::vector<ap::Game> all{{"THPS1", 36, 36, 3, 3, false, 10, 40}, {"THPS4", 0, 196, 0, 6, true, 5, 285}};
        CHECK(ap::percent(all) == (39 + 10 + 5) * 100 / (39 + 40 + 196 + 285));
        const auto lines = ap::page_lines("Tony Hawk", all, 0, 1, true);
        CHECK(has(lines, "GAPS") && has(lines, "10/40") && has(lines, "5/285") && lines.back().text == "COMPLETE 9%");
        all[0].gaps = 40, all[1] = {"THPS4", 196, 196, 6, 6, true, 284, 285};
        CHECK(ap::percent(all) == 99);
    }
    {   // all four games: the rows clear of COMPLETE; 100% only with everything
        std::vector<ap::Game> all{{"THPS1", 36, 36, 3, 3}, {"THPS2", 50, 50, 3, 3}, {"THPS3", 50, 50, 3, 3}, {"THPS4", 196, 196, 6, 6, true}};
        CHECK(ap::percent(all) == 100);
        all[2].gold = 2;
        CHECK(ap::percent(all) == 99);
        const auto lines = ap::page_lines("Tony Hawk", all, 0, 1, true);
        for (std::size_t k = 0; k + 1 < lines.size(); ++k) {
            CHECK(lines[k].y + 0x10 <= lines.back().y);
        }
    }
    if (g_failures != 0) {
        std::printf("%d failures\n", g_failures);
        return 1;
    }
    std::printf("arcade_progress_test: ok\n");
    return 0;
}
