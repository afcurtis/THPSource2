// The cheats the launcher switches on for Classic Mode (docs/plans Cheats.md M3): the choice (Choice; `[Game] Cheats` of the INI and OT_CHEATS, one text: format, parse), what a
// tooltip says of a cheat (tooltip), and how the game holds them apart from the career's own (Layer). Portable: the launcher has it too, and a test with a map for a memory.
//
// The cheat list with its values is inside the save image, so a cheat switched on in it would be in the next save. Layer keeps the career's own 17 values beside it: the image
// has the launcher's laid over them, save_file writes the career's (host_options.hpp career_write), and what the player changes in the game becomes the career's own.
#pragma once

#include "cheats.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace opentony::cheats {

// A row of the launcher's section: the game's own menu's. switchable: the rest (the three skaters, the one-time ones) is only named there
constexpr bool listed(const Cheat& cheat) { return in_list(cheat.id) || menu_row(cheat); }
constexpr bool switchable(const Cheat& cheat) {
    return listed(cheat) && (cheat.kind == Kind::Switch || cheat.kind == Kind::Level || cheat.kind == Kind::Weight);
}

// A cheat's name in the INI: its letters and digits, small
inline std::string key(const Cheat& cheat) {
    std::string out;
    for (const char* c = cheat.name; *c != '\0'; ++c) {
        if ((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z')) {
            out += *c;
        } else if (*c >= 'A' && *c <= 'Z') {
            out += static_cast<char>(*c - 'A' + 'a');
        }
    }
    return out;
}

// 0 off; a switch 1, Weight 50 to 150 (never 100), All stats its level (10: Stud is on with it)
struct Choice {
    std::array<std::uint32_t, kCount> values{};
    friend bool operator==(const Choice&, const Choice&) = default;
    [[nodiscard]] std::uint32_t of(Id id) const { return values[static_cast<std::size_t>(id)]; }
    [[nodiscard]] bool any() const { return *this != Choice{}; }
    // How many are on; Stud and All stats 10 are one
    [[nodiscard]] int count() const {
        const auto on = std::count_if(values.begin(), values.end(), [](std::uint32_t v) { return v != 0; });
        return static_cast<int>(on) - (of(Id::Stud) != 0 && of(Id::AllStats) != 0 ? 1 : 0);
    }
};

// As the game's menu does: Big head and Kid mode exclude each other, Stud is All stats 10. A value it cannot have is off
inline void choose(Choice& choice, Id id, std::uint32_t v) {
    const auto put = [&choice](Id at, std::uint32_t to) { choice.values[static_cast<std::size_t>(at)] = to; };
    const Cheat& cheat = row(id);
    if (!switchable(cheat)) {
        return;
    }
    if (cheat.kind == Kind::Weight) {
        v = v < 50 || v > 150 || v == 100 ? 0 : v;
    } else if (cheat.kind == Kind::Level) {
        v = std::find(kStatLevels.begin(), kStatLevels.end(), v) == kStatLevels.end() ? 0 : v;
        put(Id::Stud, v == 10 ? 1 : 0);
    } else {
        v = v != 0 ? 1 : 0;
    }
    put(id, v);
    if (id == Id::Stud) {
        put(Id::AllStats, v != 0 ? 10 : choice.of(Id::AllStats) == 10 ? 0 : choice.of(Id::AllStats));
    } else if (id == Id::BigHead && v != 0) {
        put(Id::KidMode, 0);
    } else if (id == Id::KidMode && v != 0) {
        put(Id::BigHead, 0);
    }
}

// "perfectbalance,weight=90,allstats=13"
inline std::string format(const Choice& choice) {
    std::string out;
    for (const Cheat& cheat : kCheats) {
        const std::uint32_t v = choice.of(cheat.id);
        if (v == 0 || (cheat.id == Id::AllStats && v == 10)) {   // (Stud says it)
            continue;
        }
        out += (out.empty() ? "" : ",") + key(cheat) + (cheat.kind == Kind::Switch ? std::string() : "=" + std::to_string(v));
    }
    return out;
}
// A name not known here, one that is no switch and a value out of range are passed over
inline Choice parse(std::string_view text) {
    Choice choice;
    while (!text.empty()) {
        const std::size_t comma = std::min(text.find(','), text.size());
        std::string_view word = text.substr(0, comma);
        text.remove_prefix(std::min(comma + 1, text.size()));
        const auto trim = [](std::string_view s) {
            while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) { s.remove_prefix(1); }
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) { s.remove_suffix(1); }
            return s;
        };
        const std::size_t equals = word.find('=');
        const std::string_view name = trim(word.substr(0, equals));
        const std::string_view number = equals == std::string_view::npos ? std::string_view() : trim(word.substr(equals + 1));
        if (number.size() > 3 || !std::all_of(number.begin(), number.end(), [](char c) { return c >= '0' && c <= '9'; })) {
            continue;
        }
        for (const Cheat& cheat : kCheats) {
            if (switchable(cheat) && name == key(cheat) && (cheat.kind == Kind::Switch || !number.empty())) {
                const std::uint32_t v = number.empty() ? 1 : static_cast<std::uint32_t>(std::atoi(std::string(number).c_str()));
                if (v != 0) {
                    choose(choice, cheat.id, v);
                }
            }
        }
    }
    return choice;
}
inline std::uint64_t bits(const Choice& choice) {
    std::uint64_t on = 0;
    for (const Cheat& cheat : kCheats) {
        on |= choice.of(cheat.id) != 0 ? bit(cheat.id) : 0;
    }
    return on;
}

