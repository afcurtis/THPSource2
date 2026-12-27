// THPS4's own career in play (plans THPS4career.md F3 to F5): the host's side of runtime/thps4_career.hpp. A run on rows 0..7 of the THPS4 set in game mode 1 with the
// import's goals (goals4.bin, sk4items.psx) sets thps4::hooks(); every other run leaves it null and plays as it did.
//
// Once a frame of the skater's physics (SkaterKit::handle_timer) the state machine gets the skater's state and its events are done here: a start zeroes the score,
// the combo's leftovers and the special meter, keeps the place for a retry and pulses the links of the goal's icon node (TRG_ExecuteCommandList: the level makes the
// letters); an end signals them (TRG_SendSignalToNodes: the level takes them away with command 0x12e). The run's deadline word (+0x2cc8) is written each frame
// from the goal's clock, so the HUD's clock, its flash and its beeps are the game's own.
//
// What a trigger, a script or the score panel reports (a gap closed, a combo landed, 0x42c0, the goal's area left) reaches the state machine at once, and what it
// answers is done at the next frame of physics (`later`): an end runs the level's own commands, and the interpreter it came from is not finished with its own.
//
// Arcade's CAREER starts these runs from its THPS4 page (F6); what a skater has got, taken and bought is kitdll::arcade_career4's (Saves\arcade_career4.tsv, written as
// each thing is got). A run with a cheat on plays on and keeps nothing.
//
// OT_THPS4_CAREER=1 (the probes'): OT_QUICK_MODE=career on a THPS4 level is a career run without Arcade; it is kept for the session only.
// OT_THPS4_GOT=BITS (hex): these rows count as got when a level is entered, for the probes to reach goals behind others.
// OT_THPS4_TOTAL=N[,1] adds N goals (and a pro's goal) got on other levels, for the pros' rows; OT_THPS4_ITEMS=BITS (hex) has the level's items taken.
#include "arcade_career4.hpp"
#include "career_store.hpp"
#include "standalone_moves.hpp"
#include "standalone_new_skaters.hpp"
#include "standalone_cheats.hpp"
#include "standalone_options.hpp"
#include "score_recorder.hpp"
#include "standalone_scores.hpp"
#include "standalone_trick_list.hpp"

#include "guest_arena.hpp"
#include "kit_bridge.hpp"

#include "../../launcher/thpsource2/core/bindings.hpp"
#include "../../runtime/front.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/thps4_career.hpp"
#include "../../runtime/moves.hpp"
#include "../../runtime/thps4_hooks.hpp"
#include "../../runtime/thps4_lend.hpp"
#include "../../runtime/trick_database.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace t4 = runtime::thps4;
using Text = runtime::HostOptions::ArcadeText;

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kStatus = 0x00561bfc;              // 0 playing
constexpr std::uint32_t kAnimationClock = 0x005685f4;      // 60 a second of game time
constexpr std::uint32_t kPowerUpList = 0x0056b830, kEnviroList = 0x0056db28;
constexpr std::uint32_t kNext = 0x20, kFlags = 0x04;   // an object's
// the skater
constexpr std::uint32_t kPosition = 0x08, kAngles = 0x14, kVelocity = 0x4c, kScore = 0x16c, kBails = 0x174, kPendingScore = 0x2a8;
constexpr std::uint32_t kDeadline = 0x2cc8, kInput = 0x2ccc, kCombo = 0x2ddc, kSpecial = 0x2f6c, kState = 0x30b8, kStackCount = 0x2858, kStick = 0x31a1;
constexpr std::uint32_t kOrientation = 0x2e58, kOrientationBytes = 0x20;
// the skater's input record: a byte an action every 0x10
constexpr std::uint32_t kGrab = 0x20, kJump = 0x30, kLeft = 0x80, kRight = 0x90, kUp = 0xa0;
constexpr std::uint32_t kPairs = 0x0054ae28;               // the keyboard's {name, pointer to its key codes} pairs, ended by a null name (pad_input.cpp)
constexpr std::uint32_t kKeyNames = 0x0052eff0;
constexpr std::uint32_t kJoyGrab = 0x0054ae0c;             // the pad button of GRAB
constexpr std::uint32_t kGetNodeLinks = 0x004c8550, kExecuteList = 0x004c5b00, kSignalNodes = 0x004c5b60;
constexpr std::uint32_t kPlaySound = 0x004ad620, kItemFlash = 0x0047fe90;
constexpr std::uint32_t kSoundLetter = 0x14, kSoundGot = 0x17c, kSoundTimeUp = 0xa0;   // retail's: a letter, a career goal, the end of a run
constexpr std::uint32_t kGroundHeight = 0x004ca140, kLeaveRail = 0x00494180, kOrientationAngles = 0x0049c8d0, kOrientationBasis = 0x0049c7d0;
constexpr std::uint32_t kLockedOut = 0x2f64;               // the skater is down
constexpr std::uint32_t kInManual = 0x2dd4;                // of the skater; its trick comes on the stack a few frames later
constexpr std::uint32_t kGapList = 0x0056dd58;             // the level's gaps, 0x2c bytes each: +0 kind, +4 id, 0xffff ends them
constexpr std::uint32_t kTricksBin = 0x0056a894;   // the game's TRICKS.BIN, as retail loads it
constexpr std::uint32_t kTrickTable = 0x00568a50;          // player one's trick table (halfwords: count, buttons, script, flags; a count of 0 ends it)
constexpr std::uint32_t kPlayer = 0x0056a858, kFindEnviroItem = 0x004b1ef0;
constexpr std::uint32_t kSkaterSlot = 0x0056c584, kSkaterNames = 0x0053a3b8 + 0x20, kSkaterRowStride = 0x170;   // player one's character; the roster's names
constexpr std::uint32_t kSkaterCount = 20, kCustomSkaters = 13;   // the four Create Skaters' rows stay out of the computer's riders
constexpr std::int32_t kBannerTicks = 180;
constexpr std::int32_t kFreeRoamTicks = 300;
constexpr std::int32_t kFreeScoreTicks = 150;

struct Play {
    int level = -1;
    t4::Career career;
    t4::Hooks hooks{};
    std::map<std::uint32_t, int> icons;     // object -> goal row, this run's
    std::uint32_t before = 0, before_items = 0;   // got and taken as the run began
    int skater = 0;                         // whose progress the run adds to
    int elsewhere = 0;                      // goals got on the other levels, and whether a pro's is among them
    bool pro_elsewhere = false;
    bool cheat = false;                     // a cheat was on in this run: nothing of it is kept
    std::uint32_t lent = 0, lent_items = 0; // OT_THPS4_GOT's and OT_THPS4_ITEMS's: never kept
    std::vector<t4::Event> later;           // to be done at the next frame
    std::int32_t free_points = 0, free_until = 0;   // the last combo landed outside a goal, shown for a moment and counted nowhere
    bool has_icons = false;
    bool fresh = true;                      // the run's first frame is still to come
    std::int32_t clock = 0;
    std::int32_t started = 0;               // the animation clock at the running goal's start
    struct {
        std::uint32_t position[3], angles[2];
        std::uint8_t orientation[kOrientationBytes];
    } place{};
    std::string banner, banner_name;
    bool banner_good = false;
    std::int32_t banner_until = 0;
    std::int32_t opening_until = 0;
    bool old_import = false;            // this run's opening says that importing the disc again brings its own goals: the session's first
    std::vector<std::pair<std::uint32_t, int>> pause;   // the pause menu's lines: a guest string, 0 retry, 1 end, 2 end the heat
    std::uint32_t text_retry = 0, text_end = 0, text_heat = 0;
    std::array<std::uint32_t, t4::kRiders> riders{};   // the running contest's characters, the player's first
    bool pad = false;
    std::string lent_trick;                 // the running goal's trick and its buttons: lent for it, or a special the skater has
    std::vector<std::uint16_t> lent_buttons;   // those buttons (thps4_lend.hpp)
    bool lent_special = false, lent_own = false;
    std::vector<std::uint16_t> table;       // the player's own trick table while one is lent
    std::vector<std::uint16_t> lent_table;  // and the one written over it
    std::vector<std::uint8_t> trg;          // the level's, as imported
    std::vector<std::uint32_t> hidden;      // objects hidden at a goal's start, at a height its moved triggers were at: one it shows (Kona's bar) goes with them
    std::vector<std::pair<std::uint32_t, std::int32_t>> shown;   // and those that went, with how far down
    std::map<std::uint32_t, std::array<std::int32_t, 3>> moved;   // the trigger objects put elsewhere, and where
};
Play g;

// the place a 0x12c asked for, a skater each
struct Teleport {
    std::uint32_t skater = 0;
    std::int32_t from[3]{}, to[3]{}, look[3]{}, speed[3]{};
};
Teleport g_teleports[2];

bool switched_on() {
    static const bool on = [] {
        const char* text = std::getenv("OT_THPS4_CAREER");
        return text != nullptr && *text != '\0' && std::strcmp(text, "0") != 0;
    }();
    return on;
}

void say(const std::string& line) {
    std::printf("thps4: %s\n", line.c_str());
    std::fflush(stdout);
}

