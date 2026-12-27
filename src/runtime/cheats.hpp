// Every cheat of the game, once: its name, group, what it does, its pause code, where it lives and whether scores count with it on (docs/plans Cheats.md). The game's
// Cheats menu, the launcher's Cheats section, the fair scores rule and the banner all go by this table. Portable: no game memory; `read_state` is given the two reads.
//
// Two homes: a list cheat is a value in the game's cheat list (kList: 17 entries of 4 bytes, earned, by whom, value; Career::get_cheat / set_cheat, which also keep the
// words the game reads); every other switch is a word of its own that only a pause code sets in retail. A one-time cheat has no state.
//
// To read one: value(state, id), is_on(state, id). To set one: a list cheat by Career::set_cheat(list_index(id), value, apply) (0x00416a00's rules: Big head and Kid
// mode, the skater resized); a word by set_word (its `word`, word_for).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace opentony::cheats {

enum class Id : std::uint8_t {
    // the list, numbered as the game does
    McSqueeb, SpiderMan, OfficerDick, SkipToRestart, KidMode, PerfectBalance, AlwaysSpecial, Stud, Weight, Wireframe, SlowNic, BigHead, SimMode, Smooth, MoonPhysics,
    DiscoMode, LevelFlip,
    // words of their own
    TenTimes, Jetpack, LowGravity, FastGame, NoBlood, AllStats, AllLevels, SecretNames, Developer,
    // once each
    AllSkaters, Cash, AllGaps, CareerSkater, CareerEveryone, Fatter, Thinner, EndRun,
};
inline constexpr std::size_t kCount = 34;
inline constexpr std::size_t kListCount = 17;
inline constexpr std::uint32_t kList = 0x0056a374;
inline constexpr std::uint32_t kStatsWord = 0x0056b7f4;

enum class Group : std::uint8_t { Skating, Stats, Looks, Game, Unlocks, Actions };
inline constexpr std::array<const char*, 6> kGroupNames{"Skating", "Stats", "Looks", "Game", "Unlocks", "Actions"};

enum class Kind : std::uint8_t {
    Unlocked,   // no switch: listed when its skater is unlocked
    Switch,
    Level,      // all stats: 0 off, else 5 to 9 or 13 (10 is Stud's)
    Weight,     // 50 to 150, 100 normal
    Once,       // done when chosen
};

struct Cheat {
    Id id;
    const char* name;       // the list's as the game writes them (its "STUD" and "skip to restart" in the case of the others)
    Group group;
    Kind kind;
    const char* text;       // what it does, one line
    const char* code;       // the pause code, typed with L1 held: U D L R, T triangle, O circle, X cross, S square. "": it has none; the levels of All stats: kStatCodes
    std::uint32_t hash;     // the word BitKit::cheat_code knows the code by, 0 none
    std::uint32_t second;   // and the second word it asks for, 0 when it asks for one only
    std::uint32_t word;     // the word it lives in, 0 for the list's and the one-time ones
    bool stops_scores;      // with it on (a one-time one: from its use to the end of the visit) scores, records and trophies do not count. All stats: only above 10
    bool in_menu = true;
};

