// The score file (docs/LAUNCHER.md, "Scores"): every finished career level run, single session, Goals Speed Run and Competition Session, one line a run, written
// by the game the moment the run ends (src/hooks/kits/standalone_scores.cpp) and read by the launcher's High Scores page. Shared by THPSource2.exe (64-bit) and the
// game's DLL (32-bit or 64-bit): the standard library only, no SDL, no Windows calls.
//
// <install>\Saves\highscores.tsv, UTF-8, tab separated:
//
//   # THPSource2 scores v1
//   date	mode	level	level_name	skater	skater_name	initials	score	time_ms	judged	medal	tricks	splits
//   2026-11-15 21:04:33	single	12	Warehouse	0	Tony Hawk	AFC	48210
//   2026-11-20 18:02:10	speedrun	0	Hangar	0	Tony Hawk	AFC	912400	245320
//   2026-11-20 18:20:41	competition	3	New York City	0	Tony Hawk	AFC	151230		1786	gold
//   2026-12-01 20:11:05	combo	12	Warehouse	0	Tony Hawk	AFC	24560				7
//
// The second line names the columns, and a reader takes them by name, so a later version can add columns (a reader ignores the ones it does not know) or move
// them. Lines starting with '#' are comments. A line that cannot be read is skipped and counted, never fatal: the file is the player's, plain text they may edit.
// The game only ever appends to it; a file whose column line predates the last four columns gets the new column line again before the first run that has them.
//
// The modes: career and single are a run's trick score. speedrun is a Goals Speed Run of every goal but the level's 100% one, speedrun_cash one of all ten (every
// cash icon too; a board of its own): `time_ms` the game time from the run's start to its last goal (the pause and the menus not counted), `score` the trick score
// at that moment (shown, never ranked). competition is a Competition Session's three heats: `judged` the judges' total
// in tenths (the two best heats, as the standings add them), `medal` gold, silver, bronze or none, `score` the trick score of the better of the two heats that count
// (shown on the competition board; a one-minute heat does not rank with the career and single runs). combo is the biggest combo of one visit to a level (any
// mode, free skate too; written when the visit ends, src/hooks/kits/stats_collector.hpp): `score` its points, `tricks` how many tricks it had.
// gaps (plans gapattack.md) is a Gap Attack: `score` the points of the different gaps landed in the two minutes, each gap's own once, `tricks` how many gaps that
// was, `time_ms` the run's time when the last new one landed (ranked by the points, then the count, then the sooner last gap). Never on the score board.
// splits (speed runs, ArcadeMode.md A7): each goal's run time as it was got, in the order got, "goal:ms;goal:ms" with goal the level's goal number 0..9. Empty
// or missing on older lines; a reader without the column ignores it, a bad entry in it is dropped, never the line.
// set (plans thps1.md T3, v2): "thps1" for a run on one of THPS1's nine levels, `level` then its row 0..8 in THPS1's order (Warehouse .. Roswell); empty or
// missing is THPS2. Only THPS1 lines write it (padded with empty columns). In memory a THPS1 run's level is 14 + its row (kThps1First), so every board, list and
// lookup by level number keeps one number a level. THPS2 lines on Downhill Jam (10), Skatepark Chicago (11) and Warehouse (12), career runs too, read as the THPS1
// levels (the same files and scoring; THPS2 only carried them in its tables, the person 2026-12-13: always THPS1's, as_thps1).
// rules (plans PSXAssets.md A7): the moves the run was played with where they are not THPS2's: "thps1", "thps3" or "thps4" (runtime/moves_presets.hpp);
// empty or missing is THPS2's, which every run before the column was. Only such a run's line writes it (padded with empty columns). Each is a board of its own.
// stats: "zero" for a run ridden with every stat at 0 and no deck bonus (the trophies ask for it: stats.hpp kZeroStatsKey); only such a run's line writes it.
// "thps3" and "thps4" (plans THPS3+4.md L5b): the same for the imported THPS3 and THPS4 levels, rows 0..8 and 0..7, in memory 23 + row and 32 + row.
#pragma once

