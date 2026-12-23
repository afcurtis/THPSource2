// THPS4's career goals (plans THPS4career.md F2): the PSX disc's goal tables as the launcher's import reads them and writes them to
// Data\Imported\THPS4\goals4.bin, and as the game reads them back. No engine calls; nothing of the disc's own text or numbers is in this source.
//
// On the disc (SLUS_014.85): the goal tables are in a CD.WAD overlay (HED hash 0x9eb19417, base 0: pointers are offsets into it), 28 rows of 0x2c bytes a level;
// the level table and the score, combo, HORSE, judge, bail and item tables are in the exe (loaded at 0x80010000 from file +0x800).
//
// goals4.bin, little-endian: "OTG4", u32 kVersion, u32 levels (8), u32 rows a level (28); score[7][8], combo[7][3], horse[7][5], judges[7][3], bail[7][2] and
// the free roam's text; then a level: name, world, price, group, gap low, gap high, items; then every level's rows, twelve words each: type,
// argument, noun, noun count (the disc's one word split in two), always, HUD text, name, stat point, briefing, seconds, skater, prerequisites. A text is an offset into the
// NUL-terminated strings that follow, 0xffffffff none.
#pragma once

#include <cstddef>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace opentony::runtime::thps4 {

constexpr std::size_t kLevels = 8;         // the disc's page order = level_set.hpp's THPS4 rows 0..7; the last, Little Big World, has only kEmpty rows
constexpr std::size_t kRows = 28;
constexpr std::size_t kDifficulties = 7;   // a level's difficulty: 0 for the first opened, then one more for each
constexpr std::uint32_t kVersion = 1;
constexpr const char* kFile = "goals4.bin";

enum GoalType : std::int32_t {
    kScore = 0,        // argument < 8: Goals::score[difficulty][argument]; else thousands
    kSkate = 1,
    kGap = 2,          // gap id
    kCollect = 3,      // the model's checksum
    kCount = 4,        // how many
    kTrickGap = 5,     // gap id, with the noun in a trick's name
    kTape = 6,
    kComplete = 7,     // 100%
    kEmpty = 8,
    kCombo = 9,        // C-O-M-B-O
    kGapSet = 10,      // gap ids argument .. argument + noun_count - 1
    kComboScore = 11,  // Goals::combo[difficulty][argument]
    kHorse = 12,       // Goals::horse[difficulty]
    kLipExtensions = 13,
    kGrindExtensions = 14,
    kContest = 15,     // Goals::judges[difficulty]
    kGoalTypes = 16,
};

// A name without the marks the game and the disc put about specials and gaps: { } [ ] ~
std::string unmarked(std::string text);

struct Goal {
    std::int32_t type = kEmpty;
    std::int32_t argument = 0;
    std::string noun;                 // (empty on type 10, whose word is noun_count)
    std::uint32_t noun_count = 0;
    std::uint32_t always = 0;         // +0xc: 1 on every row of the disc
    std::string hud;                  // lines split by '\n'; "%d" the target; [ ] { } ~ colours; ^^|A^^| button glyphs, as on the disc
    std::string name;                 // the list's
    std::uint32_t stat_point = 0;     // 1: a stat point as well as the goal point
    std::string briefing;
    std::uint32_t seconds = 0;
    std::int32_t skater = -1;         // -1 any, -2 any once a pro goal is got, else the skater's number on the disc
    std::uint32_t needs = 0;          // a bit a row: all must be got
    [[nodiscard]] std::vector<std::string> nouns() const;   // '|' between several that will do; the disc's braces out ("900 {HARDFLIP LATE")
    // not in the file: apply_stand_ins and apply_reach set them
    bool touches = false;                   // types 13 and 14 count lip tricks and grinds, not extensions
    bool crossed = false;                   // its gap counts as the trigger that opens it is crossed in the air, with no second one to close it
    struct Move {                           // a gap's trigger put elsewhere in the level: where it is on the disc this game's skaters do not get
        int gap = 0;                        // argument + gap
        int trigger = -1;                   // of the gap's triggers, in node order; -1 all
        std::int32_t by[3] = {0, 0, 0};     // units, y down; across, only inside its cell of the level's blockmap (the collision query looks nowhere else)
    };
    std::vector<Move> moves;
    std::uint32_t kind_off = 0;             // conditions of its gap (thps4_hooks.hpp's kGap bits) taken off
};
struct Level {
    std::string name;
    std::string world;                // "a1col_T"
    std::uint32_t price = 0;          // goal points
    std::uint32_t group = 0;          // +0x2c (its meaning is a guess: a display group)
    std::uint32_t gap_low = 0;
    std::uint32_t gap_high = 0;
    std::uint32_t items = 0;          // decks, music and stat points that 100% needs (0 on Little Big World)
    Goal goals[kRows];
};
struct Goals {
    std::uint32_t score[kDifficulties][8] = {};    // thousands
    std::uint32_t combo[kDifficulties][3] = {};    // thousands
    std::uint32_t horse[kDifficulties][5] = {};    // thousands
    std::uint32_t judges[kDifficulties][3] = {};   // points: gold, silver, bronze (the disc's bytes x 5000)
    std::uint32_t bail[kDifficulties][2] = {};     // a judge takes bails x (first + a random number below the second), at most 300 (exe 0x800818c0)
    std::string free_roam;                         // the text a level opens with
    std::vector<Level> levels;                     // kLevels, or empty: no goals
    bool disc_tricks = false;                      // (not in the file) the goals ask for the disc's own tricks; else the stand-ins are in