// The person's rule (Cheats.md): any cheat, look-only ones too, but Stud, stats up to 10, no blood and All skaters.
inline constexpr std::array<Cheat, kCount> kCheats{{
    {Id::McSqueeb, "McSqueeb", Group::Unlocks, Kind::Unlocked, "One more style for Tony Hawk: McSqueeb, his look of the eighties.", "", 0, 0, 0, false},
    {Id::SpiderMan, "Spider-Man", Group::Unlocks, Kind::Unlocked, "The hidden skater Spider-Man can be chosen.", "", 0, 0, 0, false},
    {Id::OfficerDick, "Officer Dick", Group::Unlocks, Kind::Unlocked, "The hidden skater Officer Dick can be chosen.", "", 0, 0, 0, false},
    {Id::SkipToRestart, "Skip to restart", Group::Game, Kind::Switch, "The pause menu can put you at any of the level's restart points.", "STRUDULSTRUDULOULT", 0x39bedf78, 0xacae70a1, 0, true},
    {Id::KidMode, "Kid mode", Group::Looks, Kind::Switch, "Your skater is as small as a kid. Switches Big head off.", "OUULLOUDS", 0xc0998c91, 0, 0, true},
    {Id::PerfectBalance, "Perfect balance", Group::Skating, Kind::Switch, "Grinds, manuals and lip tricks never tip over.", "RULSRUST", 0x5ee13e0d, 0, 0, true},
    {Id::AlwaysSpecial, "Always special", Group::Skating, Kind::Switch, "The special meter is always full.", "XTOOULTS", 0x46f27698, 0, 0, true},
    {Id::Stud, "Stud", Group::Stats, Kind::Switch, "Every stat is 10, the most a skater can earn. Scores still count.", "XTOSTUD", 0xa9411ee9, 0, 0, false},
    {Id::Weight, "Weight", Group::Looks, Kind::Weight, "Makes your skater thinner or fatter. 100 is normal.", "", 0, 0, 0, true},
    {Id::Wireframe, "Wireframe", Group::Looks, Kind::Switch, "The level is drawn as lines only.", "DORUST", 0x209fb3ad, 0, 0, true},
    {Id::SlowNic, "Slow-Nic", Group::Skating, Kind::Switch, "Time slows down while you are in the air, grinding or in a manual.", "OUTSXTO", 0x6dc02d1e, 0, 0, true},
    {Id::BigHead, "Big head", Group::Looks, Kind::Switch, "Your skater has a huge head. Switches Kid mode off.", "SOULLSRUL", 0xdebf473a, 0, 0, true},
    {Id::SimMode, "Sim mode", Group::Skating, Kind::Switch, "Stronger gravity, for smaller and shorter jumps.", "ORULTORUD", 0x31e3487b, 0, 0, true},
    {Id::Smooth, "Smooth", Group::Looks, Kind::Switch, "Plain colors in place of the textures. Starts with the next level.", "DDUSTUR", 0x0e2b0dc3, 0, 0, true},
    {Id::MoonPhysics, "Moon physics", Group::Skating, Kind::Switch, "Half the gravity: higher and longer jumps.", "XSLUDUST", 0x87ae8f70, 0, 0, true},
    {Id::DiscoMode, "Disco mode", Group::Looks, Kind::Switch, "The level flashes in changing colors.", "DUSOULUX", 0x2b85a8df, 0, 0, true},
    {Id::LevelFlip, "Level flip", Group::Looks, Kind::Switch, "The level is mirrored, left for right.", "UDLRTXSOUDLRTXSO", 0xa3e2dce2, 0x7a6115ce, 0, true},
    {Id::TenTimes, "10x trick points", Group::Skating, Kind::Switch, "Every trick is worth ten times its points.", "TXTUDUTXTUDUTXTUDU", 0xd7dda9e0, 0x8f37160d, 0x0056b760, true},
    {Id::Jetpack, "Jetpack", Group::Skating, Kind::Switch, "Steer and fly with the pad while in the air.", "UUUUXSUUUUXSUUUU", 0x5df28f1e, 0x20c49738, 0x0056b7f0, true},
    {Id::LowGravity, "Low gravity", Group::Skating, Kind::Switch, "A quarter of the gravity: huge jumps.", "LULUDUSTLULUDUST", 0x943ed118, 0xddba0d98, 0x0056b7ec, true},
    {Id::FastGame, "Fast game", Group::Game, Kind::Switch, "The game runs at 125% speed.", "DSTRUODSTRUO", 0xfb29f028, 0, 0x0056a948, true},
    {Id::NoBlood, "No blood", Group::Looks, Kind::Switch, "No blood when you bail. Scores still count.", "RUST", 0x45a930ef, 0, 0x00533fa0, false},
    {Id::AllStats, "All stats", Group::Stats, Kind::Level, "Every stat at the level you choose. Scores still count, but not at 13.", "", 0, 0, kStatsWord, true},
    {Id::AllLevels, "All levels", Group::Unlocks, Kind::Switch, "Every level is open.", "UTRUSTRULSSUOOUR", 0x8112bf6a, 0x1a348ccc, 0x0056a8e4, true},
    {Id::SecretNames, "Secret names", Group::Unlocks, Kind::Switch, "Name a created skater after one of the game's makers, such as Kage or Mick West, to get that person's looks.", "USSTRUOT", 0x9b70c632, 0, 0x0056a904, true},
    {Id::Developer, "Developer mode", Group::Game, Kind::Switch, "Left over from the game's makers. The original crashes when a level starts with it on, so its code does nothing here.", "XXXTUTUXTO", 0x70153315, 0, 0x0056a86c, true, false},
    {Id::AllSkaters, "All skaters", Group::Unlocks, Kind::Once, "Opens Spider-Man, Officer Dick, Private Carrera and Tony Hawk's McSqueeb style. Scores still count.", "SORTOROTRSRUULUS", 0x317f1f9d, 0x553dc48b, 0, false},
    {Id::Cash, "$5,000", Group::Actions, Kind::Once, "Gives your skater $5,000.", "XDLRDLR", 0x0517f426, 0, 0, true},
    {Id::AllGaps, "All gaps", Group::Actions, Kind::Once, "Marks every gap in the gap list as found.", "DULLOLUTTURSSUX", 0xb130bfc4, 0x7cff03f2, 0, true},
    {Id::CareerSkater, "Finish career", Group::Actions, Kind::Once, "Finishes the career of the skater you are playing.", "OLUROLURXOLUROLUR", 0x2ab86343, 0xe94e5fa1, 0, true},
    {Id::CareerEveryone, "Finish every career", Group::Actions, Kind::Once, "Finishes the career of every skater.", "XXXSTUDLUSTXTOXTO", 0xa8a606ad, 0x8786ef73, 0, true},
    {Id::Fatter, "Fatter", Group::Actions, Kind::Once, "Makes your skater fatter. Only as a code in a level.", "XXXXLXXXXLXXXXL", 0x33523575, 0x34ab2931, 0, true},
    {Id::Thinner, "Thinner", Group::Actions, Kind::Once, "Makes your skater thinner. Only as a code in a level.", "XXXXSXXXXSXXXXS", 0xc0a8f966, 0xdfa4b839, 0, true},
    {Id::EndRun, "End run with 100,000", Group::Actions, Kind::Once, "Ends the run at once with 100,000 points. Only as a code in a level.", "SORSORSOR", 0x6083c9b6, 0, 0, true},
}};

