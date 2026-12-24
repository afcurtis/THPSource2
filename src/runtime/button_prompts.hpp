// The buttons the game's texts name (plans LaunchFixes.md M4c): the one place that says what a pad's button is called and which picture it has, by the kind of pad. The
// kits' standalone_prompts.cpp answers "the prompt for this action on the device in use" with it, the font draws the pictures (FontTools), button_art.hpp makes them.
//
// A picture stands in a text as one character, kFirstCode + its number, above the font extensions' codes (0x80..0x84). The font takes such a character for a picture only
// while the prompts are on (HostOptions::prompt_line); off, no text holds one.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace opentony::runtime::prompts {

// What a pad's buttons look like. kOriginalPsx: the PSX games' own pictures (button_original.hpp).
enum class Set : std::uint8_t { kXbox, kPlayStation, kNintendo, kOriginalPsx, kCount };
constexpr int kSetCount = static_cast<int>(Set::kCount);

// The launcher's "Button icons" (OT_BUTTON_ICONS); unset, as in every gate and scenario: off
enum class Icons : std::uint8_t { kOff, kAutomatic, kXbox, kPlayStation, kNintendo, kOriginalPsx, kCount };
constexpr std::array<const char*, static_cast<std::size_t>(Icons::kCount)> kIconsKeys = {"off", "auto", "xbox", "playstation", "nintendo", "psx"};

// The pad's kind as the input service reports it (OtHalGamepadState::kind)
enum PadKind : std::uint16_t { kPadUnknown = 0, kPadXbox = 1, kPadPlayStation = 2, kPadNintendo = 3 };

constexpr Set set_for(Icons icons, std::uint16_t pad_kind) {
    switch (icons) {
    case Icons::kXbox: return Set::kXbox;
    case Icons::kPlayStation: return Set::kPlayStation;
    case Icons::kNintendo: return Set::kNintendo;
    case Icons::kOriginalPsx: return Set::kOriginalPsx;
    default: return pad_kind == kPadPlayStation ? Set::kPlayStation : pad_kind == kPadNintendo ? Set::kNintendo : Set::kXbox;
    }
}

// The buttons in the numbering of the game's [JOYPAD] entries (standalone_platform.cpp pad_joystick_view): by place, so Nintendo's south is its B
constexpr int kButtons = 12;
enum Button : int { kWest, kSouth, kEast, kLeftShoulder, kNorth, kRightShoulder, kLeftTrigger, kRightTrigger, kBack, kStart, kLeftStick, kRightStick };
// The pictures every set shares, but for the Original PSX one, which has its own (from kPsxShared on)
enum Shared : int { kDpad, kDpadVertical, kDpadHorizontal, kDpadUp, kDpadDown, kDpadLeft, kDpadRight, kMoveLeftStick, kMoveRightStick, kSharedCount };

constexpr int kPsxShared = kSetCount * kButtons + kSharedCount;
constexpr int kPictureCount = kPsxShared + kSharedCount;
constexpr std::uint8_t kFirstCode = 0x90;
static_assert(kFirstCode + kPictureCount <= 0xff);

constexpr int picture(Set set, int button) { return static_cast<int>(set) * kButtons + button; }
constexpr int picture(Shared shared) { return kSetCount * kButtons + static_cast<int>(shared); }
constexpr int picture(Set set, Shared shared) { return (set == Set::kOriginalPsx ? kPsxShared : kSetCount * kButtons) + static_cast<int>(shared); }
constexpr bool is_code(std::uint32_t c) { return c >= kFirstCode && c < static_cast<std::uint32_t>(kFirstCode + kPictureCount); }
constexpr int picture_of(std::uint32_t code) { return static_cast<int>(code) - kFirstCode; }
inline std::string code(int picture) { return std::string(1, static_cast<char>(kFirstCode + picture)); }

// What the button is called on that kind of pad, in the game's capitals
constexpr const char* name(Set set, int button) {
    constexpr const char* kNames[kSetCount][kButtons] = {
        {"X", "A", "B", "LB", "Y", "RB", "LT", "RT", "VIEW", "MENU", "LS", "RS"},
        {"SQUARE", "CROSS", "CIRCLE", "L1", "TRIANGLE", "R1", "L2", "R2", "CREATE", "OPTIONS", "L3", "R3"},
        {"Y", "B", "A", "L", "X", "R", "ZL", "ZR", "MINUS", "PLUS", "LS", "RS"},
        {"SQUARE", "X", "CIRCLE", "L1", "TRIANGLE", "R1", "L2", "R2", "SELECT", "START", "L3", "R3"},
    };
    return button >= 0 && button < kButtons ? kNames[static_cast<int>(set)][button] : "";
}

// A line with its pictures as names, for a log: "PRESS (A) TO BUY"
inline std::string plain(const std::string& text) {
    std::string out;
    for (const char c : text) {
        const auto code = static_cast<std::uint8_t>(c);
        if (!is_code(code)) {
            out += c;
        } else if (picture_of(code) < kSetCount * kButtons) {
            out += std::string("(") + name(static_cast<Set>(picture_of(code) / kButtons), picture_of(code) % kButtons) + ")";
        } else {
            out += "(PAD)";
        }
    }
    return out;
}