    [[nodiscard]] bool empty() const noexcept { return levels.empty(); }
};

// The disc's tables. Every pointer, type, count and threshold is checked; empty with `why` when the bytes are no
// known release's (USA, Europe, France, Germany). French and German texts lose their accents (ps1_text.hpp).
[[nodiscard]] Goals read_disc(const std::vector<std::uint8_t>& overlay, const std::vector<std::uint8_t>& exe, std::string& why);
[[nodiscard]] std::vector<std::uint8_t> write_goals(const Goals& goals);
// empty when the bytes are not a whole goals4.bin of kVersion
[[nodiscard]] Goals parse_goals(const std::vector<std::uint8_t>& bytes);

// The goals that ask for tricks or heights this game does not have (reverts, pivots, extensions, spine transfers ...) put as the nearest thing it has, with their
// texts (thps4_standins.cpp; plans THPS4career.md F4b). For the game and whatever lists the goals; goals4.bin itself stays the disc's.
void apply_stand_ins(Goals& goals);
// The disc's own goals (plans PSXAssets.md A10), for a game that has its tricks: only what lies out of reach here made easier (a line nearer, more time), the trick
// and the count the disc's
void apply_reach(Goals& goals);
// The tricks the disc's goals need that THPS2 has not, by the merged list's names (trick_list.hpp): with one of them missing (an import from before the tricks, a
// damaged file) the stand-ins are played
inline constexpr std::array<const char*, 7> kDiscTricks{"fingerflip", "cannonball", "kickflip backflip", "anti casper", "coffin grind", "air casper", "handstand nosegrind"};
// The one or the other
inline void settle(Goals& goals, bool disc_tricks) {
    goals.disc_tricks = disc_tricks && !goals.empty();
    if (disc_tricks) {
        apply_reach(goals);
    } else {
        apply_stand_ins(goals);
    }
}

// A level's power-ups (TRG type-5 nodes: u16 5, u16 kind, u16 link count, the links, to a word boundary, i32 position[3], u16, u16, u16 last), in node order.
// `last`: a goal icon's (icon_kind) row; 0xffff on an item of no goal.
struct Powerup {
    std::uint16_t node = 0;
    std::uint16_t kind = 0;
    std::int32_t position[3] = {0, 0, 0};
    std::uint16_t last = 0xffff;
    std::vector<std::uint16_t> links;
};
[[nodiscard]] constexpr bool icon_kind(std::uint32_t kind) noexcept { return kind == 0x11 || (kind >= 0x15 && kind <= 0x17); }
// empty for bytes that are no TRG; a node cut off by the file's end is left out
[[nodiscard]] std::vector<Powerup> trg_powerups(const std::vector<std::uint8_t>& trg);
// The model checksums of the triggers (type-6 nodes) whose script opens gap `id` (command 0xc9)
[[nodiscard]] std::vector<std::uint32_t> trg_gap_triggers(const std::vector<std::uint8_t>& trg, std::uint32_t id);

}  // namespace opentony::runtime::thps4
