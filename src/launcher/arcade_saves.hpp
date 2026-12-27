// Arcade Mode's CAREER file (Saves\arcade_career.tsv, hooks/kits/arcade_career.hpp) as the launcher's Progress takes it: a SavedCareer of its own, for THPS2's, THPS1's
// and THPS3's levels, that load_stats joins to the original game's saves. The game never joins the two (docs/ARCADE_MODE.md, "Two careers"). Nothing here writes but a spare copy put back (spare_copy.hpp). THPS4's career is a file of its own (thps4_progress.hpp).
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
