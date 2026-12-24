// Button prompts (standalone_prompts.hpp): the one answer to "the prompt for this action on the device in use".
#include "standalone_prompts.hpp"

#include "kit_bridge.hpp"
#include "guest_arena.hpp"
#include "menu_back.hpp"

#include "../../launcher/thpsource2/core/bindings.hpp"
#include "../../runtime/host_options.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>

namespace opentony::kitdll {
namespace {

namespace bp = runtime::prompts;

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

// The game's bindings, as an action's mask bit is made (pad_input.cpp build_action_mask): the chord of the control mode in force, and the pad's button
constexpr std::uint32_t kSlots = 0x0054adcc, kKeyNames = 0x0052eff0;
struct Binding {
    int slot;
    std::uint32_t pad_button;
};
constexpr std::array<Binding, static_cast<std::size_t>(bp::Action::kLeftRight)> kBindings = {{
    {1, 0x0054ae04},    // accept: cross, [JOYPAD]'s jump
    {0, 0x0054ae08},    // back: triangle, its grind
    {2, 0x006a6984},    // square, its kick
    {3, 0x0054ae0c},    // circle, its grab
    {8, 0x0054ae10},    // L1, L2, R1, R2
    {9, 0x0054ae18},
    {10, 0x0054ae14},
    {11, 0x0054ae1c},
    {12, 0x0054ae20},   // start, select
    {13, 0x0054ae24},
    {0, 0x0054ae08},    // the grind of the tricks
}};

struct State {
    bp::Icons icons = bp::Icons::kOff;
    bool pad[2] = {false, false};              // the player's pad is the device they used last
    std::uint16_t kind[2] = {0, 0};
    int last = 0;                              // the player who pressed last: the texts both share
    std::uint32_t before[2] = {0, 0};
} g;

int player_of(int player) { return player == 0 || player == 1 ? player : g.last; }

std::string pad_prompt(bp::Action action, int player) {
    const bp::Set set = bp::set_for(g.icons, g.kind[player]);
    const auto button = [&](bp::Action one) {
        const std::int32_t at = retail<std::int32_t>(kBindings[static_cast<std::size_t>(one)].pad_button);
        return at >= 0 && at < bp::kButtons ? bp::code(bp::picture(set, at)) : std::string();
    };
    switch (action) {
    case bp::Action::kLeftRight: return bp::code(bp::picture(set, bp::kDpadHorizontal));
    case bp::Action::kUpDown: return bp::code(bp::picture(set, bp::kDpadVertical));
    case bp::Action::kPages: {
        const std::string left = button(bp::Action::kL1), right = button(bp::Action::kR1);
        return left.empty() || right.empty() ? bp::code(bp::picture(set, bp::kDpadHorizontal)) : left + right;
    }
    case bp::Action::kUndo:   // the left stick pressed in, unless an action of the player's is on it
        return std::any_of(kBindings.begin(), kBindings.end(), [](const Binding& b) { return retail<std::int32_t>(b.pad_button) == bp::kLeftStick; }) ? std::string()
                                                                                                                                             : bp::code(bp::picture(set, bp::kLeftStick));
    case bp::Action::kMenuBack: return menu_back_is_east() ? bp::code(bp::picture(set, bp::kEast)) : button(action);
    default: return button(action);
    }
}

// The key of an action: `wanted` (a DirectInput code) when the player has it there, as `word`; else the first one
std::string key_prompt(bp::Action action, std::uint8_t wanted, const char* word) {
    const std::uint32_t chord = retail<std::uint32_t>(kSlots + 4u * static_cast<std::uint32_t>(kBindings[static_cast<std::size_t>(action)].slot));
    std::uint8_t first = 0;
    for (std::uint32_t k = 0; chord != 0 && k < 3; ++k) {
        const std::uint8_t code = retail<std::uint8_t>(chord + k);
        if (code == 0) {
            break;
        }
        if (code == wanted) {
            return word;
        }
        first = first == 0 ? code : first;
    }
    const std::uint32_t name = first != 0 ? retail<std::uint32_t>(kKeyNames + 4u * first) : 0;
    return name != 0 ? bp::key_words(thpsource2::key_label(arena::host<const char>(name))) : std::string();
}

std::string token(bp::Action action, int player) {
    player = player_of(player);
    if (g.pad[player]) {
        return pad_prompt(action, player);
    }
    switch (action) {
    case bp::Action::kAccept: return key_prompt(action, 0x1c, "ENTER");
    case bp::Action::kMenuBack: return key_prompt(action, 0x01, "ESC");
    case bp::Action::kLeftRight:
    case bp::Action::kPages: return "LEFT/RIGHT";
    case bp::Action::kUpDown: return "UP/DOWN";
    case bp::Action::kUndo: return "CTRL Z";
    default: return key_prompt(action, 0, "");
    }
}

bool line(std::string& text) {
    const int player = g.last;
    const bool pad = g.pad[player];
    return bp::fill_line(text, pad, [&](const bp::LineKey& key) { return pad ? pad_prompt(key.action, player) : key_prompt(key.action, key.code, key.word); });
}

// The trick screens' letters (trick_menu.cpp trick_button_glyphs): A triangle, B circle, C cross, D square; the arrows stay the game's
int symbol(std::uint32_t character) {
    constexpr bp::Action kLetters[4] = {bp::Action::kGrind, bp::Action::kCircle, bp::Action::kAccept, bp::Action::kSquare};
    if (character < 'A' || character > 'D' || !g.pad[g.last]) {
        return -1;
    }
    const std::string shown = pad_prompt(kLetters[character - 'A'], g.last);
    return shown.empty() ? -1 : bp::picture_of(static_cast<std::uint8_t>(shown[0]));
}

std::string arrow(int way) {
    constexpr bp::Shared kWays[4] = {bp::kDpadUp, bp::kDpadDown, bp::kDpadLeft, bp::kDpadRight};
    return way >= 0 && way < 4 ? bp::code(bp::picture(bp::set_for(g.icons, g.kind[0]), kWays[way])) : std::string();
}

}  // namespace

void prompts_install() {
    const char* wanted = std::getenv("OT_BUTTON_ICONS");
    g.icons = bp::Icons::kOff;
    for (std::size_t k = 0; wanted != nullptr && k < bp::kIconsKeys.size(); ++k) {
        if (std::strcmp(wanted, bp::kIconsKeys[k]) == 0) {
            g.icons = static_cast<bp::Icons>(k);
        }
    }
    const bool on = g.icons != bp::Icons::kOff;
    auto& options = runtime::host_options();
    options.prompt_line = on ? &line : nullptr;
    options.prompt_token = on ? &token : nullptr;
    options.prompt_symbol = on ? &symbol : nullptr;
    options.prompt_arrow = on ? &arrow : nullptr;
}

void prompts_each_poll(const OtHalInputState& state, int pad_one, int pad_two, bool pad_one_in_use) {
    if (g.icons == bp::Icons::kOff) {
        return;
    }
    const int pads[2] = {pad_one, pad_two};
    for (int player = 0; player < 2; ++player) {
        const bool there = pads[player] >= 0 && static_cast<std::uint32_t>(pads[player]) < OT_HAL_MAX_GAMEPADS && state.pads[pads[player]].connected != 0;
        const OtHalGamepadState none{};
        const OtHalGamepadState& pad = there ? state.pads[pads[player]] : none;
        std::uint32_t held = pad.buttons;
        for (std::uint32_t axis = 0; axis < OT_GAMEPAD_AXIS_COUNT; ++axis) {
            held |= pad.axes[axis] > 16000 || pad.axes[axis] < -16000 ? 1u << (16 + axis) : 0u;
        }
        if ((held & ~g.before[player]) != 0) {
            g.last = player;
        }
        g.before[player] = held;
        g.kind[player] = pad.kind;
        g.pad[player] = there && (player == 1 || pad_one_in_use);
    }
    if (g.last == 1 && (!g.pad[1] || (!g.pad[0] && std::any_of(std::begin(state.keys), std::end(state.keys), [](std::uint8_t key) { return key != 0; })))) {
        g.last = 0;   // the keyboard is player one's
    }
}

}  // namespace opentony::kitdll