namespace c4 = arcade_career4;
CareerStore<c4::Career> g_saved;

c4::Career& saved() {
    if (!g_saved.loaded) {
        g_saved.loaded = true;
        if (const std::filesystem::path folder = scores_folder(); !folder.empty() && runtime::host_options().arcade) {
            const std::filesystem::path path = folder / c4::kFileName;
            say(g_saved.open(path) ? "career progress read" : "the career's progress file cannot be read: this session's is not kept");
            if (std::error_code ec; g_saved.kept() && std::filesystem::exists(path, ec)) {
                (void)g_saved.write();   // (a file that cannot be written is known before a goal is got)
            }
        }
    }
    return g_saved.career;
}

void save() {
    if (!g_saved.write()) {
        say("the career's progress file could not be written");
    }
}

int loaded_skater() {
    const std::uint32_t skater = retail<std::uint32_t>(kSkaterSlot);
    return skater < kSkaterCount ? skater_of_row(static_cast<int>(skater)) : 0;
}

// what the run has got goes to the skater's progress, and to the file at once
void keep() {
    if (g.cheat) {
        say("a cheat was on: not kept");
        return;
    }
    if (saved().of(g.skater).merge(g.level, g.career.got() & ~g.lent, g.career.items() & ~g.lent_items)) {
        save();
    }
}

std::uint32_t guest_text(const char* text) {
    const std::uint32_t at = arena::heap_allocate(static_cast<std::uint32_t>(std::strlen(text)) + 1);
    if (at != 0) {
        std::memcpy(arena::host(at), text, std::strlen(text) + 1);
    }
    return at;
}

std::string name_of(int row) { return std::to_string(row) + " " + g.career.goal(row).name; }

bool grounded(std::uint32_t skater) {
    const std::uint32_t state = retail<std::uint32_t>(skater + kState);
    return state == 0 || state == 7;
}
// the original's test (its skater +0x1994): a trick begun and not yet landed, a manual among them; and what is still on the trick stack
bool in_combo(std::uint32_t skater) {
    return !grounded(skater) || retail<std::uint32_t>(skater + kCombo) != 0 || retail<std::uint32_t>(skater + kInManual) != 0 || retail<std::int32_t>(skater + kStackCount) > 0;
}
bool pressed(std::uint32_t skater, std::uint32_t action) {
    const std::uint32_t record = retail<std::uint32_t>(skater + kInput);
    return record != 0 && retail<std::uint8_t>(record + action) != 0;
}
bool moving_off(std::uint32_t skater) {
    return pressed(skater, kUp) || pressed(skater, kLeft) || pressed(skater, kRight) || pressed(skater, kJump) || std::abs(int{retail<std::int8_t>(skater + kStick)}) > 0x32 ||
           retail<std::int8_t>(skater + kStick + 1) < -40;
}

void zero_score(std::uint32_t skater) {
    retail<std::uint32_t>(skater + kScore) = 0;
    retail<std::uint32_t>(skater + kPendingScore) = 0;
}
void stop(std::uint32_t skater) {
    for (std::uint32_t k = 0; k < 3; ++k) {
        retail<std::uint32_t>(skater + kVelocity + 4 * k) = 0;
    }
}

// the skater put where the goal was started: KILLBRUCE's steps (WorldKit::put_skater_at_restart) with the kept place in place of a restart node, and no fall
void put_back(std::uint32_t skater) {
    for (std::uint32_t k = 0; k < 3; ++k) {
        for (const std::uint32_t field : {kPosition, 0xbcu, 0x2e0cu}) {
            retail<std::uint32_t>(skater + field + 4 * k) = g.place.position[k];
        }
        retail<std::uint32_t>(skater + 0x58 + 4 * k) = 0;
    }
    stop(skater);
    const std::uint16_t bails = retail<std::uint16_t>(skater + kBails);
    call_native_or_seam(0x0048fb20, {skater});             // CBruce__Trick_Bail: the trick run ended
    retail<std::uint16_t>(skater + kBails) = bails;
    for (const std::uint32_t field : {0x2c68u, 0x2de0u, 0x2de8u, 0x2e94u, kCombo, 0x30c0u, kState, 0x29c8u, 0x29e0u, 0x2c78u, 0x2c7cu}) {
        retail<std::uint32_t>(skater + field) = 0;
    }
    call_native_or_seam(0x004904c0, {skater});             // CBruce__ResetTrickBuffers
    call_native_or_seam(0x00496300, {skater});             // Skater_ClearTrickFlags
    call_native_or_seam(0x0046c670, {skater});             // Skater_ResetOrientationRows
    retail<std::uint32_t>(skater + kAngles) = g.place.angles[0];
    retail<std::uint32_t>(skater + kAngles + 4) = g.place.angles[1];
    std::memcpy(arena::host(skater + kOrientation), g.place.orientation, kOrientationBytes);
    call_native_or_seam(0x00410c40, {retail<std::uint32_t>(skater + 0x29b0)});               // its camera settles behind it
    call_native_or_seam(0x00480730, {skater, 0, 0, 0xffffffffu, 0xffffffffu});               // Animation_Start
}

// the links of a goal's icon node: pulsed at its start, signalled at its end (a node with none is left alone: the signal asserts on an empty list)
void icon_links(int row, std::uint32_t action) {
    const int node = g.career.icon_node(row);
    if (node < 0) {
        return;
    }
    const std::uint32_t links = call_native_or_seam(kGetNodeLinks, {static_cast<std::uint32_t>(node)});
    if (links != 0 && retail<std::uint16_t>(links) != 0) {
        call_native_or_seam(action, {links});
    }
}

void banner(const std::string& what, const std::string& name, bool good) {
    g.banner = what;
    g.banner_name = name;
    g.banner_good = good;
    g.banner_until = retail<std::int32_t>(kAnimationClock) + kBannerTicks;
}

constexpr const char* kMedalNames[4] = {"", "BRONZE", "SILVER", "GOLD"};

// 975 is "97.5", as the game's judges show it
std::string tenths(int score) { return std::to_string(score / 10) + "." + std::to_string(score % 10); }

// The level's goal points as things stand (the goals, and the contest's medal)
int points() { return t4::goal_points(g.career.got()); }

// seven of the roster besides the player's skater
void pick_riders() {
    const std::uint32_t own = retail<std::uint32_t>(kSkaterSlot);
    std::uint32_t next = static_cast<std::uint32_t>(retail<std::int32_t>(kAnimationClock)) / 4 % kSkaterCount;
    g.riders[0] = own;
    for (std::size_t k = 1; k < g.riders.size(); ++k) {
        do {
            next = (next + 1) % kSkaterCount;
        } while (next == own || (next >= kCustomSkaters && next < kCustomSkaters + 4) || std::find(g.riders.begin() + 1, g.riders.begin() + static_cast<std::ptrdiff_t>(k), next) != g.riders.begin() + static_cast<std::ptrdiff_t>(k) ||
                 *arena::host<const char>(kSkaterNames + kSkaterRowStride * next) == '\0');
        g.riders[k] = next;
    }
}

void say_heat() {
    const t4::Contest& c = g.career.contest();
    std::string marks;
    for (int j = 0; j < t4::kJudges; ++j) {
        marks += " " + tenths(c.marks(j)) + (c.dropped(j) ? "-" : "");
    }
    say("heat " + std::to_string(c.heat()) + " judged:" + marks + ", score " + tenths(c.score(0, c.heat() - 1)) + ", total " + tenths(c.total(0)) + ", place " +
        std::to_string(c.place() + 1) + (c.over() ? ", medal " + std::to_string(c.medal()) : ""));
}

// The contest that has just been decided, on the launcher's Contests board (the score file), once each time one is skated to its end
void record_contest() {
    const t4::Contest& c = g.career.contest();
    SessionResult result;
    result.level = g.level;
    result.skater = g.skater;
    result.score = c.best_points();
    result.judged = c.total(0);
    result.medal = scores::medal_of_place(c.place());
    result.cheat = g.cheat;
    result.in_run = true;
    scores_session(result);
}

void lend(const t4::Goal& goal);
void give_back();
void look_for_hidden(int row);
void raise_shown();