// "Up, Down, Square" for "UDS"
inline std::string code_words(std::string_view code) {
    std::string out;
    for (const char c : code) {
        const char* word = c == 'U' ? "Up" : c == 'D' ? "Down" : c == 'L' ? "Left" : c == 'R' ? "Right" : c == 'T' ? "Triangle" : c == 'O' ? "Circle" : c == 'X' ? "X" : "Square";
        out += (out.empty() ? "" : " ") + std::string(word);
    }
    return out;
}
// The launcher's tooltip: what it does, whether scores stop, how it is done when it is no switch, its pause code (PlayStation's names, as the game's codes are known by)
inline std::string tooltip(const Cheat& cheat) {
    std::string out = cheat.text;
    if (cheat.kind == Kind::Once) {
        out += " Use it in the game: Options > Cheats.";
        out += cheat.id == Id::AllSkaters ? "" : " Typed in a level, that run stops counting for scores and trophies.";
    } else if (cheat.kind == Kind::Unlocked) {
        out += " Earn it in a career, or tick Unlock all cheats.";
    } else if (cheat.stops_scores && cheat.kind != Kind::Level) {
        out += " Scores and trophies stop counting.";
    }
    if (cheat.kind == Kind::Level) {
        out += " Pause codes: hold L1, press";
        for (const StatCode& code : kStatCodes) {
            const std::string_view whole = code.code;
            out += (code.level == kStatCodes[0].level ? " " : ", ") + code_words(whole.substr(0, whole.size() - 4)) + " (" + std::to_string(code.level) + ")";
        }
        out += ", then " + code_words("STUD") + ".";
    } else if (*cheat.code != '\0') {
        out += " Pause code: hold L1, press " + code_words(cheat.code) + ".";
    }
    return out;
}

// The launcher's cheats in the running game, apart from the career's own. `Memory`: byte(address), word(address), set_byte(address, v), set_word(address, v)
class Layer {
public:
    void start(const Choice& choice) { want_ = choice; }
    [[nodiscard]] bool laid() const { return laid_; }
    [[nodiscard]] const Choice& wanted() const { return want_; }

    // The save image is another one (a new career, a load; the original clears the words with it): its values are the career's, the launcher's go over them
    template <typename Memory>
    void replaced(Memory& m) {
        std::array<std::uint8_t, kListCount> now{};
        for (std::size_t k = 0; k < kListCount; ++k) {
            own_[k] = now[k] = m.byte(value_at(k));
        }
        for (std::size_t k = 0; k < kListCount; ++k) {
            now[k] = want_.values[k] != 0 ? static_cast<std::uint8_t>(want_.values[k]) : now[k];
        }
        const auto off = [&now](Id id) { now[static_cast<std::size_t>(id)] = 0; };
        if (want_.of(Id::KidMode) != 0) {
            off(Id::BigHead);
        } else if (want_.of(Id::BigHead) != 0) {
            off(Id::KidMode);
        }
        const std::uint32_t level = want_.of(Id::AllStats);
        if (level != 0 && level != 10) {
            off(Id::Stud);   // a level starts with 10 while it is on
        }
        for (std::size_t k = 0; k < kListCount; ++k) {
            if (now[k] != own_[k]) {
                m.set_byte(value_at(k), now[k]);
            }
            shown_[k] = now[k];
        }
        for (const Cheat& cheat : kCheats) {
            if (cheat.word != 0 && want_.of(cheat.id) != 0) {
                m.set_word(cheat.word, word_for(cheat.id, want_.of(cheat.id)));
            }
        }
        laid_ = true;
    }

    // The player left the game's Cheats menu or typed a code: what differs now is theirs. One of the list goes into the career, one with a word of its own, if the launcher had
    // it on, stays as they left it until they quit
    template <typename Memory>
    void chosen(Memory& m) {
        if (!laid_) {
            return;
        }
        for (std::size_t k = 0; k < kListCount; ++k) {
            const std::uint8_t now = m.byte(value_at(k));
            if (now != shown_[k]) {
                own_[k] = shown_[k] = now;
                if (k == static_cast<std::size_t>(Id::Stud) && want_.of(Id::AllStats) == 10) {
                    want_.values[static_cast<std::size_t>(Id::AllStats)] = m.word(kStatsWord);
                }
                want_.values[k] = 0;
            }
        }
        for (const Cheat& cheat : kCheats) {
            std::uint32_t& want = want_.values[static_cast<std::size_t>(cheat.id)];
            if (cheat.word != 0 && want != 0) {
                const std::uint32_t now = m.word(cheat.word);
                want = cheat.kind == Kind::Level ? now : switched_on(cheat.id, now) ? 1 : 0;
            }
        }
    }

    // Around the writing of a career: the career's own values in the image, then what was there again
    template <typename Memory>
    void write(Memory& m, bool done) const {
        for (std::size_t k = 0; laid_ && k < kListCount; ++k) {
            if (own_[k] != shown_[k]) {
                m.set_byte(value_at(k), done ? shown_[k] : own_[k]);
            }
        }
    }

private:
    static constexpr std::uint32_t value_at(std::size_t k) { return kList + 4 * static_cast<std::uint32_t>(k) + 2; }
    Choice want_;
    std::array<std::uint8_t, kListCount> own_{}, shown_{};   // the career's, and what the image has
    bool laid_ = false;
};

}  // namespace opentony::cheats
