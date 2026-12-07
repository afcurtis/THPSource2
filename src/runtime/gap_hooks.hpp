// The gap checklist's hook (docs/LAUNCHER.md, "Gaps in the game"): a host-side function pointer, null by default, that OptionsScreen::gaps_update (0x00484c10,
// options_gaps.cpp) asks in place of Career_AnyoneGotGap (0x00414b10) when it is set. Nothing in guest memory, nothing written to the career: the checklist shows
// the stats file's gaps (every save's, kept across saves) and the save's own bits are left as they are. Null (the hooked build, every gate, a standalone without
// OT_STATS_FILE): retail's call.
//
// The standalone sets it (hooks/kits/standalone_stats.cpp).
#pragma once

#include <cstdint>

namespace opentony::runtime::gaphooks {

struct Hooks {
    // the level the checklist shows (0x0056a898's numbering) and the entry's name as the table has it ("[KICKER GAP]"); true when it was landed
    bool (*gap_found)(std::int32_t level, const char* name) = nullptr;
};

inline Hooks& hooks() {
    static Hooks value;
    return value;
}

}  // namespace opentony::runtime::gaphooks
