// Which trophy card is next and where it is in its few seconds (plans trophies.md T7). Portable: the video DLL's card (standalone_trophy_card.cpp) and, on a computer with no
// font for it, the message in the game's own letters (standalone_trophies.cpp) go by it. Test: trophy_card_test.cpp.
#pragma once

#include "../../launcher/trophy_table.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace opentony::kitdll::trophycards {

namespace tr = opentony::trophies;

struct Card {
    int trophy = -1;                            // its place in kRows; of several, the first of the best grade among them
    int several = 0;                            // 0: that trophy's own card; else a card for so many
    std::array<int, tr::kGradeCount> grades{};  // of several, how many of each
    std::string cheats, note;                   // the cheats' banner (cheat_banner.hpp) instead: those on, and whether anything counts
    [[nodiscard]] bool banner() const { return trophy < 0; }
    [[nodiscard]] tr::Grade grade() const { return tr::kRows[static_cast<std::size_t>(trophy)].grade; }
    [[nodiscard]] bool big() const { return !banner() && grade() >= tr::Grade::Gold; }   // the bigger chime
    [[nodiscard]] std::string head() const { return banner() ? "CHEATS ACTIVE" : several == 0 ? "TROPHY EARNED" : "TROPHIES EARNED"; }
    [[nodiscard]] std::string title() const { return banner() ? cheats : several == 0 ? tr::kRows[static_cast<std::size_t>(trophy)].name : "+" + std::to_string(several) + " more trophies"; }
    [[nodiscard]] std::string foot() const {
        if (banner()) {
            return note;
        }
        if (several == 0) {
            return tr::kGradeNames[static_cast<std::size_t>(grade())];
        }
        std::string text;
        for (std::size_t g = grades.size(); g-- > 0;) {
            if (grades[g] > 0) {
                std::string name = tr::kGradeNames[g];
                name[0] = static_cast<char>(name[0] - 'A' + 'a');
                text += (text.empty() ? "" : ", ") + std::to_string(grades[g]) + " " + name;
            }
        }
        return text;
    }
};

// The next card, asked for whenever none is up. Two trophies in a row have a card each; what waits after those has one between them. `take()`: the oldest one's place,
// `waiting()`: how many wait; `in_a_row` is the caller's to keep, 0 at first.
template <typename Take, typename Waiting>
std::optional<Card> next_card(const Take& take, const Waiting& waiting, int& in_a_row) {
    const int there = waiting();
    if (there <= 0) {
        in_a_row = 0;
        return std::nullopt;
    }
    Card card;
    card.trophy = take();
    if (in_a_row < 2 || there == 1) {
        ++in_a_row;
        return card;
    }
    in_a_row = 0;
    card.several = there;
    ++card.grades[static_cast<std::size_t>(card.grade())];
    for (int k = 1; k < there; ++k) {
        const int next = take();
        const tr::Grade grade = tr::kRows[static_cast<std::size_t>(next)].grade;
        ++card.grades[static_cast<std::size_t>(grade)];
        card.trophy = grade > card.grade() ? next : card.trophy;
    }
    return card;
}

// The same with the cheats' banner in the queue, after the trophies: `due()`, `banner()` its card
template <typename Take, typename Waiting, typename Due, typename Banner>
std::optional<Card> next_of(const Take& take, const Waiting& waiting, const Due& due, const Banner& banner, int& in_a_row) {
    if (std::optional<Card> card = next_card(take, waiting, in_a_row)) {
        return card;
    }
    return due() ? std::optional<Card>(banner()) : std::nullopt;
}

inline constexpr double kSlide = 0.25, kHold = 4.0, kGap = 0.2;   // seconds: in and out each, still, and nothing before the next

// Where the card is, by the wall clock. Held back (a load, a movie, a black screen) it is not drawn: the first half of its time starts over after it, later than that it is done.
class Clock {
public:
    void start() { at_ = 0.0; }
    void step(double seconds, bool held) {
        if (held) {
            at_ = at_ < kSlide + kHold / 2 ? 0.0 : kEnd;
        } else {
            at_ = std::min(at_ + std::clamp(seconds, 0.0, 0.1), kEnd);   // (a frame that hung does not eat the slide)
        }
    }
    [[nodiscard]] bool over() const { return at_ >= kEnd; }
    [[nodiscard]] double at() const { return at_; }   // seconds since it started
    [[nodiscard]] double shown() const {   // 0 outside the picture, 1 in its place
        const double in = std::clamp(at_ / kSlide, 0.0, 1.0), out = std::clamp((at_ - kSlide - kHold) / kSlide, 0.0, 1.0);
        return (1.0 - (1.0 - in) * (1.0 - in) * (1.0 - in)) * (1.0 - out * out * out);
    }

private:
    static constexpr double kEnd = 2 * kSlide + kHold + kGap;
    double at_ = kEnd;
};

}  // namespace opentony::kitdll::trophycards
