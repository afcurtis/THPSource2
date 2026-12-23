// Arcade Mode's CAREER file (Saves\arcade_career.tsv, hooks/kits/arcade_career.hpp) as the launcher's Progress takes it: a SavedCareer of its own, for THPS2's, THPS1's
// and THPS3's levels, that load_stats joins to the original game's saves. Read only. THPS4's career is a file of its own (thps4_progress.hpp).
#pragma once

#include "hooks/kits/arcade_career.hpp"
#include "launcher/stats.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>

namespace opentony::stats {

// The goals and contest medals of each skater; none of a v1 file's shared progress, which is no skater's yet (as the game's PROGRESS). A goal the stats file saw got
// only with a cheat on is left out, as the trophies leave it (cheat_only_goals)
inline SavedCareer arcade_career_goals(const opentony::kitdll::arcade_career::Career& career, const std::vector<Visit>& visits) {
    namespace ac = opentony::kitdll::arcade_career;
    SavedCareer out;
    const CheatGoals cheated = cheat_only_goals(visits);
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
    if (std::ifstream in(saves / "arcade_career.tsv", std::ios::binary); in) {
        career.read(in);
    }
    return arcade_career_goals(career, visits);
}

}  // namespace opentony::stats
