// The trophies (plans trophies.md): every one with its set, grade, words, emblem and rule. The launcher's Trophies page and the game (OT_TROPHIES) read this one
// table; trophy_world.hpp says what a rule means, trophies.hpp keeps the log.
//
// Ids are for ever: the player's Saves\trophies.tsv names them. A trophy may get another name, words, place or number, never another id, and a dropped id is not
// used again. The order is the page's "The list". Nothing of the THPS3 or THPS4 discs is here: a gap of theirs is an id (its name, {gap} in the words, comes from
// the player's import), a goal its row.
//
// In the words: {gap} the gap's name, {cannonball} the trick the THPS4 goals ask for in this install (Cannonball, or its stand-in), {50 m} and {42.195 km} a
// distance in the player's units.
#pragma once

#include "launcher/stats.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace opentony::trophies {

enum class Set { Skater, Thps1, Thps2, Thps3, Thps4 };
inline constexpr int kSetCount = 5;
inline constexpr const char* kSetNames[kSetCount] = {"Skater", "THPS1", "THPS2", "THPS3", "THPS4"};
enum class Grade { Bronze, Silver, Gold, Platinum };
inline constexpr int kGradeCount = 4;
inline constexpr const char* kGradeNames[kGradeCount] = {"Bronze", "Silver", "Gold", "Platinum"};

// what the cup's plate shows (trophy_art.hpp draws them): Gap an arrow over a gap, Chain a long combo, Flame a big one, Pin a map pin
enum class Emblem {
    Board, Wheel, Rail, Ramp, Wing, Wall, Lip, Flame, Star, Chain, Gap, Stopwatch, Tape, Letters, Medal, Cash, Pin, Moon, Bandage, Crown, Badge, Web, Bird, Boombox,
    Pizza, Valve, Key, Plane, Fish
};
inline constexpr int kEmblemCount = static_cast<int>(Emblem::Fish) + 1;

// a visit's numbers (stats.tsv): the counters up to Cash, then the records
enum class Stat {
    Perfect, Switched, Specials, Tricks, Distance, Bails, Points, Cash,
    LongestLine, LineSpecials, LineGaps, LineDistinct, LineKinds, BailedLine, GrindMillis, ManualMillis, GrindDistance, HighestAir, BiggestDrop, CleanMillis, BestCombo
};
inline constexpr int kStatCount = static_cast<int>(Stat::BestCombo) + 1;
inline constexpr int kFirstRecord = static_cast<int>(Stat::LongestLine);
inline constexpr const char* kStatKeys[kStatCount] = {
    "perfect", "switch", "specials", "tricks", "dist", "bails", "points", "cash",
    "longest_line", "line_specials", "line_gaps", "line_distinct", "line_kinds", "bailed_line", "longest_grind_ms", "longest_manual_ms", "longest_grind_dist",
    "highest_air", "biggest_drop", "longest_clean_ms", "best_combo"};

enum class Kind {
    WholeSet,      // every other trophy of the set is in the log
    Visits,        // `target` visits
    Sum,           // a counter over all visits
    Best,          // a record, or a counter of one visit
    Trick,         // a special landed `target` times
    EachTrick,     // each of the named specials landed
    InOneVisit,    // each of them in one visit
    OfKind,        // tricks of a TrickKind landed
    Different,     // different tricks landed (Tricks)
    Days,          // different days skated on
    StartHour,     // a visit begun from hour `number` to hour `number_to`
    Skaters,       // the skaters of the range who have skated `number` ms each
    Levels,        // the levels visited
    Score,         // a run's score (career and single runs)
    Combo,
    EachMoves,     // the movesets with a combo of `number` points
    SpeedRunUnder, // a 100% speed run in less than `target` ms
    SpeedRuns,     // the levels with a speed run (`flag`: a 100% one)
    Medal,         // the best medal of a contest
    Golds,         // the contests won with gold
    Gap,           // each of the named gaps of a level
    GapId,         // an imported level's gap
    Gaps,          // different gaps found
    AllGaps,       // levels with every gap found
    Goals,         // the levels with goal `number` got
    GoalSkaters,   // the skaters who got it
    Career,        // the goals of the levels one skater has
    ProGoals       // different goals of THPS4's pros
};
enum class Tricks { Ordinary, Grinds, Specials };

inline constexpr std::uint64_t kAnyLevel = ~std::uint64_t{0};
inline constexpr int kAnySkater = -1;
inline constexpr int kHorseGoal = 100;   // THPS4's HORSE goal, whose row is not the same on every level
inline constexpr int kBronze = 1, kSilver = 2, kGold = 3;   // stats.hpp medal_rank

// Data, not code: a kind and its numbers. Levels are a bit each, by scores.hpp's level numbers
struct Rule {
    Kind kind = Kind::WholeSet;
    std::int64_t target = 1;
    std::uint64_t levels = kAnyLevel;
    int skater = kAnySkater;      // the first of the range skater..skater_to
    int skater_to = kAnySkater;
    int number = 0;               // a goal, a gap id, an hour, ms, a TrickKind, a Tricks
    int number_to = 0;
    Stat stat = Stat::Tricks;
    bool flag = false;
    int moves = 0;                // only what was done with that game's moves, 1..4; 0 any
    bool zero_stats = false;      // only what was done with every stat at 0 and no deck bonus
    std::array<const char*, 3> names{};   // tricks as TRICKS.BIN has them, gaps as gap_names.hpp has them without the brackets
};

struct Trophy {
    const char* id;
    Set set;
    Grade grade;
    const char* name;
    const char* words;
    Emblem emblem;
    Rule rule;
};

