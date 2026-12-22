// THPS4's own career in play (plans THPS4career.md F3): the host's side of runtime/thps4_career.hpp. A run on rows 0..7 of the THPS4 set in game mode 1 with the
// import's goals (goals4.bin, sk4items.psx) sets thps4::hooks(); every other run leaves it null and plays as it did.
//
// Once a frame of the skater's physics (SkaterKit::handle_timer) the state machine gets the skater's state and its events are done here: a start zeroes the score,
// the combo's leftovers and the special meter, keeps the place for a retry and pulses the links of the goal's icon node (TRG_ExecuteCommandList: the level makes the
// letters); an end signals them (TRG_SendSignalToNodes: the level takes them away with command 0x12e). The run's deadline word (+0x2cc8) is written each frame
// from the goal's clock, so the HUD's clock, its flash and its beeps are the game's own.
//
// OT_THPS4_CAREER=1 (until F6's page): OT_QUICK_MODE=career on a THPS4 level, and Arcade's FREE SKATE picks of THPS4's levels, are career runs.
#include "standalone_options.hpp"

#include "guest_arena.hpp"
#include "kit_bridge.hpp"

#include "../../launcher/thpsource2/core/bindings.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/thps4_career.hpp"
#include "../../runtime/thps4_hooks.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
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
constexpr std::uint32_t kPowerUpList = 0x0056b830;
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
constexpr std::int32_t kBannerTicks = 180;
constexpr std::int32_t kFreeRoamTicks = 300;

struct Play {
    int level = -1;
    t4::Career career;
    t4::Hooks hooks{};
    std::map<std::uint32_t, int> icons;     // object -> goal row, this run's
    std::map<int, std::uint32_t> got;       // level -> goals got since the program started (F6 keeps them)
    bool has_icons = false;
    bool fresh = true;                      // the run's first frame is still to come
    std::int32_t clock = 0;
    struct {
        std::uint32_t position[3], angles[2];
        std::uint8_t orientation[kOrientationBytes];
    } place{};
    std::string banner, banner_name;
    bool banner_good = false;
    std::int32_t banner_until = 0;
    std::int32_t opening_until = 0;
    std::vector<std::pair<std::uint32_t, int>> pause;   // the pause menu's lines: a guest string, 0 retry or 1 end
    std::uint32_t text_retry = 0, text_end = 0;
    bool pad = false;
};
Play g;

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
    return !grounded(skater) || retail<std::uint32_t>(skater + kCombo) != 0 || retail<std::int32_t>(skater + kStackCount) > 0;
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

void banner(const char* what, int row, bool good) {
    g.banner = what;
    g.banner_name = g.career.goal(row).name;
    g.banner_good = good;
    g.banner_until = retail<std::int32_t>(kAnimationClock) + kBannerTicks;
}

void act(std::uint32_t skater, const std::vector<t4::Event>& events) {
    for (const t4::Event& e : events) {
        if (e.started) {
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
            icon_links(e.row, kExecuteList);
            g.banner_until = 0;
            g.opening_until = 0;
            say("goal " + name_of(e.row) + " started, " + std::to_string(g.career.goal(e.row).seconds) + " s, target " + std::to_string(g.career.target(e.row)));
            break;
        case t4::Event::kGot:
            g.got[g.level] = g.career.got();
            call_native_or_seam(kPlaySound, {kSoundGot, 0x2000, 0});
            banner("GOAL COMPLETE", e.row, true);
            say("goal " + name_of(e.row) + " got (goals " + std::to_string(g.career.got()) + ")");
            break;
        case t4::Event::kFailed:
            call_native_or_seam(kPlaySound, {kSoundTimeUp, 0x2000, 0});
            banner("GOAL FAILED", e.row, false);
            say("goal " + name_of(e.row) + " failed");
            break;
        case t4::Event::kEnded:
            say("goal " + name_of(e.row) + " ended");
            break;
        }
    }
}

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