// A picture's width for a height of 1: the shoulder buttons are wider than the round ones
constexpr float aspect(int picture) {
    if (picture >= kPsxShared) {   // the PSX games' d-pad arrows are pictures as wide as they need
        constexpr std::array<float, kSharedCount> kWide = {1.0f, 0.5f, 1.7f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
        return kWide[static_cast<std::size_t>(picture - kPsxShared)];
    }
    if (picture >= kSetCount * kButtons) {
        return 1.0f;
    }
    const int button = picture % kButtons;
    const bool shoulder = button == kLeftShoulder || button == kRightShoulder || button == kLeftTrigger || button == kRightTrigger;
    if (picture / kButtons == static_cast<int>(Set::kOriginalPsx) && (shoulder || button == kBack || button == kStart)) {
        return shoulder ? 1.9f : 1.6f;
    }
    return shoulder ? 1.4f : 1.0f;
}

// ---- the game's lines that name a key ----
// The actions a line can name, as the pad records the game reads (pad_input.cpp build_action_mask)
enum class Action : std::uint8_t { kAccept, kMenuBack, kSquare, kCircle, kL1, kL2, kR1, kR2, kStart, kSelect, kLeftRight, kUpDown, kPages, kCount };

struct LineKey {
    Action action;
    const char* word;       // the key as retail's line names it
    std::uint8_t code;      // its DirectInput code
};
struct Line {
    const char* text;       // retail's line, byte for byte
    const char* pattern;    // the line with a '#' for each key
    LineKey keys[2];
    bool fixed_keys;        // its screen has keys of its own that the player's mapping does not change (the shell's and the park editor's): the keyboard's line is retail's
};
// Read out of THawk2.exe's table of texts. Not here, because nothing shows them: "press any button" (0x53167c), "Press start" (0x532594); written to the log only: "ESC
// Options", "Press [SPACEBAR] for more"; "space will overwrite" is about room on the card.
inline constexpr Line kLines[] = {
    {"Press enter to select", "Press # to select", {{Action::kAccept, "enter", 0x1c}}, true},                            // the network game list
    {"Press ENTER to continue", "Press # to continue", {{Action::kAccept, "ENTER", 0x1c}}, false},                       // the goals, results and unlock screens
    {"press Numpad ENTER to edit:", "press # to edit:", {{Action::kAccept, "Numpad ENTER", 0x9c}}, true},                 // the park editor, on a gap
    {"F1/F3: switch to other side", "#/#: switch to other side", {{Action::kL1, "F1", 0x3b}, {Action::kR1, "F3", 0x3d}}, true},
    {"Press delete button to delete", "Press # to delete", {{Action::kSquare, "delete button", 0xd3}}, true},             // the Save screens
    {"{Numpad 6 to frame advance}", "{# to frame advance}", {{Action::kCircle, "Numpad 6", 0x4d}}, false},                // a replay
    {"{Numpad 2 to exit   Numpad 4 to pause}", "{# to exit   # to pause}", {{Action::kAccept, "Numpad 2", 0x50}, {Action::kSquare, "Numpad 4", 0x4b}}, false},
    {"- Press escape to access the menu.", "- Press # to access the menu.", {{Action::kStart, "escape", 0x01}}, true},     // the park editor's loading screen
    {"- Use numpad plus to change the camera view.", "- Use # to change the camera view.", {{Action::kSelect, "numpad plus", 0x4e}}, true},
    {"- F1 and F2 change between sets of", "- # and # change between sets of", {{Action::kL1, "F1", 0x3b}, {Action::kL2, "F2", 0x3c}}, true},
    {"  pieces, F3 and F4 change between", "  pieces, # and # change between", {{Action::kR1, "F3", 0x3d}, {Action::kR2, "F4", 0x3e}}, true},
};
// `prompt` answers a key: its picture's code or its name; an empty answer (no such button) leaves the whole line retail's
template <typename Prompt>
bool fill_line(std::string& text, bool pad, const Prompt& prompt) {
    for (const Line& line : kLines) {
        if (text != line.text) {
            continue;
        }
        if (!pad && line.fixed_keys) {
            return false;
        }
        std::string out;
        std::size_t key = 0;
        for (const char* c = line.pattern; *c != '\0'; ++c) {
            if (*c != '#') {
                out += *c;
                continue;
            }
            const std::string shown = prompt(line.keys[key++]);
            if (shown.empty()) {
                return false;
            }
            out += shown;
        }
        const bool changed = out != text;
        text = std::move(out);
        return changed;
    }
    return false;
}

// A key's name as the font can write it: the font has no brackets or backslash, and some of its signs change the colour (FontTools::escape_class)
inline std::string key_words(const std::string& label) {
    constexpr std::array<std::array<const char*, 2>, 12> kWords = {{{"[", "LEFT BRACKET"}, {"]", "RIGHT BRACKET"}, {"\\", "BACKSLASH"}, {";", "SEMICOLON"}, {"'", "QUOTE"}, {"`", "TILDE"},
                                                                   {"=", "EQUALS"}, {",", "COMMA"}, {".", "PERIOD"}, {"-", "MINUS"}, {"/", "SLASH"}, {"< >", "ANGLE BRACKET"}}};
    for (const auto& [sign, words] : kWords) {
        if (label == sign) {
            return words;
        }
    }
    std::string out = label;
    for (char& c : out) {
        c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    }
    for (const auto& [sign, words] : {std::array<const char*, 2>{"NUMPAD *", "NUMPAD STAR"}, std::array<const char*, 2>{"NUMPAD =", "NUMPAD EQUALS"}}) {
        out = out == sign ? words : out;
    }
    return out;
}

}  // namespace opentony::runtime::prompts
