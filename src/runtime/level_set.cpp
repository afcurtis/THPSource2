// The THPS1 level set's writes (level_set.hpp): PARTYMOD's rows, gaps and sound banks laid out as the game reads them.
#include "level_set.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

namespace opentony::runtime::level_set {
namespace {

void put32(std::vector<std::uint8_t>& out, std::size_t at, std::uint32_t value) {
    for (int k = 0; k < 4; ++k) {
        out[at + k] = static_cast<std::uint8_t>(value >> (8 * k));
    }
}
void put16(std::vector<std::uint8_t>& out, std::size_t at, std::uint16_t value) {
    out[at] = static_cast<std::uint8_t>(value);
    out[at + 1] = static_cast<std::uint8_t>(value >> 8);
}
void put_text(std::vector<std::uint8_t>& out, std::size_t at, const char* text, std::size_t room) {
    const std::size_t n = std::strlen(text);
    if (n >= room) {
        throw std::length_error(std::string("level_set: text too long: ") + text);
    }
    std::memcpy(out.data() + at, text, n);
}

// The strings of the rows, each once, from kStrings on
class Pool {
public:
    std::uint32_t put(const char* text) {
        if (text == nullptr) {
            return 0;
        }
        const auto found = seen_.find(text);
        if (found != seen_.end()) {
            return found->second;
        }
        const std::uint32_t at = kStrings + static_cast<std::uint32_t>(bytes_.size());
        bytes_.insert(bytes_.end(), text, text + std::strlen(text) + 1);
        if (kStrings + bytes_.size() > kWindow + kWindowSize) {
            throw std::length_error("level_set: the string pool overflows the window");
        }
        seen_.emplace(text, at);
        return at;
    }
    [[nodiscard]] const std::vector<std::uint8_t>& bytes() const noexcept { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
    std::map<std::string, std::uint32_t> seen_;
};

std::vector<std::uint8_t> pack_row(const Thps1Row& row, Pool& pool) {
    std::vector<std::uint8_t> out(kRowBytes, 0);
    put_text(out, 0, row.name, 0x40);
    put32(out, 0x40, pool.put(row.city));
    put32(out, 0x44, pool.put(row.vab));
    put32(out, 0x48, row.competition);
    put32(out, 0x4c, pool.put(row.trg));
    for (int k = 0; k < 6; ++k) {
        put32(out, 0x50 + 4 * k, row.scores[k]);
    }
    put32(out, 0x68, pool.put(row.image));
    put32(out, 0x6c, row.str);
    put32(out, 0x70, row.map[0]);
    put32(out, 0x74, row.map[1]);
    put32(out, 0x78, pool.put(row.goals_image));
    put32(out, 0x7c, row.cash_to_unlock);
    put32(out, 0x80, row.medals_to_unlock);
    put32(out, 0x84, row.crowd);
    put32(out, 0x88, row.poly[0]);
    put32(out, 0x8c, row.poly[1]);
    put32(out, 0x90, row.tips[0]);
    put32(out, 0x94, row.tips[1]);
    put32(out, 0x98, row.fmv);
    for (int k = 0; k < 3; ++k) {
        put32(out, 0x9c + 4 * k, static_cast<std::uint32_t>(row.intro_pos[k]));
        put16(out, 0xa8 + 2 * k, static_cast<std::uint16_t>(row.intro_angle[k]));
    }
    put32(out, 0xb0, row.gap_lower);
    put32(out, 0xb4, row.gap_upper);
    for (int g = 0; g < 10; ++g) {
        const Thps1Goal& goal = row.goals[g];
        const std::size_t at = 0xb8 + 0x18 * static_cast<std::size_t>(g);
        put32(out, at, static_cast<std::uint32_t>(goal.type));
        put32(out, at + 4, goal.score);
        put32(out, at + 8, pool.put(goal.unit));
        put32(out, at + 12, goal.cash);
        put32(out, at + 16, pool.put(goal.name));
        put32(out, at + 20, goal.hidden);
    }
    put32(out, 0x1a8, kOobMessages);   // PARTYMOD leaves it 0; every retail row points at the one message list
    return out;
}

// THPS3's levels (the PSX exe's level table: aa<name>_T, the row's +8 its bank) and THPS4's (a<n><name>_T; no a4; every row's bank is "sub"), each with a
// THPS2 bank of a like place for an import without the discs' sound
constexpr ImportedLevel kThps3Levels[] = {
    {"aafoun", "aafoun_T", "Foundry", "hangar", "foun"},     {"aala", "aala_T", "Los Angeles", "ny", "la"},       {"aario", "aario_T", "Rio", "ss", "rio"},
    {"aaburb", "aaburb_T", "Suburbia", "venice", "sub"},     {"aaair", "aaair_T", "Airport", "hangar", "ap"},     {"aaskil", "aaskil_T", "Skater Island", "ss", "skil"},
    {"aacana", "aacana_T", "Canada", "philly", "can"},       {"aajap", "aajap_T", "Tokyo", "bullring", "jap"},    {"aadnhl", "aadnhl_T", "Downhill", "JAM", "down"},
};
constexpr ImportedLevel kThps4Levels[] = {
    {"a1col", "a1col_T", "College", "school2", "sub"},       {"a2sfp", "a2sfp_T", "San Francisco", "venice", "sub"},   {"a3alc", "a3alc_T", "Alcatraz", "philly", "sub"},
    {"a5und", "a5und_T", "The Sewers", "hangar", "sub"},     {"a6shp", "a6shp_T", "Shipyard", "ware", "sub"},          {"a7kon", "a7kon_T", "Kona", "ss", "sub"},
    {"a8lon", "a8lon_T", "London", "ny", "sub"},             {"a9xxx", "a9xxx_T", "Little Big World", "hangar", "sub"},
};
// THPS2's names of banks 4..12 (Audio_OpenLevelVab's), which the rows name when the set's own banks are written over them
constexpr const char* kThps2BankNames[kSetBankCount] = {"hangar", "school2", "mar", "ny", "venice", "ss", "philly", "bullring", "b1"};

// the bank a row plays with its own sound: THPS3 one a level, THPS4 one for all
int own_bank(int set, int row) { return kSetFirstBank + (set == kThps3 ? row : 0); }

std::vector<std::pair<std::uint16_t, std::uint16_t>> g_aliases;
static_assert(sizeof kThps3Levels / sizeof kThps3Levels[0] == set_levels(kThps3));
static_assert(sizeof kThps4Levels / sizeof kThps4Levels[0] == set_levels(kThps4));

// A THPS3 or THPS4 row: THPS1's rows' pictures and map words, intro position 0 (the TRG's restart), no goals (type -1), not a contest
Thps1Row imported_row_data(int set, const ImportedLevel& level, const char* vab) {
    Thps1Row row{};
    row.name = level.name;
    row.city = set == kThps3 ? "THPS3" : "THPS4";
    row.vab = vab;
    row.trg = level.trg;
    row.image = "s2rend14.bmp";
    row.map[0] = 0x1b;
    row.map[1] = 0xffffffffu;
    row.goals_image = "s2levl11.bmp";
    row.gap_lower = 0xa8c;
    row.gap_upper = 0xaef;
    for (Thps1Goal& goal : row.goals) {
        goal = {-1, 0, "", 0, "", 0};
    }
    return row;
}

bool same_name(const std::string& a, const char* b) {
    const std::size_t n = std::strlen(b);
    if (a.size() != n) {
        return false;
    }
    for (std::size_t k = 0; k < n; ++k) {
        if (std::tolower(static_cast<unsigned char>(a[k])) != std::tolower(static_cast<unsigned char>(b[k]))) {
            return false;
        }
    }
    return true;
}

// Cannonball (no THPS2 trick) put as its stand-in, in the case it is written in ("Cannonball", "CANNONBALL")
std::string stand_in(std::string text) {
    const std::size_t n = std::strlen(kCannonball);
    for (std::size_t at = 0; at + n <= text.size(); ++at) {
        if (same_name(text.substr(at, n), kCannonball)) {
            std::string with = kCannonballStandIn;
            if (text.compare(at, n, "CANNONBALL") == 0) {
                for (char& c : with) {
                    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                }
            }
            text.replace(at, n, with);
            at += with.size() - 1;
        }
    }
    return text;
}

}  // namespace

bool imported_gap_range(int set, int level, std::uint32_t* low, std::uint32_t* high) noexcept {
    int count = 0;
    static_cast<void>(imported_levels(set, &count));
    if (set != kThps3 || level < 0 || level >= count) {
        return false;
    }
    for (std::uint16_t hundreds = 0; hundreds < 100; ++hundreds) {
        if (imported_gap_level(set, static_cast<std::uint16_t>(hundreds * 100)) == level) {
            *low = hundreds * 100u;
            *high = hundreds * 100u + 99u;
            return true;
        }
    }
    return false;
}

const ImportedLevel* imported_levels(int set, int* count) noexcept {
    *count = set_levels(set);
    return set == kThps3 ? kThps3Levels : set == kThps4 ? kThps4Levels : (*count = 0, nullptr);
}

const char* imported_folder(int set) noexcept { return set == kThps3 ? "THPS3" : set == kThps4 ? "THPS4" : ""; }

std::vector<std::string> imported_files(int set, const ImportedLevel& level) {
    const std::string base = level.base;
    return {base + (set == kThps4 ? "_g.psx" : ".psx"), base + "_l.psx", base + "_o.psx", base + "_t.trg"};
}

bool imported_file(int set, const std::string& name) {
    int count = 0;
    const ImportedLevel* levels = imported_levels(set, &count);
    for (int k = 0; k < count; ++k) {
        const std::size_t n = std::strlen(levels[k].base);
        if (name.size() > n && name.compare(0, n, levels[k].base) == 0 && (name[n] == '.' || name[n] == '_')) {
            return true;
        }
    }
    return set == kThps4 && std::any_of(std::begin(kThps4ItemFiles), std::end(kThps4ItemFiles), [&](const ImportedItemFile& f) { return name == f.file; });
}

const GoalLevel* imported_goal_level(int set, int row, const std::vector<GoalLevel>& goals) {
    int count = 0;
    const ImportedLevel* levels = imported_levels(set, &count);
    if (row >= 0 && row < count) {
        for (const GoalLevel& level : goals) {
            if (same_name(level.world, levels[row].trg)) {
                return &level;
            }
        }
    }
    return nullptr;
}

std::vector<int> trg_cash_pickups(const std::vector<std::uint8_t>& bytes) {
    std::vector<int> out;
    const auto word = [&](std::size_t at) {
        return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
               static_cast<std::uint32_t>(bytes[at + 3]) << 24;
    };
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "_TRG", 4) != 0 || word(8) > (bytes.size() - 12) / 4) {
        return out;
    }
    for (std::uint32_t k = 0; k < word(8); ++k) {
        const std::size_t node = word(12 + 4 * static_cast<std::size_t>(k));   // u16 type (5: a power-up), then its kind
        if (node > bytes.size() - 3 || bytes[node] != 5 || bytes[node + 1] != 0) {
            continue;
        }
        const int kind = bytes[node + 2];
        if (kind >= 24 && kind <= 26) {
            out.push_back(kind == 24 ? 250 : kind == 25 ? 50 : 100);
        }
    }
    return out;
}

