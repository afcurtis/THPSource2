// Arcade Mode's CAREER (plans ArcadeMode.md A11, ClassicCareer.md C3): each game's career in its own order, contests in place, the goals got on each level (they
// stay got from run to run, as the career keeps them), each contest's best medal, which levels are open, and the lines under the list. Progress is each skater's
// own (the person, 2026-12-12). Portable, no game memory: standalone_challenge.cpp seeds and reads the career record's goal and cash words, the front end asks for
// the list's greyed lines and the progress text. opentony_arcade_career_test drives it.
//
// The rule (ClassicCareer.md C1, the three games' own; the person, 2026-12-21: each game's unlocks): a level is open when every row of its game up to it is met.
// A row with no medals need needs the game's counter at its need, else that many of the game's contests with a medal. THPS2's counter is its cash (goals,
// pickups, purses), THPS1's its tapes (goals 0..4 of its goal levels: High, Pro, S-K-A-T-E, the five things, the hidden tape), THPS3's its goals got on its goal
// levels. Each game starts open on its first level; no game opens another. Level ids are the score file's (THPS2 0..12, THPS1 14..22, THPS3 23..31).
//
// A contest's medal is kept in its line's goal word as retail's record keeps it (0x400 gold, 0x800 silver, 0x1000 bronze); the best is the lowest bit set. Its
// purse is paid by steps (retail comp_win_lose_display): a medal pays its own step and every lower one, so a skater's purse is a sum by the best medal.
//
// THPS3 (plans THPS3goals.md G4) is in the career only with the player's import: set_thps3 gives what its goal levels' goals pay (goals.bin; its stat points
// and decks pay nothing), its rows' needs and its contests' purse steps, read by the host; without it its levels are no career levels, but their progress stays in the file.
//
// The file (Saves\arcade_career.tsv, beside highscores.tsv): a version line, a header, then one line a skater's level: skater (the Select Player row), id, the goal
// word, the two cash words (decimal). Read whole, written whole (a temporary file renamed over it). A line that does not read is skipped; an unknown id is kept as it is.
// "# cheats checked" says no goal in it was got with a cheat on: a run keeps nothing from the moment one is on, and the goals an older build kept are taken out once, by
// stats.tsv (stats::drop_cheat_goals), and can be got again. "# opened" lines (skater, id, goals) are those, for the levels they opened stay open. An older build skips both.
// A v1 file's lines (no skater) are the shared progress of 2026-12-12: the first skater who has none takes them.
#pragma once

#include "../../launcher/scores.hpp"
#include "../../launcher/spare_copy.hpp"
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

// the goal levels (the cash table, SPEED RUN's pages, PROGRESS's goal totals)
constexpr std::array<int, 5> kThps2Chain = {0, 1, 3, 4, 6};
constexpr std::array<int, 6> kThps1Chain = {14, 15, 16, 18, 19, 21};
constexpr std::array<int, 5> kThps3Chain = {23, 24, 26, 27, 29};   // Foundry, Los Angeles, Suburbia, Airport, Canada
// each game's career order, contests in place (C3): Hangar .. The Bullring; Warehouse .. Roswell; Foundry .. Tokyo (THPS3's Downhill: never, 50,000,000 goals)
constexpr std::array<int, 8> kThps2Order = {0, 1, 2, 3, 4, 5, 6, 7};
constexpr std::array<int, 9> kThps1Order = {14, 15, 16, 17, 18, 19, 20, 21, 22};
constexpr std::array<int, 8> kThps3Order = {23, 24, 25, 26, 27, 28, 29, 30};
constexpr int kThps1First = 14;
constexpr int kThps3First = 23;
constexpr const char* kVersionLine = "# THPSource2 arcade career v2";
constexpr const char* kHeaderLine = "skater\tlevel\tgoals\tcash0\tcash1";
constexpr const char* kCheckedLine = "# cheats checked";
constexpr const char* kOpenedWord = "# opened\t";
constexpr int kShared = -1;   // a v1 line's owner: no skater yet

enum Medal : int { kNone, kBronze, kSilver, kGold };
constexpr std::uint16_t kGoldBit = 0x400;
constexpr std::uint16_t kSilverBit = 0x800;
constexpr std::uint16_t kBronzeBit = 0x1000;

