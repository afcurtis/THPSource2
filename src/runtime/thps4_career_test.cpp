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

enum Row { kRowScore = 0, kRowSkate = 1, kRowCombo = 2, kRowHigher = 3, kRowBig = 4, kRowPro = 5, kRowGap = 6, kRowItems = 7, kRowCount = 8, kRowSet = 9, kRowTrick = 10, kRowHorse = 11, kRowLips = 12, kRowGrinds = 13, kRowOver = 14, kRowContest = 15, kRowLate = 16, kRowLipsOwn = 17, kRowGrindsOwn = 18, kRowTape = 26, kRowAll = 27 };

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
    for (std::uint32_t k = 0; k < 5; ++k) {
        g.horse[0][k] = 1 + k;
    }
    row(kRowContest, kContest, 0, 10);
    g.judges[0][0] = 10000;
    g.judges[0][1] = 6000;
    g.judges[0][2] = 3000;
    g.bail[0][0] = 40;
    g.bail[0][1] = 5;
    row(kRowLate, kScore, 1, 10, 0, -2);
    row(kRowAll, kComplete, 0, 0);
    row(kRowTape, kTape, 0, 1);
    row(kRowLips, kLipExtensions, 2, 10);
    rows[kRowLips].noun = "LIPS";
    rows[kRowLips].touches = true;
    row(kRowGrinds, kGrindExtensions, 2, 10);
    rows[kRowGrinds].noun = "GRINDS";
    rows[kRowGrinds].touches = true;
    row(kRowLipsOwn, kLipExtensions, 2, 10);
    row(kRowGrindsOwn, kGrindExtensions, 2, 10);
    row(kRowOver, kTrickGap, 400, 10);
    rows[kRowOver].noun = "720|360 MELON";
    rows[kRowOver].crossed = true;
    return g;
}