#include "../runtime/new_skaters.hpp"   // the THPS3 and THPS4 discs' skaters, numbers 20 on

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace opentony::scores {

inline constexpr const char* kMagic = "# THPSource2 scores v2";
inline constexpr const char* kFileName = "highscores.tsv";
inline constexpr std::array<const char*, 16> kColumns = {"date",  "mode",    "level",  "level_name", "skater", "skater_name", "initials",
                                                         "score", "time_ms", "judged", "medal",      "tricks", "splits",      "set",        "rules",
                                                         "stats"};
inline constexpr std::size_t kSetColumn = 13;
inline constexpr std::size_t kRulesColumn = 14;
inline constexpr std::size_t kStatsColumn = 15;
inline constexpr std::size_t kFirstSessionColumn = 8;   // time_ms: the columns from here on came with the speed run and the competition (tricks with the combo)
inline constexpr int kLevelCount = 14;      // the game's 14 score tables: levels 0..12 and 13 for every park editor level
inline constexpr int kCustomParkLevel = 13;

// The level and skater names the file carries, so it reads on its own. The launcher's own lists (core/settings.cpp kLevelNames, kSkaterNames: a test keeps
// them equal) plus "Custom park" for table 13.
inline constexpr std::array<const char*, kLevelCount> kLevelNames = {"The Hangar", "School II", "Marseille", "NY City", "Venice Beach", "Skatestreet",
                                                                     "Philadelphia", "The Bullring", "Chopper Drop", "Skatepark Heaven", "Downhill Jam",
                                                                     "Skatepark Chicago", "Warehouse", "Custom park"};
inline constexpr std::array<const char*, 20> kSkaterNames = {"Tony Hawk", "Bob Burnquist", "Steve Caballero", "Kareem Campbell", "Rune Glifberg", "Eric Koston",
                                                             "Bucky Lasek", "Rodney Mullen", "Chad Muska", "Andrew Reynolds", "Geoff Rowley", "Elissa Steamer",
                                                             "Jamie Thomas", "Custom Skater A", "Custom Skater B", "Custom Skater C", "Custom Skater D",
                                                             "Officer Dick", "Private Carrera", "Spider-Man"};

// THPS1's nine levels (plans thps1.md), board levels kThps1First.. in THPS1's career order (the rows the THPS1 set plays them on)
inline constexpr int kThps1First = kLevelCount;
inline constexpr int kThps1Count = 9;
// THPS3's nine and THPS4's eight (plans THPS3+4.md L5b: the PSX discs' levels the player imported), board levels kThps3First.. and kThps4First.. in the
// rows of their sets (runtime/level_set.cpp kThps3Levels, kThps4Levels: the same names), the ids Split Screen and Arcade's lists use
inline constexpr int kThps3First = kThps1First + kThps1Count;
inline constexpr int kThps3Count = 9;
inline constexpr int kThps4First = kThps3First + kThps3Count;
inline constexpr int kThps4Count = 8;
inline constexpr int kBoardLevelCount = kThps4First + kThps4Count;   // every level a run can be on: THPS2's 0..12, the park 13, THPS1's 14..22, THPS3's 23..31, THPS4's 32..39
inline constexpr std::array<const char*, kThps1Count> kThps1Names = {"Warehouse", "School",  "Mall",    "Skatepark Chicago", "Downtown",
                                                                     "Downhill Jam", "Burnside", "Streets", "Roswell"};
inline constexpr std::array<const char*, kThps3Count> kThps3Names = {"Foundry", "Los Angeles", "Rio", "Suburbia", "Airport", "Skater Island", "Canada", "Tokyo", "Downhill"};
inline constexpr std::array<const char*, kThps4Count> kThps4Names = {"College", "San Francisco", "Alcatraz", "The Sewers", "Shipyard", "Kona", "London",
                                                                     "Little Big World"};
// The game's 50 pre-made parks in Arcade's PARKS page (2026-12-21 to 2026-12-24, removed): a file from those days may hold their runs (set
// word "park", the level its index). They stay in the file; the launcher shows none of them, as it shows no custom park (load_scores)
inline constexpr int kParkFirst = 64;
inline constexpr int kParkCount = 50;
inline constexpr bool is_park(int level) { return level >= kParkFirst && level < kParkFirst + kParkCount; }
inline constexpr bool is_thps1(int level) { return level >= kThps1First && level < kThps1First + kThps1Count; }
inline constexpr bool is_thps3(int level) { return level >= kThps3First && level < kThps3First + kThps3Count; }
inline constexpr bool is_thps4(int level) { return level >= kThps4First && level < kThps4First + kThps4Count; }
inline constexpr int thps1_level(int row) { return kThps1First + row; }
// a level of another game than THPS2: its set (runtime/level_set.hpp: 1 THPS1, 2 THPS3, 3 THPS4), else 0
inline constexpr int level_set_of(int level) { return is_thps1(level) ? 1 : is_thps3(level) ? 2 : is_thps4(level) ? 3 : 0; }
inline constexpr int set_first(int set) { return set == 1 ? kThps1First : set == 2 ? kThps3First : set == 3 ? kThps4First : 0; }
inline constexpr int set_count(int set) { return set == 1 ? kThps1Count : set == 2 ? kThps3Count : set == 3 ? kThps4Count : 0; }
// the level in play as the files know it: a row of the set in (level_set) is that set's id; THPS2's rows and the park as they are
inline constexpr int set_level(int set, int row) { return row >= 0 && row < set_count(set) ? set_first(set) + row : row; }
// the set column's word of a level ("thps1", "thps3", "thps4"), empty for THPS2's
inline const char* set_word(int level) {
    static constexpr const char* kWords[] = {"", "thps1", "thps3", "thps4"};
    return kWords[level_set_of(level)];
}
inline constexpr const char* game_name(int level) {
    return level_set_of(level) == 1 ? "THPS1" : level_set_of(level) == 2 ? "THPS3" : level_set_of(level) == 3 ? "THPS4" : "THPS2";
}
// THPS2's rows 10..12 (Downhill Jam, Skatepark Chicago, Warehouse) are THPS1's levels, never THPS2's own: a run or visit on one counts as THPS1's (rows 5, 3, 0)
inline constexpr bool thps2_copy(int level) { return level >= 10 && level <= 12; }
inline constexpr int as_thps1(int level) { return level == 10 ? thps1_level(5) : level == 11 ? thps1_level(3) : level == 12 ? thps1_level(0) : level; }

inline const char* level_name(int level) {
    if (is_thps1(level)) {
        return kThps1Names[static_cast<std::size_t>(level - kThps1First)];
    }
    if (is_thps3(level)) {
        return kThps3Names[static_cast<std::size_t>(level - kThps3First)];
    }
    if (is_thps4(level)) {
        return kThps4Names[static_cast<std::size_t>(level - kThps4First)];
    }
    if (is_park(level)) {
        return "Pre-made park";
    }
    return level >= 0 && level < kLevelCount ? kLevelNames[static_cast<std::size_t>(level)] : "Unknown level";
}
// the level's name with its game ("Warehouse (THPS1)", "NY City (THPS2)"): lists that hold both sets. A custom park belongs to neither game and an
// unknown level has none: no suffix
inline std::string level_label(int level) {
    if (level_set_of(level) != 0) {
        return std::string(level_name(level)) + " (" + game_name(level) + ")";
    }
    return level >= 0 && level < kCustomParkLevel ? std::string(level_name(level)) + " (THPS2)" : std::string(level_name(level));
}
// a name a file carries, under the launcher's current name: files written before Skate Street and Skate Park were renamed Skatestreet and Skatepark Chicago, and
// before Hangar and New York City took the game's own The Hangar and NY City (2026-12-05)
inline std::string current_level_name(std::string_view stored) {
    if (stored == "Hangar") return "The Hangar";
    if (stored == "New York City") return "NY City";
    if (stored == "Skate Street") return "Skatestreet";
    if (stored == "Skate Park" || stored == "Vans Skatepark" || stored == "Chicago Skate Park") return "Skatepark Chicago";   // (2026-12-13, the person's name for it everywhere)
    return std::string(stored);
}
// a skater's name a file carries, under the launcher's current name: files written before the created skaters were named A, B, C (and D) as the game's create screens
// letter them
inline std::string current_skater_name(std::string_view stored) {
    if (stored.size() == 15 && stored.substr(0, 14) == "Custom Skater " && stored[14] >= '1' && stored[14] <= '4') {
        return std::string("Custom Skater ") + static_cast<char>('A' + (stored[14] - '1'));
    }
    return std::string(stored);
}
inline const char* skater_name(int skater) {
    return skater >= 0 && skater < static_cast<int>(kSkaterNames.size()) ? kSkaterNames[static_cast<std::size_t>(skater)] : opentony::runtime::new_skaters::name(skater);
}

enum class Mode { Career, Single, SpeedRun, SpeedRunCash, Competition, Combo, GapAttack };
inline const char* mode_text(Mode mode) {
    switch (mode) {
    case Mode::Career: return "career";
    case Mode::SpeedRun: return "speedrun";
    case Mode::SpeedRunCash: return "speedrun_cash";
    case Mode::Competition: return "competition";
    case Mode::Combo: return "combo";
    case Mode::GapAttack: return "gaps";
    default: return "single";
    }
}
inline bool is_speed_run(Mode mode) { return mode == Mode::SpeedRun || mode == Mode::SpeedRunCash; }
// a line with the columns after `score`: every mode but the career and single runs
inline bool has_session_columns(Mode mode) { return is_speed_run(mode) || mode == Mode::Competition || mode == Mode::Combo || mode == Mode::GapAttack; }

struct Split {
    int goal = 0;              // the level's goal number, 0..9
    std::int64_t ms = 0;       // the run's time when it was got
};

struct Record {
    std::string date;          // local date and time, "2026-11-15 21:04:33"
    Mode mode = Mode::Single;
    int level = 0;             // 0..12, 13 a park editor level, 14..22 THPS1's levels (kThps1First), 23..31 THPS3's, 32..39 THPS4's
    std::string level_name;
    int skater = -1;           // the game's character number (the score table's byte 3), -1 unknown
    std::string skater_name;
    std::string initials;      // three letters, spaces kept
    std::int64_t score = 0;
    std::int64_t time_ms = -1; // a speed run's time, a Gap Attack's at its last new gap; -1 none
    int judged = -1;           // a competition's judged total in tenths; -1 none
    std::string medal;         // a competition's medal: gold, silver, bronze, none
    int tricks = -1;           // a combo's tricks, a Gap Attack's gaps; -1 none
    std::vector<Split> splits; // a speed run's goals in the order got; empty none
    std::size_t order = 0;     // the line's place among the file's runs (0 first): the reader's, not written. Ties go to the earlier run
    std::string rules;         // whose moves (the rules column): empty THPS2's
    bool zero_stats = false;   // every stat at 0 and no deck bonus (the stats column)
    bool house = false;        // a placeholder row the game's Arcade boards add (arcade_results.hpp house_rows): never in the file, never the player's
};

// A run that ranks on the score board: career runs and single sessions. A speed run's score is the trick score of an open-ended run and a competition's that of a
// one-minute heat: each has its own board (by time, by the judges' total)
inline bool on_score_board(const Record& r) { return r.mode == Mode::Career || r.mode == Mode::Single; }

// The moves a run on `level` is played with (the rules column), told by the game's host (standalone_moves.cpp); none: THPS2's
inline std::string (*rules_in_play)(int level) = nullptr;
// Whether the visit in play, or the one just over, was ridden with zero stats all through (standalone_stats.cpp); none: no
inline bool (*zero_stats_in_play)() = nullptr;

// A record for a run that ended now, its names filled in from the lists above
inline Record make_record(Mode mode, int level, int skater, std::string_view initials, std::int64_t score, std::time_t when) {
    Record r;
    char text[32] = {};
    if (const std::tm* local = std::localtime(&when); local != nullptr) {
        std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", local);
    }
    r.date = text;
    r.mode = mode;
    r.level = as_thps1(level);   // written as THPS1's level, as a reader takes it
    r.level_name = level_name(r.level);
    r.skater = skater;
    r.skater_name = skater_name(skater);
    r.initials = std::string(initials);
    r.score = score;
    r.rules = rules_in_play != nullptr ? rules_in_play(r.level) : std::string();
    r.zero_stats = zero_stats_in_play != nullptr && zero_stats_in_play();
    return r;
}

namespace detail {

// a field never holds the file's separators
inline std::string clean(std::string_view text) {
    std::string out(text);
    std::replace_if(out.begin(), out.end(), [](char c) { return c == '\t' || c == '\r' || c == '\n'; }, ' ');
    return out;
}

inline std::vector<std::string_view> split(std::string_view line) {
    std::vector<std::string_view> fields;
    std::size_t start = 0;
    for (;;) {
        const std::size_t tab = line.find('\t', start);
        fields.push_back(line.substr(start, tab == std::string_view::npos ? std::string_view::npos : tab - start));
        if (tab == std::string_view::npos) {
            return fields;
        }
        start = tab + 1;
    }
}

inline std::optional<std::int64_t> number(std::string_view text) {
    while (!text.empty() && text.front() == ' ') {
        text.remove_prefix(1);
    }
    while (!text.empty() && text.back() == ' ') {
        text.remove_suffix(1);
    }
    if (text.empty() || text.size() > 18) {
        return std::nullopt;
    }
    bool negative = false;
    if (text.front() == '-') {
        negative = true;
        text.remove_prefix(1);
        if (text.empty()) {
            return std::nullopt;
        }
    }
    std::int64_t value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
        value = value * 10 + (c - '0');
    }
    return negative ? -value : value;
}

// after a write that failed (a full disk): the file as it was, so no half line is ever read as a line
inline void take_back(const std::filesystem::path& path, std::uintmax_t size) {
    std::error_code ec;
    std::filesystem::resize_file(path, size, ec);
}
}  // namespace detail

