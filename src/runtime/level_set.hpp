// The level sets (plans thps1.md): THPS2's own 13-row level table, or THPS1's nine career levels as rows 0..8 of it.
//
// THPS2's ALL.PKR holds the nine THPS1 career levels in its own format; retail plays three of them as rows 10..12 (Downhill Jam, Skate Park, Warehouse) and the engine
// treats "level >= 10, 13 excepted" as a first-game level in a dozen places (the gap list, the big-drop height, the rail nodes' trigger word, ...). The THPS1 set
// writes PARTYMOD's nine rows over rows 0..8 (with its gap list and sound banks: thps1_data.cpp) and makes those places answer "first-game level" for rows 0..8 too
// (thps1_row). Everything here is the game's own behaviour while host_options().level_set is 0.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "host_options.hpp"

namespace opentony::runtime::level_set {

constexpr int kThps2 = 0;
constexpr int kThps1 = 1;
constexpr int kThps1Levels = 9;   // Warehouse, School, Mall, Skate Park, Downtown, Downhill Jam, Burnside, Streets, Roswell (THPS1's career order)

// Guest memory the set's data lives in: a window of the 64-bit arena above the Kits' scratch window (committed by the host before the data is written)
//   +0x0000 the gap list (0x2c-byte entries, as ActiveGapDefinitionTable 0x0056dd58 points at; id 0xffff ends it)
//   +0x1d00 the eight sound bank names (16 bytes each) Audio_OpenLevelVab matches for banks 4..11
//   +0x1d80 the rows' strings (city, vab, TRG, pictures, goal names and units), NUL-terminated
constexpr std::uint32_t kWindow = 0x7ff10000;
constexpr std::uint32_t kWindowSize = 0x4000;
constexpr std::uint32_t kGapList = kWindow;
constexpr std::uint32_t kBankNames = kWindow + 0x1d00;
constexpr std::uint32_t kBankNameBytes = 16;
constexpr std::uint32_t kStrings = kWindow + 0x1d80;

// The game's data the set rewrites
constexpr std::uint32_t kLevelTable = 0x0053c1f8;   // 0x1ac bytes a row
constexpr std::uint32_t kRowBytes = 0x1ac;
constexpr std::uint32_t kOobMessages = 0x0052ef20;  // every retail row's +0x1a8
constexpr std::uint32_t kVabLookup = 0x0054ca50;    // 18 banks of 66 records of 52 bytes
constexpr std::uint32_t kBankBytes = 66 * 52;
constexpr int kThps1FirstBank = 4;                  // banks 4..11 (THPS2's hangar .. bullring) hold THPS1's eight in the set
constexpr int kThps1BankCount = 8;
constexpr std::uint32_t kCareerSaveName = 0x00532c34;   // "THPS2 CAREER- ": the THPS1 Career's save is "THPS1 CAREER- " (PARTYMOD)
constexpr std::uint32_t kReplaySaveName = 0x00532c24;   // "THPS2 REPLAY- "
constexpr std::uint32_t kBusModel = 0x00524e60;     // "c_bus", the traffic bus's PSX region (WorldKit::construct_traffic_object): "c_van" in the set (Streets has no bus)

// The set in play
[[nodiscard]] inline bool thps1() noexcept { return host_options().level_set == kThps1; }

// The engine's "first-game level" test: retail's `level >= 10 && level != 13`, and rows 0..8 in the THPS1 set
[[nodiscard]] inline bool thps1_row(std::int32_t level) noexcept {
    return (level >= 10 && level != 13) || (thps1() && level >= 0 && level < kThps1Levels);
}

// The row a level's per-level render data is read from (the model pushbacks, the face colours of rows 3 and 6, the material test of rows 6 and 10): the level
// itself, or in the THPS1 set the THPS2 row that plays the same files (Warehouse 12, Skate Park 11, Downhill Jam 10) and an empty row (14) for the others
[[nodiscard]] inline std::int32_t render_row(std::int32_t level) noexcept {
    if (!thps1() || level < 0 || level >= kThps1Levels) {
        return level;
    }
    switch (level) {
    case 0: return 12;
    case 3: return 11;
    case 5: return 10;
    default: return 14;
    }
}

// ---- THPS1's career rules (plans thps1.md T5; PARTYMOD's patchTHPS1Career), each the game's own rule outside the THPS1 set ----

// A level's goal count as the career reads it (Career_NumLevelGoals, the level select's percentage): THPS1's five goals count double, capped at 10, so five make
// 100% and the 100% goal is given at 10 (PARTYMOD's CountLevelGoalsWrapper and its `cmp eax, 10`)
[[nodiscard]] inline int career_goal_count(int got) noexcept {
    return thps1() ? (got * 2 > 10 ? 10 : got * 2) : got;
}
[[nodiscard]] inline int career_full_count() noexcept { return thps1() ? 10 : 9; }

// The checklists (the goals screen, the career loading screen): six rows in the set (five goals and 100%), ten in THPS2; no cash column in the set
[[nodiscard]] inline std::int32_t checklist_end_y() noexcept { return thps1() ? 0x9c : 0xdc; }
[[nodiscard]] inline bool checklist_cash() noexcept { return !thps1(); }

// A contest's percentage on the level select by medal: THPS1's 100/67/33 with no cleared bonus, THPS2's 90/60/30 + 10
[[nodiscard]] inline std::int32_t medal_percent(std::uint32_t bits) noexcept {
    const bool one = thps1();
    std::int32_t percent = 0;
    if ((bits & 0x400) != 0) {
        percent = one ? 100 : 90;
    } else if ((bits & 0x800) != 0) {
        percent = one ? 67 : 60;
    } else if ((bits & 0x1000) != 0) {
        percent = one ? 33 : 30;
    }
    if (!one && (bits & 0x8000) != 0) {
        percent += 10;
    }
    return percent;
}

// The game is cleared: THPS2 at 50 tapes, three golds and the three contests cleared; THPS1 at 36 tapes (six goal levels of six) and three golds
[[nodiscard]] inline int cleared_tapes() noexcept { return thps1() ? 36 : 0x32; }
[[nodiscard]] inline bool cleared_needs_contests_cleared() noexcept { return !thps1(); }

// The level select's park rows (stepped over unless open, no goals button): THPS2 8..12; in the set Roswell (row 8) is a career level, so 9..12
[[nodiscard]] inline std::int32_t first_park_row() noexcept { return thps1() ? 9 : 8; }

// The level select's movies (the information window plays a level's FMV on rows 0..9): none in the set
[[nodiscard]] inline bool level_movie(std::int32_t level) noexcept { return !thps1() && level <= 9 && level != 0xd; }

// The THPS1 Career's stats by tapes (PARTYMOD's updateSkaterStats): the record's cash total is the goal count there (every THPS1 goal pays 1); at 3, 7, 10, 15, 21
// and 24 the skater's ten stats step up a level of statLUT from the character's own levels, and a deck opens for each step (deck bit 0x02 is the first)
[[nodiscard]] inline int thps1_stat_step(std::uint32_t goals) noexcept {
    return goals >= 24 ? 6 : goals >= 21 ? 5 : goals >= 15 ? 4 : goals >= 10 ? 3 : goals >= 7 ? 2 : goals >= 3 ? 1 : 0;
}
[[nodiscard]] inline std::uint8_t thps1_stat(std::uint8_t own, int step) noexcept {
    static constexpr std::uint8_t kLut[10][7] = {
        {1, 2, 4, 5, 7, 8, 10}, {2, 3, 5, 6, 7, 9, 10}, {3, 4, 5, 6, 8, 9, 10}, {4, 5, 6, 7, 8, 9, 10}, {5, 6, 7, 7, 8, 9, 10},
        {6, 7, 8, 8, 9, 9, 10}, {7, 8, 8, 9, 9, 10, 10}, {8, 9, 9, 9, 10, 10, 10}, {9, 10, 10, 10, 10, 10, 10}, {10, 10, 10, 10, 10, 10, 10},
    };
    return kLut[own > 9 ? 9 : own][step < 0 ? 0 : step > 6 ? 6 : step];   // (PARTYMOD indexes by the level itself, 10 reading past the table: capped)
}
[[nodiscard]] inline std::uint32_t thps1_decks(std::uint32_t decks, int step) noexcept {
    decks |= 0x02;
    for (int i = 0; i < step; ++i) {
        decks |= 1u << (2 + i);
    }
    return decks;
}

// The guest address of bank `id`'s name for Audio_OpenLevelVab in the THPS1 set (ids 4..11), 0 for any other id
[[nodiscard]] inline std::uint32_t thps1_bank_name(int id) noexcept {
    return id >= kThps1FirstBank && id < kThps1FirstBank + kThps1BankCount ? kBankNames + static_cast<std::uint32_t>(id - kThps1FirstBank) * kBankNameBytes : 0;
}

// The data (thps1_data.cpp)
struct Thps1Goal {
    std::int32_t type;
    std::uint32_t score;
    const char* unit;
    std::uint32_t cash;
    const char* name;
    std::uint32_t hidden;
};
struct Thps1Row {
    const char* name;
    const char* city;
    const char* vab;
    std::uint32_t competition;
    const char* trg;
    std::uint32_t scores[6];   // gold, silver, bronze score; gold, silver, bronze cash
    const char* image;
    std::uint32_t str;
    std::uint32_t map[2];
    const char* goals_image;
    std::uint32_t cash_to_unlock;
    std::uint32_t medals_to_unlock;
    std::uint32_t crowd;
    std::uint32_t poly[2];
    std::uint32_t tips[2];
    std::uint32_t fmv;
    std::int32_t intro_pos[3];
    std::int16_t intro_angle[3];
    std::uint32_t gap_lower;
    std::uint32_t gap_upper;
    Thps1Goal goals[10];
};
struct Thps1Gap {
    std::uint32_t type;
    std::uint16_t id;
    std::uint16_t score;
    const char* name;   // at most 35 characters
};
struct Thps1Sound {
    std::int32_t index;
    float volume;
    std::uint32_t tuning;
    const char* name;   // at most 31 characters
    std::uint32_t loop;
    std::uint32_t last;
};
struct Thps1Bank {
    const char* name;
    const Thps1Sound* sounds;
    std::size_t count;
};
extern const Thps1Row kThps1Rows[kThps1Levels];
extern const Thps1Gap kThps1Gaps[];
extern const std::size_t kThps1GapCount;
extern const Thps1Bank kThps1Banks[kThps1BankCount];

// What the THPS1 set writes into guest memory: the rows 0..8, the gap list, the eight banks, their names, "c_van". The host keeps the game's own bytes of every
// write outside the window and puts them back to return to THPS2 (standalone_level_set.cpp).
struct Write {
    std::uint32_t address;
    std::vector<std::uint8_t> bytes;
};
[[nodiscard]] std::vector<Write> thps1_writes();

}  // namespace opentony::runtime::level_set
