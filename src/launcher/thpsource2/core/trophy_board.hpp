// What the Trophies page shows (plans trophies.md T5), without the drawing: every trophy with its log entry and how far it is, a set's rows filtered and sorted, the ones
// nearly there, what an opened row says. The page is app/trophies_page.cpp; the table, the rules and the log are src/launcher/trophies.hpp. Test: launcher_core_test.
#pragma once

#include "launcher/trophies.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace opentony::trophies {

enum class Show { All, Earned, ToEarn };
enum class Order { List, Grade, Newest, Closest };

struct BoardItem {
    bool earned = false;
    bool fresh = false;   // logged since the page was last looked at
    int place = -1;       // in the log
    How how = How::Past;
    std::string date;     // earned: when, where and with whom, as logged; empty and -1 where the records do not say
    int level = -1;
    int skater = -1;
    Progress progress;    // by the records: a trophy whose visits were deleted is earned all the same
    double share = 0.0;   // 0 to 1, 1 when earned
};

struct SetCount {
    int got = 0;
    int of = 0;
    [[nodiscard]] double share() const { return of > 0 ? static_cast<double>(got) / static_cast<double>(of) : 0.0; }
};

// The names of the log's entries from `from` on that were earned in play, in the log's order: what a session earned (the Last run card). Past play given meanwhile is not
inline std::vector<std::string> earned_in_play(const Log& log, int from) {
    std::vector<std::string> names;
    for (std::size_t n = static_cast<std::size_t>(std::max(from, 0)); n < log.entries.size(); ++n) {
        if (log.entries[n].how == How::Play) {
            names.emplace_back(kRows[static_cast<std::size_t>(log.entries[n].trophy)].name);
        }
    }
    return names;
}

class Board {
public:
    Board() : items_(kCount) {}
    // `seen`: how many trophies the log had when the page was last looked at ([Launcher] TrophiesSeen)
    Board(const World& world, const Log& log, int seen) : items_(kCount) {
        for (std::size_t k = 0; k < kCount; ++k) {
            BoardItem& item = items_[k];
            there_[static_cast<std::size_t>(kRows[k].set)] = world.there(kRows[k].set);
            item.progress = progress(k, world, log);
            item.share = item.progress.share(kRows[k].rule.kind == Kind::SpeedRunUnder);
        }
        for (std::size_t n = 0; n < log.entries.size(); ++n) {
            const Entry& e = log.entries[n];
            BoardItem& item = items_[static_cast<std::size_t>(e.trophy)];
            item.earned = true;
            item.place = static_cast<int>(n);
            item.fresh = item.place >= seen;
            item.how = e.how;
            item.date = e.date;
            item.level = e.level;
            item.skater = e.skater;
            item.share = 1.0;
        }
    }

    [[nodiscard]] const BoardItem& operator[](std::size_t trophy) const { return items_[trophy]; }
    [[nodiscard]] bool there(Set set) const { return there_[static_cast<std::size_t>(set)]; }

    [[nodiscard]] SetCount count(Set set) const {
        SetCount out;
        for (std::size_t k = 0; k < kCount; ++k) {
            out.of += kRows[k].set == set ? 1 : 0;
            out.got += kRows[k].set == set && items_[k].earned ? 1 : 0;
        }
        return out;
    }
    // over the sets that are there
    [[nodiscard]] SetCount count(Grade grade) const {
        SetCount out;
        for (std::size_t k = 0; k < kCount; ++k) {
            const bool counts = kRows[k].grade == grade && there(kRows[k].set);
            out.of += counts ? 1 : 0;
            out.got += counts && items_[k].earned ? 1 : 0;
        }
        return out;
    }
    [[nodiscard]] SetCount count() const {
        SetCount out;
        for (int g = 0; g < kGradeCount; ++g) {
            const SetCount one = count(static_cast<Grade>(g));
            out.got += one.got;
            out.of += one.of;
        }
        return out;
    }
    // the new ones by how they came, in the sets that are there; a grade's alone, or a set's
    template <typename Which>
    [[nodiscard]] int fresh(Which which) const {
        int out = 0;
        for (std::size_t k = 0; k < kCount; ++k) {
            out += items_[k].fresh && there(kRows[k].set) && which(kRows[k], items_[k]) ? 1 : 0;
        }
        return out;
    }
    [[nodiscard]] int fresh_past(Grade grade) const {
        return fresh([grade](const Trophy& t, const BoardItem& i) { return i.how == How::Past && t.grade == grade; });
    }

    static std::size_t platinum(Set set) {
        std::size_t k = 0;
        while (kRows[k].set != set || kRows[k].grade != Grade::Platinum) {
            ++k;
        }
        return k;
    }

    // a set's rows, its platinum left out (the page has it on top)
    [[nodiscard]] std::vector<std::size_t> rows(Set set, Show show, Order order) const {
        std::vector<std::size_t> out;
        for (std::size_t k = 0; k < kCount; ++k) {
            const Trophy& t = kRows[k];
            if (t.set == set && t.grade != Grade::Platinum && (show == Show::All || (show == Show::Earned) == items_[k].earned)) {
                out.push_back(k);
            }
        }
        const auto sorted = [&](auto before) {
            std::stable_sort(out.begin(), out.end(), [&](std::size_t a, std::size_t b) { return before(items_[a], items_[b]); });
        };
        switch (order) {
        case Order::List: break;
        case Order::Grade: std::stable_sort(out.begin(), out.end(), [](std::size_t a, std::size_t b) { return kRows[a].grade > kRows[b].grade; }); break;
        case Order::Newest:   // the dateless after the dated, then those still to earn
            sorted([](const BoardItem& a, const BoardItem& b) {
                return a.earned != b.earned ? a.earned : a.date != b.date ? a.date > b.date : a.place > b.place;
            });
            break;
        case Order::Closest:   // to being earned: the earned ones last
            sorted([](const BoardItem& a, const BoardItem& b) { return a.earned != b.earned ? b.earned : !a.earned && a.share > b.share; });
            break;
        }
        return out;
    }

