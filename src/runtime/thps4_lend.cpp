#include "thps4_lend.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace opentony::runtime::thps4 {
namespace {

// TrickRecord::flags as the game sets them (core/trick_sets.cpp): a grind, a manual, a lip trick; a flip ends on Flip, a grab on Grab
constexpr std::uint16_t kFlip = 0x200, kGrind = 0x800, kManual = 0x2000, kLip = 0x4000, kNotAir = kGrind | kManual | kLip;
constexpr std::uint16_t kGrabButton = 9, kFlipButton = 10, kGrindButton = 12;
constexpr std::size_t kTableWords = 0x200;

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    while (!text.empty() && text.back() == ' ') {
        text.pop_back();
    }
    return text;
}

// "360 cannonball" is cannonball, "540" nothing
std::string without_spin(const std::string& noun) {
    const std::size_t at = noun.find_first_not_of("0123456789");
    return at == std::string::npos ? std::string() : at > 0 && noun[at] == ' ' ? noun.substr(at + 1) : noun;
}

template <typename Use>
void each_entry(std::span<const std::uint16_t> table, Use&& use) {
    for (std::size_t at = 0; at < table.size() && table[at] != 0 && at + table[at] + 2u < table.size(); at += table[at] + 3u) {
        use(table.subspan(at + 1, table[at]), table[at + table[at] + 1u]);
    }
}

std::optional<std::vector<std::uint16_t>> buttons_of(std::span<const std::uint16_t> table, std::uint16_t source) {
    std::optional<std::vector<std::uint16_t>> found;
    each_entry(table, [&](std::span<const std::uint16_t> buttons, std::uint16_t script) {
        if (script == source && !found) {
            found.emplace(buttons.begin(), buttons.end());
        }
    });
    return found;
}

// Buttons for it that nothing of the player's is on, where there are some: a special's among the game's special combinations, another's on a direction pressed twice
std::vector<std::uint16_t> free_buttons(std::span<const std::uint16_t> table, const TrickRecord& trick) {
    const std::uint16_t last = (trick.flags & (kGrind | kLip)) != 0 ? kGrindButton : (trick.flags & kFlip) != 0 ? kFlipButton : kGrabButton;
    const bool special = (trick.flags & kTrickFlagSpecial) != 0;
    std::vector<std::uint16_t> first;
    for (const ComboWords& combo : special ? special_combos() : builtin_combos()) {
        if (combo[0] != 3 || combo[3] != last) {
            continue;
        }
        const std::vector<std::uint16_t> buttons(combo.begin() + 1, combo.begin() + 4);
        bool taken = false;
        each_entry(table, [&](std::span<const std::uint16_t> own, std::uint16_t) { taken = taken || std::equal(own.begin(), own.end(), buttons.begin(), buttons.end()); });
        if (!taken) {
            return buttons;
        }
        first = first.empty() ? buttons : first;
    }
    return first;
}

}  // namespace

std::size_t table_size(std::span<const std::uint16_t> table) {
    std::size_t at = 0;
    while (at < table.size() && table[at] != 0) {
        at += table[at] + 3u;
    }
    return std::min(at + 1, table.size());
}

std::optional<Lent> lend(const TrickDatabase& tricks, std::span<const std::uint16_t> table, const Goal& goal) {
    if (goal.type != kTrickGap) {
        return std::nullopt;
    }
    const TrickRecord* best = nullptr;
    int rank = 0;
    const auto offer = [&](const TrickRecord& trick, int how) {   // the noun itself before a name that starts with it before one that has it in it, an ordinary trick before a special
        how = 2 * how + ((trick.flags & kTrickFlagSpecial) == 0 ? 1 : 0);
        if (how > rank) {
            rank = how;
            best = &trick;
        }
    };
    const TrickRecord* has = nullptr;
    for (const std::string& whole : goal.nouns()) {
        const std::string noun = without_spin(lower(whole));
        if (noun.empty() || noun == "revert" || noun == "pivot") {   // any trick with that spin; a move
            return std::nullopt;
        }
        static constexpr std::array<const char*, 4> kTapped{"kickflip", "heelflip", "impossible", "pop shove it"};   // (the triples come of tapping one of these: moves.hpp)
        const bool triple = noun == "triple" && goal.nouns().size() == 1;
        for (const TrickRecord& trick : tricks.records()) {
            const std::string name = lower(trick.name);
            const bool exact = triple ? std::find(kTapped.begin(), kTapped.end(), name) != kTapped.end() : name == noun;
            if ((trick.flags & kNotAir) != 0 ? !exact : !exact && (triple || name.find(noun) == std::string::npos)) {
                continue;   // (of the grinds, manuals and lip tricks only the very one: "feeble" is a grind everyone has, though a special has it in its name)
            }
            if ((trick.flags & kNotAir) != 0 && (trick.flags & kTrickFlagSpecial) == 0) {
                return std::nullopt;   // everyone's
            }
            if (buttons_of(table, trick.source)) {
                has = has == nullptr || (has->flags & kTrickFlagSpecial) != 0 ? &trick : has;
            }
            offer(trick, exact ? 3 : name.starts_with(noun) ? 2 : 1);
        }
    }
    if (has != nullptr && (has->flags & kTrickFlagSpecial) == 0) {
        return std::nullopt;
    }
    if (has == nullptr && best == nullptr) {
        return std::nullopt;
    }
    const TrickRecord& trick = has != nullptr ? *has : *best;
    return Lent{lower(trick.name), has != nullptr ? *buttons_of(table, trick.source) : free_buttons(table, trick), trick.source, trick.descriptor, (trick.flags & kTrickFlagSpecial) != 0, has != nullptr};
}

std::vector<std::uint16_t> with_lent(std::span<const std::uint16_t> table, const Lent& lent) {
    const std::size_t own = table_size(table);
    std::vector<std::uint16_t> out;
    if (lent.own || lent.buttons.empty() || own + lent.buttons.size() + 3 > kTableWords) {
        return out;
    }
    out.push_back(static_cast<std::uint16_t>(lent.buttons.size()));
    out.insert(out.end(), lent.buttons.begin(), lent.buttons.end());
    out.push_back(lent.source);
    out.push_back(lent.descriptor);
    out.insert(out.end(), table.begin(), table.begin() + static_cast<std::ptrdiff_t>(own));
    return out;
}

std::string buttons_text(const Lent& lent) {
    static constexpr std::array<const char*, 13> kNames{"", "UP", "DOWN", "LEFT", "RIGHT", "UP-LEFT", "UP-RIGHT", "DOWN-LEFT", "DOWN-RIGHT", "GRAB", "FLIP", "JUMP", "GRIND"};
    std::string out;
    for (const std::uint16_t button : lent.buttons) {
        const bool last = button > 8;
        out += (out.empty() ? "" : last ? " + " : ", ") + std::string(button < kNames.size() ? kNames[button] : "");
    }
    return out;
}

}  // namespace opentony::runtime::thps4
