// Earning trophies in play (trophy_watch.hpp): the stats collector and the score file's recorder driven with made-up play, as standalone_stats.cpp and
// standalone_scores.cpp wire them, and what is earned: once, at the moment, never with a cheat, in a replay, a demo or a Split Screen; past play's given silently;
// this start's visits counted once however the files are read; a run when it is written; a platinum in the same check; the cost of a check over the whole table.
#include "trophy_watch.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace col = opentony::kitdll::statscol;
namespace rec = opentony::kitdll::scores;
namespace sco = opentony::scores;
namespace st = opentony::stats;
namespace tr = opentony::trophies;
namespace tw = opentony::kitdll::trophywatch;

namespace {

int g_failures = 0;
#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            ++g_failures;                                                                      \
        }                                                                                      \
    } while (0)

constexpr std::time_t kStart = 1764180200;

struct FakeStack final : col::StackReader {
    std::vector<std::string> names;   // an entry each; one in square brackets is a gap
    std::string goal = "A goal";
    col::StackEntry entry(std::uint32_t index) const override {
        return {0x00530000u + index, index < names.size() && names[index].front() == '[' ? 2 : 0, false};
    }
    void name(std::uint32_t ptr, char* out, std::size_t size) const override {
        const std::uint32_t k = ptr - 0x00530000u;
        std::snprintf(out, size, "%s", k < names.size() ? names[k].c_str() : "");
    }
    void best_combo_text(char* out, std::size_t size) const override { std::memset(out, 0, size); }
    void goal_text(std::int32_t, int, char* out, std::size_t size) const override { std::snprintf(out, size, "%s", goal.c_str()); }
};

