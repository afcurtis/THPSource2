// Arcade Mode's CAREER (plans ArcadeMode.md A11): the two chains of goal levels, the goals got on each (they stay got from run to run, as the career keeps them), which
// levels are open, and the line under the list. Progress is each skater's own (the person, 2026-12-12, after a day of one shared progress). Portable, no game memory: standalone_challenge.cpp seeds and reads the career record's goal and cash words, the front end
// asks for the list's greyed lines and the progress text. opentony_arcade_career_test drives it.
//
// The person's rules (2026-12-12): THPS2's chain is Hangar, School II, NY City, Venice Beach, Philadelphia; THPS1's Warehouse, School, Mall, Downtown, Downhill Jam,
// Streets; Hangar is open, THPS1's chain follows Philadelphia (2026-12-12); a level opens the next in its chain once half its goals are got (5 of THPS2's 10; 3 of THPS1's 6, the sixth "100% Goals", given with
// the other five since 2026-12-13: career.cpp check_clear). Level ids are the score file's (THPS2 0..12, THPS1 14..22, THPS3 23..31).
//
// THPS3's chain (plans THPS3goals.md G4; the person, 2026-12-21: a page of its own, open from Foundry with no THPS2 or THPS1 goals): its five goal levels in
// THPS3's career order, by the same rule (5 of 10). It is in the career only with the player's import: set_thps3_cash gives what its goals (goals.bin) and
// cash pickups (the TRGs) pay, read by the host; without it its levels are no career levels, but their progress stays in the file.
//
// The file (Saves\arcade_career.tsv, beside highscores.tsv): a version line, a header, then one line a skater's level: skater (the Select Player row), id, the goal
// word, the two cash words (decimal). Read whole, written whole (a temporary file renamed over it). A line that does not read is skipped; an unknown id is kept as it is.
// A v1 file's lines (no skater) are the shared progress of 2026-12-12: the first skater who has none takes them.
#pragma once

#include "../../launcher/scores.hpp"
#include "arcade_career_cash_generated.hpp"

#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace opentony::kitdll::arcade_career {

constexpr std::array<int, 5> kThps2Chain = {0, 1, 3, 4, 6};
constexpr std::array<int, 6> kThps1Chain = {14, 15, 16, 18, 19, 21};
constexpr std::array<int, 5> kThps3Chain = {23, 24, 26, 27, 29};   // Foundry, Los Angeles, Suburbia, Airport, Canada (Rio, Skater Island, Tokyo: contests; Downhill: no goals)
constexpr int kThps1First = 14;
constexpr const char* kVersionLine = "# THPSource2 arcade career v2";
constexpr const char* kHeaderLine = "skater\tlevel\tgoals\tcash0\tcash1";
constexpr int kShared = -1;   // a v1 line's owner: no skater yet

[[nodiscard]] constexpr bool thps1(int id) { return id >= kThps1First && id < kThps1First + 9; }

// the goals that count, as bits of the career record's goal word: THPS2's ten (the tenth is "100% Goals and Cash"), THPS1's seven (the sixth "100% Goals",
// the seventh the Sick score added 2026-12-20 in an empty row, so older progress keeps its bits)
[[nodiscard]] constexpr std::uint16_t countable(int id) { return thps1(id) ? 0x7f : 0x3ff; }
[[nodiscard]] constexpr int total(int id) { return thps1(id) ? 7 : 10; }
[[nodiscard]] constexpr int needed(int id) { return (total(id) + 1) / 2; }   // half, rounded up: 5 of 10, 4 of 7

// THPS3's levels' cash, from the player's import (empty: no import, or one with no goals); set once as Arcade starts
[[nodiscard]] inline std::vector<LevelCash>& thps3_cash() {
    static std::vector<LevelCash> cash;
    return cash;
}
[[nodiscard]] inline bool thps3_in() { return !thps3_cash().empty(); }
// taken only with every level of the chain, else none
inline bool set_thps3_cash(std::vector<LevelCash> cash) {
    bool whole = cash.size() == kThps3Chain.size();
    for (std::size_t k = 0; whole && k < cash.size(); ++k) {
        whole = cash[k].id == kThps3Chain[k];
    }
    thps3_cash() = whole ? std::move(cash) : std::vector<LevelCash>{};
    return whole;
}

[[nodiscard]] inline bool career_level(int id) {
    for (int level : kThps2Chain) {
        if (level == id) {
            return true;
        }
    }
    for (int level : kThps1Chain) {
        if (level == id) {
            return true;
        }
    }
    for (int level : kThps3Chain) {
        if (level == id) {
            return thps3_in();
        }
    }
    return false;
}

// CAREER's levels: THPS2's chain, then THPS1's (with THPS1 off, the 32-bit build, THPS2's alone), then THPS3's when it is in
[[nodiscard]] inline std::vector<int> levels(bool with_thps1) {
    std::vector<int> out(kThps2Chain.begin(), kThps2Chain.end());
    if (with_thps1) {
        out.insert(out.end(), kThps1Chain.begin(), kThps1Chain.end());
    }
    if (thps3_in()) {
        out.insert(out.end(), kThps3Chain.begin(), kThps3Chain.end());
    }
    return out;
}

