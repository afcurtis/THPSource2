// Arcade CAREER's THPS4 page (arcade_career4.hpp; plans THPS4career.md F6): buying levels, difficulty, the lines, VIEW GOALS' rows, the file, and a walk over every
// order of buying. The tables are made up; with OPENTONY_THPS4_GOALS naming an import's goals4.bin the walk is done over the real ones too.
#include "arcade_career4.hpp"

#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <set>
#include <sstream>

static int g_failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

namespace c4 = opentony::kitdll::arcade_career4;
namespace t4 = opentony::runtime::thps4;

namespace {

// seven levels of 16 goals: the last but one a contest, the last a pro's; the eighth none. All the points (7 x (16 + 2) = 126) pay for all the levels
t4::Goals made_up() {
    t4::Goals g;
    g.levels.resize(t4::kLevels);
    constexpr std::uint32_t kPrices[t4::kLevels] = {0, 6, 6, 20, 20, 6, 12, 56};
    for (std::size_t k = 0; k < t4::kLevels; ++k) {
        g.levels[k].price = kPrices[k];
        for (std::size_t row = 0; k + 1 < t4::kLevels && row < 16; ++row) {
            g.levels[k].goals[row].type = row == 14 ? t4::kContest : t4::kScore;
            g.levels[k].goals[row].name = "GOAL " + std::to_string(row);
        }
        if (k + 1 < t4::kLevels) {
            g.levels[k].goals[15].skater = 3;
            g.levels[k].goals[5].needs = 1;
        }
    }
    return g;
}

std::uint32_t every_goal(const t4::Goals& goals, int row, bool pros, bool gold) {
    std::uint32_t got = 0;
    for (std::size_t k = 0; k < t4::kRows; ++k) {
        const t4::Goal& g = goals.levels[static_cast<std::size_t>(row)].goals[k];
        got |= g.type != t4::kEmpty && (pros || g.skater == -1) && (gold || g.type != t4::kContest) ? 1u << k : 0u;
        got |= g.type == t4::kContest && gold ? t4::kGoldBit : 0u;
    }
    return got;
}

// Every order the levels can be bought in, each time with all there is to get in the open ones: true when nobody is left without a level to buy before all are open.
// `gold` false: a skater who wins no contest, `pros` false: nor gets a pro's goal; `but_last`: Little Big World not counted (all the points there are pay for it)
bool walk(const t4::Goals& goals, bool pros, bool gold, bool but_last, int& ends) {
    std::set<std::uint32_t> seen;
    std::vector<c4::Progress> next{c4::Progress{}};
    bool good = true;
    ends = 0;
    while (!next.empty()) {
        c4::Progress p = next.back();
        next.pop_back();
        std::uint32_t open = 0;
        for (int row = 0; row < c4::kLevels; ++row) {
            open |= p.open(row) ? 1u << row : 0u;
        }
        if (!seen.insert(open).second) {   // (what is left in hand depends on which levels are open only)
            continue;
        }
        if (open == 0xff || (but_last && open == 0x7f)) {
            ++ends;
            continue;
        }
        for (int pass = 0; pass < 2; ++pass) {   // (the pros' once the open levels hold a hundred others)
            for (int row = 0; row < c4::kLevels; ++row) {
                if (p.open(row)) {
                    p.merge(row, every_goal(goals, row, pros && p.goals() >= t4::Career::kProGoals, gold), 0);
                }
            }
        }
        bool any = false;
        for (int row = 1; row < c4::kLevels; ++row) {
            c4::Progress after = p;
            if (after.buy(goals, row)) {
                any = true;
                next.push_back(after);
            }
        }
        good = good && any;
    }
    return good;
}

}  // namespace

