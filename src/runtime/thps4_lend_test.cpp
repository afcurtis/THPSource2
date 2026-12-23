// thps4_lend.hpp on a made-up TRICKS.BIN: which trick a goal lends, on which buttons, and the table it goes in front of.
#include "thps4_lend.hpp"
#include "trick_list.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace opentony::runtime;
namespace t4 = opentony::runtime::thps4;

namespace {

int failures = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

using Words = std::vector<std::uint16_t>;

// type: the last button in the all-tricks table, which gives the trick its class (1 a manual, 9 a grab, 10 a flip, 12 a grind)
struct Trick {
    std::string name;
    int type;
    bool special = false;
    std::uint16_t source = 0;
};

TrickDatabase database(std::vector<Trick>& tricks) {
    std::vector<std::uint8_t> f(kTricksImageSize, 0);
    const auto put = [&](std::size_t at, std::size_t v) {
        f[at] = static_cast<std::uint8_t>(v);
        f[at + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    std::size_t at = 0x600, row = 0x100;
    put(0, 0x20);
    put(10, row);
    for (std::size_t c = 0; c < 20; ++c) {
        put(0x20 + 2 * c, 0x80);
    }
    for (Trick& t : tricks) {
        t.source = static_cast<std::uint16_t>(at);
        f[at] = 'X';
        put(at + 1, t.special ? kTrickFlagSpecial : 0);
        at += 3;
        f[at++] = 0x0b;
        for (const char c : t.name) {
            f[at++] = static_cast<std::uint8_t>(c);
        }
        ++at;
        f[at++] = 0x07;
        for (const std::size_t w : {std::size_t{1}, static_cast<std::size_t>(t.type), std::size_t{t.source}, std::size_t{0}}) {
            put(row, w);
            row += 2;
        }
    }
    return TrickDatabase::build(f);
}

t4::Goal goal(const std::string& noun) {
    t4::Goal g;
    g.type = t4::kTrickGap;
    g.noun = noun;
    return g;
}

}  // namespace

int main() {
    std::vector<Trick> tricks{{"Pearflip", 10}, {"Plum Grab", 9}, {"{Big Plum}", 9, true}, {"Ledge", 12}, {"{Ledge Stand}", 12, true}, {"Kickflip", 10}, {"Nose Roll", 1}};
    const TrickDatabase db = database(tricks);
    CHECK(db.count() == tricks.size());
    const Words own{3, 1, 1, 10, tricks[5].source, 7, 0, 99, 99};   // UP, UP + FLIP: the kickflip
    CHECK(t4::table_size(own) == 7);

    const auto pear = t4::lend(db, own, goal("360 PEARFLIP"));
    CHECK(pear && pear->name == "pearflip" && !pear->special && !pear->own && pear->source == tricks[0].source && pear->buttons.size() == 3 && pear->buttons.back() == 10 && pear->buttons != Words({1, 1, 10}));
    const auto plum = t4::lend(db, own, goal("BIG PLUM"));
    CHECK(plum && plum->special && plum->source == tricks[2].source && plum->buttons.size() == 3 && plum->buttons.back() == 9);
    const auto ledge = t4::lend(db, own, goal("LEDGE STAND"));
    CHECK(ledge && ledge->special && ledge->buttons.back() == 12);

    CHECK(!t4::lend(db, own, goal("KICKFLIP")));    // his already
    CHECK(!t4::lend(db, own, goal("LEDGE")));       // a grind everyone has
    CHECK(!t4::lend(db, own, goal("NOSE ROLL")));   // and a manual
    CHECK(!t4::lend(db, own, goal("540")) && !t4::lend(db, own, goal("REVERT")) && !t4::lend(db, own, goal("PIVOT")) && !t4::lend(db, own, goal("CHERRY")));
    CHECK(!t4::lend(db, own, goal("TRIPLE")));      // one of the four it comes of is there
    CHECK(t4::lend(db, Words{0}, goal("TRIPLE"))->name == "kickflip");
    t4::Goal gap = goal("BIG PLUM");
    gap.type = t4::kGap;
    CHECK(!t4::lend(db, own, gap));

    const Words lent = t4::with_lent(own, *pear);
    CHECK(lent.size() == 13 && lent[0] == 3 && lent[3] == 10 && lent[4] == tricks[0].source && Words(lent.begin() + 6, lent.end()) == Words(own.begin(), own.begin() + 7));
    CHECK(t4::with_lent(Words(0x1fc, 0), *pear).size() == 7);
    Words full;
    for (int k = 0; k < 84; ++k) {
        full.insert(full.end(), {3, 1, 1, 10, tricks[5].source, 0});
    }
    full.push_back(0);
    CHECK(t4::with_lent(full, *pear).size() == 511);
    full.pop_back();
    full.insert(full.end(), {3, 1, 1, 10, tricks[5].source, 0, 0});
    CHECK(t4::with_lent(full, *pear).empty());   // past the game's 512 words

    const Words special{3, 1, 4, 9, tricks[2].source, 0, 0};
    const auto has = t4::lend(db, special, goal("BIG PLUM"));   // on his own buttons: told, not lent
    CHECK(has && has->own && has->buttons == Words({1, 4, 9}) && t4::with_lent(special, *has).empty() && t4::buttons_text(*has) == "UP, RIGHT + GRAB");

    std::printf("thps4 lend: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