    // up to three still to earn, the furthest along first, at least half done
    [[nodiscard]] std::vector<std::size_t> nearly(Set set) const {
        std::vector<std::size_t> out = rows(set, Show::ToEarn, Order::Closest);
        std::erase_if(out, [&](std::size_t k) { return items_[k].share < 0.5; });
        out.resize(std::min<std::size_t>(out.size(), 3));
        return out;
    }

private:
    std::vector<BoardItem> items_;
    std::array<bool, kSetCount> there_{};
};

// ---- words ----

// how far a trophy still to earn is: "2,718 / 5,000"; "Best: silver" or "Best: 4:12.30" where a count says nothing; empty for a deed not done
inline std::string how_far(std::size_t trophy, const Progress& p, st::Units units) {
    static constexpr const char* kMedals[] = {"", "bronze", "silver", "gold"};
    const Rule& rule = kRows[trophy].rule;
    if (counted(trophy)) {
        return value_text(trophy, p.value, units) + " / " + value_text(trophy, p.target, units);
    }
    if (p.value > 0 && (rule.kind == Kind::Medal || rule.kind == Kind::SpeedRunUnder)) {
        return "Best: " + (rule.kind == Kind::Medal ? std::string(kMedals[std::min<std::int64_t>(p.value, 3)]) : value_text(trophy, p.value, units));
    }
    return {};
}

// what to set in the launcher for a trophy that asks for a moveset or for zero stats, empty for the others
inline std::string how_to(std::size_t trophy) {
    const Trophy& t = kRows[trophy];
    if (t.rule.zero_stats) {
        return "Zero stats: in Settings > Player > Stats, set all ten stats to 0 and turn the deck bonus off. It is for Arcade Mode.";
    }
    if (t.rule.kind == Kind::EachMoves) {
        return "The moveset is in Settings > Player.";
    }
    if (t.rule.moves == 0) {
        return {};
    }
    const std::string set = "Set Moveset in Settings > Player to THPS" + std::to_string(t.rule.moves) + ". ";
    return set + (t.set == Set::Thps4 ? "THPS4 has no speed runs, so a goal this skater already has can't count again. Another skater starts afresh."
                                      : "A goal this skater already has counts when you get it again in a speed run.");
}

// the level a trophy is about, -1 for none or several
inline int level_of(std::size_t trophy, const Import& import) {
    const Rule& rule = kRows[trophy].rule;
    if (rule.kind == Kind::GapId) {
        const auto* row = import.gap(kRows[trophy].set, rule.number);
        return row == nullptr ? -1 : st::counted_gap_level(kRows[trophy].set == Set::Thps3 ? opentony::runtime::arcade::kThps3Set : opentony::runtime::arcade::kThps4Set, *row);
    }
    if (rule.levels == kAnyLevel || rules::count(rule.levels) != 1) {
        return -1;
    }
    int level = 0;
    while ((rule.levels >> level & 1) == 0) {
        ++level;
    }
    return level;
}
// the skater it asks for, -1 for any or several
inline int skater_of(std::size_t trophy) {
    const Rule& rule = kRows[trophy].rule;
    return rule.skater == rule.skater_to ? rule.skater : -1;
}
// the Leaderboard's board it goes by
enum class ScoreBoard { None, Scores, SpeedRuns, Competitions, Combos };
inline ScoreBoard score_board(std::size_t trophy) {
    switch (kRows[trophy].rule.kind) {
    case Kind::Score: return ScoreBoard::Scores;
    case Kind::Combo:
    case Kind::EachMoves: return ScoreBoard::Combos;
    case Kind::SpeedRunUnder:
    case Kind::SpeedRuns: return ScoreBoard::SpeedRuns;
    case Kind::Medal:
    case Kind::Golds: return ScoreBoard::Competitions;
    default: return ScoreBoard::None;
    }
}

// What is still to go of a trophy that asks for several things, a level or a skater a line: "Hangar", "Hangar: 3 goals", "Tony Hawk", a trick's or a gap's name
struct ToGo {
    std::string text;
    int level = -1;
    int skater = -1;       // a skater to go; not whose career it is
    std::string tip;       // the goals by name, where they are known
};
inline std::vector<ToGo> to_go(std::size_t trophy, const World& world) {
    std::vector<ToGo> out;
    std::vector<int> goals;
    for (const Part& part : world.missing(trophy)) {
        if (!part.name.empty()) {
            out.push_back({part.name, -1, -1, {}});
        } else if (part.level < 0) {
            out.push_back({sc::skater_name(part.skater), -1, part.skater, {}});
        } else if (kRows[trophy].rule.kind != Kind::Career) {
            out.push_back({sc::level_name(part.level), part.level, -1, {}});
        } else {   // the career's goals, counted a level
            if (out.empty() || out.back().level != part.level) {
                out.push_back({{}, part.level, -1, {}});
                goals.push_back(0);
            }
            ToGo& line = out.back();
            const int n = ++goals.back();
            line.text = std::string(sc::level_name(part.level)) + ": " + std::to_string(n) + (n == 1 ? " goal" : " goals");
            if (const char* const* names = st::level_goals(part.level); names != nullptr && part.goal < st::level_goal_count(part.level)) {
                line.tip += (line.tip.empty() ? "" : "\n") + std::string(names[part.goal]);
            }
        }
    }
    return out;
}

}  // namespace opentony::trophies