bool frame(std::uint32_t skater) {
    if (!g.career.in_play() || retail<std::uint32_t>(kStatus) != 0) {
        return true;
    }
    const std::int32_t now = retail<std::int32_t>(kAnimationClock);
    if (g.fresh) {
        g.fresh = false;
        g.clock = now;
        g.opening_until = g.has_icons ? now + kFreeRoamTicks : now;   // (Little Big World has no goals to speak of)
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
    act(skater, g.career.tick(t));
    if (g.career.phase() == t4::Phase::kFreeRoam) {
        zero_score(skater);   // the score counts only inside a goal
    } else if (g.career.phase() == t4::Phase::kBriefing) {
        stop(skater);
    }
    retail<std::int32_t>(skater + kDeadline) = now + (g.career.active() >= 0 ? g.career.clock() : 120 * 60);
    show_icons();
    return true;
}

bool powerup_model(std::uint32_t kind, std::uint32_t node, std::uint32_t& checksum, bool& hidden) {
    hidden = false;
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
    return false;   // the items of F4 and F5
}

void powerup_made(std::uint32_t object, std::uint32_t kind, std::uint32_t node) {
    if (!t4::icon_kind(kind)) {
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
    call_native_or_seam(kPlaySound, {kSoundLetter, 0x2000, 0});
    act(skater, g.career.letter(kind, static_cast<std::uint16_t>(node), in_combo(skater)));
    return true;
}

void left_area(std::uint32_t row) { act(retail<std::uint32_t>(0x0056a858), g.career.left_area(row)); }

bool clock_shown() { return g.career.active() >= 0; }

// The grab button (the console's circle) as this player has it: the keyboard's first key, and the pad's button when one is plugged in. The keyboard's entry for
// it is named KICK: the game reads GRAB's keys as the flip and KICK's as the grab (PadInput::build_action_mask, slots 2 and 3); the pad's names are right
std::string select_name() {
    std::string key = "GRAB";
    for (std::uint32_t pair = kPairs; retail<std::uint32_t>(pair) != 0; pair += 8) {
        if (std::strncmp(arena::host<const char>(retail<std::uint32_t>(pair)), "KICK", 5) == 0) {
            const std::uint8_t code = retail<std::uint8_t>(retail<std::uint32_t>(pair + 4));
            const std::uint32_t text = retail<std::uint32_t>(kKeyNames + 4 * code);
            if (code != 0 && text != 0) {
                key = thpsource2::key_label(arena::host<const char>(text));
            }
            break;
        }
    }
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (!g.pad) {
        return key;
    }
    const std::string button = thpsource2::pad_button_name(retail<std::int32_t>(kJoyGrab));
    return button.substr(0, button.find(" /")) + " OR " + key;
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
        const std::int32_t y = block(c.lines(row, c.goal(row).briefing), 0x68, 0xb0, false);
        put(out, "MOVE TO START", kMiddle, y + 8, 0xa0, false, true);
    } else if (c.phase() == t4::Phase::kRunning) {
        std::vector<std::string> hud = c.lines(c.active(), c.goal(c.active()).hud);
        const std::string word = c.word();
        if (word.empty() || hud.empty()) {
            block(hud, 0x40, 0xa0, true);
        } else {   // S-K-A-T-E and C-O-M-B-O: the letters, the ones got bright, in place of the text's first line (the word itself)
            for (std::size_t k = 0; k < word.size(); ++k) {
                put(out, std::string(1, word[k]), kMiddle - 40 + 20 * static_cast<std::int32_t>(k), 0x44, 0x100, (c.letters() & (1u << k)) != 0);
                if ((c.letters() & (1u << k)) == 0) {
                    out.back().r = out.back().g = out.back().b = 0x30;
                }
            }
            hud.erase(hud.begin());
            block(hud, 0x58, 0xa0, false);
        }
    } else if (now < g.banner_until) {
        put(out, g.banner, kMiddle, 0x50, 0x100, g.banner_good, g.banner_good);
        put(out, g.banner_name, kMiddle, 0x64, 0xb0, false);
    } else if (c.prompt() >= 0) {
        put(out, c.goal(c.prompt()).name, kMiddle, 0x54, 0xe0, true);
        put(out, "PRESS " + select_name() + " TO START", kMiddle, 0x68, 0xb0, false);
    } else if (now < g.opening_until) {
        block(t4::plain_lines(level_set_thps4_goals().free_roam, 0), 0x54, 0xb0, false);
    }
}

std::uint32_t pause_line(int index) {
    if (index == 0) {
        g.pause.clear();
        if (g.career.last() >= 0) {
            g.pause.emplace_back(g.text_retry, 0);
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
    act(retail<std::uint32_t>(0x0056a858), g.pause[static_cast<std::size_t>(index)].second == 0 ? g.career.retry() : g.career.end());
}

void retry() {
    if (g.career.last() >= 0) {
        act(retail<std::uint32_t>(0x0056a858), g.career.retry());
    }
}

}  // namespace

bool thps4_career_switch() { return switched_on() && !level_set_thps4_goals().empty(); }

void thps4_prepare(int level, bool career) {
    t4::hooks() = nullptr;
    g.career.clear();
    g.level = -1;
    if (!career || runtime::host_options().level_set != runtime::level_set::kThps4 || !runtime::level_set::imported_row(level) || level_set_thps4_goals().empty()) {
        return;
    }
    g.level = level;
    if (g.text_retry == 0) {
        g.text_retry = guest_text("RETRY LAST GOAL");
        g.text_end = guest_text("END CURRENT GOAL");
        g.hooks.items_name = guest_text("sk4items");
    }
    g.hooks.frame = frame;
    g.hooks.powerup_model = powerup_model;
    g.hooks.powerup_made = powerup_made;
    g.hooks.powerup_taken = powerup_taken;
    g.hooks.left_area = left_area;
    g.hooks.clock_shown = clock_shown;
    g.hooks.lines = lines;
    g.hooks.pause_line = pause_line;
    g.hooks.pause_chosen = pause_chosen;
    g.hooks.retry = retry;
    g.hooks.items_region = 0xff;
    t4::hooks() = &g.hooks;
    say("a career run on level " + std::to_string(level));
}

void thps4_run_begins() {
    if (t4::hooks() == nullptr) {
        return;
    }
    int count = 0;
    const auto* levels = runtime::level_set::imported_levels(runtime::level_set::kThps4, &count);
    std::vector<std::uint8_t> trg;
    if (g.level >= 0 && g.level < count) {
        std::string file = std::string(levels[g.level].trg) + ".trg";
        std::transform(file.begin(), file.end(), file.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        trg = level_set_import_file(runtime::level_set::kThps4, file);
    }
    const std::vector<t4::Powerup> powerups = t4::trg_powerups(trg);
    g.icons.clear();
    g.has_icons = std::any_of(powerups.begin(), powerups.end(), [](const t4::Powerup& p) { return t4::icon_kind(p.kind); });
    g.fresh = true;
    g.banner_until = g.opening_until = 0;
    (void)g.career.begin(level_set_thps4_goals(), g.level, 0, g.got[g.level], powerups);   // (the difficulty: F6, the order of opening)
    say("free roam on level " + std::to_string(g.level) + ", " + std::to_string(powerups.size()) + " power-up nodes, goals got " + std::to_string(g.career.got()));
}

bool thps4_active() { return t4::hooks() != nullptr; }
bool thps4_holds_skater() { return t4::hooks() != nullptr && g.career.phase() == t4::Phase::kBriefing; }
void thps4_pad(bool connected) { g.pad = connected; }

}  // namespace opentony::kitdll
