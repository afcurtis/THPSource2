// The right face button (Xbox B, PlayStation circle) as Back in the game's menus (plans LaunchFixes.md M4c3; OT_MENU_BACK=east, the launcher's Menu Back button). Retail's
// Back is the grind button (Y, triangle), which stays one. In play, and in a replay, the button is what the player bound it to. No game memory here: standalone_platform.cpp
// asks once a poll for each player, opentony_menu_back_test drives it.
#pragma once

#include <array>
#include <cstdint>

namespace opentony::kitdll {

// Where the game is, from its own words
struct MenuPlace {
    std::uint32_t control_mode = 0;   // 0x006a6964: 0 a level, 1 the shell, 2 the park editor
    std::uint32_t status = 0;         // GStatus 0x00561bfc: 0 in play, a replay and THPS4's pages over the play too
    bool editor_menu = false;         // HostOptions::editor_menu: one of the editor's menus is up, no piece in hand
};
constexpr bool in_menu(const MenuPlace& at) { return at.control_mode == 0 ? at.status != 0 : at.control_mode == 2 ? at.editor_menu : true; }

constexpr int kEastButton = 2;   // [JOYPAD]'s number of the right face button (pad_joystick_view)

// Whether the button is free to be Back: the player has grab on it, or nothing. `others`: the [JOYPAD] buttons of what the menus use (select, back, delete, the shoulders,
// start); a button that is one of those keeps that job
template <std::size_t N>
constexpr bool east_free(const std::array<std::int32_t, N>& others) {
    for (const std::int32_t button : others) {
        if (button == kEastButton) {
            return false;
        }
    }
    return true;
}

struct MenuBackStep {
    bool hide = false;   // the game does not see the button
    bool back = false;   // and sees Back held in its place
};

class MenuBack {
public:
    // Once an input poll. `on`: the setting, and the button is free. `down`: the button. `menu`: in_menu. `job`: the screen has a use of its own for the button.
    // What a press is, is settled as it goes down: one held from play closes no menu, one that closed a menu is nothing until it is let go
    MenuBackStep poll(bool on, bool down, bool menu, bool job) {
        if (!on || !down) {
            press_ = Press::kNone;
            return {};
        }
        if (press_ == Press::kNone) {
            press_ = menu && !job ? Press::kBack : Press::kOwn;
        } else if (press_ == Press::kBack && !menu) {
            press_ = Press::kSpent;
        }
        return {press_ != Press::kOwn, press_ == Press::kBack};
    }

private:
    enum class Press : std::uint8_t { kNone, kOwn, kBack, kSpent } press_ = Press::kNone;
};

// standalone_platform.cpp: this poll's answer for a player (0, 1), and whether the button is Back in menus now (what the prompts name)
MenuBackStep menu_back_now(int player);
bool menu_back_is_east();

}  // namespace opentony::kitdll
