// Arcade Mode's COMPETITION ladder (the person, 2026-12-18): the levels in order of difficulty (runtime/arcade_lists.hpp kCompetitionLadder), each skater's best medal on
// each, which levels are open, the purse each medal pays and the lines under the list. Portable, no game memory: standalone_challenge.cpp gives the medal a
// competition ends with and sets the judging; the front end asks for the list's medals and the two lines. opentony_arcade_competition_test drives it.
//
// The person's rules (2026-12-18): the first level is open, any medal opens the next; a medal only ever goes up; each level has a purse ($3,000 on the first,
// $500 more each step, the last $19,500: $150,000 over all 19, every level gold; the person, 2026-12-18), bronze pays 25% of it, silver 50%, gold all, an upgrade the difference. Levels are kept by their ladder id (THPS2's
// Warehouse, Skatepark Chicago and Downhill Jam, the stand-ins without THPS1, are THPS1's ids 14, 17, 19).
//
// The file (Saves\arcade_competition.tsv, beside highscores.tsv): a version line, a header, then one line a skater's level with a medal: skater (the Select Player
// row), ladder id, medal 1..3 (decimal). Read whole, written whole (a temporary file renamed over it). A line that does not read is skipped. Its absence is the
// first run of the ladder: the score file's old competition rows are moved aside then (standalone_challenge.cpp competition_load), judged by the old rules.
#pragma once

#include "../../runtime/arcade_lists.hpp"
#include "arcade_career.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace opentony::kitdll::arcade_competition {

namespace ar = opentony::runtime::arcade;

constexpr const char* kVersionLine = "# THPSource2 arcade competition v1";
constexpr const char* kHeaderLine = "skater\tlevel\tmedal";
constexpr const char* kFileName = "arcade_competition.tsv";
constexpr const char* kArchiveName = "highscores_competition_before_ladder.tsv";   // the score file's competition rows from before the ladder
constexpr int kLocked = -1;
enum Medal : int { kNone, kBronze, kSilver, kGold };
constexpr int kFirstPurse = 3000;
constexpr int kFinalPurse = 19500;   // the top of the ladder: all golds come to $150,000
constexpr int kPurseStep = 500;
constexpr int kHardSteps = 10;         // the last ten steps (Roswell on): falls cost more
constexpr int kHardBailPercent = 150;

// the medal of a competition's place (score_recorder.hpp medal_of_place's names): "gold" 3 .. "bronze" 1, anything else none
[[nodiscard]] inline int medal_of(const std::string& name) { return name == "gold" ? kGold : name == "silver" ? kSilver : name == "bronze" ? kBronze : kNone; }
[[nodiscard]] constexpr const char* medal_word(int medal) { return medal == kGold ? "GOLD" : medal == kSilver ? "SILVER" : medal == kBronze ? "BRONZE" : ""; }

// a level's purse by its step on the ladder (any list id); 0 off the ladder
[[nodiscard]] constexpr int purse(int id) {
    const int step = ar::competition_step(id);
    return step < 0 ? 0 : step == ar::kCompetitionSteps - 1 ? kFinalPurse : kFirstPurse + kPurseStep * step;
}
// what a medal pays of a purse
[[nodiscard]] constexpr int paid(int id, int medal) {
    const int p = purse(id);
    return medal >= kGold ? p : medal == kSilver ? p / 2 : medal == kBronze ? p / 4 : 0;
}

// The judging of a level (Competition::judge_score): t_mid, t_high, t_low; all 0 for THPS2's own contests (their level row's, retail's)
struct Judging {
    std::uint32_t thresholds[3] = {0, 0, 0};
    int bail_percent = 100;
};
[[nodiscard]] constexpr Judging judging(int id) {
    Judging out;
    const int step = ar::competition_step(id);
    if (step < 0 || ar::kCompetitionLadder[step].stock) {
        return out;
    }
    const std::uint32_t top = static_cast<std::uint32_t>(ar::kCompetitionLadder[step].top);
    out.thresholds[0] = top;
    out.thresholds[1] = top / 20 * 15;
    out.thresholds[2] = top / 2;
    out.bail_percent = step >= ar::kCompetitionSteps - kHardSteps ? kHardBailPercent : 100;
    return out;
}
// one skater's medals, by ladder id
class Progress {
public:
    [[nodiscard]] int medal(int id) const {
        const auto it = medals_.find(ar::ladder_id(id));
        return it == medals_.end() ? kNone : it->second;
    }
    // open: the list's first level, any medal on the one before it in the list, or a medal of its own
    [[nodiscard]] bool open(int id, const std::vector<int>& list) const {
        for (std::size_t k = 0; k < list.size(); ++k) {
            if (list[k] == id) {
                return k == 0 || medal(list[k - 1]) >= kBronze || medal(id) >= kBronze;   // a medal won is never locked away (the 2026-12-20 reorder)
            }
        }
        return false;
    }
    // the medal on the list's line: kLocked, or kNone..kGold
    [[nodiscard]] int state(int id, const std::vector<int>& list) const { return open(id, list) ? medal(id) : kLocked; }
    // a competition ended with `medal`: kept when better; the cash it added
    int award(int id, int medal) {
        const int was = this->medal(id);
        if (medal <= was || ar::competition_step(id) < 0) {
            return 0;
        }
        medals_[ar::ladder_id(id)] = medal;
        return paid(id, medal) - paid(id, was);
    }
    [[nodiscard]] int cash(const std::vector<int>& list) const {
        int sum = 0;
        for (int id : list) {
            sum += paid(id, medal(id));
        }
        return sum;
    }
    [[nodiscard]] int count(const std::vector<int>& list, int medal) const {
        int n = 0;
        for (int id : list) {
            n += this->medal(id) == medal ? 1 : 0;
        }
        return n;
    }
    // the line under the list for every level: "GOLD 1/19   CASH $3,750 OF $150,000"
    [[nodiscard]] std::string totals_text(const std::vector<int>& list, bool extended_font_characters = false) const {
        int all = 0;
        for (int id : list) {
            all += purse(id);
        }
        return "GOLD " + std::to_string(count(list, kGold)) + "/" + std::to_string(list.size()) + "   CASH " +
               arcade_career::dollars(cash(list)) + (extended_font_characters ? "/" : " OF ") + arcade_career::dollars(all);
    }
    // the furthest open level of the list (the cursor's start), else the first
    [[nodiscard]] int furthest_open(const std::vector<int>& list) const {
        int out = list.empty() ? -1 : list.front();
        for (int id : list) {
            if (open(id, list)) {
                out = id;
            }
        }
        return out;
    }
    [[nodiscard]] const std::map<int, int>& all() const { return medals_; }
    void set(int id, int medal) { medals_[ar::ladder_id(id)] = medal; }

private:
    std::map<int, int> medals_;
};

