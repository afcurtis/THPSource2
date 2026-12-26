// level_set.hpp: the THPS1 set's bytes (rows, gaps, banks) and the helpers, which answer retail's rule while the set is THPS2.
#include "level_set.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

using namespace opentony::runtime;
using namespace opentony::runtime::level_set;

namespace {

int g_failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

// the guest memory the writes make, byte by byte
struct Image {
    std::map<std::uint32_t, std::uint8_t> bytes;
    explicit Image(const std::vector<Write>& writes) {
        for (const Write& w : writes) {
            for (std::size_t k = 0; k < w.bytes.size(); ++k) {
                expect(bytes.find(w.address + static_cast<std::uint32_t>(k)) == bytes.end(), "two writes overlap");
                bytes[w.address + static_cast<std::uint32_t>(k)] = w.bytes[k];
            }
        }
    }
    std::uint8_t at(std::uint32_t a) const {
        const auto f = bytes.find(a);
        return f == bytes.end() ? 0xcc : f->second;
    }
    std::uint32_t word_at(std::uint32_t a) const { return at(a) | (at(a + 1) << 8) | (at(a + 2) << 16) | (static_cast<std::uint32_t>(at(a + 3)) << 24); }
    std::string text(std::uint32_t a) const {
        std::string s;
        for (std::uint8_t c; (c = at(a)) != 0 && c != 0xcc && s.size() < 64; ++a) {
            s.push_back(static_cast<char>(c));
        }
        return s;
    }
};

}  // namespace

