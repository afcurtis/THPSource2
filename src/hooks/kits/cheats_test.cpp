// The cheat table (runtime/cheats.hpp) and the banner (cheat_banner.hpp): names as the game has them, each code hashes to what the game compares with, the fair scores
// rule for every cheat, what the banner says and when, and its place in the trophies' queue.
#include "cheat_banner.hpp"
#include "trophy_cards.hpp"

#include "../../runtime/cheat_choice.hpp"

#include <cctype>
#include <cstdio>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace ct = opentony::cheats;
namespace cb = opentony::kitdll::cheatbanner;
namespace tc = opentony::kitdll::trophycards;
using ct::Id;

namespace {

int g_failures = 0;
#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            ++g_failures;                                                                      \
        }                                                                                      \
    } while (0)

std::string lower(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

// BitKit::cheat_hash (0x004af660) and cheat_code's seeds, by the button's letter
std::pair<std::uint32_t, std::uint32_t> hash(const std::string& code) {
    static const std::string kButtons = "URDLTOXS";
    static constexpr std::uint32_t kFirst[] = {0x01234567, 0xab432901, 0x776643d1, 0x93fe1682, 0x31415926, 0xdeadbeef, 0xb87610db, 0x03185332};
    static constexpr std::uint32_t kSecond[] = {0x34859f3a, 0x88d3a109, 0x0901d3e8, 0x92551072, 0x7720de42, 0xfe3010f3, 0xde098401, 0x80fe4187};
    const auto left = [](std::uint32_t v) { return v << 1 | v >> 31; };
    std::uint32_t a = 0, b = 0;
    for (const char c : code) {
        const std::size_t k = kButtons.find(c);
        CHECK(k != std::string::npos);
        a = left(a ^ kFirst[k % 8]) * 0x209;
        b = left((a >> 8) ^ b ^ kSecond[k % 8]);
    }
    return {a, b};
}

ct::State fresh() {   // a game with nothing on
    ct::State state;
    state.values[static_cast<std::size_t>(Id::Weight)] = 100;
    state.values[static_cast<std::size_t>(Id::NoBlood)] = 1;
    return state;
}
ct::State with(Id id, std::uint32_t v) {
    ct::State state = fresh();
    state.values[static_cast<std::size_t>(id)] = v;
    return state;
}
bool stops(const ct::State& state) { return ct::stops_scores(state, ct::on_now(state)); }
std::string said(const ct::State& state) { return cb::text_of(state, ct::on_now(state)).names; }

// The game's own menu, below its 17 rows
void test_menu() {
    std::string rows;
    for (const ct::Cheat& cheat : ct::kCheats) {
        CHECK(std::string(cheat.name).size() < 0x1f);   // a row of the game's menus holds 31 letters, a switch's name also its colon
        if (ct::menu_row(cheat)) {
            rows += std::string(rows.empty() ? "" : ", ") + cheat.name;
        }
    }
    CHECK(rows == "10x trick points, Jetpack, Low gravity, Fast game, No blood, All stats, All levels, Secret names, All skaters, $5,000, All gaps, Finish career, Finish every career");
    CHECK(ct::next_stat_level(0, false) == 0 && ct::next_stat_level(0, true) == 5 && ct::next_stat_level(9, true) == 10 && ct::next_stat_level(10, true) == 13);
    CHECK(ct::next_stat_level(13, true) == 13 && ct::next_stat_level(13, false) == 10 && ct::next_stat_level(5, false) == 0);
}

void test_table() {
    static const char* const kGame[] = {"McSqueeb", "Spider-Man", "Officer Dick", "skip to restart", "Kid mode", "Perfect balance", "Always special", "STUD", "Weight",   // THawk2.exe's, in cheat_name's order
                                        "Wireframe", "Slow-Nic", "Big head", "Sim mode", "Smooth", "Moon physics", "Disco mode", "Level flip"};
    std::set<std::string> names;
    std::set<std::uint32_t> hashes, words;
    for (std::size_t k = 0; k < ct::kCount; ++k) {
        const ct::Cheat& cheat = ct::kCheats[k];
        CHECK(static_cast<std::size_t>(cheat.id) == k && names.insert(cheat.name).second && std::string(cheat.text).size() > 10);
        if (k < ct::kListCount) {
            CHECK(lower(cheat.name) == lower(kGame[k]) && cheat.word == 0 && ct::list_index(cheat.id) == static_cast<int>(k));
        } else {
            CHECK((cheat.word != 0) == (cheat.kind != ct::Kind::Once) && ct::list_index(cheat.id) == -1);
            CHECK(cheat.word == 0 || words.insert(cheat.word).second);
        }
        CHECK((cheat.hash != 0) == (*cheat.code != '\0'));
        if (cheat.hash != 0) {
            const auto [a, b] = hash(cheat.code);
            if (a != cheat.hash || (cheat.second != 0 && b != cheat.second)) {
                std::fprintf(stderr, "%s: %s is %08x %08x\n", cheat.name, cheat.code, a, b);
                ++g_failures;
            }
            CHECK(hashes.insert(cheat.hash).second);
        }
    }
    for (const ct::StatCode& stat : ct::kStatCodes) {
        CHECK(hash(stat.code).first == stat.hash && hashes.insert(stat.hash).second);
    }
    CHECK(hashes.size() == 35);   // every case of BitKit::cheat_code
}

void test_rule() {
    CHECK(ct::on_now(fresh()) == 0 && !stops(fresh()));
    for (const ct::Cheat& cheat : ct::kCheats) {
        if (cheat.kind == ct::Kind::Switch && cheat.id != Id::NoBlood) {
            const ct::State state = with(cheat.id, 1);
            CHECK(ct::on_now(state) == ct::bit(cheat.id) && stops(state) == (cheat.id != Id::Stud));
        } else if (cheat.kind == ct::Kind::Unlocked) {
            CHECK(ct::on_now(with(cheat.id, 1)) == 0);
        } else if (cheat.kind == ct::Kind::Once) {
            CHECK(ct::on_now(with(cheat.id, 1)) == 0 && ct::stops_scores(fresh(), ct::bit(cheat.id)));   // used in this visit
        }
    }
    CHECK(ct::on_now(with(Id::NoBlood, 0)) == ct::bit(Id::NoBlood) && !stops(with(Id::NoBlood, 0)));
    CHECK(ct::on_now(with(Id::Weight, 0)) == 0 && ct::on_now(with(Id::Weight, 100)) == 0 && stops(with(Id::Weight, 90)) && stops(with(Id::Weight, 150)));
    for (const std::uint32_t level : {5u, 9u, 10u}) {
        CHECK(ct::on_now(with(Id::AllStats, level)) == ct::bit(Id::AllStats) && !stops(with(Id::AllStats, level)));
    }
    CHECK(stops(with(Id::AllStats, 13)));
    ct::State stud = with(Id::AllStats, 10);   // as Stud leaves the word
    stud.values[static_cast<std::size_t>(Id::Stud)] = 1;
    CHECK(ct::on_now(stud) == ct::bit(Id::Stud) && !stops(stud));
    stud.values[static_cast<std::size_t>(Id::AllStats)] = 13;
    CHECK(stops(stud));

    // out of the game's memory: the list's values and the words; levels we opened are no cheat
    const auto byte = [](std::uint32_t address) { return address == 0x0056a374 + 4 * 14 + 2 ? 1u : address == 0x0056a374 + 4 * 8 + 2 ? 100u : 0u; };
    const auto word = [](std::uint32_t address) { return address == 0x0056a8e4 || address == 0x00533fa0 ? 1u : 0u; };
    CHECK(ct::on_now(ct::read_state(byte, word, false)) == (ct::bit(Id::MoonPhysics) | ct::bit(Id::AllLevels)) && ct::on_now(ct::read_state(byte, word, true)) == ct::bit(Id::MoonPhysics));
    std::uint32_t address = 0, written = 9;
    const auto write = [&](std::uint32_t a, std::uint32_t v) { address = a; written = v; };
    ct::set_word(Id::NoBlood, 1, write);
    CHECK(address == 0x00533fa0 && written == 0);
    ct::set_word(Id::TenTimes, 1, write);
    CHECK(address == 0x0056b760 && written == 1);
    ct::set_word(Id::BigHead, 0, write);
    CHECK(address == 0x0056b760);
}

void test_text() {
    ct::State state = with(Id::MoonPhysics, 1);
    CHECK(said(state) == "Moon physics" && cb::text_of(state, ct::on_now(state)).note == "Scores and trophies are off");
    CHECK(cb::text_of(with(Id::Stud, 1), ct::on_now(with(Id::Stud, 1))).note.empty());
    CHECK(said(with(Id::Weight, 90)) == "Weight 90" && said(with(Id::AllStats, 13)) == "All stats 13" && said(with(Id::NoBlood, 0)) == "No blood");
    for (const Id id : {Id::BigHead, Id::Jetpack}) {
        state.values[static_cast<std::size_t>(id)] = 1;
    }
    CHECK(said(state) == "Big head, Moon physics, Jetpack");
    state.values[static_cast<std::size_t>(Id::FastGame)] = 1;
    CHECK(said(state) == "Big head, Moon physics, Jetpack, Fast game");
    state.values[static_cast<std::size_t>(Id::NoBlood)] = 0;
    CHECK(said(state) == "Big head, Moon physics, Jetpack and 2 more");
}

void test_banner() {
    const std::uint64_t moon = ct::bit(Id::MoonPhysics), stud = ct::bit(Id::Stud);
    cb::Banner none;
    none.poll(0, false);
    none.poll(0, true);
    CHECK(!none.due());
    none.poll(moon, true);   // switched on in play
    CHECK(none.due());
    none.shown();
    none.poll(moon, true);
    CHECK(!none.due());
    none.poll(moon | stud, true);
    CHECK(none.due());
    none.poll(0, true);      // all off before it could be shown
    CHECK(!none.due());
    none.poll(moon, false);
    CHECK(none.due());       // and on again

    cb::Banner start;        // on from the start: the first level says it, once
    start.assume(moon);
    start.poll(moon, false);
    CHECK(!start.due());
    start.poll(moon, true);
    CHECK(start.due());
    start.shown();
    start.poll(moon, false);
    start.poll(moon, true);
    CHECK(!start.due());
}

void test_queue() {   // one card at a time: the trophies first, the banner after them
    std::deque<int> queue{0, 1};
    bool due = true;
    int in_a_row = 0;
    const auto next = [&] {
        return tc::next_of([&] { const int k = queue.front(); queue.pop_front(); return k; }, [&] { return static_cast<int>(queue.size()); }, [&] { return due; },
                           [&] { due = false; tc::Card card; card.cheats = "Moon physics"; card.note = cb::kNote; return card; }, in_a_row);
    };
    CHECK(!next()->banner() && !next()->banner());
    const auto banner = next();
    CHECK(banner && banner->banner() && banner->head() == cb::kHead && banner->title() == "Moon physics" && banner->foot() == cb::kNote && !banner->big());
    CHECK(!next());
}

void test_choice() {
    std::set<std::string> keys;
    for (const ct::Cheat& cheat : ct::kCheats) {   // a name of its own in the INI, a tooltip, the code in it
        CHECK(!ct::key(cheat).empty() && keys.insert(ct::key(cheat)).second);
        const std::string tip = ct::tooltip(cheat);
        CHECK(tip.size() > 20 && tip.back() == '.' && tip.rfind(cheat.text, 0) == 0);
        CHECK((*cheat.code == '\0') == (tip.find("Pause code:") == std::string::npos));
    }
    CHECK(ct::tooltip(ct::row(Id::TenTimes)).find("Scores and trophies stop counting.") != std::string::npos && ct::tooltip(ct::row(Id::Stud)).find("stop counting") == std::string::npos);
    CHECK(ct::tooltip(ct::row(Id::NoBlood)).find("press Right Up Square Triangle.") != std::string::npos);
    CHECK(ct::tooltip(ct::row(Id::AllStats)).find("press Up (5), Down (6), Left (7), Right (8), Circle (9), X Triangle Circle X X X (13), then Square Triangle Up Down.") != std::string::npos);
    ct::Choice c;
    ct::choose(c, Id::BigHead, 1);
    ct::choose(c, Id::KidMode, 1);
    CHECK(ct::format(c) == "kidmode");
    ct::choose(c, Id::AllStats, 10);
    CHECK(ct::format(c) == "kidmode,stud" && c.count() == 2 && ct::parse(ct::format(c)) == c);
    ct::choose(c, Id::AllStats, 13);
    CHECK(ct::format(c) == "kidmode,allstats=13" && c.count() == 2);
    ct::choose(c, Id::Stud, 1);
    ct::choose(c, Id::Stud, 0);
    ct::choose(c, Id::Cash, 1);
    ct::choose(c, Id::Weight, 100);
    CHECK(ct::format(c) == "kidmode" && !ct::parse("weight,developermode,mcsqueeb=1,perfectbalance=0").any());
}

struct Memory {   // the game's
    std::map<std::uint32_t, std::uint32_t> at;
    std::uint8_t byte(std::uint32_t a) { return static_cast<std::uint8_t>(at[a]); }
    std::uint32_t word(std::uint32_t a) { return at[a]; }
    void set_byte(std::uint32_t a, std::uint8_t v) { at[a] = v; }
    void set_word(std::uint32_t a, std::uint32_t v) { at[a] = v; }
};
constexpr std::uint32_t value_at(Id id) { return ct::kList + 4 * static_cast<std::uint32_t>(id) + 2; }

void test_layer() {   // the save rule: a career file has the career's own cheats, those switched in the game with them, none of the launcher's
    constexpr std::uint32_t kTen = ct::row(Id::TenTimes).word;
    Memory m;
    const auto career = [&m](std::initializer_list<Id> on) {   // an image made or loaded: its values, the words cleared
        m.at.clear();
        m.at[value_at(Id::Weight)] = 100;
        for (const Id id : on) { m.at[value_at(id)] = 1; }
    };
    const auto saved = [&m](const ct::Layer& layer) {
        const auto before = m.at;
        layer.write(m, false);
        std::set<Id> on;
        for (std::size_t k = 0; k < ct::kListCount; ++k) {
            const std::uint32_t v = m.at[ct::kList + 4 * static_cast<std::uint32_t>(k) + 2];
            if (k == static_cast<std::size_t>(Id::Weight) ? v != 100 : v != 0) { on.insert(static_cast<Id>(k)); }
        }
        layer.write(m, true);
        for (const auto& [a, v] : before) { CHECK(m.at[a] == v); }
        return on;
    };
    using Ids = std::set<Id>;
    ct::Layer layer;
    layer.start(ct::parse("perfectbalance,weight=90,bighead,10xtrickpoints,allstats=13"));
    layer.chosen(m);   // before there is an image: nothing
    career({Id::KidMode, Id::Stud, Id::DiscoMode});
    layer.replaced(m);
    CHECK(m.at[value_at(Id::PerfectBalance)] == 1 && m.at[value_at(Id::Weight)] == 90 && m.at[value_at(Id::BigHead)] == 1 && m.at[value_at(Id::KidMode)] == 0);
    CHECK(m.at[value_at(Id::Stud)] == 0 && m.at[ct::kStatsWord] == 13 && m.at[kTen] == 1 && m.at[value_at(Id::DiscoMode)] == 1);
    CHECK((saved(layer) == Ids{Id::KidMode, Id::Stud, Id::DiscoMode}));
    layer.chosen(m);   // the menu left with nothing changed
    CHECK((saved(layer) == Ids{Id::KidMode, Id::Stud, Id::DiscoMode}));
    // the player: Perfect balance off, Moon physics on, Disco mode off, 10x off, stats 8
    m.at[value_at(Id::PerfectBalance)] = 0;
    m.at[value_at(Id::MoonPhysics)] = 1;
    m.at[value_at(Id::DiscoMode)] = 0;
    m.at[kTen] = 0;
    m.at[ct::kStatsWord] = 8;
    layer.chosen(m);
    CHECK((saved(layer) == Ids{Id::KidMode, Id::Stud, Id::MoonPhysics}));
    career({});        // a new career: what was switched off stays off, stats 8 stay, the rest of the launcher's come back
    layer.replaced(m);
    CHECK(m.at[value_at(Id::PerfectBalance)] == 0 && m.at[kTen] == 0 && m.at[ct::kStatsWord] == 8 && m.at[value_at(Id::BigHead)] == 1 && m.at[value_at(Id::Weight)] == 90);
    CHECK(saved(layer).empty());
    career({Id::PerfectBalance});   // one with its own on
    layer.replaced(m);
    CHECK((m.at[value_at(Id::PerfectBalance)] == 1 && saved(layer) == Ids{Id::PerfectBalance}));

    ct::Layer stud;    // Stud, then All stats 6 in the menu, which switches Stud off
    stud.start(ct::parse("stud,noblood"));
    career({});
    m.at[ct::row(Id::NoBlood).word] = 1;
    stud.replaced(m);
    CHECK(m.at[value_at(Id::Stud)] == 1 && m.at[ct::kStatsWord] == 10 && m.at[ct::row(Id::NoBlood).word] == 0);
    m.at[value_at(Id::Stud)] = 0;
    m.at[ct::kStatsWord] = 6;
    m.at[ct::row(Id::NoBlood).word] = 1;
    stud.chosen(m);
    career({});
    m.at[ct::row(Id::NoBlood).word] = 1;
    stud.replaced(m);
    CHECK(m.at[value_at(Id::Stud)] == 0 && m.at[ct::kStatsWord] == 6 && m.at[ct::row(Id::NoBlood).word] == 1 && saved(stud).empty());
}

}  // namespace

int main() {
    test_choice();
    test_layer();
    test_table();
    test_menu();
    test_rule();
    test_text();
    test_banner();
    test_queue();
    if (g_failures == 0) {
        std::puts("cheats: ok");
    }
    return g_failures == 0 ? 0 : 1;
}
