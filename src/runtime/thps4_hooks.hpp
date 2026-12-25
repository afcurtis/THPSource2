// How the ported functions reach a THPS4 career run (plans THPS4career.md F3, F4; thps4_career.hpp has the rules, hooks/kits/standalone_thps4.cpp the host's side).
#pragma once

#include "host_options.hpp"
#include "level_set.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace opentony::runtime::thps4 {

// What the ported functions ask of a THPS4 career run. Null in every other run, so nothing of it is reached there (THPS4's own free skate included).
struct Hooks {
    bool (*frame)(std::uint32_t skater);                                          // SkaterKit::handle_timer: the run's clock is the goals'; true: retail's is not run
    // WorldKit::powerup_construct: the model `kind` shows on this level (sk4items.psx's, or with `own` the level's objects') and whether it is hidden now; false:
    // hidden for good
    bool (*powerup_model)(std::uint32_t kind, std::uint32_t node, std::uint32_t& checksum, bool& hidden, bool& own);
    void (*powerup_made)(std::uint32_t object, std::uint32_t kind, std::uint32_t node);
    bool (*powerup_taken)(std::uint32_t kind, std::uint32_t node, std::uint32_t skater);   // WorldKit::powerup_take_effect; true: the power-up goes
    void (*left_area)(std::uint32_t row);                                         // trigger command 0x12d
    void (*out_of_bounds)();                                                      // trigger command 0x98, KILLBRUCE
    void (*counted)();                                                            // script command 0x42c0
    bool (*goal_got)(std::uint32_t row);                                          // 0xcd and 0x4123, "if goal N is got"
    void (*gap_done)(std::uint32_t id);                                           // Career::complete_gap
    bool (*gap_crossed)(std::uint32_t id, std::uint32_t kind);                    // command 0xc9 opens a gap; true: it has counted already, none is opened
    void (*landed)(const std::vector<std::string>& tricks, std::int32_t points);  // Panel::commit_landed_stack: the combo's tricks, "360 Kickflip", and its points
    std::int32_t (*free_score)();                                                 // Panel::display_score, outside goals: what to show, the last combo's points for a moment; -1: the score
    bool (*clock_shown)();                                                        // Panel::display_holding
    bool (*page_shown)();                                                         // Panel::display: a contest's judges or standings are up, without the HUD under them
    void (*lines)(std::vector<HostOptions::ArcadeText>& out);                      // FrontScreens::display in play: the prompt, the briefing, the goal's text
    std::uint32_t (*pause_line)(int index);                                       // the pause menu's lines after CONTINUE (guest strings), 0 past the last
    void (*pause_chosen)(int index);
    void (*retry)();                                                              // the launcher's retry key: the last goal again
    // Arcade's VIEW GOALS, and `after` a run what it got: the page's texts from line `top` on; the last top there is (0: it fits)
    int (*goal_page)(int top, bool after, std::vector<HostOptions::ArcadeText>& out);
    void (*lent_scripts)(std::vector<std::uint32_t>& out);                        // SkaterKit::trick_script_initialize: scripts of tricks the goals may lend (their offsets)
    std::uint32_t items_name;                                                     // the guest string "sk4items"
    std::uint32_t items_region;                                                   // its PSX region while a level is loaded (GameLoad)
};
// THPS4's bits of a gap's kind that THPS2's list does not have (exe 0x80050be0 opens, 0x80020084 closes): the slot is dropped by the plain air (THPS2's 0x20 is
// both its air states; here only the one over a ramp), it opens only on a rail, only in a manual, and closes on a lip
constexpr std::uint32_t kGapNotAir = 0x100, kGapFromRail = 0x200, kGapFromManual = 0x400, kGapLip = 0x800;
// a gap over a spine: its trigger lies over the spine's top, and only a spine transfer closes it (moves.hpp). With the stand-ins (thps4_standins.cpp) it counts for a goal
// as the trigger is crossed in the air, and says and scores nothing
constexpr std::uint32_t kGapSpine = 0x1000;
// a goal's own gap (an id below 1000) says nothing and scores nothing
constexpr bool gap_named(std::uint32_t id) noexcept { return id >= 1000; }
inline Hooks*& hooks() noexcept {
    static Hooks* current = nullptr;
    return current;
}

// THPS4's teleports (trigger command 0x12c), in every mode on its levels. `asked`: the skater goes to `to`, facing `look` (Q12), at the start of its next frame;
// `frame`, there (SkaterKit::handle_timer, KartPlay::frame): true when it was taken. Null until the host sets it, and the command is then stepped over
struct Teleports {
    void (*asked)(std::uint32_t skater, const std::int32_t to[3], const std::int32_t look[3]);
    bool (*frame)(std::uint32_t skater);
};
inline const Teleports*& teleports() noexcept {
    static const Teleports* current = nullptr;
    return current;
}
// THPS4's doors ask with trigger command 0xcd whether a goal of its career is got (Alcatraz's cells, Shipyard's yard, two of London's teleports). In its other modes there
// is no such goal, and THPS2's own goals of that row were read in its place: the doors are open there
inline bool doors_open(std::uint32_t level) {
    return hooks() == nullptr && host_options().level_set == level_set::kThps4 && level_set::imported_row(static_cast<std::int32_t>(level));
}

// The level in play (`level()`, the game's row) goes by THPS4's gap bits: a row of the THPS4 set in every mode. THPS2's dispatcher dropped the gaps between kickers
// (0x37, 0x3d) in the plain air, and never closed one on a lip, so FREE SKATE and SINGLE SESSION could not land them (THPS4career.md F8)
template <typename Level>
bool gap_rules(Level level) {   // (asked for only in the THPS4 set)
    return hooks() != nullptr || (host_options().level_set == level_set::kThps4 && level_set::imported_row(level()));
}
// the node that opened the lip gap in a player's slot: its links run as the gap closes. Set as the slot is, so never read for another level's
inline std::uint32_t& lip_node(bool second_player, std::uint32_t slot) noexcept {
    static std::uint32_t nodes[2][20] = {};
    return nodes[second_player ? 1 : 0][slot % 20];
}

}  // namespace opentony::runtime::thps4
