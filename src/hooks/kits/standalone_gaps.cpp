// Arcade's GAP ATTACK (standalone_gaps.hpp; plans gapattack.md G2). The run is a single session (two minutes, its menus); here its score word (the skater's +0x16c) is
// kept at the points of the different gaps landed, each its own points once (split_rounds.hpp GapCounter, as the Split Screen's Gap Hunt counts them), the gap gates are on with each gap's state (in the combo,
// landed), and the page of the gaps got and missed is made. What is a gap and when it lands is the game's own code; the names that count are the gates' (the level's gaps
// that can be landed), so a run can get all of them.
#include "standalone_gaps.hpp"

#include "arcade_results.hpp"
#include "guest_arena.hpp"
#include "kit_bridge.hpp"
#include "standalone_options.hpp"
#include "standalone_split.hpp"
#include "../../runtime/gap_gates.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/park_extended.hpp"   // in_gap_rows: the gaps of a park
#include "../../runtime/retail_memory.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace opentony::kitdll {
namespace {

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kLoopExit = 0x0056a8d0;          // 0 while the level loop runs, 7 while a level loads (a Retry too)
constexpr std::uint32_t kGStatus = 0x00561bfc;
constexpr std::uint32_t kGameMode = 0x00533f38;          // 3 a single session
constexpr std::uint32_t kPlayerOne = 0x0056a858;
constexpr std::uint32_t kAnimationClock = 0x005685f4;    // 60 a second of game time
constexpr std::uint32_t kSkScore = 0x16c;
constexpr std::uint32_t kSkLanded = 0x172;
constexpr std::uint32_t kSkBailed = 0x174;
constexpr std::uint32_t kSkPool = 0x2a8;                 // a landing's points on their way into the score, a step a frame (Panel::display_score)
constexpr std::uint32_t kSkStack = 0x918;                // the trick stack: entries of 0x28 bytes, the name's address at +0, the kind at +0x10 (2 a gap)
constexpr std::uint32_t kSkStackCount = 0x2858;
constexpr std::uint32_t kSkDeadline = 0x2cc8;            // the run's end on the animation clock, 0 over
constexpr std::uint32_t kPlaySound = 0x004ad620;
constexpr std::uint32_t kSoundLetter = 0x14;             // a letter picked up

struct Run {
    splitrounds::GapCounter counter;
    std::vector<std::string> names;    // the level's gaps, as the game's list has them
    bool listed = false;
    bool ended = false;
    std::int32_t limit = 0;            // the most time left seen: the run's length
    std::int32_t elapsed = 0;          // ticks
    std::int32_t clock = 0;
    std::uint32_t points = 0, pool = 0, written = 0;
    bool given = false;
    std::size_t shown = 0, pending = 0;
} g;
bool g_word_kept = false;   // the skater's score word is a run's gap points: from its first write until the next level loads, also when the mode has been left

void say(const std::string& line) {
    std::printf("gap attack: %s\n", line.c_str());
    std::fflush(stdout);
}

bool plausible(std::uint32_t skater) { return skater >= 0x00400000u && skater < 0x7fe00000u; }

std::int64_t run_ms() { return static_cast<std::int64_t>(g.elapsed) * 1000 / 60; }

void tell_gates() {
    namespace gates = runtime::gap_gates;
    const auto& landed = g.counter.landed_gaps();
    const auto pending = g.counter.pending();
    if (landed.size() == g.shown && pending.empty() && g.pending == 0) {
        return;
    }
    g.shown = landed.size();
    g.pending = pending.size();
    for (const std::string& name : g.names) {
        const std::string key = splitrounds::gap_key(name);
        gates::set_state(0, name, landed.count(key) != 0 ? gates::State::done : pending.count(key) != 0 ? gates::State::pending : gates::State::open);
    }
}

// The run's skater while it is played, 0 when none is
std::uint32_t skater_in_play() {
    if (!runtime::host_options().gap_attack || g.ended || retail<std::uint32_t>(kLoopExit) != 0 || retail<std::uint32_t>(kGameMode) != 3) {
        return 0;
    }
    const std::uint32_t skater = retail<std::uint32_t>(kPlayerOne);
    return plausible(skater) ? skater : 0;
}

// At every poll and again just before each frame's draw (HostOptions::before_level_draw), as split_keep_scores: the count, the points, the score word
void count() {
    const std::uint32_t skater = skater_in_play();
    if (skater == 0 || !g.listed) {
        return;
    }
    const std::int32_t clock = retail<std::int32_t>(kAnimationClock);
    if (const std::int32_t deadline = retail<std::int32_t>(skater + kSkDeadline); deadline != 0) {
        g.limit = std::max(g.limit, deadline - clock);
        g.elapsed = g.limit - (deadline - clock);
    } else {   // the time is up, the last combo still going
        g.elapsed += std::max(0, clock - g.clock);
    }
    g.clock = clock;
    const std::size_t before = g.counter.found();
    g.counter.poll(retail<std::uint16_t>(skater + kSkLanded), retail<std::uint16_t>(skater + kSkBailed), retail<std::uint32_t>(skater + kSkStackCount),
                   [skater](std::uint32_t k) { return gap_stack_entry(skater, k); }, run_ms());
    // OT_GAP_TEST=N: the level's first N gaps are given after a second, where a headless run cannot land them (as OT_SPEED_RUN_TEST its goals)
    static const long test = [] {
        const char* text = std::getenv("OT_GAP_TEST");
        return text != nullptr && *text != '\0' ? std::strtol(text, nullptr, 10) : 0L;
    }();
    if (test > 0 && !g.given && g.elapsed >= 60) {
        g.given = true;
        for (std::size_t k = 0; k < g.names.size() && k < static_cast<std::size_t>(test); ++k) {
            g.counter.give(g.names[k], run_ms());
        }
    }
    const std::uint32_t found = static_cast<std::uint32_t>(g.counter.found());
    const std::uint32_t score = static_cast<std::uint32_t>(std::max<std::int64_t>(0, g.counter.points()));
    runtime::host_options().hud_gaps_found = static_cast<int>(found);
    if (found > before) {
        call_native_or_seam(kPlaySound, {kSoundLetter, 0x2000, 0});
        say(std::to_string(found) + " of " + std::to_string(g.names.size()) + " at " + opentony::scores::run_time(run_ms()) + ", score " + std::to_string(score));
    }
    // the points: what the play put into the pool, or straight into the word
    const std::uint32_t pool = retail<std::uint32_t>(skater + kSkPool), word = retail<std::uint32_t>(skater + kSkScore);
    g.points += (pool > g.pool ? pool - g.pool : 0) + (word > g.written ? word - g.written : 0);
    g.pool = pool;
    if (word != score) {
        retail<std::uint32_t>(skater + kSkScore) = score;
    }
    g.written = score;
    g_word_kept = true;
    const std::size_t pending = g.pending;
    tell_gates();
    if (g.pending != pending) {
        say(std::to_string(g.pending) + " in the combo");
    }
}

int gaps_page(int top, std::vector<runtime::HostOptions::ArcadeText>& out) {
    out.clear();
    std::vector<arcade_results::GapRow> rows;
    for (const bool got : {true, false}) {
        for (const std::string& name : g.names) {
            if ((g.counter.landed_gaps().count(splitrounds::gap_key(name)) != 0) == got) {
                rows.push_back({runtime::gap_gates::plain_name(name), got});
            }
        }
    }
    const int level = opentony::scores::set_level(runtime::host_options().level_set, static_cast<int>(retail<std::uint32_t>(0x0056a898)));
    const bool extended = runtime::host_options().extended_font_characters;
    for (const arcade_results::Text& t : arcade_results::gap_page(opentony::scores::level_name(opentony::scores::as_thps1(level)), rows, top)) {
        runtime::HostOptions::ArcadeText a;
        a.text = arcade_results::extended_count_text(t.text, extended);
        a.x = t.x;
        a.y = t.y;
        a.scale = t.scale;
        a.r = t.r;
        a.g = t.g;
        a.b = t.b;
        a.justify = t.justify;
        out.push_back(std::move(a));
    }
    return arcade_results::gap_page_last(rows.size());
}

}  // namespace