// "3:2450;0:5120": the splits column
inline std::string splits_text(const std::vector<Split>& splits) {
    std::string text;
    for (const Split& s : splits) {
        text += (text.empty() ? "" : ";") + std::to_string(s.goal) + ":" + std::to_string(s.ms);
    }
    return text;
}

// The splits column back; an entry that does not read (or names a goal twice) is dropped
inline std::vector<Split> parse_splits(std::string_view text) {
    std::vector<Split> out;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(';', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        const std::string_view item = text.substr(start, end - start);
        start = end + 1;
        const std::size_t colon = item.find(':');
        if (colon == std::string_view::npos) {
            continue;
        }
        const auto goal = detail::number(item.substr(0, colon));
        const auto ms = detail::number(item.substr(colon + 1));
        if (!goal || *goal < 0 || *goal > 9 || !ms || *ms < 0) {
            continue;
        }
        if (std::none_of(out.begin(), out.end(), [&](const Split& s) { return s.goal == *goal; })) {
            out.push_back({static_cast<int>(*goal), *ms});
        }
    }
    return out;
}

// The header lines a new file starts with
inline std::string header_text() {
    std::string text = std::string(kMagic) + "\n";
    for (std::size_t k = 0; k < kColumns.size(); ++k) {
        text += std::string(k == 0 ? "" : "\t") + kColumns[k];
    }
    return text + "\n";
}