[[nodiscard]] constexpr bool thps1(int id) { return id >= kThps1First && id < kThps1First + 9; }
[[nodiscard]] constexpr bool thps3(int id) { return id >= kThps3First && id < kThps3First + 9; }
[[nodiscard]] constexpr int game_of(int id) { return thps1(id) ? 1 : thps3(id) ? 3 : 2; }
// the nine contests: Marseille, Skatestreet, The Bullring; Skatepark Chicago, Burnside, Roswell; Rio, Skater Island, Tokyo
[[nodiscard]] constexpr bool contest(int id) {
    return id == 2 || id == 5 || id == 7 || id == 17 || id == 20 || id == 22 || id == 25 || id == 28 || id == 30;
}

// the goals that count, as bits of the career record's goal word: THPS2's ten (the tenth is "100% Goals and Cash"), THPS1's six (the sixth "100% Goals"); a contest none
[[nodiscard]] constexpr std::uint16_t countable(int id) { return contest(id) ? 0 : thps1(id) ? 0x3f : 0x3ff; }
[[nodiscard]] constexpr int total(int id) { return contest(id) ? 0 : thps1(id) ? 6 : 10; }

// a row's need: `medals` 0: the game's counter at `counter`, else that many of its contests with a medal (THPS2 cash in dollars, THPS1 tapes, THPS3 goals)
struct Need {
    int counter = 0;
    int medals = 0;
};
// THPS2's from the exe's level table (+0x7c / +0x80), THPS1's from PARTYMOD's rows (CashToUnlock is a tape count; ClassicCareer.md C1)
constexpr std::array<Need, 8> kThps2Needs = {{{0, 0}, {1000, 0}, {3000, 0}, {0, 1}, {15000, 0}, {25000, 0}, {0, 2}, {60000, 0}}};
constexpr std::array<Need, 9> kThps1Needs = {{{0, 0}, {2, 0}, {5, 0}, {8, 0}, {0, 1}, {13, 0}, {18, 0}, {0, 2}, {26, 0}}};
// a contest's purse steps (row +0x5c gold, +0x60 silver, +0x64 bronze); THPS1's contests pay none
struct Purse {
    int gold = 0;
    int silver = 0;
    int bronze = 0;
};
[[nodiscard]] constexpr Purse thps2_purse(int id) {
    return id == 2 ? Purse{2750, 2250, 2000} : id == 5 ? Purse{7000, 6500, 5500} : id == 7 ? Purse{30000, 20000, 12500} : Purse{};
}

// THPS3's part, from the player's import (empty: no import, or one without goals or the contests' judges); set once as Arcade starts
struct Thps3 {
    std::vector<LevelCash> cash;      // its goal levels, kThps3Chain's order
    std::array<Need, 8> needs{};      // kThps3Order's rows (goals.bin's goals and medals to open)
    std::array<Purse, 3> purses{};    // Rio, Skater Island, Tokyo
};
[[nodiscard]] inline Thps3& thps3_data() {
    static Thps3 data;
    return data;
}
[[nodiscard]] inline bool thps3_in() { return !thps3_data().cash.empty(); }
// taken only with every goal level of the chain, else none
inline bool set_thps3(Thps3 data) {
    bool whole = data.cash.size() == kThps3Chain.size();
    for (std::size_t k = 0; whole && k < data.cash.size(); ++k) {
        whole = data.cash[k].id == kThps3Chain[k];
    }
    thps3_data() = whole ? std::move(data) : Thps3{};
    return whole;
}

// a game's career order (THPS3's only when it is in)
[[nodiscard]] inline std::vector<int> order(int game) {
    if (game == 1) {
        return {kThps1Order.begin(), kThps1Order.end()};
    }
    if (game == 3) {
        return thps3_in() ? std::vector<int>(kThps3Order.begin(), kThps3Order.end()) : std::vector<int>{};
    }
    return {kThps2Order.begin(), kThps2Order.end()};
}