int main() {
    const t4::Goals goals = made_up();
    {   // the first level is open, the rest bought: the price taken from the points, the order the difficulty
        const std::string contests = std::to_string(c4::totals(goals, nullptr).contests);
        c4::Progress p;
        CHECK(p.empty() && p.open(0) && !p.open(1) && p.balance() == 0 && p.for_sale(goals) == -1);
        CHECK(p.sale(goals, 1) == c4::Sale::kPoints && p.sale(goals, c4::kLondon) == c4::Sale::kLevels && p.sale(goals, c4::kLittleBigWorld) == c4::Sale::kLevels);
        CHECK(p.text(goals, 0) == "GOALS 0 OF 16   NEXT: " + c4::name_of(1) + ", 6 POINTS" && p.second_text(goals, 0) == "TOTAL  GOALS 0 OF 112  GOLD 0 OF " + contests + "   0 POINTS");
        CHECK(p.text(goals, 1) == "LOCKED   NEEDS 6 POINTS" && p.second_text(goals, 1) == p.second_text(goals, 0));
        CHECK(!p.buy(goals, 1) && !p.buy(goals, 0));
        CHECK(p.merge(0, 0x1f, 0) && !p.merge(0, 0x1f, 0) && p.balance() == 5 && !p.buy(goals, 5));
        CHECK(p.merge(0, t4::kSilverBit, 1) && p.balance() == 7 && p.goals() == 5 && p.medals() == 1);
        CHECK(p.text(goals, 0, false, true) == "GOALS 5/16   NEXT: " + c4::name_of(1) + ", 6 POINTS");
        CHECK(p.for_sale(goals) == 1 && p.text(goals, 5) == "LOCKED   PRESS TO BUY, 6 POINTS" && p.text(goals, 5, true) == "PRESS AGAIN TO BUY, 6 POINTS");
        CHECK(p.text(goals, 5, false, false, "ENTER") == "LOCKED   PRESS ENTER TO BUY, 6 POINTS" && p.text(goals, 5, true, false, "ENTER") == "PRESS ENTER AGAIN TO BUY, 6 POINTS");
        CHECK(p.second_text(goals, 5, true) == "YOU HAVE 7 POINTS   THIS CANNOT BE UNDONE");
        CHECK(p.buy(goals, 5) && p.open(5) && p.balance() == 1 && p.difficulty(5) == 1 && !p.buy(goals, 5) && p.level(5).paid == 6);
        CHECK(p.second_text(goals, 5, false, true) == "TOTAL  GOALS 5/112  GOLD 0/" + contests + "   1 POINT");
        CHECK(p.sale(goals, c4::kLondon) == c4::Sale::kLevels);
        p.merge(5, 0xffff, 0);
        CHECK(p.elsewhere(5) == 5 && p.elsewhere(0) == 16 && p.pro_elsewhere(goals, 0) && !p.pro_elsewhere(goals, 5));
        CHECK(p.complete(goals, 5) && p.text(goals, 5) == "COMPLETE   NEXT: " + c4::name_of(1) + ", 6 POINTS");
        CHECK(p.buy(goals, 1) && p.difficulty(1) == 2 && p.sale(goals, c4::kLondon) == c4::Sale::kPoints);
        CHECK(p.text(goals, c4::kLondon) == "LOCKED   NEEDS 12 POINTS");
        for (int row = 0; row < c4::kLittleBigWorld; ++row) {
            p.merge(row, every_goal(goals, row, true, true), 0);
        }
        CHECK(p.sale(goals, c4::kLittleBigWorld) == c4::Sale::kLevels && p.text(goals, c4::kLittleBigWorld) == "LOCKED   NEEDS EVERY OTHER LEVEL, 56 POINTS");
        CHECK(p.buy(goals, 6) && p.buy(goals, 4) && p.buy(goals, 3) && p.buy(goals, 2) && p.difficulty(2) == 6 && p.difficulty(5) == 1 && p.difficulty(0) == 0);
        CHECK(p.balance() == 56 && p.buy(goals, c4::kLittleBigWorld) && p.balance() == 0 && p.difficulty(c4::kLittleBigWorld) == 0);
        CHECK(p.text(goals, c4::kLittleBigWorld) == "NO GOALS HERE" && !c4::Progress{}.complete(goals, c4::kLittleBigWorld));
    }
    {   // VIEW GOALS: what each goal waits for, a medal below gold
        const auto rows = c4::goal_rows(goals, 2, 0x3 | t4::kBronzeBit, 10, false);
        CHECK(rows.size() == 16 && rows[0].got && rows[0].state == "DONE" && rows[2].state.empty() && !rows[2].waits);
        CHECK(rows[14].state == "BRONZE" && !rows[14].got && rows[15].state == "AFTER 100 GOALS" && rows[15].waits);
        CHECK(c4::goal_rows(goals, 2, 0, 0, false)[5].state == "LATER" && c4::goal_rows(goals, 2, 1, 0, false)[5].state.empty());
        CHECK(c4::goal_rows(goals, 2, 0, 100, false)[15].state.empty() && c4::goal_rows(goals, 7, 0, 0, false).empty());
        t4::Goals second = goals;
        second.levels[2].goals[3].skater = -2;
        CHECK(c4::goal_rows(second, 2, 0, 100, false)[3].state == "AFTER A PRO GOAL" && c4::goal_rows(second, 2, 0, 100, true)[3].state.empty());
    }
    {   // the file: each skater's own, lines it cannot read kept, more fields taken, the numbers' bounds
        c4::Career c;
        c.of(0).merge(0, 0xffff | t4::kGoldBit, 0x15);
        CHECK(c.of(0).buy(goals, 1));
        c.of(7).merge(0, 1, 0);
        std::ostringstream out;
        c.write(out);
        c4::Career back;
        std::istringstream in(out.str());
        back.read(in);
        CHECK(back.find(0) != nullptr && back.find(0)->open(1) && back.find(0)->balance() == 12 && back.find(0)->level(0).items == 0x15);
        CHECK(back.find(7) != nullptr && back.find(7)->goals() == 1 && !back.find(7)->open(1) && back.find(3) == nullptr);
        std::istringstream odd("# later\r\nskater\tlevel\r\n1\t0\t0\t0\t3\t1\tmore\r\nrubbish\n1\t9\t0\t0\t1\t0\n1\t2\t1\t10\t99999999999\t0\n1\t3\t1\t20\n");
        back.read(odd);
        CHECK(back.find(1) != nullptr && back.find(1)->goals() == 2 && back.find(1)->level(0).items == 1 && !back.find(1)->open(2));
        std::ostringstream again;
        back.write(again);
        CHECK(again.str().find("\nrubbish\n1\t9\t0\t0\t1\t0\n1\t2\t1\t10\t99999999999\t0\n1\t3\t1\t20\n") != std::string::npos);
        std::istringstream cut("0\t0\t0\t0\t");
        back.read(cut);
        CHECK(back.find(0) == nullptr);
        const std::filesystem::path path = std::filesystem::temp_directory_path() / "opentony_arcade_career4_test.tsv";
        std::filesystem::remove(path);
        c4::Career file;
        CHECK(file.load(path) && c.save(path) && file.load(path) && file.find(7) != nullptr && !std::filesystem::exists(path.string() + ".tmp"));
        std::filesystem::remove(path);
    }
    // no order leaves a skater stuck: with everything got, every level comes; without contests or pros' goals, every one but the last
    const auto walks = [](const t4::Goals& g, const char* name) {
        int ends = 0;
        const bool all = walk(g, true, true, false, ends), all_reached = ends == 1;
        const bool no_gold = walk(g, true, false, true, ends), no_pros = walk(g, false, false, true, ends);
        std::printf("%s: everything got %d, no contest %d, nor pros' goals %d\n", name, all && all_reached, no_gold, no_pros);
        CHECK(all && all_reached && no_gold && no_pros);
    };
    walks(goals, "made up");
    const char* given = std::getenv("OPENTONY_THPS4_GOALS");
    std::ifstream real(given != nullptr ? given : "", std::ios::binary);
    if (real) {
        const t4::Goals own = t4::parse_goals({std::istreambuf_iterator<char>(real), std::istreambuf_iterator<char>()});
        CHECK(!own.empty());
        if (!own.empty()) {
            walks(own, "the import's");
        }
    } else {
        std::printf("no import: its tables not walked\n");
    }
    std::printf(g_failures == 0 ? "ok\n" : "%d failures\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
