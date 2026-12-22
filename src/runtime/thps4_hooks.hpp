// How the ported functions reach a THPS4 career run (plans THPS4career.md F3; thps4_career.hpp has the rules, hooks/kits/standalone_thps4.cpp the host's side).
#pragma once

#include "host_options.hpp"

#include <cstdint>
#include <vector>

namespace opentony::runtime::thps4 {

// What the ported functions ask of a THPS4 career run. Null in every other run, so nothing of it is reached there (THPS4's own free skate included).
struct Hooks {
    bool (*frame)(std::uint32_t skater);                                          // SkaterKit::handle_timer: the run's clock is the goals'; true: retail's is not run
    // WorldKit::powerup_construct: the sk4items.psx model `kind` shows on this level and whether it is hidden now; false: hidden for good
    bool (*powerup_model)(std::uint32_t kind, std::uint32_t node, std::uint32_t& checksum, bool& hidden);
    void (*powerup_made)(std::uint32_t object, std::uint32_t kind, std::uint32_t node);
    bool (*powerup_taken)(std::uint32_t kind, std::uint32_t node, std::uint32_t skater);   // WorldKit::powerup_take_effect; true: the power-up goes
    void (*left_area)(std::uint32_t row);                                         // trigger command 0x12d
    bool (*clock_shown)();                                                        // Panel::display_holding
    void (*lines)(std::vector<HostOptions::ArcadeText>& out);                      // FrontScreens::display in play: the prompt, the briefing, the goal's text
    std::uint32_t (*pause_line)(int index);                                       // the pause menu's lines after CONTINUE (guest strings), 0 past the last
    void (*pause_chosen)(int index);
    void (*retry)();                                                              // the launcher's retry key: the last goal again
    std::uint32_t items_name;                                                     // the guest string "sk4items"
    std::uint32_t items_region;                                                   // its PSX region while a level is loaded (GameLoad)
};
inline Hooks*& hooks() noexcept {
    static Hooks* current = nullptr;
    return current;
}

}  // namespace opentony::runtime::thps4