void act(std::uint32_t skater, const std::vector<t4::Event>& events) {
    for (const t4::Event& e : events) {
        if (e.kind == t4::Event::kGot || e.kind == t4::Event::kFailed || e.kind == t4::Event::kEnded) {
            give_back();
        }
        if (e.started) {
            raise_shown();
            icon_links(e.row, kSignalNodes);
        }
        switch (e.kind) {
        case t4::Event::kPlace:
            put_back(skater);
            say("back to where goal " + name_of(e.row) + " was started");
            break;
        case t4::Event::kStart:
            for (std::uint32_t k = 0; k < 3; ++k) {
                g.place.position[k] = retail<std::uint32_t>(skater + kPosition + 4 * k);
            }
            g.place.angles[0] = retail<std::uint32_t>(skater + kAngles);
            g.place.angles[1] = retail<std::uint32_t>(skater + kAngles + 4);
            std::memcpy(g.place.orientation, arena::host(skater + kOrientation), kOrientationBytes);
            stop(skater);
            zero_score(skater);
            retail<std::uint32_t>(skater + kSpecial) = 0;
            retail<std::uint32_t>(skater + kSpecial + 4) = 0;
            look_for_hidden(e.row);
            g.started = retail<std::int32_t>(kAnimationClock);
            icon_links(e.row, kExecuteList);
            g.banner_until = 0;
            g.opening_until = 0;
            if (g.career.goal(e.row).type == t4::kContest && g.career.contest().heat() == 0) {
                pick_riders();
            }
            lend(g.career.goal(e.row));
            say("goal " + name_of(e.row) + " started, " + std::to_string(g.career.goal(e.row).seconds) + " s, target " + std::to_string(g.career.target(e.row)));
            break;
        case t4::Event::kGot:
            keep();
            call_native_or_seam(kPlaySound, {kSoundGot, 0x2000, 0});
            banner(g.career.goal(e.row).type == t4::kContest ? "GOLD MEDAL" : "GOAL COMPLETE", g.career.goal(e.row).name, true);
            say("goal " + name_of(e.row) + " got (goals " + std::to_string(g.career.got()) + ", points " + std::to_string(points()) + ")");
            break;
        case t4::Event::kBeaten:
            call_native_or_seam(kPlaySound, {kSoundGot, 0x2000, 0});
            say("target " + std::to_string(g.career.beaten()) + " beaten, the next " + std::to_string(g.career.target(e.row)));
            break;
        case t4::Event::kLetter:
            call_native_or_seam(kPlaySound, {kSoundTimeUp, 0x2000, 0});
            say("a letter: " + std::to_string(g.career.letters()));
            break;
        case t4::Event::kHeat:
            keep();   // (the medal, once the last heat is judged)
            stop(skater);
            call_native_or_seam(kPlaySound, {kSoundTimeUp, 0x2000, 0});
            say_heat();
            if (g.career.contest().over()) {
                record_contest();
            }
            break;
        case t4::Event::kFailed:
            call_native_or_seam(kPlaySound, {kSoundTimeUp, 0x2000, 0});
            if (const t4::Contest& contest = g.career.contest(); g.career.goal(e.row).type == t4::kContest && contest.medal() > 0) {
                banner(std::string(kMedalNames[contest.medal()]) + " MEDAL", g.career.goal(e.row).name, true);
            } else {
                banner("GOAL FAILED", g.career.goal(e.row).name, false);
            }
            say("goal " + name_of(e.row) + " failed");
            break;
        case t4::Event::kEnded:
            say("goal " + name_of(e.row) + " ended");
            break;
        }
    }
}

void later(const std::vector<t4::Event>& events) { g.later.insert(g.later.end(), events.begin(), events.end()); }

// the icons' cards: shown by the rules (the state machine's), each run's objects as powerup_made named them, as long as the list still has them
void show_icons() {
    for (std::uint32_t object = retail<std::uint32_t>(kPowerUpList); object != 0; object = retail<std::uint32_t>(object + kNext)) {
        const auto found = g.icons.find(object);
        if (found == g.icons.end()) {
            continue;
        }
        const std::uint16_t flags = retail<std::uint16_t>(object + kFlags);
        retail<std::uint16_t>(object + kFlags) = static_cast<std::uint16_t>(g.career.icon_shown(found->second) ? flags & ~0x41u : flags | 0x41u);
    }
}

void go(std::uint32_t skater, const std::int32_t (&to)[3], const std::int32_t (&look)[3]);

// (the ground physics the trigger came from writes the old orientation back after it: done at the next frame, with the speed from before any wall behind the trigger)
void teleport(std::uint32_t skater, const std::int32_t to[3], const std::int32_t look[3]) {
    Teleport& t = g_teleports[skater == retail<std::uint32_t>(kPlayer) ? 0 : 1];
    t.skater = skater;
    std::copy_n(to, 3, t.to);
    std::copy_n(look, 3, t.look);
    for (std::uint32_t k = 0; k < 3; ++k) {
        t.from[k] = retail<std::int32_t>(skater + kPosition + 4 * k);
        t.speed[k] = retail<std::int32_t>(skater + kVelocity + 4 * k);
    }
}
bool teleport_frame(std::uint32_t skater) {
    for (Teleport& t : g_teleports) {
        if (t.skater != skater || skater == 0) {
            continue;
        }
        t.skater = 0;
        for (std::uint32_t k = 0; k < 3; ++k) {   // (put elsewhere since: the run ended on the trigger and a new one began)
            if (std::abs((retail<std::int32_t>(skater + kPosition + 4 * k) >> 12) - (t.from[k] >> 12)) > 500) {
                return false;
            }
        }
        for (std::uint32_t k = 0; k < 3; ++k) {
            retail<std::int32_t>(skater + kVelocity + 4 * k) = t.speed[k];
        }
        go(skater, t.to, t.look);
        return true;
    }
    return false;
}

// a goal's noun without the spin it asks for: "360 ROCKET AIR" is ROCKET AIR, "540" nothing
std::string without_spin(const std::string& noun) {
    const std::size_t at = noun.find_first_not_of("0123456789");
    return at == std::string::npos ? std::string() : at > 0 && noun[at] == ' ' ? noun.substr(at + 1) : noun;
}

// The rows this game cannot play: a gap that is not in the level's list, and a trick no name of the game's own TRICKS.BIN has in it (the score panel's match:
// without case, anywhere in the name) and that is no move. The stand-ins of thps4_standins.cpp and the disc's own tricks leave none
bool known_trick(const std::string& noun) {
    const std::uint32_t bin = retail<std::uint32_t>(kTricksBin);
    if (bin == 0) {
        return false;
    }
    const char* first = arena::host<const char>(bin);
    const auto same = [](char a, char b) { return std::toupper(static_cast<unsigned char>(a)) == std::toupper(static_cast<unsigned char>(b)); };
    const auto has = [&](const std::string& text) { return std::search(first, first + tricks_image_size(), text.begin(), text.end(), same) != first + tricks_image_size(); };
    return noun == "REVERT" || noun == "PIVOT" || has(noun) || has(without_spin(noun));   // (no noun: any trick)
}

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

// The player's trick table in play and the tricks of the game's TRICKS.BIN; false before they are there
constexpr std::size_t kTableWords = 0x200;
template <typename Use>
bool with_tricks(Use&& use) {
    const std::uint32_t bin = retail<std::uint32_t>(kTricksBin), at = retail<std::uint32_t>(kTrickTable);
    if (bin == 0 || at == 0) {
        return false;
    }
    std::vector<std::uint8_t> image(tricks_image_size());
    std::memcpy(image.data(), arena::host<const std::uint8_t>(bin), image.size());
    std::vector<std::uint16_t> table(kTableWords);
    std::memcpy(table.data(), arena::host<const std::uint16_t>(at), 2 * kTableWords);
    table.resize(t4::table_size(table));
    try {
        use(runtime::TrickDatabase::build(image), table);
    } catch (const runtime::TrickDatabaseFault&) {
        return false;
    }
    return true;
}

void write_table(const std::vector<std::uint16_t>& table) {
    if (const std::uint32_t at = retail<std::uint32_t>(kTrickTable); at != 0) {
        std::memcpy(arena::host<std::uint16_t>(at), table.data(), 2 * table.size());
    }
}

// What was lent goes: the player's own table back (the game makes it anew at each run's start as well)
void give_back() {
    g.lent_trick.clear();
    if (!g.table.empty()) {
        write_table(g.table);
        g.table.clear();
        say("the lent trick given back");
    }
}

// A run left in the middle of a goal: the game makes the table anew for the next run; should what was lent be there still, it goes
void drop_lent() {
    const std::uint32_t at = retail<std::uint32_t>(kTrickTable);
    if (!g.table.empty() && at != 0 && std::memcmp(arena::host<std::uint16_t>(at), g.lent_table.data(), 2 * g.lent_table.size()) == 0) {
        give_back();
    }
    g.table.clear();
    g.lent_trick.clear();
}

// A goal's trick that is on none of the skater's buttons is lent for the goal (thps4_lend.hpp)
void lend(const t4::Goal& goal) {
    give_back();
    (void)with_tricks([&](const runtime::TrickDatabase& tricks, const std::vector<std::uint16_t>& own) {
        const std::optional<t4::Lent> trick = t4::lend(tricks, own, goal);
        if (!trick) {
            return;
        }
        if (!trick->own) {
            const std::vector<std::uint16_t> table = t4::with_lent(own, *trick);
            if (table.empty()) {
                say("no room to lend " + trick->name);
                return;
            }
            g.table = own;
            g.lent_table = table;
            write_table(table);
        }
        g.lent_trick = upper(trick->name) + ": " + t4::buttons_text(*trick);
        g.lent_buttons = trick->buttons;
        g.lent_special = trick->special;
        g.lent_own = trick->own;
        say((trick->own ? "the skater's own " : "lent: ") + g.lent_trick + (trick->special ? " (special)" : ""));
    });
}