std::vector<Write> imported_writes(int set, bool own_sound, const std::vector<GoalLevel>& goals) {
    std::vector<Write> writes;
    Pool pool;
    int count = 0;
    const ImportedLevel* levels = imported_levels(set, &count);
    for (int k = 0; k < count; ++k) {
        const char* vab = own_sound ? kThps2BankNames[own_bank(set, k) - kSetFirstBank] : levels[k].vab;
        Thps1Row row = imported_row_data(set, levels[k], vab);
        std::uint32_t low = 0, high = 0;
        if (imported_gap_range(set, k, &low, &high)) {
            row.gap_lower = low;
            row.gap_upper = high;
        }
        // the level's goals (G3): goals.bin's level of the same world name, its strings with Cannonball's stand-in (kept alive until packed)
        const GoalLevel* named = imported_goal_level(set, k, goals);
        GoalLevel own = named != nullptr ? *named : GoalLevel{};
        if (contest_judged(own)) {
            // a contest (ClassicCareer.md C3): its byte, the judges' thresholds and the purse steps, as THPS2's contest rows have them; the crowd word set
            row.competition = 1;
            for (int k = 0; k < 3; ++k) {
                row.scores[k] = own.judges[k];
                row.scores[3 + k] = own.purses[k];
            }
            row.crowd = 1;
        } else if (own.contest == 0) {
            for (int g = 0; g < 10; ++g) {
                GoalRow& goal = own.goals[g];
                if (goal.type < 0 || goal.type > 7) {
                    continue;
                }
                if (goal.type == 5) {
                    goal.noun = stand_in(goal.noun);
                    goal.text = stand_in(goal.text);
                }
                row.goals[g] = {goal.type, goal.count, goal.noun.c_str(), goal.cash, goal.text.c_str(), 0};
            }
        }
        writes.push_back({kLevelTable + static_cast<std::uint32_t>(k) * kRowBytes, pack_row(row, pool)});
    }
    writes.push_back({kSetCounts, std::vector<std::uint8_t>(0x28, 0)});
    writes.push_back({kSetGapBits, std::vector<std::uint8_t>(kSetGapBitsBytes, 0)});
    // the gap list: its terminator alone (id 0xffff at +4): a gap the level's scripts name is in no list, and the skater's gap code passes over it
    std::vector<std::uint8_t> gaps(0x2c, 0);
    put32(gaps, 0, 0);
    put16(gaps, 4, 0xffff);
    writes.push_back({kGapList, std::move(gaps)});
    writes.push_back({kStrings, pool.bytes()});
    return writes;
}