// One run as a line, without its line end
// (a career or single run's line ends at its score, as before the session columns came)
inline std::string format_line(const Record& r) {
    const int set = level_set_of(r.level);
    const bool park = is_park(r.level);
    const bool thps1 = set != 0 || park;   // another game's level, or a pre-made park: its row (index) and the set column
    std::string line = detail::clean(r.date) + "\t" + mode_text(r.mode) + "\t" + std::to_string(park ? r.level - kParkFirst : r.level - set_first(set)) + "\t" + detail::clean(r.level_name) + "\t" +
                       std::to_string(r.skater) + "\t" + detail::clean(r.skater_name) + "\t" + detail::clean(r.initials) + "\t" + std::to_string(r.score);
    if (has_session_columns(r.mode)) {
        line +="\t" + (r.time_ms >= 0 ? std::to_string(r.time_ms) : std::string()) + "\t" + (r.judged >= 0 ? std::to_string(r.judged) : std::string()) + "\t" +
                detail::clean(r.medal);
        if (r.mode == Mode::Combo || r.mode == Mode::GapAttack) {
            line += "\t" + (r.tricks >= 0 ? std::to_string(r.tricks) : std::string());
        } else if (is_speed_run(r.mode) && !r.splits.empty()) {
            line += "\t\t" + splits_text(r.splits);
        }
    }
    const auto pad_to = [&line](std::size_t column) {   // empty columns up to it
        for (auto columns = static_cast<std::size_t>(std::count(line.begin(), line.end(), '\t')) + 1; columns <= column; ++columns) {
            line += "\t";
        }
    };
    if (thps1) {
        pad_to(kSetColumn);
        line += park ? "park" : set_word(r.level);
    }
    if (!r.rules.empty()) {
        pad_to(kRulesColumn);
        line += detail::clean(r.rules);
    }
    if (r.zero_stats) {
        pad_to(kStatsColumn);
        line += "zero";
    }
    return line;
}

