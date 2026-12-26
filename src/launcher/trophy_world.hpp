// What the trophies (trophy_table.hpp) go by and which are earned (plans trophies.md). Shared by THPSource2.exe and the game's DLL: no SDL, no Windows calls.
//
// `World` holds the running totals of everything the files prove: `build_world` (trophies.hpp) walks stats.tsv's visits and highscores.tsv's runs by date, then the saves, which have
// none (arcade_career.tsv, arcade_career4.tsv, the original game's *.SAV), so each trophy keeps the date, level and skater it was first reached with. One event (a visit, a
// run, a skater's save of one level) is a `Facts`. The game lays the visit in play over the World without changing it (`World::with`) and adds it once it is over.
//
// What counts: visits with no cheat mark (the runs of a cheat are never written); no park. Any skater, the discs' too, and any game's moves, unless a rule says one.
#pragma once

#include "hooks/kits/arcade_career.hpp"
#include "hooks/kits/arcade_career4.hpp"
#include "launcher/trophy_table.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace opentony::trophies {

namespace sc = opentony::scores;
namespace st = opentony::stats;

// ---- the table ----

constexpr std::array<int, kGradeCount> grade_counts(Set set) {
    std::array<int, kGradeCount> out{};
    for (const Trophy& t : kRows) {
        out[static_cast<std::size_t>(t.grade)] += t.set == set ? 1 : 0;
    }
    return out;
}
// a trophy's place in the table, -1 for an id it does not have
inline int find(std::string_view id) {
    for (std::size_t k = 0; k < kCount; ++k) {
        if (id == kRows[k].id) {
            return static_cast<int>(k);
        }
    }
    return -1;
}

// ---- the imported discs ----

// What the player has of the THPS3 and THPS4 discs. A set is there only with its levels' gaps and goals: with an import from before those, its platinum could not be earned
struct Import {
    std::vector<opentony::runtime::level_set::GapRow> gaps3, gaps4;
    bool goals3 = false;
    opentony::runtime::thps4::Goals goals4;
    bool disc_tricks = false;   // the merged trick list has the THPS4 goals' own tricks (thps4_goals.hpp kDiscTricks)

    [[nodiscard]] bool there(Set set) const {
        return set == Set::Thps3 ? goals3 && !gaps3.empty() : set == Set::Thps4 ? !goals4.empty() && !gaps4.empty() : true;
    }
    // the row of an imported gap, null for none
    [[nodiscard]] const opentony::runtime::level_set::GapRow* gap(Set set, int id) const {
        for (const auto& row : set == Set::Thps3 ? gaps3 : gaps4) {
            if (!row.header() && row.id == id) {
                return &row;
            }
        }
        return nullptr;
    }
};
// `root`: Data\Imported; `thps3`, `thps4`: the set's levels are all there (the launcher's levels_in)
inline Import load_import(const std::filesystem::path& root, bool thps3, bool thps4, bool disc_tricks) {
    namespace ls = opentony::runtime::level_set;
    const auto bytes = [&root](int set, const char* file) {
        std::ifstream in(root / ls::imported_folder(set) / file, std::ios::binary);
        return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    };
    Import out;
    out.disc_tricks = disc_tricks;
    if (thps3) {
        out.gaps3 = ls::parse_imported_gaps(bytes(ls::kThps3, ls::kGapsFile));
        out.goals3 = !ls::parse_imported_goals(bytes(ls::kThps3, ls::kGoalsFile)).empty();
    }
    if (thps4) {
        out.gaps4 = ls::parse_imported_gaps(bytes(ls::kThps4, ls::kGapsFile));
        out.goals4 = opentony::runtime::thps4::parse_goals(bytes(ls::kThps4, opentony::runtime::thps4::kFile));
    }
    return out;
}

// ---- one event ----

inline constexpr int kLevels = sc::kBoardLevelCount;
inline constexpr int kSkaters = 64;   // by number; the last for one the files do not name
inline constexpr std::size_t kMaxGaps = 2048;
inline constexpr std::size_t kMaxTricks = 1024;