splitrounds::GapCounter::Entry gap_stack_entry(std::uint32_t skater, std::uint32_t k) {
    const std::uint32_t at = skater + kSkStack + k * 0x28;
    splitrounds::GapCounter::Entry e;
    const std::uint32_t name = retail<std::uint32_t>(at);
    // a string of the image or the heap, or of a level set's window (the gap names of THPS1's, THPS3's and THPS4's levels)
    const bool in_window = level_set_window_committed() && name >= runtime::level_set::kWindow && name + 64 <= runtime::level_set::kWindow + runtime::level_set::kWindowSize;
    if ((name >= 0x00400000u && name < 0x7fe00000u) || in_window || runtime::park_extended::in_gap_rows(name)) {
        for (std::uint32_t n = 0; n < 64; ++n) {
            const char c = static_cast<char>(retail<std::uint8_t>(name + n));
            if (c == 0) {
                break;
            }
            e.name += c;
        }
    }
    e.gap = retail<std::int32_t>(at + 0x10) == 2 || (!e.name.empty() && e.name.front() == '[');
    return e;
}

void gap_attack_each_poll() {
    runtime::HostOptions& host = runtime::host_options();
    static bool installed = false;
    static bool always = false;   // OT_GAP_GATES: the gates in every run
    if (!installed) {
        installed = true;
        always = host.gap_gates;
        if (host.arcade && !arena::kFlat) {   // the gates are the 64-bit build's
            host.arcade_gaps_page = gaps_page;
        }
    }
    const GameOptions& o = game_options();
    const bool on = !arena::kFlat && o.quick_level >= 0 && o.quick_mode == QuickMode::GapAttack && !split_options().active;
    if (on != host.gap_attack) {
        host.gap_attack = on;
        host.before_level_draw = on ? &count : nullptr;
        host.hud_gaps_label = on;
        host.hud_score_kept = on;
        host.hud_gaps_total = 0;
        host.hud_gaps_found = 0;
        host.gap_gates = always || on;
        runtime::gap_gates::reset_states(0);
        g = {};
    }
    if (!on) {
        if (retail<std::uint32_t>(kLoopExit) != 0) {
            g_word_kept = false;
        }
        return;
    }
    if (retail<std::uint32_t>(kLoopExit) != 0) {   // a level loads, or a Retry: a new run
        if (g.listed) {
            g = {};
            runtime::gap_gates::reset_states(0);
        }
        host.gap_gates = true;
        return;
    }
    if (!g.listed && skater_in_play() != 0) {
        if (const runtime::gap_gates::Level* level = runtime::gap_gates::current(kit_memory()); level != nullptr) {
            for (const runtime::gap_gates::Gap& gap : level->gaps) {
                g.names.push_back(gap.name);
                g.counter.worth(gap.name, gap.points);
            }
            g.counter.only(g.names);
            g.listed = true;
            g.written = retail<std::uint32_t>(skater_in_play() + kSkScore);   // (at a Retry's first poll the run before's)
            g.pool = retail<std::uint32_t>(skater_in_play() + kSkPool);
            host.hud_gaps_total = static_cast<int>(g.names.size());
            say("the run starts, " + std::to_string(g.names.size()) + " gaps");
        }
    }
    count();
}

bool gap_attack_end(GapRun& out) {
    if (!runtime::host_options().gap_attack) {
        return false;
    }
    count();
    runtime::host_options().gap_gates = false;   // the results and menus stand on the plain level; the next load has them again
    out.found = static_cast<int>(g.counter.found());
    out.total = static_cast<int>(g.names.size());
    out.points = std::max<std::int64_t>(0, g.counter.points());
    out.time_ms = g.counter.last_new_ms();
    if (!std::exchange(g.ended, true)) {   // (the game ends a run twice when it is left from the pause)
        say("the run ends, " + std::to_string(out.found) + " of " + std::to_string(out.total) + ", score " + std::to_string(out.points) + ", " + std::to_string(g.points) + " points of tricks");
    }
    return true;
}

bool gap_attack_points(std::uint32_t& points) {
    if (!runtime::host_options().gap_attack && !g_word_kept) {
        return false;
    }
    points = g.points;
    return true;
}

}  // namespace opentony::kitdll
