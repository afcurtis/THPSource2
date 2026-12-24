#include "thps4_career.hpp"

#include <algorithm>
#include <bit>
#include <cctype>

namespace opentony::runtime::thps4 {

namespace {

// the letters' power-up kinds in the words' order (C-O-M-B-O's two Os are both kind 2: told apart by their nodes)
constexpr std::uint32_t kSkateKinds[5] = {4, 5, 6, 10, 15};
constexpr std::uint32_t kComboKinds[5] = {1, 2, 3, 7, 2};
constexpr std::uint32_t kAllLetters = 0x1f;

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

}  // namespace

int goals_got(std::uint32_t got) { return std::popcount(got & kGoalBits); }

int medal_got(std::uint32_t got) { return (got & kGoldBit) != 0 ? 3 : (got & kSilverBit) != 0 ? 2 : (got & kBronzeBit) != 0 ? 1 : 0; }

int goal_points(std::uint32_t got) {
    const int medal = medal_got(got);   // (gold's third point is the goal's own)
    return goals_got(got) + std::min(medal, 2);
}

bool pro_got(const Level& level, std::uint32_t got) {
    for (std::size_t row = 0; row < kRows; ++row) {
        if (level.goals[row].skater >= 0 && (got & (1u << row)) != 0) {
            return true;
        }
    }
    return false;
}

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
        if (!icon_kind(p.kind)) {
            items_.push_back(p);
        } else if (p.last < kRows) {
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
    if (g.type == kHorse) {
        return 1000 * static_cast<std::int64_t>(goals_->horse[difficulty_][row == active_ ? std::clamp(beaten_, 0, 4) : 0]);
    }
    return g.type == kComboScore ? pick(goals_->combo[difficulty_], 3) : 0;
}

bool Career::available(int row) const {
    if (level_ == nullptr || row < 0 || row >= static_cast<int>(kRows)) {
        return false;
    }
    const Goal& g = goal(row);
    const bool open = g.skater == -1 || (pros_open() && (g.skater >= 0 || pro_elsewhere_ || pro_got(*level_, got_)));
    return playable(g.type) && g.type != kTape && g.type != kComplete && open && ((got_ | lacking_) & (1u << row)) == 0 && (g.needs & ~got_) == 0;
}

bool Career::pros_open() const { return goals_elsewhere_ + goals_got(got_) >= kProGoals; }

int Career::item_index(std::uint16_t node) const {
    int index = 0;
    for (const Powerup& p : items_) {
        if (p.kind >= 0x18 && p.kind <= 0x1a) {
            if (p.node == node) {
                return index;
            }
            ++index;
        }
    }
    return -1;
}

int Career::item_count() const {
    return static_cast<int>(std::count_if(items_.begin(), items_.end(), [](const Powerup& p) { return p.kind >= 0x18 && p.kind <= 0x1a; }));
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
    return type == kSkate ? "SKATE" : type == kCombo ? "COMBO" : type == kHorse ? "HORSE" : "";
}

void Career::start(int row, std::vector<Event>& out) {
    const bool next_heat = active_ == row && (phase_ == Phase::kJudged || phase_ == Phase::kStandings);
    if (goal(row).type == kContest && !next_heat) {
        seed_ = seed_ * 69069u + 1;
        contest_.begin(*goals_, difficulty_, seed_);
    }
    beaten_ = 0;
    since_letter_ = kLetterHold;
    heat_bails_ = 0;
    active_ = last_ = row;
    prompt_ = -1;
    phase_ = Phase::kBriefing;
    clock_ = static_cast<std::int32_t>(goal(row).seconds) * 60 + kStartTicks;
    since_start_ = 0;
    letters_ = 0;
    score_ = 0;
    count_ = items_needed_ = 0;
    gaps_got_ = 0;
    pending_gap_ = -1;
    pending_trick_ = false;
    pending_count_ = grind_ticks_ = 0;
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
    out.push_back({kind, active_, phase_ == Phase::kBriefing || phase_ == Phase::kRunning});   // (a heat's end has signalled already)
    active_ = -1;
    phase_ = Phase::kFreeRoam;
    letters_ = 0;
    if (kind == Event::kGot) {
        complete(out);
    }
}

void Career::complete(std::vector<Event>& out) {
    std::uint32_t wanted = 0;
    int row = -1;
    for (int k = 0; k < static_cast<int>(kRows); ++k) {
        const Goal& g = goal(k);
        if (g.type == kComplete) {
            row = k;
        } else if (g.type != kEmpty && g.skater == -1) {
            wanted |= 1u << k;
        }
    }
    if (row >= 0 && (got_ & (1u << row)) == 0 && (got_ & wanted) == wanted && std::popcount(taken_) >= item_count()) {
        got_ |= 1u << row;
        out.push_back({Event::kGot, row, false});
    }
}

void Career::next_target() {
    clock_ = static_cast<std::int32_t>(goal(active_).seconds) * 60 + kStartTicks;
}

void Career::miss(std::vector<Event>& out) {
    if (since_letter_ < kLetterHold) {
        return;
    }
    since_letter_ = 0;
    letters_ = letters_ << 1 | 1;
    out.push_back({Event::kLetter, active_, false});
    if (letters_ == kAllLetters) {
        finish(Event::kFailed, out);
    } else {
        next_target();
    }
}

void Career::heat_over(std::vector<Event>& out) {
    contest_.judge(score_, heat_bails_);
    if (contest_.over()) {   // kept from here on, whatever the player does with the pages
        constexpr std::uint32_t kMedals[4] = {0, kBronzeBit, kSilverBit, kGoldBit};
        got_ |= kMedals[contest_.medal()];
    }
    phase_ = Phase::kJudged;
    page_ticks_ = 0;
    out.push_back({Event::kHeat, active_, true});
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
    if (bailed) {
        pending_gap_ = -1;
        pending_trick_ = false;
        pending_count_ = 0;
    }
    if (phase_ == Phase::kJudged || phase_ == Phase::kStandings) {
        score_ = t.score;
        page_ticks_ += t.ticks;
        if (!pressed || page_ticks_ < kPageHold) {
            return out;
        }
        page_ticks_ = 0;
        if (phase_ == Phase::kJudged) {
            phase_ = Phase::kStandings;
        } else if (contest_.over()) {
            finish(contest_.medal() == 3 ? Event::kGot : Event::kFailed, out);
        } else {
            out.push_back({Event::kPlace, active_, false});
            start(active_, out);
        }
        return out;
    }
    const std::int32_t counts = active_ >= 0 ? goal(active_).type : kEmpty;
    const bool touches = active_ >= 0 && goal(active_).touches;
    if (!touches && (counts == kLipExtensions || counts == kGrindExtensions)) {
        pending_count_ += static_cast<std::int32_t>(counts == kLipExtensions ? t.lip_extensions - lip_extensions_ : t.grind_extensions - grind_extensions_);
    }
    lip_extensions_ = t.lip_extensions;
    grind_extensions_ = t.grind_extensions;
    pending_count_ += touches && counts == kLipExtensions && t.lip && !lip_was_ ? 1 : 0;
    lip_was_ = t.lip;
    const std::int32_t on_rail = t.grind ? grind_ticks_ + t.ticks : 0;
    pending_count_ += touches && counts == kGrindExtensions && on_rail >= kGrindTicks && grind_ticks_ < kGrindTicks ? 1 : 0;
    grind_ticks_ = on_rail;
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
    since_letter_ += t.ticks;
    heat_bails_ += bailed ? 1 : 0;
    if (type == kContest) {
        if (clock_ <= 0 && t.grounded && !t.in_combo) {
            heat_over(out);
        }
        return out;
    }
    if (type == kHorse) {
        if (bailed) {
            miss(out);
        } else if (banked > 0 && banked >= target(active_)) {
            ++beaten_;
            if (beaten_ >= 5) {
                finish(Event::kGot, out);
            } else {
                next_target();
                out.push_back({Event::kBeaten, active_, false});
            }
        } else if (banked > 0 || (clock_ <= 0 && t.grounded && !t.in_combo)) {
            miss(out);
        }
        return out;
    }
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
    if (active_ < 0 || (goal(active_).type != kCombo && goal(active_).type != kSkate)) {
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
            complete(out);
            break;
        }
    }
    return out;
}

