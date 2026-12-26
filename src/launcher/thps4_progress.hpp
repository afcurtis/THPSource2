// THPS4's own career on the launcher's Progress pages (plans THPS4career.md F7): each skater's goals, medals, points and open levels from the game's
// Saves\arcade_career4.tsv, over the import's goals4.bin. The file, the prices and the sums are the game's (hooks/kits/arcade_career4.hpp), the goals' texts as
// the game shows them (thps4_goals.hpp settle: the disc's own when its tricks are imported, else the stand-ins). Only read: nothing here writes the save. No goals (no import, or one from before them): empty() and every sum 0.
#pragma once

#include "hooks/kits/arcade_career4.hpp"
#include "launcher/stats.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace opentony::thps4_progress {

namespace c4 = opentony::kitdll::arcade_career4;
namespace t4 = opentony::runtime::thps4;

// a goal of a level's page: who has it (ids, the roster's order)
struct Row {
    std::string name;
    std::vector<int> skaters;
    bool contest = false;               // got with gold; these: whose best is less
    std::vector<int> silver, bronze;
    bool pro = false;                   // waits for a hundred goals
};

class Progress {
public:
    // `goals_file` empty: the import has none; `disc_tricks`: the merged trick list has all of t4::kDiscTricks
    void load(const std::filesystem::path& goals_file, const std::filesystem::path& saves, bool disc_tricks) {
        goals_ = {};
        career_ = {};
        if (goals_file.empty()) {
            return;
        }
        std::ifstream in(goals_file, std::ios::binary);
        goals_ = t4::parse_goals({std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
        t4::settle(goals_, disc_tricks);
        (void)career_.load(saves / c4::kFileName);   // no file, or one that does not read: nobody has any yet
    }
    [[nodiscard]] bool empty() const { return goals_.empty(); }
    // a board level's (32..39) goals; 0: not THPS4's, none there (Little Big World), or no goals in the import
    [[nodiscard]] int goals_of(int level) const { return opentony::scores::is_thps4(level) ? c4::goals_of(goals_, level - c4::kFirstId) : 0; }
    [[nodiscard]] int goals_got(int skater, int level) const { return goals_of(level) == 0 ? 0 : t4::goals_got(at(skater, level).got); }
    // the best medal in the level's contest: 3 gold, 2 silver, 1 bronze, 0 none
    [[nodiscard]] int medal(int skater, int level) const { return goals_of(level) == 0 ? 0 : t4::medal_got(at(skater, level).got); }
    [[nodiscard]] bool open(int skater, int level) const { return !empty() && of(skater).open(level - c4::kFirstId); }
    [[nodiscard]] int price(int level) const { return c4::price(goals_, level - c4::kFirstId); }
    [[nodiscard]] c4::Totals totals(int skater) const { return empty() ? c4::Totals{} : c4::totals(goals_, career_.find(skater)); }
    // a skater's contest medals of the other games (stats.hpp skater_medals) with THPS4's, as the game's PROGRESS counts its GOLD; unchanged without goals. For the
    // medal count alone: in a completion a THPS4 gold is one of the goals already
    [[nodiscard]] opentony::stats::SkaterMedals with_medals(opentony::stats::SkaterMedals m, int skater) const {
        const c4::Totals t = totals(skater);
        m.golds += t.gold, m.silvers += t.silver, m.bronzes += t.bronze, m.levels += t.contests;
        for (int level = c4::kFirstId; level < c4::kFirstId + opentony::scores::kThps4Count; ++level) {
            if (medal(skater, level) == 3) {
                m.gold_levels.push_back(level);
            }
        }
        return m;
    }
    // a skater's goals and golds, the golds shared: each is one of the goals (stats.hpp Completion)
    [[nodiscard]] opentony::stats::Completion share(int skater) const {
        const c4::Totals t = totals(skater);
        opentony::stats::Completion out;
        out.goals = t.goals, out.goals_total = t.goals_of;
        out.golds = out.shared = t.gold;
        out.golds_total = out.shared_total = t.contests;
        return out;
    }
    // the skaters with the gold of a level's contest; none: no contest there
    [[nodiscard]] std::optional<std::vector<int>> gold_skaters(int level) const {
        for (const Row& r : rows(level)) {
            if (r.contest) {
                return r.skaters;
            }
        }
        return std::nullopt;
    }
    // got by any skater and all, as the other levels' goals are (stats.hpp level_completion)
    [[nodiscard]] std::pair<int, int> level_completion(int level) const {
        const std::vector<Row> all = rows(level);
        const auto got = std::count_if(all.begin(), all.end(), [](const Row& r) { return !r.skaters.empty(); });
        return {static_cast<int>(got), goals_of(level)};
    }
    // a level's goals got, a goal once a skater (Lifetime's count)
    [[nodiscard]] int goals_got_by_all(int level) const {
        int got = 0;
        for (const int skater : skaters()) {
            got += goals_got(skater, level);
        }
        return got;
    }
    [[nodiscard]] std::vector<int> opened_by(int level) const {
        std::vector<int> out;
        for (const int skater : skaters()) {
            if (open(skater, level)) {
                out.push_back(skater);
            }
        }
        return out;
    }
    [[nodiscard]] std::vector<Row> rows(int level) const {
        std::vector<Row> out;
        if (goals_of(level) == 0) {
            return out;
        }
        const t4::Level& on = goals_.levels[static_cast<std::size_t>(level - c4::kFirstId)];
        for (const c4::Row& r : c4::goal_rows(goals_, level - c4::kFirstId, 0, 0, false)) {
            const t4::Goal& g = on.goals[r.row];
            Row row{opentony::stats::gap_case(r.name), {}, g.type == t4::kContest, {}, {}, g.skater != -1};
            for (const int skater : skaters()) {
                const std::uint32_t got = at(skater, level).got;
                if ((got & (1u << r.row)) != 0) {
                    row.skaters.push_back(skater);
                } else if (row.contest && t4::medal_got(got) > 0) {
                    (t4::medal_got(got) == 2 ? row.silver : row.bronze).push_back(skater);
                }
            }
            out.push_back(std::move(row));
        }
        return out;
    }
    // the goals of a level a skater has yet to get, by name
    [[nodiscard]] std::vector<std::string> missing(int skater, int level) const {
        std::vector<std::string> out;
        if (goals_of(level) > 0) {
            for (const c4::Row& r : c4::goal_rows(goals_, level - c4::kFirstId, at(skater, level).got, 0, false)) {
                if (!r.got) {
                    out.push_back(opentony::stats::gap_case(r.name));
                }
            }
        }
        return out;
    }

private:
    [[nodiscard]] static std::vector<int> skaters() {
        std::vector<int> out;
        for (int k = 0; k < opentony::runtime::new_skaters::kSlots; ++k) {
            if (opentony::stats::is_counted_skater(k)) {
                out.push_back(k);
            }
        }
        return out;
    }
    [[nodiscard]] const c4::Progress& of(int skater) const {
        static const c4::Progress kNone;
        const c4::Progress* p = career_.find(skater);
        return p != nullptr ? *p : kNone;
    }
    [[nodiscard]] const c4::Level& at(int skater, int level) const { return of(skater).level(level - c4::kFirstId); }

    t4::Goals goals_;
    c4::Career career_;
};

}  // namespace opentony::thps4_progress
