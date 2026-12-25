// Arcade Mode's CAREER file (Saves\arcade_career.tsv, hooks/kits/arcade_career.hpp) as the launcher's Progress takes it: a SavedCareer of its own, for THPS2's, THPS1's
// and THPS3's levels, that load_stats joins to the original game's saves; and the other way, what the game joins to its CAREER at the start. Nothing here writes but a spare copy put back (spare_copy.hpp). THPS4's career is a file of its own (thps4_progress.hpp).
#pragma once

#include "hooks/kits/arcade_career.hpp"
#include "launcher/stats.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <vector>

namespace opentony::stats {

// The goals and contest medals of each skater; none of a v1 file's shared progress, which is no skater's yet (as the game's PROGRESS). A goal the stats file saw got
// only with a cheat on is left out, as the trophies leave it (cheat_only_goals)
inline SavedCareer arcade_career_goals(const opentony::kitdll::arcade_career::Career& career, const std::vector<Visit>& visits) {
    namespace ac = opentony::kitdll::arcade_career;
    SavedCareer out;
    const CheatGoals cheated = career.checked() ? CheatGoals{} : cheat_only_goals(visits);   // (a checked file holds none)
    for (int skater = 0; skater < kCareerSkaters; ++skater) {
        const ac::Progress* own = career.find(skater);
        if (own == nullptr) {
            continue;
        }
        for (const auto& [level, at] : own->all()) {
            if (level >= 0 && level < kCareerLevels) {
                const auto word = ac::contest(level) ? at.goals & (ac::kGoldBit | ac::kSilverBit | ac::kBronzeBit) : honest_goals(cheated, skater, level, at.goals & ac::countable(level));
                out.masks[static_cast<std::size_t>(skater)][static_cast<std::size_t>(level)] = static_cast<std::uint16_t>(word);
            }
        }
    }
    return out;
}
// empty without the file
inline SavedCareer load_arcade_career(const std::filesystem::path& saves, const std::vector<Visit>& visits) {
    opentony::kitdll::arcade_career::Career career;
    (void)career.load(saves / "arcade_career.tsv");   // (none, or one that cannot be read: nobody has any)
    return arcade_career_goals(career, visits);
}

// The *.SAV's goals without those got only with a cheat on
inline SavedCareer honest_saves(SavedCareer saves, const CheatGoals& cheated) {
    for (int skater = 0; skater < kSavedSkaters; ++skater) {
        for (int level = 0; level < kSavedLevels; ++level) {
            std::uint16_t& word = saves.masks[static_cast<std::size_t>(skater)][static_cast<std::size_t>(level)];
            word = static_cast<std::uint16_t>((word & ~0x3ffu) | honest_goals(cheated, skater, level, word & 0x3ffu));
        }
    }
    return saves;
}

// ---- the game's side (standalone_challenge.cpp): one career, so what Classic Mode's saves and the older contests have counts in CAREER ----

// Joins the saves (honest_saves) and the best medals of the scores file's competition runs to every skater's Arcade career, as the launcher counts them. What is there
// already changes nothing, so cash is paid once. True when anything was new. Only levels CAREER can have; the unused skater 16 stays out
inline bool join_careers(opentony::kitdll::arcade_career::Career& career, const SavedCareer& saves, const std::vector<opentony::scores::Record>& runs) {
    namespace ac = opentony::kitdll::arcade_career;
    bool fresh = false;
    for (int skater = 0; skater < kSavedSkaters; ++skater) {
        for (const int level : ac::kThps2Order) {
            const auto s = static_cast<std::size_t>(skater), l = static_cast<std::size_t>(level);
            const auto goals = static_cast<std::uint16_t>(saves.masks[s][l] & ac::countable(level));
            const auto cash = ac::contest(level) ? std::array<std::uint32_t, 2>{} : saves.cash[s][l];
            if (skater != kUnusedSkater && (goals != 0 || cash[0] != 0 || cash[1] != 0)) {
                fresh = career.own(skater).merge(level, goals, cash[0], cash[1]) || fresh;
            }
        }
    }
    for (int skater = 0; skater < kCareerSkaters; ++skater) {
        for (const int level : kContestLevels) {
            if (const int medal = skater == kUnusedSkater ? 0 : medal_rank(best_medal(runs, skater, level, saves)); medal > 0) {   // (medal_rank's numbers are ac::Medal's)
                const bool better = medal > career.own(skater).medal(level);
                (void)career.own(skater).award(level, medal);
                fresh = better || fresh;
            }
        }
    }
    return fresh;
}

// The goals an older build kept though they were got only with a cheat on (cheat_only_goals): taken out of the career, once a file, so they can be got again and count then.
// The levels they opened stay open. True when the file is to be written
inline bool drop_cheat_goals(opentony::kitdll::arcade_career::Career& career, const CheatGoals& cheated) {
    namespace ac = opentony::kitdll::arcade_career;
    if (career.checked()) {
        return false;
    }
    for (const auto& [at, goals] : cheated) {
        const auto [skater, level] = at;
        if (const ac::Progress* own = career.find(skater); own != nullptr && !ac::contest(level) && (own->level(level).goals & goals) != 0) {
            career.own(skater).take_out(level, static_cast<std::uint16_t>(goals & ac::countable(level)));
        }
    }
    career.set_checked();
    return true;
}

// ---- and back: Classic Mode loads a saved career (standalone_challenge.cpp classic_career_join) ----

struct ImageJoin {
    int skaters = 0, goals = 0, medals = 0, cash = 0;   // what was new
    bool any() const { return skaters > 0; }
};

// Adds each skater's Arcade progress on THPS2's levels to the career in memory: the 0x1dc4 bytes a .SAV holds from +0x200. Only what a record lacks is added, and paid
// as the game pays it (Career::give_goal, give_money, comp_win_lose_display: all cash and cash to spend alike), so a career that holds it already, or one saved after
// this, gets nothing twice. The counts of goals and golds in the record go up with them (the unlocks read those). `cheated`: goals not to bring. A level whose nine goals
// and pickups are only whole together gets its tenth, "100% Goals and Cash": the game gives it as the last of them is got and would never ask again.
inline ImageJoin join_into_image(std::span<std::uint8_t> image, const opentony::kitdll::arcade_career::Career& career, const CheatGoals& cheated) {
    namespace ac = opentony::kitdll::arcade_career;
    ImageJoin out;
    if (!career_image_usable(image)) {
        return out;
    }
    const auto get = [&image](std::size_t at, int bytes) {
        std::uint32_t v = 0;
        for (int k = 0; k < bytes; ++k) {
            v |= static_cast<std::uint32_t>(image[at + static_cast<std::size_t>(k)]) << (8 * k);
        }
        return v;
    };
    const auto put = [&image](std::size_t at, int bytes, std::uint32_t v) {
        for (int k = 0; k < bytes; ++k) {
            image[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (8 * k));
        }
    };
    for (int skater = 0; skater < kSavedSkaters; ++skater) {
        const ac::Progress* own = skater == kUnusedSkater ? nullptr : career.find(skater);
        if (own == nullptr) {
            continue;
        }
        const std::size_t record = save_image::kRecords + static_cast<std::size_t>(skater) * save_image::kStride;
        int goals = 0, medals = 0, golds = 0, cash = 0;
        bool fresh = false;
        for (const int level : ac::kThps2Order) {
            const std::size_t word_at = record + save_image::kMasks + static_cast<std::size_t>(level) * 2, cash_at = record + save_image::kCash + static_cast<std::size_t>(level) * 8;
            const ac::Level had{static_cast<std::uint16_t>(get(word_at, 2)), {get(cash_at, 4), get(cash_at + 4, 4)}};
            const ac::Level arcade = own->level(level);
            ac::Level now = had;
            if (ac::contest(level)) {   // (its cash icons are never in Arcade's run)
                if (const int medal = ac::medal_of_word(arcade.goals); medal > ac::medal_of_word(had.goals)) {
                    now.goals = static_cast<std::uint16_t>(now.goals | ac::medal_bit(medal));
                    ++medals;
                    golds += medal == ac::kGold ? 1 : 0;
                }
            } else {
                const ac::LevelCash* pays = ac::level_cash(level);
                std::array<std::uint32_t, 2> icons{};   // the level's own (a word may be all ones)
                for (int k = 0; pays != nullptr && k < pays->pickup_count; ++k) {
                    icons[static_cast<std::size_t>(k >> 5)] |= 1u << (k & 31);
                }
                now.goals = static_cast<std::uint16_t>(now.goals | honest_goals(cheated, skater, level, arcade.goals & ac::countable(level)));
                now.cash[0] |= arcade.cash[0] & icons[0];
                now.cash[1] |= arcade.cash[1] & icons[1];
                const bool changed = now.goals != had.goals || now.cash[0] != had.cash[0] || now.cash[1] != had.cash[1];
                if (changed && (now.goals & 0x1ff) == 0x1ff && (now.cash[0] & icons[0]) == icons[0] && (now.cash[1] & icons[1]) == icons[1]) {
                    now.goals = static_cast<std::uint16_t>(now.goals | honest_goals(cheated, skater, level, 0x200));
                }
                goals += ac::popcount16(static_cast<std::uint16_t>(now.goals & ~had.goals));
            }
            if (now.goals != had.goals || now.cash[0] != had.cash[0] || now.cash[1] != had.cash[1]) {
                fresh = true;
                cash += ac::cash(level, now) - ac::cash(level, had);
                put(word_at, 2, now.goals);
                put(cash_at, 4, now.cash[0]);
                put(cash_at + 4, 4, now.cash[1]);
            }
        }
        if (fresh) {
            put(record + save_image::kGoalCount, 1, get(record + save_image::kGoalCount, 1) + static_cast<std::uint32_t>(goals));
            put(record + save_image::kGoldCount, 1, get(record + save_image::kGoldCount, 1) + static_cast<std::uint32_t>(golds));
            put(record + save_image::kCashEarned, 4, get(record + save_image::kCashEarned, 4) + static_cast<std::uint32_t>(cash));
            put(record + save_image::kCashToSpend, 4, get(record + save_image::kCashToSpend, 4) + static_cast<std::uint32_t>(cash));
            ++out.skaters;
            out.goals += goals;
            out.medals += medals;
            out.cash += cash;
        }
    }
    return out;
}

}  // namespace opentony::stats