// Hooks::lent_scripts: a level loads the animations of the player's tricks only, so those its goals may lend are named with them
void lent_scripts(std::vector<std::uint32_t>& out) {
    (void)with_tricks([&](const runtime::TrickDatabase& tricks, const std::vector<std::uint16_t>& own) {
        for (const t4::Goal& goal : level_set_thps4_goals().levels[static_cast<std::size_t>(g.level)].goals) {
            if (const std::optional<t4::Lent> trick = t4::lend(tricks, own, goal); trick && !trick->own) {
                out.push_back(trick->source);
            }
        }
    });
}

bool known_gap(std::uint32_t id) {
    for (std::uint32_t at = retail<std::uint32_t>(kGapList); at != 0 && retail<std::uint16_t>(at + 4) != 0xffff; at += 0x2c) {
        if (retail<std::uint16_t>(at + 4) == id) {
            return true;
        }
    }
    return false;
}

// the gaps' triggers this game's skaters do not reach, put where they do (Goal::moves)
void move_triggers() {
    for (int row = 0; row < static_cast<int>(t4::kRows); ++row) {
        const t4::Goal& goal = g.career.goal(row);
        for (std::uint32_t at = goal.kind_off != 0 ? retail<std::uint32_t>(kGapList) : 0; at != 0 && retail<std::uint16_t>(at + 4) != 0xffff; at += 0x2c) {
            if (retail<std::uint16_t>(at + 4) == goal.argument) {
                retail<std::uint16_t>(at) = static_cast<std::uint16_t>(retail<std::uint16_t>(at) & ~goal.kind_off);
            }
        }
        for (const t4::Goal::Move& move : goal.moves) {
            const std::vector<std::uint32_t> triggers = t4::trg_gap_triggers(g.trg, static_cast<std::uint32_t>(goal.argument + move.gap));
            for (int k = 0; k < static_cast<int>(triggers.size()); ++k) {
                const std::uint32_t object = move.trigger < 0 || move.trigger == k ? call_native_or_seam(kFindEnviroItem, {triggers[static_cast<std::size_t>(k)]}) : 0;
                if (object == 0) {
                    continue;
                }
                const auto at = [&](std::uint32_t axis) -> volatile std::int32_t& { return retail<std::int32_t>(object + kPosition + 4 * axis); };
                std::array<std::int32_t, 3> place = {at(0), at(1), at(2)};
                if (const auto done = g.moved.find(object); done != g.moved.end() && done->second == place) {   // (not twice, had a run begun on the same objects)
                    continue;
                }
                for (std::uint32_t axis = 0; axis < 3; ++axis) {
                    place[axis] += move.by[axis] * 4096;
                    at(axis) = place[axis];
                }
                g.moved[object] = place;
            }
        }
    }
}

// What the running goal's links show at the height its triggers were at before move_triggers (the bar of Kona's height checks) goes down with them, and back up
// before the goal's end: the level's commands (0x8d) show and hide it by the box it stands in
constexpr std::int32_t kShownBy = 20;   // ticks into the goal: its links wait 5 frames
constexpr std::int32_t kNearHeight = 100 * 4096;

bool hidden_object(std::uint32_t object) { return (retail<std::uint16_t>(object + kFlags) & 0x41) != 0; }

void look_for_hidden(int row) {
    g.hidden.clear();
    g.shown.clear();
    for (const t4::Goal::Move& move : g.career.goal(row).moves) {
        for (const std::uint32_t checksum : t4::trg_gap_triggers(g.trg, static_cast<std::uint32_t>(g.career.goal(row).argument + move.gap))) {
            const std::uint32_t trigger = call_native_or_seam(kFindEnviroItem, {checksum});
            if (trigger == 0 || move.by[1] == 0) {
                continue;
            }
            const std::int32_t height = retail<std::int32_t>(trigger + kPosition + 4) - move.by[1] * 4096;
            for (std::uint32_t object = retail<std::uint32_t>(kEnviroList); object != 0; object = retail<std::uint32_t>(object + kNext)) {
                if (hidden_object(object) && std::abs(retail<std::int32_t>(object + kPosition + 4) - height) < kNearHeight &&
                    std::find(g.hidden.begin(), g.hidden.end(), object) == g.hidden.end()) {
                    g.hidden.push_back(object);
                }
            }
        }
    }
}

void lower_shown() {
    const t4::Goal& goal = g.career.goal(g.career.active());
    for (const std::uint32_t object : g.hidden) {
        if (!hidden_object(object)) {
            const std::int32_t down = goal.moves.front().by[1] * 4096;
            retail<std::int32_t>(object + kPosition + 4) = retail<std::int32_t>(object + kPosition + 4) + down;
            g.shown.emplace_back(object, down);
            char text[80];
            std::snprintf(text, sizeof text, "object %08x goes %d down with its trigger", static_cast<unsigned>(object), static_cast<int>(down >> 12));
            say(text);
        }
    }
    g.hidden.clear();
}

void raise_shown() {
    for (const auto& [object, down] : g.shown) {
        retail<std::int32_t>(object + kPosition + 4) = retail<std::int32_t>(object + kPosition + 4) - down;
    }
    g.shown.clear();
    g.hidden.clear();
}

// (at the run's first frame: TRICKS.BIN is loaded after the level's objects)
void find_lacking() {
    const t4::Career& c = g.career;
    std::uint32_t lacking = 0;
    std::string playable, hidden;
    for (int row = 0; row < static_cast<int>(t4::kRows); ++row) {
        const t4::Goal& goal = c.goal(row);
        if (goal.type == t4::kEmpty || !t4::Career::playable(goal.type)) {
            continue;
        }
        const std::vector<std::string> nouns = goal.nouns();
        bool able = goal.type != t4::kTrickGap || std::any_of(nouns.begin(), nouns.end(), known_trick);
        if (goal.type == t4::kGap || goal.type == t4::kTrickGap || goal.type == t4::kGapSet) {
            for (std::uint32_t k = 0; k < (goal.type == t4::kGapSet ? goal.noun_count : 1); ++k) {
                able = able && known_gap(static_cast<std::uint32_t>(goal.argument) + k);
            }
        }
        lacking |= able ? 0 : 1u << row;
        (able ? playable : hidden) += " " + std::to_string(row);
    }
    g.career.lack(lacking);
    say("goals playable:" + playable + "; without their trick or gap here:" + (hidden.empty() ? " none" : hidden));
}

// between heats the skater stands: only the briefing is left by moving
void hold_buttons(std::uint32_t skater) {
    const std::uint32_t record = retail<std::uint32_t>(skater + kInput);
    if (record != 0 && g.career.phase() != t4::Phase::kBriefing) {
        for (std::uint32_t action = 0x10; action <= 0xb0; action += 0x10) {
            if (action != kGrab) {   // (the pages' own button)
                retail<std::uint8_t>(record + action) = 0;
            }
        }
        retail<std::uint8_t>(skater + kStick) = 0;
        retail<std::uint8_t>(skater + kStick + 1) = 0;
    }
}

bool frame(std::uint32_t skater) {
    if (!g.career.in_play() || retail<std::uint32_t>(kStatus) != 0) {
        return true;
    }
    g.cheat = g.cheat || cheats_stop_scores();
    const std::int32_t now = retail<std::int32_t>(kAnimationClock);
    if (g.fresh) {
        g.fresh = false;
        find_lacking();
        move_triggers();
        g.clock = now;
        g.opening_until = g.old_import ? now + kFreeRoamTicks : now;   // (the disc's own opening text is not shown: the person, 2026-12-23)
    }
    t4::Tick t;
    t.ticks = std::clamp(now - g.clock, 0, 60);
    g.clock = now;
    for (std::uint32_t k = 0; k < 3; ++k) {
        t.position[k] = retail<std::int32_t>(skater + kPosition + 4 * k) >> 12;
    }
    t.grounded = grounded(skater);
    t.in_combo = in_combo(skater);
    t.select = pressed(skater, kGrab);
    t.moving_off = moving_off(skater);
    t.score = std::int64_t{retail<std::int32_t>(skater + kScore)} + retail<std::int32_t>(skater + kPendingScore);
    t.bails = retail<std::uint16_t>(skater + kBails);
    t.lip = retail<std::uint32_t>(skater + kState) == 8;
    t.grind = retail<std::uint32_t>(skater + kState) == 4;
    t.lip_extensions = runtime::moves::of(skater).lip_extensions;
    t.grind_extensions = runtime::moves::of(skater).grind_extensions;
    std::vector<t4::Event> events;
    events.swap(g.later);
    act(skater, events);
    act(skater, g.career.tick(t));
    if (g.career.phase() == t4::Phase::kFreeRoam) {
        zero_score(skater);   // the score counts only inside a goal
    } else if (thps4_holds_skater()) {
        stop(skater);
        hold_buttons(skater);
    }
    retail<std::int32_t>(skater + kDeadline) = now + (g.career.active() >= 0 ? g.career.clock() : 120 * 60);
    if (!g.hidden.empty() && g.career.active() >= 0 && now - g.started >= kShownBy) {
        lower_shown();
    }
    show_icons();
    return true;
}