// every skater's medals, and the file
class Ladder {
public:
    Progress& of(int skater) { return skaters_[skater]; }
    [[nodiscard]] const Progress* find(int skater) const {   // read only (PROGRESS's pages): null for a skater with no medal
        const auto it = skaters_.find(skater);
        return it == skaters_.end() ? nullptr : &it->second;
    }
    void read(std::istream& in) {
        skaters_.clear();
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty() || line[0] == '#' || line.rfind("skater\t", 0) == 0) {
                continue;
            }
            std::vector<int> f;
            std::size_t at = 0;
            bool bad = false;
            while (at <= line.size()) {
                const std::size_t tab = line.find('\t', at);
                const std::string field = line.substr(at, tab == std::string::npos ? std::string::npos : tab - at);
                if (field.empty() || field.size() > 4 || field.find_first_not_of("0123456789") != std::string::npos) {
                    bad = true;
                    break;
                }
                f.push_back(std::stoi(field));
                if (tab == std::string::npos) {
                    break;
                }
                at = tab + 1;
            }
            if (bad || f.size() != 3 || f[0] > 63 || ar::competition_step(f[1]) < 0 || f[2] < kBronze || f[2] > kGold) {
                continue;   // a line that does not read is skipped, never the file
            }
            skaters_[f[0]].set(f[1], f[2]);
        }
    }
    void write(std::ostream& out) const {
        out << kVersionLine << '\n' << kHeaderLine << '\n';
        for (const auto& [skater, progress] : skaters_) {
            for (const auto& [id, medal] : progress.all()) {
                if (medal >= kBronze) {
                    out << skater << '\t' << id << '\t' << medal << '\n';
                }
            }
        }
    }
    bool load(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            skaters_.clear();
            return false;
        }
        read(in);
        return true;
    }
    // written whole to a temporary beside it, then renamed over it
    bool save(const std::filesystem::path& path) const {
        std::filesystem::path temporary = path;
        temporary += ".tmp";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            if (!out) {
                return false;
            }
            write(out);
            if (!out) {
                return false;
            }
        }
        std::error_code error;
        std::filesystem::rename(temporary, path, error);
        return !error;
    }

private:
    std::map<int, Progress> skaters_;
};

// The score file's competition rows go to `archive` (appended after the file's own first lines, the version and header), the rest stay: the ladder's first run.
// Line-based (a row's second field is its mode), so a row this build cannot read stays as it is. Returns the rows moved, -1 when a file could not be written.
inline int archive_competition_rows(const std::filesystem::path& scores, const std::filesystem::path& archive) {
    std::ifstream in(scores, std::ios::binary);
    if (!in) {
        return 0;
    }
    std::vector<std::string> keep;
    std::vector<std::string> head;
    std::vector<std::string> moved;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::size_t tab = line.find('\t');
        const std::size_t tab2 = tab == std::string::npos ? std::string::npos : line.find('\t', tab + 1);
        const bool header = line.empty() || line[0] == '#' || line.rfind("date\t", 0) == 0;
        if (header) {
            head.push_back(line);
        }
        if (!header && tab2 != std::string::npos && line.compare(tab + 1, tab2 - tab - 1, "competition") == 0) {
            moved.push_back(line);
        } else {
            keep.push_back(line);
        }
    }
    in.close();
    if (moved.empty()) {
        return 0;
    }
    {
        const bool fresh = !std::filesystem::exists(archive);
        std::ofstream out(archive, std::ios::binary | std::ios::app);
        if (!out) {
            return -1;
        }
        if (fresh) {
            for (const std::string& h : head) {
                out << h << '\n';
            }
        }
        for (const std::string& m : moved) {
            out << m << '\n';
        }
        if (!out) {
            return -1;
        }
    }
    std::filesystem::path temporary = scores;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            return -1;
        }
        for (const std::string& k : keep) {
            out << k << '\n';
        }
        if (!out) {
            return -1;
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary, scores, error);
    return error ? -1 : static_cast<int>(moved.size());
}

}  // namespace opentony::kitdll::arcade_competition
