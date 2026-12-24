// Arcade Mode's CAREER progress (arcade_career.hpp; plans ArcadeMode.md A11, ClassicCareer.md C3): the orders, what opens a level, medals and purses, the lines under the list, the file.

#include "arcade_career.hpp"
#include "arcade_career4.hpp"
#include "career_store.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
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

namespace {

namespace fs = std::filesystem;

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void put(const fs::path& path, const std::string& text) { std::ofstream(path, std::ios::binary | std::ios::trunc) << text; }
void age(const fs::path& path) { fs::last_write_time(path, fs::file_time_type::clock::now() - std::chrono::minutes(5)); }

// the spare copy (launcher/spare_copy.hpp), as each career file uses it
template <class Career, class Got, class Count>
void test_spare(const char* name, const Got& got, const Count& count) {
    const fs::path dir = fs::temp_directory_path() / (std::string("opentony_spare_") + name);
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path file = dir / "career.tsv", spare = opentony::spare::path_of(file);
    Career c;
    got(c, 1);
    CHECK(c.save(file) && !fs::exists(spare));
    age(file);
    const std::string first = slurp(file);
    got(c, 2);
    CHECK(c.save(file) && slurp(spare) == first && slurp(file) != first);
    got(c, 4);
    CHECK(c.save(file) && slurp(spare) == first);   // seconds later: the older copy, already on the disk, stays
    const std::string last = slurp(file);
    for (const std::string& damaged : {std::string(), std::string(200, '\0'), last.substr(0, last.size() - 3), last + std::string(40, '\0')}) {
        put(file, damaged);
        Career back;
        CHECK(back.load(file) && count(back) == 1 && slurp(file) == first && slurp(spare) == first);
    }
    put(file, last);
    fs::remove(spare);
    fs::create_directory(spare);   // a damaged file whose spare cannot be read: left alone
    put(file, "");
    Career closed;
    CHECK(!closed.load(file) && slurp(file).empty());
    fs::remove(spare);
    CHECK(closed.load(file) && count(closed) == 0);   // no spare: as an empty file always was
    put(spare, first);
    fs::remove(file);
    fs::create_directory(file);   // a file that cannot be read is not replaced
    CHECK(!closed.load(file) && !closed.save(file) && fs::is_directory(file) && slurp(spare) == first);
    fs::remove(file);
    Career reset;   // the file taken away on purpose: nothing comes back, then or later
    CHECK(reset.load(file) && count(reset) == 0 && !fs::exists(file));
    CHECK(reset.save(file) && !fs::exists(spare));
    put(file, "");
    CHECK(reset.load(file) && count(reset) == 0);
    // the file in play: not read, then read again; not written, then written again
    fs::remove(file);
    fs::create_directory(file);
    opentony::kitdll::CareerStore<Career> store;
    CHECK(store.write() && store.kept() && !store.open(file) && !store.kept());
    got(store.career, 2);
    CHECK(!store.write() && !store.retry() && fs::is_directory(file));
    fs::remove(file);
    put(file, first);
    CHECK(store.retry() && store.kept() && count(store.career) == 2);
    Career joined;
    CHECK(joined.load(file) && count(joined) == 2);
    fs::create_directory(file.string() + ".tmp");
    got(store.career, 4);
    CHECK(!store.write() && !store.kept() && !store.retry());
    fs::remove(file.string() + ".tmp");
    CHECK(store.retry() && store.kept() && joined.load(file) && count(joined) == 3);
    fs::remove_all(dir);
}

}  // namespace