std::vector<Ps1Sound> parse_ps1_sfx(const std::vector<std::uint8_t>& bytes) {
    std::vector<Ps1Sound> out;
    const auto u16 = [&](std::size_t at) { return static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8); };
    std::size_t at = 0;
    for (; at + 4 <= bytes.size(); at += 16) {
        if (u16(at) == 0xffff && u16(at + 2) == 0xffff) {
            return out;
        }
        if (at + 16 > bytes.size() || out.size() == 66 || (bytes[at] != 0 && bytes[at] != 0xfe) || bytes[at + 2] > 15) {
            return {};
        }
        Ps1Sound sound;
        sound.loop = bytes[at] == 0xfe;
        sound.program = bytes[at + 1];
        sound.tone = bytes[at + 2];
        sound.tuning = bytes[at + 3];
        sound.volume = u16(at + 6);
        sound.id = u16(at + 8);
        out.push_back(sound);
    }
    return {};   // no end word
}

std::string ps1_sound_name(const char* bank, int program, int tone) {
    return "ps1_" + std::string(bank) + "_" + std::to_string(program) + "_" + std::to_string(tone);
}

bool ps1_sound_file(const std::string& leaf) {
    return leaf.size() > 8 && leaf.compare(0, 4, "ps1_") == 0 && leaf.compare(leaf.size() - 4, 4, ".wav") == 0;
}

