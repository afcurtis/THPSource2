// The quick start's two career sessions (standalone_options.hpp; docs/LAUNCHER.md, "Quick start"). Both are the game's own career mode (1) on the level the launcher
// chose, kept from the save file like every quick start (host_options.hpp quick_play), with the level select greyed. Besides them only the career's own
// competitions are followed (below), and only read: nothing here writes the game's memory outside the two sessions.
//
// Goals Speed Run (OT_QUICK_MODE=speedrun). Each run starts with none of the level's goals and none of its cash: the career record's goal word and the two cash
// words of the level are cleared just before the run's objects read them (Game_PrepareVideoMasksWrapper, 0x00469900, which trg_parse_nodes calls as it builds the
// level; the letters, the tape and the pickups show from what it finds, the cash icons ask Career_GotMoney). The clock counts up: retail has the mode (the byte
// 0x029da3a4: SkaterKit::handle_timer and Panel::display_holding then take the skater's +0x2cc8 as the time itself, not as the deadline on the animation clock),
// and every poll writes the time so far there, the animation clock less its value at the run's first poll (60 a second of game time; it stands still in the pause
// menu and the level's menus). The score goals are the career's own (Panel::display checks them as the score goes up), the 100% goal comes with the last cash icon
// as it always does. The run's goals are all ten, the 100% one ("100% Goals and Cash", type 7) too, so every cash icon (one speed run since ArcadeMode.md A5;
// THPS1's rows, which have no 100% goal to get, end at their other goals). When they are got the clock stops, the time comes up as a goal message would ("ALL GOALS 4:05.32", "100% 6:12.08"), the line is written to the
// score file (speedrun or speedrun_cash), and 2.5 seconds later the clock is let run out (the word 0, the count-up byte cleared) so the game ends the run its own way.
//
// Competition Session (OT_QUICK_MODE=competition). The level is made a contest for the session (the level table's byte +0x48, which the clock's 60-second heats, the
// competition's set-up and its screens all test). The three contests (Marseille, Skate Street, The Bullring) are judged by their own score thresholds, as the career
// judges them, so a level's board has one set of rules; every other level is judged as The Bullring is (host_options.hpp judge_level: its thresholds and deduction
// rule); in the THPS1 set as Roswell is (row 8: row 7 there is Streets, with no thresholds). On a level with no opening shot of its own the shot holds behind the skater (hold_intro). The level's goals and cash are hidden by giving the record all ten
// goals and every cash icon of the level before each heat's objects are built: the letters, the tape, the pickups and the cash do not appear, and no goal message can
// come (the score goals are not checked on a contest, the count and gap goals test the goal first). The medal bits of the level are cleared as a competition starts,
// so the prize it shows is the one won now. Each heat's trick score is read when the judges' screen comes up (status 0x13 / 0x14); after the third heat the end
// screen (status 0x17) has the standings: each rider's total is the two best of their judged heats (as GoalScreens' standings add them), the player's place among the
// eight gives the medal (first gold, second silver, third bronze, as GoalScreens::comp_results_display gives it), and the line is written once the standings are in
// order (the game sorts them on that screen), or when the screen is left before.
//
// The career's own competitions (PLAY: a career level whose contest byte is set, Marseille, Skate Street and The Bullring) are followed the same way and written
// to the same board, with the medal of the place: a medal won before (the save's bits) does not change what this one is. Nothing of the game is written for them.
#include "arcade_career.hpp"
#include "arcade_competition.hpp"
#include "arcade_progress.hpp"
#include "score_recorder.hpp"
#include "standalone_options.hpp"
#include "standalone_scores.hpp"

#include "kit_bridge.hpp"

#include "../../runtime/arcade_lists.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"
#include "../../launcher/speed_run_levels.hpp"
#include "../../launcher/thpsource2/core/settings.hpp"
#include "guest_arena.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>

