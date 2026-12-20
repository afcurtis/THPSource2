// Arcade Mode's COMPETITION ladder (arcade_competition.hpp): what opens a level, medals only going up, the purses, the judging, the lines, the file, the archive.

#include "arcade_competition.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

static int g_failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

namespace co = opentony::kitdll::arcade_competition;
namespace ar = opentony::runtime::arcade;

int main() {
    const std::vector<int> list = ar::competition_list(true);
    const std::vector<int> old = ar::competition_list(false);
    {   // the purses: $3,000 up $500 a step, the last $19,500, $150,000 over the 19; bronze a quarter, silver half, gold all
        CHECK(co::purse(2) == 3000 && co::purse(7) == 4000 && co::purse(14) == 4500 && co::purse(9) == 19500 && co::purse(13) == 0);
        int all = 0;
        for (int id : list) {
            all += co::purse(id);
        }
        CHECK(all == 150000);
        CHECK(co::paid(7, co::kBronze) == 1000 && co::paid(7, co::kSilver) == 2000 && co::paid(7, co::kGold) == 4000 && co::paid(7, co::kNone) == 0);
        CHECK(co::purse(12) == co::purse(14));   // THPS2's Warehouse stands in for THPS1's: one level
    }
    {   // the judging: THPS2's three contests their own (0s); the rest top, 75%, 50%; falls 150% on the last ten
        CHECK(co::judging(2).thresholds[0] == 0 && co::judging(5).thresholds[0] == 0 && co::judging(7).thresholds[0] == 0);
        CHECK(co::judging(7).bail_percent == 100);
        const co::Judging w = co::judging(14);
        CHECK(w.thresholds[0] == 110000 && w.thresholds[1] == 82500 && w.thresholds[2] == 55000 && w.bail_percent == 100);
        CHECK(co::judging(17).thresholds[0] == 140000);   // THPS1's Skate Park: the ladder's, not its own 30000
        CHECK(co::judging(9).thresholds[0] == 750000 && co::judging(9).bail_percent == 150);
        CHECK(co::judging(22).bail_percent == 150 && co::judging(20).bail_percent == 100);   // Roswell the first of the last ten; Burnside before it
        CHECK(co::judging(13).thresholds[0] == 0);
    }
    {   // opening: the first level (Marseille), then any medal opens the next; a medal of its own keeps a level open; medals only go up, an upgrade pays the difference
        co::Progress p;
        CHECK(p.state(2, list) == co::kNone && p.state(5, list) == co::kLocked && p.state(14, list) == co::kLocked);
        CHECK(p.state(2, old) == co::kNone && p.state(12, old) == co::kLocked);
        CHECK(p.award(2, co::kNone) == 0 && p.state(5, list) == co::kLocked);
        CHECK(p.award(2, co::kBronze) == 750);
        CHECK(p.state(2, list) == co::kBronze && p.state(5, list) == co::kNone && p.state(7, list) == co::kLocked);
        CHECK(p.award(2, co::kGold) == 3000 - 750);
        CHECK(p.award(2, co::kSilver) == 0 && p.medal(2) == co::kGold);
        CHECK(p.award(5, co::kSilver) == 1750);
        CHECK(p.cash(list) == 4750 && p.furthest_open(list) == 7);
        CHECK(p.totals_text(list) == "GOLD 1/19   CASH $4,750 OF $150,000");
        CHECK(p.totals_text(list, true) == "GOLD 1/19   CASH $4,750/$150,000");
        CHECK(co::medal_of("gold") == co::kGold && co::medal_of("bronze") == co::kBronze && co::medal_of("none") == co::kNone);
        co::Progress was;   // medals from the 2026-12-18 order (Warehouse first): kept and still open; THPS2's Warehouse (12) is the same level
        was.award(14, co::kGold);
        CHECK(was.state(14, list) == co::kGold && was.state(12, old) == co::kGold && was.state(0, list) == co::kNone && was.state(5, list) == co::kLocked);
    }
    {   // the file: per skater, read back the same; bad lines skipped
        co::Ladder ladder;
        ladder.of(0).award(14, co::kSilver);
        ladder.of(5).award(14, co::kBronze);
        std::ostringstream out;
        ladder.write(out);
        CHECK(out.str() == "# THPSource2 arcade competition v1\nskater\tlevel\tmedal\n0\t14\t2\n5\t14\t1\n");
        co::Ladder back;
        std::istringstream in(out.str() + "1\t13\t3\n1\t0\t9\nx\t0\t1\n2\t0\t3\r\n");
        back.read(in);
        CHECK(back.of(0).medal(14) == co::kSilver && back.of(5).medal(14) == co::kBronze && back.of(1).all().empty() && back.of(2).medal(0) == co::kGold);
    }
    {   // the archive: competition rows moved, the rest kept, headers in both
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / "opentony_arcade_competition_test";
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        const std::filesystem::path scores = dir / "highscores.tsv";
        const std::filesystem::path archive = dir / co::kArchiveName;
        {
            std::ofstream f(scores, std::ios::binary);
            f << "# THPSource2 scores v1\ndate\tmode\tlevel\n2026\tsingle\t1\n2026\tcompetition\t4\n2026\tcombo\t3\n2026\tcompetition\t2\n";
        }
        CHECK(co::archive_competition_rows(scores, archive) == 2);
        std::ifstream a(archive, std::ios::binary), s(scores, std::ios::binary);
        const std::string as((std::istreambuf_iterator<char>(a)), {}), ss((std::istreambuf_iterator<char>(s)), {});
        CHECK(as == "# THPSource2 scores v1\ndate\tmode\tlevel\n2026\tcompetition\t4\n2026\tcompetition\t2\n");
        CHECK(ss == "# THPSource2 scores v1\ndate\tmode\tlevel\n2026\tsingle\t1\n2026\tcombo\t3\n");
        CHECK(co::archive_competition_rows(scores, archive) == 0);
        CHECK(co::archive_competition_rows(dir / "none.tsv", archive) == 0);
        a.close();
        s.close();
        std::filesystem::remove_all(dir);
    }
    std::printf(g_failures == 0 ? "arcade competition: all checks passed\n" : "arcade competition: %d failures\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
