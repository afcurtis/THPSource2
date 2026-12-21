// Arcade Mode's CAREER progress (arcade_career.hpp; plans ArcadeMode.md A11): the chains, what opens a level, the line under the list, the file.

#include "arcade_career.hpp"

#include <cstdio>
#include <filesystem>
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

namespace ac = opentony::kitdll::arcade_career;

int main() {
    {   // the chains: THPS2's five goal levels, then THPS1's six; Hangar open, the rest locked; THPS1's chain follows Philadelphia
        CHECK((ac::levels(true) == std::vector<int>{0, 1, 3, 4, 6, 14, 15, 16, 18, 19, 21}));
        CHECK((ac::levels(false) == std::vector<int>{0, 1, 3, 4, 6}));
        const ac::Progress none;
        CHECK(none.open(0) && !none.open(14));
        CHECK(!none.open(1) && !none.open(6) && !none.open(15) && !none.open(21));
        CHECK(!none.open(2) && !none.open(17));   // a contest is in no chain
        CHECK(ac::next(6) == 14 && ac::next(21) == -1 && ac::next(0) == 1 && ac::previous(14) == 6 && ac::previous(0) == -1 && ac::previous(16) == 15);
    }
    {   // half the goals open the next: 5 of THPS2's 10, 4 of THPS1's 7 (its sixth row, 100% Goals, counts since 2026-12-13; the seventh, Sick, since 2026-12-20)
        ac::Progress p;
        CHECK(p.merge(0, 0x0f, 0, 0));
        CHECK(p.got(0) == 4 && !p.open(1));
        CHECK(p.merge(0, 0x100, 0, 0));
        CHECK(p.got(0) == 5 && p.open(1) && !p.open(3));
        CHECK(!p.merge(0, 0x0f, 0, 0));   // nothing new
        p.merge(14, 0x83, 0, 0);          // bits 0, 1 and 7 (7 is no THPS1 goal)
        CHECK(p.got(14) == 2 && !p.open(15));
        p.merge(14, 0x40, 0, 0);          // bit 6, THPS1's Sick score
        CHECK(p.got(14) == 3 && !p.open(15));
        p.merge(14, 0x20, 0, 0);          // bit 5, THPS1's 100% row
        CHECK(p.got(14) == 4 && p.open(15));
        CHECK(ac::needed(0) == 5 && ac::needed(14) == 4);
    }
    {   // the line under the list
        ac::Progress p;
        CHECK(p.text(0) == "GOALS 0 OF 10  GET 5 FOR SCHOOL II");
        CHECK(p.text(0, true) == "GOALS 0/10  GET 5 FOR SCHOOL II");
        CHECK(p.text(14) == "LOCKED  GET 5 GOALS ON PHILADELPHIA");
        p.merge(6, 0x1f, 0, 0);
        CHECK(p.open(14) && p.text(14) == "GOALS 0 OF 7  GET 4 FOR SCHOOL");
        CHECK(p.text(14, true) == "GOALS 0/7  GET 4 FOR SCHOOL");
        CHECK(p.text(1) == "LOCKED  GET 5 GOALS ON THE HANGAR");
        CHECK(p.text(15) == "LOCKED  GET 4 GOALS ON WAREHOUSE");
        p.merge(0, 0x3ff, 0, 0);
        CHECK(p.text(0) == "GOALS 10 OF 10  COMPLETE" && p.complete(0));
        p.merge(14, 0x1f, 0, 0);
        CHECK(p.text(14) == "GOALS 5 OF 7" && !p.complete(14));
        p.merge(14, 0x20, 0, 0);
        CHECK(p.text(14) == "GOALS 6 OF 7" && !p.complete(14));
        p.merge(14, 0x40, 0, 0);
        CHECK(p.text(14) == "GOALS 7 OF 7  COMPLETE");
        CHECK(p.first_to_play(ac::levels(true)) == 1);   // Hangar complete: School II
    }
    {   // the cash: got goals by their table cash, got pickups by theirs, out of every level's all
        CHECK(ac::dollars(0) == "$0" && ac::dollars(950) == "$950" && ac::dollars(1000) == "$1,000" && ac::dollars(89400) == "$89,400" && ac::dollars(1234567) == "$1,234,567");
        int all = 0;
        for (const ac::LevelCash& at : ac::kLevelCash) {
            CHECK(ac::career_level(at.id));
            ac::Level full;
            full.goals = 0x3ff;
            full.cash[0] = full.cash[1] = 0xffffffffu;
            all += ac::cash(at.id, full);
        }
        CHECK(all == ac::max_cash(true) && ac::max_cash(false) < all && ac::kLevelCash.size() == 11);
        CHECK(ac::max_cash(true) == 100000);
        ac::Progress p;
        CHECK(p.cash_total(true) == 0 && p.cash_text(true) == "CASH $0 OF " + ac::dollars(ac::max_cash(true)));
        CHECK(p.cash_text(true, true) == "CASH $0/" + ac::dollars(ac::max_cash(true)));
        const ac::LevelCash& hangar = *ac::level_cash(0);
        p.merge(0, 0x3, 0x1, 0);   // High, Pro and the first pickup
        CHECK(p.cash_total(true) == hangar.goals[0] + hangar.goals[1] + hangar.pickups[0]);
        const ac::LevelCash& warehouse = *ac::level_cash(14);
        p.merge(14, 0x380, 0, 0);  // bits 7..9: no THPS1 goal, nothing paid
        CHECK(p.cash_total(true) == hangar.goals[0] + hangar.goals[1] + hangar.pickups[0] && warehouse.goals[7] == 0);
        p.merge(14, 0x20, 0, 0);   // the 100% row pays
        CHECK(p.cash_total(true) == hangar.goals[0] + hangar.goals[1] + hangar.pickups[0] + warehouse.goals[5] && warehouse.goals[5] > 0);
        CHECK(p.cash_total(false) == hangar.goals[0] + hangar.goals[1] + hangar.pickups[0]);
        CHECK(ac::level_cash(2) == nullptr && ac::cash(2, ac::Level{0x3ff, {1, 1}}) == 0);   // Marseille: no career level
    }
    {   // THPS3's chain (THPS3goals.md G4): in only with the import's cash, open from Foundry on its own, 5 of 10 a step; made-up figures
        CHECK(!ac::thps3_in() && !ac::career_level(23) && !ac::Progress{}.open(23) && ac::levels(true).size() == 11);
        std::vector<ac::LevelCash> cash;
        for (int id : ac::kThps3Chain) {
            ac::LevelCash at{};
            at.id = id;
            at.goals = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
            at.pickup_count = 2;
            at.pickups[0] = 100, at.pickups[1] = 250;
            cash.push_back(at);
        }
        ac::Progress p;
        p.merge(23, 0x3, 0x2, 0);
        CHECK(p.cash_total(true) == 0);   // kept in the file, not counted without the import
        CHECK(!ac::set_thps3_cash({cash[0]}) && !ac::thps3_in());
        CHECK(ac::set_thps3_cash(cash) && ac::thps3_in());
        CHECK((ac::levels(true) == std::vector<int>{0, 1, 3, 4, 6, 14, 15, 16, 18, 19, 21, 23, 24, 26, 27, 29}));
        CHECK(ac::max_cash(true) == 100000 + 5 * (55 + 350) && p.cash_total(true) == 3 + 250);
        CHECK(p.open(23) && !p.open(24) && !p.open(25) && !ac::career_level(25) && !ac::career_level(31) && !p.open(14));
        CHECK(ac::total(23) == 10 && ac::needed(23) == 5 && ac::previous(23) == -1 && ac::previous(26) == 24 && ac::next(24) == 26 && ac::next(29) == -1 && ac::next(21) == -1);
        CHECK(p.text(23) == "GOALS 2 OF 10  GET 5 FOR LOS ANGELES" && p.text(24) == "LOCKED  GET 5 GOALS ON FOUNDRY");
        p.merge(23, 0x31f, 0, 0);
        CHECK(p.got(23) == 7 && p.open(24) && !p.open(26));
        ac::set_thps3_cash({});
        CHECK(!ac::thps3_in() && ac::max_cash(true) == 100000);
    }
    {   // the file: a round trip; bad lines skipped, the rest kept
        ac::Career c;
        ac::Progress& p = c.of(3);
        p.merge(0, 0x3ff, 0xffffffffu, 0x7u);
        p.merge(15, 0x05, 0, 0);
        c.of(7).merge(1, 0x01, 0, 0);
        std::ostringstream out;
        c.write(out);
        std::istringstream in(out.str());
        ac::Career q;
        q.read(in);
        CHECK(q.of(3).level(0).goals == 0x3ff && q.of(3).level(0).cash[0] == 0xffffffffu && q.of(3).level(0).cash[1] == 7u && q.of(3).level(15).goals == 5);
        CHECK(q.of(7).got(1) == 1 && q.of(7).got(0) == 0 && q.of(9).empty());   // each skater's own; a new skater starts empty
        // a v1 file (no skater column): the first skater with no progress takes it, no other
        std::istringstream bad("# THPSource2 arcade career v1\nlevel\tgoals\tcash0\tcash1\n1\tx\t0\t0\n3\t31\t0\t0\r\ngarbage\n4\t70000\t0\t0\n6\t1\t2\n");
        ac::Career r;
        r.read(bad);
        CHECK(r.of(5).level(3).goals == 31 && r.of(5).level(1).goals == 0 && r.of(5).level(4).goals == 0 && r.of(5).level(6).goals == 0);
        CHECK(r.of(6).empty());
        const std::filesystem::path path = std::filesystem::temp_directory_path() / "opentony_arcade_career_test.tsv";
        std::filesystem::remove(path);
        ac::Career missing;
        CHECK(!missing.load(path) && missing.of(0).got(0) == 0);
        CHECK(c.save(path));
        ac::Career loaded;
        CHECK(loaded.load(path) && loaded.of(3).got(0) == 10 && loaded.of(3).got(15) == 2 && loaded.of(0).got(0) == 0);
        std::filesystem::remove(path);
    }
    if (g_failures == 0) {
        std::printf("arcade_career_test: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