namespace opentony::kitdll {

namespace {

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kPrepareVideoMasks = 0x00469900;   // Game_PrepareVideoMasksWrapper: a run's objects are about to read the career's goals and cash
constexpr std::uint32_t kGameMode = 0x00533f38;            // LevelEventGameModeSelector: 1 the career
constexpr std::uint32_t kCurrentLevel = 0x0056a898;
constexpr std::uint32_t kPlayers = 0x0056a858;             // the first player's skater object
constexpr std::uint32_t kPlayerScore = 0x16c;
constexpr std::uint32_t kPlayerCharacter = 0x2cc0;
constexpr std::uint32_t kPlayerTime = 0x2cc8;              // the run's deadline on the animation clock; with the count-up byte, the time itself
constexpr std::uint32_t kAnimationClock = 0x005685f4;      // 60 a second of game time
constexpr std::uint32_t kTimeCountsUp = 0x029da3a4;        // byte (skater_kit.hpp kTimeCountsUp)
constexpr std::uint32_t kStatus = 0x00561bfc;              // GStatus: 0 playing, 1 the pause menu, ...
constexpr std::uint32_t kSkaterSlot = 0x0056c584;          // the first player's slot: the character
constexpr std::uint32_t kCareerRecords = 0x00568a6c;       // 0x104 bytes a character (career.hpp)
constexpr std::uint32_t kRecordStride = 0x104;
constexpr std::uint32_t kRecLevelMasks = 0x0c;             // u16 a level: goals 0-9, 0x400 gold, 0x800 silver, 0x1000 bronze
constexpr std::uint32_t kPlayerGoalsGot = 0x31e4;          // u32 goals (tapes) got this run (career.hpp kPlayerTapes)
constexpr std::uint32_t kRecCashTotal = 0x04;              // s32 all cash earned
constexpr std::uint32_t kRecCashSpend = 0x08;              // s32 cash to spend
constexpr std::uint32_t kRecMoneyMasks = 0x44;             // two u32 a level: the cash icons got
constexpr std::uint16_t kAllGoals = 0x3ff;
constexpr std::uint16_t kGold = 0x400, kSilver = 0x800, kBronze = 0x1000;
constexpr std::uint32_t kLevelTable = 0x0053c1f8;          // 0x1ac bytes a level
constexpr std::uint32_t kLevelStride = 0x1ac;
constexpr std::uint32_t kLevelContest = 0x48;              // byte: a competition level
constexpr std::uint32_t kLevelGoals = 0xb8;                // ten rows of 0x18 bytes, the type first (career.hpp kLvGoals)
constexpr std::uint32_t kGoalStride = 0x18;
constexpr std::int32_t kGoalTypeAll = 7;                   // "100% Goals and Cash": given with the last cash icon once the other nine are got
constexpr std::uint32_t kLevelIntroPoint = 0x9c;           // three dwords: where the competition's opening shot starts (CameraKit::point_mode, record + 0x54)
constexpr std::uint32_t kLevelIntroTurns = 0xa8;           // three halves: its turns about z, x and y
constexpr int kBullring = 7;
constexpr int kRoswell = 8;   // the THPS1 set's row of Roswell, THPS1's last contest: its open contests are judged by it (ArcadeMode.md A10)
constexpr std::uint32_t kCompetition = 0x0055fe28;         // CCompetition (competition.hpp)
constexpr std::uint32_t kCompHeat = kCompetition + 0xf4;   // byte: the heat, 0..2 (3 after the last)
constexpr std::uint32_t kCompParticipants = 8;
constexpr std::uint32_t kCompStride = 0x14;
constexpr std::uint32_t kCompHuman = 0x08;                 // + participant * 0x14: byte, a player's seat
constexpr std::uint32_t kCompHeatScores = 0x0e;            // + participant * 0x14: three u16, the judges' score of each heat in tenths
constexpr std::uint32_t kCompOrder = kCompetition + 0xec;  // eight bytes: the participant in each place, once the standings are sorted
constexpr std::uint32_t kCompHumanMode = 0x00560080;       // byte: the multi-player competition (competition.hpp kHumanMode)
constexpr std::uint32_t kLevelThresholds = 0x50;           // three dwords: the judges' score thresholds (Competition::judge_score)
constexpr std::uint32_t kStatusJudgesA = 0x13;             // the heat is over: the judges' screen (FrontScreens::update)
constexpr std::uint32_t kStatusJudgesB = 0x14;
constexpr std::uint32_t kStatusCompetitionEnd = 0x17;      // after the third heat: the standings, the medal
constexpr std::uint32_t kMessAddMessage = 0x004736f0;      // Mess_AddMessage(text, style, 1, 0, 0): a career goal's message (Career::message)
constexpr std::uint32_t kMessageStyle = 0x00534f68;
constexpr std::int32_t kEndDelayTicks = 150;               // the time stays on screen this long (2.5 s of game time) before the run is ended

struct SpeedRun {
    bool armed = false;         // a run's objects were built: the clock starts at its next poll in play
    bool running = false;
    std::int32_t start = 0;     // the animation clock at the run's first poll
    std::int32_t elapsed = 0;
    bool finished = false;      // every goal got: the clock has stopped
    std::int32_t end_at = 0;    // the animation clock at which the run is ended
    bool ended = false;
    bool cheat = false;
    bool held = false;          // the goals screen is up: the clock is held at 0
    std::uint16_t seen = 0;     // the target goals already split (ArcadeMode.md A7)
    std::vector<opentony::scores::Split> splits;   // each target goal's elapsed time as its bit first appeared, in the order got
    bool told = false;          // an unfinished run's goals went to the results screen (speed_run_unfinished)
};

struct Competition {
    std::int64_t heat_score[3] = {-1, -1, -1};   // each heat's trick score
    bool ending = false;        // the end screen of the third heat is up: the result waits for the medal
    int judged = -1;
    std::int64_t best_heat = 0;
    bool written = false;       // this competition's line is written
    bool cheat = false;
    std::uint32_t seat = 0;     // the player's participant
};

struct State {
    bool set_up = false;
    QuickMode mode = QuickMode::FreeSkate;
    int level = -1;
    std::uint32_t last_status = 0xffffffffu;
    SpeedRun run;
    std::uint16_t target = kAllGoals;   // the speed run's goals: every goal of the level but its 100% one (type 7), or with the cash all ten
    bool cash = false;
    bool thps1 = false;         // a THPS1 level (plans thps1.md T3): no cash, no 100% goal to get; the run is the five goals, on the one speed run board
    Competition comp;
    bool contest = false;       // a CAREER pick of a contest (ClassicCareer.md C3): the competition's set-up and follower, its medal to the CAREER progress
    std::uint32_t text = 0;     // the time's message text, in the guest heap
    // a speed run's cash goes to no career, Classic's or Arcade's (the person, 2026-12-13): the skater's cash words as the run was set up, written back every poll
    // (goal rewards and cash icons add to them as they are got: Career's give_goal and give_money); taken once per run, so a Retry keeps the first. What is taken
    // back goes to g_cash_taken, which the stats add (the launcher's stats and progress count it)
    std::uint32_t cash_record = 0;
    std::int32_t cash_words[2] = {0, 0};   // career record +0x04 all cash earned (the goals screen's CAREER TOTAL), +0x08 cash to spend
    bool cash_said = false;
} g;

std::uint32_t g_cash_taken[20] = {};   // per character: the cash speed runs earned and gave back, since the game started

// A career competition (not a quick start): the level it is on and its record
struct CareerContest {
    int level = -1;
    Competition comp;
} g_career;

bool active() { return g.set_up && (g.mode == QuickMode::SpeedRun || g.mode == QuickMode::Competition || g.mode == QuickMode::Career); }

std::uint32_t record_of(std::uint32_t character) { return kCareerRecords + (character < 20 ? character : 0) * kRecordStride; }
std::uint32_t level_mask(std::uint32_t record) { return record + kRecLevelMasks + static_cast<std::uint32_t>(g.level) * 2; }
std::uint32_t money_masks(std::uint32_t record) { return record + kRecMoneyMasks + static_cast<std::uint32_t>(g.level) * 8; }
std::uint32_t level_row(int level) { return kLevelTable + static_cast<std::uint32_t>(level) * kLevelStride; }

void say(const std::string& line) {
    std::printf("challenge: %s\n", line.c_str());
    std::fflush(stdout);
}

std::string clock_text(std::int32_t ticks) {
    const std::int64_t hundredths = static_cast<std::int64_t>(ticks) * 100 / 60;
    char text[32];
    std::snprintf(text, sizeof text, "%lld:%02lld.%02lld", static_cast<long long>(hundredths / 6000), static_cast<long long>(hundredths / 100 % 60),
                  static_cast<long long>(hundredths % 100));
    return text;
}

// The time as the career's goal messages come up (Career::message): the big pop in the middle
void show_time(std::int32_t ticks) {
    if (g.text == 0) {
        g.text = arena::heap_allocate(32);
        if (g.text == 0) {
            return;
        }
    }
    const std::string text = (g.cash ? "100% " : "ALL GOALS ") + clock_text(ticks);
    volatile char* at = arena::host<volatile char>(g.text);
    for (std::size_t k = 0; k < text.size() && k < 31; ++k) {
        at[k] = text[k];
    }
    at[std::min<std::size_t>(text.size(), 31)] = 0;
    call_native_or_seam(kMessAddMessage, {g.text, kMessageStyle, 1, 0, 0});
}

void speed_run_poll(std::uint32_t player, std::uint32_t status) {
    if (g.cash_record != 0) {
        const std::int32_t earned = retail<std::int32_t>(g.cash_record + kRecCashTotal) - g.cash_words[0];
        if (earned != 0 && !g.cash_said) {
            g.cash_said = true;
            say("speed run: the run's cash is not kept ($" + std::to_string(earned) + " taken back, the total stays $" + std::to_string(g.cash_words[0]) + ")");
        }
        if (earned > 0) {
            g_cash_taken[(g.cash_record - kCareerRecords) / kRecordStride] += static_cast<std::uint32_t>(earned);
        }
        retail<std::int32_t>(g.cash_record + kRecCashTotal) = g.cash_words[0];
        retail<std::int32_t>(g.cash_record + kRecCashSpend) = g.cash_words[1];
    }
    SpeedRun& r = g.run;
    const std::int32_t clock = retail<std::int32_t>(kAnimationClock);
    if (r.armed && status == 0) {
        r = SpeedRun{};
        r.running = true;
        r.start = clock;
        say("speed run: the clock starts (level " + std::to_string(g.level) + ")");
    }
    if (!r.running || r.ended) {
        return;
    }
    // the animation clock falls back after the run's first poll on a Retry from the pause menu (the level is built again and the clock started again, with no goals
    // screen to hold the start): taken from the clock's value at the first poll, the time stayed at 0 until the clock passed it again, as long as the run before the Retry
    if (clock < r.start) {
        r.start = clock - r.elapsed;
    }
    // the goals screen comes up after the run's first poll in play and waits for the player's Play: the clock stays at 0 until it is gone (a Retry has no screen)
    if (!r.finished && runtime::host_options().goals_screen_up) {
        if (!r.held) {
            r.held = true;
            say("speed run: the goals screen is up, the clock waits for Play");
        }
        r.start = clock;
    } else if (r.held) {
        r.held = false;
        r.start = clock;
        say("speed run: Play: the clock starts");
    }
    if ((status == 0 || status == 1) && scores_cheat_on()) {
        r.cheat = true;
    }
    if (!r.finished) {
        r.elapsed = std::max(0, clock - r.start);
        const std::uint32_t mask_at = level_mask(record_of(retail<std::uint32_t>(player + kPlayerCharacter)));
        // OT_SPEED_RUN_TEST=<ticks> (a test switch, docs/HOOKS.md): every goal is given at that time, where a headless run cannot get them
        // OT_SPEED_RUN_TEST_GOALS=<mask> gives only those goals (an unfinished run, 2026-12-13)
        static const long test_ticks = [] {
            const char* text = std::getenv("OT_SPEED_RUN_TEST");
            return text != nullptr && *text != '\0' ? std::strtol(text, nullptr, 10) : -1L;
        }();
        static const std::uint16_t test_goals = [] {
            const char* text = std::getenv("OT_SPEED_RUN_TEST_GOALS");
            return static_cast<std::uint16_t>(text != nullptr && *text != '\0' ? std::strtoul(text, nullptr, 0) : 0xffffu);
        }();
        const std::uint16_t test_mask = static_cast<std::uint16_t>(g.target & test_goals);
        if (test_ticks >= 0 && r.elapsed >= test_ticks && (retail<std::uint16_t>(mask_at) & test_mask) != test_mask) {
            retail<std::uint16_t>(mask_at) = static_cast<std::uint16_t>(retail<std::uint16_t>(mask_at) | test_mask);
            // as Career's give_goal and give_money would: the goals got this run (player +0x31e4, which sends a level's end to the goals screen) and their cash
            retail<std::uint32_t>(player + kPlayerGoalsGot) = static_cast<std::uint32_t>(std::popcount(test_mask));
            const std::uint32_t record = record_of(retail<std::uint32_t>(player + kPlayerCharacter));
            retail<std::int32_t>(record + kRecCashTotal) += 1000;
            retail<std::int32_t>(record + kRecCashSpend) += 1000;
        }
        const std::uint16_t mask = retail<std::uint16_t>(mask_at);
        if (const std::uint16_t fresh = static_cast<std::uint16_t>(mask & g.target & ~r.seen); fresh != 0) {
            for (int goal = 0; goal < 10; ++goal) {
                if (fresh & (1u << goal)) {
                    r.splits.push_back({goal, static_cast<std::int64_t>(r.elapsed) * 1000 / 60});
                }
            }
            r.seen = static_cast<std::uint16_t>(r.seen | fresh);
        }
        if ((mask & g.target) == g.target) {
            r.finished = true;
            r.end_at = clock + kEndDelayTicks;
            show_time(r.elapsed);
            say(std::string("speed run: ") + (g.cash ? "every goal and the cash" : "every goal") + " in " + clock_text(r.elapsed) + " (" +
                std::to_string(r.elapsed) + " ticks)");
            SessionResult result;
            result.level = g.level;
            result.skater = static_cast<int>(retail<std::uint32_t>(player + kPlayerCharacter));
            result.score = static_cast<std::int64_t>(retail<std::uint32_t>(player + kPlayerScore));
            result.time_ms = static_cast<std::int64_t>(r.elapsed) * 1000 / 60;
            result.cash = g.cash || g.thps1;   // THPS1's run is its whole list: the one speed run board (speedrun_cash)
            result.cheat = r.cheat;
            result.splits = r.splits;
            scores_session(result);
        }
    }
    if (r.finished && clock >= r.end_at) {
        // the clock runs out: the game's own end of the run
        r.ended = true;
        retail<std::uint8_t>(kTimeCountsUp) = 0;
        retail<std::uint32_t>(player + kPlayerTime) = 0;
        say("speed run: the run ends");
        return;
    }
    // (one more than the time: the trick code takes a word of 0 for a run that is over)
    const std::uint32_t shown = static_cast<std::uint32_t>(r.elapsed) + 1;
    if (retail<std::uint8_t>(kTimeCountsUp) != 1) {
        retail<std::uint8_t>(kTimeCountsUp) = 1;
    }
    if (retail<std::uint32_t>(player + kPlayerTime) != shown) {
        retail<std::uint32_t>(player + kPlayerTime) = shown;
    }
}

// ---- Arcade's COMPETITION ladder (2026-12-18; arcade_competition.hpp, runtime/arcade_lists.hpp kCompetitionLadder) ----
// Each skater's best medal on each level of the ladder, in Saves\arcade_competition.tsv; a level opens with any medal on the one before. A competition that ends
// with a medal better than the one kept stores it and pays the difference of its purse. The file's absence is the ladder's first run: the score file's old
// competition rows (judged by the old rules) go to highscores_competition_before_ladder.tsv beside it. Without OT_SCORES_FILE the medals live for the session.
namespace co = arcade_competition;
struct LadderState {
    co::Ladder ladder;
    bool loaded = false;
    std::filesystem::path path;
    // the last competition's outcome for the results screen (competition_result): taken once
    bool result = false;
    int run_medal = 0;
    int best = 0;
    int cash = 0;
    int opened = -1;
    std::string hint;           // a CAREER contest's (C3): what opens the next level ("MEDAL OPENS NY CITY"), empty for the ladder's
    bool career = false;
    bool improved = false;      // (a CAREER contest's: a better medal kept)
} g_ladder;

void competition_load() {
    LadderState& l = g_ladder;
    if (l.loaded) {
        return;
    }
    l.loaded = true;
    const std::filesystem::path folder = scores_folder();
    if (folder.empty()) {
        return;
    }
    l.path = folder / co::kFileName;
    std::error_code error;
    if (l.ladder.load(l.path)) {
        say("competition: ladder medals read");
        return;
    }
    if (std::filesystem::exists(l.path, error)) {
        say("competition: the ladder's medals could not be read");
        return;
    }
    const std::filesystem::path scores = scores_file_path();
    const int moved = scores.empty() ? 0 : co::archive_competition_rows(scores, folder / co::kArchiveName);
    say("competition: the ladder starts; " + std::to_string(moved) + " old competition rows moved to " + co::kArchiveName);
    if (moved >= 0 && !l.ladder.save(l.path)) {
        say("competition: the ladder's file could not be written");
    }
}

co::Progress& ladder_progress() {
    const std::uint32_t skater = retail<std::uint32_t>(kSkaterSlot);
    return g_ladder.ladder.of(skater < 20 ? static_cast<int>(skater) : 0);
}

std::vector<int> ladder_list() { return runtime::arcade::competition_list(runtime::host_options().thps1_levels); }

int list_id(int row) { return runtime::host_options().level_set == 1 && row >= 0 && row < 9 ? co::ar::kThps1First + row : row; }

// an Arcade COMPETITION ended with this medal: kept when better, its cash paid, the next level opened
void ladder_award(int row, const char* medal_name, bool cheat) {
    competition_load();
    LadderState& l = g_ladder;
    const int id = list_id(row);
    const std::vector<int> list = ladder_list();
    co::Progress& p = ladder_progress();
    const int medal = cheat ? co::kNone : co::medal_of(medal_name);
    std::size_t at = list.size();
    for (std::size_t k = 0; k < list.size(); ++k) {
        at = list[k] == id ? k : at;
    }
    const int next = at + 1 < list.size() ? list[at + 1] : -1;
    const bool next_open = next >= 0 && p.open(next, list);
    l.result = true;
    l.career = false;
    l.hint.clear();
    l.run_medal = medal;
    l.cash = p.award(id, medal);
    l.best = p.medal(id);
    l.opened = next >= 0 && !next_open && p.open(next, list) ? next : -1;
    say("competition: ladder level " + std::to_string(id) + (cheat ? " (cheats on: no medal)" : "") + ", medal " + std::to_string(medal) + ", best " +
        std::to_string(l.best) + ", cash +" + std::to_string(l.cash) + " (" + std::to_string(p.cash(list)) + " in all)" +
        (l.opened >= 0 ? ", opens " + std::to_string(l.opened) : ""));
    if (l.cash > 0 && !l.path.empty() && !l.ladder.save(l.path)) {
        say("competition: the ladder's file could not be written");
    }
}

void career_award(int row, const char* medal_name, bool cheat);   // (Arcade's CAREER, below)

void competition_write(Competition& c, int level, const char* medal) {
    c.ending = false;
    c.written = true;
    if (&c == &g.comp && runtime::host_options().arcade && g.mode == QuickMode::Competition) {
        ladder_award(level, medal, c.cheat);   // before the run is recorded: the results screen asks for it
    } else if (&c == &g.comp && runtime::host_options().arcade && g.mode == QuickMode::Career && g.contest) {
        career_award(level, medal, c.cheat);
    }
    const std::uint32_t player = retail<std::uint32_t>(kPlayers);
    SessionResult result;
    result.level = level;
    result.skater = player != 0 ? static_cast<int>(retail<std::uint32_t>(player + kPlayerCharacter)) : static_cast<int>(retail<std::uint32_t>(kSkaterSlot));
    result.score = c.best_heat;
    result.judged = c.judged;
    result.medal = medal;
    result.cheat = c.cheat;
    say("competition: total " + std::to_string(c.judged / 10) + "." + std::to_string(c.judged % 10) + ", " + medal + ", best counted heat " + std::to_string(c.best_heat));
    scores_session(result);
}

using scores::medal_of_place;
using scores::top_two;

// The player's place in the final standings (score_recorder.hpp competition_place): each rider's total the two best of their judged heats, the game's order
int place_of(std::uint32_t seat, bool settled) {
    std::array<int, kCompParticipants> totals{};
    std::array<std::uint8_t, kCompParticipants> order{};
    for (std::uint32_t e = 0; e < kCompParticipants; ++e) {
        int judged[3];
        for (std::uint32_t h = 0; h < 3; ++h) {
            judged[h] = retail<std::uint16_t>(kCompetition + e * kCompStride + kCompHeatScores + h * 2);
        }
        totals[e] = top_two(judged[0], judged[1], judged[2]);
        order[e] = retail<std::uint8_t>(kCompOrder + e);
    }
    return scores::competition_place(totals, order, seat, settled);
}

void competition_poll(Competition& c, int level, std::uint32_t player, std::uint32_t status) {
    const std::uint32_t heat = retail<std::uint8_t>(kCompHeat);
    if ((status == 0 || status == 1) && scores_cheat_on()) {
        c.cheat = true;
    }
    // OT_COMPETITION_TEST=<score> (a test switch, docs/HOOKS.md): the trick score is held there while a heat is played, where a headless run scores nothing
    static const long test_score = [] {
        const char* text = std::getenv("OT_COMPETITION_TEST");
        return text != nullptr && *text != '\0' ? std::strtol(text, nullptr, 10) : -1L;
    }();
    if (test_score >= 0 && status == 0) {
        retail<std::uint32_t>(player + kPlayerScore) = static_cast<std::uint32_t>(test_score);
    }
    const auto judging = [](std::uint32_t s) { return s == kStatusJudgesA || s == kStatusJudgesB; };
    if (judging(status) && !judging(g.last_status) && heat < 3) {
        c.heat_score[heat] = static_cast<std::int64_t>(retail<std::uint32_t>(player + kPlayerScore));
        // (+0x174: the word Competition::judge_score multiplies each judge's random deduction by, logged to learn what it counts)
        say("competition: heat " + std::to_string(heat + 1) + " trick score " + std::to_string(c.heat_score[heat]) + ", deduction word " +
            std::to_string(retail<std::uint16_t>(player + 0x174)));
    }
    if (status == kStatusCompetitionEnd && heat >= 3 && !c.written && !c.ending) {
        int seat = -1;
        for (std::uint32_t e = 0; e < kCompParticipants && seat < 0; ++e) {
            if (retail<std::uint8_t>(kCompetition + e * kCompStride + kCompHuman) != 0) {
                seat = static_cast<int>(e);
            }
        }
        if (seat < 0) {
            c.written = true;
            say("competition: no player seat in the standings; not recorded");
            return;
        }
        c.seat = static_cast<std::uint32_t>(seat);
        int judged[3];
        for (std::uint32_t h = 0; h < 3; ++h) {
            judged[h] = retail<std::uint16_t>(kCompetition + c.seat * kCompStride + kCompHeatScores + h * 2);
        }
        c.judged = top_two(judged[0], judged[1], judged[2]);
        // the two heats that count (the lowest judged one left out; of equal ones the later), and the better trick score of them
        int dropped = 2;
        for (int h = 1; h >= 0; --h) {
            if (judged[h] < judged[dropped]) {
                dropped = h;
            }
        }
        c.best_heat = 0;
        for (int h = 0; h < 3; ++h) {
            if (h != dropped) {
                c.best_heat = std::max(c.best_heat, c.heat_score[h]);
            }
        }
        c.ending = true;
    }
    if (c.ending) {
        const int place = place_of(c.seat, true);
        if (place >= 0) {
            competition_write(c, level, medal_of_place(place));
        } else if (status != kStatusCompetitionEnd) {
            competition_write(c, level, medal_of_place(place_of(c.seat, false)));
        }
    }
}

// The career's own competition (PLAY): a career level whose contest byte is set, one player. Read only, and only with the score file (every gate runs without
// it); a new competition (back at its first heat after one was written or got past it, or another level) starts its record again.
void career_contest_poll(std::uint32_t status) {
    if (!scores_recording()) {
        return;
    }
    const std::uint32_t player = retail<std::uint32_t>(kPlayers);
    const int level = static_cast<int>(retail<std::uint32_t>(kCurrentLevel));
    const bool in = retail<std::uint32_t>(kGameMode) == 1 && player != 0 && level >= 0 && level <= 12 && retail<std::uint8_t>(level_row(level) + kLevelContest) != 0 &&
                    retail<std::uint8_t>(kCompHumanMode) == 0;
    Competition& c = g_career.comp;
    if (!in) {
        if (c.ending) {
            competition_write(c, g_career.level, medal_of_place(place_of(c.seat, false)));
        }
        g_career = CareerContest{};
        return;
    }
    const std::uint32_t heat = retail<std::uint8_t>(kCompHeat);
    if (g_career.level != level || (heat == 0 && (c.written || c.heat_score[1] >= 0 || c.heat_score[2] >= 0))) {
        if (g_career.level != level) {
            say("competition: the career's contest on level " + std::to_string(level) + " is followed for the score file");
        }
        g_career = CareerContest{};
        g_career.level = level;
    }
    competition_poll(c, level, player, status);
}

}  // namespace

namespace {

// ---- Arcade's CAREER (ArcadeMode.md A11; arcade_career.hpp) ----
// A CAREER run is the career's own 2-minute run on a goal level. The goals (and the cash icons) got on a level stay got: each run's object set-up (the video masks
// call, as for the speed run) writes the level's goal word and cash words from the progress file, so the goals screen ticks them and the letters, tape and cash
// already taken do not come back; every poll adds what the run got to the file (written when it changed). Without OT_SCORES_FILE the progress lives for the session.
// OT_CAREER_TEST=<polls>:<mask> (a test switch, docs/HOOKS.md) gives those goals that many polls into a run, where a headless run cannot get them.
namespace ac = arcade_career;
struct CareerRun {
    ac::Career career;            // every skater's progress (the file)
    // the progress of the skater in play (the first player's Select Player row)
    ac::Progress& progress();
    bool loaded = false;
    std::filesystem::path path;
    int id = -1;                  // the level's id (the score file's: THPS1's 14..22, THPS3's 23..31)
    int before = 0;               // its goals as the run started
    bool next_open_before = false;
    bool ended = false;           // a run of it has started (the results ask for it)
    int polls = 0;                // polls in play since the run started (OT_CAREER_TEST)
    bool test_given = false;
    bool seeded = false;          // this run's record holds the stored goals (before_call): until then the record is another run's or another skater's
} g_career_run;

ac::Progress& CareerRun::progress() {
    const std::uint32_t skater = retail<std::uint32_t>(kSkaterSlot);
    return career.of(skater < 20 ? static_cast<int>(skater) : 0);
}

void career_load() {
    CareerRun& c = g_career_run;
    if (c.loaded) {
        return;
    }
    c.loaded = true;
    if (const std::filesystem::path folder = scores_folder(); !folder.empty()) {
        c.path = folder / "arcade_career.tsv";
        say(std::string("career: progress ") + (c.career.load(c.path) ? "read" : "starts empty"));
    }
}

int career_id(int row) { return runtime::arcade::level_id(row, runtime::host_options().level_set); }

void career_poll(std::uint32_t player, std::uint32_t status) {
    CareerRun& c = g_career_run;
    if (status != 0 || !c.seeded) {
        return;
    }
    const std::uint32_t record = record_of(retail<std::uint32_t>(player + kPlayerCharacter));
    {   // the skater's stored goals stay in the record the run plays on (a record left by another run never adds to it: seeded)
        const ac::Level stored = c.progress().level(c.id);
        retail<std::uint16_t>(level_mask(record)) = static_cast<std::uint16_t>(retail<std::uint16_t>(level_mask(record)) | stored.goals);
        retail<std::uint32_t>(money_masks(record)) |= stored.cash[0];
        retail<std::uint32_t>(money_masks(record) + 4) |= stored.cash[1];
    }
    static const std::pair<long, std::uint16_t> test = [] {
        const char* text = std::getenv("OT_CAREER_TEST");
        if (text == nullptr || *text == '\0') {
            return std::pair<long, std::uint16_t>{-1, 0};
        }
        char* end = nullptr;
        const long polls = std::strtol(text, &end, 10);
        const unsigned long mask = end != nullptr && *end == ':' ? std::strtoul(end + 1, nullptr, 0) : 0x1fUL;
        return std::pair<long, std::uint16_t>{polls, static_cast<std::uint16_t>(mask)};
    }();
    if (test.first >= 0 && !c.test_given && ++c.polls >= test.first) {
        c.test_given = true;
        retail<std::uint16_t>(level_mask(record)) = static_cast<std::uint16_t>(retail<std::uint16_t>(level_mask(record)) | test.second);
        retail<std::uint32_t>(0x0055fd7c) |= test.second;   // Career::give_goal's second write (kGoalsGot, bit per goal got this level): the goals screen strikes these out
        say("career: the test gives goal mask " + std::to_string(test.second));
    }
    const std::uint16_t goals = static_cast<std::uint16_t>(retail<std::uint16_t>(level_mask(record)) & kAllGoals);
    if (c.progress().merge(c.id, goals, retail<std::uint32_t>(money_masks(record)), retail<std::uint32_t>(money_masks(record) + 4))) {
        say("career: level " + std::to_string(c.id) + " has " + std::to_string(c.progress().got(c.id)) + " of " + std::to_string(ac::total(c.id)) + " goals");
        if (!c.path.empty() && !c.career.save(c.path)) {
            say("career: the progress file could not be written");
        }
    }
}

// A CAREER contest ended with this medal (ClassicCareer.md C3): the best kept in its line's goal word (its purse with it, in the cash), the file saved, the outcome
// for the results screen (competition_result). A cheat run gets none.
void career_award(int row, const char* medal_name, bool cheat) {
    career_load();
    CareerRun& c = g_career_run;
    ac::Progress& p = c.progress();
    const int id = career_id(row);
    const std::vector<int> order = ac::order(ac::game_of(id));
    std::vector<bool> was_open;
    for (const int level : order) {
        was_open.push_back(p.open(level));
    }
    const int medal = cheat ? ac::kNone : co::medal_of(medal_name);
    LadderState& l = g_ladder;
    l.result = true;
    l.career = true;
    l.run_medal = medal;
    const int before = p.medal(id);
    l.cash = p.award(id, medal);
    l.best = p.medal(id);
    l.improved = l.best > before;
    l.opened = -1;
    for (std::size_t k = 0; k < order.size() && l.opened < 0; ++k) {
        l.opened = !was_open[k] && p.open(order[k]) ? order[k] : -1;   // (the first level this opened: a purse can open a cash need further on)
    }
    const int after = ac::next(id);
    l.hint = after >= 0 && !p.open(after) ? p.opens_text(after) : std::string();
    say("career: contest " + std::to_string(id) + (cheat ? " (cheats on: no medal)" : "") + ", medal " + std::to_string(medal) + ", best " + std::to_string(l.best) +
        ", cash +" + std::to_string(l.cash) + " (" + std::to_string(p.game_cash(ac::game_of(id))) + " the game's)" +
        (l.opened >= 0 ? ", opens " + std::to_string(l.opened) : "") + (l.hint.empty() ? "" : ", " + l.hint));
    if (l.improved && !c.path.empty() && !c.career.save(c.path)) {
        say("career: the progress file could not be written");
    }
}

}  // namespace

// THPS3's career levels (THPS3goals.md G4, ClassicCareer.md C3): what their goals and cash pickups pay, each row's need and the contests' purse steps, from the
// player's import (never shipped). 2: all in; 1: the goal levels only (an import from before C3: no judges, SPEED RUN's page); 0: none
int career_import_start() {
    namespace ls = runtime::level_set;
    const std::vector<ls::GoalLevel> goals = ls::parse_imported_goals(level_set_import_file(ls::kThps3, ls::kGoalsFile));
    int count = 0;
    const ls::ImportedLevel* levels = ls::imported_levels(ls::kThps3, &count);
    ac::Thps3 data;
    bool judged = true;
    for (const int id : ac::kThps3Order) {
        const int row = id - runtime::arcade::kThps3First;
        const ls::GoalLevel* own = ls::imported_goal_level(ls::kThps3, row, goals);
        if (row >= count || own == nullptr || (own->contest != 0) != ac::contest(id)) {
            break;
        }
        data.needs[static_cast<std::size_t>(row)] = {static_cast<int>(own->open_goals), static_cast<int>(own->open_medals)};
        if (ac::contest(id)) {
            judged = judged && ls::contest_judged(*own);
            data.purses[static_cast<std::size_t>((id - 25) / 3)] = {static_cast<int>(own->purses[0]), static_cast<int>(own->purses[1]), static_cast<int>(own->purses[2])};
            continue;
        }
        ac::LevelCash at{};
        at.id = id;
        for (std::size_t goal = 0; goal < at.goals.size(); ++goal) {
            at.goals[goal] = static_cast<int>(own->goals[goal].cash);
        }
        for (const int pays : ls::trg_cash_pickups(level_set_import_file(ls::kThps3, std::string(levels[row].base) + "_t.trg"))) {
            if (at.pickup_count < static_cast<int>(at.pickups.size())) {
                at.pickups[static_cast<std::size_t>(at.pickup_count++)] = pays;
            }
        }
        data.cash.push_back(at);
    }
    if (!ac::set_thps3(std::move(data))) {
        say("career: the THPS3 import has no goals");
        return 0;
    }
    if (!judged) {
        say("career: the THPS3 import has no contests' judges (an import from before them): CAREER's THPS3 page waits for it again");
        return 1;
    }
    say("career: THPS3's levels are in, " + ac::dollars(ac::game_max_cash(3)) + " in all");
    return 2;
}

// (THPS4's levels, ids 32..39, have a career of their own: standalone_thps4.cpp)
bool thps4_level(int level) { return runtime::arcade::set_of(level) == runtime::arcade::kThps4Set; }

int career_state(int level) {
    if (thps4_level(level)) {
        return thps4_career_state(level - runtime::arcade::kThps4First);
    }
    career_load();
    const ac::Progress& p = g_career_run.progress();
    return !p.open(level) ? 0 : p.complete(level) ? 2 : 1;
}

std::string career_text(int level) {
    if (thps4_level(level)) {
        return thps4_career_text(level - runtime::arcade::kThps4First, false);
    }
    career_load();
    return g_career_run.progress().text(level, runtime::host_options().extended_font_characters);
}

std::string career_cash_text(int level) {
    if (thps4_level(level)) {
        return thps4_career_text(level - runtime::arcade::kThps4First, true);
    }
    career_load();
    return g_career_run.progress().cash_text(level >= 0 ? ac::game_of(level) : 2, runtime::host_options().extended_font_characters);
}

bool career_result(int& got, int& total, int& fresh, int& opened) {
    CareerRun& c = g_career_run;
    if (!c.ended || c.id < 0 || game_options().quick_mode != QuickMode::Career) {
        return false;
    }
    got = c.progress().got(c.id);
    total = ac::total(c.id);
    fresh = got - c.before;
    const int next = ac::next(c.id);
    opened = next >= 0 && c.progress().open(next) && !c.next_open_before ? next : -1;
    return true;
}

void competition_ladder_start() { competition_load(); }

int competition_medal(int level) {
    competition_load();
    return ladder_progress().state(level, ladder_list());
}

std::string competition_text(int level) {
    competition_load();
    const co::Progress& p = ladder_progress();
    const std::vector<int> list = ladder_list();
    const std::string totals = p.totals_text(list, runtime::host_options().extended_font_characters);
    if (level < 0) {
        return "\n" + totals;
    }
    const int medal = p.medal(level);
    std::string first;
    if (medal >= co::kBronze) {
        const std::string best = competition_best_text(level, retail<std::uint32_t>(kSkaterSlot));
        first = (best.empty() ? std::string() : "BEST " + best + "  ") + co::medal_word(medal);
    }   // no medal yet: the first line stays empty (the person, 2026-12-18: no "bronze about" hint)
    return first + "\n" + totals;
}

bool competition_result(int& run_medal, int& best, int& cash, int& opened, bool& career, bool& improved, std::string& hint) {
    LadderState& l = g_ladder;
    if (!l.result) {
        return false;
    }
    l.result = false;
    career = std::exchange(l.career, false);
    improved = l.improved;
    hint = l.hint;
    run_medal = l.run_medal;
    best = l.best;
    cash = l.cash;
    opened = l.opened;
    return true;
}

// ---- Arcade's PROGRESS (2026-12-20; arcade_progress.hpp): LEVELS' medal and goals rows for the loaded skater, SKATERS' pages, the submenu's lines ----
namespace ap = arcade_progress;

int loaded_skater() {
    const std::uint32_t skater = retail<std::uint32_t>(kSkaterSlot);
    return skater < 20 ? static_cast<int>(skater) : 0;
}

ap::Totals progress_totals(int skater) {
    career_load();
    competition_load();
    ap::Totals t = ap::totals(g_career_run.career.find(skater), g_ladder.ladder.find(skater), ladder_list(), runtime::host_options().thps1_levels);
    if (const Thps4Totals own = thps4_totals(skater); own.in) {
        t.goals += own.goals, t.goals_of += own.goals_of, t.levels += own.levels, t.levels_of += own.levels_of;
        t.thps4 = true, t.thps4_goals = own.goals, t.thps4_goals_of = own.goals_of, t.thps4_medals = own.medals, t.thps4_points = own.balance;
    }
    return t;
}

// the skaters SKATERS pages through: the Settings' (quick_skater_offered), the loaded one also when it is not offered
std::vector<int> progress_skater_list() {
    std::vector<int> out;
    for (int k = 0; k < static_cast<int>(thpsource2::kSkaterNames.size()); ++k) {
        if (thpsource2::quick_skater_offered(k) || k == loaded_skater()) {
            out.push_back(k);
        }
    }
    return out;
}

int progress_medal(int level) {
    competition_load();
    const co::Progress* p = g_ladder.ladder.find(loaded_skater());
    return p != nullptr ? p->medal(level) : 0;
}

std::string progress_goals(int level) {
    if (thps4_level(level)) {
        return thps4_level_goals(loaded_skater(), level - runtime::arcade::kThps4First);
    }
    if (!ac::career_level(level) || ac::contest(level)) {
        return {};
    }
    career_load();
    const ac::Progress* p = g_career_run.career.find(loaded_skater());
    return std::to_string(p != nullptr ? p->got(level) : 0) + " OF " + std::to_string(ac::total(level));
}

std::string progress_preview(int line) {
    const bool extended = runtime::host_options().extended_font_characters;
    std::vector<ap::Totals> all;
    for (int k : progress_skater_list()) {
        all.push_back(progress_totals(k));
    }
    const int skater = loaded_skater();
    const std::string name = thpsource2::kSkaterNames[static_cast<std::size_t>(skater)];
    if (line == 0) {
        return ap::levels_preview(name, progress_totals(skater), all, static_cast<int>(ladder_list().size()), extended);
    }
    return ap::skaters_preview(name, progress_totals(skater), all);
}

void progress_skaters(std::vector<int>& skaters, int& start) {
    skaters = progress_skater_list();
    const auto at = std::find(skaters.begin(), skaters.end(), loaded_skater());
    start = at == skaters.end() ? 0 : static_cast<int>(at - skaters.begin());
}

void progress_skater_lines(int skater, int index, int count, std::vector<runtime::HostOptions::ArcadeText>& out) {
    out.clear();
    const ap::Totals t = progress_totals(skater);
    static int said = -1;
    if (said != skater) {
        said = skater;
        say("progress: skater " + std::to_string(skater) + " " + thpsource2::kSkaterNames[static_cast<std::size_t>(skater)] + " | goals " + std::to_string(t.goals) +
            " | levels " + std::to_string(t.levels) + " | medals " + std::to_string(t.gold) + "/" + std::to_string(t.silver) + "/" + std::to_string(t.bronze) +
            " | cash " + std::to_string(t.career_cash) + " + " + std::to_string(t.ladder_cash));
    }
    for (const arcade_results::Text& x : ap::skater_lines(thpsource2::kSkaterNames[static_cast<std::size_t>(skater)], t, index, count,
                                                         runtime::host_options().extended_font_characters)) {
        runtime::HostOptions::ArcadeText a;
        a.text = x.text;
        a.x = x.x;
        a.y = x.y;
        a.scale = x.scale;
        a.r = x.r;
        a.g = x.g;
        a.b = x.b;
        a.justify = x.justify;
        a.pulse = x.pulse;
        out.push_back(std::move(a));
    }
}

bool speed_run_unfinished(SessionResult& out, int& goals_total) {
    SpeedRun& r = g.run;
    if (!active() || g.mode != QuickMode::SpeedRun || !r.running || r.finished || r.told || r.splits.empty()) {
        return false;
    }
    r.told = true;
    const std::uint32_t player = retail<std::uint32_t>(kPlayers);
    out = SessionResult{};
    out.level = g.level;
    out.skater = player != 0 ? static_cast<int>(retail<std::uint32_t>(player + kPlayerCharacter)) : static_cast<int>(retail<std::uint32_t>(kSkaterSlot));
    out.score = player != 0 ? static_cast<std::int64_t>(retail<std::uint32_t>(player + kPlayerScore)) : 0;
    out.time_ms = static_cast<std::int64_t>(r.elapsed) * 1000 / 60;
    out.cash = g.cash || g.thps1;
    out.cheat = r.cheat;
    out.splits = r.splits;
    goals_total = std::popcount(g.target);
    say("speed run: ended unfinished, " + std::to_string(r.splits.size()) + " of " + std::to_string(goals_total) + " goals at " + clock_text(r.elapsed));
    return true;
}

bool speed_run_level(int level) { return opentony::speed_run_level(level); }

std::uint32_t speed_run_cash_taken(std::int32_t character) { return character >= 0 && character < 20 ? g_cash_taken[character] : 0; }

// Arcade's COMPETITION on a level that is not a contest sets the row's contest byte for that run (challenge_prepare_level); the next pick clears it again. The
// THPS1 swap (level_set_apply) calls this first: its first swap keeps a copy of THPS2's rows to put back, and a byte still set there made the level a contest for
// the rest of the session, while the clear landed on the THPS1 row in its place
namespace {
int g_made_contest = -1;
}  // namespace

void challenge_unmake_contest() {
    if (g_made_contest >= 0) {
        retail<std::uint8_t>(level_row(g_made_contest) + kLevelContest) = 0;
        g_made_contest = -1;
    }
}

void challenge_prepare_level() {
    const GameOptions& o = game_options();
    // a speed run left before its end (Arcade's pause: END RUN, CHANGE LEVEL, QUIT) kept the count-up byte: the next timed run (a heat, a session) then read its
    // deadline as the time, the clock stood at 1:00 and never ran out. Every run starts counting down; speed_run_poll sets the byte again for a speed run
    retail<std::uint8_t>(kTimeCountsUp) = 0;
    if (runtime::host_options().arcade) {
        // Arcade changes the mode between runs: an OPEN contest made earlier is a plain level again, and the judging and the held opening shot are the game's
        challenge_unmake_contest();
        runtime::host_options().judge_level = -1;
        runtime::host_options().hold_intro = false;
        // the ladder's judging, and the crowd: on every level in a COMPETITION, quiet in the other modes (the boot's free skate set it quiet for the session before)
        runtime::host_options().judge_thresholds[0] = runtime::host_options().judge_thresholds[1] = runtime::host_options().judge_thresholds[2] = 0;
        runtime::host_options().judge_bail_percent = 100;
        // (a CAREER contest, C3, has the crowd too: borrowed where the level's bank has none, THPS1's and THPS3's contests; THPS2's play their own)
        const bool career_contest = o.quick_mode == QuickMode::Career && o.quick_level >= 0 && o.quick_level <= 12 && ac::contest(career_id(o.quick_level)) &&
                                    retail<std::uint8_t>(level_row(o.quick_level) + kLevelContest) != 0;
        runtime::host_options().crowd_everywhere = o.quick_mode == QuickMode::Competition || career_contest;
        runtime::host_options().quiet_crowd = o.quick_mode != QuickMode::Competition && !career_contest;
        runtime::host_options().speed_run = o.quick_mode == QuickMode::SpeedRun;
        if (o.quick_mode == QuickMode::Competition && o.quick_level >= 0 && o.quick_level <= 12 && retail<std::uint8_t>(level_row(o.quick_level) + kLevelContest) == 0) {
            g_made_contest = o.quick_level;
        }
    }
    g = State{};
    g.mode = o.quick_mode;
    g.level = o.quick_level;
    g.set_up = true;
    thps4_prepare(g.level, g.mode == QuickMode::Career);
    if (thps4_active()) {   // THPS4's own career (standalone_thps4.cpp): none of the sessions below
        g.set_up = false;
        return;
    }
    if (!active() || g.level < 0 || g.level > 12) {
        g.set_up = false;
        return;
    }
    runtime::HostOptions& host = runtime::host_options();
    if (g.mode == QuickMode::Career) {
        career_load();
        g_career_run.id = career_id(g.level);
        g_career_run.seeded = false;
        g.contest = host.arcade && ac::contest(g_career_run.id) && retail<std::uint8_t>(level_row(g.level) + kLevelContest) != 0;
        if (!g.contest) {
            say("career: a CAREER run on level " + std::to_string(g_career_run.id) + " (" + std::to_string(g_career_run.progress().got(g_career_run.id)) + " of " +
                std::to_string(ac::total(g_career_run.id)) + " goals got)");
            return;
        }
        // a contest (ClassicCareer.md C3): the competition's set-up below, judged by the row's own thresholds (the games' defaults), no ladder judging
        say("career: a CAREER contest on level " + std::to_string(g_career_run.id) + " (best medal " + std::to_string(g_career_run.progress().medal(g_career_run.id)) + ")");
    }
    if (g.mode == QuickMode::SpeedRun) {
        host.speed_run = true;
        g.thps1 = runtime::host_options().level_set == 1 && g.level < 9;
        g.cash = !g.thps1;   // THPS1's rows: High, Pro, S-K-A-T-E, the five things, the tape; 100% Goals (type 7) needs a goal count THPS1's rows never reach
        g.target = 0;
        for (std::uint32_t goal = 0; goal < 10; ++goal) {
            const std::int32_t type = retail<std::int32_t>(level_row(g.level) + kLevelGoals + goal * kGoalStride);
            if (type >= 0 && (g.cash || type != kGoalTypeAll)) {   // (THPS1's rows end at six goals: -1 after)
                g.target = static_cast<std::uint16_t>(g.target | (1u << goal));
            }
        }
        say("speed run on level " + std::to_string(g.level) + (g.cash ? ": every goal and the cash" : ": every goal but the 100%") + " (goal mask " +
            std::to_string(g.target) + ")");
        return;
    }
    const std::uint32_t row = level_row(g.level);
    const bool contest = retail<std::uint8_t>(row + kLevelContest) != 0;
    retail<std::uint8_t>(row + kLevelContest) = 1;
    // a contest with its own thresholds is judged by them (Skate Park's contest byte is set but its thresholds are 0: it is judged as The Bullring)
    bool own = contest;
    for (std::uint32_t k = 0; k < 3; ++k) {
        own = own && retail<std::uint32_t>(row + kLevelThresholds + 4 * k) != 0;
    }
    host.judge_level = own ? -1 : host.level_set == 1 ? kRoswell : kBullring;
    if (host.arcade && !g.contest) {   // the ladder's thresholds and falls (THPS2's three contests: their own, retail's)
        const co::Judging j = co::judging(list_id(g.level));
        for (int k = 0; k < 3; ++k) {
            host.judge_thresholds[k] = j.thresholds[k];
        }
        host.judge_bail_percent = j.bail_percent;
        if (j.thresholds[0] != 0) {
            say("competition: the ladder judges level " + std::to_string(list_id(g.level)) + " at " + std::to_string(j.thresholds[0]) + "/" +
                std::to_string(j.thresholds[1]) + "/" + std::to_string(j.thresholds[2]) + ", falls " + std::to_string(j.bail_percent) + "%");
        }
    }
    bool shot = false;
    for (std::uint32_t k = 0; k < 3; ++k) {
        shot = shot || retail<std::int32_t>(row + kLevelIntroPoint + 4 * k) != 0 || retail<std::int16_t>(row + kLevelIntroTurns + 2 * k) != 0;
    }
    host.hold_intro = !shot;
    say("competition session on level " + std::to_string(g.level) + (contest ? " (a contest level)" : " (made a contest)") +
        (own ? ", judged by its own thresholds" : host.level_set == 1 ? ", judged as Roswell" : ", judged as The Bullring") + (shot ? "" : ", the opening shot held"));
}

bool challenge_watches(std::uint32_t address) { return address == kPrepareVideoMasks && (g.set_up || thps4_active()); }

void challenge_before_call(std::uint32_t) {
    if (thps4_active()) {
        thps4_run_begins();
        return;
    }
    if (!active() || retail<std::uint32_t>(kGameMode) != 1 || static_cast<int>(retail<std::uint32_t>(kCurrentLevel)) != g.level) {
        return;
    }
    const std::uint32_t record = record_of(retail<std::uint32_t>(kSkaterSlot));
    if (g.mode == QuickMode::Career && !g.contest) {
        // the goals and cash got on the level in earlier runs: the goals screen ticks them, and the letters, tape and cash taken stay gone (A11)
        CareerRun& c = g_career_run;
        const ac::Level stored = c.progress().level(c.id);
        retail<std::uint16_t>(level_mask(record)) = stored.goals;
        retail<std::uint32_t>(money_masks(record)) = stored.cash[0];
        retail<std::uint32_t>(money_masks(record) + 4) = stored.cash[1];
        // the goals screen's CAREER TOTAL (+0x04) is this skater's Arcade career cash: the goals and pickups of the run add to it as the career's own do (+0x08, cash
        // to spend, the same: Arcade spends none)
        retail<std::int32_t>(record + kRecCashTotal) = c.progress().game_cash(ac::game_of(c.id));   // (the level's game's: C3, each game its own career)
        retail<std::int32_t>(record + kRecCashSpend) = retail<std::int32_t>(record + kRecCashTotal);
        c.before = c.progress().got(c.id);
        const int next = ac::next(c.id);
        c.next_open_before = next >= 0 && c.progress().open(next);
        c.ended = true;
        c.polls = 0;
        c.test_given = false;
        c.seeded = true;
        say("career: a run starts with " + std::to_string(c.before) + " goals got (goal mask " + std::to_string(stored.goals) + ")");
        return;
    }
    if (g.mode == QuickMode::SpeedRun) {
        retail<std::uint16_t>(level_mask(record)) = 0;
        retail<std::uint32_t>(money_masks(record)) = 0;
        retail<std::uint32_t>(money_masks(record) + 4) = 0;
        if (g.cash_record != record) {
            g.cash_record = record;
            g.cash_words[0] = retail<std::int32_t>(record + kRecCashTotal);
            g.cash_words[1] = retail<std::int32_t>(record + kRecCashSpend);
        }
        g.run.armed = true;
        g.run.running = false;
        say("speed run: a run starts with no goals and no cash");
        return;
    }
    const std::uint32_t heat = retail<std::uint8_t>(kCompHeat);
    std::uint16_t mask = static_cast<std::uint16_t>(retail<std::uint16_t>(level_mask(record)) | kAllGoals);
    if (heat == 0) {
        // the first heat (its objects are built twice, the second time after its judges): the medal the competition gives is the one read at its end; a new
        // competition (the last one written, or this one past its first heat) starts its record again
        mask = static_cast<std::uint16_t>(mask & ~(kGold | kSilver | kBronze));
        if (g.contest) {
            // a CAREER contest (C3): the skater's best medal in the record, as the original career kept it, so the prize screen pays only an upgrade's steps; the
            // cash words are the game's career cash, the purse adds to them on that screen
            const ac::Level stored = g_career_run.progress().level(g_career_run.id);
            mask = static_cast<std::uint16_t>(mask | (stored.goals & (kGold | kSilver | kBronze)));
            retail<std::int32_t>(record + kRecCashTotal) = g_career_run.progress().game_cash(ac::game_of(g_career_run.id));
            retail<std::int32_t>(record + kRecCashSpend) = retail<std::int32_t>(record + kRecCashTotal);
        }
        if (g.comp.written || g.comp.heat_score[1] >= 0 || g.comp.heat_score[2] >= 0) {
            g.comp = Competition{};
        }
    }
    retail<std::uint16_t>(level_mask(record)) = mask;
    retail<std::uint32_t>(money_masks(record)) = 0xffffffffu;
    retail<std::uint32_t>(money_masks(record) + 4) = 0xffffffffu;
    say("competition: heat " + std::to_string(heat + 1) + " starts with the goals and cash hidden");
}

void challenge_each_poll() {
    const std::uint32_t status = retail<std::uint32_t>(kStatus);
    if (!active()) {
        career_contest_poll(status);
        g.last_status = status;
        return;
    }
    const std::uint32_t player = retail<std::uint32_t>(kPlayers);
    if (retail<std::uint32_t>(kGameMode) == 1 && player != 0 && static_cast<int>(retail<std::uint32_t>(kCurrentLevel)) == g.level) {
        if (g.mode == QuickMode::SpeedRun) {
            speed_run_poll(player, status);
        } else if (g.mode == QuickMode::Career && !g.contest) {
            career_poll(player, status);
        } else {
            competition_poll(g.comp, g.level, player, status);
        }
    }
    g.last_status = status;
}

void challenge_shutdown() {
    if (active() && (g.mode == QuickMode::Competition || g.contest) && g.comp.ending) {
        competition_write(g.comp, g.level, medal_of_place(place_of(g.comp.seat, false)));
    }
    if (g_career.comp.ending) {
        competition_write(g_career.comp, g_career.level, medal_of_place(place_of(g_career.comp.seat, false)));
    }
}

}  // namespace opentony::kitdll
