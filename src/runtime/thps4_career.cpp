#include "thps4_career.hpp"

#include <algorithm>

namespace opentony::runtime::thps4 {

namespace {

// the letters' power-up kinds in the words' order (C-O-M-B-O's two Os are both kind 2: told apart by their nodes)
constexpr std::uint32_t kSkateKinds[5] = {4, 5, 6, 10, 15};
constexpr std::uint32_t kComboKinds[5] = {1, 2, 3, 7, 2};
constexpr std::uint32_t kAllLetters = 0x1f;

}  // namespace

bool Career::begin(const Goals& goals, int level, int difficulty, std::uint32_t got, const std::vector<Powerup>& powerups) {
    clear();
    if (level < 0 || static_cast<std::size_t>(level) >= goals.levels.size()) {
        return false;
    }
    goals_ = &goals;
    level_ = &goals.levels[static_cast<std::size_t>(level)];
    difficulty_ = std::clamp(difficulty, 0, static_cast<int>(kDifficulties) - 1);
    got_ = got;
    for (const Powerup& p : powerups) {
        if (icon_kind(p.kind) && p.last < kRows) {
            icons_.push_back(p);
        }
    }
    return true;
}

std::int64_t Career::target(int row) const {
    const Goal& g = goal(row);
    const auto pick = [&](const std::uint32_t* table, std::int32_t count) {
        return 1000 * static_cast<std::int64_t>(g.argument >= 0 && g.argument < count ? table[g.argument] : static_cast<std::uint32_t>(std::max(g.argument, 0)));
    };
    if (g.type == kScore) {
        return pick(goals_->score[difficulty_], 8);
    }
    return g.type == kComboScore ? pick(goals_->combo[difficulty_], 3) : 0;
}

bool Career::available(int row) const {
    if (level_ == nullptr || row < 0 || row >= static_cast<int>(kRows)) {
        return false;
    }
    const Goal& g = goal(row);
    // (a pro goal, `skater` a number or -2, waits for F5's rule)
    return playable(g.type) && g.type != kTape && g.skater == -1 && (got_ & (1u << row)) == 0 && (g.needs & ~got_) == 0;
}

int Career::icon_row(std::uint16_t node) const {
    const auto found = std::find_if(icons_.begin(), icons_.end(), [&](const Powerup& p) { return p.node == node; });
    return found == icons_.end() ? -1 : found->last;
}

int Career::icon_node(int row) const {
    const auto found = std::find_if(icons_.begin(), icons_.end(), [&](const Powerup& p) { return p.last == row; });
    return found == icons_.end() ? -1 : found->node;
}

const char* Career::word() const {
    const std::int32_t type = active_ >= 0 ? goal(active_).type : kEmpty;
    return type == kSkate ? "SKATE" : type == kCombo ? "COMBO" : "";
}

void Career::start(int row, std::vector<Event>& out) {
    active_ = last_ = row;
    prompt_ = -1;
    phase_ = Phase::kBriefing;
    clock_ = static_cast<std::int32_t>(goal(row).seconds) * 60 + kStartTicks;
    since_start_ = 0;
    letters_ = 0;
    score_ = 0;
    out.push_back({Event::kStart, row, false});
}

void Career::finish(Event::Kind kind, std::vector<Event>& out) {
    if (active_ < 0) {
        return;
    }
    if (kind == Event::kGot) {
        got_ |= 1u << active_;
        last_ = -1;
    }
    out.push_back({kind, active_, true});
    active_ = -1;
    phase_ = Phase::kFreeRoam;
    letters_ = 0;
}

std::vector<Event> Career::tick(const Tick& t) {
    std::vector<Event> out;
    if (level_ == nullptr) {
        return out;
    }
    const bool pressed = t.select && !select_was_;
    select_was_ = t.select;
    const bool bailed = t.bails != bails_;
    bails_ = t.bails;
    if (active_ < 0) {
        prompt_ = -1;
        if (!t.grounded || t.in_combo) {
            return out;
        }
        std::int64_t nearest = static_cast<std::int64_t>(kReach) * kReach;
        for (const Powerup& p : icons_) {
            std::int64_t square = 0;
            for (int k = 0; k < 3; ++k) {
                const std::int64_t d = static_cast<std::int64_t>(p.position[k]) - t.position[k];
                square += d * d;
            }
            if (square < nearest && available(p.last)) {
                nearest = square;
                prompt_ = p.last;
            }
        }
        if (prompt_ >= 0 && pressed) {
            start(prompt_, out);
        }
        return out;
    }
    since_start_ += t.ticks;
    if (phase_ == Phase::kBriefing) {
        if (!t.moving_off && !t.in_combo && t.grounded) {
            return out;
        }
        phase_ = Phase::kRunning;
    }
    clock_ -= t.ticks;
    const std::int64_t banked = t.score - score_;
    score_ = t.score;
    const std::int32_t type = goal(active_).type;
    if ((type == kScore && banked > 0 && t.score >= target(active_)) || (type == kComboScore && banked > 0 && banked >= target(active_))) {
        finish(Event::kGot, out);
    } else if (type == kCombo && letters_ != 0 && (bailed || !t.in_combo)) {
        finish(Event::kFailed, out);
    } else if (clock_ <= 0 && t.grounded && !t.in_combo) {
        finish(Event::kFailed, out);
    }
    return out;
}

std::vector<Event> Career::letter(std::uint32_t kind, std::uint16_t node, bool in_combo) {
    std::vector<Event> out;
    const std::string spelled = word();
    if (spelled.empty()) {
        return out;
    }
    const bool combo = goal(active_).type == kCombo;
    if (combo && letters_ == 0 && !in_combo) {
        finish(Event::kFailed, out);
        return out;
    }
    const std::uint32_t* kinds = combo ? kComboKinds : kSkateKinds;
    for (int k = 0; k < 5; ++k) {
        const bool have = (letters_ & (1u << k)) != 0;
        if (kinds[k] == kind && have && letter_nodes_[k] == node) {
            return out;   // the same one again
        }
        if (kinds[k] == kind && !have) {
            letters_ |= 1u << k;
            letter_nodes_[k] = node;
            break;
        }
    }
    if (letters_ == kAllLetters) {
        finish(Event::kGot, out);
    }
    return out;
}

std::vector<Event> Career::tape() {
    std::vector<Event> out;
    for (int row = 0; level_ != nullptr && row < static_cast<int>(kRows); ++row) {
        if (goal(row).type == kTape && (got_ & (1u << row)) == 0) {
            got_ |= 1u << row;
            out.push_back({Event::kGot, row, false});
            break;
        }
    }
    return out;
}

std::vector<Event> Career::left_area(std::uint32_t row) {
    std::vector<Event> out;
    if (active_ >= 0 && (row == static_cast<std::uint32_t>(active_) || row >= 0x21)) {
        finish(Event::kFailed, out);
    }
    return out;
}

std::vector<Event> Career::retry() {
    std::vector<Event> out;
    if (last_ < 0) {
        return out;
    }
    const int row = last_;
    finish(Event::kEnded, out);
    out.push_back({Event::kPlace, row, false});
    start(row, out);
    return out;
}

std::vector<Event> Career::end() {
    std::vector<Event> out;
    finish(Event::kEnded, out);
    return out;
}

std::vector<std::string> Career::lines(int row, const std::string& text) const { return plain_lines(text, target(row) / 1000); }

std::vector<std::string> plain_lines(const std::string& text, std::int64_t thousands) {
    std::vector<std::string> out(1);
    for (std::size_t k = 0; k < text.size(); ++k) {
        const char c = text[k];
        if (text.compare(k, 3, "^^|") == 0) {
            const std::size_t close = text.find("^^|", k + 3);
            if (close == std::string::npos) {
                break;
            }
            k = close + 2;
            if (!out.back().empty() && out.back().back() == ' ') {
                out.back().pop_back();
            }
        } else if (text.compare(k, 2, "%d") == 0) {
            out.back() += std::to_string(thousands);
            ++k;
        } else if (c == '\n') {
            out.emplace_back();
        } else if (c != '[' && c != ']' && c != '{' && c != '}' && c != '~') {
            out.back() += c;
        }
    }
    while (!out.empty() && out.back().empty()) {
        out.pop_back();
    }
    return out;
}

}  // namespace opentony::runtime::thps4