[[nodiscard]] inline bool career_level(int id) {
    for (const int level : order(game_of(id))) {
        if (level == id) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] inline Need need(int id) {
    if (thps1(id) && id - kThps1First < static_cast<int>(kThps1Needs.size())) {
        return kThps1Needs[static_cast<std::size_t>(id - kThps1First)];
    }
    if (thps3(id) && id - kThps3First < static_cast<int>(kThps3Order.size())) {
        return thps3_data().needs[static_cast<std::size_t>(id - kThps3First)];
    }
    return id >= 0 && id < static_cast<int>(kThps2Needs.size()) ? kThps2Needs[static_cast<std::size_t>(id)] : Need{};
}

[[nodiscard]] inline Purse purse(int id) {
    if (id == 25 || id == 28 || id == 30) {
        return thps3_data().purses[static_cast<std::size_t>((id - 25) / 3)];
    }
    return thps2_purse(id);
}
// what a contest has paid a skater whose best is `medal`: its step and every lower one
[[nodiscard]] inline int purse_paid(int id, int medal) {
    const Purse p = purse(id);
    return (medal >= kGold ? p.gold : 0) + (medal >= kSilver ? p.silver : 0) + (medal >= kBronze ? p.bronze : 0);
}

// CAREER's goal levels: THPS2's chain, then THPS1's (with THPS1 off, the 32-bit build, THPS2's alone), then THPS3's when it is in (PROGRESS's goal totals)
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

// the contests CAREER has: THPS2's three, THPS1's (with_thps1), THPS3's when it is in (PROGRESS's medals)
[[nodiscard]] inline std::vector<int> contests(bool with_thps1) {
    std::vector<int> out;
    for (const int game : {2, 1, 3}) {
        for (const int id : order(game)) {
            if (contest(id) && (game != 1 || with_thps1)) {
                out.push_back(id);
            }
        }
    }
    return out;
}

// the level before / after this one in its game's order; -1 at either end or for a level in no order
[[nodiscard]] inline int previous(int id) {
    const std::vector<int> list = order(game_of(id));
    for (std::size_t k = 1; k < list.size(); ++k) {
        if (list[k] == id) {
            return list[k - 1];
        }
    }
    return -1;
}
[[nodiscard]] inline int next(int id) {
    const std::vector<int> list = order(game_of(id));
    for (std::size_t k = 0; k + 1 < list.size(); ++k) {
        if (list[k] == id) {
            return list[k + 1];
        }
    }
    return -1;
}

struct Level {
    std::uint16_t goals = 0;
    std::uint32_t cash[2] = {0, 0};
    std::uint16_t opened = 0;   // goals taken out for a cheat: not got, and counted only for the levels they had opened (Progress::counter)
};

// a contest's best medal in its goal word
[[nodiscard]] constexpr int medal_of_word(std::uint16_t goals) {
    return (goals & kGoldBit) != 0 ? kGold : (goals & kSilverBit) != 0 ? kSilver : (goals & kBronzeBit) != 0 ? kBronze : kNone;
}
[[nodiscard]] constexpr std::uint16_t medal_bit(int medal) {
    return medal == kGold ? kGoldBit : medal == kSilver ? kSilverBit : medal == kBronze ? kBronzeBit : 0;
}
// the medal of a competition's place (score_recorder.hpp medal_of_place's names): anything else none
[[nodiscard]] inline int medal_of(const std::string& name) { return name == "gold" ? kGold : name == "silver" ? kSilver : name == "bronze" ? kBronze : kNone; }
[[nodiscard]] constexpr const char* medal_word(int medal) { return medal == kGold ? "GOLD" : medal == kSilver ? "SILVER" : medal == kBronze ? "BRONZE" : ""; }

// what a level's goals and cash pickups pay (arcade_career_cash_generated.hpp; THPS3's: the import); null for a contest or a level outside the career
[[nodiscard]] inline const LevelCash* level_cash(int id) {
    for (const LevelCash& at : kLevelCash) {
        if (at.id == id) {
            return &at;
        }
    }
    for (const LevelCash& at : thps3_data().cash) {
        if (at.id == id) {
            return &at;
        }
    }
    return nullptr;
}

// the cash a level's got goals and pickups paid, or a contest's purse
[[nodiscard]] inline int cash(int id, const Level& at) {
    if (contest(id)) {
        return purse_paid(id, medal_of_word(at.goals));
    }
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

// a level's whole cash: every goal and pickup, or a contest's gold purse
[[nodiscard]] inline int level_max(int id) {
    if (contest(id)) {
        return purse_paid(id, kGold);
    }
    const LevelCash* at = level_cash(id);
    int sum = 0;
    for (int k = 0; at != nullptr && k < 10; ++k) {
        sum += at->goals[static_cast<std::size_t>(k)];
    }
    for (int k = 0; at != nullptr && k < at->pickup_count; ++k) {
        sum += at->pickups[static_cast<std::size_t>(k)];
    }
    return sum;
}

// one game's whole cash
[[nodiscard]] inline int game_max_cash(int game) {
    int sum = 0;
    for (const int id : order(game)) {
        sum += level_max(id);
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

// "3/10", or "3 OF 10" without the extended font's slash
[[nodiscard]] inline std::string count_text(int got, int of, bool extended_font_characters) {
    return std::to_string(got) + (extended_font_characters ? "/" : " OF ") + std::to_string(of);
}
// a game's totals under CAREER's list, the same in every game: "TOTAL  GOALS 12/50  GOLD 1/3"
[[nodiscard]] inline std::string totals_line(int goals, int goals_of, int gold, int gold_of, bool extended_font_characters) {
    return "TOTAL  GOALS " + count_text(goals, goals_of, extended_font_characters) + "  GOLD " + count_text(gold, gold_of, extended_font_characters);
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
    [[nodiscard]] int medal(int id) const { return contest(id) ? medal_of_word(level(id).goals) : kNone; }
    // a goal level with every goal, a contest with gold
    [[nodiscard]] bool complete(int id) const { return contest(id) ? medal(id) >= kGold : got(id) >= total(id); }
    // the game's counter, for what is open: THPS2 its cash, THPS1 its tapes, THPS3 its goals
    [[nodiscard]] int counter(int game) const {
        int sum = 0;
        for (const int id : order(game)) {
            Level at = level(id);
            at.goals = static_cast<std::uint16_t>(at.goals | at.opened);
            sum += game == 2 ? cash(id, at) : contest(id) ? 0 : popcount16(static_cast<std::uint16_t>(at.goals & (game == 1 ? 0x1f : 0x3ff)));
        }
        return sum;
    }
    [[nodiscard]] int medals(int game) const {
        int n = 0;
        for (const int id : order(game)) {
            n += medal(id) >= kBronze ? 1 : 0;
        }
        return n;
    }
    [[nodiscard]] bool meets(int id) const {
        const Need n = need(id);
        return n.medals == 0 ? counter(game_of(id)) >= n.counter : medals(game_of(id)) >= n.medals;
    }
    // open: every row of its game up to it met
    [[nodiscard]] bool open(int id) const {
        if (!career_level(id)) {
            return false;
        }
        for (const int row : order(game_of(id))) {
            if (!meets(row)) {
                return false;
            }
            if (row == id) {
                return true;
            }
        }
        return false;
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
    // goals got only with a cheat on: to be got again
    void take_out(int id, std::uint16_t goals) {
        Level& at = levels_[id];
        at.opened = static_cast<std::uint16_t>(at.opened | (at.goals & goals));
        at.goals = static_cast<std::uint16_t>(at.goals & ~goals);
    }
    // another file's or session's progress of the same skater
    void join(const Progress& other) {
        for (const auto& [id, at] : other.levels_) {
            merge(id, at.goals, at.cash[0], at.cash[1]);
            levels_[id].opened = static_cast<std::uint16_t>(levels_[id].opened | at.opened);
        }
    }
    // a contest ended with this medal: kept when better (its bit merged); returns the purse it adds (0: no better medal)
    int award(int id, int got_medal) {
        const int before = medal(id);
        if (!contest(id) || got_medal <= before) {
            return 0;
        }
        merge(id, medal_bit(got_medal), 0, 0);
        return purse_paid(id, got_medal) - purse_paid(id, before);
    }
    // a need in words: "$3,000", "8 GOALS", "A MEDAL", "2 MEDALS"
    [[nodiscard]] static std::string need_text(int id) {
        const Need n = need(id);
        if (n.medals > 0) {
            return n.medals == 1 ? std::string("A MEDAL") : std::to_string(n.medals) + " MEDALS";
        }
        return game_of(id) == 2 ? dollars(n.counter) : std::to_string(n.counter) + " GOALS";
    }
    // what opens `after` (locked, its rows before it met): "MEDAL OPENS NY CITY", "NEED $15,000 FOR VENICE BEACH"
    [[nodiscard]] std::string opens_text(int after) const {
        const Need n = need(after);
        const std::string name = upper(opentony::scores::level_name(after));
        if (n.medals > 0) {
            const int short_by = n.medals - medals(game_of(after));
            return (short_by <= 1 ? std::string("MEDAL OPENS ") : std::to_string(short_by) + " MEDALS OPEN ") + name;
        }
        return "NEED " + need_text(after) + " FOR " + name;
    }
    // the game's next locked level, its first row not met; -1 when all are open
    [[nodiscard]] int next_locked(int game) const {
        for (const int row : order(game)) {
            if (!meets(row)) {
                return row;
            }
        }
        return -1;
    }
    // "NEXT: MARSEILLE, $3,000", "NEXT: NY CITY, A MEDAL"; medals are what is still to get, cash and goals the total the game asks for (its counter is in total_text)
    [[nodiscard]] std::string next_text(int row) const {
        const Need n = need(row);
        const int had = medals(game_of(row)), more = n.medals - had;
        return "NEXT: " + upper(opentony::scores::level_name(row)) + ", " +
               (n.medals == 0 || had == 0 ? need_text(row) : std::to_string(more) + (more == 1 ? " MORE MEDAL" : " MORE MEDALS"));
    }
    // CAREER's line for the highlighted level, the same in every game (THPS4's: arcade_career4.hpp): this level, then what opens the game's next one:
    // "GOALS 3/10   NEXT: MARSEILLE, $3,000", "SILVER   NEXT: ...", "COMPLETE", "LOCKED   NEEDS $1,000"
    [[nodiscard]] std::string text(int id, bool extended_font_characters = false) const {
        const int locked = next_locked(game_of(id));
        if (!open(id)) {   // (the cursor never rests on one: the open rows say what opens it)
            return !career_level(id) ? std::string("LOCKED") : "LOCKED   " + (meets(id) ? next_text(locked) : "NEEDS " + need_text(id));
        }
        const std::string at = contest(id)    ? (medal(id) >= kBronze ? medal_word(medal(id)) : "NO MEDAL")
                               : complete(id) ? "COMPLETE"
                                              : "GOALS " + count_text(got(id), total(id), extended_font_characters);
        return at + (locked >= 0 ? "   " + next_text(locked) : "");
    }
    // the cash this skater's goals, pickups and purses paid in one game
    [[nodiscard]] int game_cash(int game) const {
        int sum = 0;
        for (const int id : order(game)) {
            sum += cash(id, level(id));
        }
        return sum;
    }
    // CAREER's second line, the page's game: "TOTAL  GOALS 12/50  GOLD 1/3", THPS2 its cash after it (THPS1's 36 goals: its levels open by its 30 tapes, counter())
    [[nodiscard]] std::string total_text(int game, bool extended_font_characters = false) const {
        int goals = 0, goals_of = 0, gold = 0, gold_of = 0;
        for (const int id : order(game)) {
            goals += got(id);
            goals_of += total(id);
            gold += medal(id) == kGold ? 1 : 0;
            gold_of += contest(id) ? 1 : 0;
        }
        return totals_line(goals, goals_of, gold, gold_of, extended_font_characters) + (game == 2 ? "   " + dollars(game_cash(2)) : "");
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
    // this skater's own, made when there is none; never the v1 file's (stats::join_careers)
    Progress& own(int skater) { return skaters_[skater]; }
    // no goal of it was got with a cheat on (kCheckedLine)
    [[nodiscard]] bool checked() const { return checked_; }
    void set_checked() { checked_ = true; }
    [[nodiscard]] const std::map<int, Progress>& all() const { return skaters_; }
    void join(const Career& other) {
        for (const auto& [skater, progress] : other.skaters_) {
            skaters_[skater].join(progress);
        }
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
        checked_ = false;
        std::vector<std::array<int, 3>> opened;
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            checked_ = checked_ || line == kCheckedLine;
            if (std::array<int, 3> at{}; line.rfind(kOpenedWord, 0) == 0 && std::sscanf(line.c_str() + std::string(kOpenedWord).size(), "%d\t%d\t%d", &at[0], &at[1], &at[2]) == 3 &&
                                         at[0] >= 0 && at[0] <= 63 && at[1] >= 0 && at[1] <= 63 && at[2] >= 0 && at[2] <= 0x3ff) {
                opened.push_back(at);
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
        for (const auto& [skater, id, goals] : opened) {
            Level level = skaters_[skater].level(id);
            level.opened = static_cast<std::uint16_t>(goals);
            skaters_[skater].set(id, level);
        }
    }
    void write(std::ostream& out) const {
        out << kVersionLine << '\n';
        if (checked_) {
            out << kCheckedLine << '\n';
        }
        for (const auto& [skater, progress] : skaters_) {
            for (const auto& [id, at] : progress.all()) {
                if (at.opened != 0) {
                    out << kOpenedWord << skater << '\t' << id << '\t' << at.opened << '\n';
                }
            }
        }
        out << kHeaderLine << '\n';
        for (const auto& [skater, progress] : skaters_) {
            for (const auto& [id, at] : progress.all()) {
                out << skater << '\t' << id << '\t' << at.goals << '\t' << at.cash[0] << '\t' << at.cash[1] << '\n';
            }
        }
    }
    // false: there is a file and it cannot be read (it must not be written over)
    bool load(const std::filesystem::path& path) {
        skaters_.clear();
        const opentony::spare::File file = opentony::spare::load(path, opentony::spare::good_career);   // (a damaged one is replaced from its spare copy)
        std::istringstream in(file.text);
        read(in);
        return file.state != opentony::spare::State::Unreadable;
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
            out.flush();   // (a full disk shows here, not before)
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
    bool checked_ = false;
};

}  // namespace opentony::kitdll::arcade_career
