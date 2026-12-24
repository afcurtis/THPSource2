// See standalone_moves.hpp.
#include "standalone_moves.hpp"

#include "guest_arena.hpp"
#include "standalone_options.hpp"
#include "standalone_pictures.hpp"
#include "standalone_trick_list.hpp"
#include "../../launcher/scores.hpp"
#include "../../runtime/front.hpp"
#include "../../runtime/host_options.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace opentony::kitdll {
namespace {

namespace moves = runtime::moves;

struct Setting {
    bool installed = false;
    moves::Choice choice = moves::Choice::thps2;
    std::uint32_t custom = moves::kThps2;
    int forced = 0;
};
Setting& setting() {
    static Setting s;
    return s;
}

// HostOptions::moves_text: one copy a text, for the program's life (the trick history knows a trick by its name's address)
std::uint32_t moves_text(const char* text) {
    static std::map<std::string, std::uint32_t> texts;
    const auto [at, fresh] = texts.try_emplace(text, 0);
    if (at->second == 0) {
        const auto size = static_cast<std::uint32_t>(std::strlen(text)) + 1;
        at->second = arena::heap_allocate(size);
        if (at->second != 0) {
            std::memcpy(arena::host(at->second), text, size);
        }
    }
    return at->second;
}

moves::Rules rules_on(int level_game) {
    const Setting& s = setting();
    return s.installed ? moves::resolve(s.choice, s.custom, level_game, s.forced) : moves::Rules{};
}

// Arcade's CAREER is always played with the moves of the level's game (the person, 2026-12-24)
bool career_chosen() { return runtime::host_options().arcade && game_options().quick_mode == QuickMode::Career; }
bool career_in_run() {
    constexpr std::uint32_t kStatus = 0x00561bfc;   // GStatus (standalone_challenge.cpp)
    return career_chosen() && !runtime::frontend::front::arcade_status(*arena::host<const std::uint32_t>(kStatus));
}

// HostOptions::before_animations
void before_animations() {
    if (thps4_active()) {
        moves_force(4);
    } else if (career_chosen()) {
        moves_force(moves::kLevelsGame);
    }
    const int game = game_in_play();
    pivot_animations((rules_on(game).bits & moves::kPivot) != 0);
}

}  // namespace

void moves_install() {
    const char* choice = std::getenv("OT_MOVES");
    const char* custom = std::getenv("OT_MOVES_CUSTOM");
    Setting& s = setting();
    s.installed = true;
    s.choice = moves::parse_choice(choice != nullptr ? choice : "");
    s.custom = custom != nullptr ? moves::parse_switches(custom) : moves::kThps2;
    runtime::host_options().moves_text = moves_text;
    runtime::host_options().before_animations = before_animations;
    scores::rules_in_play = moves_tag;
}

void moves_choose(moves::Choice choice, std::uint32_t custom) {
    setting().choice = choice;
    setting().custom = custom;
}

void moves_force(int game) { setting().forced = game; }

void moves_each_poll() {
    if (!setting().installed) {
        return;
    }
    moves_force(thps4_in_run() ? 4 : career_in_run() ? moves::kLevelsGame : 0);   // CAREER, till its run is left for the menus
    static int said = -1;
    static std::uint32_t said_bits = 0;
    static int said_physics = 0;
    const int game = game_in_play();
    const moves::Rules rules = rules_on(game);
    runtime::host_options().move_bits = rules.bits;
    runtime::host_options().moves_game = rules.game;
    runtime::host_options().physics_game = rules.physics;
    if (said != rules.game || said_bits != rules.bits || said_physics != rules.physics) {
        said = rules.game;
        said_bits = rules.bits;
        said_physics = rules.physics;
        std::printf("moves: %s (%s), numbers of THPS%d, speed and jump of THPS%d\n", rules.tag.empty() ? "thps2" : rules.tag.c_str(), moves::format_switches(rules.bits).c_str(), rules.game, rules.physics);
        std::fflush(stdout);
    }
}

std::string moves_tag(int file_level) {
    const int set = scores::level_set_of(scores::as_thps1(file_level));   // 0 THPS2, 1 THPS1, 2 THPS3, 3 THPS4
    return rules_on(set == 0 ? 2 : set == 1 ? 1 : set + 1).tag;
}

}  // namespace opentony::kitdll