struct Facts {
    std::string date;
    int level = -1;
    int skater = -1;

    bool visit = false;
    std::int64_t millis = 0;
    std::int64_t day = -1;
    int hour = -1;
    std::array<std::int64_t, kStatCount> stats{};
    struct Landed {
        int trick = -1;   // World's number of the name
        std::int64_t times = 0;
    };
    std::vector<Landed> tricks;
    std::vector<int> gaps;             // World's numbers

    std::int64_t score = 0;            // of a career or single run
    std::int64_t combo = 0;
    std::int64_t speed_run_ms = -1;
    bool all_goals = false;            // the speed run was a 100% one
    int medal = 0;                     // stats.hpp medal_rank
    std::uint32_t goals = 0;           // a bit a goal: the level's list from 0, THPS4's row
    int moves = 0;                     // whose moves it was done with, 1..4; 0 where nobody can say (a save, moves changed on the way)
    bool zero_stats = false;           // ridden with every stat at 0 and no deck bonus, all of it
};

// How far a trophy is. `value` of `target`; a speed run's is the best time, met below the target, 0 for none yet
struct Progress {
    std::int64_t value = 0;
    std::int64_t target = 1;
    bool met = false;
    std::string date;   // when, where and with whom it was first met; empty and -1 where the files do not say
    int level = -1;
    int skater = -1;

    // the share done, 0 to 1
    [[nodiscard]] double share(bool less = false) const {
        if (met) {
            return 1.0;
        }
        if (value <= 0 || target <= 0) {
            return 0.0;
        }
        return less ? static_cast<double>(target) / static_cast<double>(value) : std::min(1.0, static_cast<double>(value) / static_cast<double>(target));
    }
};

// What is still to go of a trophy that asks for several things: a level, a skater, a level's goal or a name (a trick, a gap)
struct Part {
    int level = -1;
    int skater = -1;
    int goal = -1;
    std::string name;
};

// ---- the totals ----

class World {
public:
    explicit World(Import import = {}) : import_(std::move(import)) {
        for (int level = 0; level < sc::kThps3First; ++level) {
            for (int n = 0; n < st::kLevelGapTotals[level]; ++n) {
                add_gap(level, st::kGapNames[level][n]);
            }
        }
        for (const Set set : {Set::Thps3, Set::Thps4}) {
            const int number = set == Set::Thps3 ? opentony::runtime::arcade::kThps3Set : opentony::runtime::arcade::kThps4Set;
            if (there(set)) {
                for (const auto& row : set == Set::Thps3 ? import_.gaps3 : import_.gaps4) {
                    if (const int level = st::counted_gap_level(number, row); level >= 0) {
                        add_gap(level, st::landed_gap_name(row));
                    }
                }
            }
        }
        horse_.fill(-1);
        contest_.fill(-1);
        for (std::size_t l = 0; l < import_.goals4.levels.size(); ++l) {
            for (std::size_t row = 0; row < opentony::runtime::thps4::kRows; ++row) {
                const auto& goal = import_.goals4.levels[l].goals[row];
                const std::size_t level = static_cast<std::size_t>(sc::kThps4First) + l;
                if (level < horse_.size()) {
                    horse_[level] = goal.type == opentony::runtime::thps4::kHorse ? static_cast<int>(row) : horse_[level];
                    contest_[level] = goal.type == opentony::runtime::thps4::kContest ? static_cast<int>(row) : contest_[level];
                    pro_goals_[level] |= goal.type != opentony::runtime::thps4::kEmpty && goal.skater >= 0 ? 1u << row : 0u;
                }
            }
        }
        for (std::size_t k = 0; k < kCount; ++k) {
            resolve(kRows[k], tracks_[k]);
        }
    }