// Where each known column is in a line: -1 when the file does not have it. The file's column line sets it; before one, the order of kColumns.
struct Columns {
    std::array<int, kColumns.size()> at{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};

    bool has_session_columns() const {
        for (std::size_t k = kFirstSessionColumn; k < kSetColumn; ++k) {
            if (at[k] < 0) {
                return false;
            }
        }
        return true;
    }

    static std::optional<Columns> from_line(std::string_view line) {
        const std::vector<std::string_view> names = detail::split(line);
        Columns c;
        c.at.fill(-1);
        for (std::size_t k = 0; k < names.size(); ++k) {
            for (std::size_t j = 0; j < kColumns.size(); ++j) {
                if (names[k] == kColumns[j]) {
                    c.at[j] = static_cast<int>(k);
                }
            }
        }
        // a column line names at least mode, level and score, the three a run cannot do without
        if (c.at[1] < 0 || c.at[2] < 0 || c.at[7] < 0) {
            return std::nullopt;
        }
        return c;
    }
};

// One line as a run; nothing when it cannot be read. Mode, level and score must be there and valid; the other columns may be missing or empty.
inline std::optional<Record> parse_line(std::string_view line, const Columns& columns = Columns{}) {
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    const std::vector<std::string_view> fields = detail::split(line);
    const auto field = [&](std::size_t column) -> std::optional<std::string_view> {
        const int at = columns.at[column];
        if (at < 0 || static_cast<std::size_t>(at) >= fields.size()) {
            return std::nullopt;
        }
        return fields[static_cast<std::size_t>(at)];
    };
    Record r;
    const auto mode = field(1);
    if (!mode) {
        return std::nullopt;
    }
    if (*mode == "career") {
        r.mode = Mode::Career;
    } else if (*mode == "single") {
        r.mode = Mode::Single;
    } else if (*mode == "speedrun") {
        r.mode = Mode::SpeedRun;
    } else if (*mode == "speedrun_cash") {
        r.mode = Mode::SpeedRunCash;
    } else if (*mode == "competition") {
        r.mode = Mode::Competition;
    } else if (*mode == "combo") {
        r.mode = Mode::Combo;
    } else if (*mode == "gaps") {
        r.mode = Mode::GapAttack;
    } else {
        return std::nullopt;
    }
    const auto time_ms = field(8) ? detail::number(*field(8)) : std::nullopt;
    const auto judged = field(9) ? detail::number(*field(9)) : std::nullopt;
    if (is_speed_run(r.mode)) {
        if (!time_ms || *time_ms < 0) {
            return std::nullopt;   // a speed run is its time
        }
        r.time_ms = *time_ms;
        if (const auto text = field(12)) {
            r.splits = parse_splits(*text);
        }
    }
    if (r.mode == Mode::GapAttack && time_ms && *time_ms >= 0) {
        r.time_ms = *time_ms;
    }
    if (r.mode == Mode::Competition) {
        if (!judged || *judged < 0 || *judged > 100000) {
            return std::nullopt;   // a competition is its judged total
        }
        r.judged = static_cast<int>(*judged);
        r.medal = std::string(field(10).value_or(""));
    }
    if (r.mode == Mode::Combo || r.mode == Mode::GapAttack) {   // a line without its count still reads
        const auto tricks = field(11) ? detail::number(*field(11)) : std::nullopt;
        r.tricks = tricks && *tricks >= 0 && *tricks < 100000 ? static_cast<int>(*tricks) : -1;
    }
    const auto level = field(2) ? detail::number(*field(2)) : std::nullopt;
    const auto score = field(7) ? detail::number(*field(7)) : std::nullopt;
    const std::string_view set_text = field(kSetColumn) ? *field(kSetColumn) : std::string_view();
    const int set = set_text == "thps1" ? 1 : set_text == "thps3" ? 2 : set_text == "thps4" ? 3 : 0;
    const bool park = set_text == "park";
    if (!level || *level < 0 || *level >= (park ? kParkCount : set != 0 ? set_count(set) : kLevelCount) || !score || *score < 0) {
        return std::nullopt;
    }
    r.level = static_cast<int>(*level);
    if (park) {
        r.level = kParkFirst + r.level;
    } else if (set != 0) {
        r.level = set_first(set) + r.level;
    } else {
        r.level = as_thps1(r.level);   // Downhill Jam, Skatepark Chicago and Warehouse, every mode: THPS1's levels
    }
    r.score = *score;
    r.date = std::string(field(0).value_or(""));
    r.level_name = level_set_of(r.level) == 0 && field(3) && !field(3)->empty() ? current_level_name(*field(3)) : level_name(r.level);
    const auto skater = field(4) ? detail::number(*field(4)) : std::nullopt;
    r.skater = skater && *skater >= 0 && *skater < 1000 ? static_cast<int>(*skater) : -1;
    r.skater_name = field(5) && !field(5)->empty() ? current_skater_name(*field(5)) : skater_name(r.skater);
    r.initials = std::string(field(6).value_or(""));
    r.rules = std::string(field(kRulesColumn).value_or(""));   // a word it does not know too: not THPS2's moves, so not on THPS2's boards
    r.zero_stats = field(kStatsColumn).value_or("") == "zero";
    return r;
}

