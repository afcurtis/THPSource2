// Arcade Mode's CAREER (plans ArcadeMode.md A11): the two chains of goal levels, the goals got on each (they stay got from run to run, as the career keeps them), which
// levels are open, and the line under the list. Progress is the career's, whatever the skater. Portable, no game memory: standalone_challenge.cpp seeds and reads the career record's goal and cash words, the front end
// asks for the list's greyed lines and the progress text. opentony_arcade_career_test drives it.
//
// The person's rules (2026-12-12): THPS2's chain is Hangar, School II, NY City, Venice Beach, Philadelphia; THPS1's Warehouse, School, Mall, Downtown, Downhill Jam,
// Streets; Hangar is open, THPS1's chain follows Philadelphia (2026-12-12); a level opens the next in its chain once half its goals are got (5 of THPS2's 10; 3 of THPS1's 5, whose sixth row, "100% Goals",
// is never given). Level ids are the score file's (THPS2 0..12, THPS1 14..22).
//
// The file (Saves\arcade_career.tsv, beside highscores.tsv): a version line, a header, then one line a level: id, the goal word, the two cash words (decimal). Read
// whole, written whole (a temporary file renamed over it). A line that does not read is skipped; an unknown id is kept as it is.
#pragma once

#include "../../launcher/scores.hpp"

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
#include <vector>

namespace opentony::kitdll::arcade_career {

constexpr std::array<int, 5> kThps2Chain = {0, 1, 3, 4, 6};
constexpr std::array<int, 6> kThps1Chain = {14, 15, 16, 18, 19, 21};
constexpr int kThps1First = 14;
constexpr const char* kVersionLine = "# THPSource2 arcade career v1";
constexpr const char* kHeaderLine = "level\tgoals\tcash0\tcash1";

[[nodiscard]] constexpr bool thps1(int id) { return id >= kThps1First && id < kThps1First + 9; }

// the goals that count, as bits of the career record's goal word: THPS2's ten (the tenth is "100% Goals and Cash"), THPS1's first five
[[nodiscard]] constexpr std::uint16_t countable(int id) { return thps1(id) ? 0x1f : 0x3ff; }
[[nodiscard]] constexpr int total(int id) { return thps1(id) ? 5 : 10; }
[[nodiscard]] constexpr int needed(int id) { return (total(id) + 1) / 2; }   // half, rounded up: 5 of 10, 3 of 5

[[nodiscard]] constexpr bool career_level(int id) {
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
    return false;
}

// the list CAREER shows: THPS2's chain, then THPS1's (with THPS1 off, the 32-bit build, THPS2's alone)
[[nodiscard]] inline std::vector<int> levels(bool with_thps1) {
    std::vector<int> out(kThps2Chain.begin(), kThps2Chain.end());
    if (with_thps1) {
        out.insert(out.end(), kThps1Chain.begin(), kThps1Chain.end());
    }
    return out;
}

// the level before this one: THPS1's chain follows THPS2's (THPS1's Warehouse opens with Philadelphia's half, the person 2026-12-12); -1 for Hangar or a level in no chain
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
    return -1;
}

// the level after this one (Philadelphia's is THPS1's Warehouse), -1 for Streets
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
    return -1;
}

struct Level {
    std::uint16_t goals = 0;
    std::uint32_t cash[2] = {0, 0};
};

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
    [[nodiscard]] std::string text(int id) const {
        if (!open(id)) {
            const int before = previous(id);
            return "LOCKED  GET " + std::to_string(needed(before)) + " GOALS ON " + upper(opentony::scores::level_name(before));
        }
        std::string out = "GOALS " + std::to_string(got(id)) + " OF " + std::to_string(total(id));
        if (complete(id)) {
            out += "  COMPLETE";
        } else if (const int after = next(id); after >= 0 && !open(after)) {
            out += "  GET " + std::to_string(needed(id)) + " FOR " + upper(opentony::scores::level_name(after));   // the cursor never rests on a locked line
        }
        return out;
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

    // ---- the file ----
    void read(std::istream& in) {
        levels_.clear();
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty() || line[0] == '#' || line.rfind("level\t", 0) == 0) {
                continue;
            }
            std::istringstream fields(line);
            long long id = -1, goals = -1, cash0 = -1, cash1 = -1;
            char tab1 = 0, tab2 = 0, tab3 = 0;
            fields >> id >> std::noskipws >> tab1 >> std::skipws >> goals >> std::noskipws >> tab2 >> std::skipws >> cash0 >> std::noskipws >> tab3 >> std::skipws >> cash1;
            if (!fields || tab1 != '\t' || tab2 != '\t' || tab3 != '\t' || id < 0 || id > 63 || goals < 0 || goals > 0xffff || cash0 < 0 || cash0 > 0xffffffffLL ||
                cash1 < 0 || cash1 > 0xffffffffLL) {
                continue;   // a line that does not read is skipped, never the file
            }
            Level& at = levels_[static_cast<int>(id)];
            at.goals = static_cast<std::uint16_t>(goals);
            at.cash[0] = static_cast<std::uint32_t>(cash0);
            at.cash[1] = static_cast<std::uint32_t>(cash1);
        }
    }
    void write(std::ostream& out) const {
        out << kVersionLine << '\n' << kHeaderLine << '\n';
        for (const auto& [id, at] : levels_) {
            out << id << '\t' << at.goals << '\t' << at.cash[0] << '\t' << at.cash[1] << '\n';
        }
    }
    bool load(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            levels_.clear();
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
    std::map<int, Level> levels_;
};

}  // namespace opentony::kitdll::arcade_career