    [[nodiscard]] const Import& import() const { return import_; }
    [[nodiscard]] bool there(Set set) const { return import_.there(set); }
    [[nodiscard]] int gap_count() const { return static_cast<int>(gap_names_.size()); }
    // whether the trophy's gaps are all known (a test's question: a name of the table that is on no list could never be earned)
    [[nodiscard]] bool gaps_known(std::size_t trophy) const {
        const Tracked& t = tracks_[trophy];
        const Kind kind = kRows[trophy].rule.kind;
        return (kind != Kind::Gap && kind != Kind::GapId) || std::all_of(t.wanted.begin(), t.wanted.begin() + kRows[trophy].rule.target, [](int gap) { return gap >= 0; });
    }

    // ---- events ----

    // a visit as an event, nothing for one that does not count
    std::optional<Facts> facts(const st::Visit& v) {
        const int level = st::progress_level(v.level);
        if (v.cheat || st::park_visit(v) || level < 0 || level >= kLevels) {
            return std::nullopt;
        }
        Facts f;
        f.visit = true;
        f.date = v.date;
        f.level = level;
        f.skater = v.skater;
        f.millis = v.millis;
        f.day = st::day_number(v.date).value_or(-1);
        f.hour = st::hour_of(v.date);
        const std::int64_t rules = v.counter(st::kRulesKey);   // (none: THPS2's)
        f.moves = rules <= 0 ? 2 : rules <= 4 ? static_cast<int>(rules) : 0;
        f.zero_stats = v.counter(st::kZeroStatsKey) == 1;
        for (const auto& [key, value] : v.counters) {
            if (const int k = stat_of(key, 0, kFirstRecord); k >= 0) {
                f.stats[static_cast<std::size_t>(k)] = std::max<std::int64_t>(value, 0);
            }
        }
        for (const st::Record& r : v.records) {
            if (r.key == st::kGapKey) {
                if (r.value > 0) {
                    land_gap(f, r.text);
                }
            } else if (r.key == st::kGoalKey) {
                if (const int goal = goal_number(level, r.text); goal >= 0) {
                    f.goals |= 1u << goal;
                }
            } else if (const int k = stat_of(r.key, kFirstRecord, kStatCount); k >= 0) {
                f.stats[static_cast<std::size_t>(k)] = std::max(f.stats[static_cast<std::size_t>(k)], r.value);
            }
        }
        f.combo = f.stats[static_cast<std::size_t>(Stat::BestCombo)];
        for (const st::Trick& t : v.tricks) {
            if (t.landed <= 0) {
                continue;
            }
            if (st::is_gap_name(t.name)) {
                land_gap(f, t.name);
            } else {
                f.tricks.push_back({trick_number(t.name), t.landed});
            }
        }
        f.medal = contest_medal(level, f.goals);
        return f;
    }
    // a line of the score file, nothing for a park's
    static std::optional<Facts> facts(const sc::Record& r) {
        const int level = sc::as_thps1(r.level);
        if (level == sc::kCustomParkLevel || level < 0 || level >= kLevels) {
            return std::nullopt;
        }
        Facts f;
        f.date = r.date;
        f.level = level;
        f.skater = r.skater;
        f.moves = r.rules.empty() ? 2 : r.rules == "thps1" ? 1 : r.rules == "thps3" ? 3 : r.rules == "thps4" ? 4 : 0;
        f.zero_stats = r.zero_stats;
        if (sc::on_score_board(r)) {
            f.score = r.score;
        } else if (r.mode == sc::Mode::Combo) {
            f.combo = r.score;
        } else if (sc::is_speed_run(r.mode)) {
            f.speed_run_ms = r.time_ms;
            f.all_goals = r.mode == sc::Mode::SpeedRunCash;
        } else if (r.mode == sc::Mode::Competition && st::is_contest_level(level)) {
            f.medal = st::medal_rank(r.medal);
        }
        return f;
    }
    // a skater's level in arcade_career.tsv: its goal word
    static Facts career_facts(int skater, int level, std::uint16_t word) {
        namespace ac = opentony::kitdll::arcade_career;
        Facts f;
        f.level = level;
        f.skater = skater;
        f.goals = word & ac::countable(level);
        f.medal = ac::contest(level) ? ac::medal_of_word(word) : 0;
        return f;
    }
    // a skater's level in arcade_career4.tsv (`row` 0..7): its goals word
    [[nodiscard]] Facts career4_facts(int skater, int row, std::uint32_t word) const {
        Facts f;
        f.level = sc::kThps4First + row;
        f.skater = skater;
        f.goals = word & kThps4Goals;
        f.medal = std::max(opentony::runtime::thps4::medal_got(word), contest_medal(f.level, f.goals));
        return f;
    }