bool powerup_model(std::uint32_t kind, std::uint32_t node, std::uint32_t& checksum, bool& hidden, bool& own) {
    hidden = false;
    if (kind == 0x21) {   // (a goal's links make them: the model is the goal's)
        const int row = g.career.active();
        own = true;
        checksum = row >= 0 ? static_cast<std::uint32_t>(g.career.goal(row).argument) : 0;
        return row >= 0 && g.career.goal(row).type == t4::kCollect;
    }
    if (t4::icon_kind(kind)) {
        const int row = g.career.icon_row(static_cast<std::uint16_t>(node));
        checksum = 0xbff3c824;
        hidden = !g.career.icon_shown(row);
        return row >= 0;
    }
    if (kind == 0x10 || kind == 0x12) {
        checksum = 0xd5108e8c;
        return (g.career.got() & (1u << 26)) == 0;
    }
    static constexpr std::pair<std::uint32_t, std::uint32_t> kLetters[] = {{1, 0x1a9a0cd3}, {2, 0x132c40f8}, {3, 0xfd2221d4}, {7, 0x6d9d3c45}, {4, 0x2328a71c},
                                                                           {5, 0x311d55d4}, {6, 0x2ebf22ca}, {10, 0x29b68a16}, {15, 0x34524351}};
    for (const auto& [letter, model] : kLetters) {
        if (letter == kind) {
            checksum = model;
            return g.career.word()[0] != '\0';   // (a goal's links make them; none outside one)
        }
    }
    if (kind >= 0x18 && kind <= 0x1a) {
        checksum = kind == 0x18 ? 0xb053c9c8 : kind == 0x19 ? 0xba297025 : 0xdf4700de;
        const int index = g.career.item_index(static_cast<std::uint16_t>(node));
        return index >= 0 && (g.career.items() & (1u << index)) == 0;
    }
    return false;
}

void powerup_made(std::uint32_t object, std::uint32_t kind, std::uint32_t node) {
    if (kind == 0x21) {
        g.career.collectable(static_cast<std::uint16_t>(node));
    }
    if (!t4::icon_kind(kind)) {
        g.icons.erase(object);   // (made where an icon was)
        return;
    }
    g.icons[object] = g.career.icon_row(static_cast<std::uint16_t>(node));
    // the original's tints: green, yellow, red, a pro's blue (Object flash of no frames: a standing colour)
    const std::uint32_t rgb = kind == 0x15 ? 0x108010 : kind == 0x16 ? 0x108080 : kind == 0x17 ? 0x101080 : 0x801010;
    call_native_or_seam(kItemFlash, {object, 0, rgb & 0xff, rgb >> 8 & 0xff, rgb >> 16 & 0xff});
}

bool powerup_taken(std::uint32_t kind, std::uint32_t node, std::uint32_t skater) {
    if (t4::icon_kind(kind) || !g.career.in_play()) {
        return false;
    }
    if (kind == 0x10 || kind == 0x12) {
        act(skater, g.career.tape());
        return true;
    }
    if (kind == 0x21) {
        if (retail<std::uint32_t>(skater + kLockedOut) != 0) {
            return false;
        }
        call_native_or_seam(kPlaySound, {kSoundLetter, 0x2000, 0});
        const std::vector<t4::Event> events = g.career.collect();
        say("item of node " + std::to_string(node) + " taken, " + (events.empty() ? g.career.progress() : "the last"));
        act(skater, events);
        return true;
    }
    if (kind >= 0x18 && kind <= 0x1a) {
        call_native_or_seam(kPlaySound, {kSoundGot, 0x2000, 0});
        const std::vector<t4::Event> events = g.career.item(static_cast<std::uint16_t>(node));
        const std::string count = std::to_string(std::popcount(g.career.items())) + " OF " + std::to_string(g.career.item_count()) + " ITEMS IN THIS LEVEL";
        banner(kind == 0x18 ? "DECK FOUND" : kind == 0x19 ? "MUSIC TRACK FOUND" : "STAT POINT FOUND", count, true);
        say(g.banner + ", " + count);
        keep();
        act(skater, events);
        return true;
    }
    call_native_or_seam(kPlaySound, {kSoundLetter, 0x2000, 0});
    act(skater, g.career.letter(kind, static_cast<std::uint16_t>(node), in_combo(skater)));
    return true;
}

void left_area(std::uint32_t row) {
    const std::vector<t4::Event> events = g.career.left_area(row);
    if (!events.empty()) {
        say("the goal's area left (" + std::to_string(row) + ")");
    }
    later(events);
}

void out_of_bounds() {
    say("out of bounds");
    later(g.career.out_of_bounds());
}

void counted() {
    if (g.career.active() < 0 || g.career.goal(g.career.active()).type != t4::kCount) {
        return;
    }
    const std::vector<t4::Event> events = g.career.count();
    say(events.empty() ? "counted: " + g.career.progress() : "counted: the last");
    later(events);
}

bool goal_got(std::uint32_t row) { return row < t4::kRows && (g.career.got() & (1u << row)) != 0; }

void gap_done(std::uint32_t id) {
    say("gap " + std::to_string(id) + " closed");
    later(g.career.gap(id, in_combo(retail<std::uint32_t>(kPlayer))));
}

bool gap_crossed(std::uint32_t id, std::uint32_t kind) {
    if (((kind & t4::kGapSpine) == 0 || level_set_thps4_goals().disc_tricks) && !g.career.crossing(id)) {
        return false;   // (a spine gap waits for a spine transfer: SkaterKit::physics_dispatcher)
    }
    const std::uint32_t skater = retail<std::uint32_t>(kPlayer), state = retail<std::uint32_t>(skater + kState);
    if (state >= 1 && state <= 3 && retail<std::uint32_t>(skater + kLockedOut) == 0) {
        say("gap " + std::to_string(id) + " crossed");
        later(g.career.gap(id));
    }
    return true;
}

// (the score word itself stays 0 outside a goal, so nothing that reads it knows of this)
std::int32_t free_score() {
    if (!g.career.in_play() || g.career.phase() != t4::Phase::kFreeRoam) {
        return -1;
    }
    const bool over = retail<std::int32_t>(kAnimationClock) >= g.free_until || retail<std::int32_t>(retail<std::uint32_t>(kPlayer) + kStackCount) > 0;
    if (over) {
        g.free_until = 0;
    }
    return over ? 0 : g.free_points;
}

void landed(const std::vector<std::string>& tricks, std::int32_t points) {
    if (g.career.phase() == t4::Phase::kFreeRoam) {
        g.free_points = std::max(points, 0);
        g.free_until = retail<std::int32_t>(kAnimationClock) + kFreeScoreTicks;
    }
    std::string line;
    for (const std::string& trick : tricks) {
        line += (line.empty() ? "" : " + ") + trick;
    }
    later(g.career.landed(tricks));
    if (g.career.active() >= 0) {
        say("landed: " + line + (g.career.progress().empty() ? "" : " (" + g.career.progress() + ")"));
    }
}

// 0x12c (exe 0x8005175c): the skater at `to`, as high above it as above the ground before, turned to `look` with its speed; off the rail when on one
void go(std::uint32_t skater, const std::int32_t (&to)[3], const std::int32_t (&look)[3]) {
    std::int32_t above = 0;
    if (retail<std::uint32_t>(skater + kState) == 4) {
        call_native_or_seam(kLeaveRail, {skater});
    } else {
        const std::int32_t ground = static_cast<std::int32_t>(call_native_or_seam(kGroundHeight, {skater + kPosition, 0, 8000}));
        above = ground == -1 ? 0 : ground - retail<std::int32_t>(skater + kPosition + 4);
    }
    for (std::uint32_t k = 0; k < 3; ++k) {
        for (const std::uint32_t field : {kPosition, 0xbcu, 0x2e0cu}) {
            retail<std::int32_t>(skater + field + 4 * k) = to[k] - (k == 1 ? above : 0);
        }
    }
    // the orientation's columns are left, up and backward (Q12 shorts): turned about the vertical, and the velocity with them, till the skater faces from `to` to `look`
    const auto cell = [&](std::uint32_t row, std::uint32_t column) -> volatile std::int16_t& { return retail<std::int16_t>(skater + kOrientation + 6 * row + 2 * column); };
    const double angle = std::atan2(static_cast<double>(look[0]) - to[0], static_cast<double>(look[2]) - to[2]) - std::atan2(-static_cast<double>(cell(0, 2)), -static_cast<double>(cell(2, 2)));
    const double sine = std::sin(angle), cosine = std::cos(angle);
    const auto turn = [&](double& x, double& z) {
        const double was = x;
        x = x * cosine + z * sine;
        z = z * cosine - was * sine;
    };
    for (std::uint32_t column = 0; column < 3; ++column) {
        double x = cell(0, column), z = cell(2, column);
        turn(x, z);
        cell(0, column) = static_cast<std::int16_t>(std::clamp(std::lround(x), -4096L, 4096L));
        cell(2, column) = static_cast<std::int16_t>(std::clamp(std::lround(z), -4096L, 4096L));
    }
    double x = retail<std::int32_t>(skater + kVelocity), z = retail<std::int32_t>(skater + kVelocity + 8);
    turn(x, z);
    call_native_or_seam(kOrientationBasis, {skater});
    call_native_or_seam(kOrientationAngles, {skater});
    call_native_or_seam(0x00410c40, {retail<std::uint32_t>(skater + 0x29b0)});   // its camera settles behind it
    // (one of the calls stops the skater)
    retail<std::int32_t>(skater + kVelocity) = static_cast<std::int32_t>(std::lround(x));
    retail<std::int32_t>(skater + kVelocity + 8) = static_cast<std::int32_t>(std::lround(z));
    say("teleported to " + std::to_string(to[0] >> 12) + "," + std::to_string(to[1] >> 12) + "," + std::to_string(to[2] >> 12));
}

