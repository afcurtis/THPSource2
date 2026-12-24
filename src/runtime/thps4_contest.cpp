#include "thps4_contest.hpp"

#include <algorithm>
#include <utility>

namespace opentony::runtime::thps4 {

namespace {
constexpr int kLadder[4] = {975, 920, 870, 820};   // what twice the gold score, the gold, the silver and the bronze are worth
constexpr int kFloor = 300, kRiderFloor = 520, kMost = 999;
constexpr std::uint64_t kMostDeducted = 300;
}  // namespace

int Contest::random(int below) {
    seed_ = seed_ * 1103515245u + 12345u;
    return static_cast<int>((static_cast<std::uint64_t>(seed_ >> 16) * static_cast<std::uint64_t>(std::max(below, 0))) >> 16);
}

void Contest::begin(const Goals& goals, int difficulty, std::uint32_t seed) {
    *this = Contest{};
    const auto row = static_cast<std::size_t>(std::clamp(difficulty, 0, static_cast<int>(kDifficulties) - 1));
    gold_ = std::max(goals.judges[row][0], 1u);
    silver_ = std::min(goals.judges[row][1], gold_);
    bronze_ = std::clamp(goals.judges[row][2], 1u, std::max(silver_, 1u));
    bail_first_ = goals.bail[row][0];
    bail_below_ = goals.bail[row][1];
    seed_ = seed;
    for (int k = 0; k < kRiders; ++k) {
        bracket_[k] = k - 1;
    }
    for (int k = kRiders - 1; k > 1; --k) {
        std::swap(bracket_[k], bracket_[1 + random(k)]);
    }
    int liked[kRiders], disliked[kRiders];   // no two judges have the same favourite, nor the same dislike
    for (int k = 0; k < kRiders; ++k) {
        liked[k] = disliked[k] = k;
    }
    for (int j = 0; j < kJudges; ++j) {
        std::swap(liked[j], liked[j + random(kRiders - j)]);
        std::swap(disliked[j], disliked[j + random(kRiders - j)]);
        judges_[j] = {liked[j], random(10), disliked[j], random(10)};
    }
}

void Contest::judge(std::int64_t points, std::uint32_t bails) {
    if (over()) {
        return;
    }
    points_[heat_] = std::max<std::int64_t>(points, 0);
    const auto score = static_cast<std::uint64_t>(points_[heat_]);
    // the part of the way from `from` to `to`, of `worth` tenths (Q12, as the original)
    const auto between = [&](std::uint64_t from, std::uint64_t to, int worth) {
        return static_cast<int>(((((score - from) << 12) / std::max<std::uint64_t>(to - from, 1)) * static_cast<std::uint64_t>(worth)) >> 12);
    };
    for (int j = 0; j < kJudges; ++j) {
        std::int64_t mark = 0;
        if (score > std::uint64_t{gold_} * 2) {
            mark = kLadder[0] + std::min(between(std::uint64_t{gold_} * 2, std::uint64_t{gold_} * 5, 1000 - kLadder[0]), 1000);
        } else if (score > gold_) {
            mark = kLadder[1] + between(gold_, std::uint64_t{gold_} * 2, kLadder[0] - kLadder[1]);
        } else if (score > silver_) {
            mark = kLadder[2] + between(silver_, gold_, kLadder[1] - kLadder[2]);
        } else if (score > bronze_) {
            mark = kLadder[3] + between(bronze_, silver_, kLadder[2] - kLadder[3]);
        } else {
            mark = kFloor + between(0, bronze_, kLadder[3] - kFloor);
        }
        const std::uint64_t each = bail_first_ + static_cast<std::uint32_t>(random(static_cast<int>(bail_below_)));
        mark = std::max<std::int64_t>(mark - static_cast<std::int64_t>(std::min(bails * each, kMostDeducted)), 0);
        if (mark > 8) {
            mark -= random(8);
        }
        mark += judges_[j].favourite == 0 ? judges_[j].bonus : 0;
        if (judges_[j].disliked == 0 && judges_[j].penalty < mark) {
            mark -= judges_[j].penalty;
        }
        marks_[j] = score == 0 ? 0 : static_cast<int>(std::clamp<std::int64_t>(mark, 0, kMost));
    }
    low_ = static_cast<int>(std::min_element(marks_, marks_ + kJudges) - marks_);
    high_ = low_ == 0 ? 1 : 0;
    int sum = 0;
    for (int j = 0; j < kJudges; ++j) {
        high_ = j != low_ && marks_[j] > marks_[high_] ? j : high_;
        sum += marks_[j];
    }
    scores_[0][heat_] = (sum - marks_[low_] - marks_[high_]) / (kJudges - 2);
    for (int rider = 1; rider < kRiders; ++rider) {
        int value = bracket_[rider] < 3 ? kLadder[1 + bracket_[rider]] : kRiderFloor + random(kLadder[3] - kRiderFloor);
        value -= random(15);
        for (const auto& judge : judges_) {
            value += judge.favourite == rider ? judge.bonus : 0;
            value -= judge.disliked == rider ? judge.penalty : 0;
        }
        scores_[rider][heat_] = std::clamp(value, 0, kMost);
    }
    ++heat_;
    std::sort(order_, order_ + kRiders, [&](int a, int b) { return total(a) != total(b) ? total(a) > total(b) : a < b; });
}

int Contest::total(int rider) const {
    const int* s = scores_[rider];
    return s[0] + s[1] + s[2] - (heat_ > 1 ? std::min({s[0], s[1], s[2]}) : 0);
}

std::int64_t Contest::best_points() const {
    int dropped = kHeats - 1;   // the lowest judged; of equal ones the later (as standalone_challenge.cpp's)
    for (int h = kHeats - 2; h >= 0; --h) {
        dropped = scores_[0][h] < scores_[0][dropped] ? h : dropped;
    }
    std::int64_t best = 0;
    for (int h = 0; h < kHeats; ++h) {
        best = h != dropped ? std::max(best, points_[h]) : best;
    }
    return best;
}

int Contest::place() const { return static_cast<int>(std::find(order_, order_ + kRiders, 0) - order_); }

}  // namespace opentony::runtime::thps4