    void add(const Facts& f) {
        for (std::size_t k = 0; k < kCount; ++k) {
            Tracked& t = tracks_[k];
            const bool before = met(kRows[k].rule, t.value);
            apply(kRows[k].rule, t, f);
            if (!before && met(kRows[k].rule, t.value)) {
                t.date = f.date;
                t.level = f.level;
                t.skater = f.skater;
            }
        }
        // the totals the rules share, after every rule has seen them without this event
        const std::size_t skater = slot(f.skater);
        if (f.visit) {
            skater_ms_[skater] += f.millis;
            last_day_ = std::max(last_day_, f.day);
        }
        if (f.level >= 0 && f.level < kLevels) {
            const std::size_t level = static_cast<std::size_t>(f.level);
            goals_[0][skater][level] |= f.goals;
            if (f.moves != 0) {
                goals_[static_cast<std::size_t>(f.moves)][skater][level] |= f.goals;
            }
            if (f.zero_stats) {
                goals_[kZeroBook][skater][level] |= f.goals;
            }
        }
        for (const int gap : f.gaps) {
            gaps_[0].set(static_cast<std::size_t>(gap));
            if (f.zero_stats) {
                gaps_[1].set(static_cast<std::size_t>(gap));
            }
        }
        for (const Facts::Landed& t : f.tricks) {
            if (t.trick >= 0) {
                for (std::size_t which = 0; which < seen_.size(); ++which) {
                    if (const int n = tricks_[static_cast<std::size_t>(t.trick)].different[which]; n >= 0) {
                        seen_[which].set(static_cast<std::size_t>(n));
                    }
                }
            }
        }
    }

    // ---- how far ----

    // A platinum's is the log's to say (platinum_progress): here it is never met
    [[nodiscard]] Progress progress(std::size_t trophy) const {
        const Tracked& t = tracks_[trophy];
        const Rule& rule = kRows[trophy].rule;
        const bool done = met(rule, t.value);
        return {t.value, rule.target, done, done ? t.date : std::string(), done ? t.level : -1, done ? t.skater : -1};
    }
    // the same with one more event on top (the visit in play), the World unchanged. No allocation until it is met
    [[nodiscard]] Progress with(std::size_t trophy, const Facts& now) const {
        const Rule& rule = kRows[trophy].rule;
        Track t = tracks_[trophy];   // (its numbers alone)
        if (met(rule, t.value)) {
            return progress(trophy);
        }
        apply(rule, t, now);
        if (!met(rule, t.value)) {
            return {t.value, rule.target, false, {}, -1, -1};
        }
        return {t.value, rule.target, true, now.date, now.level, now.skater};
    }

