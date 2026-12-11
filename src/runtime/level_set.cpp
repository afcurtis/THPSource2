// The THPS1 level set's writes (level_set.hpp): PARTYMOD's rows, gaps and sound banks laid out as the game reads them.
#include "level_set.hpp"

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

}  // namespace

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

}  // namespace opentony::runtime::level_set
