// See standalone_moves.hpp.
#include "standalone_moves.hpp"

#include "guest_arena.hpp"
#include "standalone_options.hpp"
#include "standalone_pictures.hpp"
#include "standalone_trick_list.hpp"
#include "../../launcher/scores.hpp"
#include "../../runtime/host_options.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace opentony::kitdll {
namespace {

namespace moves = runtime::moves;

constexpr std::uint32_t kCurrentLevel = 0x0056a898;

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

// HostOptions::before_animations
void before_animations() {
    if (thps4_active()) {
        moves_force(4);
    }
    const int game = own_game(static_cast<std::int32_t>(*arena::host<const std::uint32_t>(kCurrentLevel)));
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
    moves_force(thps4_in_run() ? 4 : 0);   // THPS4's CAREER, till its run is left for the menus
    static int said = -1;
    static std::uint32_t said_bits = 0;
    static int said_physics = 0;
    const int game = own_game(static_cast<std::int32_t>(*arena::host<const std::uint32_t>(kCurrentLevel)));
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