    // what is still to go; empty for a trophy met, or one that asks for an amount
    [[nodiscard]] std::vector<Part> missing(std::size_t trophy) const {
        const Rule& rule = kRows[trophy].rule;
        const Tracked& t = tracks_[trophy];
        std::vector<Part> out;
        if (met(rule, t.value)) {
            return out;
        }
        switch (rule.kind) {
        case Kind::Levels:
        case Kind::SpeedRuns:
        case Kind::Golds:
        case Kind::Goals:
            for (int level = 0; level < kLevels && rule.levels != kAnyLevel; ++level) {
                if ((rule.levels & ~t.have & bit(level)) != 0) {
                    out.push_back({level, -1, rule.kind == Kind::Goals ? goal_row(rule.number, level) : -1, {}});
                }
            }
            break;
        case Kind::Skaters:
            for (int skater = rule.skater; skater <= rule.skater_to; ++skater) {
                if ((t.have & bit(skater)) == 0) {
                    out.push_back({-1, skater, -1, {}});
                }
            }
            break;
        case Kind::EachTrick:
        case Kind::Gap:
            for (std::size_t k = 0; k < static_cast<std::size_t>(rule.target); ++k) {
                if ((t.have & bit(static_cast<int>(k))) == 0) {
                    out.push_back({-1, -1, -1, rule.kind == Kind::Gap ? st::gap_case(rule.names[k]) : st::trick_case(rule.names[k])});
                }
            }
            break;
        case Kind::EachMoves:
            for (int game = 1; game <= 4; ++game) {
                if ((t.have & bit(game)) == 0) {
                    out.push_back({-1, -1, -1, "THPS" + std::to_string(game) + " moveset"});
                }
            }
            break;
        case Kind::Career: {   // of the skater who has the most
            const int best = career_leader(rule);
            for (int level = 0; level < kLevels; ++level) {
                for (int goal = 0; (rule.levels & bit(level)) != 0 && goal < 32; ++goal) {
                    if ((career_goals(level) & ~goals_[book(rule)][slot(best)][static_cast<std::size_t>(level)] & (1u << goal)) != 0) {
                        out.push_back({level, best, goal, {}});
                    }
                }
            }
            break;
        }
        default: break;
        }
        return out;
    }
    // the skater with the most of a career's goals, -1 while nobody has any
    [[nodiscard]] int career_leader(const Rule& rule) const {
        int best = -1, most = 0;
        for (int skater = 0; skater < kSkaters - 1; ++skater) {
            if (const int n = career_count(rule, slot(skater), nullptr); n > most) {
                best = skater;
                most = n;
            }
        }
        return best;
    }

private:
    static constexpr std::uint32_t kThps4Goals = (1u << opentony::runtime::thps4::kRows) - 1;

    // what a rule keeps between events
    struct Track {
        std::int64_t value = 0;
        std::uint64_t have = 0;                    // levels, skaters or names, a bit each
        std::array<int, 3> wanted{-1, -1, -1};     // the names: a bit of Name::named, or a gap's number
    };
    struct Tracked : Track {
        std::string date;
        int level = -1;
        int skater = -1;
    };
    struct Name {
        st::TrickKind kind = st::TrickKind::air;
        std::array<int, 3> different{-1, -1, -1};  // its number among the different tricks of each `Tricks`
        std::uint64_t named = 0;                   // the table's names it is
    };

    static constexpr std::uint64_t bit(int k) { return k >= 0 && k < 64 ? std::uint64_t{1} << k : 0; }
    // which of `goals_` a rule goes by: with any moves, one game's, or zero stats
    static constexpr std::size_t kZeroBook = 5;
    static std::size_t book(const Rule& rule) { return rule.zero_stats ? kZeroBook : static_cast<std::size_t>(rule.moves); }
    static std::size_t slot(int skater) { return static_cast<std::size_t>(skater >= 0 && skater < kSkaters - 1 ? skater : kSkaters - 1); }
    static bool met(const Rule& rule, std::int64_t value) {
        return rule.kind == Kind::SpeedRunUnder ? value > 0 && value < rule.target : rule.kind != Kind::WholeSet && value >= rule.target;
    }
    static int stat_of(std::string_view key, int from, int to) {
        for (int k = from; k < to; ++k) {
            if (key == kStatKeys[k]) {
                return k;
            }
        }
        return -1;
    }
    static std::uint32_t career_goals(int level) {
        return sc::is_thps4(level) ? kThps4Goals : opentony::kitdll::arcade_career::countable(level);
    }

    // "4. Barrel Hunt": 4; a line with no number by its words (stats.hpp goal_number). -1 for a goal the level does not have
    static int goal_number(int level, const std::string& text) {
        const int number = st::goal_number(level, text);
        return number >= 0 && (career_goals(level) & (1u << number)) != 0 ? number : -1;
    }
    // a THPS4 contest's goal is got with gold
    [[nodiscard]] int contest_medal(int level, std::uint32_t goals) const {
        const int row = contest_[static_cast<std::size_t>(level)];
        return row >= 0 && (goals & (1u << row)) != 0 ? kGold : 0;
    }
    [[nodiscard]] int goal_row(int number, int level) const { return number == kHorseGoal ? horse_[static_cast<std::size_t>(level)] : number; }

