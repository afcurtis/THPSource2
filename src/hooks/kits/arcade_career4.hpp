// Arcade CAREER's THPS4 page (plans THPS4career.md F6): each skater's goals, medals and items on THPS4's eight levels, which are open, and the lines under the list.
// Portable, no game memory: standalone_thps4.cpp owns it, opentony_arcade_career4_test drives it. The levels' goals and prices are the player's import's
// (runtime/thps4_goals.hpp), never in this source.
//
// The rule is the original's (SLUS_014.85, the plan's Standing facts): the first level is open; the others are bought with goal points, in any order, and the price
// is taken from the points in hand. London also needs two of San Francisco, Alcatraz and Kona. The order of opening is a level's difficulty (its score targets):
// 0 for the first, one more for each bought. Not the original's: Little Big World is sold last. All the points there are pay for exactly all the levels, and it has
// no goals to earn any with: bought before the dear ones it would leave a skater who has got everything short of them (the test's walk over every order).
// It takes no step of difficulty (seven levels with goals, seven steps in the tables).
//
// The file (Saves\arcade_career4.tsv, beside arcade_career.tsv and not in it: an older build writes that one whole, without lines it cannot read): a version line, a
// header, then a line a skater's level: skater, level (0..7), the order it was bought in (0: not bought), the points paid, the goals got (a bit a row, the medals
// bits 28..30), the items (a bit each). Read whole, written whole (a temporary file renamed over it); more fields on a line are left out, a line that does not read is kept as it is.
#pragma once

#include "../../launcher/scores.hpp"
#include "../../runtime/thps4_career.hpp"
#include "arcade_career.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <istream>
#include <map>
#include <ostream>
#include <string>
#include <system_error>
#include <vector>

