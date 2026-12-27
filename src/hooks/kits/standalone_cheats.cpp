// The cheats in play (plans Cheats.md M1; the table and the rules: runtime/cheats.hpp): which are on now, for the scores, the stats, the trophies and the careers; none in
// Arcade Mode and the launcher's Split Screen, whatever a save or an earlier screen left (host_options.hpp cheats_off); and the "CHEATS ACTIVE" banner, which the video DLL
// draws as it does a trophy's card (standalone_trophy_card.cpp), so never over one and never in F8's pictures.
//
// The launcher's cheats (M3; runtime/cheat_choice.hpp Layer): laid over the career's own when its image is made or loaded, never at a poll, as the game's Cheats menu writes
// all its rows when it is left; the career's own go into the file.
//
//   OT_CHEATS=perfectbalance,weight=90,allstats=13   on from the first menu; Classic Mode and a Quick Start only
//   OT_CHEAT_BANNER=1   the banner (the launcher always sets it); not with OT_HIDE_HUD
#include "standalone_cheats.hpp"

#include "cheat_banner.hpp"
#include "kit_bridge.hpp"
#include "standalone_options.hpp"
#include "standalone_stats.hpp"      // message_in_play
#include "standalone_trophies.hpp"

#include "../../runtime/cheat_choice.hpp"
#include "../../runtime/host_options.hpp"
#include "guest_arena.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include "win32_posix.h"
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace opentony::kitdll {

namespace {

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kLoopExit = 0x0056a8d0;   // 0 while a level runs, 7 while one loads
constexpr std::uint32_t kPlayerOne = 0x0056a858;
constexpr std::uint32_t kStatus = 0x00561bfc;     // GStatus: 0 playing, 1 the pause menu
constexpr std::uint32_t kWeight = 0x0056a396;     // Weight's value, 100 among the last things Career::reset_save_image writes: polls come while it is still at work
constexpr std::uint32_t kDemo = 0x00561990;       // byte
constexpr std::uint32_t kReplay = 0x0056e5d8;     // 2: one is shown
constexpr std::uint32_t kBlood = 0x00533fa0;      // 1 on
constexpr std::uint32_t kMatch = 0x006a3d60;      // byte: NetGame::stash_career_state has the ten words it clears for a match

// the words Career::set_cheat and the level's launch keep for a list cheat (Stud's is kStatsWord, a cheat's own)
constexpr std::uint32_t kKept[] = {0x0056a8ec, 0x0056a890, 0x0056db8c, 0x0056a88c};

cheatbanner::Banner g_banner;
std::uint64_t g_used = 0;   // the one-time ones used in this visit to a level
bool g_run_over = false;    // after an "End run": its menus were seen, so the next play is a run of its own
std::uint64_t g_said = 0;
cheats::Layer g_layer;      // the launcher's cheats and the career's own

struct Memory {
    std::uint8_t byte(std::uint32_t address) const { return retail<std::uint8_t>(address); }
    std::uint32_t word(std::uint32_t address) const { return retail<std::uint32_t>(address); }
    void set_byte(std::uint32_t address, std::uint8_t v) const { retail<std::uint8_t>(address) = v; }
    void set_word(std::uint32_t address, std::uint32_t v) const { retail<std::uint32_t>(address) = v; }
} g_memory;

void career_replaced() {
    const bool first = !g_layer.laid();
    g_layer.replaced(g_memory);
    if (first) {
        cheats_assume(cheats::on_now(cheats_state()) & cheats::bits(g_layer.wanted()));
    }
}
void cheats_chosen() { g_layer.chosen(g_memory); }
void career_write(bool done) { g_layer.write(g_memory, done); }

void say(const std::string& line) {
    std::printf("cheats: %s\n", line.c_str());
    std::fflush(stdout);
}

void used(int id, bool in_level) {
    const cheats::Cheat& cheat = cheats::kCheats[static_cast<std::size_t>(id)];
    say(std::string("used: ") + cheat.name);
    if (in_level) {   // (on the main menu there is no run for it to spoil)
        g_used |= cheats::bit(cheat.id);
        g_run_over = false;
    }
}

void switch_all_off() {
    const cheats::State state = cheats_state();
    std::string off;
    for (const cheats::Cheat& cheat : cheats::kCheats) {
        if (!cheats::is_on(state, cheat.id)) {
            continue;
        }
        off += (off.empty() ? "" : ", ") + std::string(cheat.name);
        if (const int at = cheats::list_index(cheat.id); at >= 0) {
            retail<std::uint8_t>(cheats::kList + 4 * static_cast<std::uint32_t>(at) + 2) = cheat.kind == cheats::Kind::Weight ? 100 : 0;
        }
        cheats::set_word(cheat.id, 0, [](std::uint32_t address, std::uint32_t v) { retail<std::uint32_t>(address) = v; });
    }
    for (const std::uint32_t address : kKept) {
        if (retail<std::uint32_t>(address) != 0) {
            retail<std::uint32_t>(address) = 0;
        }
    }
    if (static bool said = false; !off.empty() && !said) {
        said = true;
        say("none outside Classic Mode, switched off: " + off);
    }
}

bool banner_wanted() {
    static const bool wanted = [] {
        const auto on = [](const char* name) { const char* value = std::getenv(name); return value != nullptr && *value != '\0' && std::strcmp(value, "0") != 0; };
        return on("OT_CHEAT_BANNER") && !on("OT_HIDE_HUD");
    }();
    return wanted && !runtime::host_options().cheats_off;
}

void copy(const std::string& text, char* out, int size) {
    std::snprintf(out, static_cast<std::size_t>(size), "%s", text.c_str());
}

}  // namespace

cheats::State cheats_state() {
    return cheats::read_state([](std::uint32_t address) -> std::uint32_t { return retail<std::uint8_t>(address); },
                              [](std::uint32_t address) -> std::uint32_t {
                                  if (address == kBlood && retail<std::uint8_t>(kMatch) != 0) {   // a match (Horse) borrows the words and leaves them 0: no cheat of the player's
                                      return 1;
                                  }
                                  return retail<std::uint32_t>(address);
                              }, game_options().unlock_levels);
}

std::uint64_t cheats_on() { return runtime::host_options().cheats_off ? 0 : cheats::on_now(cheats_state()) | g_used; }

bool cheats_stop_scores() { return cheats::stops_scores(cheats_state(), cheats_on()); }

bool cheats_start(bool unlock_all) {
    runtime::HostOptions& host = runtime::host_options();
    if (host.cheats_off) {
        return false;
    }
    const char* text = std::getenv("OT_CHEATS");
    const cheats::Choice choice = cheats::parse(text != nullptr ? text : "");
    host.cheats_listed = unlock_all ? (1u << cheats::kListCount) - 1 : static_cast<std::uint32_t>(cheats::bits(choice) & ((1u << cheats::kListCount) - 1));
    if (choice.any()) {
        say("from the launcher: " + cheats::format(choice));
        g_layer.start(choice);
        host.career_replaced = career_replaced;
        host.cheats_chosen = cheats_chosen;
        host.career_write = career_write;
    }
    return choice.of(cheats::Id::AllSkaters) != 0;
}

void cheats_assume(std::uint64_t on) { g_banner.assume(on); }

void cheats_each_poll() {
    if (runtime::host_options().cheats_off) {
        switch_all_off();
        return;
    }
    runtime::host_options().cheat_used = used;
    if (g_layer.wanted().any() && !g_layer.laid() && retail<std::uint8_t>(kWeight) != 0) {   // the image was made before the options were read
        career_replaced();
    }
    const std::uint32_t loop = retail<std::uint32_t>(kLoopExit), status = retail<std::uint32_t>(kStatus);
    if (loop == 7) {
        g_used = 0;
    } else if (status > 1) {
        g_run_over = true;
    } else if (status == 0 && g_run_over) {
        g_used &= ~cheats::bit(cheats::Id::EndRun);
    }
    const std::uint64_t on = cheats_on();
    if (on != g_said) {
        g_said = on;
        const cheatbanner::Text text = cheatbanner::text_of(cheats_state(), on);
        say(on == 0 ? "none on" : "on: " + text.names + (text.note.empty() ? "" : " (nothing counts)"));
    }
    if (!banner_wanted()) {
        return;
    }
    g_banner.poll(on, loop == 0 && status == 0 && retail<std::uint32_t>(kPlayerOne) != 0 && retail<std::uint8_t>(kDemo) == 0 && retail<std::uint32_t>(kReplay) != 2);
    if (g_banner.due() && trophies_as_messages() && trophies_waiting() == 0 && message_in_play_possible()) {   // no letters for the card
        const cheatbanner::Text text = cheatbanner::text_of(cheats_state(), on);
        message_in_play(cheatbanner::kHead, text.names + (text.note.empty() ? "" : ". " + text.note));
        g_banner.shown();
    }
}

}  // namespace opentony::kitdll

// For the card (standalone_trophy_card.cpp in the video DLL), on the thread that polls the input, as the trophies' exports
extern "C" __declspec(dllexport) int __cdecl ot_standalone_cheat_banner_due() {
    using namespace opentony::kitdll;
    return g_banner.due() && !trophies_as_messages() ? 1 : 0;
}
// its two lines, the second empty while scores count; it is not due any more
extern "C" __declspec(dllexport) void __cdecl ot_standalone_cheat_banner_take(char* names, char* note, int size) {
    using namespace opentony::kitdll;
    const cheatbanner::Text text = cheatbanner::text_of(cheats_state(), cheats_on());
    copy(text.names, names, size);
    copy(text.note, note, size);
    g_banner.shown();
}