bool clock_shown() { return g.career.phase() == t4::Phase::kBriefing || g.career.phase() == t4::Phase::kRunning; }

bool page_shown() { return g.career.phase() == t4::Phase::kJudged || g.career.phase() == t4::Phase::kStandings; }

// The grab button (the console's circle) as this player has it: the pad's button, or the keyboard's first key when the keyboard was used last or there is no pad. The keyboard's entry for
// it is named KICK: the game reads GRAB's keys as the flip and KICK's as the grab (PadInput::build_action_mask, slots 2 and 3); the pad's names are right
std::string key_of(const char* entry);
std::string select_name() {
    if (runtime::host_options().prompt_token != nullptr) {   // the button prompts (standalone_prompts.cpp): its picture
        const std::string shown = runtime::host_options().prompt_token(runtime::prompts::Action::kCircle, 0);
        if (g.pad && !shown.empty()) {
            return shown;
        }
    }
    const std::string key = key_of("KICK");
    if (!g.pad) {
        return runtime::host_options().prompt_token != nullptr ? runtime::prompts::key_words(key) : key;
    }
    const std::string button = thpsource2::pad_button_name(retail<std::int32_t>(kJoyGrab));
    return button.substr(0, button.find(" /"));
}

// The first key of an entry of the game's [KEYBOARD], in capitals ("GRAB" when it has none)
std::string key_of(const char* entry) {
    std::string key = "GRAB";
    for (std::uint32_t pair = kPairs; retail<std::uint32_t>(pair) != 0; pair += 8) {
        if (std::strncmp(arena::host<const char>(retail<std::uint32_t>(pair)), entry, std::strlen(entry) + 1) == 0) {
            const std::uint8_t code = retail<std::uint8_t>(retail<std::uint32_t>(pair + 4));
            const std::uint32_t text = retail<std::uint32_t>(kKeyNames + 4 * code);
            if (code != 0 && text != 0) {
                key = thpsource2::key_label(arena::host<const char>(text));
            }
            break;
        }
    }
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return key;
}

// The button groups of a goal's text ("F D": right, square; the letters of the disc's s2symbol.fnt) and its shoulder buttons' names, as the device in use has them: only
// with the button prompts, else none (they are left out). Where the goal's trick is on other buttons here (g.lent_buttons), those: a text with one group shows them, one with
// a choice of groups shows none
t4::Buttons goal_buttons(const std::string& text) {
    if (runtime::host_options().prompt_token == nullptr) {
        return {};
    }
    std::size_t marks = 0;
    for (std::size_t at = text.find("^^|"); at != std::string::npos; at = text.find("^^|", at + 3)) {
        ++marks;
    }
    return [marks](const std::string& group) -> std::string {
        namespace bp = runtime::prompts;
        if (group.empty()) {
            return {};
        }
        std::string wanted = group;
        const bool shoulder = group.size() == 2 && (group[1] == '1' || group[1] == '2') && (group[0] == 'L' || group[0] == 'R');
        if (!shoulder && group != "M" && !g.lent_trick.empty()) {
            constexpr char kLetters[] = " GHEFJIKLBDCA";   // the recogniser's codes (thps4_lend.hpp) as the disc's letters
            wanted = group[0] == 'M' && marks == 2 ? "M " : "";   // (a plus after the shoulder buttons)
            for (const std::uint16_t button : g.lent_buttons) {
                wanted += marks == 2 && button > 0 && button < 13 ? std::string(1, kLetters[button]) : std::string();
            }
        }
        struct Press {
            bp::Action action;
            const char* key;
        };
        const auto press = [](const Press& one) { return g.pad ? runtime::host_options().prompt_token(one.action, 0) : bp::key_words(key_of(one.key)); };
        if (shoulder) {
            const bool left = group[0] == 'L', first = group[1] == '1';
            return press(left ? first ? Press{bp::Action::kL1, "SPINLEFT"} : Press{bp::Action::kL2, "NOLLIE"} : first ? Press{bp::Action::kR1, "SPINRIGHT"} : Press{bp::Action::kR2, "SWITCH"});
        }
        std::string out;
        bool joined = true;   // nothing before, or a plus
        for (const char c : wanted) {
            if (c == 'M') {
                out += g.pad ? "+" : out.empty() ? "+ " : " + ";
                joined = true;
            } else if (c >= 'A' && c <= 'D') {
                constexpr Press kFaces[4] = {{bp::Action::kGrind, "GRIND"}, {bp::Action::kCircle, "KICK"}, {bp::Action::kAccept, "JUMP"}, {bp::Action::kSquare, "GRAB"}};
                const std::string shown = press(kFaces[c - 'A']);
                if (shown.empty()) {   // the player has no button for it
                    return {};
                }
                out += (g.pad || joined ? "" : " + ") + shown;
                joined = false;
            } else if (c >= 'E' && c <= 'L') {
                constexpr const char* kWords[8] = {"LEFT", "RIGHT", "UP", "DOWN", "UP-RIGHT", "UP-LEFT", "DOWN-LEFT", "DOWN-RIGHT"};
                const std::string way = kWords[c - 'E'];
                if (g.pad) {   // a diagonal as its two arrows
                    out += way.find("UP") == 0 ? runtime::host_options().prompt_arrow(0) : way.find("DOWN") == 0 ? runtime::host_options().prompt_arrow(1) : "";
                    out += way.find("LEFT") != std::string::npos ? runtime::host_options().prompt_arrow(2) : way.find("RIGHT") != std::string::npos ? runtime::host_options().prompt_arrow(3) : "";
                } else {
                    out += (joined ? "" : ", ") + way;
                }
                joined = false;
            }
        }
        return out;
    };
}

// The running goal's trick and its buttons, as the texts above name them: the player's own with the button prompts, the actions' names without
std::string lent_line() {
    const t4::Buttons name = goal_buttons("^^|A^^|");
    const std::string buttons = name ? name("A") : std::string();
    return buttons.empty() ? g.lent_trick : g.lent_trick.substr(0, g.lent_trick.find(": ") + 2) + buttons;
}

void put(std::vector<Text>& out, const std::string& text, std::int32_t x, std::int32_t y, std::uint32_t scale, bool bright, bool pulse = false) {
    Text t;
    t.text = text;
    t.x = x;
    t.y = y;
    t.scale = scale;
    if (bright) {
        t.r = 0xb6, t.g = 0x84, t.b = 0x24;
    }
    t.pulse = pulse;
    out.push_back(std::move(t));
}