std::vector<std::string> imported_banks(int set) {
    std::vector<std::string> banks;
    int count = 0;
    const ImportedLevel* levels = imported_levels(set, &count);
    for (int k = 0; k < count; ++k) {
        if (own_bank(set, k) - kSetFirstBank == static_cast<int>(banks.size())) {
            banks.emplace_back(levels[k].ps1_bank);
        }
    }
    return banks;
}

SoundBanks imported_sound_banks(int set, const std::vector<std::vector<std::uint8_t>>& sfx, const std::uint8_t* vab_lookup) {
    SoundBanks result;
    const std::vector<std::string> banks = imported_banks(set);
    if (sfx.size() != banks.size()) {
        return result;
    }
    std::vector<std::vector<Ps1Sound>> tables;
    std::vector<bool> taken(kSoundIds, false);
    taken[0] = true;
    for (const std::vector<std::uint8_t>& bytes : sfx) {
        tables.push_back(parse_ps1_sfx(bytes));
        for (const Ps1Sound& sound : tables.back()) {
            if (sound.id < kSoundIds) {
                taken[sound.id] = true;
            }
        }
    }
    for (int b = 0; vab_lookup != nullptr && b < 18; ++b) {
        for (std::uint32_t k = 0; k < 66; ++k) {
            const std::uint8_t* record = vab_lookup + b * kBankBytes + k * 52;
            const std::int32_t id = static_cast<std::int32_t>(record[0] | record[1] << 8 | record[2] << 16 | static_cast<std::uint32_t>(record[3]) << 24);
            if (id == -1) {
                break;
            }
            if (id >= 0 && static_cast<std::uint32_t>(id) < kSoundIds) {
                taken[static_cast<std::size_t>(id)] = true;
            }
        }
    }
    std::map<std::uint16_t, std::uint16_t> alias;
    std::uint32_t next = kSoundIds;   // the free ids from the top: THPS2's reach 0x18b, so 396..399 go first
    for (std::size_t b = 0; b < banks.size(); ++b) {
        std::vector<std::uint8_t> out(kBankBytes, 0);
        std::size_t k = 0;
        for (const Ps1Sound& sound : tables[b]) {
            std::uint32_t id = sound.id;
            if (id >= kSoundIds) {
                auto found = alias.find(sound.id);
                if (found == alias.end()) {
                    while (next > 0 && taken[next - 1]) {
                        --next;
                    }
                    if (next == 0) {
                        continue;   // no id left (not met: THPS3 has under 90 such ids, some 170 are free)
                    }
                    taken[--next] = true;
                    found = alias.emplace(sound.id, static_cast<std::uint16_t>(next)).first;
                }
                id = found->second;
            }
            const std::size_t at = k++ * 52;
            put32(out, at, id);
            const float volume = static_cast<float>(sound.volume) / 4096.0f;
            std::uint32_t bits = 0;
            std::memcpy(&bits, &volume, 4);
            put32(out, at + 4, bits);
            put32(out, at + 8, sound.tuning);
            put_text(out, at + 12, ps1_sound_name(banks[b].c_str(), sound.program, sound.tone).c_str(), 32);
            put32(out, at + 44, sound.loop ? 1 : 0);
            put32(out, at + 48, 0xffffffffu);
        }
        if (k < 66) {
            put32(out, k * 52, 0xffffffffu);   // the list's end (the load stops at an index of -1)
        }
        result.writes.push_back({kVabLookup + static_cast<std::uint32_t>(kSetFirstBank + static_cast<int>(b)) * kBankBytes, std::move(out)});
    }
    result.aliases.assign(alias.begin(), alias.end());
    return result;
}