namespace opentony::kitdll::arcade_career4 {

namespace t4 = opentony::runtime::thps4;

constexpr int kFirstId = 32;   // the score file's ids: 32 + row
constexpr int kLevels = static_cast<int>(t4::kLevels);
constexpr int kSanFrancisco = 1, kAlcatraz = 2, kKona = 5, kLondon = 6, kLittleBigWorld = 7;
constexpr const char* kFileName = "arcade_career4.tsv";
constexpr const char* kVersionLine = "# THPSource2 arcade career THPS4 v1";
constexpr const char* kHeaderLine = "skater\tlevel\tbought\tpaid\tgoals\titems";

struct Level {
    int bought = 0;   // the order: 1 the first bought; 0 not
    int paid = 0;
    std::uint32_t got = 0;
    std::uint32_t items = 0;
};

enum class Sale { kOpen, kPoints, kLevels, kReady };   // open already; too few points; other levels first; can be bought

// the rows a level has a goal in
[[nodiscard]] inline int goals_of(const t4::Goals& goals, int row) {
    if (row < 0 || row >= static_cast<int>(goals.levels.size())) {
        return 0;
    }
    const auto& rows = goals.levels[static_cast<std::size_t>(row)].goals;
    return static_cast<int>(std::count_if(std::begin(rows), std::end(rows), [](const t4::Goal& g) { return g.type != t4::kEmpty; }));
}
[[nodiscard]] inline int price(const t4::Goals& goals, int row) {
    return row >= 0 && row < static_cast<int>(goals.levels.size()) ? static_cast<int>(goals.levels[static_cast<std::size_t>(row)].price) : 0;
}
[[nodiscard]] inline std::string name_of(int row) {
    std::string name = opentony::scores::level_name(kFirstId + row);
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return name;
}
[[nodiscard]] inline std::string points_text(int n) { return std::to_string(n) + (n == 1 ? " GOAL POINT" : " GOAL POINTS"); }
[[nodiscard]] inline std::string points_short(int n) { return std::to_string(n) + (n == 1 ? " POINT" : " POINTS"); }
// a level's contests (their golds are goals too)
[[nodiscard]] inline int contests_of(const t4::Goals& goals, int row) {
    int n = 0;
    for (int k = 0; row >= 0 && row < static_cast<int>(goals.levels.size()) && k < static_cast<int>(t4::kRows); ++k) {
        n += goals.levels[static_cast<std::size_t>(row)].goals[k].type == t4::kContest ? 1 : 0;
    }
    return n;
}

class Progress {
public:
    [[nodiscard]] const Level& level(int row) const { return levels_[static_cast<std::size_t>(row)]; }
    void set(int row, const Level& at) { levels_[static_cast<std::size_t>(row)] = at; }
    [[nodiscard]] bool open(int row) const { return row == 0 || (row > 0 && row < kLevels && level(row).bought > 0); }
    [[nodiscard]] int goals() const {
        int sum = 0;
        for (const Level& at : levels_) {
            sum += t4::goals_got(at.got);
        }
        return sum;
    }
    [[nodiscard]] int points() const {
        int sum = 0;
        for (const Level& at : levels_) {
            sum += t4::goal_points(at.got);
        }
        return sum;
    }
    [[nodiscard]] int balance() const {
        int sum = points();
        for (const Level& at : levels_) {
            sum -= at.paid;
        }
        return std::max(sum, 0);
    }
    [[nodiscard]] int medals() const {
        return static_cast<int>(std::count_if(levels_.begin(), levels_.end(), [](const Level& at) { return t4::medal_got(at.got) > 0; }));
    }
    // got on the levels but `row`, for the pros' goals
    [[nodiscard]] int elsewhere(int row) const { return goals() - t4::goals_got(level(row).got); }
    [[nodiscard]] bool pro_elsewhere(const t4::Goals& goals, int row) const {
        for (int k = 0; k < std::min(kLevels, static_cast<int>(goals.levels.size())); ++k) {
            if (k != row && t4::pro_got(goals.levels[static_cast<std::size_t>(k)], level(k).got)) {
                return true;
            }
        }
        return false;
    }
    [[nodiscard]] int difficulty(int row) const {
        if (row <= 0 || row >= kLittleBigWorld || level(row).bought == 0) {
            return 0;
        }
        int before = 1;
        for (int k = 1; k < kLittleBigWorld; ++k) {
            before += level(k).bought > 0 && level(k).bought < level(row).bought ? 1 : 0;
        }
        return std::min(before, static_cast<int>(t4::kDifficulties) - 1);
    }
    [[nodiscard]] bool complete(const t4::Goals& goals, int row) const { return open(row) && t4::goals_got(level(row).got) >= goals_of(goals, row); }
    [[nodiscard]] Sale sale(const t4::Goals& goals, int row) const {
        if (open(row)) {
            return Sale::kOpen;
        }
        if (row == kLondon && int{open(kSanFrancisco)} + int{open(kAlcatraz)} + int{open(kKona)} < 2) {
            return Sale::kLevels;
        }
        for (int k = 0; row == kLittleBigWorld && k < kLittleBigWorld; ++k) {
            if (!open(k)) {
                return Sale::kLevels;
            }
        }
        return balance() >= price(goals, row) ? Sale::kReady : Sale::kPoints;
    }
    bool buy(const t4::Goals& goals, int row) {
        if (sale(goals, row) != Sale::kReady) {
            return false;
        }
        int last = 0;
        for (const Level& at : levels_) {
            last = std::max(last, at.bought);
        }
        levels_[static_cast<std::size_t>(row)].bought = last + 1;
        levels_[static_cast<std::size_t>(row)].paid = price(goals, row);
        return true;
    }
    // the bits only ever go on; true when one is new
    bool merge(int row, std::uint32_t got, std::uint32_t items) {
        Level& at = levels_[static_cast<std::size_t>(row)];
        const bool fresh = (got & ~at.got) != 0 || (items & ~at.items) != 0;
        at.got |= got;
        at.items |= items;
        return fresh;
    }
    // another file's or session's progress of the same skater: what it got, and the levels it bought that this one has not
    void join(const Progress& other) {
        int last = 0;
        for (std::size_t row = 0; row < levels_.size(); ++row) {
            merge(static_cast<int>(row), other.levels_[row].got, other.levels_[row].items);
            last = std::max(last, levels_[row].bought);
        }
        for (int order = 1; order <= kLevels; ++order) {
            for (std::size_t row = 0; row < levels_.size(); ++row) {
                if (other.levels_[row].bought == order && levels_[row].bought == 0) {
                    levels_[row].bought = ++last;
                    levels_[row].paid = other.levels_[row].paid;
                }
            }
        }
    }
    // the first level that could be bought now, -1 none
    [[nodiscard]] int for_sale(const t4::Goals& goals) const {
        for (int row = 1; row < kLevels; ++row) {
            if (sale(goals, row) == Sale::kReady) {
                return row;
            }
        }
        return -1;
    }