void lines(std::vector<Text>& out) {
    out.clear();
    const t4::Career& c = g.career;
    if (!c.in_play()) {
        return;
    }
    const std::int32_t now = retail<std::int32_t>(kAnimationClock);
    constexpr std::int32_t kMiddle = 0x100;
    const auto block = [&](const std::vector<std::string>& texts, std::int32_t y, std::uint32_t scale, bool first_bright) {
        for (std::size_t k = 0; k < texts.size(); ++k) {
            put(out, texts[k], kMiddle, y, scale, first_bright && k == 0);
            y += 14;
        }
        return y;
    };
    if (c.phase() == t4::Phase::kBriefing) {
        const int row = c.active();
        put(out, c.goal(row).name, kMiddle, 0x54, 0xe0, true);
        std::int32_t y = block(c.lines(row, c.goal(row).briefing, goal_buttons(c.goal(row).briefing)), 0x68, 0xb0, false);
        if (!g.lent_trick.empty()) {
            put(out, lent_line(), kMiddle, y + 4, 0xa0, true);
            put(out, std::string(g.lent_own ? "" : "LENT FOR THIS GOAL") + (!g.lent_own && g.lent_special ? "  " : "") + (g.lent_special ? "NEEDS A FULL SPECIAL METER" : ""), kMiddle, y + 16, 0x90, false);
            y += 30;
        }
        put(out, "MOVE TO START", kMiddle, y + 8, 0xa0, false, true);
    } else if (c.phase() == t4::Phase::kRunning) {
        std::vector<std::string> hud = c.lines(c.active(), c.goal(c.active()).hud, goal_buttons(c.goal(c.active()).hud));
        const std::string word = c.word();
        if (word.empty() || hud.empty()) {
            const std::int32_t y = block(hud, 0x40, 0xa0, true);
            if (const std::string progress = c.progress(); !progress.empty()) {
                put(out, progress, kMiddle, y, 0xa0, true);
            }
            if (!g.lent_trick.empty()) {
                put(out, lent_line(), kMiddle, y, 0x90, false);
            }
        } else {   // S-K-A-T-E and C-O-M-B-O: the letters, the ones got bright, in place of the text's first line (the word itself)
            if (c.goal(c.active()).type == t4::kHorse) {
                hud.push_back(std::to_string(c.beaten()) + " OF 5 BEATEN");
            }
            for (std::size_t k = 0; k < word.size(); ++k) {
                put(out, std::string(1, word[k]), kMiddle - 40 + 20 * static_cast<std::int32_t>(k), 0x44, 0x100, (c.letters() & (1u << k)) != 0);
                if ((c.letters() & (1u << k)) == 0) {
                    out.back().r = out.back().g = out.back().b = 0x30;
                } else if (c.goal(c.active()).type == t4::kHorse) {   // (those are misses)
                    out.back().r = 0xb4, out.back().g = out.back().b = 0x0a;
                }
            }
            hud.erase(hud.begin());
            block(hud, 0x58, 0xa0, false);
        }
    } else if (c.phase() == t4::Phase::kJudged) {
        const t4::Contest& contest = c.contest();
        put(out, "HEAT " + std::to_string(contest.heat()) + " OVER", kMiddle, 0x38, 0x100, true);
        std::int32_t y = 0x50;
        for (int j = 0; j < t4::kJudges; ++j, y += 0xe) {
            const std::uint8_t shade = contest.dropped(j) ? 0x38 : 0x7a;   // the highest and the lowest do not count
            for (const auto& [text, x] : {std::pair<std::string, std::int32_t>{"JUDGE " + std::to_string(j + 1), 0xb0}, {tenths(contest.marks(j)), 0x130}}) {
                put(out, text, x, y, 0xc0, false);
                out.back().justify = 1;
                out.back().r = out.back().g = out.back().b = shade;
            }
        }
        put(out, "SCORE  " + tenths(contest.score(0, contest.heat() - 1)), kMiddle, y + 6, 0x100, true);
        put(out, "PRESS " + select_name() + " TO GO ON", kMiddle, y + 0x1c, 0xa0, false, true);
    } else if (c.phase() == t4::Phase::kStandings) {
        const t4::Contest& contest = c.contest();
        std::int32_t y = 0x3c;
        put(out, "STANDINGS", kMiddle, y - 0x12, 0x100, true);
        for (int place = 0; place < t4::kRiders; ++place, y += 0xd) {
            const int rider = contest.at(place);
            const std::string name = arena::host<const char>(kSkaterNames + kSkaterRowStride * g.riders[static_cast<std::size_t>(rider)]);
            const auto cell = [&](const std::string& text, std::int32_t x) {
                put(out, text, x, y, 0xa8, rider == 0);
                out.back().justify = 1;
            };
            cell(std::to_string(place + 1), 0x38);
            cell(name, 0x4c);
            for (int heat = 0; heat < t4::kHeats; ++heat) {
                cell(heat < contest.heat() ? tenths(contest.score(rider, heat)) : "-", 0x102 + 0x30 * heat);
            }
            cell(tenths(contest.total(rider)), 0x1a0);
        }
        if (contest.medal() > 0) {
            put(out, std::string(kMedalNames[contest.medal()]) + " MEDAL", kMiddle, 0xb8, 0xe0, true);
            out.back().medal = static_cast<std::uint8_t>(contest.medal());
        } else if (contest.over()) {
            put(out, "NO MEDAL", kMiddle, 0xb8, 0xe0, false);
        }
        put(out, "PRESS " + select_name() + (contest.over() ? " TO GO ON" : " FOR HEAT " + std::to_string(contest.heat() + 1)), kMiddle, 0xd6, 0xa0, false, true);
    } else if (now < g.banner_until) {
        put(out, g.banner, kMiddle, 0x50, 0x100, g.banner_good, g.banner_good);
        put(out, g.banner_name, kMiddle, 0x64, 0xb0, false);
    } else if (c.prompt() >= 0) {
        put(out, c.goal(c.prompt()).name, kMiddle, 0x54, 0xe0, true);
        put(out, "PRESS " + select_name() + " TO START", kMiddle, 0x68, 0xb0, false);
    } else if (now < g.opening_until) {
        block({"IMPORT YOUR THPS4 DISC AGAIN", "FOR ITS OWN GOALS AND TRICKS"}, 0x54, 0xa0, true);
    }
}

// What the last frame before a pause or a retry left to be done: done before the player's own choice, not after it (a goal's end would take away what its retry has
// just made)
void do_later() {
    std::vector<t4::Event> events;
    events.swap(g.later);
    act(retail<std::uint32_t>(kPlayer), events);
}

std::uint32_t pause_line(int index) {
    if (index == 0) {
        if (!g.later.empty()) {
            keep();   // (a goal got at the very frame of the pause, should the run end here)
        }
        g.pause.clear();
        if (g.career.last() >= 0) {
            g.pause.emplace_back(g.text_retry, 0);
        }
        if (g.career.active() >= 0 && g.career.goal(g.career.active()).type == t4::kContest && clock_shown()) {
            g.pause.emplace_back(g.text_heat, 2);
        }
        if (g.career.active() >= 0) {
            g.pause.emplace_back(g.text_end, 1);
        }
    }
    return index >= 0 && index < static_cast<int>(g.pause.size()) ? g.pause[static_cast<std::size_t>(index)].first : 0;
}

void pause_chosen(int index) {
    if (index < 0 || index >= static_cast<int>(g.pause.size())) {
        return;
    }
    const int line = g.pause[static_cast<std::size_t>(index)].second;
    do_later();
    act(retail<std::uint32_t>(kPlayer), line == 0 ? g.career.retry() : line == 1 ? g.career.end() : g.career.end_heat());
}

// VIEW GOALS, and the page after a run (Arcade; FrontScreens::arcade_goals_display)
int goal_page(int top, bool after, std::vector<Text>& out) {
    out.clear();
    const t4::Goals& goals = level_set_thps4_goals();
    const c4::Progress& p = saved().of(g.skater);
    const std::uint32_t got = g.career.got();
    std::vector<c4::Row> rows = c4::goal_rows(goals, g.level, got, g.elsewhere, g.pro_elsewhere);
    const int all = static_cast<int>(rows.size());
    const std::string items = g.career.item_count() > 0 ? "ITEMS " + std::to_string(std::popcount(g.career.items())) + " OF " + std::to_string(g.career.item_count()) : "";
    const auto line = [&](const std::string& text, std::int32_t x, std::int32_t y, std::uint32_t scale, std::uint8_t shade, std::uint8_t justify) {
        put(out, text, x, y, scale, false);
        out.back().r = out.back().g = out.back().b = shade;
        out.back().justify = justify;
    };
    put(out, c4::name_of(g.level) + (after ? "  RUN OVER" : ""), 0x100, 0x1c, 0xe0, true);
    if (all == 0) {
        line("FREE ROAM  NO GOALS HERE", 0x100, 0x60, 0xc0, 0x80, 0);
        return 0;
    }
    if (after) {
        std::erase_if(rows, [](const c4::Row& r) { return (g.before & (1u << r.row)) != 0 || !r.got; });
    }
    const int medal = t4::medal_got(got), medal_before = t4::medal_got(g.before);
    constexpr int kShown = 10;
    const int count = static_cast<int>(rows.size()), shown = after ? 6 : kShown, last = std::max(count - shown, 0);
    top = std::clamp(top, 0, last);
    line("GOALS " + std::to_string(t4::goals_got(got)) + " OF " + std::to_string(all) + (items.empty() ? "" : "   " + items), 0x100, 0x2e, 0xa0, 0x9a, 0);
    std::int32_t y = 0x42;
    if (after) {
        put(out, count > 0 ? "NEW GOALS" : "NO NEW GOALS", 0x100, y, 0xc0, count > 0);
        y += 0x12;
    }
    for (int k = top; k < std::min(top + shown, count); ++k, y += 0xf) {
        const c4::Row& r = rows[static_cast<std::size_t>(k)];
        const std::uint8_t shade = after ? 0x80 : r.got || r.waits ? 0x40 : 0x80;
        line(r.name, 0x40, y, 0xb0, shade, 1);
        if (const std::string right = after ? "" : r.state; !right.empty()) {
            line(right, 0x1c0, y, 0xb0, r.got ? 0x60 : shade, 2);
        }
    }
    if (after) {
        if (medal > medal_before && medal < 3) {
            put(out, std::string(kMedalNames[medal]) + " MEDAL", 0x100, y, 0xb0, true);
        }
        if (g.cheat) {
            line("A CHEAT WAS ON: GOALS AFTER IT ARE NOT KEPT", 0x100, 0xc6, 0xb0, 0x80, 0);
        } else {
            const int fresh = t4::goal_points(got & ~g.lent) - t4::goal_points(g.before & ~g.lent);
            put(out, (fresh > 0 ? "+" + std::to_string(fresh) + "   " : std::string()) + c4::points_text(p.balance()) + " TO SPEND", 0x100, 0xc4, 0xb0, true);
            if (const int row = p.for_sale(goals); row >= 0) {
                line("ENOUGH FOR A NEW LEVEL", 0x100, runtime::host_options().prompt_token != nullptr ? 0xd1 : 0xd4,   // (the line under it stands higher over the line of buttons)
                      0xa0, 0x9a, 0);
            }
        }
    }
    if (last > 0) {
        line(std::to_string(top + 1) + " TO " + std::to_string(std::min(top + shown, count)) + " OF " + std::to_string(count) + "   UP AND DOWN FOR MORE", 0x100, after ? 0xe2 : 0xdc, 0x90, 0x9a, 0);
    }
    return last;
}