void set_sound_aliases(const std::vector<std::pair<std::uint16_t, std::uint16_t>>& aliases) { g_aliases = aliases; }

int sound_alias(std::uint32_t id) noexcept {
    for (const auto& [from, to] : g_aliases) {
        if (from == id) {
            return to;
        }
    }
    return -1;
}

std::vector<Write> set_writes(int set) {
    return set == kThps1 ? thps1_writes() : imported_set(set) ? imported_writes(set) : std::vector<Write>{};
}

std::vector<Write> thps1_writes() {
    std::vector<Write> writes;
    Pool pool;
    for (int k = 0; k < kThps1Levels; ++k) {
        writes.push_back({kLevelTable + static_cast<std::uint32_t>(k) * kRowBytes, pack_row(kThps1Rows[k], pool)});
    }
    // the gap list: +0 type, +4 id, +6 score, +8 name[36]
    std::vector<std::uint8_t> gaps(kThps1GapCount * 0x2c, 0);
    for (std::size_t k = 0; k < kThps1GapCount; ++k) {
        const Thps1Gap& gap = kThps1Gaps[k];
        put32(gaps, k * 0x2c, gap.type);
        put16(gaps, k * 0x2c + 4, gap.id);
        put16(gaps, k * 0x2c + 6, gap.score);
        put_text(gaps, k * 0x2c + 8, gap.name, 36);
    }
    if (gaps.size() > kBankNames - kGapList) {
        throw std::length_error("level_set: the gap list overflows its part of the window");
    }
    writes.push_back({kGapList, std::move(gaps)});
    // the banks: +0 index, +4 volume (float), +8 tuning, +12 name[32], +44 loop, +48 the last word; records past a bank's list are zero, as PARTYMOD's C leaves them
    std::vector<std::uint8_t> names(kThps1BankCount * kBankNameBytes, 0);
    for (int b = 0; b < kThps1BankCount; ++b) {
        const Thps1Bank& bank = kThps1Banks[b];
        std::vector<std::uint8_t> out(kBankBytes, 0);
        for (std::size_t k = 0; k < bank.count && k < 66; ++k) {
            const Thps1Sound& sound = bank.sounds[k];
            const std::size_t at = k * 52;
            put32(out, at, static_cast<std::uint32_t>(sound.index));
            std::uint32_t volume = 0;
            std::memcpy(&volume, &sound.volume, 4);
            put32(out, at + 4, volume);
            put32(out, at + 8, sound.tuning);
            put_text(out, at + 12, sound.name, 32);
            put32(out, at + 44, sound.loop);
            put32(out, at + 48, sound.last);
        }
        writes.push_back({kVabLookup + static_cast<std::uint32_t>(kThps1FirstBank + b) * kBankBytes, std::move(out)});
        put_text(names, static_cast<std::size_t>(b) * kBankNameBytes, bank.name, kBankNameBytes);
    }
    writes.push_back({kBankNames, std::move(names)});
    writes.push_back({kBusModel, {'c', '_', 'v', 'a', 'n', 0}});
    writes.push_back({kStrings, pool.bytes()});
    return writes;
}

