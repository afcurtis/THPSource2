// The level sets (plans thps1.md): THPS2's own 13-row level table, or THPS1's nine career levels as rows 0..8 of it.
//
// THPS2's ALL.PKR holds the nine THPS1 career levels in its own format; retail plays three of them as rows 10..12 (Downhill Jam, Skate Park, Warehouse) and the engine
// treats "level >= 10, 13 excepted" as a first-game level in a dozen places (the gap list, the big-drop height, the rail nodes' trigger word, ...). The THPS1 set
// writes PARTYMOD's nine rows over rows 0..8 (with its gap list and sound banks: thps1_data.cpp) and makes those places answer "first-game level" for rows 0..8 too
// (thps1_row). Everything here is the game's own behaviour while host_options().level_set is 0.
//
// The THPS3 and THPS4 sets (plans THPS3+4.md) put the PSX discs' levels (THPS2-format files the player imported from their own disc into Data\Imported\THPS3|THPS4)
// in rows 0..8 (THPS3, nine) or 0..7 (THPS4, eight): a row naming the level's TRG and a THPS2 sound bank, its goals from goals.bin (THPS3goals.md G3) or none, the level's own gap list (L8) or an empty one. Their rail nodes have THPS2's
// layout, so thps1_row stays false for them; set_row is the test for "a row of a set other than THPS2's".
#pragma once

#include <cstddef>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "host_options.hpp"