struct File {
    std::vector<Record> records;   // in the file's order (oldest first, as the game appends)
    int bad_lines = 0;             // lines that are neither a comment, a column line nor a run
    bool missing = false;          // no file (or it cannot be opened)
};

inline File parse_text(std::string_view text) {
    File file;
    Columns columns;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xef && static_cast<unsigned char>(line[1]) == 0xbb &&
            static_cast<unsigned char>(line[2]) == 0xbf) {
            line.remove_prefix(3);   // a byte order mark an editor added
        }
        if (line.empty() || line.front() == '#') {
            continue;
        }
        if (const auto named = Columns::from_line(line)) {   // a run's fields are never the words "mode", "level" and "score"
            columns = *named;
            continue;
        }
        if (auto record = parse_line(line, columns)) {
            record->order = file.records.size();
            file.records.push_back(std::move(*record));
        } else {
            ++file.bad_lines;
        }
    }
    return file;
}

inline File load(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        File file;
        file.missing = true;
        return file;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return parse_text(text);
}

// Appends one run: the header lines first when the file is new or empty, a line end first when the last line has none (an edit by hand), then the line, in
// one write, flushed and closed. Never rewrites or truncates the file. False (and `error` says why) when it could not be written.
inline bool append(const std::filesystem::path& path, const Record& record, std::string* error = nullptr) {
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    const std::uintmax_t size = exists ? std::filesystem::file_size(path, ec) : 0;
    std::string text;
    if (!exists || ec || size == 0) {
        text = header_text();
    } else {
        std::ifstream in(path, std::ios::binary);
        const std::string old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (!old.empty() && old.back() != '\n') {
            text = "\n";
        }
        if (has_session_columns(record.mode) || level_set_of(record.level) != 0 || !record.rules.empty() || record.zero_stats) {
            // the file's columns as a reader will take them at its end: a column line from before the session columns would hide this run's time, total or tricks
            Columns columns;
            bool named = false;
            std::size_t start = 0;
            while (start < old.size()) {
                std::size_t end = old.find('\n', start);
                if (end == std::string::npos) {
                    end = old.size();
                }
                std::string_view line(old.data() + start, end - start);
                start = end + 1;
                if (!line.empty() && line.back() == '\r') {
                    line.remove_suffix(1);
                }
                if (!line.empty() && line.front() != '#') {
                    if (const auto found = Columns::from_line(line)) {
                        columns = *found;
                        named = true;
                    }
                }
            }
            if (named && (!columns.has_session_columns() || (level_set_of(record.level) != 0 && columns.at[kSetColumn] < 0) ||
                          (!record.rules.empty() && columns.at[kRulesColumn] < 0) || (record.zero_stats && columns.at[kStatsColumn] < 0))) {
                const std::string header = header_text();
                text += header.substr(header.find('\n') + 1);   // the column line again (not the magic line)
            }
        }
    }
    text += format_line(record) + "\n";
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out) {
        if (error != nullptr) {
            *error = "cannot open the file for appending";
        }
        return false;
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
    if (!out) {
        out.close();
        detail::take_back(path, size);
        if (error != nullptr) {
            *error = "the write failed";
        }
        return false;
    }
    return true;
}

// The boards. The score board ranks career runs and single sessions by trick score; the speed run boards rank speed runs by time, the fastest first; the
// competition board ranks competitions by the judges' total, then the trick score; the combo board ranks combos by their points; the gap board Gap Attacks by the gaps'
// points, then by how many gaps, then by who had the last of them sooner.
enum class Board { Scores, SpeedRuns, SpeedRunsCash, Competitions, Combos, Gaps };

inline bool on_board(const Record& r, Board board) {
    switch (board) {
    case Board::SpeedRuns: return r.mode == Mode::SpeedRun;
    case Board::SpeedRunsCash: return r.mode == Mode::SpeedRunCash;
    case Board::Competitions: return r.mode == Mode::Competition;
    case Board::Combos: return r.mode == Mode::Combo;
    case Board::Gaps: return r.mode == Mode::GapAttack;
    default: return on_score_board(r);
    }
}