    // the two lines under the list, laid out as the other games' (arcade_career.hpp text, total_text); `asking`: the level was pressed once, a second press buys it;
    // `button`: what buys it, as the button prompts name it (empty: without them)
    [[nodiscard]] std::string text(const t4::Goals& goals, int row, bool asking = false, bool extended_font_characters = false, const std::string& button = {}) const {
        const std::string cost = points_short(price(goals, row));
        switch (sale(goals, row)) {
        case Sale::kReady: return (asking ? "PRESS " + (button.empty() ? "" : button + " ") + "AGAIN TO BUY, " : "LOCKED   PRESS " + (button.empty() ? "" : button + " ") + "TO BUY, ") + cost;
        case Sale::kPoints: return "LOCKED   NEEDS " + cost;
        case Sale::kLevels: return row == kLondon ? "LOCKED   NEEDS 2 OF SAN FRANCISCO, ALCATRAZ, KONA" : "LOCKED   NEEDS EVERY OTHER LEVEL, " + cost;
        case Sale::kOpen: break;
        }
        const int all = goals_of(goals, row);
        const std::string at = all == 0               ? "NO GOALS HERE"
                               : complete(goals, row) ? "COMPLETE"
                                                      : "GOALS " + arcade_career::count_text(t4::goals_got(level(row).got), all, extended_font_characters);
        int next = -1;   // the cheapest level that points alone would open, the first of the list at one price
        for (int k = 1; k < kLevels; ++k) {
            const Sale s = sale(goals, k);
            if ((s == Sale::kReady || s == Sale::kPoints) && (next < 0 || price(goals, k) < price(goals, next))) {
                next = k;
            }
        }
        return next < 0 ? at : at + "   NEXT: " + name_of(next) + ", " + points_short(price(goals, next));
    }
    [[nodiscard]] std::string second_text(const t4::Goals& goals, int row, bool asking = false, bool extended_font_characters = false) const {
        if (asking && row >= 0 && sale(goals, row) == Sale::kReady) {
            return "YOU HAVE " + points_short(balance()) + "   THIS CANNOT BE UNDONE";
        }
        int all = 0, gold = 0, gold_of = 0;
        for (int k = 0; k < kLevels; ++k) {
            all += goals_of(goals, k);
            gold += t4::medal_got(level(k).got) == 3 ? 1 : 0;
            gold_of += contests_of(goals, k);
        }
        return arcade_career::totals_line(this->goals(), all, gold, gold_of, extended_font_characters) + "   " + points_short(balance());
    }