fs::path fresh_folder(const std::string& name) {
    const fs::path folder = fs::temp_directory_path() / ("ot_trophy_watch_" + name);
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

// one start of the game
struct Game {
    fs::path folder;
    std::time_t wall;
    col::Collector collector;
    rec::Recorder recorder;
    std::vector<tr::Entry> earned;
    tw::Watch watch;
    FakeStack stack;
    col::Sample s;

    explicit Game(const fs::path& at, std::time_t start = kStart)
        : folder(at), wall(start), collector(at / st::kFileName, [](const std::string&) {}, start),
          recorder(at / sco::kFileName, nullptr, [this](const sco::Record& r) { watch.run(r, wall); }), watch([this](const std::vector<tr::Entry>& entries) {
              earned.insert(earned.end(), entries.begin(), entries.end());
              CHECK(tr::append_log(folder / tr::kLogName, entries));
          }) {
        collector.set_visit_sink([this](const st::Visit& v) { watch.visit_over(v, wall); });
        s.players = 1;
        s.mode = 2;
        s.skater = 0;
        s.have_player = true;
        s.player = 0x054c9530;
        s.stack = &stack;
    }
    std::size_t load(tr::Import import = {}) {
        tw::Loaded loaded = tw::load(folder / tr::kLogName, std::move(import), collector.session());
        CHECK(loaded.written);
        const std::size_t given = loaded.given;
        watch.begin(std::move(loaded));
        return given;
    }
    void poll() {
        collector.poll(s, wall);
        watch.poll(collector, wall);
    }
    void play(int seconds, int rate = 30) {
        for (int k = 0; k < seconds * rate; ++k) {
            s.game_time += 60 / static_cast<std::uint32_t>(rate);
            wall += k % rate == 0 ? 1 : 0;
            poll();
        }
    }
    void level(int number) {   // a load, then the level's start
        s.loop_exit = 7;
        poll();
        s.loop_exit = 0;
        s.level = number;
        s.game_time = 0;
        s.landed = s.bailed = 0;
        s.best_combo = 0;
        s.goals = 0;
        poll();
    }
    void shell() {
        s.loop_exit = 7;
        poll();
    }
    void line(const std::vector<std::string>& tricks, std::int32_t points = 0) {   // pushed at one poll, landed at the next
        stack.names = tricks;
        s.stack_count = static_cast<std::uint32_t>(tricks.size());
        poll();
        s.stack_count = 0;
        s.landed += static_cast<std::uint32_t>(tricks.size());
        if (points > s.best_combo) {
            s.best_combo = points;
            s.best_combo_tricks = static_cast<std::uint32_t>(tricks.size());
        }
        poll();
    }
    void bail(int times) {
        for (int k = 0; k < times; ++k) {
            ++s.bailed;
            poll();
        }
    }
    int count(const char* id) const {
        int n = 0;
        for (const tr::Entry& e : earned) {
            n += e.trophy == tr::find(id) ? 1 : 0;
        }
        return n;
    }
    int in_log(const char* id) const {   // its lines, not only the first
        std::ifstream in(folder / tr::kLogName, std::ios::binary);
        int n = 0;
        for (std::string line; std::getline(in, line);) {
            n += line.rfind(std::string(id) + "\t", 0) == 0 ? 1 : 0;
        }
        return n;
    }
};

const std::vector<std::string> kLine = {"Kickflip", "50-50", "Manual", "Heelflip"};

void test_earned_once() {
    const fs::path folder = fresh_folder("once");
    {
        Game g(folder);
        CHECK(g.load() == 0);
        g.level(0);
        g.play(2);
        CHECK(g.earned.empty());   // under five seconds with nothing done is no visit
        g.play(4);
        CHECK(g.earned.empty());
        g.line(kLine, 9'999);
        CHECK(g.count("sk.linked_up") == 0);
        g.line(kLine, 12'000);
        CHECK(g.count("sk.linked_up") == 1);   // as it lands, the visit still open
        const tr::Entry& e = g.earned.back();
        CHECK(e.how == tr::How::Play && e.level == 0 && e.skater == 0 && e.date == col::local_date(g.wall));
        g.line(kLine, 14'000);
        g.play(70);   // past a checkpoint
        g.level(0);   // a new start, the same again
        g.play(10);
        g.line(kLine, 20'000);
        g.shell();
        CHECK(g.earned.size() == 1 && g.in_log("sk.linked_up") == 1);
        CHECK(g.watch.world()->progress(static_cast<std::size_t>(tr::find("sk.linked_up"))).value == 20'000);
    }
    {   // the next start of the game
        Game g(folder, kStart + 3600);
        CHECK(g.load() == 0);
        g.level(0);
        g.play(10);
        g.line(kLine, 30'000);
        g.shell();
        CHECK(g.earned.empty() && g.in_log("sk.linked_up") == 1);
    }
    fs::remove_all(folder);
}

void test_past_play_is_silent() {
    const fs::path folder = fresh_folder("past");
    {   // play from before there were trophies
        Game g(folder);
        g.level(0);
        g.line(kLine, 60'000);
        g.shell();
        CHECK(g.earned.empty() && !fs::exists(folder / tr::kLogName));
    }
    Game g(folder, kStart + 3600);
    CHECK(g.load() == 2 && g.earned.empty());   // the 10,000 and the 50,000
    const tr::Log log = tr::load_log(folder / tr::kLogName);
    CHECK(log.entries.size() == 2 && log.entries[0].how == tr::How::Past && log.entries[0].date == col::local_date(kStart));
    fs::remove_all(folder);
}

void test_what_does_not_count() {
    const fs::path folder = fresh_folder("not");
    Game g(folder);
    CHECK(g.load() == 0);
    const auto big = [&g] {
        g.play(10);
        g.line(kLine, 600'000);
        g.play(2);
    };
    g.s.cheat = true;
    g.level(0);
    big();
    g.shell();
    CHECK(g.earned.empty());
    g.s.cheat = false;
    g.s.replay = 2;
    g.level(1);
    big();
    g.s.replay = 0;
    g.s.players = 2;   // a Split Screen
    g.level(1);
    big();
    g.s.players = 1;
    g.s.demo = 1;
    g.level(1);
    big();
    g.s.demo = 0;
    g.level(13);   // the player's own park
    big();
    g.shell();
    CHECK(g.earned.empty());
    // a cheat turned on in the middle: what was earned before it stays, nothing after it counts, and the visit adds nothing
    g.level(2);
    g.play(10);
    g.line(kLine, 12'000);
    CHECK(g.count("sk.linked_up") == 1);
    g.s.cheat = true;
    big();
    g.s.cheat = false;   // turned off again: the visit stays marked
    g.line(kLine, 700'000);
    g.shell();
    CHECK(g.earned.size() == 1 && g.watch.world()->progress(static_cast<std::size_t>(tr::find("sk.linked_up"))).value == 0);
    fs::remove_all(folder);
}

void test_sums_count_once() {
    const fs::path folder = fresh_folder("sums");
    Game g(folder);
    CHECK(g.load() == 0);
    g.level(0);
    g.bail(60);
    g.play(65);   // a checkpoint: the open visit is in the file
    CHECK(!st::load(folder / st::kFileName).visits.empty());
    g.level(0);
    g.bail(39);
    g.play(3);
    CHECK(g.count("sk.road_rash") == 0);
    g.bail(1);
    CHECK(g.count("sk.road_rash") == 1);
    fs::remove_all(folder);
}

// the files are read while the game is already in a level: its checkpoints are left out, what was over by then is counted once
void test_the_world_comes_late() {
    const fs::path folder = fresh_folder("late");
    Game g(folder);
    g.level(0);
    g.bail(50);
    g.play(65);
    g.level(1);
    g.bail(49);
    g.play(65);
    rec::RunEnd run;
    run.mode = 3;
    run.score = 60'000;
    run.skater = 0;
    run.initials = "ABC";
    g.recorder.poll(rec::kStatusPlaying, -1, false);
    g.recorder.run_end(run, g.wall);
    CHECK(g.earned.empty() && st::load(folder / st::kFileName).visits.size() == 2);
    (void)g.load();
    g.play(1);
    // (the run was in the file by then, so it is past play's; the visits are this start's)
    CHECK(g.in_log("sk.on_the_board") == 1 && g.count("sk.road_rash") == 0);
    g.bail(1);
    CHECK(g.count("sk.road_rash") == 1);
    fs::remove_all(folder);
}

void test_runs() {
    const fs::path folder = fresh_folder("runs");
    Game g(folder);
    CHECK(g.load() == 0);
    rec::RunEnd run;
    run.mode = 3;
    run.level = 4;
    run.table = 4;
    run.place = 0;
    run.score = 300'000;
    run.skater = 5;
    run.initials = "ABC";
    g.recorder.poll(rec::kStatusPlaying, -1, true);   // a cheat on in the run
    g.recorder.run_end(run, g.wall);
    CHECK(g.earned.empty());
    g.recorder.poll(rec::kStatusPlaying, -1, false);
    g.recorder.run_end(run, g.wall);
    CHECK(g.earned.empty());   // held for the initials
    g.recorder.accepted(4, 0, "XYZ");
    CHECK(g.count("sk.on_the_board") == 1 && g.count("sk.crowd_pleaser") == 1 && g.earned.size() == 2 && g.earned[0].level == 4 && g.earned[0].skater == 5);
    sco::Record speed = sco::make_record(sco::Mode::SpeedRun, 0, 5, "ABC", 1000, g.wall);
    speed.time_ms = 100'000;
    g.recorder.session(speed, true);
    CHECK(g.count("sk.against_the_clock") == 0);
    g.recorder.session(speed, false);
    CHECK(g.count("sk.against_the_clock") == 1);
    sco::Record contest = sco::make_record(sco::Mode::Competition, 2, 5, "ABC", 1000, g.wall);
    contest.judged = 950;
    contest.medal = "gold";
    const std::size_t before = g.earned.size();
    g.recorder.session(contest, false);
    CHECK(g.earned.size() > before);   // Marseille's
    fs::remove_all(folder);
}

// zero stats: only a visit that had them from its start, live; a stat, a deck or other moves in the middle end it
void test_zero_stats() {
    const fs::path folder = fresh_folder("zero");
    Game g(folder);
    CHECK(g.load() == 0);
    static Game* playing = nullptr;
    playing = &g;
    sco::zero_stats_in_play = [] { return playing->collector.zero_stats(); };
    const auto run = [&g](std::int64_t score) {
        rec::RunEnd end;
        end.mode = 3;
        end.score = score;
        end.skater = 0;
        end.initials = "ABC";
        g.recorder.poll(rec::kStatusPlaying, -1, false);
        g.recorder.run_end(end, g.wall);
    };
    g.level(0);   // a stat is not 0
    g.bail(30);
    g.line(kLine, 60'000);
    run(110'000);
    CHECK(g.count("sk.gravity_wins") == 0 && g.count("sk.zero_hero") == 0 && g.count("sk.bare_minimum") == 0 && g.count("sk.on_the_board") == 1);
    g.s.zero_stats = true;   // turned to 0 with the visit begun: not that one, the next
    g.line(kLine, 70'000);
    CHECK(!g.collector.zero_stats() && g.count("sk.zero_hero") == 0);
    g.level(0);
    CHECK(g.collector.zero_stats());
    g.bail(24);
    CHECK(g.count("sk.gravity_wins") == 0);
    g.bail(1);
    CHECK(g.count("sk.gravity_wins") == 1);
    g.s.zero_stats = false;   // a stat point: nothing after it
    g.line(kLine, 80'000);
    g.s.zero_stats = true;
    g.line(kLine, 90'000);
    run(120'000);
    CHECK(g.count("sk.zero_hero") == 0 && g.count("sk.bare_minimum") == 0);
    g.level(0);
    g.line(kLine, 50'000);
    CHECK(g.count("sk.zero_hero") == 1);
    run(130'000);
    CHECK(g.count("sk.bare_minimum") == 1 && g.count("sk.something_from_nothing") == 0);
    g.shell();
    const auto visits = st::load(folder / st::kFileName).visits;
    CHECK(visits.size() == 3 && visits[0].counter(st::kZeroStatsKey) == 0 && visits[1].counter(st::kZeroStatsKey) == 0 && visits[2].counter(st::kZeroStatsKey) == 1);
    // the moves changed in the middle: nobody's
    g.s.rules = 3;
    g.level(0);
    g.line(kLine, 150'000);
    g.s.rules = 4;
    g.line(kLine, 160'000);
    g.shell();
    CHECK(st::load(folder / st::kFileName).visits.back().counter(st::kRulesKey) == 9);
    sco::zero_stats_in_play = nullptr;
    fs::remove_all(folder);
}

// goals, gaps, and the sets that are there only with their import
void test_goals_and_imports() {
    tr::Import discs;
    discs.gaps4 = {{0x13, 2314, 100, "A GAP"}};
    discs.goals4.levels.resize(opentony::runtime::thps4::kLevels);
    for (std::size_t l = 0; l + 1 < opentony::runtime::thps4::kLevels; ++l) {
        for (auto& goal : discs.goals4.levels[l].goals) {
            goal.type = opentony::runtime::thps4::kCount;
        }
    }
    for (const bool imported : {false, true}) {
        const fs::path folder = fresh_folder("goals");
        Game g(folder);
        CHECK(g.load(imported ? discs : tr::Import{}) == 0);
        g.s.mode = 1;
        g.level(32);
        g.play(6);
        g.s.goals = 1u << 3;
        g.poll();
        CHECK(g.count("t4.party_planner") == (imported ? 1 : 0));
        g.level(0);
        g.play(6);
        CHECK(g.count("t2.house_guest") == 0);
        g.level(9);
        g.line({"Kickflip", "[DROPPING IN ON TONY]"}, 500);
        CHECK(g.count("t2.house_guest") == 1);
        fs::remove_all(folder);
    }
}

void test_a_platinum_follows() {
    const fs::path folder = fresh_folder("platinum");
    std::vector<tr::Entry> all;
    for (std::size_t k = 0; k < tr::kCount; ++k) {
        const tr::Trophy& t = tr::kRows[k];
        if (t.set == tr::Set::Thps2 && t.grade != tr::Grade::Platinum && std::string(t.id) != "t2.house_guest") {
            all.push_back({static_cast<int>(k), "2025-01-01 00:00:00", tr::How::Past, 0, 0});
        }
    }
    CHECK(tr::append_log(folder / tr::kLogName, all));
    Game g(folder);
    CHECK(g.load() == 0);
    g.level(9);
    g.line({"Kickflip", "[DROPPING IN ON TONY]"}, 500);
    CHECK(g.count("t2.house_guest") == 1 && g.count("t2.thps2_platinum") == 1 && g.earned.back().trophy == tr::find("t2.thps2_platinum"));
    CHECK(g.earned.back().how == tr::How::Play && g.earned.back().date == col::local_date(g.wall));
    g.line({"Kickflip", "[DROPPING IN ON TONY]"}, 600);
    g.shell();
    CHECK(g.in_log("t2.thps2_platinum") == 1);
    fs::remove_all(folder);
}

// what `current` gives is what the file gets
void test_the_visit_in_play_is_the_files() {
    const fs::path folder = fresh_folder("current");
    Game g(folder);
    g.s.mode = 1;
    st::Visit now;
    g.level(0);
    CHECK(!g.collector.current(now));
    g.line(kLine, 5'000);
    g.line({"Kickflip", "[A GAP]"}, 7'000);
    g.bail(2);
    g.play(30);
    CHECK(g.collector.current(now));
    g.shell();
    st::Visit file = st::load(folder / st::kFileName).visits.at(0);
    file.cells.clear();
    file.bail_spots.clear();
    file.cell_size = 0;
    CHECK(st::format_visit(now) == st::format_visit(file));
    CHECK(!g.collector.current(now));
    fs::remove_all(folder);
}

// a long visit with many tricks and gaps, nearly the whole table still to earn, looked at once a second and at each line: well under the 0.2 ms a check may take
void test_the_cost() {
    const fs::path folder = fresh_folder("cost");
    Game g(folder);
    CHECK(g.load() == 0);
    g.level(0);
    for (int k = 0; k < 150; ++k) {
        g.line({"Trick " + std::to_string(k), "{Special " + std::to_string(k) + "}", "[GAP " + std::to_string(k) + "]"}, 100 + k);
    }
    g.play(300, 60);
    const tw::Watch::Cost& cost = g.watch.cost();
    const double average = cost.all_ms / static_cast<double>(cost.checks);
    std::printf("trophies: %lld checks, the longest %.3f ms, %.4f ms on average\n", static_cast<long long>(cost.checks), cost.longest_ms, average);
    CHECK(cost.checks >= 450 && cost.checks < 1000);
    CHECK(average < 0.2);
    fs::remove_all(folder);
}

void test_the_preview() {
    CHECK(tw::parse_preview("").poll == 0 && tw::parse_preview("x").trophies.empty() && tw::parse_preview("0:sk.linked_up").trophies.empty());
    CHECK(tw::parse_preview("900").poll == 900 && tw::parse_preview("900").trophies == std::vector<int>{0});
    const tw::Preview two = tw::parse_preview("12:t2.thps2_platinum,none,sk.linked_up");
    CHECK(two.poll == 12 && two.trophies == (std::vector<int>{tr::find("t2.thps2_platinum"), tr::find("sk.linked_up")}));
}

}  // namespace

int main() {
    test_earned_once();
    test_past_play_is_silent();
    test_what_does_not_count();
    test_sums_count_once();
    test_the_world_comes_late();
    test_runs();
    test_zero_stats();
    test_goals_and_imports();
    test_a_platinum_follows();
    test_the_visit_in_play_is_the_files();
    test_the_cost();
    test_the_preview();
    if (g_failures != 0) {
        std::fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("trophy watch: ok\n");
    return 0;
}
