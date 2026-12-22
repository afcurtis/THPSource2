// Arcade Mode's results screen and free skate card (plans ArcadeMode.md A6): what they say, line by line, from the score file's runs and the run just ended. Portable,
// no game memory: standalone_scores.cpp feeds it the file, the run and the stats collector's highlights, and hands the lines to the front end
// (host_options.hpp arcade_results_lines), which draws them over the frozen level in the 512x240 menu space. opentony_arcade_results_test drives it.
//
// Without Extended font characters, the chrome font has no parentheses or arrows (they draw as boxes).
//
// The screen: a header (mode and level), the result, a status line (rank, NEW BEST, cheats), a slice of the level's board around the run (the top 5 when the run is
// below 20th), the gaps to the player's own best and to #1, and the visit's highlights. A run in the top 20 opens an initials entry, prefilled with the last
// letters entered (the launcher's [Game] Initials); what is accepted there goes on that run and becomes the default (standalone_options.cpp initials_entered,
// 2026-12-13).
//
// House rows (2026-12-20, the person's ask): the Score and Combo boards of every level hold 20 placeholder runs, as retail's tables held eight (Career::reset_save_image):
// 20,000 down to 1,000 (Combo 10,000 down to 500), the same on every level, retail's initials. Never written to the score file and never the player's; the launcher's
// A run below the 20th shows no rank and no count, and its gap line is to the 20th (2026-12-20).
// boards show the file alone. A run must beat the 20th row for the entry, so a 250 point session is not asked for letters.
#pragma once

#include "../../launcher/scores.hpp"
#include "../../runtime/font_extension_codes.hpp"
#include "../../runtime/moves_presets.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace opentony::kitdll::arcade_results {

namespace sc = opentony::scores;

constexpr int kTopRows = 20;        // the launcher's tables: a run below this is "far down"
constexpr int kEntryRows = 20;      // a run this high or higher asks for initials (10 before 2026-12-20)
constexpr int kHouseRows = 20;      // the placeholder runs on a level's Score and Combo boards
constexpr int kSliceRows = 5;
constexpr std::int64_t kCardMinMs = 30 * 1000;   // a free skate shorter than this has no card

struct Highlights {
    bool valid = false;
    std::int64_t skated_ms = 0;
    std::int64_t best_combo = 0;
    std::int64_t best_combo_tricks = 0;
    std::int64_t longest_grind_ms = 0;
    std::int64_t longest_manual_ms = 0;
    std::int64_t gaps = 0;
    std::int64_t new_gaps = 0;
    bool cheat = false;   // a cheat was on in the visit
};

struct Input {
    sc::Record run;            // as it is (or would be) written; for the card, the combo
    std::string level_title;   // the title's level name when not the file's (a pre-made park's own name, THPS3+4.md L9); empty: sc::level_name
    bool recorded = true;      // false: it is not written (a cheat, a score of 0, no combo)
    bool cheat = false;
    bool card = false;         // the free skate card
    std::string mine;          // the launcher's initials: the player's own rows
    Highlights highlights;
    // a CAREER run (A11): the level's goals after it, how many it added, and the level it opened (-1: none); career_total 0: not a CAREER run
    int career_got = 0;
    int career_total = 0;
    int career_new = 0;
    int career_opened = -1;
    // a CAREER contest (ClassicCareer.md C3): the medal it ended with (-1: not one; 0 none .. 3 gold), the skater's best kept on the level, the purse the medal
    // added, the level it opened (-1: none), a better medal than the one kept (THPS1's contests pay no purse: the cash cannot say it), what opens the next level
    int comp_medal = -1;
    int comp_best = 0;
    int comp_cash = 0;
    int comp_opened = -1;
    bool comp_new = false;
    std::string comp_hint;
    // a speed run ended before its last goal (pause END RUN, 2026-12-13): its goals so far, of goals_total. Shown only when a goal beat the same goal of the player's
    // fastest run (beats_best); never recorded, no entry
    bool unfinished = false;
    int goals_total = 0;
};

struct Row {
    int rank = 0;
    std::string initials;
    std::string value;
    bool you = false;          // this run
};

struct Text {
    std::string text;
    std::int32_t x = 0x100;
    std::int32_t y = 0;
    std::uint32_t scale = 0x100;
    std::uint8_t r = 0x7a, g = 0x7a, b = 0x7a;
    std::uint8_t justify = 0;  // 0 centred, 1 left, 2 right (Mess_SetJustify)
    bool pulse = false;
    bool grow = false;         // white, its size pulses: the initials entry's letter under the cursor (2026-12-13: the colour pulse alone was too close to the row's orange)
    std::uint8_t medal = 0;    // 1 bronze .. 3 gold: the game's medal picture drawn after the text (Arcade's PROGRESS, 2026-12-20)
};

enum class Tone { Plain, Good, Bad };
struct Note {
    std::string text;
    Tone tone = Tone::Plain;
};

// A speed run's goal (ArcadeMode.md A7): its time, and its delta against the same goal in the player's fastest run (none when that run has no splits)
struct SplitLine {
    int goal = 0;
    std::string time;            // "0:42.10"
    std::string delta;           // "-1.32", "+0.85"; empty: nothing to compare
    Tone tone = Tone::Plain;
};