std::vector<std::uint8_t> write_imported_gaps(const std::vector<GapRow>& rows) {
    std::vector<std::uint8_t> out{'O', 'T', 'G', 'P'};
    const auto u32 = [&](std::uint32_t v) {
        for (int k = 0; k < 4; ++k) {
            out.push_back(static_cast<std::uint8_t>(v >> (8 * k)));
        }
    };
    u32(static_cast<std::uint32_t>(rows.size()));
    std::string names;
    for (const GapRow& row : rows) {
        u32(row.kind);
        u32(static_cast<std::uint32_t>(row.id) | static_cast<std::uint32_t>(row.points) << 16);
        u32(static_cast<std::uint32_t>(names.size()));
        names += row.name;
        names += '\0';
    }
    out.insert(out.end(), names.begin(), names.end());
    return out;
}

std::vector<GapRow> parse_imported_gaps(const std::vector<std::uint8_t>& bytes) {
    const auto u32 = [&](std::size_t at) {
        return static_cast<std::uint32_t>(bytes[at] | bytes[at + 1] << 8 | bytes[at + 2] << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24);
    };
    if (bytes.size() < 8 || bytes[0] != 'O' || bytes[1] != 'T' || bytes[2] != 'G' || bytes[3] != 'P') {
        return {};
    }
    const std::size_t count = u32(4);
    if (count > 4096 || 8 + count * 12 > bytes.size()) {
        return {};
    }
    const std::size_t names = 8 + count * 12;
    std::vector<GapRow> rows(count);
    for (std::size_t k = 0; k < count; ++k) {
        const std::size_t at = 8 + k * 12;
        rows[k].kind = u32(at);
        rows[k].id = static_cast<std::uint16_t>(u32(at + 4));
        rows[k].points = static_cast<std::uint16_t>(u32(at + 4) >> 16);
        const std::size_t name = names + u32(at + 8);
        std::size_t end = name;
        while (end < bytes.size() && bytes[end] != 0) {
            ++end;
        }
        if (name >= bytes.size() || end == bytes.size()) {
            return {};
        }
        rows[k].name.assign(bytes.begin() + static_cast<std::ptrdiff_t>(name), bytes.begin() + static_cast<std::ptrdiff_t>(end));
    }
    return rows;
}

