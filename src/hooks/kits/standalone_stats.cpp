// The stats file (docs/LAUNCHER.md, "Stats"; the Stats plan, S3): with OT_STATS_FILE set, each visit to a level is appended to it. The rules are
// stats_collector.hpp's; this file only reads the game's words into a Sample at every input poll. It never writes a game word and never calls a game function.
// Unset, nothing is installed and nothing is read.
#include "standalone_stats.hpp"

#include "standalone_new_skaters.hpp"
#include "standalone_options.hpp"  // speed_run_cash_taken: a speed run's cash, given back to the record, still counts here
#include "standalone_moves.hpp"
#include "standalone_gaps.hpp"
#include "standalone_scores.hpp"   // scores_combo: a visit's biggest combo goes on the score file's combo board
#include "standalone_trophies.hpp"  // the trophies earned in play: fed by the collector
#include "stats_collector.hpp"

#include "guest_arena.hpp"
#include "kit_bridge.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/ride.hpp"
#include "../../runtime/gap_hooks.hpp"
#include "../../runtime/level_set.hpp"   // kWindow: the THPS1 set's gap names
#include "../../runtime/park_extended.hpp"   // in_gap_rows: the gaps of a park

#ifdef _WIN32
#include <windows.h>
#else
#include "win32_posix.h"
#endif

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <algorithm>
#include <set>
#include <vector>
#include <utility>
#include <string>