struct Screen {
    std::string title;           // "SINGLE SESSION  NY CITY"
    std::string result;          // "151,230", "2:31.05", "178.6 GOLD"
    std::string status;          // "#3 OF 41", "NEW BEST", "CHEATS ON - NOT RECORDED"
    Tone status_tone = Tone::Plain;
    std::vector<Row> rows;       // the board's slice
    Note vs_best;
    Note vs_first;
    std::vector<std::string> highlights;
    std::vector<SplitLine> splits;
    std::vector<Note> career;    // a CAREER run's goals line and the level it opened (A11)
    int rank = 0;                // 0: not on the board
    int of = 0;
    bool entry = false;          // the initials entry is open
    char letters[3] = {'A', 'A', 'A'};
    int cursor = 0;
};

inline sc::Board board_of_run(const sc::Record& run) { return sc::board_of(run); }

inline bool is_mine(const sc::Record& r, const std::string& mine) {
    auto norm = [](const std::string& t) {
        std::string out;
        for (char c : t) {
            if (c != ' ') {
                out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
        }
        return out;
    };
    return !r.house && !mine.empty() && norm(r.initials) == norm(mine);
}

// retail's placeholder initials, the pool its default high score tables draw from (VA 0x00524ed8's 39 pointers, in that order; career_tables.cpp kRegion2)
inline constexpr const char* kHouseInitials[] = {"RJM", "RAD", "JKU", "JKS", "JGA", "MIK", "SIL", "SMP", "JOW", "ECF", "ARS", "DDT", "NSN",
                                                 "DAB", "GAJ", "NIC", "NAH", "CJR", "AJC", "RED", "JAF", "NVF", "TMJ", "JRS", "CRA", "EAB",
                                                 "DRM", "AJG", "HSM", "JLS", "IAN", "ALO", "LEC", "BDC", "MST", "DJA", "NF ", "FOO", "DAV"};
constexpr int kHousePros = 13;   // the pros, skaters 0..12

// A level's placeholder runs on a board (none on the speed run and competition boards), best first. Initials and skater are fixed per level, board and row (the
// step 7 is prime to the 39 initials, so a board's 20 are all different); orders 0..19, before the file's runs (board_runs shifts those), so a tie goes to the house
inline std::vector<sc::Record> house_rows(int level, sc::Board board) {
    std::vector<sc::Record> out;
    if (board != sc::Board::Scores && board != sc::Board::Combos) {
        return out;
    }
    const bool combo = board == sc::Board::Combos;
    constexpr int kNames = static_cast<int>(sizeof kHouseInitials / sizeof kHouseInitials[0]);
    const int lv = level < 0 ? 0 : level;
    for (int k = 0; k < kHouseRows; ++k) {
        sc::Record r;
        r.mode = combo ? sc::Mode::Combo : sc::Mode::Single;
        r.level = level;
        r.level_name = sc::level_name(level);
        r.skater = (lv * 3 + k * 5 + (combo ? 1 : 0)) % kHousePros;
        r.skater_name = sc::skater_name(r.skater);
        r.initials = kHouseInitials[(lv * 11 + (combo ? 5 : 0) + k * 7) % kNames];
        r.score = static_cast<std::int64_t>(kHouseRows - k) * (combo ? 500 : 1000);
        r.order = static_cast<std::size_t>(k);
        r.house = true;
        out.push_back(r);
    }
    return out;
}

// A level's board as the game shows it: the file's runs on it and the house rows, best first. The file's orders move past the house rows' (house_order)
inline std::size_t house_order(std::size_t order) { return order + kHouseRows; }
// The runs with one game's moves (`rules`, plans PSXAssets.md A7) and, on any of them, the house rows
inline std::vector<sc::Record> board_runs(const std::vector<sc::Record>& file, int level, sc::Board board, const std::string& rules = {}) {
    std::vector<sc::Record> out = house_rows(level, board);
    for (const sc::Record& r : file) {
        if (r.level == level && r.rules == rules && sc::on_board(r, board)) {
            out.push_back(r);
            out.back().order = house_order(r.order);
        }
    }
    std::stable_sort(out.begin(), out.end(), [board](const sc::Record& a, const sc::Record& b) { return sc::better_on(board, a, b); });
    return out;
}

inline std::string upper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

// a run's value as its board shows it
inline std::string value_text(const sc::Record& r) {
    switch (sc::board_of(r)) {
    case sc::Board::SpeedRuns:
    case sc::Board::SpeedRunsCash: return sc::run_time(r.time_ms);
    case sc::Board::Competitions: return sc::judged_text(r.judged);
    default: return sc::thousands(r.score);
    }
}

inline const char* mode_title(const Input& in) {
    if (in.card) {
        return "FREE SKATE";
    }
    if (in.career_total > 0 || in.comp_medal >= 0) {   // (a CAREER contest too, C3: its row is on the Competition board)
        return "CAREER";
    }
    switch (in.run.mode) {
    case sc::Mode::SpeedRun:
    case sc::Mode::SpeedRunCash: return "SPEED RUN";
    case sc::Mode::Competition: return "COMPETITION";
    case sc::Mode::Combo: return "FREE SKATE";
    default: return "SINGLE SESSION";
    }
}

// "4.2S", "1:05"
inline std::string seconds_text(std::int64_t ms) {
    if (ms >= 60000) {
        const std::int64_t s = ms / 1000;
        char text[32];
        std::snprintf(text, sizeof text, "%lld:%02lld", static_cast<long long>(s / 60), static_cast<long long>(s % 60));
        return text;
    }
    return std::to_string(ms / 1000) + "." + std::to_string(ms / 100 % 10) + "S";
}

// the difference between two runs on one board, as a positive amount in the board's terms
inline std::string difference(sc::Board board, const sc::Record& a, const sc::Record& b) {
    if (board == sc::Board::SpeedRuns || board == sc::Board::SpeedRunsCash) {
        return sc::run_time(std::abs(a.time_ms - b.time_ms));
    }
    if (board == sc::Board::Competitions) {
        return sc::judged_text(std::abs(a.judged - b.judged));
    }
    return sc::thousands(std::abs(a.score - b.score));
}

// > 0: a is better than b on the board, < 0 worse, 0 the same value
inline int compare(sc::Board board, const sc::Record& a, const sc::Record& b) {
    if (board == sc::Board::SpeedRuns || board == sc::Board::SpeedRunsCash) {
        return a.time_ms < b.time_ms ? 1 : a.time_ms > b.time_ms ? -1 : 0;
    }
    if (board == sc::Board::Competitions && a.judged != b.judged) {
        return a.judged > b.judged ? 1 : -1;
    }
    return a.score > b.score ? 1 : a.score < b.score ? -1 : 0;
}

inline std::string highlight_line(const Highlights& h, bool card) {
    std::string line;
    auto add = [&](const std::string& part) { line += (line.empty() ? "" : "   ") + part; };
    if (card) {
        add("SKATED " + seconds_text(h.skated_ms));
    }
    if (h.longest_grind_ms > 0) {
        add("GRIND " + seconds_text(h.longest_grind_ms));
    }
    if (!card && h.longest_manual_ms > 0) {
        add("MANUAL " + seconds_text(h.longest_manual_ms));
    }
    if (h.gaps > 0) {
        add("GAPS " + std::to_string(h.gaps) + (h.new_gaps > 0 ? ", " + std::to_string(h.new_gaps) + " NEW" : ""));
    }
    return line;
}

// "-1.32", "+1:02.30": a split's delta (a is this run, b the fastest)
inline std::string delta_text(std::int64_t a, std::int64_t b) {
    const std::int64_t d = std::abs(a - b);
    std::string body;
    if (d >= 60000) {
        body = sc::run_time(d);
    } else {
        char text[32];
        std::snprintf(text, sizeof text, "%lld.%02lld", static_cast<long long>(d / 1000), static_cast<long long>(d / 10 % 100));
        body = text;
    }
    return (a < b ? "-" : a > b ? "+" : "") + body;
}

// Each goal of the run with its delta against `fastest`'s same goal (matched by goal number, whatever order it was got in)
inline std::vector<SplitLine> split_lines(const std::vector<sc::Split>& run, const std::vector<sc::Split>* fastest) {
    std::vector<SplitLine> out;
    for (const sc::Split& s : run) {
        SplitLine line;
        line.goal = s.goal;
        line.time = sc::run_time(s.ms);
        if (fastest != nullptr) {
            for (const sc::Split& f : *fastest) {
                if (f.goal == s.goal) {
                    line.delta = delta_text(s.ms, f.ms);
                    line.tone = s.ms < f.ms ? Tone::Good : s.ms > f.ms ? Tone::Bad : Tone::Plain;
                }
            }
        }
        out.push_back(line);
    }
    return out;
}

inline std::string extended_count_text(std::string result, bool extended_font_characters) {
    if (!extended_font_characters) {
        return result;
    }
    std::size_t offset = 0;
    while ((offset = result.find(" OF ", offset)) != std::string::npos) {
        result.replace(offset, 4, "/");
        ++offset;
    }
    return result;
}

// An unfinished speed run's screen is worth showing: a goal beat the same goal of the player's fastest run
inline bool beats_best(const Screen& s) {
    return std::any_of(s.splits.begin(), s.splits.end(), [](const SplitLine& line) { return line.tone == Tone::Good; });
}

// The screen for a run. `file` is the score file's runs, without this one (it is held until the screen is left).
inline Screen build(const std::vector<sc::Record>& file, const Input& in) {
    Screen out;
    sc::Record run = in.run;
    run.order = file.size();   // the newest: a tie goes to the earlier run
    for (const sc::Record& r : file) {
        run.order = std::max(run.order, r.order + 1);
    }
    run.order = house_order(run.order);
    const sc::Board board = sc::board_of(run);
    out.title = std::string(mode_title(in)) + "  " + upper(in.level_title.empty() ? std::string(sc::level_name(run.level)) : in.level_title);
    const bool has_value = !(in.card && run.score <= 0);
    if (in.card) {
        out.result = has_value ? "BEST COMBO " + sc::thousands(run.score) + (run.tricks > 0 ? "  " + std::to_string(run.tricks) + " TRICKS" : "") : "NO COMBO";
    } else if (in.unfinished) {
        out.result = std::to_string(run.splits.size()) + " OF " + std::to_string(in.goals_total) + " GOALS";
    } else if (run.mode == sc::Mode::Competition) {
        out.result = sc::judged_text(run.judged) + (run.medal.empty() || run.medal == "none" ? "" : "  " + upper(run.medal));
    } else {
        out.result = value_text(run);
    }

    std::vector<sc::Record> board_runs = arcade_results::board_runs(file, run.level, board, run.rules);
    std::optional<sc::Record> first = board_runs.empty() ? std::nullopt : std::optional<sc::Record>(board_runs.front());
    std::optional<sc::Record> my_best;
    for (const sc::Record& r : board_runs) {
        if (is_mine(r, in.mine)) {
            my_best = r;
            break;
        }
    }

    if (in.cheat) {
        out.status = "CHEATS ON - NOT RECORDED";
        out.status_tone = Tone::Bad;
    } else if (in.unfinished) {
        out.status = "RUN ENDED - TIME NOT RECORDED";
    } else if (!in.recorded || !has_value) {
        out.status = has_value ? "NOT RECORDED" : "";
    }
    const bool ranked = in.recorded && !in.cheat && has_value && !in.unfinished;
    std::vector<sc::Record> with = board_runs;
    if (ranked) {
        with.push_back(run);
        std::stable_sort(with.begin(), with.end(), [board](const sc::Record& a, const sc::Record& b) { return sc::better_on(board, a, b); });
        for (std::size_t k = 0; k < with.size(); ++k) {
            if (with[k].order == run.order) {
                out.rank = static_cast<int>(k) + 1;
            }
        }
        out.of = static_cast<int>(with.size());
        const bool new_best = !my_best || compare(board, run, *my_best) > 0;
        // below the 20th (2026-12-20, the person's ask): not a placing, so no rank and no count (the count grew with every run kept in the file)
        const bool placed = out.rank <= kTopRows;
        out.status = new_best && my_best ? (placed ? "NEW BEST   #" + std::to_string(out.rank) : "NEW BEST") : placed ? "#" + std::to_string(out.rank) : "";
        out.status_tone = new_best && my_best ? Tone::Good : Tone::Plain;
    }

    // the slice: two rows either side of the run (shifted to keep five), or the top five when the run is below the table or not on it
    const int count = static_cast<int>(with.size());
    int from = 0;
    if (ranked && out.rank <= kTopRows) {
        from = std::max(0, std::min(out.rank - 1 - kSliceRows / 2, count - kSliceRows));
    }
    for (int k = from; k < count && k < from + kSliceRows; ++k) {
        Row row;
        row.rank = k + 1;
        row.initials = with[static_cast<std::size_t>(k)].initials;
        row.value = value_text(with[static_cast<std::size_t>(k)]);
        row.you = ranked && with[static_cast<std::size_t>(k)].order == run.order;
        out.rows.push_back(row);
    }

    if (ranked) {
        if (!my_best) {
            out.vs_best = {"FIRST RUN HERE", Tone::Plain};
        } else {
            const int c = compare(board, run, *my_best);
            const std::string d = difference(board, run, *my_best);
            const bool timed = board == sc::Board::SpeedRuns || board == sc::Board::SpeedRunsCash;
            out.vs_best = c > 0   ? Note{(timed ? "-" : "+") + d + (timed ? " ON YOUR BEST" : " OVER YOUR BEST"), Tone::Good}
                          : c < 0 ? Note{(timed ? "+" : "-") + d + (timed ? " OFF YOUR BEST" : " TO YOUR BEST"), Tone::Bad}
                                  : Note{"EQUALS YOUR BEST", Tone::Plain};
        }
        if (!first) {
            out.vs_first = {"FIRST ON THE BOARD", Tone::Good};
        } else if (out.rank == 1) {
            out.vs_first = {"NEW #1  BY " + difference(board, run, *first), Tone::Good};
        } else if (out.rank > kTopRows) {
            const sc::Record& last = with[static_cast<std::size_t>(kTopRows - 1)];   // the 20th place: what it takes to get on the board
            out.vs_first = {difference(board, run, last) + " TO #" + std::to_string(kTopRows) + "  " + last.initials, Tone::Plain};
        } else {
            out.vs_first = {difference(board, run, *first) + " TO #1  " + first->initials, Tone::Plain};
        }
        out.entry = out.rank <= kEntryRows;
    }
    for (std::size_t k = 0; k < 3; ++k) {
        char c = k < run.initials.size() ? static_cast<char>(std::toupper(static_cast<unsigned char>(run.initials[k]))) : ' ';
        out.letters[k] = (c >= 'A' && c <= 'Z') ? c : ' ';
    }

    if (sc::is_speed_run(run.mode) && !run.splits.empty()) {
        // your fastest run on the board before this one (the file holds your rows; this run is not in it yet)
        const std::vector<sc::Split>* fastest = my_best && !my_best->splits.empty() ? &my_best->splits : nullptr;
        out.splits = split_lines(run.splits, fastest);
        if (in.unfinished) {
            int faster = 0;
            for (const SplitLine& line : out.splits) {
                faster += line.tone == Tone::Good ? 1 : 0;
            }
            if (faster > 0) {
                out.vs_best = {std::to_string(faster) + (faster == 1 ? " GOAL" : " GOALS") + " FASTER THAN YOUR BEST", Tone::Good};
            }
        }
    }
    if (in.career_total > 0) {
        out.career.push_back({"GOALS " + std::to_string(in.career_got) + " OF " + std::to_string(in.career_total) +
                                  (in.career_new > 0 ? "  " + std::to_string(in.career_new) + " NEW" : "") +
                                  (in.career_got >= in.career_total ? "  COMPLETE" : ""),
                              in.career_new > 0 ? Tone::Good : Tone::Plain});
        if (in.career_opened >= 0) {
            out.career.push_back({"NEXT LEVEL OPEN  " + upper(sc::level_name(in.career_opened)), Tone::Good});
        }
    }
    if (in.comp_medal >= 0) {
        static constexpr const char* kMedals[] = {"", "BRONZE", "SILVER", "GOLD"};
        const auto word = [](int medal) { return kMedals[medal >= 0 && medal <= 3 ? medal : 0]; };
        if (in.comp_new) {
            out.career.push_back({std::string("NEW BEST MEDAL  ") + word(in.comp_best) + (in.comp_cash > 0 ? "  +$" + sc::thousands(in.comp_cash) : ""), Tone::Good});
        } else if (in.comp_best == 0) {
            out.career.push_back({"NO MEDAL" + (in.comp_hint.empty() ? std::string() : "  " + in.comp_hint), Tone::Plain});
        } else {
            out.career.push_back({std::string(in.comp_medal > 0 ? "" : "NO MEDAL  ") + "YOUR BEST STAYS " + word(in.comp_best), Tone::Plain});
        }
        if (in.comp_opened >= 0) {
            out.career.push_back({"NEXT LEVEL OPEN  " + upper(sc::level_name(in.comp_opened)), Tone::Good});
        }
    }
    if (in.highlights.valid) {
        if (!in.card && in.highlights.best_combo > 0) {
            out.highlights.push_back("BEST COMBO " + sc::thousands(in.highlights.best_combo) +
                                     (in.highlights.best_combo_tricks > 0 ? "  " + std::to_string(in.highlights.best_combo_tricks) + " TRICKS" : ""));
        }
        if (const std::string line = highlight_line(in.highlights, in.card); !line.empty()) {
            out.highlights.push_back(line);
        }
    }
    return out;
}

// ---- the initials entry (the game's own: up and down change a letter, A..Z and a space; left and right move; select accepts) --------------------------------
inline void letter_step(Screen& s, int step) {
    char& c = s.letters[s.cursor];
    if (step > 0) {
        c = c == ' ' ? 'A' : c == 'Z' ? ' ' : static_cast<char>(c + 1);
    } else if (step < 0) {
        c = c == ' ' ? 'Z' : c == 'A' ? ' ' : static_cast<char>(c - 1);
    }
}
inline void cursor_step(Screen& s, int step) { s.cursor = (s.cursor + (step > 0 ? 1 : 2)) % 3; }
inline std::string letters(const Screen& s) { return std::string(s.letters, 3); }

// ---- the layout, in the 512x240 menu space --------------------------------------------------------------------------------------------------------------------
inline Text text(std::string t, std::int32_t x, std::int32_t y, std::uint32_t scale, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t justify = 0,
                 bool pulse = false, bool grow = false) {
    Text out;
    out.text = std::move(t);
    out.x = x;
    out.y = y;
    out.scale = scale;
    out.r = r;
    out.g = g;
    out.b = b;
    out.justify = justify;
    out.pulse = pulse;
    out.grow = grow;
    return out;
}

inline void tone_rgb(Tone tone, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
    switch (tone) {
    case Tone::Good: r = 0x40, g = 0xc8, b = 0x48; break;
    case Tone::Bad: r = 0xd0, g = 0x40, b = 0x30; break;
    default: r = 0x9a, g = 0x9a, b = 0x9a; break;
    }
}

constexpr std::int32_t kRankX = 0x80;
constexpr std::int32_t kLettersX = 0xa8;
constexpr std::int32_t kLetterStep = 0x0e;
constexpr std::int32_t kValueX = 0x180;

constexpr std::int32_t kSplitShift = 0x48;     // the slice moves left this much when the splits are shown
constexpr std::int32_t kSplitGoalX = 0x148;
constexpr std::int32_t kSplitTimeX = 0x1b0;
constexpr std::int32_t kSplitDeltaX = 0x1f4;
constexpr std::int32_t kSplitTop = 0x5c;
constexpr std::int32_t kSplitStep = 0x0b;

inline std::vector<Text> lines(const Screen& s, bool extended_font_characters = false) {
    std::vector<Text> out;
    const std::int32_t shift = s.splits.empty() ? 0 : kSplitShift;
    out.push_back(text(s.title, 0x100, 0x1c, 0xc0, 0x96, 0x64, 0x19));
    out.push_back(text(s.result, 0x100, 0x34, 0x140, 0xe0, 0xe0, 0xe0));
    std::uint8_t r, g, b;
    if (s.entry) {
        out.push_back(text("NEW HIGH SCORE!  ENTER INITIALS", 0x100, 0x4c, 0xc0, 0xff, 0xc8, 0x30, 0, true));
    } else if (!s.status.empty()) {
        tone_rgb(s.status_tone, r, g, b);
        out.push_back(text(s.status, 0x100, 0x4c, 0xc0, r, g, b));
    }
    std::int32_t y = 0x60;
    for (const Row& row : s.rows) {
        const std::uint8_t rr = row.you ? 0xb6 : 0x7a, rg = row.you ? 0x84 : 0x7a, rb = row.you ? 0x24 : 0x7a;
        out.push_back(text("#" + std::to_string(row.rank), kRankX - shift, y, 0xb0, rr, rg, rb, 1, row.you && !s.entry));
        if (row.you && s.entry) {
            // the letter being changed is white, larger and pulses in size; the other two stay the row's orange (centred, so the growing letter keeps its place)
            for (int k = 0; k < 3; ++k) {
                const char c = s.letters[k];
                const bool at = k == s.cursor;
                out.push_back(text(std::string(1, c == ' ' ? '-' : c), kLettersX - shift + k * kLetterStep + kLetterStep / 2, y, at ? 0xd8 : 0xb0, at ? 0xff : rr, at ? 0xff : rg,
                                   at ? 0xff : rb, 0, false, at));
            }
        } else {
            out.push_back(text(row.initials, kLettersX - shift, y, 0xb0, rr, rg, rb, 1, row.you && !s.entry));
        }
        out.push_back(text(row.value, kValueX - shift, y, 0xb0, rr, rg, rb, 2, row.you && !s.entry));
        y += 0x0f;
    }
    std::int32_t sy = kSplitTop;
    for (const SplitLine& line : s.splits) {
        out.push_back(text("G" + std::to_string(line.goal + 1), kSplitGoalX, sy, 0x90, 0x96, 0x64, 0x19, 1));
        out.push_back(text(line.time, kSplitTimeX, sy, 0x90, 0xb0, 0xb0, 0xb0, 2));
        if (!line.delta.empty()) {
            tone_rgb(line.tone, r, g, b);
            out.push_back(text(line.delta, kSplitDeltaX, sy, 0x90, r, g, b, 2));
        }
        sy += kSplitStep;
    }
    // the notes: from 0xb0 a line each, raised (and then closer, never under 0x0a: a note is about 8 lines tall) when there are more than fit above the entry's key hint
    // (a CAREER competition's four, 2026-12-19: the last one sat on the hint)
    std::vector<const Note*> notes;
    for (const Note* note : {&s.vs_best, &s.vs_first}) {
        if (!note->text.empty()) {
            notes.push_back(note);
        }
    }
    for (const Note& note : s.career) {   // a CAREER run's goals and the level opened, before the highlights
        notes.push_back(&note);
    }
    const std::int32_t lowest = s.entry ? 0xca : 0xda;   // the last note's line
    const std::int32_t below_rows = 0x60 + static_cast<std::int32_t>(s.rows.size()) * 0x0f;
    std::int32_t step = 0x0e;
    y = 0xb0;
    if (notes.size() > 1) {
        const std::int32_t gaps = static_cast<std::int32_t>(notes.size()) - 1;
        y = std::min<std::int32_t>(y, lowest - gaps * step);
        if (y < below_rows) {
            y = below_rows;
            step = std::max<std::int32_t>(0x0a, (lowest - y) / gaps);
        }
    }
    for (const Note* note : notes) {
        tone_rgb(note->tone, r, g, b);
        out.push_back(text(note->text, 0x100 - shift, y, 0xa8, r, g, b));
        y += step;
    }
    y = std::max<std::int32_t>(y + 4, 0xcc);
    const std::int32_t last = s.entry ? 0xcc : 0xd8;   // the entry's key hint takes the bottom line
    for (const std::string& h : s.highlights) {
        if (y > last) {
            break;
        }
        out.push_back(text(h, 0x100 - shift, y, 0x98, 0x7a, 0x7a, 0x7a));
        y += 0x0c;
    }
    if (s.entry) {
        namespace fx = opentony::runtime::font_extensions;
        const std::string hint = extended_font_characters ? std::string{static_cast<char>(fx::kUpArrowCode), static_cast<char>(fx::kDownArrowCode)} + " LETTER   " +
                                                                std::string{static_cast<char>(fx::kLeftArrowCode), static_cast<char>(fx::kRightArrowCode)} + " MOVE   ACCEPT DONE"
                                                          : "UP DOWN LETTER   LEFT RIGHT MOVE   ACCEPT DONE";
        out.push_back(text(hint, 0x100, 0xd8, 0x88, 0x9a, 0x9a, 0x9a));
    }
    return out;
}

// ---- In-game High Scores (plans ArcadeMode.md A8): a mode's Top 10 on one level, left and right through the mode's levels ----------------------------------------
// The front end (FrontScreens status kStatusArcadeBoard) asks for the lines each frame with the level and its place in the mode's list; the pointer's arrows are
// PREV and NEXT at kBoardArrowLeftX / kBoardArrowRightX on kBoardArrowY (the front end's hit boxes use the same numbers).
constexpr int kBoardRows = 10;
constexpr std::int32_t kBoardArrowY = 0x36;
constexpr std::int32_t kBoardArrowLeftX = 0x50;
constexpr std::int32_t kBoardArrowRightX = 0x1b0;
constexpr std::int32_t kBoardArrowHalf = 0x18;   // the arrows' hit box: this far either side of the x, and 10 up and down of the y

inline sc::Board mode_board(int mode) {
    static constexpr sc::Board kBoards[] = {sc::Board::Combos, sc::Board::Scores, sc::Board::SpeedRunsCash, sc::Board::Competitions};
    return kBoards[mode >= 0 && mode < 4 ? mode : 1];
}

inline const char* mode_name(int mode) {
    static constexpr const char* kNames[] = {"FREE SKATE", "SINGLE SESSION", "SPEED RUN", "COMPETITION"};
    return kNames[mode >= 0 && mode < 4 ? mode : 1];
}

inline const char* board_label(int mode) {
    static constexpr const char* kLabels[] = {"BEST COMBOS", "TOP SCORES", "FASTEST TIMES", "BEST SCORES"};
    return kLabels[mode >= 0 && mode < 4 ? mode : 1];
}

struct BoardRow {
    std::string label;   // the summary's row name ("HIGHEST SCORE"); empty on a mode's board
    int rank = 0;
    std::string initials;
    std::string skater;
    std::string value;
    bool mine = false;
    int medal = 0;       // the summary: the loaded skater's medal, after the row's name (1 bronze .. 3 gold)
};

struct BoardView {
    std::string title;        // "HIGH SCORES  SPEED RUN"
    std::string level;        // "NY CITY"
    std::string place;        // "3 OF 5": the level's place in the mode's list
    std::string label;        // "FASTEST TIMES"
    std::vector<BoardRow> rows;
    std::string footer;       // the player's own best when it is below the ten, else empty
};

inline BoardView board_view(const std::vector<sc::Record>& file, int mode, int level, int index, int count, const std::string& mine, const std::string& rules = {}) {
    BoardView out;
    out.title = std::string("HIGH SCORES  ") + mode_name(mode);
    out.level = upper(sc::level_name(level));
    out.place = std::to_string(index + 1) + " OF " + std::to_string(count);
    out.label = board_label(mode) + (rules.empty() ? std::string() : "  " + upper(runtime::moves::tag_name(rules)));
    const sc::Board board = mode_board(mode);
    const std::vector<sc::Record> all = board_runs(file, level, board, rules);
    for (std::size_t k = 0; k < all.size(); ++k) {
        const sc::Record& r = all[k];
        const bool own = is_mine(r, mine);
        if (static_cast<int>(k) < kBoardRows) {
            BoardRow row;
            row.rank = static_cast<int>(k) + 1;
            row.initials = upper(r.initials);
            row.skater = upper(r.skater_name.empty() ? sc::skater_name(r.skater) : r.skater_name);
            row.value = value_text(r);
            row.mine = own;
            out.rows.push_back(row);
        } else if (own && out.footer.empty()) {
            bool shown = false;
            for (const BoardRow& row : out.rows) {
                shown = shown || row.mine;
            }
            if (!shown) {
                out.footer = k < static_cast<std::size_t>(kTopRows) ? "YOUR BEST  #" + std::to_string(k + 1) + "  " + value_text(r) : "YOUR BEST  " + value_text(r);   // below the 20th: no place, no count (2026-12-20)
            }
        }
    }
    return out;
}

// The summary (kSummaryMode, the in-game High Scores since 2026-12-12: the person found the modes' names confusing; PROGRESS > LEVELS since 2026-12-20): one
// level's best on each of the four boards, a row each, by what it measures. An empty board's row shows "---". The loaded skater's own (2026-12-20): `medal`, the
// competition medal (1 bronze .. 3 gold), after HIGHEST JUDGE SCORE; `goals` ("6 OF 10"), a CAREER GOALS row on a career level (empty: no row).
constexpr int kSummaryMode = 4;

inline BoardView summary_view(const std::vector<sc::Record>& file, int level, int index, int count, const std::string& mine, int medal = 0,
                              const std::string& goals = {}, const std::string& rules = {}) {
    static constexpr struct {
        const char* label;
        int mode;
    } kRows[] = {{"HIGHEST SCORE", 1}, {"HIGHEST COMBO", 0}, {"SPEED RUN", 2}, {"HIGHEST JUDGE SCORE", 3}};
    BoardView out;
    out.title = rules.empty() ? std::string("LEVELS") : "LEVELS  " + upper(runtime::moves::tag_name(rules));   // whose moves the bests are with
    out.level = upper(sc::level_name(level));
    out.place = std::to_string(index + 1) + " OF " + std::to_string(count);
    for (const auto& k : kRows) {
        BoardRow row;
        row.label = k.label;
        const std::vector<sc::Record> best = board_runs(file, level, mode_board(k.mode), rules);
        if (best.empty()) {
            row.value = "---";
        } else {
            const sc::Record& r = best.front();
            row.initials = upper(r.initials);
            row.skater = upper(r.skater_name.empty() ? sc::skater_name(r.skater) : r.skater_name);
            row.value = value_text(r);
            row.mine = is_mine(r, mine);
        }
        if (k.mode == 3) {
            row.medal = medal;
        }
        out.rows.push_back(row);
    }
    if (!goals.empty()) {
        BoardRow row;
        row.label = "CAREER GOALS";
        row.value = goals;
        row.mine = true;
        out.rows.push_back(row);
    }
    return out;
}

// a page's top: the title, the arrows with the page's name between them, the count under it (LEVELS, SKATERS)
inline void board_header(std::vector<Text>& out, const std::string& title, const std::string& name, bool extended_font_characters) {
    out.push_back(text(title, 0x100, 0x1a, 0xc0, 0x96, 0x64, 0x19));
    out.push_back(text(extended_font_characters ? std::string(1, static_cast<char>(opentony::runtime::font_extensions::kLeftArrowCode)) : "PREV",
                       kBoardArrowLeftX, kBoardArrowY, 0xa0, 0xb6, 0x84, 0x24));
    out.push_back(text(name, 0x100, kBoardArrowY, 0x140, 0xe0, 0xe0, 0xe0));
    out.push_back(text(extended_font_characters ? std::string(1, static_cast<char>(opentony::runtime::font_extensions::kRightArrowCode)) : "NEXT",
                       kBoardArrowRightX, kBoardArrowY, 0xa0, 0xb6, 0x84, 0x24));
}

inline std::vector<Text> board_lines(const BoardView& v, bool extended_font_characters = false) {
    std::vector<Text> out;
    board_header(out, v.title, v.level, extended_font_characters);
    if (!v.rows.empty() && !v.rows.front().label.empty()) {   // the summary
        out.push_back(text(extended_count_text(v.place, extended_font_characters), 0x100, 0x4c, 0x98, 0x7a, 0x7a, 0x7a));
        std::int32_t y = 0x68;
        for (const BoardRow& row : v.rows) {
            const std::uint8_t c = row.mine ? 0 : 0x7a;
            const std::uint8_t r = row.mine ? 0xb6 : c, g = row.mine ? 0x84 : c, b = row.mine ? 0x24 : c;
            out.push_back(text(row.label, 0x48, y, 0xa8, 0xe0, 0xe0, 0xe0, 1));
            out.back().medal = static_cast<std::uint8_t>(row.medal >= 1 && row.medal <= 3 ? row.medal : 0);
            out.push_back(text(extended_count_text(row.value, extended_font_characters), 0x1b8, y, 0xa8, r, g, b, 2, row.mine));
            if (!row.initials.empty()) {
                out.push_back(text(row.initials + "  " + row.skater, 0x1b8, y + 0x0e, 0x90, r, g, b, 2, row.mine));
            }
            y += v.rows.size() > 4 ? 0x1c : 0x20;   // a fifth row (CAREER GOALS): closer, the last ends at 0xd8
        }
        return out;
    }
    out.push_back(text(v.label + "   " + extended_count_text(v.place, extended_font_characters), 0x100, 0x4c, 0x98, 0x7a, 0x7a, 0x7a));
    if (v.rows.empty()) {
        out.push_back(text("NO SCORE YET", 0x100, 0x80, 0xc0, 0x9a, 0x9a, 0x9a));
        return out;
    }
    std::int32_t y = 0x60;
    for (const BoardRow& row : v.rows) {
        const std::uint8_t c = row.mine ? 0 : 0x7a;
        const std::uint8_t r = row.mine ? 0xb6 : c, g = row.mine ? 0x84 : c, b = row.mine ? 0x24 : c;
        out.push_back(text("#" + std::to_string(row.rank), 0x48, y, 0xa8, r, g, b, 1, row.mine));
        out.push_back(text(row.initials, 0x70, y, 0xa8, r, g, b, 1, row.mine));
        out.push_back(text(row.skater, 0xa8, y, 0x90, r, g, b, 1, row.mine));
        out.push_back(text(row.value, 0x1b8, y, 0xa8, r, g, b, 2, row.mine));
        y += 0x0e;
    }
    if (!v.footer.empty()) {
        out.push_back(text(extended_count_text(v.footer, extended_font_characters), 0x100, y + 4, 0x98, 0xb6, 0x84, 0x24));
    }
    return out;
}

}  // namespace opentony::kitdll::arcade_results