namespace opentony::runtime::level_set {

constexpr int kThps2 = 0;
constexpr int kThps1 = 1;
constexpr int kThps3 = 2;
constexpr int kThps4 = 3;
constexpr int kThps1Levels = 9;   // Warehouse, School, Mall, Skate Park, Downtown, Downhill Jam, Burnside, Streets, Roswell (THPS1's career order)

// Guest memory the set's data lives in: a window of the 64-bit arena above the Kits' scratch window (committed by the host before the data is written)
//   +0x0000 the gap list (0x2c-byte entries, as ActiveGapDefinitionTable 0x0056dd58 points at; id 0xffff ends it)
//   +0x1d00 the eight sound bank names (16 bytes each) Audio_OpenLevelVab matches for banks 4..11
//   +0x1d80 the rows' strings (city, vab, TRG, pictures, goal names and units), NUL-terminated
//   +0x1000 the THPS3 or THPS4 set's count goals' counters, one word a goal row (plans THPS3goals.md G3b; zeroed by Career_CountThings at each level's load)
//   +0x1040 the THPS3 or THPS4 set's gap bits, three words a row as kGapBits (G3c: the game's own bits are THPS2's rows'; zeroed with each set)
//   +0x10b0 the THPS3 set's own item models and words (plans FixBatchDec22.md B3): the PSX region of "sk3items" while a level is loaded (GameLoad; 0xff none), +0x10c0 that
//           name (empty: an import without the file), +0x10d0 the stat points' messages, 32 bytes each
//   +0x4000 the THPS3 or THPS4 set's gap lists, one a level (imported_gap_lists)
constexpr std::uint32_t kWindow = 0x7ff10000;
constexpr std::uint32_t kWindowSize = 0x8000;
constexpr std::uint32_t kGapList = kWindow;
constexpr std::uint32_t kBankNames = kWindow + 0x1d00;
constexpr std::uint32_t kBankNameBytes = 16;
constexpr std::uint32_t kStrings = kWindow + 0x1d80;
constexpr std::uint32_t kSetCounts = kWindow + 0x1000;
constexpr std::uint32_t kSetGapBits = kWindow + 0x1040;
constexpr std::uint32_t kSetGapBitsBytes = 9 * 3 * 4;
constexpr std::uint32_t kSetItemsRegion = kWindow + 0x10b0;
constexpr std::uint32_t kSetItemsName = kWindow + 0x10c0;
constexpr std::uint32_t kSetItemTexts = kWindow + 0x10d0;
constexpr std::uint32_t kSetItemTextBytes = 32;
constexpr std::uint32_t kSetItemTextCount = 16;
constexpr std::uint32_t kSetGapLists = kWindow + 0x4000;
constexpr std::uint32_t kSetGapListsBytes = 0x4000;

// The game's data the set rewrites
constexpr std::uint32_t kLevelTable = 0x0053c1f8;   // 0x1ac bytes a row
constexpr std::uint32_t kRowBytes = 0x1ac;
constexpr std::uint32_t kOobMessages = 0x0052ef20;  // every retail row's +0x1a8
constexpr std::uint32_t kIconsClearedText = 0x0052e2e8;   // pointer to "Cash Icons Cleared" (Career::give_money)
constexpr std::uint32_t kVabLookup = 0x0054ca50;    // 18 banks of 66 records of 52 bytes
constexpr std::uint32_t kBankBytes = 66 * 52;
constexpr int kThps1FirstBank = 4;                  // banks 4..11 (THPS2's hangar .. bullring) hold THPS1's eight in the set
constexpr int kThps1BankCount = 8;
constexpr std::uint32_t kBusModel = 0x00524e60;     // "c_bus", the traffic bus's PSX region (WorldKit::construct_traffic_object): "c_van" in the set (Streets has no bus)

// The set in play
[[nodiscard]] inline bool thps1() noexcept { return host_options().level_set == kThps1; }
[[nodiscard]] inline bool imported_set(int set) noexcept { return set == kThps3 || set == kThps4; }
[[nodiscard]] inline bool imported() noexcept { return imported_set(host_options().level_set); }

// The rows a set fills from row 0: THPS1 and THPS3 nine, THPS4 eight, THPS2 none
[[nodiscard]] constexpr int set_levels(int set) noexcept {
    return set == kThps1 || set == kThps3 ? 9 : set == kThps4 ? 8 : 0;
}
// `level` is a row the set in play wrote (not THPS2's own level)
[[nodiscard]] inline bool set_row(std::int32_t level) noexcept {
    return level >= 0 && level < set_levels(host_options().level_set);
}
// `level` is a THPS3 or THPS4 level of the set in play
[[nodiscard]] inline bool imported_row(std::int32_t level) noexcept { return imported() && set_row(level); }

// A 0xb0 packet's selector word, on an imported row only: the polygon is of the sky models themselves (M3d_RenderBackground). Bit 31 alone also marks the scenery drawn
// with no fog (an object's flag 0x2000: Rio's palm trunks and balconies' haze, Tokyo's towers, Downhill's walls), which the atmosphere takes as the world, not the sky
constexpr std::uint32_t kPacketSkyModel = 0x08000000u;

// `level` is a THPS3 level of the set in play: its power-ups 0x18 (a deck) and 0x1a (a stat point) are no cash (plans FixBatchDec22.md B3)
[[nodiscard]] inline bool thps3_row(std::int32_t level) noexcept { return host_options().level_set == kThps3 && set_row(level); }
[[nodiscard]] inline bool thps4_row(std::int32_t level) noexcept { return host_options().level_set == kThps4 && set_row(level); }
// The colour level that the PC's gamma table (`shown(level)`, rising, 0..255) turns into `wanted`, or the first above it
template <typename Shown>
[[nodiscard]] std::uint32_t before_gamma(std::uint32_t wanted, Shown&& shown) {
    std::uint32_t level = 0;
    while (level < 255 && shown(level) < wanted) {
        ++level;
    }
    return level;
}
[[nodiscard]] constexpr bool thps3_item(std::uint32_t kind) noexcept { return kind == 0x18 || kind == 0x1a; }

// THPS4's Alcatraz (row 2) keeps the inside of its prison, reached only by teleports, as a separate block in the air over the bay, where the PSX's draw distance never
// showed it. An object there is not drawn while the camera is outside it (M3dKit::cull_objects_to_view); only the drawing changes. Object positions (a3alc_g.psx): the
// prison's 115 have z 20934 and up, everything else's z is 14873 at most. No other THPS4 level has such a block. z in whole units
constexpr int kAlcatrazRow = 2;
constexpr std::int32_t kAlcatrazPrisonZ = 18000;
[[nodiscard]] inline bool far_room_hidden(std::int32_t level, std::int32_t object_z, std::int32_t camera_z) noexcept {
    return host_options().level_set == kThps4 && level == kAlcatrazRow && object_z >= kAlcatrazPrisonZ && camera_z < kAlcatrazPrisonZ;
}

// THPS4's script opcodes THPS2 does not know (L1: 0x12c and 0x12e with no operand, 0x12d with one u16, in type-6 nodes): the operand bytes to step over in the THPS3
// and THPS4 sets, -1 for any other opcode or set (the dispatcher's and the skip walker's "Unknown command" assert)
[[nodiscard]] inline int imported_opcode_operands(std::uint32_t opcode) noexcept {
    if (!imported()) {
        return -1;
    }
    return opcode == 0x12c || opcode == 0x12e ? 0 : opcode == 0x12d ? 2 : -1;
}

// New York's subway (the tracks and the secret area past the gate): the level's node scripts open it on IfCareerFlag (trigger command 0xcc; SKNY_T.TRG
// checks flags 5 and 6, set by SetCareerFlag 0xcb, which runs only in the career, game mode 1). Retail read the skater's record in every mode, so free skate
// and single session opened them only after a career had earned them. Not retail (the person's ask, 2026-12-20): under Arcade only, outside game mode 1
// (Arcade's Career and Speed Run), every New York career flag reads as set, so they start open. Classic (not Arcade) stays retail's.
[[nodiscard]] inline bool subway_open_outside_career(std::uint32_t game_mode, std::uint32_t level, std::uint32_t /*flag*/) noexcept {
    constexpr std::uint32_t kNewYork = 3;
    return host_options().arcade && game_mode != 1 && level == kNewYork && host_options().level_set == kThps2;
}

// A polygon's reciprocal depth (near / z, larger is nearer) with the level's own drawing order in it, on an imported row. THPS3's and THPS4's levels lay road lines,
// kerb paint and posters in the very plane of the ground or wall under them (College's double lines: both at height -348, with corners of their own), and mark each face
// (0x6000 of its flags) with one of the offsets the level's script sets for the PlayStation's sort (trigger commands 0xa6 and 0xa9: THPS4 +300 for the ground, -30 for
// what lies on it; THPS3 +128 and +384). The PC game sorts by the depth buffer and drops the offsets (its developers wrote a table of its own levels' models instead,
// 0x005808ac), so two such faces took turns pixel by pixel. Only the order is kept, not the distance: a step of a few parts in ten thousand of the depth and of the
// buffer's own steps (kFaceOrderFloor: the corners' rounding to a part of a pixel, which does not shrink with the distance), too small to show through anything.
constexpr float kFaceOrderSlope = 1.0f / 4096.0f;
constexpr float kFaceOrderFloor = 1.0f / 2097152.0f;   // eight steps of a 24-bit depth
[[nodiscard]] inline float ordered_reciprocal(float reciprocal, float offset) noexcept {
    if (offset == 0.0f) {
        return reciprocal;
    }
    const float steps = std::copysign(std::log2(1.0f + std::fabs(offset) / 64.0f), offset);   // 30: 0.6, 128: 1.6, 300: 2.5, 384: 2.8, 1024: 4.1
    const float moved = reciprocal - steps * (reciprocal * kFaceOrderSlope + kFaceOrderFloor);
    return moved > 0.0f ? moved : reciprocal;
}

// Models that lie in the very plane of a wall or the ground with no offset of their own, so nothing above orders them, and that were seen to flicker on a real GPU
// (docs/THPS34_LEVELS.md "Faces in one plane"): the THPS4 San Francisco's lamp posts' shadows over the pavement (237 and 238 on 435) and the windows and door of a pier house
// (130 on 195; the next wall, 517, stands up to a unit and a half in front of the door). They go a step in front (kOnTopOffset), and the result is how many units nearer
// besides; -1: any other model. `model` is the number in the level's own world file.
constexpr float kOnTopOffset = -64.0f;   // one step of ordered_reciprocal
[[nodiscard]] inline float lies_on_top(std::int32_t row, std::uint32_t model) noexcept {
    constexpr std::int32_t kSanFrancisco = 1;
    if (host_options().level_set != kThps4 || row != kSanFrancisco) {
        return -1.0f;
    }
    return model == 130 ? 4.0f : model == 237 || model == 238 ? 0.0f : -1.0f;
}

// The engine's "first-game level" test: retail's `level >= 10 && level != 13`, and rows 0..8 in the THPS1 set
[[nodiscard]] inline bool thps1_row(std::int32_t level) noexcept {
    return (level >= 10 && level != 13) || (thps1() && level >= 0 && level < kThps1Levels);
}

// The row a level's per-level render data is read from (the model pushbacks, the face colours of rows 3 and 6, the material test of rows 6 and 10): the level
// itself, or in the THPS1 set the THPS2 row that plays the same files (Warehouse 12, Skate Park 11, Downhill Jam 10) and an empty row (14) for the others
// (a THPS3 or THPS4 row: 14 too)
[[nodiscard]] inline std::int32_t render_row(std::int32_t level) noexcept {
    if (imported_row(level)) {
        return 14;
    }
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

// The game's depth offsets by row and model number (0x005808ac, D3DMODEL_Startup) are for the PC game's level files. In THPS1's Dreamcast ones (dreamcastTHPS1.md D4) the same
// pieces have other numbers: the number whose offset the model gets, 0 (none has an offset on these rows) for a piece without. Matched by the pieces' checksums: Skate Park (row 11)
// and the Warehouse (12); Downhill Jam's row 10 has no offsets.
[[nodiscard]] inline std::uint32_t pushback_model(std::int32_t row, std::uint32_t model) noexcept {
    const unsigned level = row == 11 ? 3 : 0;   // of THPS1's nine
    if ((row != 11 && row != 12) || (host_options().dreamcast_levels >> level & 1u) == 0) {
        return model;
    }
    struct Moved {
        std::uint16_t dreamcast, pc;
    };
    constexpr Moved kPark[] = {{25, 26}, {26, 27}, {27, 28}, {36, 37}, {37, 38}, {38, 39}, {98, 154}, {117, 173}, {120, 176}, {121, 177}};
    constexpr Moved kWarehouse[] = {{93, 94}, {106, 113}, {140, 150}, {152, 162}};
    if (row == 11) {
        for (const Moved& m : kPark) {
            if (m.dreamcast == model) {
                return m.pc;
            }
        }
    } else {
        for (const Moved& m : kWarehouse) {
            if (m.dreamcast == model) {
                return m.pc;
            }
        }
    }
    return 0;
}

// The bowl of THPS1's Skate Park is there twice in the PC game's file: 25 pieces, and one coarse model (0xbd845644) drawn in their place while the skater is far from them, which
// command points swap (SetVisible: nodes 79 to 82 of SkVans_T.TRG, the same file on both). The Dreamcast disc has no coarse one, so its pieces are never hidden: a hole in the floor
// otherwise. `row` is render_row's, `first_link` the checksum of the first model
// the command names.
[[nodiscard]] inline bool keeps_bowl(std::int32_t row, std::uint32_t first_link) noexcept {
    return first_link == 0x024bc98bu && (host_options().dreamcast_levels >> 3 & 1u) != 0 && row == 11;
}

// The row the atmosphere (draw_kit.cpp: the hour's grade, its level table, the sky, the dust and beams) reads a level as: the level itself, or in the THPS1 set the
// THPS2 row that plays the same files (Warehouse 12: its sunbeams fade at night, Skate Park 11, Downhill Jam 10). The others keep their own row (the person's play
// 2026-12-20: THPS1 Warehouse at Night read as the Hangar, row 0, and kept its window beams)
// A THPS3 or THPS4 row has an id of its own (plans FixBatchDec22.md B4): 23 + row and 32 + row, the score file's numbers (src/launcher/scores.hpp)
constexpr int kAtmosphereThps3 = 23;
constexpr int kAtmosphereThps4 = 32;
[[nodiscard]] inline int atmosphere_row(int level) noexcept {
    if (imported_row(level)) {
        return (host_options().level_set == kThps3 ? kAtmosphereThps3 : kAtmosphereThps4) + level;
    }
    const std::int32_t row = render_row(level);
    return row == 14 && thps1() && level >= 0 && level < kThps1Levels ? level : row;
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

// The THPS3 and THPS4 sets' levels (level_set.cpp), in the discs' own level tables' order
struct ImportedLevel {
    const char* base;    // the files' base name: <base>.psx (THPS3) or <base>_g.psx (THPS4), <base>_l.psx, <base>_o.psx, <base>_t.trg
    const char* trg;     // the row's TRG name (<base>_T)
    const char* name;    // the row's name
    const char* vab;     // the THPS2 sound bank it plays with when the import has no sound of its own (Audio_OpenLevelVab's names)
    const char* ps1_bank;   // its own bank on the disc (<ps1_bank>.vab + .sfx; THPS4's levels all use "sub", THPS4's own)
};
// the set's levels (THPS3 nine, THPS4 eight; nullptr and 0 for another set)
[[nodiscard]] const ImportedLevel* imported_levels(int set, int* count) noexcept;
// the folder of Data\Imported the set's files are in ("THPS3", "THPS4"; "" for another set)
[[nodiscard]] const char* imported_folder(int set) noexcept;
// the files a level opens in one-player (lower case; the TRG names them): what the set needs of each level before it is taken
[[nodiscard]] std::vector<std::string> imported_files(int set, const ImportedLevel& level);
// THPS4's item models (plans THPS4career.md F2: the goal icons, the C-O-M-B-O letters, the tape; the medals), imported with its goals: the disc's name, and the
// name in Data\Imported\THPS4 the game opens it by (the medals' own: THPS2 has a skmedals.psx, which the game must go on finding)
struct ImportedItemFile {
    const char* disc;
    const char* file;
};
constexpr ImportedItemFile kThps4ItemFiles[] = {{"sk4items.psx", "sk4items.psx"}, {"skmedals.psx", "sk4medal.psx"}};
// THPS3's items.psx, for its stat points and decks: its model names are THPS2's cash bags' (0xcc4e141f, 0x694ed947). An import made before it has none
constexpr ImportedItemFile kThps3Items = {"items.psx", "sk3items.psx"};
// a file (a lower-case name, no folder) belongs to the set: a level's <base>.<ext> or <base>_<rest>, or one of its item models
[[nodiscard]] bool imported_file(int set, const std::string& name);
// (imported_writes, what the set writes, is declared after GoalLevel below)

// The levels' own sound (plans THPS3+4.md L6). A PSX bank is <name>.vab (VAG samples in programs of tones) and <name>.sfx, which the PSX exe reads for the
// sound ids (0x80054430 in THPS3's SLUS_014.19): 16-byte entries {u8 0xfe = looping, u8 program, u8 tone, u8 tuning (60: as sampled; PC's VABLookup
// field), u16 pitch word (4096 or 8192; PC has none), u16 volume (4096 = 1.0), u16 sound id, u16 0, u32 0}, ended by a -1 word. The launcher's import
// turns each tone a .sfx names into Data\Imported\<set>\sound\<ps1_sound_name>.wav and copies the .sfx beside the level files; the game writes the
// tables into VABLookup banks 4.. (THPS3 row k: bank 4 + k; THPS4: bank 4 for all) and the rows name those banks.
struct Ps1Sound {
    std::uint16_t id = 0;
    std::uint8_t program = 0;
    std::uint8_t tone = 0;
    std::uint8_t tuning = 60;
    bool loop = false;
    std::uint16_t volume = 4096;
};
constexpr int kSetFirstBank = 4;   // the VABLookup banks a set writes (THPS1: 4..11, THPS3: 4..12, THPS4: 4)
constexpr int kSetBankCount = 9;
constexpr std::uint32_t kSoundIds = 400;   // the bank table's ids (audio_game.hpp kBankTableCount); THPS3's own reach 480
// the entries of a .sfx (at most 66: a VABLookup bank's records); empty when the bytes are not one
[[nodiscard]] std::vector<Ps1Sound> parse_ps1_sfx(const std::vector<std::uint8_t>& bytes);
// the WAV of a bank's tone, without folder or extension ("ps1_foun_0_4"), and the folder of the set's import they are in
[[nodiscard]] std::string ps1_sound_name(const char* bank, int program, int tone);
constexpr const char* kSoundFolder = "sound";
// a game file's lower-case leaf is one of those WAVs
[[nodiscard]] bool ps1_sound_file(const std::string& leaf);
// the set's banks, in the order imported_sound_banks takes their .sfx (THPS3: its nine levels' own; THPS4: "sub")
[[nodiscard]] std::vector<std::string> imported_banks(int set);
// The bank records of the set (one Write a bank) from each imported_banks .sfx. An id at or past kSoundIds gets an alias below it that no THPS2 bank
// (`vab_lookup`: the 18 banks of THPS2's own VABLookup) and no .sfx of the set names; the records carry the alias and sound_alias answers it.
struct SoundBanks {
    std::vector<Write> writes;
    std::vector<std::pair<std::uint16_t, std::uint16_t>> aliases;   // (the level's id, the id the bank table holds it under)
};
[[nodiscard]] SoundBanks imported_sound_banks(int set, const std::vector<std::vector<std::uint8_t>>& sfx, const std::uint8_t* vab_lookup);
// The aliases in play (the host sets them with the set; none for THPS2 or THPS1, or an import without sound): the id the bank table holds `id` under, -1 none
void set_sound_aliases(const std::vector<std::pair<std::uint16_t, std::uint16_t>>& aliases);
[[nodiscard]] int sound_alias(std::uint32_t id) noexcept;
// The set's writes (THPS1's or an imported set's; none for THPS2)
[[nodiscard]] std::vector<Write> set_writes(int set);

// The levels' gaps (plans THPS3+4.md L8). Both discs keep THPS2's PSX gap record: 12 bytes {u32 kind, u16 id, u16 points, u32 name pointer}; a section
// header is kind 0x80, id 0xfffe, points 0 ("AIR GAPS"). THPS3's one table is in its exe, THPS4's per-level blocks in a CD.WAD overlay. The launcher's
// import writes the rows, headers included, in the disc's order (THPS4's empty slots dropped) to Data\Imported\<set>\gaps.bin: "OTGP", u32 row count,
// the rows with the name pointer an offset into the names that follow (NUL-terminated).
struct GapRow {
    std::uint32_t kind = 0;
    std::uint16_t id = 0;
    std::uint16_t points = 0;
    std::string name;
    [[nodiscard]] bool header() const { return id == 0xfffe; }
};
constexpr const char* kGapsFile = "gaps.bin";
[[nodiscard]] std::vector<std::uint8_t> write_imported_gaps(const std::vector<GapRow>& rows);
// empty when the bytes are not a gaps.bin
[[nodiscard]] std::vector<GapRow> parse_imported_gaps(const std::vector<std::uint8_t>& bytes);
// The set's level (index into imported_levels) whose TRG opens gap `id`, -1 none. THPS3 by the hundreds (LA 10xx, Canada 20xx, Suburbia 21xx, Skater
// Island 22xx, Airport 23xx, Rio 24xx, Foundry 25xx, Tokyo 26xx, Downhill 28xx); THPS4 by the base's digit d (a<d>...): ids d00..d99 and d000..d999
// (College's 1xx and 1xxx). gaps.bin keeps THPS4's rows category by category (every level's AIR block, then MANUAL, ...), so the lists go by id.
[[nodiscard]] int imported_gap_level(int set, std::uint16_t id) noexcept;
// The gap id range a THPS3 level's row reads its gaps by (+0xb0, +0xb4; Career's gap_active): its hundreds (Foundry 2500..2599). false for THPS4 (two
// ranges a level) and another set: the row keeps a range no gap is in.
[[nodiscard]] bool imported_gap_range(int set, int level, std::uint32_t* low, std::uint32_t* high) noexcept;
// The guest address of the gap bit word `word` (0..2) of `level`: kGapBits' for THPS2's and THPS1's rows, the window's for a THPS3 or THPS4 row
[[nodiscard]] inline std::uint32_t gap_bits(std::uint32_t game_bits, std::int32_t level, std::uint32_t word) noexcept {
    return (imported_row(level) ? kSetGapBits : game_bits) + static_cast<std::uint32_t>(level * 3 + static_cast<std::int32_t>(word)) * 4;
}
// THPS3's Foundry names a trick THPS2 lacks in its trick gap goal: the THPS2 trick that stands in for it, in the noun and the text (plans THPS3goals.md
// open question 4). The noun is matched in the combo's trick names (hud_panel.cpp, case-insensitively).
constexpr const char* kCannonball = "Cannonball";
constexpr const char* kCannonballStandIn = "Rocket Air";
// The THPS3 or THPS4 count goal a 0x42c0 N counts (plans THPS3goals.md G3b; THPS3 0x80066cc8): the goal index of the Nth type-4 row of `rows` (ten
// type words, 0x18 apart, from the row's +0xb8), -1 none
[[nodiscard]] inline int nth_count_goal(const std::int32_t types[10], std::uint32_t n) noexcept {   // (inline: the world layer's tests link no level_set.cpp)
    std::uint32_t seen = 0;
    for (int g = 0; g < 10; ++g) {
        if (types[g] == 4 && seen++ == n) {
            return g;
        }
    }
    return -1;
}
// Each level's gap list as ActiveGapDefinitionTable reads it (0x2c-byte entries: +0 kind, +4 id, +6 points, +8 name[36]; id 0xffff ends it), the
// section headers that have a gap of the level kept before it, laid out from kSetGapLists. `lists[k]` is row k's list (kGapList, the empty one, for a
// level with no gap or a list that would not fit).
struct ImportedGapLists {
    std::vector<Write> writes;
    std::vector<std::uint32_t> lists;
    std::size_t gaps = 0;
};
[[nodiscard]] ImportedGapLists imported_gap_lists(int set, const std::vector<GapRow>& rows);
// The lists in play (the host sets them with the set; none for THPS2 or THPS1): the gap list launch_game_level points the game at for an imported row
void set_imported_gap_lists(const std::vector<std::uint32_t>& lists);
[[nodiscard]] std::uint32_t imported_gap_list(std::int32_t level) noexcept;

// The levels' career goals (plans THPS3goals.md G2). THPS3's level table in its exe holds per level ten THPS2-shaped goal rows (+0x80, 0x18 each:
// type, count, noun pointer, cash, text pointer). The import writes the career levels (the rows whose world name is "aa<base>_T") to
// Data\Imported\<set>\goals.bin: "OTG2", u32 level count, per level u32 world, contest, goals to open, medals to open, the judges' three score thresholds
// and the three purse steps (THPS3 +0x18..+0x2c = PC +0x50..+0x64; plans ClassicCareer.md C3), then ten {u32 type, count, cash, noun, text}; world, noun and
// text are offsets into the strings that follow (NUL-terminated; 0xffffffff: none). "OTGL" (THPS3goals G2) is the same without the six words: read with them 0.
struct GoalRow {
    std::int32_t type = -1;      // THPS2's: 0 score, 1 SKATE, 2 goal gap, 4 count, 5 trick gap, 6 tape, 7 100%; THPS3's Downhill 8 (no THPS2 kind)
    std::uint32_t count = 0;     // the score, or how many
    std::uint32_t cash = 0;
    std::string noun;
    std::string text;
};
struct GoalLevel {
    std::string world;           // "aafoun_T"
    std::uint32_t contest = 0;
    std::uint32_t open_goals = 0;
    std::uint32_t open_medals = 0;
    std::uint32_t judges[3] = {0, 0, 0};   // a contest's score thresholds, as PC's row +0x50 +0x54 +0x58 (0: an import from before C3)
    std::uint32_t purses[3] = {0, 0, 0};   // its purse steps, as PC's +0x5c +0x60 +0x64 (gold, silver, bronze: a fresh gold pays all three)
    GoalRow goals[10];
};
constexpr const char* kGoalsFile = "goals.bin";
// a contest the judges can mark: its three thresholds read (Competition::judge_score divides by them)
[[nodiscard]] inline bool contest_judged(const GoalLevel& level) { return level.contest != 0 && level.judges[0] != 0 && level.judges[1] != 0 && level.judges[2] != 0; }
[[nodiscard]] std::vector<std::uint8_t> write_imported_goals(const std::vector<GoalLevel>& levels);
// empty when the bytes are not a goals.bin
[[nodiscard]] std::vector<GoalLevel> parse_imported_goals(const std::vector<std::uint8_t>& bytes);
// the goals.bin level of a set's row (by the row's TRG name, case-insensitively), nullptr when none names it
[[nodiscard]] const GoalLevel* imported_goal_level(int set, int row, const std::vector<GoalLevel>& goals);
// a goal's words as the game shows them: a trick gap's with Cannonball's stand-in (imported_writes)
[[nodiscard]] std::string imported_goal_text(const GoalRow& goal);

// What the THPS3 or THPS4 set writes: its rows from row 0, an empty gap list (its terminator) at kGapList, the strings, the set's counters and gap bits
// zeroed. With `own_sound` the rows name banks 4.. (imported_sound_banks), else each level's THPS2 bank. `goals` (goals.bin's levels, plans THPS3goals.md
// G3) gives a row its goal rows when one names the row's TRG (case-insensitively; a contest and a type outside THPS2's 0..7: none); a row with none, or
// no goals.bin, keeps no goals (type -1).
[[nodiscard]] std::vector<Write> imported_writes(int set, bool own_sound = false, const std::vector<GoalLevel>& goals = {}, bool own_items = false);

}  // namespace opentony::runtime::level_set