void retry() {
    do_later();
    if (g.career.last() >= 0) {
        act(retail<std::uint32_t>(0x0056a858), g.career.retry());
    }
}

}  // namespace

bool thps4_career_switch() { return switched_on() && !level_set_thps4_goals().empty(); }

void thps4_prepare(int level, bool career) {
    static constexpr t4::Teleports kTeleports{teleport, teleport_frame};
    t4::teleports() = &kTeleports;   // (every mode's; only THPS4's levels have the command)
    t4::hooks() = nullptr;
    g.career.clear();
    g.level = -1;
    drop_lent();
    if (!career || runtime::host_options().level_set != runtime::level_set::kThps4 || !runtime::level_set::imported_row(level) || level_set_thps4_goals().empty()) {
        career_trick_list(false);
        return;
    }
    if (retail<std::uint32_t>(kTricksBin) != 0) {   // (never seen: the level select has unloaded it)
        say("TRICKS.BIN is loaded still");
    }
    career_trick_list(level_set_thps4_goals().disc_tricks);
    g.level = level;
    if (g.text_retry == 0) {
        g.text_retry = guest_text("RETRY LAST GOAL");
        g.text_end = guest_text("END CURRENT GOAL");
        g.text_heat = guest_text("END HEAT");
        g.hooks.items_name = guest_text("sk4items");
    }
    g.hooks.frame = frame;
    g.hooks.powerup_model = powerup_model;
    g.hooks.powerup_made = powerup_made;
    g.hooks.powerup_taken = powerup_taken;
    g.hooks.left_area = left_area;
    g.hooks.out_of_bounds = out_of_bounds;
    g.hooks.counted = counted;
    g.hooks.goal_got = goal_got;
    g.hooks.gap_done = gap_done;
    g.hooks.gap_crossed = gap_crossed;
    g.hooks.landed = landed;
    g.hooks.free_score = free_score;
    g.hooks.clock_shown = clock_shown;
    g.hooks.page_shown = page_shown;
    g.hooks.lines = lines;
    g.hooks.pause_line = pause_line;
    g.hooks.pause_chosen = pause_chosen;
    g.hooks.retry = retry;
    g.hooks.goal_page = goal_page;
    g.hooks.lent_scripts = lent_scripts;
    g.hooks.items_region = 0xff;
    t4::hooks() = &g.hooks;
    say("a career run on level " + std::to_string(level) + (level_set_thps4_goals().disc_tricks ? ", the disc's own goals" : ", the goals with stand-ins"));
}

void thps4_run_begins() {
    if (t4::hooks() == nullptr) {
        return;
    }
    int count = 0;
    const auto* levels = runtime::level_set::imported_levels(runtime::level_set::kThps4, &count);
    std::vector<std::uint8_t>& trg = g.trg;
    trg.clear();
    if (g.level >= 0 && g.level < count) {
        std::string file = std::string(levels[g.level].trg) + ".trg";
        std::transform(file.begin(), file.end(), file.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        trg = level_set_import_file(runtime::level_set::kThps4, file);
    }
    const std::vector<t4::Powerup> powerups = t4::trg_powerups(trg);
    g.icons.clear();
    g.later.clear();
    g.free_until = 0;
    g.hidden.clear();
    g.shown.clear();
    g.has_icons = std::any_of(powerups.begin(), powerups.end(), [](const t4::Powerup& p) { return t4::icon_kind(p.kind); });
    g.fresh = true;
    drop_lent();
    g.banner_until = g.opening_until = 0;
    static bool told = false;
    g.old_import = g.has_icons && !level_set_thps4_goals().disc_tricks && !std::exchange(told, true);
    g.skater = loaded_skater();
    g.cheat = cheats_stop_scores();
    const c4::Progress& progress = saved().of(g.skater);
    const c4::Level& stored = progress.level(g.level);
    const auto lent = [](const char* name, std::uint32_t own) {
        const char* bits = std::getenv(name);
        return bits != nullptr ? static_cast<std::uint32_t>(std::strtoul(bits, nullptr, 16)) & ~own : 0u;
    };
    g.lent = lent("OT_THPS4_GOT", stored.got);
    g.lent_items = lent("OT_THPS4_ITEMS", stored.items);
    g.before = stored.got | g.lent;
    g.before_items = stored.items | g.lent_items;
    int elsewhere = 0;
    bool pro = false;
    if (const char* total = std::getenv("OT_THPS4_TOTAL")) {
        elsewhere = std::atoi(total);
        pro = std::strchr(total, ',') != nullptr;
    }
    elsewhere += progress.elsewhere(g.level);
    pro = pro || progress.pro_elsewhere(level_set_thps4_goals(), g.level);
    g.elsewhere = elsewhere;
    g.pro_elsewhere = pro;
    const int difficulty = progress.difficulty(g.level);
    (void)g.career.begin(level_set_thps4_goals(), g.level, difficulty, g.before, powerups);
    g.career.elsewhere(elsewhere, pro);
    g.career.taken(g.before_items);
    g.career.seed(static_cast<std::uint32_t>(retail<std::int32_t>(kAnimationClock)) ^ 0x5a17u);
    say("free roam on level " + std::to_string(g.level) + ", " + std::to_string(powerups.size()) + " power-up nodes, goals got " + std::to_string(g.career.got()) + ", difficulty " +
        std::to_string(difficulty) + ", skater " + std::to_string(g.skater));
}

bool thps4_career_kept(bool again) {
    if (!runtime::host_options().career_thps4) {
        return true;
    }
    (void)saved();
    return g_saved.kept() || (again && g_saved.retry());
}

int thps4_career_state(int row) {
    if (!runtime::host_options().career_thps4) {
        return 0;
    }
    const c4::Progress& p = saved().of(loaded_skater());
    return !p.open(row) ? 0 : p.complete(level_set_thps4_goals(), row) ? 2 : 1;
}

std::string thps4_career_text(int row, bool second) {
    if (!runtime::host_options().career_thps4) {
        return {};
    }
    const c4::Progress& p = saved().of(loaded_skater());
    const bool asking = runtime::host_options().arcade_career_asking == c4::kFirstId + row;
    const bool extended = runtime::host_options().extended_font_characters;
    return second ? p.second_text(level_set_thps4_goals(), row, asking, extended) : p.text(level_set_thps4_goals(), row, asking, extended,
                                                                                             runtime::host_options().prompt_token != nullptr ? runtime::host_options().prompt_token(runtime::prompts::Action::kAccept, 0) : std::string());
}

int thps4_career_buy(int id, bool confirmed) {
    const int row = id - c4::kFirstId;
    if (!runtime::host_options().career_thps4 || row < 0 || row >= c4::kCareerLevels) {
        return 0;
    }
    const t4::Goals& goals = level_set_thps4_goals();
    c4::Progress& p = saved().of(loaded_skater());
    if (p.sale(goals, row) != c4::Sale::kReady) {
        return 0;
    }
    if (!confirmed) {
        return 1;
    }
    (void)p.buy(goals, row);
    save();
    say("level " + std::to_string(row) + " bought for " + std::to_string(p.level(row).paid) + ", " + std::to_string(p.balance()) + " points left, difficulty " +
        std::to_string(p.difficulty(row)));
    return 2;
}

Thps4Totals thps4_totals(int skater) {
    Thps4Totals t;
    if (!runtime::host_options().career_thps4) {
        return t;
    }
    const c4::Totals own = c4::totals(level_set_thps4_goals(), saved().find(skater));
    t.in = true;
    t.goals = own.goals, t.goals_of = own.goals_of, t.gold = own.gold, t.contests = own.contests;
    return t;
}

std::uint32_t thps4_goals_of_run() { return t4::hooks() != nullptr && g.career.in_play() ? g.career.got() & ~g.before & t4::kGoalBits : 0; }
std::string thps4_goal_name(int row) { return g.career.in_play() && row >= 0 && row < static_cast<int>(t4::kRows) ? g.career.goal(row).name : std::string(); }
bool thps4_in_run() {
    const std::uint32_t status = retail<std::uint32_t>(kStatus);
    return t4::hooks() != nullptr && !(runtime::host_options().arcade && runtime::frontend::front::arcade_status(status));
}
bool thps4_active() { return t4::hooks() != nullptr; }
bool thps4_holds_skater() { return t4::hooks() != nullptr && g.career.phase() != t4::Phase::kFreeRoam && g.career.phase() != t4::Phase::kRunning; }
void thps4_pad(bool in_use) { g.pad = in_use; }

}  // namespace opentony::kitdll