    void add_gap(int level, std::string_view name) {
        const auto [at, fresh] = gap_names_.try_emplace({level, st::detail::lower(st::gap_case(name))}, static_cast<int>(gap_names_.size()));
        if (fresh && gap_levels_.size() < kMaxGaps) {
            gap_levels_.push_back(level);
        } else if (fresh) {
            gap_names_.erase(at);
        }
    }
    [[nodiscard]] int gap_number(int level, std::string_view name) const {
        const auto at = gap_names_.find({level, st::detail::lower(st::gap_case(name))});
        return at == gap_names_.end() ? -1 : at->second;
    }
    void land_gap(Facts& f, std::string_view name) const {
        if (const int gap = gap_number(f.level, name); gap >= 0 && std::find(f.gaps.begin(), f.gaps.end(), gap) == f.gaps.end()) {
            f.gaps.push_back(gap);
        }
    }

    void resolve(const Trophy& trophy, Track& t) {
        const Rule& rule = trophy.rule;
        if (rule.kind == Kind::GapId) {
            const int set = trophy.set == Set::Thps3 ? opentony::runtime::arcade::kThps3Set : opentony::runtime::arcade::kThps4Set;
            if (const auto* row = import_.gap(trophy.set, rule.number); row != nullptr && st::counted_gap_level(set, *row) >= 0) {
                t.wanted[0] = gap_number(st::counted_gap_level(set, *row), st::landed_gap_name(*row));
            }
        } else if (rule.kind == Kind::Gap) {
            for (std::size_t k = 0; k < static_cast<std::size_t>(rule.target); ++k) {
                for (int level = 0; level < sc::kThps3First; ++level) {
                    if ((rule.levels & bit(level)) != 0) {
                        t.wanted[k] = gap_number(level, rule.names[k]);
                    }
                }
            }
        } else {
            for (std::size_t k = 0; k < rule.names.size() && rule.names[k] != nullptr; ++k) {
                const std::string name = rule.names[k];
                const auto at = std::find(named_.begin(), named_.end(), name);
                t.wanted[k] = static_cast<int>(at - named_.begin());
                if (at == named_.end()) {
                    named_.push_back(name);
                }
            }
        }
    }
    // the number of a landed trick's name, a new one looked up once
    int trick_number(const std::string& text) {
        const std::string lower = st::detail::lower(text);
        if (const auto at = trick_names_.find(lower); at != trick_names_.end()) {
            return at->second;
        }
        if (tricks_.size() >= kMaxTricks) {
            return -1;
        }
        Name n;
        n.kind = st::trick_kind(lower);
        if (st::is_special_name(lower)) {
            n.different[static_cast<std::size_t>(Tricks::Specials)] = different(Tricks::Specials, st::match_key(lower));
            const std::string shown = st::shown_name(lower);
            for (std::size_t k = 0; k < named_.size(); ++k) {
                // (either may be the short form, "nose man.")
                n.named |= st::catalog_matches(named_[k], lower) || st::catalog_matches(shown, named_[k]) ? bit(static_cast<int>(k)) : 0;
            }
        } else if (n.kind != st::TrickKind::bonus) {
            n.different[static_cast<std::size_t>(Tricks::Ordinary)] = different(Tricks::Ordinary, st::match_key(lower));
            for (const char* grind : st::kGrindNames) {
                if (st::detail::lower(grind) == lower) {
                    n.different[static_cast<std::size_t>(Tricks::Grinds)] = different(Tricks::Grinds, lower);
                }
            }
        }
        const int number = static_cast<int>(tricks_.size());
        tricks_.push_back(n);
        trick_names_.emplace(lower, number);
        return number;
    }
    int different(Tricks which, const std::string& key) {
        auto& keys = keys_[static_cast<std::size_t>(which)];
        return keys.try_emplace(key, static_cast<int>(keys.size())).first->second;
    }