namespace opentony::kitdll {

namespace {

template <typename T>
T retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kLoopExit = 0x0056a8d0;        // the level loop's exit code: 0 while it runs, 7 while a level loads
constexpr std::uint32_t kPlayerOne = 0x0056a858;       // the players' objects (stale in the shell and during a load)
constexpr std::uint32_t kPlayers = 0x00533f3c;
constexpr std::uint32_t kMode = 0x00533f38;
constexpr std::uint32_t kDemo = 0x00561990;            // byte
constexpr std::uint32_t kReplay = 0x0056e5d8;
constexpr std::uint32_t kNet = 0x006a3b21;             // byte
constexpr std::uint32_t kStatus = 0x00561bfc;
constexpr std::uint32_t kPaused = 0x00561c04;
constexpr std::uint32_t kPause2 = 0x0056a8e0;
constexpr std::uint32_t kSimulationTime = 0x0056e320;
constexpr std::uint32_t kLevel = 0x0056a898;
constexpr std::uint32_t kCustomPark = 0x005614c4;      // byte
constexpr std::uint32_t kCheats = 0x0056a374;          // 17 entries of 4 bytes

constexpr std::uint32_t kSkaterCharacter = 0x2cc0;
constexpr std::uint32_t kSkaterLanded = 0x172;
constexpr std::uint32_t kSkaterBailed = 0x174;
constexpr std::uint32_t kSkaterPosition = 0x08;      // three dwords, Q12 world units, y down
constexpr std::uint32_t kSkaterVelocity = 0x4c;      // three dwords, Q12 units per 30 Hz frame
constexpr std::uint32_t kSkaterManual = 0x2dd4;      // 1 manual, 2 nose manual
constexpr std::uint32_t kSkaterBailing = 0x2f64;     // not 0 from a bail until the skater is up
constexpr std::uint32_t kSkaterState = 0x30b8;       // the physics state (the plan's S1 table)
constexpr std::uint32_t kSkaterStackCount = 0x2858;  // the trick stack's entries (S5; the HUD panel's count, mirrored)
constexpr std::uint32_t kSkaterStack = 0x918;        // the panel (+0x168) + 0x7b0: entries of 0x28 bytes
constexpr std::uint32_t kStackEntrySize = 0x28;
constexpr std::uint32_t kEntryKind = 0x10;
constexpr std::uint32_t kEntrySwitch = 0x1c;
constexpr std::uint32_t kSkaterBestComboTricks = 0x176;   // u16
constexpr std::uint32_t kSkaterBestCombo = 0x178;
constexpr std::uint32_t kSkaterScore = 0x16c;             // the run's score
constexpr std::uint32_t kSkaterBestComboText = 0x17c;     // three 0x64-byte lines
constexpr std::uint32_t kSkaterPerfect = 0x3078;
constexpr std::uint32_t kSkaterSloppy = 0x307c;
constexpr std::uint32_t kCareerRecords = 0x00568a6c;      // a character's career record, 0x104 bytes: +0x04 all cash earned
constexpr std::uint32_t kCareerRecordSize = 0x104;
constexpr std::uint32_t kCareerRecordStats = 0x38;    // its ten stat bytes, 0..10 (runtime/skater_stats.cpp profile_value reads them, times ten)
constexpr std::uint32_t kSkaterStatBonus = 0x29f8;    // the skater's own: ten shorts on top of them, in tenths: the best owned deck's (init_stats)
constexpr std::uint32_t kStatOverride = 0x0056b7f4;   // every stat is this level when it is not 0
constexpr std::uint32_t kSkaterSpecial = 0x2f70;      // the special meter while it is full (S12): its bits above the low 12
constexpr std::uint32_t kGoalsGot = 0x0055fd7c;       // career: a bit per goal got this level (Career::count_things clears it at the level's start)
constexpr std::uint32_t kLevelTable = 0x0053c1f8;     // the static level table: 0x1ac a level, ten goal rows of 0x18 from +0xb8, +0x10 the goal's text
constexpr std::uint32_t kLevelStride = 0x1ac;
constexpr std::uint32_t kGoalRows = 0xb8;
constexpr std::uint32_t kGoalStride = 0x18;
constexpr std::uint32_t kGoalText = 0x10;
constexpr std::uint32_t kSkaterReach = 0x3300;         // the skater object is read up to here

bool g_checked = false;
std::unique_ptr<statscol::Collector> g_collector;

void log_line(const std::string& line) {
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
}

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

// The game's gap checklist (Options > Gaps, options_gaps.cpp) asks here whether a gap was found: the stats file's gaps (stats::gaps_found, by level and name
// without case, as the launcher's level page counts them), so the checklist is the same in every save and a new career starts with the gaps already found.
// The file is read again when its size or time changed (a visit written since). The career saves (Saves\*.SAV, career_saves.hpp) count too, as in the launcher's
// Progress: read at the start and at each level's load, never in play and never written; the running career's own bits are not read (they are set before a line lands).
std::filesystem::path g_stats_path;
std::uintmax_t g_gaps_size = static_cast<std::uintmax_t>(-1);
std::filesystem::file_time_type g_gaps_time{};
std::set<std::pair<int, std::string>> g_gaps;
stats::SkaterGaps g_skater_gaps;   // the same, by who landed them (PROGRESS)

std::set<std::pair<int, std::string>> g_gaps_now;   // landed in this run, before the file has them (a visit is written at its checkpoints)

std::pair<int, std::string> gap_key(std::int32_t level, const std::string& name) { return {level, stats::detail::lower(stats::gap_case(name))}; }

std::set<std::pair<int, std::string>> g_gaps_saved;   // the career saves' gaps

void read_saved_gaps() {
    std::filesystem::path folder(environment_wide(L"OPENTONY_SAVES_DIR"));
    if (folder.empty()) {
        folder = g_stats_path.parent_path();
    }
    std::set<std::pair<int, std::string>> found;
    for (const stats::GapFound& g : stats::saved_gaps(stats::load_career_saves(folder))) {
        found.insert(gap_key(g.level, g.name));
    }
    if (found != g_gaps_saved) {
        g_gaps_saved = std::move(found);
        log_line("options: stats: " + std::to_string(g_gaps_saved.size()) + " gaps found in the career saves");
    }
}

void read_gaps() {
    std::error_code ec;
    const auto size = std::filesystem::file_size(g_stats_path, ec);
    const auto time = ec ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(g_stats_path, ec);
    if (!ec && (size != g_gaps_size || time != g_gaps_time)) {
        g_gaps_size = size;
        g_gaps_time = time;
        g_gaps.clear();
        const std::vector<stats::Visit> visits = stats::load(g_stats_path).visits;
        for (const stats::GapFound& g : stats::gaps_found(visits)) {
            g_gaps.emplace(g.level, stats::detail::lower(g.name));
        }
        g_skater_gaps = stats::gaps_by_skater(visits);
    }
}

}  // namespace

std::pair<int, int> stats_game_gaps(int skater, int game) {
    if (g_stats_path.empty()) {
        return {0, 0};
    }
    level_set_gap_names();
    read_gaps();
    const stats::GapShare share = stats::game_gaps(g_skater_gaps, skater, game);
    return {share.found, share.total};
}

namespace {

bool gap_found(std::int32_t level, const char* name) {
    read_gaps();
    const auto key = gap_key(level, name != nullptr ? name : "");
    return g_gaps.count(key) != 0 || g_gaps_saved.count(key) != 0 || g_gaps_now.count(key) != 0;
}

// "NEW GAP!" when a landed line (no cheat in the visit) has a gap neither the file, a career save nor this run had on that level, with Display > HUD's New gap message on
// (OT_NEW_GAP=1; unset, every gate: none, as retail, which has no such message), in the message layer (Mess_AddMessage) with programs of our own:
//     NEW GAP! 12/38     (gold, the smaller of the game's sizes)
//     KINK RAIL          (white, smaller; a long name on two lines, at a space)
// centred in the upper part of the picture, clear of the skater and the trick string. The game's gap and letter pop (0x00534ec8: 1.5x, then 1x at y 90 for
// a third of a second) was too big and too quick to read a name in: these grow in a little, hold three and a half seconds and shrink away.
// The count is the gaps of the level's list in the file, the career saves and this run, as the launcher's level page counts them, out of the checklist's total
// (stats::level_gap_total; THPS3's and THPS4's names come with the level set, standalone_level_set.cpp). The career has every gap given at its completion, before the line lands, so the save cannot say it is new.
constexpr std::uint32_t kMessFontLoaded = 0x0056ab0c;   // byte: the message layer's font is loaded
constexpr std::uint32_t kMessDeleteByText = 0x004736c0; // Mess_DeleteByText(text)
constexpr std::uint32_t kMessAddMessage = 0x004736f0;   // Mess_AddMessage(text, program, stacked, x, y)
constexpr std::size_t kNewGapLines = 3;                 // the count line and up to two of the name
constexpr std::size_t kNewGapLineBytes = 48;
constexpr std::size_t kNewGapLineChars = 32;            // a name line's most characters at the name's size
constexpr std::uint32_t kStepSize = 0x20;               // a program step (frontend_mess.hpp has its layout)
constexpr std::uint32_t kSteps = 4;
constexpr std::int16_t kNewGapX = 256;                  // the middle of the layer's 512 x 240
constexpr std::int16_t kNewGapY = 70;                   // the count line
constexpr std::int16_t kNewGapNameY = 85;               // the first line of the name
constexpr std::int16_t kNewGapLineGap = 12;
constexpr std::uint16_t kHeadScale = 0xb0;              // 0x100 is the game's gap messages' size
constexpr std::uint16_t kNameScale = 0x90;
constexpr std::uint16_t kHoldTicks = 105;               // 30 Hz message ticks: three and a half seconds
bool g_new_gap_message = false;
std::uint32_t g_new_gap_text[kNewGapLines] = {};
std::uint32_t g_head_program = 0;
std::uint32_t g_name_program = 0;

void put16(volatile std::uint8_t* at, std::uint32_t offset, std::uint16_t value) {
    at[offset] = static_cast<std::uint8_t>(value & 0xff);
    at[offset + 1] = static_cast<std::uint8_t>(value >> 8);
}

void write_step(std::uint32_t address, std::uint16_t duration, std::uint16_t scale_from, std::uint16_t scale_to, const std::uint8_t (&rgb)[3], std::int8_t next) {
    volatile std::uint8_t* step = arena::host<volatile std::uint8_t>(address);
    for (std::uint32_t k = 0; k < kStepSize; ++k) {
        step[k] = 0;
    }
    put16(step, 0x00, duration);
    step[0x02] = 1;   // (as in every retail program)
    step[0x03] = 0;   // centred, as the game's pop
    put16(step, 0x04, scale_from);
    put16(step, 0x06, scale_to);
    for (std::uint32_t k = 0; k < 3; ++k) {
        step[0x08 + k] = rgb[k];
        step[0x0b + k] = rgb[k];
    }
    put16(step, 0x12, static_cast<std::uint16_t>(kNewGapX));
    put16(step, 0x16, static_cast<std::uint16_t>(kNewGapX));   // y is 0: each line's own comes with Mess_AddMessage
    step[0x1e] = static_cast<std::uint8_t>(next);
}

// grow from nothing past the size, settle, hold, shrink away
std::uint32_t make_program(std::uint16_t scale, const std::uint8_t (&rgb)[3]) {
    const std::uint32_t program = arena::heap_allocate(kStepSize * kSteps);
    if (program == 0) {
        return 0;
    }
    const std::uint16_t over = static_cast<std::uint16_t>(scale * 6 / 5);
    write_step(program + 0 * kStepSize, 4, 0, over, rgb, 1);
    write_step(program + 1 * kStepSize, 3, over, scale, rgb, 1);
    write_step(program + 2 * kStepSize, kHoldTicks, scale, scale, rgb, 1);
    write_step(program + 3 * kStepSize, 8, scale, 0, rgb, 0);
    return program;
}

// the gap's name in the message's capitals, on at most two lines broken at a space
std::vector<std::string> new_gap_name_lines(const std::string& name) {
    std::string shown = stats::shown_name(name);
    for (char& c : shown) {
        c = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
    }
    std::vector<std::string> lines;
    std::string rest = shown;
    while (!rest.empty() && lines.size() < kNewGapLines - 1) {
        if (rest.size() <= kNewGapLineChars || lines.size() == kNewGapLines - 2) {
            lines.push_back(rest.substr(0, kNewGapLineBytes - 1));
            break;
        }
        std::size_t cut = rest.rfind(' ', kNewGapLineChars);
        if (cut == std::string::npos || cut == 0) {
            cut = rest.find(' ');
        }
        if (cut == std::string::npos) {
            lines.push_back(rest.substr(0, kNewGapLineBytes - 1));
            break;
        }
        lines.push_back(rest.substr(0, cut));
        rest = rest.substr(cut + 1);
    }
    return lines;
}

int gaps_on_level(std::int32_t level) {
    int count = 0;
    for (const stats::GapFound& g : stats::level_gaps({}, level)) {
        const auto key = gap_key(level, g.name);
        count += g_gaps.count(key) != 0 || g_gaps_saved.count(key) != 0 || g_gaps_now.count(key) != 0 ? 1 : 0;
    }
    return count;
}

void show_new_gap(int found, int total, const std::string& name);
void say_in_play(const std::string& head, const std::string& name);

void gap_landed(std::int32_t level, const std::string& name) {
    const int total = stats::level_gap_total(level);
    if (total == 0 || !stats::gap_counts(level, name)) {
        return;   // the park and the levels with no checklist; on an imported level, a gap that is not on its list
    }
    read_gaps();
    const auto key = gap_key(level, name);
    if (key.second.empty() || g_gaps.count(key) != 0 || g_gaps_saved.count(key) != 0 || !g_gaps_now.insert(key).second) {
        return;
    }
    const int found = std::min(gaps_on_level(level), total);
    log_line("options: stats: new gap '" + name + "' (" + std::to_string(found) + "/" + std::to_string(total) + ")");
    show_new_gap(found, total, name);
}

void show_new_gap(int found, int total, const std::string& name) {
    if (g_new_gap_message && !runtime::host_options().hide_hud) {
        say_in_play("NEW GAP! " + std::to_string(found) + "/" + std::to_string(total), name);
    }
}

// two or three lines in the middle of the picture, in the game's message letters: a gold one, and the name
void say_in_play(const std::string& head, const std::string& name) {
    if (retail<std::uint8_t>(kMessFontLoaded) == 0) {
        return;
    }
    if (g_head_program == 0) {
        static constexpr std::uint8_t kGold[3] = {0xff, 0xc8, 0x30};
        static constexpr std::uint8_t kWhite[3] = {0xff, 0xff, 0xff};
        g_head_program = make_program(kHeadScale, kGold);
        g_name_program = make_program(kNameScale, kWhite);
        if (g_head_program == 0 || g_name_program == 0) {
            g_head_program = 0;
            return;
        }
    }
    std::vector<std::string> lines{head};
    for (std::string& line : new_gap_name_lines(name)) {
        lines.push_back(std::move(line));
    }
    for (std::uint32_t& text : g_new_gap_text) {
        if (text == 0) {
            text = arena::heap_allocate(kNewGapLineBytes);
            if (text == 0) {
                return;
            }
            arena::host<volatile char>(text)[0] = 0;
        }
        call_native_or_seam(kMessDeleteByText, {text});   // a message still up from the gap before
    }
    for (std::size_t k = 0; k < lines.size() && k < kNewGapLines; ++k) {
        volatile char* at = arena::host<volatile char>(g_new_gap_text[k]);
        const std::size_t n = std::min(lines[k].size(), kNewGapLineBytes - 1);
        for (std::size_t c = 0; c < n; ++c) {
            at[c] = lines[k][c];
        }
        at[n] = 0;
        const std::int32_t y = k == 0 ? kNewGapY : kNewGapNameY + static_cast<std::int32_t>(k - 1) * kNewGapLineGap;
        call_native_or_seam(kMessAddMessage, {g_new_gap_text[k], k == 0 ? g_head_program : g_name_program, 0, 0, static_cast<std::uint32_t>(y)});
    }
}

void install() {
    g_checked = true;
    const std::wstring file = environment_wide(L"OT_STATS_FILE");
    if (file.empty()) {
        if (!environment_wide(L"OT_TROPHIES").empty()) {
            log_line("trophies: none can be earned without the stats file (OT_STATS_FILE)");
        }
        return;
    }
    g_collector = std::make_unique<statscol::Collector>(std::filesystem::path(file), log_line, std::time(nullptr));
    g_collector->set_combo_sink([](std::int32_t level, std::int32_t skater, std::int64_t points, std::uint32_t tricks) {
        scores_combo(level, skater, points, static_cast<int>(tricks));
    });
    opentony::scores::zero_stats_in_play = [] { return g_collector && g_collector->zero_stats(); };
    g_stats_path = std::filesystem::path(file);
    read_saved_gaps();
    g_new_gap_message = environment_wide(L"OT_NEW_GAP") == L"1";
    opentony::runtime::gaphooks::hooks().gap_found = gap_found;
    g_collector->set_gap_sink(gap_landed);
    trophies_install(*g_collector);   // nothing without OT_TROPHIES
    std::atexit([] { stats_shutdown(); });   // ExitProcess runs the DLL's exit list: a visit still open is written
    log_line("options: stats: " + std::string(reinterpret_cast<const char*>(std::filesystem::path(file).u8string().c_str())) + " (visits to a level are appended)");
}

bool cheat_on_now() {
    std::uint8_t table[4 * scores::kCheatCount];
    for (std::uint32_t k = 0; k < sizeof table; ++k) {
        table[k] = retail<std::uint8_t>(kCheats + k);
    }
    return scores::cheat_on(table);
}

// the player's address is trusted only inside the game's image and heap, with the whole object before the arena's top
bool plausible_object(std::uint32_t address) { return address >= 0x00400000u && address < 0x7ff00000u - kSkaterReach; }

// Whether the skater rides with nothing at all: what profile_value makes a stat of, for one player. The bonus of a full special meter is a trick's to earn, no stat
bool zero_stats_now(std::uint32_t player, std::int32_t row) {
    if (row < 0 || row >= 20 || retail<std::uint32_t>(kStatOverride) != 0) {
        return false;
    }
    const std::uint32_t stats = kCareerRecords + static_cast<std::uint32_t>(row) * kCareerRecordSize + kCareerRecordStats;
    for (std::uint32_t k = 0; k < 10; ++k) {
        if (static_cast<std::int8_t>(retail<std::uint8_t>(stats + k)) > 0 || retail<std::int16_t>(player + kSkaterStatBonus + 2 * k) > 0) {
            return false;
        }
    }
    return true;
}

// The trick stack and the best combo's text of the player at one poll (S5). Reads only.
class GuestStack final : public statscol::StackReader {
public:
    explicit GuestStack(std::uint32_t player) : player_(player) {}
    statscol::StackEntry entry(std::uint32_t index) const override {
        const std::uint32_t at = player_ + kSkaterStack + index * kStackEntrySize;
        statscol::StackEntry e;
        e.name_ptr = retail<std::uint32_t>(at);
        e.kind = retail<std::int32_t>(at + kEntryKind);
        e.switched = retail<std::uint32_t>(at + kEntrySwitch) != 0;
        return e;
    }
    void name(std::uint32_t name_ptr, char* out, std::size_t size) const override {
        // a name in the image (0x0532cd24 "BS Boardslide"), the heap (the trick set's strings) or the THPS1 set's data window (its gap list's names,
        // runtime/level_set.hpp kWindow, once committed); anything else is not followed
        std::size_t n = 0;
        const bool in_window = level_set_window_committed() && name_ptr >= runtime::level_set::kWindow &&
                               name_ptr + size <= runtime::level_set::kWindow + runtime::level_set::kWindowSize;
        if ((name_ptr >= 0x00400000u && name_ptr < 0x7ff00000u - size) || in_window || runtime::park_extended::in_gap_rows(name_ptr)) {
            for (; n + 1 < size; ++n) {
                const char c = static_cast<char>(retail<std::uint8_t>(name_ptr + static_cast<std::uint32_t>(n)));
                if (c == 0) {
                    break;
                }
                out[n] = static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
            }
        }
        out[n] = 0;
    }
    void best_combo_text(char* out, std::size_t size) const override {
        for (std::size_t k = 0; k < size; ++k) {
            out[k] = static_cast<char>(retail<std::uint8_t>(player_ + kSkaterBestComboText + static_cast<std::uint32_t>(k)));
        }
    }
    void goal_text(std::int32_t level, int goal, char* out, std::size_t size) const override {
        out[0] = 0;
        if (thps4_active()) {   // THPS4's own career: its goals are not the level table's
            std::snprintf(out, size, "%s", thps4_goal_name(goal).c_str());
            return;
        }
        if (opentony::scores::is_thps1(level)) {
            level -= opentony::scores::kThps1First;   // THPS1's row in the THPS1 set
        }
        if (level < 0 || level > 12 || goal < 0 || goal > 9) {
            return;
        }
        const std::uint32_t row = kLevelTable + static_cast<std::uint32_t>(level) * kLevelStride + kGoalRows + static_cast<std::uint32_t>(goal) * kGoalStride;
        name(retail<std::uint32_t>(row + kGoalText), out, size);   // a string of the image, read as a trick's name is
    }

private:
    std::uint32_t player_;
};

}  // namespace

void stats_each_poll() {
    if (!g_checked) {
        install();
    }
    if (!g_collector) {
        return;
    }
    // OT_NEW_GAP_PREVIEW=POLL: a sample message at that poll, to see its look headless (scripts/play/qs/shots.py); unset in play
    static const long preview = [] {
        const char* at = std::getenv("OT_NEW_GAP_PREVIEW");
        return at != nullptr ? std::strtol(at, nullptr, 10) : 0L;
    }();
    if (preview > 0 && platform_input_polls() == static_cast<std::uint32_t>(preview)) {
        show_new_gap(12, 38, "[WORLDS SECOND MOST OBVIOUS GAP]");
    }
    statscol::Sample s;
    s.loop_exit = retail<std::uint32_t>(kLoopExit);
    static std::uint32_t last_exit = 0;
    if (s.loop_exit == 7 && last_exit != 7) {
        read_saved_gaps();   // a level loads: a career saved since the last one counts
    }
    last_exit = s.loop_exit;
    s.player = retail<std::uint32_t>(kPlayerOne);
    s.players = retail<std::uint32_t>(kPlayers);
    s.mode = retail<std::uint32_t>(kMode);
    s.demo = runtime::ride::records() ? retail<std::uint8_t>(kDemo) : 1;   // (a kart's drive is no visit: not retail, plans golfcart.md)
    s.replay = retail<std::uint32_t>(kReplay);
    s.net = retail<std::uint8_t>(kNet);
    s.status = retail<std::uint32_t>(kStatus);
    s.paused = retail<std::uint32_t>(kPaused);
    s.pause2 = retail<std::uint32_t>(kPause2);
    s.game_time = retail<std::uint32_t>(kSimulationTime);
    s.level = retail<std::uint8_t>(kCustomPark) != 0 ? 13 : static_cast<std::int32_t>(retail<std::uint32_t>(kLevel));
    if (s.level != 13) {
        // THPS1's levels in the THPS1 set (plans thps1.md T3), THPS3's and THPS4's in theirs (THPS3+4.md L5b): their own ids in the stats and score files
        s.level = opentony::scores::set_level(runtime::host_options().level_set, s.level);
    }
    s.cheat = cheat_on_now();
    const std::string rules = moves_tag(s.level);
    s.rules = rules.empty() ? 0 : rules.back() - '0';
    if (statscol::in_level_loop(s) && plausible_object(s.player)) {   // the player is followed only while the loop runs
        s.have_player = true;
        s.skater = static_cast<std::int32_t>(retail<std::uint32_t>(s.player + kSkaterCharacter));
        s.landed = retail<std::uint16_t>(s.player + kSkaterLanded);
        s.bailed = retail<std::uint16_t>(s.player + kSkaterBailed);
        s.state = retail<std::uint32_t>(s.player + kSkaterState);
        s.manual = retail<std::uint32_t>(s.player + kSkaterManual);
        s.bailing = retail<std::uint32_t>(s.player + kSkaterBailing);
        for (std::uint32_t k = 0; k < 3; ++k) {
            s.pos[k] = retail<std::int32_t>(s.player + kSkaterPosition + 4 * k);
            s.vel[k] = retail<std::int32_t>(s.player + kSkaterVelocity + 4 * k);
        }
        s.stack_count = retail<std::uint32_t>(s.player + kSkaterStackCount);
        s.perfect = retail<std::uint32_t>(s.player + kSkaterPerfect);
        s.sloppy = retail<std::uint32_t>(s.player + kSkaterSloppy);
        s.best_combo = retail<std::int32_t>(s.player + kSkaterBestCombo);
        s.best_combo_tricks = retail<std::uint16_t>(s.player + kSkaterBestComboTricks);
        if (!gap_attack_points(s.score)) {   // (a Gap Attack's score word is its gaps: the points its tricks made)
            s.score = retail<std::uint32_t>(s.player + kSkaterScore);
        }
        if (s.mode == 1 && s.skater >= 0 && s.skater < static_cast<std::int32_t>(opentony::scores::kSkaterNames.size())) {
            // (a speed run gives its cash back to the record every poll: what it gave back is added, so the stats count it as earned)
            s.cash = retail<std::uint32_t>(kCareerRecords + static_cast<std::uint32_t>(s.skater) * kCareerRecordSize + 4) + speed_run_cash_taken(s.skater);
        }
        s.zero_stats = zero_stats_now(s.player, s.skater);
        s.skater = skater_of_row(s.skater);   // (the cash above by the game's row: who it is by the files' number)
        if (s.mode == 1) {
            s.goals = thps4_active() ? thps4_goals_of_run() : retail<std::uint32_t>(kGoalsGot) & 0x3ffu;
        }
        s.special = (retail<std::uint32_t>(s.player + kSkaterSpecial) & 0xfffff000u) != 0;
    }
    const GuestStack stack(s.player);
    if (s.have_player) {
        s.stack = &stack;
    }
    g_collector->poll(s, std::time(nullptr));
    trophies_each_poll(*g_collector);
}

bool stats_highlights(arcade_results::Highlights& out) {
    if (!g_collector) {
        return false;
    }
    const statscol::Collector::Highlights h = g_collector->highlights();
    if (!h.valid) {
        return false;
    }
    out.valid = true;
    out.skated_ms = h.skated_ms;
    out.best_combo = h.best_combo;
    out.best_combo_tricks = h.best_combo_tricks;
    out.longest_grind_ms = h.longest_grind_ms;
    out.longest_manual_ms = h.longest_manual_ms;
    out.gaps = h.gaps;
    out.new_gaps = 0;
    for (const std::string& name : h.gap_names) {
        out.new_gaps += g_gaps_now.count(gap_key(h.level, name)) != 0 ? 1 : 0;
    }
    out.cheat = h.cheat;
    return true;
}

bool message_in_play_possible() {
    return retail<std::uint8_t>(kMessFontLoaded) != 0 && retail<std::uint32_t>(kLoopExit) == 0 && retail<std::uint32_t>(kPaused) == 0 && retail<std::uint32_t>(kStatus) == 0;
}
void message_in_play(const std::string& head, const std::string& name) {
    std::string plain = name;
    for (std::size_t at; (at = plain.find("\xc3\xa9")) != std::string::npos;) {   // "Olé!": the letters have no accents
        plain.replace(at, 2, "e");
    }
    say_in_play(head, plain);
}

void stats_shutdown() {
    if (g_collector) {
        trophies_closing();
        g_collector->shutdown();
        trophies_flush(true);
    }
}

}  // namespace opentony::kitdll

// The diagnostics (OT_DIAG, standalone_diag.cpp in the video DLL, which has no view of the guest memory): the words that say what scene a frame is in, read at each
// present. Ten words in diag_frames.hpp's SceneWords order (loop exit, player, level, mode, players, demo, replay, status, paused, pause2). Reads only.
extern "C" __declspec(dllexport) void __cdecl ot_standalone_scene_words(std::uint32_t* words) {
    using namespace opentony::kitdll;
    words[0] = retail<std::uint32_t>(kLoopExit);
    words[1] = retail<std::uint32_t>(kPlayerOne);
    words[2] = retail<std::uint8_t>(kCustomPark) != 0 ? 13u : retail<std::uint32_t>(kLevel);
    words[3] = retail<std::uint32_t>(kMode);
    words[4] = retail<std::uint32_t>(kPlayers);
    words[5] = retail<std::uint8_t>(kDemo);
    words[6] = retail<std::uint32_t>(kReplay);
    words[7] = retail<std::uint32_t>(kStatus);
    words[8] = retail<std::uint32_t>(kPaused);
    words[9] = retail<std::uint32_t>(kPause2);
}