// a ranks above b (ties: the earlier run first)
inline bool better(const Record& a, const Record& b) { return a.score != b.score ? a.score > b.score : a.order < b.order; }
inline bool better_on(Board board, const Record& a, const Record& b) {
    if ((board == Board::SpeedRuns || board == Board::SpeedRunsCash) && a.time_ms != b.time_ms) {
        return a.time_ms < b.time_ms;
    }
    if (board == Board::Competitions && a.judged != b.judged) {
        return a.judged > b.judged;
    }
    if (board == Board::Gaps && a.score == b.score && a.tricks != b.tricks) {
        return a.tricks > b.tricks;
    }
    if (board == Board::Gaps && a.score == b.score && a.time_ms != b.time_ms) {
        return a.time_ms >= 0 && (b.time_ms < 0 || a.time_ms < b.time_ms);   // (a line without its time comes last)
    }
    return better(a, b);
}

// The runs played with one game's moves (the rules column): what a board is made of. The functions below take the runs they are given whole
inline std::vector<Record> with_rules(const std::vector<Record>& records, std::string_view rules) {
    std::vector<Record> out;
    std::copy_if(records.begin(), records.end(), std::back_inserter(out), [rules](const Record& r) { return r.rules == rules; });
    return out;
}
// The rules the runs have, THPS2's first and always
inline std::vector<std::string> rules_of(const std::vector<Record>& records) {
    std::vector<std::string> out{std::string()};
    for (const Record& r : records) {
        if (std::find(out.begin(), out.end(), r.rules) == out.end()) {
            out.push_back(r.rules);
        }
    }
    std::sort(out.begin() + 1, out.end());
    return out;
}

// What the Leaderboard's Moveset list offers, whatever runs there are: THPS1, THPS2, THPS3, THPS4; then any other the file has
inline std::vector<std::string> moves_offered(const std::vector<Record>& records) {
    std::vector<std::string> out{"thps1", "", "thps3", "thps4"};
    for (const std::string& rules : rules_of(records)) {
        if (std::find(out.begin(), out.end(), rules) == out.end()) {
            out.push_back(rules);
        }
    }
    return out;
}

// The best `count` runs of one level on a board, best first
inline std::vector<Record> best(const std::vector<Record>& records, int level, Board board, std::size_t count) {
    std::vector<Record> out;
    for (const Record& r : records) {
        if (r.level == level && on_board(r, board)) {
            out.push_back(r);
        }
    }
    std::stable_sort(out.begin(), out.end(), [board](const Record& a, const Record& b) { return better_on(board, a, b); });
    if (out.size() > count) {
        out.resize(count);
    }
    return out;
}

// The best `count` runs on a board whatever their level, best first: the All view of the boards whose values compare across levels (Scores, Combos)
inline std::vector<Record> best_overall(const std::vector<Record>& records, Board board, std::size_t count) {
    std::vector<Record> out;
    for (const Record& r : records) {
        if (on_board(r, board)) {
            out.push_back(r);
        }
    }
    std::stable_sort(out.begin(), out.end(), [board](const Record& a, const Record& b) { return better_on(board, a, b); });
    if (out.size() > count) {
        out.resize(count);
    }
    return out;
}

// The best run of every level that has one on a board, by level number
inline std::vector<Record> best_per_level(const std::vector<Record>& records, Board board) {
    std::vector<Record> out;
    for (int level = 0; level < kBoardLevelCount; ++level) {
        const std::vector<Record> top = best(records, level, board, 1);
        if (!top.empty()) {
            out.push_back(top.front());
        }
    }
    return out;
}

// The new high scores: the runs from `first_order` on (the session that just ended) that are now the best of their level on their board, Scores first, then
// the speed runs, the 100% speed runs, the competitions, the combos and Gap Attack. A run that only ties the best does not count (ties go to the earlier run).
inline std::vector<Record> new_bests(const std::vector<Record>& records, std::size_t first_order) {
    std::vector<Record> out;
    for (const Board board : {Board::Scores, Board::SpeedRuns, Board::SpeedRunsCash, Board::Competitions, Board::Combos, Board::Gaps}) {
        for (const std::string& rules : rules_of(records)) {   // each game's moves have boards of their own
            for (const Record& top : best_per_level(with_rules(records, rules), board)) {
                if (top.order >= first_order) {
                    out.push_back(top);
                }
            }
        }
    }
    return out;
}

// The board a run belongs to
inline Board board_of(const Record& r) {
    switch (r.mode) {
    case Mode::SpeedRun: return Board::SpeedRuns;
    case Mode::SpeedRunCash: return Board::SpeedRunsCash;
    case Mode::Competition: return Board::Competitions;
    case Mode::Combo: return Board::Combos;
    case Mode::GapAttack: return Board::Gaps;
    default: return Board::Scores;
    }
}