    [[nodiscard]] bool empty() const {
        return std::all_of(levels_.begin(), levels_.end(), [](const Level& at) { return at.got == 0 && at.items == 0 && at.bought == 0; });
    }

private:
    std::array<Level, t4::kLevels> levels_{};
};

// what the game's PROGRESS and the launcher's Progress pages count of a skater (`p` null: one with no progress)
struct Totals {
    int goals = 0, goals_of = 0;
    int levels = 0, levels_of = 0;   // complete, of those with goals
    int open = 0;                    // the first and those bought, of kLevels
    int gold = 0, silver = 0, bronze = 0, contests = 0;
    int points = 0;                  // in hand
    [[nodiscard]] int medals() const { return gold + silver + bronze; }
};
[[nodiscard]] inline Totals totals(const t4::Goals& goals, const Progress* p) {
    static const Progress kNone;
    const Progress& at = p != nullptr ? *p : kNone;
    Totals t;
    for (int row = 0; row < kLevels; ++row) {
        const int all = goals_of(goals, row), medal = t4::medal_got(at.level(row).got);
        t.goals_of += all;
        t.levels_of += all > 0 ? 1 : 0;
        t.levels += all > 0 && at.complete(goals, row) ? 1 : 0;
        t.open += at.open(row) ? 1 : 0;
        t.contests += contests_of(goals, row);
        t.gold += medal == 3 ? 1 : 0;
        t.silver += medal == 2 ? 1 : 0;
        t.bronze += medal == 1 ? 1 : 0;
    }
    t.goals = at.goals();
    t.points = at.balance();
    return t;
}

// A level's goals as VIEW GOALS lists them, in the disc's order: the name and, on the right, DONE, the contest's medal so far, or what a goal still waits for
struct Row {
    int row = 0;
    std::string name;
    std::string state;
    bool got = false;
    bool waits = false;   // not in the level yet
};
[[nodiscard]] inline std::vector<Row> goal_rows(const t4::Goals& goals, int level, std::uint32_t got, int goals_elsewhere, bool pro_elsewhere) {
    std::vector<Row> out;
    if (goals_of(goals, level) == 0) {
        return out;
    }
    const t4::Level& at = goals.levels[static_cast<std::size_t>(level)];
    const bool pros = goals_elsewhere + t4::goals_got(got) >= t4::Career::kProGoals, pro = pro_elsewhere || t4::pro_got(at, got);
    for (int k = 0; k < static_cast<int>(t4::kRows); ++k) {
        const t4::Goal& g = at.goals[k];
        if (g.type == t4::kEmpty) {
            continue;
        }
        const std::vector<std::string> words = t4::plain_lines(g.name, 0);
        Row r{k, words.empty() ? std::string() : words.front(), "", (got & (1u << k)) != 0, false};
        if (r.got) {
            r.state = g.type == t4::kContest ? "GOLD" : "DONE";
        } else if (g.skater != -1 && !pros) {
            r.state = "AFTER " + std::to_string(t4::Career::kProGoals) + " GOALS";
        } else if (g.skater == -2 && !pro) {
            r.state = "AFTER A PRO GOAL";
        } else if ((g.needs & ~got) != 0) {
            r.state = "LATER";
        } else if (g.type == t4::kContest && t4::medal_got(got) > 0) {
            r.state = t4::medal_got(got) == 2 ? "SILVER" : "BRONZE";
        }
        r.waits = r.state.rfind("AFTER", 0) == 0 || r.state == "LATER";
        out.push_back(std::move(r));
    }
    return out;
}

// every skater's, and the file
class Career {
public:
    [[nodiscard]] const Progress* find(int skater) const {   // null: none
        const auto it = skaters_.find(skater);
        return it == skaters_.end() ? nullptr : &it->second;
    }
    Progress& of(int skater) { return skaters_[skater]; }
    void join(const Career& other) {
        for (const auto& [skater, progress] : other.skaters_) {
            skaters_[skater].join(progress);
        }
    }
    void read(std::istream& in) {
        skaters_.clear();
        kept_.clear();
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty() || line[0] == '#' || line.rfind("skater\t", 0) == 0) {
                continue;
            }
            std::array<unsigned long long, 6> f{};
            std::size_t fields = 0, at = 0;
            for (; fields < f.size() && at <= line.size(); ++fields) {
                const std::size_t tab = std::min(line.find('\t', at), line.size());
                const std::string field = line.substr(at, tab - at);
                if (field.empty() || field.size() > 10 || field.find_first_not_of("0123456789") != std::string::npos) {
                    break;
                }
                f[fields] = std::stoull(field);
                at = tab + 1;
            }
            if (fields < f.size() || f[0] > 63 || f[1] >= t4::kLevels || f[2] > 99 || f[3] > 999 || f[4] > 0xffffffffULL || f[5] > 0xffffffffULL) {
                kept_.push_back(line);
                continue;
            }
            skaters_[static_cast<int>(f[0])].set(static_cast<int>(f[1]), {static_cast<int>(f[2]), static_cast<int>(f[3]), static_cast<std::uint32_t>(f[4]), static_cast<std::uint32_t>(f[5])});
        }
    }
    void write(std::ostream& out) const {
        out << kVersionLine << '\n' << kHeaderLine << '\n';
        for (const auto& [skater, progress] : skaters_) {
            for (int row = 0; row < kLevels; ++row) {
                const Level& at = progress.level(row);
                if (at.bought != 0 || at.got != 0 || at.items != 0) {
                    out << skater << '\t' << row << '\t' << at.bought << '\t' << at.paid << '\t' << at.got << '\t' << at.items << '\n';
                }
            }
        }
        for (const std::string& line : kept_) {
            out << line << '\n';
        }
    }
    // false: there is a file and it cannot be read (it must not be written over)
    bool load(const std::filesystem::path& path) {
        skaters_.clear();
        kept_.clear();
        const opentony::spare::File file = opentony::spare::load(path, opentony::spare::good_career);   // (a damaged one is replaced from its spare copy)
        std::istringstream in(file.text);
        read(in);
        return file.state != opentony::spare::State::Unreadable;
    }
    bool save(const std::filesystem::path& path) const {
        std::filesystem::path temporary = path;
        temporary += ".tmp";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            if (out) {
                write(out);
                out.flush();
            }
            if (!out) {
                return false;
            }
        }
        opentony::spare::keep(path, opentony::spare::good_career);
        std::error_code error;
        std::filesystem::rename(temporary, path, error);
        return !error;
    }

private:
    std::map<int, Progress> skaters_;
    std::vector<std::string> kept_;
};

}  // namespace opentony::kitdll::arcade_career4