    [[nodiscard]] int career_count(const Rule& rule, std::size_t skater, const Facts* now) const {
        int n = 0;
        for (int level = 0; level < kLevels; ++level) {
            if ((rule.levels & bit(level)) != 0) {
                n += rules::count((goals_[book(rule)][skater][static_cast<std::size_t>(level)] | (now != nullptr && now->level == level ? now->goals : 0u)) & career_goals(level));
            }
        }
        return n;
    }

    void apply(const Rule& rule, Track& t, const Facts& f) const {
        if (rule.kind != Kind::Career && rule.levels != kAnyLevel && (rule.levels & bit(f.level)) == 0) {
            return;
        }
        if (rule.skater != kAnySkater && (f.skater < rule.skater || f.skater > rule.skater_to)) {
            return;
        }
        if ((rule.moves != 0 && f.moves != rule.moves) || (rule.zero_stats && !f.zero_stats)) {
            return;
        }
        const auto have = [&t](std::uint64_t more) {
            t.have |= more;
            t.value = rules::count(t.have);
        };
        const auto top = [&t](std::int64_t value) { t.value = std::max(t.value, value); };
        const std::int64_t stat = f.stats[static_cast<std::size_t>(rule.stat)];
        switch (rule.kind) {
        case Kind::WholeSet: break;
        case Kind::Visits: t.value += f.visit ? 1 : 0; break;
        case Kind::Sum: t.value += stat; break;
        case Kind::Best: top(stat); break;
        case Kind::Trick:
        case Kind::EachTrick:
        case Kind::InOneVisit: {
            std::uint64_t landed = 0;
            for (const Facts::Landed& one : f.tricks) {
                const std::uint64_t named = one.trick >= 0 ? tricks_[static_cast<std::size_t>(one.trick)].named : 0;
                for (std::size_t k = 0; named != 0 && k < t.wanted.size(); ++k) {
                    if (t.wanted[k] >= 0 && (named & bit(t.wanted[k])) != 0) {
                        landed |= bit(static_cast<int>(k));
                        t.value += rule.kind == Kind::Trick ? one.times : 0;
                    }
                }
            }
            if (rule.kind == Kind::EachTrick) {
                have(landed);
            } else if (rule.kind == Kind::InOneVisit) {
                top(rules::count(landed));
            }
            break;
        }
        case Kind::OfKind:
            for (const Facts::Landed& one : f.tricks) {
                t.value += one.trick >= 0 && tricks_[static_cast<std::size_t>(one.trick)].kind == static_cast<st::TrickKind>(rule.number) ? one.times : 0;
            }
            break;
        case Kind::Different: {
            const std::size_t which = static_cast<std::size_t>(rule.number);
            std::bitset<kMaxTricks> all = seen_[which];
            for (const Facts::Landed& one : f.tricks) {
                if (const int n = one.trick >= 0 ? tricks_[static_cast<std::size_t>(one.trick)].different[which] : -1; n >= 0) {
                    all.set(static_cast<std::size_t>(n));
                }
            }
            t.value = static_cast<std::int64_t>(all.count());
            break;
        }
        case Kind::Days: t.value += f.visit && f.day > last_day_ ? 1 : 0; break;   // (the visits come by date)
        case Kind::StartHour: top(f.visit && f.hour >= rule.number && f.hour <= rule.number_to ? 1 : 0); break;
        case Kind::Skaters:
            if (f.visit && skater_ms_[slot(f.skater)] + f.millis >= rule.number) {
                have(bit(f.skater));
            }
            break;
        case Kind::Levels:
            if (f.visit) {
                have(bit(f.level));
            }
            break;
        case Kind::Score: top(f.score); break;
        case Kind::Combo: top(f.combo); break;
        case Kind::EachMoves:
            if (f.moves != 0 && f.combo >= rule.number) {
                have(bit(f.moves));
            }
            break;
        case Kind::SpeedRunUnder:
            if (f.speed_run_ms > 0 && f.all_goals && (t.value == 0 || f.speed_run_ms < t.value)) {
                t.value = f.speed_run_ms;
            }
            break;
        case Kind::SpeedRuns:
            if (f.speed_run_ms >= 0 && (f.all_goals || !rule.flag)) {
                have(bit(f.level));
            }
            break;
        case Kind::Medal: top(f.medal); break;
        case Kind::Golds:
            if (f.medal >= kGold) {
                have(bit(f.level));
            }
            break;
        case Kind::Gap:
        case Kind::GapId:
            for (const int gap : f.gaps) {
                for (std::size_t k = 0; k < t.wanted.size(); ++k) {
                    if (t.wanted[k] == gap) {
                        have(bit(static_cast<int>(k)));
                    }
                }
            }
            break;
        case Kind::Gaps:
        case Kind::AllGaps: {
            if (f.gaps.empty()) {
                break;
            }
            const std::bitset<kMaxGaps>& before = gaps_[rule.zero_stats ? 1 : 0];
            std::array<int, kLevels> found{}, all{};
            for (std::size_t gap = 0; gap < gap_levels_.size(); ++gap) {
                const std::size_t level = static_cast<std::size_t>(gap_levels_[gap]);
                ++all[level];
                found[level] += before.test(gap) ? 1 : 0;
            }
            for (const int gap : f.gaps) {
                found[static_cast<std::size_t>(gap_levels_[static_cast<std::size_t>(gap)])] += before.test(static_cast<std::size_t>(gap)) ? 0 : 1;
            }
            t.value = 0;
            for (std::size_t level = 0; level < found.size(); ++level) {
                if ((rule.levels & bit(static_cast<int>(level))) != 0) {
                    t.value += rule.kind == Kind::Gaps ? found[level] : all[level] > 0 && found[level] == all[level] ? 1 : 0;
                }
            }
            break;
        }
        case Kind::Goals:
            if (const int goal = goal_row(rule.number, f.level); goal >= 0 && (f.goals & (1u << goal)) != 0) {
                have(bit(f.level));
            }
            break;
        case Kind::GoalSkaters:
            if ((f.goals & (1u << rule.number)) != 0) {
                have(bit(f.skater));
            }
            break;
        case Kind::Career:
            if (f.goals != 0 && slot(f.skater) != static_cast<std::size_t>(kSkaters - 1)) {   // (one the files do not name is nobody's career)
                top(career_count(rule, slot(f.skater), &f));
            }
            break;
        case Kind::ProGoals: {
            int n = 0;
            for (std::size_t level = 0; level < pro_goals_.size() && f.goals != 0; ++level) {
                std::uint32_t got = static_cast<int>(level) == f.level ? f.goals : 0u;
                for (std::size_t skater = 0; pro_goals_[level] != 0 && skater < goals_[0].size(); ++skater) {
                    got |= goals_[0][skater][level];
                }
                n += rules::count(got & pro_goals_[level]);
            }
            top(n);
            break;
        }
        }
    }

    Import import_;
    std::array<Tracked, kCount> tracks_{};
    std::map<std::pair<int, std::string>, int> gap_names_;   // level and lower-case name (gap_case's) to its number
    std::vector<int> gap_levels_;                            // by number
    std::vector<std::string> named_;                         // the tricks the table names
    std::map<std::string, int> trick_names_;                 // lower case, marks and all, to a place in tricks_
    std::vector<Name> tricks_;
    std::array<std::map<std::string, int>, 3> keys_;
    std::array<std::bitset<kMaxTricks>, 3> seen_;            // by Tricks: the different ones landed
    std::array<std::bitset<kMaxGaps>, 2> gaps_;              // found, and found with zero stats
    std::array<std::int64_t, kSkaters> skater_ms_{};
    std::array<std::array<std::array<std::uint32_t, kLevels>, kSkaters>, kZeroBook + 1> goals_{};   // by `book`
    std::array<int, kLevels> horse_{}, contest_{};           // THPS4's rows, -1 none
    std::array<std::uint32_t, kLevels> pro_goals_{};
    std::int64_t last_day_ = -1;
};

}  // namespace opentony::trophies