namespace rules {

constexpr std::uint64_t on(std::initializer_list<int> levels) {
    std::uint64_t out = 0;
    for (const int level : levels) {
        out |= std::uint64_t{1} << level;
    }
    return out;
}
constexpr std::uint64_t span(int first, int last) {
    std::uint64_t out = 0;
    for (int level = first; level <= last; ++level) {
        out |= std::uint64_t{1} << level;
    }
    return out;
}
constexpr int count(std::uint64_t bits) {
    int n = 0;
    for (; bits != 0; bits &= bits - 1) {
        ++n;
    }
    return n;
}
constexpr std::array<const char*, 3> three(std::initializer_list<const char*> names) {
    std::array<const char*, 3> out{};
    std::size_t k = 0;
    for (const char* name : names) {
        out[k++] = name;
    }
    return out;
}
constexpr Rule make(Kind kind, std::int64_t target, std::uint64_t levels = kAnyLevel, int skater = kAnySkater, int skater_to = kAnySkater, int number = 0) {
    Rule r;
    r.kind = kind;
    r.target = target;
    r.levels = levels;
    r.skater = skater;
    r.skater_to = skater_to == kAnySkater ? skater : skater_to;
    r.number = number;
    return r;
}
constexpr Rule with(Rule r, std::initializer_list<const char*> names) {
    r.names = three(names);
    return r;
}
constexpr Rule with(Rule r, Stat stat) {
    r.stat = stat;
    return r;
}

inline constexpr std::uint64_t kThps1Career = on({14, 15, 16, 18, 19, 21}), kThps2Career = on({0, 1, 3, 4, 6}), kThps3Career = on({23, 24, 26, 27, 29}), kThps4Career = span(32, 38);

constexpr Rule whole_set() { return make(Kind::WholeSet, 1); }
constexpr Rule visits(int n) { return make(Kind::Visits, n); }
constexpr Rule sum(Stat stat, std::int64_t n, int skater = kAnySkater) { return with(make(Kind::Sum, n, kAnyLevel, skater), stat); }
constexpr Rule best(Stat stat, std::int64_t n) { return with(make(Kind::Best, n), stat); }
constexpr Rule trick(const char* name, int n, int skater, std::uint64_t levels = kAnyLevel) { return with(make(Kind::Trick, n, levels, skater), {name}); }
constexpr Rule each_trick(std::initializer_list<const char*> names, int skater) {
    return with(make(Kind::EachTrick, static_cast<std::int64_t>(names.size()), kAnyLevel, skater), names);
}
constexpr Rule in_one_visit(std::initializer_list<const char*> names, int skater) {
    return with(make(Kind::InOneVisit, static_cast<std::int64_t>(names.size()), kAnyLevel, skater), names);
}
constexpr Rule of_kind(opentony::stats::TrickKind kind, int n) { return make(Kind::OfKind, n, kAnyLevel, kAnySkater, kAnySkater, static_cast<int>(kind)); }
constexpr Rule different(Tricks which, int n) { return make(Kind::Different, n, kAnyLevel, kAnySkater, kAnySkater, static_cast<int>(which)); }
constexpr Rule days(int n) { return make(Kind::Days, n); }
constexpr Rule start_hour(int from, int to) {
    Rule r = make(Kind::StartHour, 1, kAnyLevel, kAnySkater, kAnySkater, from);
    r.number_to = to;
    return r;
}
constexpr Rule skaters(int first, int last, int ms) { return make(Kind::Skaters, last - first + 1, kAnyLevel, first, last, ms); }
constexpr Rule levels(std::uint64_t which) { return make(Kind::Levels, count(which), which); }
constexpr Rule score(std::int64_t n, std::uint64_t levels = kAnyLevel, int skater = kAnySkater, int skater_to = kAnySkater) {
    return make(Kind::Score, n, levels, skater, skater_to);
}
constexpr Rule combo(std::int64_t n) { return make(Kind::Combo, n); }
constexpr Rule each_moves(int n) { return make(Kind::EachMoves, 4, kAnyLevel, kAnySkater, kAnySkater, n); }
// the rule, for one game's moves alone; for zero stats alone
constexpr Rule with_moves(int game, Rule r) {
    r.moves = game;
    return r;
}
constexpr Rule zero_stats(Rule r) {
    r.zero_stats = true;
    return r;
}
constexpr Rule speed_run_under(int level, int ms) { return make(Kind::SpeedRunUnder, ms, on({level})); }
constexpr Rule speed_runs(std::uint64_t levels, int n, bool all_goals = false) {
    Rule r = make(Kind::SpeedRuns, n, levels);
    r.flag = all_goals;
    return r;
}
constexpr Rule medal(int level, int rank) { return make(Kind::Medal, rank, on({level})); }
constexpr Rule golds(std::uint64_t levels) { return make(Kind::Golds, count(levels), levels); }
constexpr Rule gap(int level, std::initializer_list<const char*> names, int skater = kAnySkater) {
    return with(make(Kind::Gap, static_cast<std::int64_t>(names.size()), on({level}), skater), names);
}
constexpr Rule gap_id(int id) { return make(Kind::GapId, 1, kAnyLevel, kAnySkater, kAnySkater, id); }
constexpr Rule gaps(int n, std::uint64_t levels) { return make(Kind::Gaps, n, levels); }
constexpr Rule all_gaps(std::uint64_t levels, int n) { return make(Kind::AllGaps, n, levels); }
constexpr Rule goals(std::uint64_t levels, int number, int n = 0) { return make(Kind::Goals, n > 0 ? n : count(levels), levels, kAnySkater, kAnySkater, number); }
constexpr Rule goal(int level, int number) { return goals(on({level}), number); }
constexpr Rule goal_skaters(int level, int number, int n) { return make(Kind::GoalSkaters, n, on({level}), kAnySkater, kAnySkater, number); }
constexpr Rule career(std::uint64_t levels, int n) { return make(Kind::Career, n, levels); }
constexpr Rule pro_goals(int n) { return make(Kind::ProGoals, n, kThps4Career); }

inline constexpr Trophy kRows[] = {
    // Skater
    {"sk.linked_up", Set::Skater, Grade::Bronze, "Linked Up", "Land a 10,000 point combo.", Emblem::Flame,
     combo(10'000)},
    {"sk.combination_lock", Set::Skater, Grade::Bronze, "Combination Lock", "Land a 50,000 point combo.", Emblem::Flame,
     combo(50'000)},
    {"sk.six_figures", Set::Skater, Grade::Silver, "Six Figures", "Land a 100,000 point combo.", Emblem::Flame,
     combo(100'000)},
    {"sk.quarter_pounder", Set::Skater, Grade::Silver, "Quarter Pounder", "Land a 250,000 point combo.", Emblem::Flame,
     combo(250'000)},
    {"sk.one_breath", Set::Skater, Grade::Gold, "Half a Million, One Breath", "Land a 500,000 point combo.", Emblem::Flame,
     combo(500'000)},
    {"sk.on_the_board", Set::Skater, Grade::Bronze, "On the Board", "Score 50,000 in one run.", Emblem::Board,
     score(50'000)},
    {"sk.crowd_pleaser", Set::Skater, Grade::Silver, "Crowd Pleaser", "Score 250,000 in one run.", Emblem::Board,
     score(250'000)},
    {"sk.seven_figures", Set::Skater, Grade::Gold, "Seven-Figure Deal", "Score 1,000,000 in one run.", Emblem::Board,
     score(1'000'000)},
    {"sk.run_on", Set::Skater, Grade::Bronze, "Run-On Sentence", "Land 10 tricks in one combo.", Emblem::Chain,
     best(Stat::LongestLine, 10)},
    {"sk.filibuster", Set::Skater, Grade::Silver, "Filibuster", "Land 20 tricks in one combo.", Emblem::Chain,
     best(Stat::LongestLine, 20)},
    {"sk.never_ending", Set::Skater, Grade::Gold, "The Never-Ending Story", "Land 30 tricks in one combo.", Emblem::Chain,
     best(Stat::LongestLine, 30)},
    {"sk.show_off", Set::Skater, Grade::Bronze, "Show-Off", "Land 2 specials in one combo.", Emblem::Star,
     best(Stat::LineSpecials, 2)},
    {"sk.greatest_hits", Set::Skater, Grade::Silver, "Greatest Hits", "Land 4 specials in one combo.", Emblem::Star,
     best(Stat::LineSpecials, 4)},
    {"sk.connect_four", Set::Skater, Grade::Silver, "Connect Four", "Hit 4 gaps in one combo.", Emblem::Gap,
     best(Stat::LineGaps, 4)},
    {"sk.no_repeats", Set::Skater, Grade::Silver, "No Repeats", "Land a combo with 12 different tricks in it.", Emblem::Chain,
     best(Stat::LineDistinct, 12)},
    {"sk.so_close", Set::Skater, Grade::Bronze, "So Close", "Bail out of a combo of 12 tricks or more.", Emblem::Bandage,
     best(Stat::BailedLine, 12)},
    {"sk.slow_burn", Set::Skater, Grade::Bronze, "Slow Burn", "Hold one grind for 3 seconds.", Emblem::Rail,
     best(Stat::GrindMillis, 3000)},
    {"sk.rail_baron", Set::Skater, Grade::Silver, "Rail Baron", "Hold one grind for 6 seconds.", Emblem::Rail,
     best(Stat::GrindMillis, 6000)},
    {"sk.wheelie_good", Set::Skater, Grade::Silver, "Wheelie Good", "Hold one manual for 8 seconds.", Emblem::Wheel,
     best(Stat::ManualMillis, 8000)},
    {"sk.end_of_the_line", Set::Skater, Grade::Silver, "End of the Line", "Grind {50 m} without leaving the rail.", Emblem::Rail,
     best(Stat::GrindDistance, 14'550)},
    {"sk.low_orbit", Set::Skater, Grade::Silver, "Low Orbit", "Rise {6 m} above your take-off.", Emblem::Wing,
     best(Stat::HighestAir, 1746)},
    {"sk.knees_of_steel", Set::Skater, Grade::Silver, "Knees of Steel", "Drop {8 m} and ride away.", Emblem::Wing,
     best(Stat::BiggestDrop, 2328)},
    {"sk.squeaky_clean", Set::Skater, Grade::Bronze, "Squeaky Clean", "Skate 3 minutes without a bail.", Emblem::Board,
     best(Stat::CleanMillis, 180'000)},
    {"sk.untouchable", Set::Skater, Grade::Silver, "Untouchable", "Skate 10 minutes without a bail.", Emblem::Board,
     best(Stat::CleanMillis, 600'000)},
    {"sk.textbook", Set::Skater, Grade::Bronze, "Textbook", "Make 1,000 perfect landings.", Emblem::Board,
     sum(Stat::Perfect, 1000)},
    {"sk.wrong_foot", Set::Skater, Grade::Silver, "Wrong Foot Forward", "Land 5,000 tricks switch.", Emblem::Wheel,
     sum(Stat::Switched, 5000)},
    {"sk.chefs_special", Set::Skater, Grade::Silver, "Chef's Special", "Land 500 specials.", Emblem::Star,
     sum(Stat::Specials, 500)},
    {"sk.vocabulary", Set::Skater, Grade::Silver, "Vocabulary Test", "Land 45 different ordinary tricks.", Emblem::Letters,
     different(Tricks::Ordinary, 45)},
    {"sk.grind_school", Set::Skater, Grade::Silver, "Grind School", "Land every grind there is, frontside and backside.", Emblem::Rail,
     different(Tricks::Grinds, 26)},
    {"sk.secret_menu", Set::Skater, Grade::Silver, "Secret Menu", "Land 25 different specials.", Emblem::Star,
     different(Tricks::Specials, 25)},
    {"sk.lip_service", Set::Skater, Grade::Bronze, "Lip Service", "Land 50 lip tricks.", Emblem::Lip,
     of_kind(opentony::stats::TrickKind::lip, 50)},
    {"sk.off_the_wall", Set::Skater, Grade::Bronze, "Off the Wall", "Land 250 wall rides.", Emblem::Wall,
     of_kind(opentony::stats::TrickKind::wall, 250)},
    {"sk.ten_thousand", Set::Skater, Grade::Silver, "Ten Thousand Tries", "Land 10,000 tricks.", Emblem::Board,
     sum(Stat::Tricks, 10'000)},
    {"sk.marathon", Set::Skater, Grade::Bronze, "Marathon", "Skate {42.195 km} in all.", Emblem::Pin,
     sum(Stat::Distance, 12'278'745)},
    {"sk.road_rash", Set::Skater, Grade::Bronze, "Road Rash", "Bail 100 times.", Emblem::Bandage,
     sum(Stat::Bails, 100)},
    {"sk.frequent_patient", Set::Skater, Grade::Silver, "Frequent Patient", "Bail 1,000 times.", Emblem::Bandage,
     sum(Stat::Bails, 1000)},
    {"sk.hundred_million", Set::Skater, Grade::Gold, "The Hundred Million Club", "Score 100,000,000 points in all.", Emblem::Crown,
     sum(Stat::Points, 100'000'000)},
    {"sk.regular", Set::Skater, Grade::Bronze, "Regular", "Skate on 10 different days.", Emblem::Pin,
     days(10)},
    {"sk.midnight", Set::Skater, Grade::Bronze, "Midnight Session", "Start a session between midnight and 4 in the morning.", Emblem::Moon,
     start_hour(0, 3)},
    {"sk.mind_the_gap", Set::Skater, Grade::Bronze, "Mind the Gap", "Find 50 different gaps.", Emblem::Gap,
     gaps(50, kAnyLevel)},
    {"sk.gap_collector", Set::Skater, Grade::Silver, "Gap Collector", "Find 150 different gaps.", Emblem::Gap,
     gaps(150, kAnyLevel)},
    {"sk.gap_hoarder", Set::Skater, Grade::Gold, "Gap Hoarder", "Find 300 different gaps.", Emblem::Gap,
     gaps(300, kAnyLevel)},
    {"sk.against_the_clock", Set::Skater, Grade::Bronze, "Against the Clock", "Finish a speed run.", Emblem::Stopwatch,
     speed_runs(kAnyLevel, 1)},
    {"sk.roll_call", Set::Skater, Grade::Silver, "Roll Call", "Skate for a minute with each of the 13 pros.", Emblem::Crown,
     skaters(0, 12, 60'000)},
    {"sk.nine_hundred", Set::Skater, Grade::Silver, "Nine Hundred and Counting", "As Tony Hawk, land The 900 ten times.", Emblem::Star,
     trick("the 900", 10, 0)},
    {"sk.both_ways", Set::Skater, Grade::Bronze, "Both Ways", "As Bob Burnquist, land 100 tricks switch.", Emblem::Wheel,
     sum(Stat::Switched, 100, 1)},
    {"sk.cab_fare", Set::Skater, Grade::Bronze, "Cab Fare", "As Steve Caballero, land the FS 540 five times.", Emblem::Star,
     trick("fs 540", 5, 2)},
    {"sk.city_bird", Set::Skater, Grade::Bronze, "Bird Over Manhattan", "As Kareem Campbell, land the Ghetto Bird in NY City.", Emblem::Bird,
     trick("ghetto bird", 1, 3, on({3}))},
    {"sk.great_dane", Set::Skater, Grade::Bronze, "The Great Dane", "As Rune Glifberg, land the Christ Air in Marseille.", Emblem::Wing,
     trick("christ air", 1, 4, on({2}))},
    {"sk.extra_cheese", Set::Skater, Grade::Bronze, "Extra Cheese", "As Eric Koston, land the Pizza Guy five times.", Emblem::Pizza,
     trick("pizza guy", 5, 5)},
    {"sk.heavy_hitter", Set::Skater, Grade::Bronze, "Heavy Hitter", "As Bucky Lasek, land The Big Hitter five times.", Emblem::Star,
     trick("the big hitter", 5, 6)},
    {"sk.freestyle", Set::Skater, Grade::Silver, "Freestyle Is Not Dead", "As Rodney Mullen, land all three of his own specials in one visit to a level.", Emblem::Star,
     in_one_visit({"nollieflip underflip", "heelflip darkslide", "casper to 360 flip"}, 7)},
    {"sk.boombox", Set::Skater, Grade::Bronze, "Bring the Boombox", "As Chad Muska, clear Muska's Gap in Venice Beach.", Emblem::Boombox,
     gap(4, {"MUSKA'S GAP"}, 8)},
    {"sk.the_boss", Set::Skater, Grade::Bronze, "Like a Boss", "As Andrew Reynolds, land the Triple Heelflip and the Hardflip Late Flip in one visit to a level.", Emblem::Star,
     in_one_visit({"triple heelflip", "hardflip late flip"}, 9)},
    {"sk.dark_side", Set::Skater, Grade::Bronze, "The Dark Side", "As Geoff Rowley, land the Rowley Darkslide ten times.", Emblem::Star,
     trick("rowley darkslide", 10, 10)},
    {"sk.house_call", Set::Skater, Grade::Bronze, "House Call", "As Elissa Steamer, land the Hospital Flip five times.", Emblem::Star,
     trick("hospital flip", 5, 11)},
    {"sk.the_leap", Set::Skater, Grade::Silver, "He Actually Made It", "As Jamie Thomas, clear the Leap of Faith in School II.", Emblem::Gap,
     gap(1, {"LEAP OF FAITH!!!"}, 12)},
    {"sk.officer_down", Set::Skater, Grade::Bronze, "Officer Down", "As Officer Dick, bail 50 times.", Emblem::Badge,
     sum(Stat::Bails, 50, 17)},
    {"sk.at_ease", Set::Skater, Grade::Bronze, "At Ease, Private", "As Private Carrera, land the Double Splits and the Ho Ho Handplant.", Emblem::Star,
     each_trick({"double splits", "ho ho handplant"}, 18)},
    {"sk.spider_sense", Set::Skater, Grade::Silver, "Friendly Neighbourhood Skater", "As Spider-Man, find the Wall Crawler gap in Marseille.", Emblem::Web,
     gap(2, {"WALL CRAWLER"}, 19)},
    {"sk.self_made", Set::Skater, Grade::Bronze, "Self-Made", "Score 100,000 in one run with a skater you created.", Emblem::Board,
     score(100'000, kAnyLevel, 13, 15)},
    {"sk.time_traveller", Set::Skater, Grade::Silver, "Time Traveller", "Land a 100,000 point combo with each of the four movesets.", Emblem::Stopwatch,
     each_moves(100'000)},
    {"sk.zero_hero", Set::Skater, Grade::Silver, "Zero Hero", "With zero stats, land a 50,000 point combo.", Emblem::Flame,
     zero_stats(combo(50'000))},
    {"sk.bare_minimum", Set::Skater, Grade::Silver, "Bare Minimum", "With zero stats, score 100,000 in one run.", Emblem::Board,
     zero_stats(score(100'000))},
    {"sk.something_from_nothing", Set::Skater, Grade::Gold, "Something from Nothing", "With zero stats, score 200,000 in one run.", Emblem::Crown,
     zero_stats(score(200'000))},
    {"sk.gravity_wins", Set::Skater, Grade::Bronze, "Gravity Wins", "With zero stats, bail 25 times.", Emblem::Bandage,
     zero_stats(sum(Stat::Bails, 25))},
    {"sk.participation", Set::Skater, Grade::Bronze, "Participation Trophy", "With zero stats, win a medal in any contest.", Emblem::Medal,
     zero_stats(make(Kind::Medal, kBronze))},
    {"sk.small_gap", Set::Skater, Grade::Silver, "Mind the Small Gap", "With zero stats, find 25 different gaps.", Emblem::Gap,
     zero_stats(gaps(25, kAnyLevel))},
    {"sk.skater_platinum", Set::Skater, Grade::Platinum, "Skater for Life", "Earn every other trophy in this set.", Emblem::Crown,
     whole_set()},
    // Thps1
    {"t1.boxed_in", Set::Thps1, Grade::Bronze, "Boxed In", "Warehouse: smash the boxes.", Emblem::Valve,
     goal(14, 3)},
    {"t1.language", Set::Thps1, Grade::Silver, "Language!", "Warehouse: clear the gap called Holy Shi...", Emblem::Gap,
     gap(14, {"HOLY SHI..."})},
    {"t1.where_it_began", Set::Thps1, Grade::Silver, "Where It All Began", "Score 200,000 in the Warehouse.", Emblem::Medal,
     score(200'000, on({14}))},
    {"t1.detention", Set::Thps1, Grade::Bronze, "Detention", "School: grind the five tables.", Emblem::Rail,
     goal(15, 3)},
    {"t1.late_for_class", Set::Thps1, Grade::Bronze, "Late for Class", "School: clear the Roof 2 Roof gap.", Emblem::Gap,
     gap(15, {"ROOF 2 ROOF GAP"})},
    {"t1.lost_shopper", Set::Thps1, Grade::Bronze, "You Are Here", "Mall: destroy the five directories.", Emblem::Pin,
     goal(16, 3)},
    {"t1.flying_leap", Set::Thps1, Grade::Silver, "Everything Must Go", "Mall: clear The Flying Leap.", Emblem::Gap,
     gap(16, {"THE FLYING LEAP"})},
    {"t1.windy_city", Set::Thps1, Grade::Bronze, "Windy City", "Win a medal at Skatepark Chicago.", Emblem::Medal,
     medal(17, kBronze)},
    {"t1.rafter_man", Set::Thps1, Grade::Bronze, "Rafter Man", "Skatepark Chicago: go over the rafters.", Emblem::Gap,
     gap(17, {"OVER THE RAFTERS"})},
    {"t1.cant_read", Set::Thps1, Grade::Bronze, "Can't Read, Won't Read", "Downtown: break the five No Skating signs.", Emblem::Badge,
     goal(18, 3)},
    {"t1.tunnel_vision", Set::Thps1, Grade::Bronze, "Tunnel Vision", "Downtown: find the secret tunnel's entrance.", Emblem::Pin,
     gap(18, {"SECRET TUNNEL ENTRANCE"})},
    {"t1.plumbers_mate", Set::Thps1, Grade::Bronze, "Plumber's Mate", "Downhill Jam: open the five valves.", Emblem::Valve,
     goal(19, 3)},
    {"t1.two_fifty", Set::Thps1, Grade::Silver, "Every Last Foot", "Downhill Jam: clear the 250 feet gap.", Emblem::Gap,
     gap(19, {"250 FEET"})},
    {"t1.snack_run", Set::Thps1, Grade::Silver, "Snack Run", "Burnside: land the Twinkie Transfer.", Emblem::Gap,
     gap(20, {"TWINKIE TRANSFER"})},
    {"t1.under_the_bridge", Set::Thps1, Grade::Silver, "Under the Bridge", "Win gold at Burnside.", Emblem::Medal,
     medal(20, kGold)},
    {"t1.officer_explain", Set::Thps1, Grade::Bronze, "Officer, I Can Explain", "Streets: wreck the five cop cars.", Emblem::Badge,
     goal(21, 3)},
    {"t1.paying_respects", Set::Thps1, Grade::Silver, "Paying Respects", "Streets: clear The Gonz Gap.", Emblem::Gap,
     gap(21, {"THE GONZ GAP"})},
    {"t1.phone_home", Set::Thps1, Grade::Bronze, "Phone Home", "Roswell: find the ET Grind.", Emblem::Rail,
     gap(22, {"ET GRIND"})},
    {"t1.area_fifty_fun", Set::Thps1, Grade::Silver, "Area Fifty-Fun", "Win gold at Roswell.", Emblem::Medal,
     medal(22, kGold)},
    {"t1.be_kind_rewind", Set::Thps1, Grade::Silver, "Be Kind, Rewind", "Find the hidden tape on all six THPS1 career levels.", Emblem::Tape,
     goals(on({14, 15, 16, 18, 19, 21}), 4)},
    {"t1.spelling_bee", Set::Thps1, Grade::Silver, "Spelling Bee", "Collect S-K-A-T-E on all six THPS1 career levels.", Emblem::Letters,
     goals(on({14, 15, 16, 18, 19, 21}), 2)},
    {"t1.triple_crown", Set::Thps1, Grade::Gold, "Triple Crown", "Win gold at Skatepark Chicago, Burnside and Roswell.", Emblem::Medal,
     golds(on({17, 20, 22}))},
    {"t1.original_recipe", Set::Thps1, Grade::Gold, "Original Recipe", "Get all 36 THPS1 career goals with one skater.", Emblem::Crown,
     career(kThps1Career, 36)},
    {"t1.no_manual", Set::Thps1, Grade::Gold, "No Manual Required", "Get all 36 THPS1 career goals with one skater and the THPS1 moveset, in Career or speed runs.", Emblem::Wheel,
     with_moves(1, career(kThps1Career, 36))},
    {"t1.back_to_the_future", Set::Thps1, Grade::Silver, "Back to the Future", "Get all 36 THPS1 career goals with one skater and the THPS4 moveset, in Career or speed runs.", Emblem::Stopwatch,
     with_moves(4, career(kThps1Career, 36))},
    {"t1.local_knowledge", Set::Thps1, Grade::Silver, "Local Knowledge", "Find every gap in any one THPS1 level.", Emblem::Gap,
     all_gaps(span(14, 22), 1)},
    {"t1.gap_historian", Set::Thps1, Grade::Gold, "Gap Historian", "Find 100 of THPS1's 141 gaps.", Emblem::Gap,
     gaps(100, span(14, 22))},
    {"t1.grand_tour", Set::Thps1, Grade::Bronze, "Grand Tour", "Skate all nine THPS1 levels.", Emblem::Pin,
     levels(span(14, 22))},
    {"t1.clocking_in", Set::Thps1, Grade::Silver, "Clocking In", "Finish a speed run on all six THPS1 career levels.", Emblem::Stopwatch,
     speed_runs(on({14, 15, 16, 18, 19, 21}), 6)},
    {"t1.thps1_platinum", Set::Thps1, Grade::Platinum, "Class of '99", "Earn every other THPS1 trophy.", Emblem::Crown,
     whole_set()},
    // Thps2
    {"t2.barrel_of_laughs", Set::Thps2, Grade::Bronze, "Barrel of Laughs", "Hangar: finish the Barrel Hunt.", Emblem::Valve,
     goal(0, 4)},
    {"t2.hangar_time", Set::Thps2, Grade::Silver, "Hangar Time", "Finish a 100% speed run of the Hangar in under 4 minutes.", Emblem::Stopwatch,
     speed_run_under(0, 240'000)},
    {"t2.bells", Set::Thps2, Grade::Bronze, "Saved by the Bells", "School II: wall ride the five bells.", Emblem::Wall,
     goal(1, 4)},
    {"t2.raising_the_roof", Set::Thps2, Grade::Bronze, "Raising the Roof", "School II: kickflip TC's Roof Gap.", Emblem::Ramp,
     goal(1, 6)},
    {"t2.field_trip", Set::Thps2, Grade::Silver, "Field Trip", "School II: clear the Carlsbad 11 Set.", Emblem::Gap,
     gap(1, {"CARLSBAD 11 SET"})},
    {"t2.vive_la_planche", Set::Thps2, Grade::Silver, "Vive la Planche", "Win gold in Marseille.", Emblem::Medal,
     medal(2, kGold)},
    {"t2.four_kinks", Set::Thps2, Grade::Bronze, "Kinks in the Plan", "Marseille: find the hidden 4 kink.", Emblem::Rail,
     gap(2, {"THE HIDDEN 4 KINK!"})},
    {"t2.token_gesture", Set::Thps2, Grade::Bronze, "Token Gesture", "NY City: collect the five subway tokens.", Emblem::Cash,
     goal(3, 5)},
    {"t2.art_critic", Set::Thps2, Grade::Bronze, "Everyone's a Critic", "NY City: 50-50 Joey's sculpture.", Emblem::Rail,
     goal(3, 6)},
    {"t2.to_the_bridge", Set::Thps2, Grade::Silver, "Take It to the Bridge", "NY City: find the gap of that name.", Emblem::Gap,
     gap(3, {"TAKE IT TO THE BRIDGE"})},
    {"t2.excuse_me_sir", Set::Thps2, Grade::Bronze, "Excuse Me, Sir", "Venice Beach: ollie the Magic Bum five times.", Emblem::Board,
     goal(4, 4)},
    {"t2.balancing_act", Set::Thps2, Grade::Silver, "Balancing Act", "Venice Beach: grind The High Wire.", Emblem::Rail,
     gap(4, {"THE HIGH WIRE"})},
    {"t2.sunset_session", Set::Thps2, Grade::Silver, "Sunset Session", "Score 400,000 in Venice Beach.", Emblem::Board,
     score(400'000, on({4}))},
    {"t2.ventura_highway", Set::Thps2, Grade::Silver, "Ventura Highway", "Win gold at Skatestreet.", Emblem::Medal,
     medal(5, kGold)},
    {"t2.key_master", Set::Thps2, Grade::Bronze, "Key Master", "Skatestreet: find both secret area keys.", Emblem::Key,
     gap(5, {"VAN SECRET AREA KEY", "RAIL SECRET AREA KEY"})},
    {"t2.plumbing_problem", Set::Thps2, Grade::Bronze, "Plumbing Problem", "Philadelphia: drain the fountain.", Emblem::Valve,
     goal(6, 4)},
    {"t2.captain_obvious", Set::Thps2, Grade::Bronze, "Captain Obvious", "Philadelphia: clear the World's Most Obvious Gap.", Emblem::Gap,
     gap(6, {"WORLDS MOST OBVIOUS GAP"})},
    {"t2.death_from_above", Set::Thps2, Grade::Silver, "Death from Above", "Philadelphia: land the gap of that name.", Emblem::Gap,
     gap(6, {"DEATH FROM ABOVE"})},
    {"t2.by_the_horns", Set::Thps2, Grade::Silver, "By the Horns", "Win gold at The Bullring.", Emblem::Medal,
     medal(7, kGold)},
    {"t2.ole", Set::Thps2, Grade::Silver, "Olé!", "The Bullring: land Way to Go Gringo.", Emblem::Gap,
     gap(7, {"WAY TO GO GRINGO!!!"})},
    {"t2.the_chopper", Set::Thps2, Grade::Silver, "Get to the Chopper", "Chopper Drop: find all nine gaps.", Emblem::Gap,
     gaps(9, on({8}))},
    {"t2.halfway_to_heaven", Set::Thps2, Grade::Silver, "Halfway to Heaven", "Skatepark Heaven: find 35 gaps.", Emblem::Gap,
     gaps(35, on({9}))},
    {"t2.house_guest", Set::Thps2, Grade::Bronze, "House Guest", "Skatepark Heaven: drop in on Tony.", Emblem::Ramp,
     gap(9, {"DROPPING IN ON TONY"})},
    {"t2.directors_cut", Set::Thps2, Grade::Silver, "Director's Cut", "Find the secret tape on all five THPS2 career levels.", Emblem::Tape,
     goals(on({0, 1, 3, 4, 6}), 8)},
    {"t2.sick_note", Set::Thps2, Grade::Silver, "Sick Note", "Beat the Sick score on all five THPS2 career levels.", Emblem::Flame,
     goals(on({0, 1, 3, 4, 6}), 2)},
    {"t2.cash_in_hand", Set::Thps2, Grade::Silver, "Cash in Hand", "Earn $100,000 in career.", Emblem::Cash,
     sum(Stat::Cash, 100'000)},
    {"t2.medal_detector", Set::Thps2, Grade::Gold, "Medal Detector", "Win gold in Marseille, Skatestreet and The Bullring.", Emblem::Medal,
     golds(on({2, 5, 7}))},
    {"t2.turning_pro", Set::Thps2, Grade::Gold, "Turning Pro", "Get all 50 THPS2 career goals with one skater.", Emblem::Crown,
     career(kThps2Career, 50)},
    {"t2.manual_labour", Set::Thps2, Grade::Gold, "Manual Labour", "Get all 50 THPS2 career goals with one skater and the THPS2 moveset, in Career or speed runs.", Emblem::Wheel,
     with_moves(2, career(kThps2Career, 50))},
    {"t2.humble_beginnings", Set::Thps2, Grade::Silver, "Humble Beginnings", "With zero stats, get all ten Hangar goals with one skater, in Career or speed runs.", Emblem::Crown,
     zero_stats(career(on({0}), 10))},
    {"t2.natural_talent", Set::Thps2, Grade::Gold, "Natural Talent", "With zero stats, win gold in Marseille, Skatestreet and The Bullring.", Emblem::Medal,
     zero_stats(golds(on({2, 5, 7})))},
    {"t2.team_rider", Set::Thps2, Grade::Silver, "Team Rider", "Complete the Hangar 100% with five different skaters.", Emblem::Crown,
     goal_skaters(0, 9, 5)},
    {"t2.five_star", Set::Thps2, Grade::Silver, "Five-Star Getaway", "Finish a 100% speed run on all five THPS2 career levels.", Emblem::Stopwatch,
     speed_runs(on({0, 1, 3, 4, 6}), 5, true)},
    {"t2.gap_encyclopedia", Set::Thps2, Grade::Gold, "Gap Encyclopedia", "Find 200 of THPS2's 366 gaps.", Emblem::Gap,
     gaps(200, span(0, 9))},
    {"t2.road_trip", Set::Thps2, Grade::Bronze, "Road Trip", "Skate all ten THPS2 levels.", Emblem::Pin,
     levels(span(0, 9))},
    {"t2.thps2_platinum", Set::Thps2, Grade::Platinum, "Class of 2000", "Earn every other THPS2 trophy.", Emblem::Crown,
     whole_set()},
    // Thps3
    {"t3.pressure_relief", Set::Thps3, Grade::Bronze, "Pressure Relief", "Foundry: unjam the valves.", Emblem::Valve,
     goal(23, 4)},
    {"t3.human_cannonball", Set::Thps3, Grade::Bronze, "Human Cannonball", "Foundry: do a Rocket Air over the halfpipe.", Emblem::Ramp,
     goal(23, 6)},
    {"t3.heavy_metal", Set::Thps3, Grade::Silver, "Heavy Metal", "Foundry: land its biggest grind gap, \"{gap}\".", Emblem::Rail,
     gap_id(2562)},
    {"t3.power_cut", Set::Thps3, Grade::Bronze, "Power Cut", "Los Angeles: shut down the transformers.", Emblem::Valve,
     goal(24, 4)},
    {"t3.rush_hour", Set::Thps3, Grade::Silver, "Rush Hour", "Los Angeles: land \"{gap}\".", Emblem::Gap,
     gap_id(1051)},
    {"t3.carnival_king", Set::Thps3, Grade::Silver, "Carnival King", "Win gold in Rio.", Emblem::Medal,
     medal(25, kGold)},
    {"t3.nobody_saw", Set::Thps3, Grade::Silver, "Nobody Saw a Thing", "Rio: land \"{gap}\".", Emblem::Gap,
     gap_id(2438)},
    {"t3.brain_freeze", Set::Thps3, Grade::Bronze, "Brain Freeze", "Suburbia: get the ice cream man covered in ice.", Emblem::Valve,
     goal(26, 6)},
    {"t3.wind_advisory", Set::Thps3, Grade::Bronze, "Wind Advisory", "Suburbia: clear the weathervane with a 360 flip.", Emblem::Wheel,
     goal(26, 7)},
    {"t3.baggage_claim", Set::Thps3, Grade::Bronze, "Baggage Claim", "Airport: find the lost luggage.", Emblem::Key,
     goal(27, 5)},
    {"t3.priority_boarding", Set::Thps3, Grade::Bronze, "Priority Boarding", "Airport: get a grind on the airplane.", Emblem::Plane,
     goal(27, 7)},
    {"t3.cleared_for_takeoff", Set::Thps3, Grade::Silver, "Cleared for Take-Off", "Airport: land \"{gap}\".", Emblem::Plane,
     gap_id(2304)},
    {"t3.king_of_the_island", Set::Thps3, Grade::Silver, "King of the Island", "Win gold at Skater Island.", Emblem::Medal,
     medal(28, kGold)},
    {"t3.island_hopper", Set::Thps3, Grade::Bronze, "Island Hopper", "Skater Island: land \"{gap}\".", Emblem::Gap,
     gap_id(2204)},
    {"t3.totem_recall", Set::Thps3, Grade::Bronze, "Totem Recall", "Canada: get the totem poles.", Emblem::Badge,
     goal(29, 4)},
    {"t3.timber", Set::Thps3, Grade::Bronze, "Timber!", "Canada: bring the tree down with a bang.", Emblem::Flame,
     goal(29, 5)},
    {"t3.big_in_tokyo", Set::Thps3, Grade::Silver, "Big in Tokyo", "Win gold in Tokyo.", Emblem::Medal,
     medal(30, kGold)},
    {"t3.extra_wasabi", Set::Thps3, Grade::Silver, "Extra Wasabi", "Tokyo: land \"{gap}\".", Emblem::Gap,
     gap_id(2600)},
    {"t3.twenty_down", Set::Thps3, Grade::Bronze, "Mind the Stairs", "Downhill: land \"{gap}\".", Emblem::Gap,
     gap_id(2802)},
    {"t3.all_downhill", Set::Thps3, Grade::Silver, "All Downhill from Here", "Score 150,000 on Downhill.", Emblem::Board,
     score(150'000, on({31}))},
    {"t3.late_returns", Set::Thps3, Grade::Silver, "Late Returns", "Find the secret tape on all five THPS3 career levels.", Emblem::Tape,
     goals(on({23, 24, 26, 27, 29}), 8)},
    {"t3.connecting_flights", Set::Thps3, Grade::Silver, "Connecting Flights", "Finish a 100% speed run on all five THPS3 career levels.", Emblem::Stopwatch,
     speed_runs(on({23, 24, 26, 27, 29}), 5, true)},
    {"t3.third_time", Set::Thps3, Grade::Gold, "Third Time's the Charm", "Get all 50 THPS3 career goals with one skater.", Emblem::Crown,
     career(kThps3Career, 50)},
    {"t3.revert_to_type", Set::Thps3, Grade::Gold, "Revert to Type", "Get all 50 THPS3 career goals with one skater and the THPS3 moveset, in Career or speed runs.", Emblem::Ramp,
     with_moves(3, career(kThps3Career, 50))},
    {"t3.podium_hog", Set::Thps3, Grade::Gold, "Podium Hog", "Win gold in Rio, Skater Island and Tokyo.", Emblem::Medal,
     golds(on({25, 28, 30}))},
    {"t3.gap_tourist", Set::Thps3, Grade::Silver, "Gap Tourist", "Find 60 THPS3 gaps.", Emblem::Gap,
     gaps(60, span(23, 31))},
    {"t3.gap_cartographer", Set::Thps3, Grade::Gold, "Gap Cartographer", "Find 130 THPS3 gaps.", Emblem::Gap,
     gaps(130, span(23, 31))},
    {"t3.world_tour", Set::Thps3, Grade::Bronze, "World Tour", "Skate all nine THPS3 levels.", Emblem::Pin,
     levels(span(23, 31))},
    {"t3.thps3_platinum", Set::Thps3, Grade::Platinum, "Class of 2001", "Earn every other THPS3 trophy.", Emblem::Crown,
     whole_set()},
    // Thps4
    {"t4.party_planner", Set::Thps4, Grade::Bronze, "Party Planner", "College: collect the party fliers.", Emblem::Letters,
     goal(32, 3)},
    {"t4.birdmans_favour", Set::Thps4, Grade::Silver, "The Birdman's Favour", "College: do Tony Hawk's own goal. It opens after 100 goals.", Emblem::Bird,
     goal(32, 21)},
    {"t4.something_fishy", Set::Thps4, Grade::Silver, "Something Fishy", "San Francisco: collect all the sardines in one go.", Emblem::Fish,
     goal(33, 16)},
    {"t4.crooked_street", Set::Thps4, Grade::Bronze, "Which Way Is Down?", "San Francisco: land \"{gap}\".", Emblem::Gap,
     gap_id(2314)},
    {"t4.fries_with_that", Set::Thps4, Grade::Silver, "Fries with That", "San Francisco: make it to the basket of fries. It opens after a pro's goal.", Emblem::Pizza,
     goal(33, 22)},
    {"t4.light_sentence", Set::Thps4, Grade::Bronze, "Light Sentence", "Alcatraz: cross all the lights.", Emblem::Rail,
     goal(34, 8)},
    {"t4.jailbreak", Set::Thps4, Grade::Bronze, "Jailbreak", "Alcatraz: slide the switch and open the cell block.", Emblem::Key,
     goal(34, 15)},
    {"t4.great_escape", Set::Thps4, Grade::Silver, "The Great Escape", "Alcatraz: land \"{gap}\".", Emblem::Gap,
     gap_id(3101)},
    {"t4.rat_pack", Set::Thps4, Grade::Bronze, "Rat Pack", "The Sewers: rescue the rats.", Emblem::Valve,
     goal(35, 3)},
    {"t4.down_the_drain", Set::Thps4, Grade::Silver, "Down the Drain", "The Sewers: land \"{gap}\".", Emblem::Gap,
     gap_id(5302)},
    {"t4.wrench_in_the_works", Set::Thps4, Grade::Silver, "Wrench in the Works", "The Sewers: collect three wrenches against the clock. It opens after a pro's goal.", Emblem::Valve,
     goal(35, 22)},
    {"t4.slick", Set::Thps4, Grade::Bronze, "Slick", "Shipyard: knock over the oil drums.", Emblem::Valve,
     goal(36, 3)},
    {"t4.man_overboard", Set::Thps4, Grade::Bronze, "Man Overboard", "Shipyard: do a 360 {cannonball} over the water.", Emblem::Ramp,
     goal(36, 8)},
    {"t4.riveting", Set::Thps4, Grade::Silver, "Riveting", "Shipyard: collect every rivet. It opens after a pro's goal.", Emblem::Valve,
     goal(36, 22)},
    {"t4.rest_in_pieces", Set::Thps4, Grade::Bronze, "Rest in Pieces", "Kona: do a lip trick on the tombstone.", Emblem::Lip,
     goal(37, 3)},
    {"t4.sixty_feet", Set::Thps4, Grade::Silver, "Nosebleed Seats", "Kona: do a vert trick over the raised height bar.", Emblem::Ramp,
     goal(37, 16)},
    {"t4.giga_what", Set::Thps4, Grade::Bronze, "Giga What?", "Kona: land \"{gap}\".", Emblem::Gap,
     gap_id(7106)},
    {"t4.making_a_splash", Set::Thps4, Grade::Bronze, "Making a Splash", "London: do a {cannonball} over the fountain.", Emblem::Ramp,
     goal(38, 4)},
    {"t4.typical_weather", Set::Thps4, Grade::Bronze, "Typical Weather", "London: collect the umbrellas.", Emblem::Valve,
     goal(38, 5)},
    {"t4.pane_in_the_glass", Set::Thps4, Grade::Silver, "Pane in the Glass", "London: smash the four windows, a pro's own goal. It opens after 100 goals.", Emblem::Wall,
     goal(38, 20)},
    {"t4.small_world", Set::Thps4, Grade::Bronze, "Small World", "Little Big World: find 8 gaps.", Emblem::Gap,
     gaps(8, on({39}))},
    {"t4.horse_whisperer", Set::Thps4, Grade::Silver, "Horse Whisperer", "Win at HORSE on all seven THPS4 career levels.", Emblem::Letters,
     goals(span(32, 38), kHorseGoal)},
    {"t4.combo_breaker", Set::Thps4, Grade::Silver, "Letter Perfect", "Collect C-O-M-B-O on all seven THPS4 career levels.", Emblem::Letters,
     goals(span(32, 38), 2)},
    {"t4.seven_tapes", Set::Thps4, Grade::Silver, "Seven Tapes", "Find the hidden tape on all seven THPS4 career levels.", Emblem::Tape,
     goals(span(32, 38), 26)},
    {"t4.freelancer", Set::Thps4, Grade::Bronze, "Freelancer", "Get 50 THPS4 goals with one skater.", Emblem::Crown,
     career(kThps4Career, 50)},
    {"t4.full_time_job", Set::Thps4, Grade::Silver, "Full-Time Job", "Get 100 THPS4 goals with one skater.", Emblem::Crown,
     career(kThps4Career, 100)},
    {"t4.by_the_book", Set::Thps4, Grade::Gold, "By the Book", "Get 100 THPS4 goals with one skater and the THPS4 moveset.", Emblem::Letters,
     with_moves(4, career(kThps4Career, 100))},
    {"t4.wrong_decade", Set::Thps4, Grade::Silver, "Wrong Decade", "Get 25 THPS4 goals with one skater and the THPS1 moveset.", Emblem::Stopwatch,
     with_moves(1, career(kThps4Career, 25))},
    {"t4.friends_in_high_places", Set::Thps4, Grade::Gold, "Friends in High Places", "Complete 5 of the pros' own goals. They open after 100 goals.", Emblem::Badge,
     pro_goals(5)},
    {"t4.nothing_left", Set::Thps4, Grade::Gold, "Nothing Left to Do", "Complete three THPS4 career levels 100%.", Emblem::Crown,
     goals(span(32, 38), 27, 3)},
    {"t4.seven_wonders", Set::Thps4, Grade::Gold, "Seven Golds", "Win gold in all seven THPS4 contests.", Emblem::Medal,
     golds(span(32, 38))},
    {"t4.gap_surveyor", Set::Thps4, Grade::Silver, "Gap Surveyor", "Find 75 THPS4 gaps.", Emblem::Gap,
     gaps(75, span(32, 39))},
    {"t4.no_clock", Set::Thps4, Grade::Bronze, "No Clock, No Problem", "Skate all eight THPS4 levels.", Emblem::Pin,
     levels(span(32, 39))},
    {"t4.thps4_platinum", Set::Thps4, Grade::Platinum, "Class of 2002", "Earn every other THPS4 trophy.", Emblem::Crown,
     whole_set()},
};

}  // namespace rules

using rules::kRows;
inline constexpr std::size_t kCount = std::size(kRows);

}  // namespace opentony::trophies
