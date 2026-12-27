// The banner that says cheats are on (plans Cheats.md M1): when it is due and what it says. Portable; standalone_cheats.cpp feeds it, the trophy card draws it
// (trophy_cards.hpp). Test: cheats_test.cpp.
#pragma once

#include "../../runtime/cheats.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace opentony::kitdll::cheatbanner {

inline constexpr const char* kHead = "CHEATS ACTIVE";
inline constexpr const char* kNote = "Scores and trophies are off";
inline constexpr std::size_t kNamed = 3;

struct Text {
    std::string names;
    std::string note;   // empty: scores count
};

inline Text text_of(const cheats::State& state, std::uint64_t on) {
    const std::vector<std::string> all = cheats::names(state, on);
    Text text;
    const std::size_t named = all.size() == kNamed + 1 ? all.size() : kNamed;   // ("and 1 more" is as long as its name)
    for (std::size_t k = 0; k < all.size() && k < named; ++k) {
        text.names += (k == 0 ? "" : ", ") + all[k];
    }
    if (all.size() > named) {
        text.names += " and " + std::to_string(all.size() - named) + " more";
    }
    if (cheats::stops_scores(state, on)) {
        text.note = kNote;
    }
    return text;
}

// Due at the first level of a start with a cheat on, and whenever one is switched on
class Banner {
public:
    // `on`: those on now; `playing`: a level is up and it is the player's
    void poll(std::uint64_t on, bool playing) {
        due_ = due_ || (started_ && (on & ~last_) != 0);
        if (playing && !first_level_) {
            first_level_ = true;
            due_ = due_ || on != 0;
        }
        due_ = due_ && on != 0;
        last_ = on;
        started_ = true;
    }
    // cheats switched on by us (the launcher's): not said before the first level says it
    void assume(std::uint64_t on) {
        last_ |= on;
        started_ = true;
    }
    [[nodiscard]] bool due() const { return due_; }
    void shown() { due_ = false; }

private:
    std::uint64_t last_ = 0;
    bool started_ = false, first_level_ = false, due_ = false;
};

}  // namespace opentony::kitdll::cheatbanner