int main() {
    // the level's order for faces in one plane: an offset further back is a smaller reciprocal, and the step stays far under one unit's worth of height
    // (at z the gap of 1 unit seen from 250 above is 1 / 250 of the reciprocal)
    for (float z : {200.0f, 2000.0f, 9000.0f}) {
        const float r = 10.0f / z;
        expect(ordered_reciprocal(r, 0.0f) == r, "no offset, no change");
        const float line = ordered_reciprocal(r, -30.0f);
        const float road = ordered_reciprocal(r, 300.0f);
        expect(line > r && r > road, "THPS4: a road line (-30) before a plain face before the road (+300)");
        expect(line - road > 16.0f / 16777216.0f, "at least 16 steps of a 24-bit depth between a line and its road");
        expect(line - road < r / 250.0f, "less than a unit of height between them");
        const float near_face = ordered_reciprocal(r, 128.0f);
        const float far_face = ordered_reciprocal(r, 384.0f);
        expect(near_face > far_face && near_face - far_face > 8.0f / 16777216.0f, "THPS3: 128 before 384");
    }
    expect(ordered_reciprocal(1.0e-7f, 1024.0f) > 0.0f, "never behind everything");
    // San Francisco's windows and lamp shadows, which the level gives no order: on top there, nowhere else
    {
        const int set = host_options().level_set;
        host_options().level_set = kThps4;
        expect(lies_on_top(1, 130) == 4.0f && lies_on_top(1, 237) == 0.0f && lies_on_top(1, 238) == 0.0f, "San Francisco: in front");
        expect(lies_on_top(1, 195) < 0.0f && lies_on_top(1, 435) < 0.0f && lies_on_top(0, 130) < 0.0f, "what they lie on, and College: as they were");
        host_options().level_set = kThps3;
        expect(lies_on_top(1, 130) < 0.0f, "THPS3's Los Angeles: as it was");
        host_options().level_set = set;
        expect(lies_on_top(1, 130) < 0.0f, "THPS2: as it was");
    }

    // the PC models' depth offsets for the same pieces of the Dreamcast disc's files, which have other numbers; one of the two levels alone too
    expect(pushback_model(12, 94) == 94 && pushback_model(11, 25) == 25, "the PC game's files: its own numbers");
    host_options().dreamcast_levels = 1;
    expect(pushback_model(12, 93) == 94 && pushback_model(12, 94) == 0 && pushback_model(11, 25) == 25 && pushback_model(10, 7) == 7, "the Dreamcast's Warehouse");
    host_options().dreamcast_levels = 1u << 3;
    expect(pushback_model(11, 25) == 26 && pushback_model(11, 121) == 177 && pushback_model(11, 177) == 0 && pushback_model(12, 94) == 94, "the Dreamcast's Skate Park");
    expect(keeps_bowl(11, 0x024bc98b) && !keeps_bowl(11, 0xbd845644) && !keeps_bowl(12, 0x024bc98b), "its bowl stays drawn");
    host_options().dreamcast_levels = 0;
    expect(!keeps_bowl(11, 0x024bc98b), "the PC game's bowl is swapped for its coarse model");

    // THPS2 (the default): retail's rule and the level itself everywhere
    expect(!thps1(), "the default set is THPS2");
    for (std::int32_t level = -1; level <= 14; ++level) {
        expect(thps1_row(level) == (level >= 10 && level != 13), "THPS2: thps1_row is retail's level >= 10 && level != 13");
        expect(render_row(level) == level, "THPS2: render_row is the level");
        expect(atmosphere_row(level) == level, "THPS2: atmosphere_row is the level");
    }

    const std::vector<Write> writes = thps1_writes();
    const Image image(writes);
    // every write is a row, the window, a bank, or the bus's name
    for (const Write& w : writes) {
        const std::uint32_t end = w.address + static_cast<std::uint32_t>(w.bytes.size());
        const bool row = w.address >= kLevelTable && end <= kLevelTable + kThps1Levels * kRowBytes;
        const bool window = w.address >= kWindow && end <= kWindow + kWindowSize;
        const bool bank = w.address >= kVabLookup + kThps1FirstBank * kBankBytes && end <= kVabLookup + (kThps1FirstBank + kThps1BankCount) * kBankBytes;
        const bool bus = w.address == kBusModel && w.bytes.size() == 6;
        expect(row || window || bank || bus, "a write outside the rows 0..8, the window, banks 4..11 and the bus name");
    }

    // the rows: Warehouse first (PARTYMOD's SLevel at the Value row stride), Roswell last, the three contests
    const char* names[kThps1Levels] = {"Warehouse", "School", "Mall", "Skatepark Chicago", "Downtown", "Downhill Jam", "Burnside", "Streets", "Roswell"};
    const char* trgs[kThps1Levels] = {"SkWare_T", "SkSchl_T", "SkMall_T", "SkVans_T", "SkDown_T", "SkJam_T", "SkBurn_T", "SkSF_T", "SkRos_T"};
    for (int k = 0; k < kThps1Levels; ++k) {
        const std::uint32_t row = kLevelTable + static_cast<std::uint32_t>(k) * kRowBytes;
        expect(image.text(row) == names[k], "row name");
        expect(image.text(image.word_at(row + 0x4c)) == trgs[k], "row TRG name");
        expect((image.word_at(row + 0x48) != 0) == (k == 3 || k == 6 || k == 8), "the contests are Skatepark Chicago, Burnside, Roswell");
        expect(image.word_at(row + 0xb0) == 0xa8c && image.word_at(row + 0xb4) == 0xaef, "the first-game gap range");
        expect(image.word_at(row + 0x1a8) == kOobMessages, "the out-of-bounds messages");
        const std::string vab = image.text(image.word_at(row + 0x44));
        bool named = false;
        for (int b = 0; b < kThps1BankCount; ++b) {
            named = named || image.text(thps1_bank_name(kThps1FirstBank + b)) == vab;
        }
        expect(named, "a row's vab names one of the eight banks");
    }
    // Warehouse's goals: High, Pro, S-K-A-T-E, the boxes (5), the tape, 100%, then none
    const std::uint32_t ware = kLevelTable;
    const std::int32_t types[10] = {0, 0, 1, 4, 6, 7, -1, -1, -1, -1};
    for (int g = 0; g < 10; ++g) {
        expect(static_cast<std::int32_t>(image.word_at(ware + 0xb8 + 0x18 * g)) == types[g], "Warehouse goal types");
    }
    expect(image.word_at(ware + 0xb8 + 0x18 * 3 + 4) == 5 && image.text(image.word_at(ware + 0xb8 + 0x18 * 3 + 8)) == "BOXES", "Warehouse's five boxes");
    expect(image.text(image.word_at(ware + 0xb8 + 0x18 * 0 + 16)) == "High Score - 5,000 Points", "Warehouse's High Score goal");

    // the gaps: PARTYMOD's 165 and the end (id 0xffff), 0x2c bytes each
    expect(kThps1GapCount == 166, "166 gap entries");
    expect(image.word_at(kGapList) == 0x13 && (image.word_at(kGapList + 4) & 0xffff) == 0 && (image.word_at(kGapList + 4) >> 16) == 250 &&
               image.text(kGapList + 8) == "[WIMPY GAP]",
           "the first gap");
    expect((image.word_at(kGapList + 165 * 0x2c + 4) & 0xffff) == 0xffff, "the list ends with id 0xffff");
    expect(kGapList + kThps1GapCount * 0x2c <= kBankNames, "the gap list stays below the bank names");

    // the banks: ware first, roswell last, 66 records of 52 bytes
    expect(image.text(thps1_bank_name(4)) == "ware" && image.text(thps1_bank_name(11)) == "roswell" && thps1_bank_name(3) == 0 && thps1_bank_name(12) == 0,
           "bank names 4..11");
    const std::uint32_t bank4 = kVabLookup + 4 * kBankBytes;
    expect(image.word_at(bank4) == 0 && image.text(bank4 + 12) == "rollconcrete2" && image.word_at(bank4 + 44) == 1, "bank 4's first sound");
    float volume = 0;
    const std::uint32_t bits = image.word_at(bank4 + 4);
    std::memcpy(&volume, &bits, 4);
    expect(volume > 0.19f && volume < 0.21f, "bank 4's first volume");
    expect(image.text(kBusModel) == "c_van", "the bus's model");

    // the THPS1 set
    host_options().level_set = kThps1;
    for (std::int32_t level = -1; level <= 14; ++level) {
        expect(thps1_row(level) == ((level >= 0 && level <= 8) || (level >= 10 && level != 13)), "THPS1: rows 0..8 and retail's");
    }
    expect(render_row(0) == 12 && render_row(3) == 11 && render_row(5) == 10 && render_row(6) == 14 && render_row(9) == 9 && render_row(12) == 12, "THPS1: render rows");
    expect(atmosphere_row(0) == 12 && atmosphere_row(3) == 11 && atmosphere_row(5) == 10 && atmosphere_row(6) == 6 && atmosphere_row(8) == 8 && atmosphere_row(12) == 12, "THPS1: atmosphere rows");
    expect(imported_opcode_operands(0x12d) == -1 && !imported_row(0) && set_row(8) && !set_row(9), "THPS1: no imported rows, rows 0..8 the set's");
    host_options().level_set = kThps2;
    expect(imported_opcode_operands(0x12c) == -1 && !set_row(0) && set_writes(kThps2).empty(), "THPS2: no set rows, no writes");

    // the THPS3 and THPS4 sets: their rows from row 0 (TRG <base>_T, a THPS2 bank, no goals, not a contest), the empty gap list, nothing else outside the window
    const char* thps2_banks[] = {"hangar", "school2", "mar", "ny", "venice", "ss", "philly", "bullring", "b1", "heaven", "sked", "ware", "comp", "JAM"};
    for (const int set : {kThps3, kThps4}) {
        const std::vector<Write> set_w = set_writes(set);
        const Image set_image(set_w);
        int count = 0;
        const ImportedLevel* levels = imported_levels(set, &count);
        expect(count == (set == kThps3 ? 9 : 8), "nine THPS3 levels, eight THPS4");
        for (const Write& w : set_w) {
            const std::uint32_t end = w.address + static_cast<std::uint32_t>(w.bytes.size());
            const bool row = w.address >= kLevelTable && end <= kLevelTable + static_cast<std::uint32_t>(count) * kRowBytes;
            const bool window = w.address >= kWindow && end <= kWindow + kWindowSize;
            const bool cleared = set == kThps3 && w.address == kIconsClearedText && w.bytes.size() == 4;   // "Stats and Deck Cleared"
            expect(row || window || cleared, "an imported set writes only its rows, the window and THPS3's one message");
        }
        for (int k = 0; k < count; ++k) {
            const std::uint32_t row = kLevelTable + static_cast<std::uint32_t>(k) * kRowBytes;
            expect(set_image.text(row) == levels[k].name, "imported row name");
            expect(set_image.text(set_image.word_at(row + 0x4c)) == std::string(levels[k].base) + "_T", "imported row TRG <base>_T");
            expect(set_image.word_at(row + 0x48) == 0, "imported rows are no contest");
            expect(set_image.word_at(row + 0x9c) == 0 && set_image.word_at(row + 0xa0) == 0 && set_image.word_at(row + 0xa4) == 0, "intro position 0");
            expect(set_image.word_at(row + 0x1a8) == kOobMessages, "imported row: the out-of-bounds messages");
            for (int g = 0; g < 10; ++g) {
                expect(set_image.word_at(row + 0xb8 + 0x18 * g) == 0xffffffffu, "imported rows have no goals");
            }
            const std::string vab = set_image.text(set_image.word_at(row + 0x44));
            bool known = false;
            for (const char* bank : thps2_banks) {
                known = known || vab == bank;
            }
            expect(known, "an imported row's vab is a THPS2 bank");
            const std::vector<std::string> files = imported_files(set, levels[k]);
            expect(files.size() == 4 && files[0] == std::string(levels[k].base) + (set == kThps3 ? ".psx" : "_g.psx") && files[3] == std::string(levels[k].base) + "_t.trg",
                   "a level's files");
            for (const std::string& f : files) {
                expect(imported_file(set, f), "a level's file is the set's");
            }
        }
        expect((set_image.word_at(kGapList + 4) & 0xffff) == 0xffff, "the empty gap list");
        expect(!imported_file(set, "skware_t.trg") && !imported_file(set, "foun.vab") && !imported_file(set, "a1col") && !imported_file(set, "aafounx.psx"),
               "THPS2's and other files are not the set's");
        host_options().level_set = set;
        expect(imported() && imported_row(0) && imported_row(count - 1) && !imported_row(count) && !thps1_row(0) && thps1_row(10), "imported rows keep THPS2's rail layout");
        expect(render_row(0) == 14 && render_row(count - 1) == 14 && render_row(9) == 9 && atmosphere_row(9) == 9, "imported: render and atmosphere rows");
        for (int row = 0; row < count; ++row) {
            expect(atmosphere_row(row) == (set == kThps3 ? 23 : 32) + row, "imported: an atmosphere id of its own");
        }
        expect(imported_opcode_operands(0x12c) == 0 && imported_opcode_operands(0x12d) == 2 && imported_opcode_operands(0x12e) == 0 && imported_opcode_operands(0x12f) == -1 &&
                   imported_opcode_operands(0x95) == -1,
               "THPS4's opcodes");
        expect(!subway_open_outside_career(0, 3, 5), "no subway rule on an imported row 3");
        host_options().level_set = kThps2;
    }
    expect(imported_file(kThps4, "sk4items.psx") && imported_file(kThps4, "sk4medal.psx") && !imported_file(kThps4, "skmedals.psx") && !imported_file(kThps3, "sk4items.psx"),
           "THPS4's item models are its set's, under names THPS2 does not use");
    expect(imported_file(kThps3, "sk3items.psx") && !imported_file(kThps3, "items.psx") && !imported_file(kThps4, "sk3items.psx"), "THPS3's items under a name of their own");
    expect(imported_file(kThps3, "aafoun_l.psx") && !imported_file(kThps4, "aafoun_l.psx") && imported_file(kThps4, "a9xxx_g.psx"), "each set's own files");

    // L8: the levels' gap lists, by id range, headers kept only before a level's gaps (a synthetic table in THPS4's category order)
    expect(imported_gap_level(kThps3, 2501) == 0 && imported_gap_level(kThps3, 1075) == 1 && imported_gap_level(kThps3, 2840) == 8 && imported_gap_level(kThps3, 2700) == -1,
           "THPS3 gap levels");
    expect(imported_gap_level(kThps4, 104) == 0 && imported_gap_level(kThps4, 1501) == 0 && imported_gap_level(kThps4, 2324) == 1 && imported_gap_level(kThps4, 9311) == 7 &&
               imported_gap_level(kThps4, 4100) == -1 && imported_gap_level(kThps4, 65534) == -1,
           "THPS4 gap levels");
    {
        const std::vector<GapRow> rows = {{0x80, 0xfffe, 0, "AIR GAPS"},      {0x117, 1104, 250, "[OVER THE TRENCH]"}, {0x80, 0xfffe, 0, "AIR GAPS"},
                                          {0x17, 2101, 100, "[SF AIR]"},      {0x80, 0xfffe, 0, "GRIND GAPS"},         {0x31, 1301, 50, std::string(40, 'x')},
                                          {0x80, 0xfffe, 0, "LIP GAPS"}};
        const ImportedGapLists gaps = imported_gap_lists(kThps4, rows);
        expect(gaps.gaps == 3 && gaps.lists.size() == 8 && gaps.writes.size() == 1 && gaps.writes[0].address == kSetGapLists, "THPS4: two lists written");
        const std::vector<std::uint8_t>& b = gaps.writes[0].bytes;
        const auto id = [&](std::size_t e) { return static_cast<unsigned>(b[e * 0x2c + 4] | b[e * 0x2c + 5] << 8); };
        const auto name = [&](std::size_t e) { return std::string(reinterpret_cast<const char*>(b.data() + e * 0x2c + 8)); };
        // College: AIR GAPS, 1104, GRIND GAPS, 1301 (cut to 35), end; San Francisco: AIR GAPS, 2101, end
        expect(b.size() == 8 * 0x2c && gaps.lists[0] == kSetGapLists && gaps.lists[1] == kSetGapLists + 5 * 0x2c, "the lists' places");
        expect(id(0) == 0xfffe && name(0) == "AIR GAPS" && id(1) == 1104 && b[1 * 0x2c + 6] == 250 && b[1 * 0x2c] == 0x17 && b[1 * 0x2c + 1] == 1, "College's air gap");
        expect(name(2) == "GRIND GAPS" && id(3) == 1301 && name(3) == std::string(35, 'x') && id(4) == 0xffff, "College's grind gap, the end");
        expect(id(5) == 0xfffe && id(6) == 2101 && id(7) == 0xffff, "San Francisco's list");
        expect(gaps.lists[2] == kGapList && gaps.lists[7] == kGapList, "a level without gaps keeps the empty list");
        set_imported_gap_lists(gaps.lists);
        expect(imported_gap_list(1) == gaps.lists[1] && imported_gap_list(8) == kGapList && imported_gap_list(-1) == kGapList, "the lists in play");
        set_imported_gap_lists({});
        expect(imported_gap_lists(kThps3, {}).writes.empty(), "no gaps.bin: no list");
    }

    // G3: goals.bin's levels give the THPS3 rows their goals, matched by world name whatever its case; Cannonball's stand-in; a contest and Downhill's
    // type 8 none; the gap ranges by hundreds; the counters and gap bits zeroed in the window
    {
        std::vector<GoalLevel> goals(3);
        goals[0].world = "AAFOUN_T";
        goals[0].goals[0] = {0, 10000, 100, "", "High Score - 10,000"};
        goals[0].goals[4] = {4, 5, 150, "VALVES", "Valves Unjammed"};
        goals[0].goals[6] = {5, 1, 150, "Cannonball", "Cannonball over the Halfpipe"};
        goals[0].goals[9] = {7, 0, 200, "", "100% Goals, Stats, and Decks"};
        goals[1].world = "aario_T";
        goals[1].contest = 1;
        goals[1].goals[0] = {0, 10000, 1000, "", "High Score - 10,000"};
        goals[2].world = "aadnhl_T";
        goals[2].goals[0] = {8, 1000, 1000, "", ""};
        expect(imported_goal_level(kThps3, 0, goals) == &goals[0] && imported_goal_level(kThps3, 1, goals) == nullptr && imported_goal_level(kThps3, 9, goals) == nullptr,
               "a row's goals.bin level");
        const std::vector<Write> w = imported_writes(kThps3, false, goals);
        const Image image(w);
        const auto goal = [&](int row, int g, int field) { return image.word_at(kLevelTable + static_cast<std::uint32_t>(row) * kRowBytes + 0xb8 + 0x18 * g + 4 * field); };
        expect(goal(0, 0, 0) == 0 && goal(0, 0, 1) == 10000 && goal(0, 0, 3) == 100 && image.text(goal(0, 0, 4)) == "High Score - 10,000", "Foundry's High score");
        expect(goal(0, 4, 0) == 4 && goal(0, 4, 1) == 5 && image.text(goal(0, 4, 2)) == "VALVES", "Foundry's valves");
        expect(goal(0, 6, 0) == 5 && image.text(goal(0, 6, 2)) == "Rocket Air" && image.text(goal(0, 6, 4)) == "Rocket Air over the Halfpipe", "Cannonball's stand-in");
        expect(goal(0, 9, 0) == 7 && goal(0, 1, 0) == 0xffffffffu, "Foundry's 100%, an empty row none");
        expect(goal(2, 0, 0) == 0xffffffffu && goal(8, 0, 0) == 0xffffffffu && goal(1, 0, 0) == 0xffffffffu, "Rio (a contest), Downhill (type 8) and LA (no level) have none");
        // the stat points and the deck (FixBatchDec22 B3): the models' name only when the import has them, no region yet, the words for the last one
        const Image items(imported_writes(kThps3, false, goals, true));
        expect(image.word_at(kSetItemsRegion) == 0xff && image.text(kSetItemsName).empty() && items.word_at(kSetItemsRegion) == 0xff && items.text(kSetItemsName) == "sk3items" &&
                   image.text(image.word_at(kIconsClearedText)) == "Stats and Deck Cleared",
               "THPS3's items");
        expect(kSetGapBits + kSetGapBitsBytes <= kSetItemsRegion && kSetItemTexts + kSetItemTextCount * kSetItemTextBytes <= kBankNames, "the items' part of the window");
        const std::vector<Write> thps4 = imported_writes(kThps4, true, goals, true);
        expect(std::none_of(thps4.begin(), thps4.end(), [](const Write& x) { return x.address == kSetItemsRegion || x.address == kIconsClearedText; }), "THPS4 writes none of it");
        const std::uint32_t foundry = kLevelTable, la = kLevelTable + kRowBytes;
        expect(image.word_at(foundry + 0xb0) == 2500 && image.word_at(foundry + 0xb4) == 2599 && image.word_at(la + 0xb0) == 1000 && image.word_at(la + 0xb4) == 1099,
               "THPS3 gap ranges");
        std::uint32_t low = 0, high = 0;
        expect(!imported_gap_range(kThps4, 0, &low, &high) && !imported_gap_range(kThps3, 9, &low, &high), "no range for THPS4 or past the set");
        expect(image.word_at(kSetCounts) == 0 && image.word_at(kSetCounts + 0x24) == 0 && image.word_at(kSetGapBits + kSetGapBitsBytes - 4) == 0, "counters and gap bits zeroed");
        expect(image.at(kSetGapBits + kSetGapBitsBytes) == 0xcc && kSetGapBits + kSetGapBitsBytes <= kBankNames, "the gap bits end inside their part");
        expect(Image(imported_writes(kThps4, true, goals)).word_at(kLevelTable + 0xb8) == 0xffffffffu, "THPS4 rows take no THPS3 goals");
        const std::int32_t types[10] = {0, 0, 0, 1, 4, 4, 5, 4, 6, 7};
        expect(nth_count_goal(types, 0) == 4 && nth_count_goal(types, 1) == 5 && nth_count_goal(types, 2) == 7 && nth_count_goal(types, 3) == -1, "the Nth count goal");
        host_options().level_set = kThps4;
        expect(!thps3_row(0), "a THPS4 row is no THPS3 row");
        expect(far_room_hidden(2, 20934, 14873) && !far_room_hidden(2, 14873, 3000) && !far_room_hidden(2, 20934, 21000) && !far_room_hidden(2, 14873, 21000) &&
                   !far_room_hidden(1, 20934, 3000),
               "Alcatraz's prison is hidden from the island only");
        expect(thps4_row(6) && !thps4_row(9), "THPS4's rows");
        const auto doubled = [](std::uint32_t level) { return level < 128 ? level * 2 : 255u; };
        expect(before_gamma(0x78, doubled) == 0x3c && before_gamma(0, doubled) == 0 && before_gamma(255, doubled) == 128 && before_gamma(0x79, doubled) == 0x3d, "the level the gamma makes the wanted one of");
        host_options().level_set = kThps3;
        expect(!thps4_row(6), "a THPS3 row is no THPS4 row");
        expect(!far_room_hidden(2, 20934, 3000), "THPS3's row 2 has no such room");
        expect(thps3_row(0) && !thps3_row(9) && thps3_item(0x18) && thps3_item(0x1a) && !thps3_item(0x19) && !thps3_item(0x10), "THPS3's items on its rows only");
        expect(gap_bits(0x0056a23c, 2, 1) == kSetGapBits + 7 * 4 && gap_bits(0x0056a23c, 9, 0) == 0x0056a23c + 27 * 4, "the set's gap bits for its rows only");
        host_options().level_set = kThps2;
        expect(gap_bits(0x0056a23c, 2, 1) == 0x0056a23c + 7 * 4, "THPS2's gap bits");
    }

    if (g_failures == 0) {
        std::printf("level_set_test: ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