int imported_gap_level(int set, std::uint16_t id) noexcept {
    int count = 0;
    const ImportedLevel* levels = imported_levels(set, &count);
    if (set == kThps3) {
        static constexpr struct {
            const char* base;
            int hundreds;
        } kThps3Gaps[] = {{"aala", 10}, {"aacana", 20}, {"aaburb", 21}, {"aaskil", 22}, {"aaair", 23}, {"aario", 24}, {"aafoun", 25}, {"aajap", 26}, {"aadnhl", 28}};
        for (const auto& range : kThps3Gaps) {
            if (id / 100 == range.hundreds) {
                for (int k = 0; k < count; ++k) {
                    if (std::strcmp(levels[k].base, range.base) == 0) {
                        return k;
                    }
                }
            }
        }
        return -1;
    }
    if (set == kThps4 && id < 10000) {
        const int digit = id >= 1000 ? id / 1000 : id / 100;
        for (int k = 0; k < count; ++k) {
            if (levels[k].base[1] - '0' == digit) {
                return k;
            }
        }
    }
    return -1;
}

ImportedGapLists imported_gap_lists(int set, const std::vector<GapRow>& rows) {
    ImportedGapLists out;
    int count = 0;
    static_cast<void>(imported_levels(set, &count));
    out.lists.assign(static_cast<std::size_t>(count), kGapList);
    std::vector<std::uint8_t> bytes;
    for (int level = 0; level < count; ++level) {
        std::vector<std::uint8_t> list;
        std::size_t gaps = 0;
        const GapRow* header = nullptr;
        const GapRow* written = nullptr;
        const auto entry = [&](const GapRow& row) {
            const std::size_t at = list.size();
            list.resize(at + 0x2c, 0);
            put32(list, at, row.kind);
            put16(list, at + 4, row.id);
            put16(list, at + 6, row.points);
            put_text(list, at + 8, row.name.substr(0, 35).c_str(), 36);   // a longer name cut to the entry's 35
        };
        for (const GapRow& row : rows) {
            if (row.header()) {
                header = &row;
            } else if (imported_gap_level(set, row.id) == level) {
                if (header != nullptr && header != written) {
                    entry(*header);
                    written = header;
                }
                entry(row);
                ++gaps;
            }
        }
        if (gaps == 0 || bytes.size() + list.size() + 0x2c > kSetGapListsBytes) {
            continue;
        }
        list.resize(list.size() + 0x2c, 0);
        put16(list, list.size() - 0x2c + 4, 0xffff);
        out.lists[static_cast<std::size_t>(level)] = kSetGapLists + static_cast<std::uint32_t>(bytes.size());
        bytes.insert(bytes.end(), list.begin(), list.end());
        out.gaps += gaps;
    }
    if (!bytes.empty()) {
        out.writes.push_back({kSetGapLists, std::move(bytes)});
    }
    return out;
}

namespace {
std::vector<std::uint32_t> g_gap_lists;
}

void set_imported_gap_lists(const std::vector<std::uint32_t>& lists) { g_gap_lists = lists; }

std::uint32_t imported_gap_list(std::int32_t level) noexcept {
    return level >= 0 && static_cast<std::size_t>(level) < g_gap_lists.size() ? g_gap_lists[static_cast<std::size_t>(level)] : kGapList;
}