struct StatCode {
    int level;
    const char* code;
    std::uint32_t hash;
};
// The levels of All stats in the menus, 0 the skater's own; 10 is Stud
inline constexpr std::array<std::uint32_t, 8> kStatLevels{0, 5, 6, 7, 8, 9, 10, 13};
// The next one left or right, stopping at the ends
constexpr std::uint32_t next_stat_level(std::uint32_t level, bool up) {
    std::size_t at = 0;
    for (std::size_t k = 0; k < kStatLevels.size(); ++k) {
        at = kStatLevels[k] <= level ? k : at;
    }
    return up ? kStatLevels[at + 1 < kStatLevels.size() ? at + 1 : at] : kStatLevels[at > 0 ? at - 1 : 0];
}

// Whether the game's own Cheats menu has it, below the list's 17. The three of a level have no place there: Options is not reached from one, so they stay codes
constexpr bool menu_row(const Cheat& cheat) {
    return static_cast<std::size_t>(cheat.id) >= kListCount && cheat.in_menu && cheat.id != Id::Fatter && cheat.id != Id::Thinner && cheat.id != Id::EndRun;
}
// A one-time one that is written into the career, so the menu asks first
constexpr bool changes_career(Id id) { return id == Id::Cash || id == Id::AllGaps || id == Id::CareerSkater || id == Id::CareerEveryone; }