// the level before this one: THPS1's chain follows THPS2's (THPS1's Warehouse opens with Philadelphia's half, the person 2026-12-12); -1 for Hangar, Foundry or a level in no chain
[[nodiscard]] constexpr int previous(int id) {
    if (id == kThps1Chain.front()) {
        return kThps2Chain.back();
    }
    for (std::size_t k = 1; k < kThps2Chain.size(); ++k) {
        if (kThps2Chain[k] == id) {
            return kThps2Chain[k - 1];
        }
    }
    for (std::size_t k = 1; k < kThps1Chain.size(); ++k) {
        if (kThps1Chain[k] == id) {
            return kThps1Chain[k - 1];
        }
    }
    for (std::size_t k = 1; k < kThps3Chain.size(); ++k) {
        if (kThps3Chain[k] == id) {
            return kThps3Chain[k - 1];
        }
    }
    return -1;
}

// the level after this one (Philadelphia's is THPS1's Warehouse), -1 for Streets and Canada
[[nodiscard]] constexpr int next(int id) {
    if (id == kThps2Chain.back()) {
        return kThps1Chain.front();
    }
    for (std::size_t k = 0; k + 1 < kThps2Chain.size(); ++k) {
        if (kThps2Chain[k] == id) {
            return kThps2Chain[k + 1];
        }
    }
    for (std::size_t k = 0; k + 1 < kThps1Chain.size(); ++k) {
        if (kThps1Chain[k] == id) {
            return kThps1Chain[k + 1];
        }
    }
    for (std::size_t k = 0; k + 1 < kThps3Chain.size(); ++k) {
        if (kThps3Chain[k] == id) {
            return kThps3Chain[k + 1];
        }
    }
    return -1;
}

struct Level {
    std::uint16_t goals = 0;
    std::uint32_t cash[2] = {0, 0};
};

// what a level's goals and cash pickups pay (arcade_career_cash_generated.hpp; THPS3's: thps3_cash); null for a level outside the career
[[nodiscard]] inline const LevelCash* level_cash(int id) {
    for (const LevelCash& at : kLevelCash) {
        if (at.id == id) {
            return &at;
        }
    }
    for (const LevelCash& at : thps3_cash()) {
        if (at.id == id) {
            return &at;
        }
    }
    return nullptr;
}

// the cash a level's got goals and pickups paid
[[nodiscard]] inline int cash(int id, const Level& at) {
    const LevelCash* c = level_cash(id);
    if (c == nullptr) {
        return 0;
    }
    int sum = 0;
    for (int goal = 0; goal < 10; ++goal) {
        if ((at.goals & countable(id) & (1u << goal)) != 0) {
            sum += c->goals[static_cast<std::size_t>(goal)];
        }
    }
    for (int pickup = 0; pickup < c->pickup_count; ++pickup) {
        if ((at.cash[pickup >> 5] & (1u << (pickup & 31))) != 0) {
            sum += c->pickups[static_cast<std::size_t>(pickup)];
        }
    }
    return sum;
}

// the whole career's cash: every goal and pickup of every level (THPS1's levels only with_thps1, THPS3's when it is in)
[[nodiscard]] inline int max_cash(bool with_thps1) {
    int sum = 0;
    for (const int id : levels(with_thps1)) {
        const LevelCash& at = *level_cash(id);
        for (int v : at.goals) {
            sum += v;
        }
        for (int k = 0; k < at.pickup_count; ++k) {
            sum += at.pickups[static_cast<std::size_t>(k)];
        }
    }
    return sum;
}

// $12,450
[[nodiscard]] inline std::string dollars(int amount) {
    std::string digits = std::to_string(amount < 0 ? 0 : amount);
    for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3) {
        digits.insert(static_cast<std::size_t>(at), ",");
    }
    return "$" + digits;
}

[[nodiscard]] inline int popcount16(std::uint16_t v) {
    int n = 0;
    for (; v != 0; v = static_cast<std::uint16_t>(v & (v - 1))) {
        ++n;
    }
    return n;
}

[[nodiscard]] inline std::string upper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

