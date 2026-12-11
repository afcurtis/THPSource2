// level_set.hpp: the THPS1 set's bytes (rows, gaps, banks) and the helpers, which answer retail's rule while the set is THPS2.
#include "level_set.hpp"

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
    // THPS2 (the default): retail's rule and the level itself everywhere
    expect(!thps1(), "the default set is THPS2");
    for (std::int32_t level = -1; level <= 14; ++level) {
        expect(thps1_row(level) == (level >= 10 && level != 13), "THPS2: thps1_row is retail's level >= 10 && level != 13");
        expect(render_row(level) == level, "THPS2: render_row is the level");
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
    const char* names[kThps1Levels] = {"Warehouse", "School", "Mall", "Skate Park", "Downtown", "Downhill Jam", "Burnside", "Streets", "Roswell"};
    const char* trgs[kThps1Levels] = {"SkWare_T", "SkSchl_T", "SkMall_T", "SkVans_T", "SkDown_T", "SkJam_T", "SkBurn_T", "SkSF_T", "SkRos_T"};
    for (int k = 0; k < kThps1Levels; ++k) {
        const std::uint32_t row = kLevelTable + static_cast<std::uint32_t>(k) * kRowBytes;
        expect(image.text(row) == names[k], "row name");
        expect(image.text(image.word_at(row + 0x4c)) == trgs[k], "row TRG name");
        expect((image.word_at(row + 0x48) != 0) == (k == 3 || k == 6 || k == 8), "the contests are Skate Park, Burnside, Roswell");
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
    // the career rules (T5)
    expect(career_goal_count(0) == 0 && career_goal_count(4) == 8 && career_goal_count(5) == 10 && career_goal_count(6) == 10 && career_full_count() == 10, "THPS1: goal count doubled");
    expect(checklist_end_y() == 0x9c && !checklist_cash() && cleared_tapes() == 36 && !cleared_needs_contests_cleared() && first_park_row() == 9, "THPS1: checklists, clear, parks");
    expect(medal_percent(0x400 | 0x8000) == 100 && medal_percent(0x800) == 67 && medal_percent(0x1000) == 33 && medal_percent(0) == 0, "THPS1: medal cuts");
    expect(!level_movie(0) && !level_movie(9), "THPS1: no level movies");
    host_options().level_set = kThps2;
    expect(career_goal_count(6) == 6 && career_goal_count(9) == 9 && career_full_count() == 9, "THPS2: goal count");
    expect(checklist_end_y() == 0xdc && checklist_cash() && cleared_tapes() == 0x32 && cleared_needs_contests_cleared() && first_park_row() == 8, "THPS2: checklists, clear, parks");
    expect(medal_percent(0x400 | 0x8000) == 100 && medal_percent(0x400) == 90 && medal_percent(0x800) == 60 && medal_percent(0x1000 | 0x8000) == 40, "THPS2: medal cuts");
    expect(level_movie(0) && level_movie(9) && !level_movie(10) && !level_movie(0xd), "THPS2: level movies");
    // stats by tapes (PARTYMOD's statLUT)
    expect(thps1_stat_step(0) == 0 && thps1_stat_step(3) == 1 && thps1_stat_step(9) == 2 && thps1_stat_step(10) == 3 && thps1_stat_step(36) == 6, "stat steps");
    expect(thps1_stat(0, 0) == 1 && thps1_stat(4, 2) == 7 && thps1_stat(9, 0) == 10 && thps1_stat(10, 0) == 10 && thps1_stat(0, 6) == 10, "statLUT");
    expect(thps1_decks(0, 0) == 0x02 && thps1_decks(0, 2) == 0x0e && thps1_decks(0x40, 6) == 0xfe, "decks by steps");

    if (g_failures == 0) {
        std::printf("level_set_test: ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
