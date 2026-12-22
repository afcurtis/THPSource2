// thps4_career.hpp: the goal state machine on made-up goals (thps4_goals_fixture.hpp has the disc's shape; the rows here are this test's own).
#include "thps4_career.hpp"

#include <cstdio>

using namespace opentony::runtime::thps4;

namespace {

int g_failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

enum Row { kRowScore = 0, kRowSkate = 1, kRowCombo = 2, kRowHigher = 3, kRowBig = 4, kRowPro = 5, kRowGap = 6, kRowItems = 7, kRowCount = 8, kRowSet = 9, kRowTrick = 10, kRowHorse = 11, kRowLips = 12, kRowGrinds = 13, kRowOver = 14, kRowTape = 26 };

Goals goals() {
    Goals g;
    g.score[0][0] = 5;
    g.score[2][0] = 9;
    g.combo[0][1] = 2;
    g.levels.resize(kLevels);
    Goal* rows = g.levels[0].goals;
    const auto row = [&](int at, std::int32_t type, std::int32_t argument, std::uint32_t seconds, std::uint32_t needs = 0, std::int32_t skater = -1) {
        rows[at].type = type;
        rows[at].argument = argument;
        rows[at].seconds = seconds;
        rows[at].needs = needs;
        rows[at].skater = skater;
    };
    row(kRowScore, kScore, 0, 10);
    row(kRowSkate, kSkate, 0, 10);
    row(kRowCombo, kCombo, 0, 10);
    row(kRowHigher, kScore, 40, 10, 1u << kRowScore);
    row(kRowBig, kComboScore, 1, 10);
    row(kRowPro, kScore, 1, 10, 0, 5);
    row(kRowGap, kGap, 100, 10);
    row(kRowItems, kCollect, 0x1234, 10);
    rows[kRowItems].noun = "PEARS";
    row(kRowCount, kCount, 2, 10);
    rows[kRowCount].noun = "BINS";
    row(kRowSet, kGapSet, 200, 10);
    rows[kRowSet].noun_count = 3;
    rows[kRowSet].name = "ROOF GAPS";
    row(kRowTrick, kTrickGap, 300, 10);
    rows[kRowTrick].noun = "KICKFLIP";
    row(kRowHorse, kHorse, 0, 10);
    row(kRowTape, kTape, 0, 1);
    row(kRowLips, kLipExtensions, 2, 10);
    rows[kRowLips].noun = "LIPS";
    row(kRowGrinds, kGrindExtensions, 2, 10);
    rows[kRowGrinds].noun = "GRINDS";
    row(kRowOver, kTrickGap, 400, 10);
    rows[kRowOver].noun = "720|360 MELON";
    rows[kRowOver].crossed = true;
    return g;
}

std::vector<Powerup> icons() {
    std::vector<Powerup> out;
    for (int row = 0; row <= kRowOver; ++row) {
        Powerup p;
        p.node = static_cast<std::uint16_t>(100 + row);
        p.kind = 0x15;
        p.position[0] = 2000 * row;
        p.last = static_cast<std::uint16_t>(row);
        out.push_back(p);
    }
    Powerup letter;
    letter.node = 200;
    letter.kind = 4;
    out.push_back(letter);
    Powerup item;
    item.node = 300;
    item.kind = 0x21;
    item.last = 3;
    out.push_back(item);
    return out;
}

const Goals g_goals = goals();

struct Play {
    Career c;
    Tick t;
    explicit Play(int difficulty = 0, std::uint32_t got = 0) {
        expect(c.begin(g_goals, 0, difficulty, got, icons()), "a run begins");
        t.ticks = 2;
        t.grounded = true;
        (void)c.tick(t);
    }
    void at(int row) { t.position[0] = 2000 * row; }
    std::vector<Event> step() { return c.tick(t); }
    std::vector<Event> press() {
        t.select = false;
        (void)c.tick(t);
        t.select = true;
        const auto events = c.tick(t);
        t.select = false;
        return events;
    }
    // the goal started at its icon and its briefing left
    void run(int row) {
        at(row);
        const auto events = press();
        expect(events.size() == 1 && events[0].kind == Event::kStart && events[0].row == row && c.active() == row && c.phase() == Phase::kBriefing, "the icon starts its goal");
        t.moving_off = true;
        (void)c.tick(t);
        t.moving_off = false;
        expect(c.phase() == Phase::kRunning, "moving off ends the briefing");
    }
};

bool one(const std::vector<Event>& events, Event::Kind kind, int row) { return events.size() == 1 && events[0].kind == kind && events[0].row == row; }

void test_icons() {
    Play p;
    expect(p.c.phase() == Phase::kFreeRoam && p.c.active() == -1 && p.c.last() == -1 && p.c.prompt() == kRowScore, "free roam, at the first icon");
    expect(p.c.available(kRowScore) && !p.c.available(kRowHigher) && !p.c.available(kRowPro) && p.c.available(kRowGap) && !p.c.available(kRowHorse) && !p.c.available(kRowTape) && !p.c.available(28),
           "icons: what needs another goal, a pro's and a type not played yet are hidden");
    expect(p.c.icon_row(103) == 3 && p.c.icon_row(200) == -1 && p.c.icon_node(4) == 104 && p.c.icon_node(26) == -1, "icons by node");
    p.t.position[0] = Career::kReach;
    (void)p.step();
    expect(p.c.prompt() == -1, "out of reach");
    p.t.position[0] = Career::kReach - 1;
    (void)p.step();
    expect(p.c.prompt() == kRowScore, "in reach");
    p.t.in_combo = true;
    expect(p.press().empty() && p.c.prompt() == -1, "not in a combo");
    p.t.in_combo = false;
    p.t.grounded = false;
    expect(p.press().empty() && p.c.prompt() == -1, "not in the air");
    p.t.grounded = true;
    p.t.select = true;
    Career held;
    (void)held.begin(g_goals, 0, 0, 0, icons());
    expect(held.tick(p.t).empty() && held.tick(p.t).empty(), "a button held from before does not start");
    expect(!Career{}.in_play() && Career{}.tick(p.t).empty() && !held.begin(Goals{}, 0, 0, 0, {}), "no goals, nothing");
}

void test_score() {
    Play p;
    p.at(kRowScore);
    (void)p.press();
    expect(p.c.clock() == 630 && p.c.target(kRowScore) == 5000 && !p.c.icon_shown(kRowSkate) && p.c.prompt() == -1, "started");
    for (int k = 0; k < 500; ++k) {
        (void)p.step();
    }
    expect(p.c.phase() == Phase::kBriefing && p.c.clock() == 630 && p.c.counting(), "the briefing holds the clock");
    p.t.moving_off = true;
    (void)p.step();
    p.t.moving_off = false;
    expect(p.c.clock() == 628, "then it runs");
    p.t.score = 4999;
    expect(p.step().empty(), "short");
    p.t.score = 5000;
    expect(one(p.step(), Event::kGot, kRowScore) && p.c.got() == 1 && p.c.active() == -1 && p.c.last() == -1, "got");
    expect(!p.c.available(kRowScore) && p.c.icon_shown(kRowHigher), "its icon goes, the next one's comes");
    expect(p.c.target(kRowHigher) == 40000 && Play(2).c.target(kRowScore) == 9000, "targets: thousands directly, or by the difficulty");
}

void test_time_up_and_retry() {
    Play p;
    p.run(kRowScore);
    p.t.ticks = 700;
    p.t.in_combo = true;
    p.t.grounded = false;
    expect(p.step().empty() && p.c.clock() == 0, "time up waits for the combo");
    p.t.in_combo = false;
    expect(p.step().empty(), "and for the ground");
    p.t.grounded = true;
    expect(one(p.step(), Event::kFailed, kRowScore) && p.c.got() == 0 && p.c.last() == kRowScore && p.c.available(kRowScore), "failed");
    p.t.ticks = 2;
    const auto again = p.c.retry();
    expect(again.size() == 2 && again[0].kind == Event::kPlace && again[1].kind == Event::kStart && p.c.active() == kRowScore && p.c.clock() == 630, "retry after it");
    const auto during = p.c.retry();
    expect(during.size() == 3 && during[0].kind == Event::kEnded && during[0].started && during[2].kind == Event::kStart, "retry of a running goal ends it first");
    expect(one(p.c.end(), Event::kEnded, kRowScore) && p.c.phase() == Phase::kFreeRoam && p.c.end().empty() && p.c.last() == kRowScore, "ended by the player");
}

void test_combo_score() {
    Play p;
    p.run(kRowBig);
    p.t.score = 1500;
    expect(p.step().empty(), "a small combo");
    p.t.score = 3000;
    expect(p.step().empty(), "two small ones do not add up");
    p.t.score = 5000;
    expect(one(p.step(), Event::kGot, kRowBig), "one of 2,000");
}

void test_letters() {
    Play p;
    expect(p.c.letter(4, 1, false).empty(), "a letter in free roam is nothing");
    p.run(kRowSkate);
    expect(std::string(p.c.word()) == "SKATE", "the word");
    expect(p.c.letter(10, 1, false).empty() && p.c.letters() == 8 && p.c.letter(1, 2, false).empty() && p.c.letters() == 8, "SKATE's letters only");
    (void)p.c.letter(4, 3, false);
    (void)p.c.letter(5, 4, false);
    (void)p.c.letter(6, 5, false);
    p.t.bails = 1;
    expect(p.step().empty(), "a bail does not fail SKATE");
    expect(one(p.c.letter(15, 6, false), Event::kGot, kRowSkate), "all five");

    Play q;
    q.run(kRowCombo);
    expect(q.step().empty(), "COMBO waits for its first letter");
    expect(one(q.c.letter(1, 1, false), Event::kFailed, kRowCombo), "taken without a combo");
    q.run(kRowCombo);
    q.t.in_combo = true;
    expect(q.c.letter(2, 11, true).empty() && q.c.letters() == 2 && q.c.letter(2, 11, true).empty() && q.c.letters() == 2, "an O, not twice the same");
    expect(q.c.letter(2, 12, true).empty() && q.c.letters() == 18, "the other O");
    expect(q.step().empty(), "the combo goes on");
    q.t.in_combo = false;
    expect(one(q.step(), Event::kFailed, kRowCombo), "landed without all five");
    q.run(kRowCombo);
    q.t.in_combo = true;
    (void)q.c.letter(1, 1, true);
    q.t.bails = 1;
    expect(one(q.step(), Event::kFailed, kRowCombo), "a bail");
    q.t.in_combo = false;
    q.run(kRowCombo);
    int node = 1;
    std::vector<Event> last;
    for (const std::uint32_t kind : {1u, 2u, 3u, 7u, 2u}) {
        last = q.c.letter(kind, static_cast<std::uint16_t>(node++), true);
    }
    expect(one(last, Event::kGot, kRowCombo), "COMBO got");
}

void test_tape_and_area() {
    Play p;
    expect(one(p.c.tape(), Event::kGot, kRowTape) && !p.c.tape().size() && p.c.got() == (1u << 26), "the tape, once, in free roam");
    p.run(kRowScore);
    expect(p.c.left_area(7).empty() && one(p.c.left_area(kRowScore), Event::kFailed, kRowScore) && p.c.left_area(0xffff).empty(), "its own area left");
    p.run(kRowSkate);
    expect(one(p.c.left_area(0xffff), Event::kFailed, kRowSkate), "any goal's");
    p.run(kRowSkate);
    expect(!p.c.counting(), "a goal's first 100 frames count nothing");
}

void test_lacking() {
    Career c;
    (void)c.begin(g_goals, 0, 0, 0, icons());
    c.lack(1u << kRowGap);
    expect(!c.available(kRowGap) && c.available(kRowSet), "a goal this game cannot play has no icon");
}

void test_items_and_count() {
    Play p;
    p.c.collectable(300);
    expect(p.c.collect().empty() && p.c.needed() == 0 && p.c.progress().empty(), "no items in free roam");
    p.run(kRowItems);
    expect(p.c.needed() == 0 && p.c.progress().empty(), "how many is not known before they are made");
    p.c.collectable(300);
    expect(p.c.needed() == 3 && p.c.progress() == "0 OF 3 PEARS", "the node's count");
    p.t.bails = 1;
    expect(p.c.collect().empty() && p.step().empty() && p.c.collect().empty() && p.c.progress() == "2 OF 3 PEARS", "two, a bail between them");
    expect(one(p.c.collect(), Event::kGot, kRowItems) && p.c.counted() == 2 + 1, "the third");
    p.run(kRowCount);
    expect(p.c.count().empty() && p.c.counted() == 0, "nothing counts in the first 100 frames");
    p.t.ticks = Career::kCountHold;
    (void)p.step();
    p.t.ticks = 2;
    expect(p.c.collect().empty() && p.c.count().empty() && p.c.progress() == "1 OF 2 BINS", "one of two");
    const auto again = p.c.retry();
    expect(again.size() == 3 && p.c.counted() == 0 && !p.c.counting(), "a retry starts from none");
    p.t.moving_off = true;
    p.t.ticks = Career::kCountHold;
    (void)p.step();
    expect(p.c.count().empty() && one(p.c.count(), Event::kGot, kRowCount), "got");
    p.t.ticks = 2;
    p.t.moving_off = false;
    p.run(kRowSkate);
    expect(p.c.count().empty() && p.c.counted() == 0, "another goal counts nothing");
}

void test_gaps() {
    Play p;
    expect(p.c.gap(100).empty() && p.c.landed({"Ollie"}).empty(), "a gap in free roam");
    p.run(kRowGap);
    expect(p.c.gap(101).empty() && p.c.landed({"Ollie"}).empty() && p.c.active() == kRowGap, "another gap");
    expect(p.c.gap(100).empty(), "closed, not landed");
    p.t.bails = 1;
    (void)p.step();
    expect(p.c.landed({"Ollie"}).empty(), "lost with a bail");
    (void)p.c.gap(100);
    expect(one(p.c.landed({"Ollie"}), Event::kGot, kRowGap), "landed");

    Play twice;
    twice.run(kRowGap);
    (void)twice.c.gap(100);
    expect(one(twice.c.gap(100), Event::kGot, kRowGap), "twice in a combo: at once");

    Play q;
    q.run(kRowSet);
    expect(q.c.progress() == "0 OF 3 GAPS", "a set's noun is its name's last word");
    (void)q.c.gap(202);
    expect(q.c.gap(200).empty() && q.c.counted() == 1, "the second gap of a combo counts the first");
    expect(q.c.landed({}).empty() && q.c.counted() == 2, "and the landing the second");
    (void)q.c.gap(202);
    expect(q.c.landed({}).empty() && q.c.counted() == 2 && q.c.gap(203).empty() && q.c.landed({}).empty() && q.c.counted() == 2, "not one twice, nor one past the set");
    (void)q.c.gap(201);
    expect(one(q.c.landed({}), Event::kGot, kRowSet), "all three, over combos");

    Play r;
    r.run(kRowTrick);
    expect(r.c.landed({"Kickflip"}).empty(), "the trick without the gap");
    (void)r.c.gap(300);
    expect(r.c.landed({"Ollie", "Melon"}).empty() && r.c.landed({"Kickflip"}).empty(), "the gap without the trick, and not carried into the next combo");
    (void)r.c.gap(300);
    expect(one(r.c.landed({"Ollie", "360 Varial Kickflip"}), Event::kGot, kRowTrick), "both in one combo, by a part of the name");
}

void test_lips_and_grinds() {
    Play p;
    p.run(kRowLips);
    const auto lip = [&] {
        p.t.lip = true;
        (void)p.step();
        (void)p.step();   // the same one still
        p.t.lip = false;
        (void)p.step();
    };
    lip();
    expect(p.c.progress() == "1 OF 2 LIPS" && p.c.counted() == 0, "a lip trick, not landed");
    ++p.t.bails;
    (void)p.step();
    expect(p.c.progress() == "0 OF 2 LIPS" && p.c.landed({"Eggplant"}).empty(), "lost with a bail");
    lip();
    expect(p.c.landed({"Eggplant"}).empty() && p.c.counted() == 1, "landed");
    ++p.t.bails;
    (void)p.step();
    expect(p.c.counted() == 1, "a landed one stays");
    lip();
    expect(one(p.c.landed({"Eggplant"}), Event::kGot, kRowLips), "the second, in another combo");

    Play q;
    q.run(kRowGrinds);
    const auto grind = [&](std::int32_t ticks) {
        q.t.grind = true;
        q.t.ticks = ticks;
        (void)q.step();
        q.t.grind = false;
        (void)q.step();
        q.t.ticks = 2;
    };
    grind(Career::kGrindTicks - 1);
    expect(q.c.in_hand() == 0, "a rail touched is no grind");
    grind(Career::kGrindTicks);
    expect(q.c.progress() == "1 OF 2 GRINDS" && q.c.landed({"50-50"}).empty() && q.c.in_hand() == 0, "one in a combo does not carry over");
    grind(Career::kGrindTicks);
    grind(Career::kGrindTicks);
    expect(one(q.c.landed({"50-50", "50-50"}), Event::kGot, kRowGrinds), "two in one do");
}

void test_crossed() {
    Play p;
    expect(!p.c.crossing(400), "free roam");
    p.run(kRowOver);
    expect(p.c.crossing(400) && !p.c.crossing(401), "the goal's own gap");
    (void)p.c.gap(400, false);
    expect(p.c.landed({"720 Ollie"}).empty(), "a gap rolled over with no combo is not kept for the next");
    (void)p.c.gap(400);
    expect(p.c.landed({"180 Melon"}).empty(), "too little spin");
    (void)p.c.gap(400);
    expect(one(p.c.landed({"360 Melon"}), Event::kGot, kRowOver), "one of the tricks that will do");
    Play q;
    q.run(kRowOver);
    (void)q.c.gap(400);
    expect(one(q.c.landed({"720 Ollie"}), Event::kGot, kRowOver), "or the other");
}

void test_stand_ins() {
    Goals none;
    apply_stand_ins(none);
    expect(none.empty(), "no goals");
    Goals g;
    g.levels.resize(kLevels);
    Goal& grinds = g.levels[1].goals[8];
    grinds.type = kGrindExtensions;
    grinds.argument = 4;
    Goal& other = g.levels[0].goals[8];   // a row that is not what the table takes it for
    other.type = kScore;
    other.name = "PEARS";
    Goal& set = g.levels[3].goals[15];
    set.type = kGapSet;
    set.name = "PEARS";
    apply_stand_ins(g);
    expect(grinds.argument == 4 && grinds.noun == "GRINDS" && grinds.hud == "4 GRINDS\nIN ONE COMBO", "the disc's number in this game's words");
    expect(other.name == "PEARS" && !other.crossed && other.hud.empty(), "another type is left alone");
    expect(set.name == "PEARS" && set.moves.size() == 3 && set.moves[2].gap == 2, "its triggers moved, its name kept");
}

void test_triggers() {
    std::vector<std::uint8_t> trg = {'_', 'T', 'R', 'G', 2, 0, 0, 0, 2, 0, 0, 0, 20, 0, 0, 0, 24, 0, 0, 0};
    const auto put = [&](std::initializer_list<int> words) {
        for (const int w : words) {
            trg.push_back(static_cast<std::uint8_t>(w & 0xff));
            trg.push_back(static_cast<std::uint8_t>(w >> 8));
        }
    };
    put({5, 0});                                                            // node 0, no trigger
    put({6, 1, 9, 0, 0x5678, 0x1234, 0xc9, 0, 1, 0, 700, 0xffff});          // node 1: a link, its checksum, "gap 700 closed by 1"
    expect(trg_gap_triggers(trg, 700) == std::vector<std::uint32_t>{0x12345678}, "the trigger of a gap");
    expect(trg_gap_triggers(trg, 701).empty() && trg_gap_triggers({}, 700).empty(), "none");
    trg.resize(trg.size() - 6);
    expect(trg_gap_triggers(trg, 700).empty(), "cut short");
}

void test_out_of_bounds() {
    Play p;
    expect(p.c.out_of_bounds().empty(), "free roam");
    p.run(kRowScore);
    expect(p.c.out_of_bounds().empty() && p.c.active() == kRowScore, "a score goal goes on");
    (void)p.c.end();
    p.run(kRowBig);
    expect(one(p.c.out_of_bounds(), Event::kFailed, kRowBig), "a one-combo score does not");
}

void test_text() {
    const auto lines = plain_lines("[SCORE]\n{%d,000 PTS!]\nWITH ^^|A^^|\n~HI] ^^|F D^^| THERE\n", 12);
    expect(lines.size() == 4 && lines[0] == "SCORE" && lines[1] == "12,000 PTS!" && lines[2] == "WITH" && lines[3] == "HI THERE", "plain lines");
    expect(plain_lines("", 0).empty(), "no text");
}

}  // namespace

int main() {
    test_icons();
    test_score();
    test_time_up_and_retry();
    test_combo_score();
    test_letters();
    test_tape_and_area();
    test_lacking();
    test_items_and_count();
    test_gaps();
    test_lips_and_grinds();
    test_crossed();
    test_stand_ins();
    test_triggers();
    test_out_of_bounds();
    test_text();
    std::printf("thps4_career: %s\n", g_failures == 0 ? "ok" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