class Progress {
public:
    [[nodiscard]] Level level(int id) const {
        const auto it = levels_.find(id);
        return it == levels_.end() ? Level{} : it->second;
    }
    [[nodiscard]] int got(int id) const { return popcount16(static_cast<std::uint16_t>(level(id).goals & countable(id))); }
    [[nodiscard]] bool complete(int id) const { return got(id) >= total(id); }
    // open: Hangar, or the one before it has half its goals
    [[nodiscard]] bool open(int id) const {
        if (!career_level(id)) {
            return false;
        }
        const int before = previous(id);
        return before < 0 || got(before) >= needed(before);
    }
    // what a run's goal and cash words add (the bits only ever go on); true when anything is new
    bool merge(int id, std::uint16_t goals, std::uint32_t cash0, std::uint32_t cash1) {
        Level& at = levels_[id];
        const Level was = at;
        at.goals = static_cast<std::uint16_t>(at.goals | goals);
        at.cash[0] |= cash0;
        at.cash[1] |= cash1;
        return at.goals != was.goals || at.cash[0] != was.cash[0] || at.cash[1] != was.cash[1];
    }
    // the line under CAREER's list for the highlighted level
    [[nodiscard]] std::string text(int id, bool extended_font_characters = false) const {
        if (!open(id)) {
            const int before = previous(id);
            return "LOCKED  GET " + std::to_string(needed(before)) + " GOALS ON " + upper(opentony::scores::level_name(before));
        }
        std::string out = "GOALS " + std::to_string(got(id)) + (extended_font_characters ? "/" : " OF ") + std::to_string(total(id));
        if (complete(id)) {
            out += "  COMPLETE";
        } else if (const int after = next(id); after >= 0 && !open(after)) {
            out += "  GET " + std::to_string(needed(id)) + " FOR " + upper(opentony::scores::level_name(after));   // the cursor never rests on a locked line
        }
        return out;
    }
    // the cash this skater's goals and pickups paid, over the career's levels (THPS1's only with_thps1)
    [[nodiscard]] int cash_total(bool with_thps1) const {
        int sum = 0;
        for (const auto& [id, at] : levels_) {
            if (career_level(id) && (with_thps1 || !thps1(id))) {
                sum += cash(id, at);
            }
        }
        return sum;
    }
    // the second line under CAREER's list: "CASH $12,450 OF $89,400"
    [[nodiscard]] std::string cash_text(bool with_thps1, bool extended_font_characters = false) const {
        return "CASH " + dollars(cash_total(with_thps1)) + (extended_font_characters ? "/" : " OF ") + dollars(max_cash(with_thps1));
    }
    // the first open level of the list not yet complete (the cursor's start), else the list's first
    [[nodiscard]] int first_to_play(const std::vector<int>& list) const {
        for (int id : list) {
            if (open(id) && !complete(id)) {
                return id;
            }
        }
        return list.empty() ? -1 : list.front();
    }

    [[nodiscard]] const std::map<int, Level>& all() const { return levels_; }
    [[nodiscard]] bool empty() const { return levels_.empty(); }
    void set(int id, const Level& at) { levels_[id] = at; }

private:
    std::map<int, Level> levels_;
};

// every skater's progress, and the file
class Career {
public:
    // a skater's own progress, read only (PROGRESS's pages): null for one with none; never takes the v1 file's shared progress, as of() does
    [[nodiscard]] const Progress* find(int skater) const {
        const auto it = skaters_.find(skater);
        return it == skaters_.end() ? nullptr : &it->second;
    }
    // this skater's progress; a skater with none takes the v1 file's shared progress
    Progress& of(int skater) {
        auto it = skaters_.find(skater);
        if (it == skaters_.end()) {
            auto shared = skaters_.find(kShared);
            if (shared != skaters_.end() && skater != kShared) {
                Progress taken = shared->second;
                skaters_.erase(shared);
                return skaters_[skater] = taken;
            }
            return skaters_[skater];
        }
        return it->second;
    }
    void read(std::istream& in) {
        skaters_.clear();
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty() || line[0] == '#' || line.rfind("level\t", 0) == 0 || line.rfind("skater\t", 0) == 0) {
                continue;
            }
            std::vector<long long> f;
            std::size_t at = 0;
            bool bad = false;
            while (at <= line.size()) {
                const std::size_t tab = line.find('\t', at);
                const std::string field = line.substr(at, tab == std::string::npos ? std::string::npos : tab - at);
                if (field.empty() || field.find_first_not_of("0123456789") != std::string::npos || field.size() > 10) {
                    bad = true;
                    break;
                }
                f.push_back(std::stoll(field));
                if (tab == std::string::npos) {
                    break;
                }
                at = tab + 1;
            }
            if (bad || (f.size() != 4 && f.size() != 5)) {
                continue;   // a line that does not read is skipped, never the file
            }
            const int skater = f.size() == 5 ? static_cast<int>(f[0]) : kShared;
            const std::size_t k = f.size() - 4;
            if ((f.size() == 5 && f[0] > 63) || f[k] > 63 || f[k + 1] > 0xffff || f[k + 2] > 0xffffffffLL || f[k + 3] > 0xffffffffLL) {
                continue;
            }
            Level level;
            level.goals = static_cast<std::uint16_t>(f[k + 1]);
            level.cash[0] = static_cast<std::uint32_t>(f[k + 2]);
            level.cash[1] = static_cast<std::uint32_t>(f[k + 3]);
            skaters_[skater].set(static_cast<int>(f[k]), level);
        }
    }
    void write(std::ostream& out) const {
        out << kVersionLine << '\n' << kHeaderLine << '\n';
        for (const auto& [skater, progress] : skaters_) {
            for (const auto& [id, at] : progress.all()) {
                out << skater << '\t' << id << '\t' << at.goals << '\t' << at.cash[0] << '\t' << at.cash[1] << '\n';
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
    // written whole to a temporary beside it, then renamed over it: a run cut off leaves the old file or the new, never half of one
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

}  // namespace opentony::kitdll::arcade_career