std::vector<std::uint8_t> write_imported_goals(const std::vector<GoalLevel>& levels) {
    std::vector<std::uint8_t> out{'O', 'T', 'G', '2'};
    const auto u32 = [&](std::uint32_t v) {
        for (int k = 0; k < 4; ++k) {
            out.push_back(static_cast<std::uint8_t>(v >> (8 * k)));
        }
    };
    std::string strings;
    const auto str = [&](const std::string& t) {
        const auto at = static_cast<std::uint32_t>(strings.size());
        strings += t;
        strings += '\0';
        return at;
    };
    u32(static_cast<std::uint32_t>(levels.size()));
    for (const GoalLevel& level : levels) {
        u32(str(level.world));
        u32(level.contest);
        u32(level.open_goals);
        u32(level.open_medals);
        for (const std::uint32_t v : level.judges) {
            u32(v);
        }
        for (const std::uint32_t v : level.purses) {
            u32(v);
        }
        for (const GoalRow& goal : level.goals) {
            u32(static_cast<std::uint32_t>(goal.type));
            u32(goal.count);
            u32(goal.cash);
            u32(goal.noun.empty() ? 0xffffffffu : str(goal.noun));
            u32(goal.text.empty() ? 0xffffffffu : str(goal.text));
        }
    }
    out.insert(out.end(), strings.begin(), strings.end());
    return out;
}

std::vector<GoalLevel> parse_imported_goals(const std::vector<std::uint8_t>& bytes) {
    const auto u32 = [&](std::size_t at) {
        return static_cast<std::uint32_t>(bytes[at] | bytes[at + 1] << 8 | bytes[at + 2] << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24);
    };
    if (bytes.size() < 8 || bytes[0] != 'O' || bytes[1] != 'T' || bytes[2] != 'G' || (bytes[3] != 'L' && bytes[3] != '2')) {
        return {};
    }
    const bool contests = bytes[3] == '2';   // (OTGL, THPS3goals G2: no judges or purses)
    const std::size_t kLevelBytes = 16 + (contests ? 24 : 0) + 10 * 20;
    const std::size_t count = u32(4);
    if (count > 64 || 8 + count * kLevelBytes > bytes.size()) {
        return {};
    }
    const std::size_t strings = 8 + count * kLevelBytes;
    bool ok = true;
    const auto str = [&](std::uint32_t offset) {
        if (offset == 0xffffffffu) {
            return std::string();
        }
        const std::size_t at = strings + offset;
        std::size_t end = at;
        while (end < bytes.size() && bytes[end] != 0) {
            ++end;
        }
        if (at >= bytes.size() || end == bytes.size()) {
            ok = false;
            return std::string();
        }
        return std::string(bytes.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin() + static_cast<std::ptrdiff_t>(end));
    };
    std::vector<GoalLevel> levels(count);
    for (std::size_t k = 0; k < count; ++k) {
        std::size_t at = 8 + k * kLevelBytes;
        GoalLevel& level = levels[k];
        level.world = str(u32(at));
        level.contest = u32(at + 4);
        level.open_goals = u32(at + 8);
        level.open_medals = u32(at + 12);
        at += 16;
        for (int k = 0; contests && k < 3; ++k) {
            level.judges[k] = u32(at + 4 * static_cast<std::size_t>(k));
            level.purses[k] = u32(at + 12 + 4 * static_cast<std::size_t>(k));
        }
        at += contests ? 24 : 0;
        for (GoalRow& goal : level.goals) {
            goal.type = static_cast<std::int32_t>(u32(at));
            goal.count = u32(at + 4);
            goal.cash = u32(at + 8);
            goal.noun = str(u32(at + 12));
            goal.text = str(u32(at + 16));
            at += 20;
        }
    }
    return ok ? levels : std::vector<GoalLevel>{};
}

}  // namespace opentony::runtime::level_set