std::vector<Event> Career::item(std::uint16_t node) {
    std::vector<Event> out;
    const int index = item_index(node);
    if (index >= 0) {
        taken_ |= 1u << index;
        complete(out);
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

std::vector<Event> Career::out_of_bounds() {
    std::vector<Event> out;
    if (active_ >= 0 && (goal(active_).type == kCombo || goal(active_).type == kComboScore)) {
        finish(Event::kFailed, out);
    } else if (active_ >= 0 && goal(active_).type == kHorse) {
        miss(out);
    }
    return out;
}

void Career::collectable(std::uint16_t node) {
    const auto found = std::find_if(items_.begin(), items_.end(), [&](const Powerup& p) { return p.node == node; });
    if (found != items_.end() && found->last != 0xffff) {
        items_needed_ = found->last;
    }
}

std::vector<Event> Career::collect() {
    std::vector<Event> out;
    if (active_ >= 0 && goal(active_).type == kCollect && ++count_ >= needed()) {
        finish(Event::kGot, out);
    }
    return out;
}

std::vector<Event> Career::count() {
    std::vector<Event> out;
    if (active_ >= 0 && goal(active_).type == kCount && counting() && ++count_ >= needed()) {
        finish(Event::kGot, out);
    }
    return out;
}

void Career::one_of_set(std::vector<Event>& out) {
    const std::uint32_t bit = 1u << ((pending_gap_ - goal(active_).argument) & 31);
    pending_gap_ = -1;
    if ((gaps_got_ & bit) != 0) {
        return;
    }
    gaps_got_ |= bit;
    if (++count_ >= needed()) {
        finish(Event::kGot, out);
    }
}

bool Career::crossing(std::uint32_t id) const {
    return active_ >= 0 && goal(active_).crossed && goal(active_).argument == static_cast<std::int32_t>(id);
}

std::vector<Event> Career::gap(std::uint32_t id, bool in_combo) {
    std::vector<Event> out;
    if (active_ < 0) {
        return out;
    }
    const Goal& g = goal(active_);
    const std::int32_t of = static_cast<std::int32_t>(id) - g.argument;
    if (g.type == kTrickGap) {
        pending_trick_ = pending_trick_ || (of == 0 && in_combo);
    } else if (g.type == kGap && of == 0) {
        if (pending_gap_ >= 0) {
            finish(Event::kGot, out);
        } else {
            pending_gap_ = static_cast<std::int32_t>(id);
        }
    } else if (g.type == kGapSet && of >= 0 && of < needed()) {
        if (pending_gap_ >= 0) {
            one_of_set(out);
        }
        pending_gap_ = static_cast<std::int32_t>(id);
    }
    return out;
}

std::vector<Event> Career::landed(const std::vector<std::string>& tricks) {
    std::vector<Event> out;
    if (active_ < 0) {
        return out;
    }
    const std::int32_t type = goal(active_).type;
    if (type == kTrickGap && pending_trick_) {
        const std::vector<std::string> nouns = goal(active_).nouns();
        if (std::any_of(tricks.begin(), tricks.end(), [&](const std::string& t) {
                return std::any_of(nouns.begin(), nouns.end(), [&](const std::string& noun) { return upper(unmarked(t)).find(upper(noun)) != std::string::npos; });
            })) {
            finish(Event::kGot, out);
        }
    } else if (type == kLipExtensions || type == kGrindExtensions) {
        const bool over_time = type == kLipExtensions && goal(active_).touches;
        count_ = over_time ? count_ + pending_count_ : pending_count_;
        pending_count_ = 0;
        if (count_ >= needed()) {
            finish(Event::kGot, out);
        } else if (!over_time) {
            count_ = 0;
        }
    } else if (type == kGap && pending_gap_ >= 0) {
        finish(Event::kGot, out);
    } else if (type == kGapSet && pending_gap_ >= 0) {
        one_of_set(out);
    }
    pending_gap_ = -1;
    pending_trick_ = false;
    return out;
}

std::int32_t Career::needed() const {
    if (active_ < 0) {
        return 0;
    }
    const Goal& g = goal(active_);
    return g.type == kCollect ? items_needed_ : g.type == kCount || g.type == kLipExtensions || g.type == kGrindExtensions ? g.argument : g.type == kGapSet ? static_cast<std::int32_t>(g.noun_count) : 0;
}

std::string Career::progress() const {
    if (needed() <= 0) {
        return {};
    }
    const Goal& g = goal(active_);
    // a set of gaps has no noun: the last word of its name, as the original
    const std::string noun = g.type == kGapSet ? g.name.substr(g.name.rfind(' ') + 1)
                             : g.noun.empty() && (g.type == kLipExtensions || g.type == kGrindExtensions) ? "EXTENSIONS" : g.noun;
    return std::to_string(std::min(in_hand(), needed())) + " OF " + std::to_string(needed()) + " " + noun;
}

std::vector<Event> Career::retry() {
    std::vector<Event> out;
    if (last_ < 0) {
        return out;
    }
    const int row = last_;
    if (active_ == row && contest_.over() && goal(row).type == kContest) {   // (a contest that is decided: gold needs no retry)
        out = end();
        if (last_ < 0) {
            return out;
        }
    }
    finish(Event::kEnded, out);
    out.push_back({Event::kPlace, row, false});
    start(row, out);
    return out;
}

std::vector<Event> Career::end() {
    std::vector<Event> out;
    const bool decided = active_ >= 0 && (phase_ == Phase::kJudged || phase_ == Phase::kStandings) && contest_.over();
    finish(!decided ? Event::kEnded : contest_.medal() == 3 ? Event::kGot : Event::kFailed, out);
    return out;
}

std::vector<Event> Career::end_heat() {
    std::vector<Event> out;
    if (active_ >= 0 && goal(active_).type == kContest && (phase_ == Phase::kRunning || phase_ == Phase::kBriefing)) {
        heat_over(out);
    }
    return out;
}

std::vector<std::string> Career::lines(int row, const std::string& text, const Buttons& buttons) const {
    const bool heat = goal(row).type == kContest;   // (its "%d" is the heat)
    return plain_lines(text, heat ? (row == active_ ? contest_.heat() + 1 : 1) : target(row) / 1000, buttons);
}

std::vector<std::string> plain_lines(const std::string& text, std::int64_t thousands, const Buttons& buttons) {
    std::vector<std::string> out(1);
    for (std::size_t k = 0; k < text.size(); ++k) {
        const char c = text[k];
        if (text.compare(k, 3, "^^|") == 0) {
            const std::size_t close = text.find("^^|", k + 3);
            if (close == std::string::npos) {
                break;
            }
            const std::string shown = buttons ? buttons(text.substr(k + 3, close - k - 3)) : std::string();
            k = close + 2;
            out.back() += shown;
            if (shown.empty() && !out.back().empty() && out.back().back() == ' ') {
                out.back().pop_back();
            }
        } else if (buttons && (c == 'L' || c == 'R') && k + 1 < text.size() && (text[k + 1] == '1' || text[k + 1] == '2') &&
                   (k == 0 || std::isalnum(static_cast<unsigned char>(text[k - 1])) == 0) && (k + 2 == text.size() || std::isalnum(static_cast<unsigned char>(text[k + 2])) == 0)) {
            const std::string name = text.substr(k, 2), shown = buttons(name);
            out.back() += shown.empty() ? name : shown;
            ++k;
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