std::vector<Powerup> icons() {
    std::vector<Powerup> out;
    for (int row = 0; row <= kRowGrindsOwn; ++row) {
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
    for (const std::uint8_t kind : {0x18, 0x1a}) {
        Powerup found;
        found.node = static_cast<std::uint16_t>(400 + kind);
        found.kind = kind;
        out.push_back(found);
    }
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
    expect(p.c.available(kRowScore) && !p.c.available(kRowHigher) && !p.c.available(kRowPro) && p.c.available(kRowGap) && p.c.available(kRowHorse) && p.c.available(kRowContest) && !p.c.available(kRowAll) && !p.c.available(kRowTape) && !p.c.available(28),
           "icons: what needs another goal and a pro's are hidden, the tape and 100% have none");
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

// the disc's own rows: extensions, all of them in one landed combo
void test_extensions() {
    Play p;
    p.t.grind_extensions = 7;   // (from before the goal)
    p.run(kRowGrindsOwn);
    p.t.grind = true;
    p.t.ticks = Career::kGrindTicks;
    (void)p.step();
    expect(p.c.in_hand() == 0, "a grind is no extension");
    ++p.t.grind_extensions;
    (void)p.step();
    expect(p.c.progress() == "1 OF 2 EXTENSIONS", "one, with a word of our own");
    expect(p.c.landed({"50-50"}).empty() && p.c.in_hand() == 0, "too few in the combo do not carry over");
    p.t.grind_extensions += 2;
    ++p.t.lip_extensions;
    (void)p.step();
    ++p.t.bails;
    (void)p.step();
    expect(p.c.landed({"50-50"}).empty(), "lost with a bail");
    p.t.grind_extensions += 2;
    (void)p.step();
    expect(one(p.c.landed({"50-50"}), Event::kGot, kRowGrindsOwn), "two in one combo");

    Play q;
    q.run(kRowLipsOwn);
    ++q.t.lip_extensions;
    (void)q.step();
    expect(q.c.landed({"Eggplant"}).empty() && q.c.counted() == 0, "lip tricks the same");
    q.t.lip_extensions += 2;
    (void)q.step();
    expect(one(q.c.landed({"Eggplant"}), Event::kGot, kRowLipsOwn), "in one");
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
    expect(one(q.c.landed({"720 {Ollie}"}), Event::kGot, kRowOver), "or the other, a special's braces and all");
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
    Goal& cones = g.levels[1].goals[19];
    cones.type = kTrickGap;
    cones.seconds = 30;
    Goal& fries = g.levels[1].goals[22];
    fries.type = kCollect;
    fries.seconds = 5;
    fries.hud = "PEARS";
    Goal& passage = g.levels[3].goals[9];
    passage.type = kTrickGap;
    passage.noun = "PEARS";
    apply_stand_ins(g);
    expect(cones.kind_off != 0 && cones.seconds == 30 && fries.seconds == 12 && fries.kind_off == 0 && fries.hud == "PEARS", "its gap's conditions, its time");
    expect(grinds.argument == 4 && grinds.noun == "GRINDS" && grinds.hud == "4 GRINDS\nIN ONE COMBO", "the disc's number in this game's words");
    expect(other.name == "PEARS" && !other.crossed && other.hud.empty(), "another type is left alone");
    expect(passage.noun == "PEARS" && passage.kind_off == 0x8 && passage.moves.size() == 1 && passage.moves[0].trigger == 1, "one line moved, and it may be crossed off the rail");
    expect(set.name == "PEARS" && set.moves.size() == 3 && set.moves[2].gap == 2, "its triggers moved, its name kept");

    // the disc's own goals: the trick and the count as they are, some lines and times easier; the one or the other by whether its tricks are there
    const auto disc = [] {
        Goals d;
        d.levels.resize(kLevels);
        Goal& ledge = d.levels[1].goals[8];
        ledge.type = kGrindExtensions;
        ledge.argument = 2;
        ledge.hud = "PEARS";
        Goal& basket = d.levels[1].goals[22];
        basket.type = kCollect;
        basket.seconds = 5;
        Goal& roof = d.levels[0].goals[21];
        roof.type = kTrickGap;
        roof.noun = "PEAR";
        Goal& tail = d.levels[1].goals[19];
        tail.type = kTrickGap;
        tail.noun = "{PEAR} FLIP";
        return d;
    };
    Goals own = disc(), old = disc();
    settle(own, true);
    settle(old, false);
    expect(own.disc_tricks && !old.disc_tricks, "which it is");
    expect(own.levels[1].goals[8].hud == "PEARS" && !own.levels[1].goals[8].touches && old.levels[1].goals[8].touches, "extensions, or grinds");
    expect(own.levels[1].goals[22].seconds == 12 && own.levels[0].goals[21].noun == "PEAR" && own.levels[0].goals[21].crossed, "out of reach: easier");
    expect(own.levels[1].goals[19].nouns()[0] == "PEAR FLIP" && own.levels[1].goals[19].nouns().size() == 3, "the marks out, the list's names for it");
    Goals nothing;
    settle(nothing, true);
    expect(nothing.empty() && !nothing.disc_tricks, "no goals");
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

bool has(const std::vector<Event>& events, Event::Kind kind) {
    for (const Event& e : events) {
        if (e.kind == kind) {
            return true;
        }
    }
    return false;
}

void test_horse() {
    Play p;
    p.run(kRowHorse);
    expect(std::string(p.c.word()) == "HORSE" && p.c.target(kRowHorse) == 1000 && p.c.beaten() == 0 && p.c.clock() < 630, "the first target");
    p.t.ticks = 100;
    (void)p.step();
    p.t.score = 1000;
    expect(one(p.step(), Event::kBeaten, kRowHorse) && p.c.target(kRowHorse) == 2000 && p.c.clock() == 630 && p.c.letters() == 0, "beaten: the next one, the clock anew");
    p.t.score = 2500;
    expect(one(p.step(), Event::kLetter, kRowHorse) && p.c.letters() == 1 && p.c.beaten() == 1 && p.c.clock() == 630, "too low: a letter, the same target");
    p.t.bails = 1;
    expect(one(p.step(), Event::kLetter, kRowHorse) && p.c.letters() == 3, "a fall");
    p.t.ticks = 10;
    expect(p.c.out_of_bounds().empty() && p.c.letters() == 3, "out of bounds with it: the same miss");
    p.t.ticks = 100;
    (void)p.step();
    expect(one(p.c.out_of_bounds(), Event::kLetter, kRowHorse) && p.c.letters() == 7, "out of bounds alone");
    p.t.ticks = 700;
    p.t.in_combo = true;
    expect(p.step().empty(), "time up waits for the combo");
    p.t.in_combo = false;
    expect(one(p.step(), Event::kLetter, kRowHorse) && p.c.letters() == 15 && p.c.clock() == 630, "time up");
    p.t.ticks = 100;
    p.t.score = 2600;
    const auto last = p.step();
    expect(last.size() == 2 && last[0].kind == Event::kLetter && last[1].kind == Event::kFailed && last[1].started && p.c.phase() == Phase::kFreeRoam && p.c.available(kRowHorse), "the fifth letter fails");

    Play q;
    q.run(kRowHorse);
    q.t.ticks = 100;
    std::vector<Event> events;
    for (int k = 1; k <= 5; ++k) {
        q.t.score += 1000 * k;
        events = q.step();
        expect(events.size() == 1 && events[0].kind == (k < 5 ? Event::kBeaten : Event::kGot), "all five in turn");
    }
    expect(q.c.got() == 1u << kRowHorse, "got");
}

void test_contest_rules() {
    const auto played = [](std::int64_t score, std::uint32_t bails, std::uint32_t seed) {
        Contest c;
        c.begin(g_goals, 0, seed);
        for (int heat = 0; heat < kHeats; ++heat) {
            c.judge(score, bails);
        }
        return c;
    };
    for (std::uint32_t seed = 1; seed < 40; ++seed) {
        const Contest best = played(100000, 0, seed), none = played(0, 0, seed);
        expect(best.over() && best.medal() == 3 && best.place() == 0 && best.at(0) == 0, "far over gold wins");
        expect(none.medal() == 0 && none.place() == kRiders - 1 && none.total(0) == 0, "nothing is last");
        const Contest falls = played(100000, 4, seed);
        expect(falls.score(0, 0) < best.score(0, 0) - 100, "falls cost");
        int sum = 0, dropped = 0;
        for (int j = 0; j < kJudges; ++j) {
            sum += best.dropped(j) ? 0 : best.marks(j);
            dropped += best.dropped(j) ? 1 : 0;
            expect(best.marks(j) >= 0 && best.marks(j) <= 999, "a mark's range");
        }
        expect(dropped == 2 && best.score(0, kHeats - 1) == sum / 3, "the highest and the lowest are dropped");
        for (int k = 1; k < kRiders; ++k) {
            expect(best.total(best.at(k - 1)) >= best.total(best.at(k)), "the table is sorted");
        }
        const int a = best.score(3, 0), b = best.score(3, 1), c = best.score(3, 2);
        expect(best.total(3) == a + b + c - (a < b ? (a < c ? a : c) : (b < c ? b : c)), "the best two of three");
    }
    Contest low;
    low.begin(g_goals, 0, 5);
    low.judge(1000, 0);
    const int small = low.score(0, 0);
    low.judge(5000, 0);
    expect(low.heat() == 2 && !low.over() && low.medal() == 0 && low.score(0, 1) > small, "more points, a better mark");
    low.judge(3000, 0);
    expect(low.over() && low.best_points() == 5000, "the better trick score of the two heats that count");
    Contest fallen;   // the highest trick score, judged lowest for its falls, is not one that counts
    fallen.begin(g_goals, 0, 5);
    fallen.judge(5000, 0);
    fallen.judge(5100, 200);
    fallen.judge(4900, 0);
    expect(fallen.score(0, 1) < fallen.score(0, 0) && fallen.score(0, 1) < fallen.score(0, 2) && fallen.best_points() == 5000, "the dropped heat's score is left out");
}

// a contest played to its end with the same score in each heat; the medal it gave
int contest(Play& p, std::int64_t score) {
    p.t.ticks = 100;
    std::vector<Event> events;
    for (int heat = 0; heat < kHeats; ++heat) {
        expect(p.c.contest().heat() == heat && p.c.lines(kRowContest, "HEAT %d")[0] == "HEAT " + std::to_string(heat + 1), "the heat's number");
        p.t.moving_off = true;
        p.t.score += score;
        (void)p.step();
        p.t.moving_off = false;
        expect(p.c.phase() == Phase::kRunning, "under way");
        events = p.c.end_heat();
        expect(one(events, Event::kHeat, kRowContest) && events[0].started && p.c.phase() == Phase::kJudged && p.c.end_heat().empty(), "judged");
        expect(p.press().empty() && p.c.phase() == Phase::kStandings, "then the table");
        events = p.press();
        if (heat + 1 < kHeats) {
            expect(events.size() == 2 && events[0].kind == Event::kPlace && events[1].kind == Event::kStart && p.c.phase() == Phase::kBriefing, "then the next heat");
            p.t.score = 0;
            (void)p.c.tick(p.t);
        }
    }
    expect(events.size() == 1 && !events[0].started && p.c.phase() == Phase::kFreeRoam, "over");
    expect(has(events, Event::kGot) == ((p.c.got() & (1u << kRowContest)) != 0), "got with gold only");
    return medal_got(p.c.got());
}

void test_contest() {
    Play p;
    p.run(kRowContest);
    expect(contest(p, 100000) == 3 && goal_points(p.c.got()) == 3 && goals_got(p.c.got()) == 1 && !p.c.available(kRowContest), "gold");

    Play none;
    none.run(kRowContest);
    expect(contest(none, 0) == 0 && none.c.got() == 0 && none.c.available(kRowContest) && none.c.last() == kRowContest, "no medal: the icon stays, a retry is there");

    bool seen[4] = {};
    for (std::uint32_t seed = 1; seed < 60; ++seed) {
        Play q;
        q.c.seed(seed);
        q.run(kRowContest);
        const int medal = contest(q, 6000);
        seen[medal] = true;
        expect(goal_points(q.c.got()) == medal, "a medal's points");
    }
    expect(seen[1] && seen[2], "silver and bronze");
    expect(goal_points(kBronzeBit | kSilverBit) == 2 && goal_points(kBronzeBit | kSilverBit | kGoldBit | 1u << kRowContest) == 3, "a better medal pays the difference");

    Play held;
    held.run(kRowContest);
    held.t.ticks = 700;
    held.t.in_combo = true;
    expect(held.step().empty(), "the heat waits for the combo");
    held.t.in_combo = false;
    expect(one(held.step(), Event::kHeat, kRowContest), "and is over by the clock");
    held.t.ticks = 2;
    expect(held.press().empty() && held.c.phase() == Phase::kJudged, "a page is not pressed away at once");
    expect(held.c.retry().size() == 3 && held.c.contest().heat() == 0 && held.c.phase() == Phase::kBriefing, "retry: from the first heat");
    expect(one(held.c.end(), Event::kEnded, kRowContest) && held.c.got() == 0, "ended by the player");
    held.run(kRowContest);
    for (int heat = 0; heat < kHeats; ++heat) {
        held.t.ticks = 100;
        held.t.moving_off = true;
        held.t.score = 100000;
        (void)held.step();
        held.t.moving_off = false;
        (void)held.c.end_heat();
        if (heat + 1 < kHeats) {
            (void)held.press();
            (void)held.press();
            held.t.score = 0;
            (void)held.step();
        }
    }
    expect(one(held.c.retry(), Event::kGot, kRowContest) && (held.c.got() & kGoldBit) != 0, "gold is kept, whatever the pause menu is asked for");
}

void test_pros() {
    Play p;
    p.c.elsewhere(99, false);
    expect(!p.c.pros_open() && !p.c.available(kRowPro), "99 goals");
    p.run(kRowScore);
    p.t.score = 5000;
    (void)p.step();
    expect(p.c.pros_open() && p.c.available(kRowPro) && !p.c.available(kRowLate), "the hundredth opens the pros' goals");
    p.t.score = 0;
    p.run(kRowPro);
    p.t.score = 1000;
    (void)p.step();
    expect(p.c.available(kRowLate) && pro_got(g_goals.levels[0], p.c.got()) && !pro_got(g_goals.levels[0], 1u << kRowLate), "a pro's goal the ones after");
    Play q;
    q.c.elsewhere(100, true);
    expect(q.c.available(kRowPro) && q.c.available(kRowLate), "with a pro's goal on another level");
}

void test_complete() {
    std::uint32_t wanted = 0;
    for (int row = 0; row < kRowAll; ++row) {
        const Goal& g = g_goals.levels[0].goals[row];
        wanted |= g.type != kEmpty && g.skater == -1 ? 1u << row : 0;
    }
    expect((wanted & (1u << kRowPro)) == 0, "a pro's goal is not wanted");
    Play p(0, wanted);
    expect(p.c.item_count() == 2 && p.c.item_index(424) == 0 && p.c.item_index(426) == 1 && p.c.item_index(300) == -1, "a level's items");
    expect(p.c.item(424).empty() && p.c.item(424).empty() && p.c.items() == 1 && p.c.item(300).empty(), "one of two");
    expect(one(p.c.item(426), Event::kGot, kRowAll) && p.c.items() == 3 && p.c.item(426).empty(), "the last item: 100%");
    Play q(0, wanted & ~(1u << kRowTape));
    q.c.taken(3);
    const auto events = q.c.tape();
    expect(events.size() == 2 && events[0].row == kRowTape && events[1].row == kRowAll && events[1].kind == Event::kGot, "or the last goal");
}

void test_text() {
    const auto lines = plain_lines("[SCORE]\n{%d,000 PTS!]\nWITH ^^|A^^|\n~HI] ^^|F D^^| THERE\n", 12);
    expect(lines.size() == 4 && lines[0] == "SCORE" && lines[1] == "12,000 PTS!" && lines[2] == "WITH" && lines[3] == "HI THERE", "plain lines");
    expect(plain_lines("", 0).empty(), "no text");
    const auto shown = plain_lines("GRIND ^^|F M A^^|\n[R1 R1] OR ^^|K^^| R12\n", 0, [](const std::string& group) { return group == "K" ? std::string() : "<" + group + ">"; });
    expect(shown.size() == 2 && shown[0] == "GRIND <F M A>" && shown[1] == "<R1> <R1> OR R12", "buttons shown");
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
    test_extensions();
    test_crossed();
    test_stand_ins();
    test_triggers();
    test_out_of_bounds();
    test_horse();
    test_contest_rules();
    test_contest();
    test_pros();
    test_complete();
    test_text();
    std::printf("thps4_career: %s\n", g_failures == 0 ? "ok" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