int main() {
    test_spare<ac::Career>("c2", [](ac::Career& c, int bit) { c.own(0).merge(0, static_cast<std::uint16_t>(bit), 0, 0); },
                           [](const ac::Career& c) { return c.find(0) != nullptr ? c.find(0)->got(0) : 0; });
    namespace c4 = opentony::kitdll::arcade_career4;
    test_spare<c4::Career>("c4", [](c4::Career& c, int bit) { c.of(0).merge(0, static_cast<std::uint32_t>(bit), 0); },
                           [](const c4::Career& c) { return c.find(0) != nullptr ? ac::popcount16(static_cast<std::uint16_t>(c.find(0)->level(0).got)) : 0; });
    {   // the orders (ClassicCareer.md C3): each game's career with its contests; each game's first level open, the rest locked
        CHECK((ac::levels(true) == std::vector<int>{0, 1, 3, 4, 6, 14, 15, 16, 18, 19, 21}));   // the goal levels
        CHECK((ac::levels(false) == std::vector<int>{0, 1, 3, 4, 6}));
        CHECK((ac::order(2) == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7}) && (ac::order(1) == std::vector<int>{14, 15, 16, 17, 18, 19, 20, 21, 22}) && ac::order(3).empty());
        const ac::Progress none;
        CHECK(none.open(0) && none.open(14));
        CHECK(!none.open(1) && !none.open(2) && !none.open(7) && !none.open(15) && !none.open(22));
        CHECK(ac::career_level(2) && ac::career_level(22) && !ac::career_level(8) && !ac::career_level(23));
        CHECK(ac::next(6) == 7 && ac::next(7) == -1 && ac::next(22) == -1 && ac::next(0) == 1 && ac::previous(14) == -1 && ac::previous(0) == -1 && ac::previous(17) == 16);
        CHECK(ac::total(2) == 0 && ac::countable(17) == 0 && ac::total(14) == 6 && ac::total(0) == 10);
    }
    {   // THPS2 by cash: School II $1,000, Marseille $3,000, NY City a medal, Venice $15,000, Skatestreet $25,000, Philadelphia 2 medals, The Bullring $60,000
        ac::Progress p;
        const ac::LevelCash& hangar = *ac::level_cash(0);
        p.merge(0, 0x3ff, 0xff, 0);   // the whole Hangar: $2,500
        CHECK(p.counter(2) == 2500 && p.open(1) && !p.open(2));
        CHECK(hangar.goals[0] == 100 && ac::level_max(0) == 2500);
        p.merge(1, 0x3, 0, 0);        // + $550
        CHECK(p.counter(2) == 3050 && p.open(2) && !p.open(3));
        CHECK(p.award(2, ac::kBronze) == 2000 && p.medal(2) == ac::kBronze && p.open(3) && p.counter(2) == 5050);
        CHECK(p.award(2, ac::kBronze) == 0 && p.award(2, ac::kSilver) == 2250 && p.award(2, ac::kGold) == 2750 && p.counter(2) == 10050);
        CHECK(p.level(2).goals == 0x1c00 && p.medal(2) == ac::kGold && p.complete(2) && p.award(2, ac::kSilver) == 0);
        CHECK(!p.open(4));            // Venice: $15,000
        p.merge(3, 0x3ff, 0, 0);      // + $9,000
        CHECK(p.open(4) && !p.open(5));
        ac::Progress q;               // cumulative: NY City's medal need holds Venice even with the cash
        q.merge(0, 0x3ff, 0xff, 0);
        q.merge(1, 0x3ff, 0xfff, 0);
        q.merge(4, 0x3ff, 0xfff, 0);
        CHECK(q.counter(2) >= 15000 && !q.open(3) && !q.open(4));
        CHECK(ac::purse_paid(5, ac::kGold) == 19000 && ac::purse_paid(7, ac::kGold) == 62500 && ac::purse_paid(7, ac::kBronze) == 12500 && ac::purse_paid(14, ac::kGold) == 0);
    }
    {   // THPS1 by tapes (goals 0..4 of its goal levels; the 100% row is no tape): School 2, Mall 5, Chicago 8, Downtown a medal, ..., Roswell 26
        ac::Progress p;
        p.merge(14, 0x21, 0, 0);
        CHECK(p.counter(1) == 1 && !p.open(15));
        p.merge(14, 0x02, 0, 0);
        CHECK(p.counter(1) == 2 && p.open(15) && !p.open(16) && p.got(14) == 3);
        p.merge(14, 0x1f, 0, 0);
        p.merge(15, 0x07, 0, 0);
        CHECK(p.counter(1) == 8 && p.open(17) && !p.open(18));
        CHECK(p.award(17, ac::kGold) == 0 && p.open(18) && p.medal(17) == ac::kGold);
        CHECK(ac::Progress{}.open(0) && !ac::Progress{}.open(1));
    }
    {   // the lines under the list
        ac::Progress p;
        CHECK(p.text(0) == "GOALS 0 OF 10   NEXT: SCHOOL II, $1,000");
        CHECK(p.text(0, true) == "GOALS 0/10   NEXT: SCHOOL II, $1,000");
        CHECK(p.text(14) == "GOALS 0 OF 6   NEXT: SCHOOL, 2 GOALS");
        CHECK(p.text(1) == "LOCKED   NEEDS $1,000" && p.text(3) == "LOCKED   NEEDS A MEDAL" && p.text(13) == "LOCKED");
        p.merge(0, 0x3ff, 0xff, 0);
        p.merge(1, 0x3, 0, 0);
        CHECK(p.text(1) == "GOALS 2 OF 10   NEXT: NY CITY, A MEDAL" && p.text(2) == "NO MEDAL   NEXT: NY CITY, A MEDAL");
        p.award(2, ac::kSilver);
        CHECK(p.text(2) == "SILVER   NEXT: VENICE BEACH, $15,000" && p.text(3) == "GOALS 0 OF 10   NEXT: VENICE BEACH, $15,000");
        CHECK(p.text(0) == "COMPLETE   NEXT: VENICE BEACH, $15,000" && p.complete(0) && !p.complete(2));
        CHECK(p.first_to_play(ac::order(2)) == 1);   // Hangar complete: School II
        p.award(2, ac::kGold);
        CHECK(p.text(2) == "GOLD   NEXT: VENICE BEACH, $15,000");
        p.merge(1, 0x3ff, 0xffffffffu, 0xffffffffu);
        p.merge(3, 0x3ff, 0xffffffffu, 0xffffffffu);
        p.merge(4, 0x3ff, 0xffffffffu, 0xffffffffu);
        CHECK(p.text(3) == "COMPLETE   NEXT: PHILADELPHIA, 1 MORE MEDAL");
        p.award(5, ac::kGold);
        p.merge(6, 0x3ff, 0xffffffffu, 0xffffffffu);
        CHECK(p.next_locked(2) == -1 && p.text(6) == "COMPLETE" && p.text(7) == "NO MEDAL" && p.text(5, true) == "GOLD");
        CHECK(p.total_text(2, true) == "TOTAL  GOALS 50/50  GOLD 2/3   " + ac::dollars(p.game_cash(2)));
        ac::Progress t;
        t.merge(14, 0x1f, 0, 0);
        t.merge(15, 0x7, 0, 0);
        CHECK(t.text(17) == "NO MEDAL   NEXT: DOWNTOWN, A MEDAL" && t.text(16) == "GOALS 0 OF 6   NEXT: DOWNTOWN, A MEDAL");
        CHECK(ac::Progress::need_text(21) == "2 MEDALS" && ac::Progress::need_text(18) == "A MEDAL" && ac::Progress::need_text(19) == "13 GOALS");
    }
    {   // the cash: got goals by their table cash, got pickups by theirs, contests' purses by the best medal, out of every level's all
        CHECK(ac::dollars(0) == "$0" && ac::dollars(950) == "$950" && ac::dollars(1000) == "$1,000" && ac::dollars(89400) == "$89,400" && ac::dollars(1234567) == "$1,234,567");
        int all = 0;
        for (const ac::LevelCash& at : ac::kLevelCash) {
            CHECK(ac::career_level(at.id));
            ac::Level full;
            full.goals = 0x3ff;
            full.cash[0] = full.cash[1] = 0xffffffffu;
            all += ac::cash(at.id, full);
        }
        CHECK(all == 100000 && ac::kLevelCash.size() == 11);
        CHECK(ac::game_max_cash(2) == 57500 + 88500 && ac::game_max_cash(1) == 42500);
        ac::Progress p;
        CHECK(p.game_cash(2) == 0 && p.total_text(2) == "TOTAL  GOALS 0 OF 50  GOLD 0 OF 3   $0" && p.total_text(2, true) == "TOTAL  GOALS 0/50  GOLD 0/3   $0");
        CHECK(p.total_text(1) == "TOTAL  GOALS 0 OF 36  GOLD 0 OF 3");
        const ac::LevelCash& hangar = *ac::level_cash(0);
        p.merge(0, 0x3, 0x1, 0);   // High, Pro and the first pickup
        CHECK(p.game_cash(2) == hangar.goals[0] + hangar.goals[1] + hangar.pickups[0] && p.total_text(2) == "TOTAL  GOALS 2 OF 50  GOLD 0 OF 3   " + ac::dollars(p.game_cash(2)));
        const ac::LevelCash& warehouse = *ac::level_cash(14);
        p.merge(14, 0x3c0, 0, 0);  // bits 6..9: no THPS1 goal, nothing paid
        CHECK(p.game_cash(1) == 0 && warehouse.goals[6] == 0);
        p.merge(14, 0x20, 0, 0);   // the 100% row pays
        CHECK(p.game_cash(1) == warehouse.goals[5] && warehouse.goals[5] > 0);
        CHECK(p.total_text(1) == "TOTAL  GOALS 1 OF 36  GOLD 0 OF 3" && p.counter(1) == 0 && !p.open(15));   // it counts, and opens nothing
        p.merge(14, 0x3, 0, 0);
        CHECK(p.total_text(1, true) == "TOTAL  GOALS 3/36  GOLD 0/3" && p.counter(1) == 2 && p.open(15) && ac::Progress::need_text(22) == "26 GOALS");
        CHECK(ac::level_cash(2) == nullptr && ac::cash(2, ac::Level{0x3ff, {1, 1}}) == 0 && ac::cash(2, ac::Level{0x1000, {0, 0}}) == 2000);
    }
    {   // THPS3 (THPS3goals.md G4, ClassicCareer.md C3): in only with the import, open from Foundry on its own, by goals; made-up cash, C1's needs
        CHECK(!ac::thps3_in() && !ac::career_level(23) && !ac::Progress{}.open(23) && ac::levels(true).size() == 11);
        ac::Thps3 data;
        for (int id : ac::kThps3Chain) {
            ac::LevelCash at{};
            at.id = id;
            at.goals = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
            data.cash.push_back(at);
        }
        data.needs = {{{0, 0}, {4, 0}, {10, 0}, {0, 1}, {18, 0}, {26, 0}, {0, 2}, {35, 0}}};
        data.purses = {{{20000, 7000, 3000}, {20000, 7000, 3000}, {20000, 7000, 3000}}};
        ac::Progress p;
        p.merge(23, 0x3, 0x2, 0);
        CHECK(p.game_cash(3) == 0);   // kept in the file, not counted without the import
        ac::Thps3 part = data;
        part.cash.resize(1);
        CHECK(!ac::set_thps3(part) && !ac::thps3_in());
        CHECK(ac::set_thps3(data) && ac::thps3_in());
        CHECK((ac::levels(true) == std::vector<int>{0, 1, 3, 4, 6, 14, 15, 16, 18, 19, 21, 23, 24, 26, 27, 29}));
        CHECK(ac::game_max_cash(3) == 5 * 55 + 3 * 30000 && p.game_cash(3) == 3);   // the stat points and decks pay nothing (FixBatchDec22 B3)
        CHECK(p.open(23) && !p.open(24) && ac::career_level(25) && !ac::career_level(31) && p.open(14));
        CHECK(ac::total(23) == 10 && ac::previous(23) == -1 && ac::previous(26) == 25 && ac::next(24) == 25 && ac::next(30) == -1);
        CHECK(p.text(23) == "GOALS 2 OF 10   NEXT: LOS ANGELES, 4 GOALS" && p.text(24) == "LOCKED   NEEDS 4 GOALS");
        p.merge(23, 0x31f, 0, 0);
        CHECK(p.got(23) == 7 && p.counter(3) == 7 && p.open(24) && !p.open(25));
        p.merge(24, 0x7, 0, 0);
        CHECK(p.open(25) && !p.open(26) && p.text(25) == "NO MEDAL   NEXT: SUBURBIA, A MEDAL");
        CHECK(p.award(25, ac::kGold) == 30000 && p.open(26) && p.game_cash(3) == ac::cash(23, p.level(23)) + ac::cash(24, p.level(24)) + 30000);
        CHECK(p.total_text(3) == "TOTAL  GOALS 10 OF 50  GOLD 1 OF 3");
        ac::set_thps3({});
        CHECK(!ac::thps3_in());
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
        CHECK(missing.load(path) && missing.of(0).got(0) == 0);
        std::filesystem::create_directory(path);   // there, and not to be read as a file: never written over
        CHECK(!missing.load(path) && !missing.save(path) && std::filesystem::is_directory(path));
        std::filesystem::remove(path);
        std::filesystem::remove(path.string() + ".tmp");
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