inline constexpr std::array<StatCode, 6> kStatCodes{{{5, "USTUD", 0x5b445bb0}, {6, "DSTUD", 0xf4301a14}, {7, "LSTUD", 0x17b941b1}, {8, "RSTUD", 0x522a8b6c}, {9, "OSTUD", 0xab93b12c}, {13, "XTOXXXSTUD", 0x763a0dae}}};

constexpr const Cheat& row(Id id) { return kCheats[static_cast<std::size_t>(id)]; }
constexpr bool in_list(Id id) { return static_cast<std::size_t>(id) < kListCount; }
constexpr int list_index(Id id) { return in_list(id) ? static_cast<int>(id) : -1; }
constexpr std::uint64_t bit(Id id) { return std::uint64_t{1} << static_cast<unsigned>(id); }

// What the game holds now: a value a cheat, the list's byte or the word
struct State {
    std::array<std::uint32_t, kCount> values{};
};
constexpr std::uint32_t value(const State& state, Id id) { return state.values[static_cast<std::size_t>(id)]; }

// `byte(address)`, `word(address)`: the game's memory. `levels_opened`: we opened every level ourselves (a Quick Start's OT_UNLOCK), which is no cheat
template <typename Byte, typename Word>
State read_state(const Byte& byte, const Word& word, bool levels_opened) {
    State state;
    for (std::size_t k = 0; k < kCount; ++k) {
        const Cheat& cheat = kCheats[k];
        if (k < kListCount) {
            state.values[k] = byte(kList + 4 * static_cast<std::uint32_t>(k) + 2);
        } else if (cheat.word != 0) {
            state.values[k] = word(cheat.word);
        }
    }
    if (levels_opened) {
        state.values[static_cast<std::size_t>(Id::AllLevels)] = 0;
    }
    return state;
}

// Whether a cheat's value or word says it is on (a switch's; the word of No blood is "blood", 1 by default)
constexpr bool switched_on(Id id, std::uint32_t v) { return id == Id::NoBlood ? v == 0 : v != 0; }

constexpr bool is_on(const State& state, Id id) {
    const std::uint32_t v = value(state, id);
    switch (row(id).kind) {
    case Kind::Unlocked:
    case Kind::Once: return false;
    case Kind::Weight: return v != 0 && v != 100;   // 0: a list not yet set up
    case Kind::Level: return v != 0 && !(v == 10 && value(state, Id::Stud) != 0);   // Stud writes its 10 there
    case Kind::Switch: break;
    }
    return switched_on(id, v);
}

// Which cheats are on now, a bit an id
constexpr std::uint64_t on_now(const State& state) {
    std::uint64_t on = 0;
    for (const Cheat& cheat : kCheats) {
        on |= is_on(state, cheat.id) ? bit(cheat.id) : 0;
    }
    return on;
}

// The word a cheat of its own is switched with: `v` 0 off, 1 on (All stats: the level)
constexpr std::uint32_t word_for(Id id, std::uint32_t v) { return id == Id::NoBlood ? (v != 0 ? 0u : 1u) : v; }
template <typename Write>
void set_word(Id id, std::uint32_t v, const Write& write) {
    if (row(id).word != 0) {
        write(row(id).word, word_for(id, v));
    }
}

// The fair scores rule. `on`: on_now, with the one-time ones used in this visit
constexpr bool stops_scores(const State& state, std::uint64_t on) {
    for (const Cheat& cheat : kCheats) {
        if ((on & bit(cheat.id)) != 0 && cheat.stops_scores && !(cheat.id == Id::AllStats && value(state, Id::AllStats) <= 10)) {
            return true;
        }
    }
    return false;
}

// What the banner says of those on, in the table's order: "Weight 90", "All stats 13"
inline std::vector<std::string> names(const State& state, std::uint64_t on) {
    std::vector<std::string> out;
    for (const Cheat& cheat : kCheats) {
        if ((on & bit(cheat.id)) != 0) {
            out.push_back(cheat.name + (cheat.kind == Kind::Weight || cheat.kind == Kind::Level ? " " + std::to_string(value(state, cheat.id)) : std::string()));
        }
    }
    return out;
}

}  // namespace opentony::cheats
