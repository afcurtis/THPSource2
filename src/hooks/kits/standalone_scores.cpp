// The score file (docs/LAUNCHER.md, "Scores"): with OT_SCORES_FILE set, every finished career level run and single session is appended to it the moment the run ends,
// with no save. The rules are score_recorder.hpp's; this file reads the game's words for it and sets the two hooks of runtime/score_hooks.hpp. Unset, nothing is
// installed: the hooks stay null and the game runs retail's code with nothing more read.
#include "standalone_scores.hpp"

#include "arcade_results.hpp"
#include "score_recorder.hpp"
#include "standalone_stats.hpp"

#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/score_hooks.hpp"
#include "guest_arena.hpp"
#include "standalone_options.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include "win32_posix.h"
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace opentony::kitdll {

namespace {

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kStatus = 0x00561bfc;          // GStatus, the in-level front end's screen
constexpr std::uint32_t kPlace = 0x0052bf34;           // the place the last run went into, -1 none (the entry screen edits that row)
constexpr std::uint32_t kCheats = 0x0056a374;          // 17 entries of 4 bytes
constexpr std::uint32_t kPlayers = 0x00533f3c;         // the number of players
constexpr std::uint32_t kSecondPlayer = 0x0056a85c;    // the second player's object, 0 without one
constexpr std::uint32_t kInitials = 0x0056a408;        // the letters a new table row is given (H1 keeps the launcher's there)
constexpr std::uint32_t kHighScores = 0x00569ebc;      // 14 tables of 8 rows of 8 bytes: three letters, the character, the score

constexpr std::uint32_t kCurrentLevel = 0x0056a898;
constexpr std::uint32_t kFirstPlayer = 0x0056a858;     // the first player's skater object
constexpr std::uint32_t kSkaterSlot = 0x0056c584;      // the first player's slot: the character

constexpr std::uint32_t kStatusEntry = 0x2e;           // the high-score entry: the game edits a row's letters

void log_line(const std::string& line) {
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
}

bool g_checked = false;
std::unique_ptr<scores::Recorder> g_recorder;
bool g_in_game = false;                                // OT_SCORES_IN_GAME: the game's own tables show the file's runs
std::vector<scores::Entry> g_file_runs[opentony::scores::kLevelCount];   // each table's best file runs (score_recorder.hpp keep_run)

void keep_record(const opentony::scores::Record& record) {
    if (!opentony::scores::on_score_board(record)) {
        return;   // a speed run's or a competition's trick score is not a score run
    }
    if (const auto entry = scores::entry_of(record); entry && record.level >= 0 && record.level < opentony::scores::kLevelCount) {
        scores::keep_run(g_file_runs[record.level], *entry);
    }
}

// The 14 tables merged with the file's runs (score_recorder.hpp merge_table); only the bytes that differ are written. Never while a row is being edited or a run
// is held for its entry: the place word is set from the run's insert to the entry's accept. Retail's own writes (a new career's reset, a save's load) are seen
// here as tables that lack the file's runs, and they get them back at the next poll.
void fill_tables(std::uint32_t status, std::int32_t place) {
    if (!g_in_game || place != -1 || status == kStatusEntry || (g_recorder && g_recorder->has_pending())) {
        return;
    }
    int changed = 0;
    for (std::uint32_t t = 0; t < static_cast<std::uint32_t>(opentony::scores::kLevelCount); ++t) {
        if (g_file_runs[t].empty()) {
            continue;
        }
        scores::Table table;
        for (std::uint32_t k = 0; k < 8; ++k) {
            const std::uint32_t row = kHighScores + (t * 8 + k) * 8;
            for (std::uint32_t c = 0; c < 3; ++c) {
                table[k].letters[c] = static_cast<char>(retail<std::uint8_t>(row + c));
            }
            table[k].skater = retail<std::uint8_t>(row + 3);
            table[k].score = retail<std::uint32_t>(row + 4);
        }
        bool set_up = false;   // every table has scores from the boot's reset on; before it the image is zeros, and the reset would overwrite what was written
        for (const scores::Entry& e : table) {
            set_up = set_up || e.score != 0;
        }
        if (!set_up) {
            continue;
        }
        const scores::Table merged = scores::merge_table(table, g_file_runs[t]);
        for (std::uint32_t k = 0; k < 8; ++k) {
            if (merged[k] == table[k]) {
                continue;
            }
            const std::uint32_t row = kHighScores + (t * 8 + k) * 8;
            for (std::uint32_t c = 0; c < 3; ++c) {
                retail<std::uint8_t>(row + c) = static_cast<std::uint8_t>(merged[k].letters[c]);
            }
            retail<std::uint8_t>(row + 3) = merged[k].skater;
            retail<std::uint32_t>(row + 4) = merged[k].score;
            ++changed;
        }
    }
    if (changed != 0) {
        log_line("scores: " + std::to_string(changed) + " row" + (changed == 1 ? "" : "s") + " of the game's tables filled from the score file");
    }
}

// OT_SCORES_FILE as the wide string Windows has it (the install path may hold letters outside the code page)
std::wstring environment_wide(const wchar_t* name) {
    const DWORD length = GetEnvironmentVariableW(name, nullptr, 0);
    if (length <= 1) {
        return {};
    }
    std::wstring value(length, L'\0');
    const DWORD got = GetEnvironmentVariableW(name, value.data(), length);
    value.resize(got < length ? got : 0);
    return value;
}

bool cheat_on_now() {
    std::uint8_t table[4 * scores::kCheatCount];
    for (std::uint32_t k = 0; k < sizeof table; ++k) {
        table[k] = retail<std::uint8_t>(kCheats + k);
    }
    return scores::cheat_on(table);
}

std::string letters_at(std::uint32_t address) {
    std::string text;
    for (std::uint32_t k = 0; k < 3; ++k) {
        const char c = static_cast<char>(retail<std::uint8_t>(address + k));
        text += c == 0 ? ' ' : c;
    }
    return text;
}

void on_run_end(const runtime::scorehooks::RunEnd& run) {
    if (!g_recorder || thps4_active()) {   // (a THPS4 career run has no two minutes and its score is a goal's: on no board)
        return;
    }
    scores::RunEnd e;
    e.mode = run.mode;
    e.level = run.level;
    if (run.table != static_cast<std::uint32_t>(opentony::scores::kCustomParkLevel)) {
        // THPS1's levels in the THPS1 set (plans thps1.md T3), THPS3's and THPS4's in theirs (plans THPS3+4.md L5b): their own ids
        e.level = opentony::scores::set_level(runtime::host_options().level_set, run.level);
    } else if (runtime::host_options().arcade_park >= 0) {
        e.level = opentony::scores::kParkFirst + runtime::host_options().arcade_park;   // a pre-made park from Arcade's PARKS (L9): its own board, hidden by the launcher
    }
    e.table = run.table;
    e.place = run.place;
    e.score = run.score;
    e.skater = static_cast<std::int32_t>(run.skater);
    e.players = retail<std::uint32_t>(kPlayers) == 1 && retail<std::uint32_t>(kSecondPlayer) == 0 ? 1 : 2;
    e.cheat_on = cheat_on_now();
    e.initials = letters_at(kInitials);
    g_recorder->run_end(e, std::time(nullptr));
}

void on_entry_accepted(std::uint32_t table, std::int32_t place) {
    if (!g_recorder || place < 0 || place > 7 || table > 13) {
        return;
    }
    const std::string letters = letters_at(kHighScores + (static_cast<std::uint32_t>(place) + table * 8) * 8);
    g_recorder->accepted(table, place, letters);
    initials_entered(letters);   // the next entry, and the launcher's You > Initials, start from them
}

// An Arcade level list's TO BEAT line (host_options.hpp arcade_to_beat): the level's best on the mode's board, whoever set it,
// read from the score file again whenever it changed. Free skate is the Combo board, a single session the Scores board (career and single runs), a speed run the
// speed runs with the cash (Arcade's only kind), a competition the judges' totals.
// The score file's runs, read again whenever the file changed; null without OT_SCORES_FILE
const opentony::scores::File* score_file() {
    namespace sc = opentony::scores;
    static sc::File file;
    static std::filesystem::file_time_type stamp{};
    static bool loaded = false;
    const std::wstring name = environment_wide(L"OT_SCORES_FILE");
    if (name.empty()) {
        return nullptr;
    }
    const std::filesystem::path path(name);
    std::error_code error;
    const std::filesystem::file_time_type now = std::filesystem::last_write_time(path, error);
    if (!loaded || (!error && now != stamp)) {
        file = sc::load(path);
        stamp = error ? std::filesystem::file_time_type{} : now;
        loaded = true;
    }
    return &file;
}

std::string arcade_to_beat(int mode, int level) {
    namespace sc = opentony::scores;
    static int said = -1;
    if (said != mode * 100 + level) {
        said = mode * 100 + level;
        std::string what = mode == 4 && level >= 0 ? ": " + career_text(level) + ", " + career_cash_text(level) : "";
        if (mode == 3 && runtime::host_options().arcade_competition_medal != nullptr) {
            what = ": " + competition_text(level);
            std::replace(what.begin(), what.end(), '\n', '|');
        }
        std::printf("scores: arcade TO BEAT for mode %d, level %d%s\n", mode, level, what.c_str());
        std::fflush(stdout);
    }
    if (mode == 3 && runtime::host_options().arcade_competition_medal != nullptr) {
        // COMPETITION's ladder (2026-12-18): the level's best and medal (or what bronze needs), then the skater's medals and cash
        return competition_text(level);
    }
    if (mode == 4) {
        // CAREER (A11): the level's goals and what opens the next; after a newline the skater's career cash (front_update_late.cpp draws it as a second line)
        return (level >= 0 ? career_text(level) : std::string()) + "\n" + career_cash_text(level);
    }
    const sc::File* loaded = score_file();
    if (loaded == nullptr) {
        return {};
    }
    const sc::File& file = *loaded;
    static constexpr sc::Board kBoards[] = {sc::Board::Combos, sc::Board::Scores, sc::Board::SpeedRunsCash, sc::Board::Competitions};
    const sc::Board board = kBoards[mode >= 0 && mode < 4 ? mode : 1];
    const std::vector<sc::Record> all = arcade_results::board_runs(file.records, level, board);   // with the house rows (Score, Combo)
    if (all.empty()) {
        return "NO SCORE YET";
    }
    auto value = [](const sc::Record& r) {
        return r.mode == sc::Mode::Competition ? sc::judged_text(r.judged) : sc::is_speed_run(r.mode) ? sc::run_time(r.time_ms) : sc::thousands(r.score);
    };
    // the mode's own label and the level's best on the board, whoever set it: free skate BEST COMBO, a single session HIGH SCORE, a speed run BEST TIME, a competition BEST SCORE
    static constexpr const char* kLabels[] = {"BEST COMBO ", "HIGH SCORE ", "BEST TIME ", "BEST SCORE "};
    return kLabels[mode >= 0 && mode < 4 ? mode : 1] + value(all.front());
}

// ---- Arcade's results screen and free skate card (plans ArcadeMode.md A6; arcade_results.hpp) ----
std::optional<arcade_results::Screen> g_screen;
bool g_screen_card = false;

std::string trimmed(std::string text) {
    while (!text.empty() && text.back() == ' ') {
        text.pop_back();
    }
    return text;
}

void screen_open(const arcade_results::Input& given) {
    arcade_results::Input in = given;
    if (const int park = runtime::host_options().arcade_park; park >= 0 && opentony::scores::is_park(in.run.level) &&
        static_cast<std::size_t>(park) < runtime::host_options().park_names.size()) {
        in.level_title = runtime::host_options().park_names[static_cast<std::size_t>(park)];   // a pre-made park's board: its own name (L9)
    }
    const opentony::scores::File* file = score_file();
    g_screen = arcade_results::build(file != nullptr ? file->records : std::vector<opentony::scores::Record>{}, in);
    g_screen_card = in.card;
    std::string career;
    for (const arcade_results::Note& note : g_screen->career) {
        career += " | " + note.text;
    }
    log_line("scores: arcade results: " + g_screen->title + " | " + g_screen->result + " | " + g_screen->status + (g_screen->entry ? " | initials entry" : "") +
             (g_screen->splits.empty() ? "" : " | splits " + std::to_string(g_screen->splits.size()) + (g_screen->splits.front().delta.empty() ? "" : " first " + g_screen->splits.front().delta)) + career);
}

// A speed run ended before its last goal (pause END RUN): the screen, with no entry and nothing written, only when one of its goals beat the same goal of the
// player's fastest run (the person, 2026-12-13)
bool unfinished_speed_run_open() {
    SessionResult result;
    int total = 0;
    if (!speed_run_unfinished(result, total)) {
        return false;
    }
    const int level = opentony::scores::set_level(runtime::host_options().level_set, result.level);
    arcade_results::Input in;
    in.run = opentony::scores::make_record(result.cash ? opentony::scores::Mode::SpeedRunCash : opentony::scores::Mode::SpeedRun, level, result.skater,
                                           letters_at(kInitials), result.score, std::time(nullptr));
    in.run.time_ms = result.time_ms;
    in.run.splits = result.splits;
    in.recorded = false;
    in.cheat = result.cheat || cheat_on_now();
    in.unfinished = true;
    in.goals_total = total;
    in.mine = trimmed(letters_at(kInitials));
    stats_highlights(in.highlights);
    const opentony::scores::File* file = score_file();
    const arcade_results::Screen screen = arcade_results::build(file != nullptr ? file->records : std::vector<opentony::scores::Record>{}, in);
    if (in.cheat || !arcade_results::beats_best(screen)) {
        log_line("scores: arcade unfinished speed run: no goal beat your best, no results screen");
        return false;
    }
    screen_open(in);
    return true;
}

bool arcade_results_open() {
    if (!g_recorder) {
        return false;
    }
    if (!g_recorder->has_outcome()) {
        return runtime::host_options().speed_run && unfinished_speed_run_open();
    }
    const scores::Outcome outcome = *g_recorder->take_outcome();
    arcade_results::Input in;
    in.run = outcome.record;
    in.recorded = outcome.recorded;
    in.cheat = outcome.cheat;
    in.mine = trimmed(letters_at(kInitials));
    stats_highlights(in.highlights);
    if (outcome.record.mode == opentony::scores::Mode::Career) {
        // CAREER shows the game's own goals screen (0xb) before the end menu, not this board: the score is written now with the launcher's letters, no screen
        if (g_recorder) {
            g_recorder->release(in.mine);
        }
        log_line("scores: arcade CAREER run written silently (the goals screen replaces the results board)");
        return false;
    }
    if (outcome.record.mode == opentony::scores::Mode::Competition) {
        // the ladder's or a CAREER contest's medal, cash and the level it opened (false: none)
        competition_result(in.comp_medal, in.comp_best, in.comp_cash, in.comp_opened, in.comp_career, in.comp_new, in.comp_hint);
    }
    screen_open(in);
    return true;
}

bool arcade_card_open() {
    arcade_results::Highlights h;
    if (!g_recorder || !stats_highlights(h) || h.skated_ms < arcade_results::kCardMinMs) {
        return false;
    }
    const std::uint32_t player = retail<std::uint32_t>(kFirstPlayer);
    const int skater = player != 0 ? static_cast<int>(retail<std::uint32_t>(player + 0x2cc0)) : static_cast<int>(retail<std::uint32_t>(kSkaterSlot));
    arcade_results::Input in;
    in.card = true;
    int level = static_cast<int>(retail<std::uint32_t>(kCurrentLevel));
    level = level == opentony::scores::kCustomParkLevel && runtime::host_options().arcade_park >= 0 ? opentony::scores::kParkFirst + runtime::host_options().arcade_park
                                                                                                     : opentony::scores::set_level(runtime::host_options().level_set, level);
    in.run = opentony::scores::make_record(opentony::scores::Mode::Combo, level, skater, letters_at(kInitials),
                                           h.best_combo, std::time(nullptr));
    in.run.tricks = static_cast<int>(h.best_combo_tricks);
    in.cheat = h.cheat || cheat_on_now();
    in.recorded = h.best_combo > 0 && !in.cheat;
    in.mine = trimmed(letters_at(kInitials));
    in.highlights = h;
    screen_open(in);
    return true;
}

void arcade_results_lines(std::vector<runtime::HostOptions::ArcadeText>& out) {
    out.clear();
    if (!g_screen) {
        return;
    }
    const bool extended = runtime::host_options().extended_font_characters;
    for (const arcade_results::Text& t : arcade_results::lines(*g_screen, extended)) {
        runtime::HostOptions::ArcadeText a;
        a.text = arcade_results::extended_count_text(t.text, extended);
        a.x = t.x;
        a.y = t.y;
        a.scale = t.scale;
        a.r = t.r;
        a.g = t.g;
        a.b = t.b;
        a.justify = t.justify;
        a.pulse = t.pulse;
        a.grow = t.grow;
        out.push_back(std::move(a));
    }
}

// In-game High Scores (A8): a level's best on each board (the summary), or a mode's Top 10 on a level, read from the score file (again when it changed)
void arcade_board_lines(int mode, int level, int index, int count, std::vector<runtime::HostOptions::ArcadeText>& out) {
    out.clear();
    const opentony::scores::File* file = score_file();
    const std::vector<opentony::scores::Record> none;
    const std::vector<opentony::scores::Record>& records = file != nullptr ? file->records : none;
    const arcade_results::BoardView view = mode == arcade_results::kSummaryMode
                                               ? arcade_results::summary_view(records, level, index, count, trimmed(letters_at(kInitials)), progress_medal(level),
                                                                              progress_goals(level))
                                               : arcade_results::board_view(records, mode, level, index, count, trimmed(letters_at(kInitials)));
    static int said = -1;
    if (said != mode * 100 + level) {
        said = mode * 100 + level;
        log_line("scores: arcade board " + view.title + " | " + view.level + " | " + view.place + " | " + std::to_string(view.rows.size()) + " rows" +
                 (view.rows.empty() ? "" : " | #1 " + view.rows.front().initials + " " + view.rows.front().value));
    }
    for (const arcade_results::Text& t : arcade_results::board_lines(view, runtime::host_options().extended_font_characters)) {
        runtime::HostOptions::ArcadeText a;
        a.text = t.text;
        a.x = t.x;
        a.y = t.y;
        a.scale = t.scale;
        a.r = t.r;
        a.g = t.g;
        a.b = t.b;
        a.justify = t.justify;
        a.pulse = t.pulse;
        a.medal = t.medal;
        out.push_back(std::move(a));
    }
}

// the initials entry is open: the front end's letter and cursor sounds play only then (2026-12-20: they played with no entry to change)
bool arcade_results_entry() { return g_screen && g_screen->entry; }

int g_screen_frames = 0;
bool arcade_results_input(int letter, int cursor, bool done) {
    if (!g_screen) {
        return true;
    }
    ++g_screen_frames;
    if (g_screen->entry && (letter != 0 || cursor != 0)) {
        arcade_results::letter_step(*g_screen, letter);
        if (cursor != 0) {
            arcade_results::cursor_step(*g_screen, cursor);
        }
        log_line("scores: arcade initials '" + arcade_results::letters(*g_screen) + "', letter " + std::to_string(g_screen->cursor + 1));
    }
    if (!done) {
        return false;
    }
    const std::string letters = g_screen->entry ? arcade_results::letters(*g_screen) : std::string();
    if (!letters.empty()) {
        initials_entered(letters);   // the next entry, and the launcher's You > Initials, start from them
    }
    if (g_screen_card) {
        if (!letters.empty()) {
            g_recorder->set_combo_initials(letters);   // the visit's combo line, written when the visit closes
        }
    } else {
        // a single session the game placed in its own table of eight: that row gets the letters too
        const std::int32_t place = static_cast<std::int32_t>(retail<std::uint32_t>(kPlace));
        const auto& held = g_recorder->held();
        if (!letters.empty() && held && place >= 0 && place < 8 && opentony::scores::on_score_board(*held) && held->level >= 0 && held->level < 14) {
            const std::uint32_t row = kHighScores + (static_cast<std::uint32_t>(place) + static_cast<std::uint32_t>(held->level) * 8) * 8;
            for (std::uint32_t k = 0; k < 3; ++k) {
                retail<std::uint8_t>(row + k) = static_cast<std::uint8_t>(letters[k]);
            }
        }
        g_recorder->release(letters);
    }
    log_line("scores: arcade results closed" + (letters.empty() ? std::string() : " ('" + letters + "')") + " after " + std::to_string(g_screen_frames) + " frames");
    g_screen_frames = 0;
    g_screen.reset();
    return true;
}

void install() {
    g_checked = true;
    const std::wstring file = environment_wide(L"OT_SCORES_FILE");
    if (file.empty()) {
        return;
    }
    g_recorder = std::make_unique<scores::Recorder>(std::filesystem::path(file), log_line, keep_record);
    g_recorder->set_speed_run(runtime::host_options().speed_run || game_options().quick_mode == QuickMode::SpeedRun);
    runtime::scorehooks::hooks().run_end = on_run_end;
    runtime::scorehooks::hooks().entry_accepted = on_entry_accepted;
    if (runtime::host_options().arcade) {
        runtime::host_options().arcade_to_beat = arcade_to_beat;
        g_recorder->set_hold(true);
        runtime::host_options().arcade_results_open = arcade_results_open;
        runtime::host_options().arcade_card_open = arcade_card_open;
        runtime::host_options().arcade_results_lines = arcade_results_lines;
        runtime::host_options().arcade_results_input = arcade_results_input;
        runtime::host_options().arcade_results_entry = arcade_results_entry;
        runtime::host_options().arcade_board_lines = arcade_board_lines;
    }
    std::atexit([] { scores_shutdown(); });   // ExitProcess runs the DLL's exit list: a run still held for its initials is written
    log_line("scores: recording finished runs (OT_SCORES_FILE)");
    const char* in_game = std::getenv("OT_SCORES_IN_GAME");
    g_in_game = in_game != nullptr && *in_game != '\0' && std::strcmp(in_game, "0") != 0;
    if (g_in_game) {
        const opentony::scores::File runs = opentony::scores::load(std::filesystem::path(file));   // once: this session's runs are added as they are written
        for (const opentony::scores::Record& record : runs.records) {
            keep_record(record);
        }
        log_line("scores: the game's tables show the file's runs (" + std::to_string(runs.records.size()) + " read, " + std::to_string(runs.bad_lines) +
                 " lines left out)");
    }
}

}  // namespace

void scores_each_poll() {
    if (!g_checked) {
        install();
    }
    if (g_recorder) {
        const std::uint32_t status = retail<std::uint32_t>(kStatus);
        const std::int32_t place = static_cast<std::int32_t>(retail<std::uint32_t>(kPlace));
        g_recorder->poll(status, place, cheat_on_now());
        fill_tables(status, place);
    }
}

void scores_shutdown() {
    if (g_recorder) {
        g_recorder->shutdown();
    }
}

bool scores_cheat_on() { return cheat_on_now(); }

void scores_combo(int level, int skater, std::int64_t points, int tricks) {
    if (!g_checked) {
        install();
    }
    if (!g_recorder || level < 0 || level >= opentony::scores::kBoardLevelCount || points <= 0) {   // the stats collector's ids: THPS1's 14..22, THPS3's and THPS4's 23..39 too
        return;
    }
    opentony::scores::Record record =
        opentony::scores::make_record(opentony::scores::Mode::Combo, level, skater, letters_at(kInitials), points, std::time(nullptr));
    record.tricks = tricks;
    g_recorder->combo(record);
}

bool scores_recording() { return g_recorder != nullptr; }

std::string competition_best_text(int level, std::uint32_t skater) {
    namespace sc = opentony::scores;
    const sc::File* file = score_file();
    if (file == nullptr) {
        return {};
    }
    const auto trim = [](std::string text) {
        while (!text.empty() && text.back() == ' ') {
            text.pop_back();
        }
        return text;
    };
    const std::string mine = trim(letters_at(kInitials));
    const int id = sc::as_thps1(level);
    int best = -1;
    for (const sc::Record& r : file->records) {
        const std::string initials = trim(r.initials);
        if (r.mode == sc::Mode::Competition && r.level == id && r.skater == static_cast<int>(skater) && initials == mine && r.judged > best) {
            best = r.judged;
        }
    }
    return best < 0 ? std::string() : sc::judged_text(best);
}

std::filesystem::path scores_file_path() {
    const std::wstring file = environment_wide(L"OT_SCORES_FILE");
    return file.empty() ? std::filesystem::path{} : std::filesystem::path(file);
}

std::filesystem::path scores_folder() {
    const std::wstring file = environment_wide(L"OT_SCORES_FILE");
    return file.empty() ? std::filesystem::path{} : std::filesystem::path(file).parent_path();
}

void scores_set_speed_run(bool on) {
    if (g_recorder) {
        g_recorder->set_speed_run(on);
    }
}

void scores_session(const SessionResult& result) {
    if (!g_checked) {
        install();
    }
    if (!g_recorder) {
        return;
    }
    const bool speed_run = result.time_ms >= 0;
    const opentony::scores::Mode mode = !speed_run ? opentony::scores::Mode::Competition : result.cash ? opentony::scores::Mode::SpeedRunCash : opentony::scores::Mode::SpeedRun;
    const int level = opentony::scores::set_level(runtime::host_options().level_set, result.level);
    opentony::scores::Record record = opentony::scores::make_record(mode, level, result.skater, letters_at(kInitials), result.score, std::time(nullptr));
    record.time_ms = result.time_ms;
    record.judged = result.judged;
    record.medal = result.medal;
    record.splits = result.splits;
    g_recorder->session(record, result.cheat || cheat_on_now());
}

}  // namespace opentony::kitdll