// Every run from `first_order` on (the session that just ended), in the order they were written: records or not
inline std::vector<Record> session_runs(const std::vector<Record>& records, std::size_t first_order) {
    std::vector<Record> out;
    for (const Record& r : records) {
        if (r.order >= first_order) {
            out.push_back(r);
        }
    }
    return out;
}

// Where a run stands among its level's runs on its own board: rank 1 is the best, `of` how many runs the level has there (ties go to the earlier run)
struct Placing {
    int rank = 0;
    int of = 0;
};
inline Placing placing(const std::vector<Record>& records, const Record& run) {
    const Board board = board_of(run);
    Placing out;
    out.rank = 1;
    for (const Record& r : records) {
        if (r.level != run.level || r.rules != run.rules || !on_board(r, board)) {
            continue;
        }
        ++out.of;
        if (r.order != run.order && better_on(board, r, run)) {
            ++out.rank;
        }
    }
    return out;
}

// A placing as the Last run card shows it: "#3 of 20" while the run is on its level's table (`rows` long, so `of` stops there), else "Not in top 20"
inline std::string placing_text(const Placing& at, int rows) {
    if (at.rank < 1 || at.rank > rows) {
        return "Not in top " + std::to_string(rows);
    }
    return "#" + std::to_string(at.rank) + " of " + std::to_string(at.of < rows ? at.of : rows);
}

// The last `count` runs of a board, the newest first
inline std::vector<Record> recent(const std::vector<Record>& records, Board board, std::size_t count) {
    std::vector<Record> out;
    for (auto it = records.rbegin(); it != records.rend() && out.size() < count; ++it) {
        if (on_board(*it, board)) {
            out.push_back(*it);
        }
    }
    return out;
}

// The score board's views of one mode, or (`mode` empty) of every mode on it
inline std::vector<Record> best(const std::vector<Record>& records, int level, std::optional<Mode> mode, std::size_t count) {
    std::vector<Record> out;
    for (const Record& r : best(records, level, Board::Scores, records.size())) {
        if (!mode || r.mode == *mode) {
            out.push_back(r);
        }
    }
    if (out.size() > count) {
        out.resize(count);
    }
    return out;
}

inline std::vector<Record> best_per_level(const std::vector<Record>& records, std::optional<Mode> mode) {
    std::vector<Record> out;
    for (int level = 0; level < kBoardLevelCount; ++level) {
        const std::vector<Record> top = best(records, level, mode, 1);
        if (!top.empty()) {
            out.push_back(top.front());
        }
    }
    return out;
}

inline std::vector<Record> recent(const std::vector<Record>& records, std::optional<Mode> mode, std::size_t count) {
    std::vector<Record> out;
    for (auto it = records.rbegin(); it != records.rend() && out.size() < count; ++it) {
        if (on_score_board(*it) && (!mode || it->mode == *mode)) {
            out.push_back(*it);
        }
    }
    return out;
}

// "4:05.32": a speed run's time in minutes, seconds and hundredths
inline std::string run_time(std::int64_t ms) {
    if (ms < 0) {
        return "-";
    }
    char text[32];
    const std::int64_t hundredths = ms / 10;
    std::snprintf(text, sizeof text, "%lld:%02lld.%02lld", static_cast<long long>(hundredths / 6000), static_cast<long long>(hundredths / 100 % 60),
                  static_cast<long long>(hundredths % 100));
    return text;
}

// "178.6": a judged total in tenths, as the game's standings show a heat
inline std::string judged_text(int tenths) {
    if (tenths < 0) {
        return "-";
    }
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
}

// "48,210"
inline std::string thousands(std::int64_t value) {
    std::string digits = std::to_string(value < 0 ? -value : value);
    for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3) {
        digits.insert(static_cast<std::size_t>(at), ",");
    }
    return (value < 0 ? "-" : "") + digits;
}

// A run's date as the Leaderboard's When column shows it, against `now` (local time, as the dates are written): "Today 13:10", "Yesterday 21:04", "Dec 15"
// this year, "2025-11-03" before it. A date it cannot read is shown as it is.
inline std::string short_date(std::string_view date, const std::tm& now) {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;
    if (date.size() < 16 || std::sscanf(std::string(date).c_str(), "%4d-%2d-%2d %2d:%2d", &year, &month, &day, &hour, &minute) != 5 || month < 1 ||
        month > 12) {
        return std::string(date);
    }
    std::tm yesterday = now;
    yesterday.tm_mday -= 1;
    yesterday.tm_isdst = -1;
    std::mktime(&yesterday);   // normalised: the 1st's yesterday is the month before's last day
    const auto same_day = [&](const std::tm& t) { return t.tm_year + 1900 == year && t.tm_mon + 1 == month && t.tm_mday == day; };
    char clock[8];
    std::snprintf(clock, sizeof clock, "%02d:%02d", hour % 100, minute % 100);
    if (same_day(now)) {
        return std::string("Today ") + clock;
    }
    if (same_day(yesterday)) {
        return std::string("Yesterday ") + clock;
    }
    if (now.tm_year + 1900 == year) {
        static constexpr const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        return std::string(kMonths[month - 1]) + " " + std::to_string(day);
    }
    return std::string(date.substr(0, 10));
}

}  // namespace opentony::scores
