// Arcade Mode's CAREER file (Saves\arcade_career.tsv, hooks/kits/arcade_career.hpp) as the launcher's Progress takes it: a SavedCareer of its own, for THPS2's, THPS1's
// and THPS3's levels, that load_stats joins to the original game's saves; and the other way, what the game joins to its CAREER at the start. Nothing here writes but a spare copy put back (spare_copy.hpp). THPS4's career is a file of its own (thps4_progress.hpp).
#pragma once

#include "hooks/kits/arcade_career.hpp"
#include "launcher/stats.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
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

}  // namespace opentony::stats
