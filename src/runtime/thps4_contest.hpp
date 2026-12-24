// THPS4's contests (plans THPS4career.md F5): three heats, five judges, seven computer riders. The rules only, with no engine calls: they are THPS2's (its
// Competition object, competition.cpp), read in SLUS_014.85 at 0x800818c0 (the judges), 0x80081de0 (the riders) and 0x800824c0 (the end), with THPS4's
// thresholds and bail deduction. The rider is participant 0; a score is in tenths, 0..999.
#pragma once

#include "thps4_goals.hpp"

#include <cstdint>

namespace opentony::runtime::thps4 {

constexpr int kHeats = 3;
constexpr int kJudges = 5;
constexpr int kRiders = 8;

class Contest {
public:
    void begin(const Goals& goals, int difficulty, std::uint32_t seed);
    // The heat is over: judged, the computer riders' heats scored, the standings sorted; heat() moves on
    void judge(std::int64_t score, std::uint32_t bails);

    [[nodiscard]] int heat() const { return heat_; }                        // heats judged so far
    [[nodiscard]] bool over() const { return heat_ >= kHeats; }
    [[nodiscard]] int marks(int judge) const { return marks_[judge]; }      // the last heat's
    [[nodiscard]] bool dropped(int judge) const { return judge == low_ || judge == high_; }
    [[nodiscard]] int score(int rider, int heat) const { return scores_[rider][heat]; }
    [[nodiscard]] int total(int rider) const;                               // the first heat's score, then the best two together
    [[nodiscard]] std::int64_t best_points() const;                         // the player's better trick score of the two heats that count
    [[nodiscard]] int at(int place) const { return order_[place]; }         // the rider in that place
    [[nodiscard]] int place() const;                                        // the player's, 0 the first
    [[nodiscard]] int medal() const { return over() && place() < 3 ? 3 - place() : 0; }   // 3 gold, 2 silver, 1 bronze

private:
    [[nodiscard]] int random(int below);

    std::uint32_t gold_ = 0, silver_ = 0, bronze_ = 0;
    std::uint32_t bail_first_ = 0, bail_below_ = 0;
    std::uint32_t seed_ = 0;
    int heat_ = 0;
    std::int64_t points_[kHeats] = {};   // the player's trick score in each heat
    int marks_[kJudges] = {};
    int low_ = -1, high_ = -1;
    int scores_[kRiders][kHeats] = {};
    int order_[kRiders] = {0, 1, 2, 3, 4, 5, 6, 7};
    int bracket_[kRiders] = {};              // how good a computer rider is: 0 the best
    struct {
        int favourite, bonus, disliked, penalty;
    } judges_[kJudges] = {};
};

}  // namespace opentony::runtime::thps4
