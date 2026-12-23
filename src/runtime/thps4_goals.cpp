#include "thps4_goals.hpp"

#include "ps1_text.hpp"

#include <algorithm>
#include <cstring>

namespace opentony::runtime::thps4 {
namespace {

constexpr std::uint32_t kLoad = 0x80010000 - 0x800;   // the address of the exe's file offset 0
constexpr std::size_t kGoalBytes = 0x2c;
constexpr std::size_t kLevelBytes = 0x68;
constexpr std::uint32_t kJudgeUnit = 5000;
// Where each release keeps its tables (plans THPS4career.md, Standing facts). The score, combo and HORSE tables stand before the level table, alike in all.
struct Layout {
    std::uint32_t levels, judges, bail, items, free_roam;   // in the exe
    std::uint32_t goals[kLevels];                           // in the overlay
    bool translated;
};
constexpr Layout kLayouts[] = {
    // USA SLUS_014.85, Europe SLES_039.54, France SLES_039.56, Germany SLES_039.55
    {0x800bb668, 0x800c4c28, 0x800d9d10, 0x800b43f0, 0x800b66f0, {0x85b0, 0x9080, 0x9904, 0xa258, 0xac18, 0xb490, 0xbd00, 0xc1d0}, false},
    {0x800bb920, 0x800c4ee0, 0x800da078, 0x800b44e8, 0x800b66e8, {0x85d4, 0x90a4, 0x9928, 0xa27c, 0xac3c, 0xb4b4, 0xbd24, 0xc1f4}, false},
    {0x800bc3ac, 0x800c59d0, 0x800daac8, 0x800b4c14, 0x800b70e8, {0x86c4, 0x9038, 0x992c, 0xa264, 0xab58, 0xb444, 0xbd00, 0xc1d0}, true},
    {0x800bc66c, 0x800c5c68, 0x800dab90, 0x800b4b7c, 0x800b73a8, {0x8704, 0x8f84, 0x981c, 0xa1d4, 0xaa84, 0xb368, 0xbbb4, 0xc084}, true},
};
constexpr std::uint32_t kScoresBefore = 0x200;
constexpr std::uint32_t kCombosBefore = 0x100;
constexpr std::uint32_t kHorsesBefore = 0xa0;
constexpr const char* kWorlds[kLevels] = {"a1col_T", "a2sfp_T", "a3alc_T", "a5und_T", "a6shp_T", "a7kon_T", "a8lon_T", "a9xxx_T"};
constexpr std::size_t kLongestText = 400;

// A file with every read checked: past the end is 0 and `ok` false
struct Bytes {
    const std::vector<std::uint8_t>& data;
    std::uint32_t base;   // the address of offset 0
    bool ok = true;

    std::uint32_t u8(std::uint32_t address) {
        const std::size_t at = static_cast<std::size_t>(address) - base;
        if (address < base || at >= data.size()) {
            ok = false;
            return 0;
        }
        return data[at];
    }
    std::uint32_t u16(std::uint32_t address) { return u8(address) | u8(address + 1) << 8; }
    std::uint32_t u32(std::uint32_t address) { return u16(address) | u16(address + 2) << 16; }
    // the printable text at `address`, its line breaks kept; 0 is no text
    std::string text(std::uint32_t address) {
        std::string out;
        if (address == 0) {
            return out;
        }
        for (; ok && out.size() <= kLongestText; ++address) {
            const std::uint32_t c = u8(address);
            if (c == 0) {
                return ok ? out : std::string();
            }
            if (c >= 127 && append_plain_letter(out, static_cast<std::uint8_t>(c), static_cast<std::uint8_t>(u8(address + 1)))) {
                continue;
            }
            if ((c < 32 && c != '\n') || c >= 127) {
                break;
            }
            out.push_back(static_cast<char>(c));
        }
        ok = false;
        return {};
    }
};

template <std::size_t N>
bool rising(const std::uint32_t (&row)[N]) {   // targets, each over the one before
    return row[0] != 0 && std::is_sorted(std::begin(row), std::end(row)) && std::adjacent_find(std::begin(row), std::end(row)) == std::end(row);
}

bool sane(const Goal& g) {
    return g.type >= 0 && g.type < kGoalTypes && g.seconds <= 3600 && g.skater >= -2 && g.skater < 64 && g.needs < (1u << kRows) && g.stat_point <= 1 &&
           (g.type != kComboScore || (g.argument >= 0 && g.argument < 3)) && (g.type != kScore || g.argument >= 0) &&
           (g.type != kGapSet || (g.argument >= 0 && g.noun_count >= 1 && g.noun_count <= 32)) && (g.type == kEmpty || !g.name.empty());
}

bool sane(const Goals& goals) {
    for (std::size_t d = 0; d < kDifficulties; ++d) {
        const auto& j = goals.judges[d];
        if (!rising(goals.score[d]) || !rising(goals.combo[d]) || !rising(goals.horse[d]) || !(j[0] > j[1] && j[1] > j[2] && j[2] > 0) || goals.bail[d][0] == 0 ||
            goals.bail[d][1] == 0) {
            return false;
        }
    }
    if (goals.levels.size() != kLevels) {
        return false;
    }
    for (std::size_t k = 0; k < kLevels; ++k) {
        const Level& level = goals.levels[k];
        if (level.world != kWorlds[k] || level.name.empty() || level.gap_low >= level.gap_high || level.price > 1000 || level.items > 64 ||
            !std::all_of(std::begin(level.goals), std::end(level.goals), [](const Goal& g) { return sane(g); })) {
            return false;
        }
    }
    return true;
}

// the release whose level table names the worlds; the first when none does (its reading then says what is wrong)
const Layout& layout_of(const std::vector<std::uint8_t>& exe) {
    for (const Layout& layout : kLayouts) {
        Bytes ex{exe, kLoad};
        bool all = true;
        for (std::uint32_t k = 0; k < kLevels; ++k) {
            all = all && ex.text(ex.u32(layout.levels + k * static_cast<std::uint32_t>(kLevelBytes) + 0x10)) == kWorlds[k];
        }
        if (all) {
            return layout;
        }
    }
    return kLayouts[0];
}

}  // namespace

Goals read_disc(const std::vector<std::uint8_t>& overlay, const std::vector<std::uint8_t>& exe, std::string& why) {
    const Layout& at_disc = layout_of(exe);
    Bytes ov{overlay, 0};
    Bytes ex{exe, kLoad};
    Goals goals;
    const auto table = [&](std::uint32_t address, auto& rows) {
        for (auto& row : rows) {
            for (std::uint32_t& v : row) {
                v = ex.u32(address);
                address += 4;
            }
        }
    };
    table(at_disc.levels - kScoresBefore, goals.score);
    table(at_disc.levels - kCombosBefore, goals.combo);
    table(at_disc.levels - kHorsesBefore, goals.horse);
    for (std::uint32_t d = 0; d < kDifficulties; ++d) {
        for (std::uint32_t k = 0; k < 3; ++k) {
            goals.judges[d][k] = ex.u8(at_disc.judges + 3 * d + k) * kJudgeUnit;
        }
        for (std::uint32_t k = 0; k < 2; ++k) {
            goals.bail[d][k] = ex.u8(at_disc.bail + 2 * d + k);
        }
    }
    goals.free_roam = ex.text(at_disc.free_roam);
    goals.levels.resize(kLevels);
    for (std::uint32_t k = 0; k < kLevels; ++k) {
        Level& level = goals.levels[k];
        const std::uint32_t row = at_disc.levels + k * static_cast<std::uint32_t>(kLevelBytes);
        level.name = ex.text(ex.u32(row));
        level.world = ex.text(ex.u32(row + 0x10));
        level.price = ex.u32(row + 0x28);
        level.group = ex.u32(row + 0x2c);
        level.gap_low = ex.u32(row + 0x5c);
        level.gap_high = ex.u32(row + 0x60);
        level.items = k + 1 < kLevels ? ex.u32(at_disc.items + 4 * k) : 0;   // (seven entries: Little Big World has none)
        for (std::uint32_t g = 0; g < kRows; ++g) {
            const std::uint32_t at = at_disc.goals[k] + g * static_cast<std::uint32_t>(kGoalBytes);
            Goal& goal = level.goals[g];
            goal.type = static_cast<std::int32_t>(ov.u32(at));
            goal.argument = static_cast<std::int32_t>(ov.u32(at + 4));
            if (goal.type == kGapSet) {
                goal.noun_count = ov.u32(at + 8);
            } else {
                goal.noun = ov.text(ov.u32(at + 8));
            }
            goal.always = ov.u32(at + 0xc);
            goal.hud = ov.text(ov.u32(at + 0x10));
            goal.name = ov.text(ov.u32(at + 0x14));
            goal.stat_point = ov.u32(at + 0x18);
            goal.briefing = ov.text(ov.u32(at + 0x1c));
            goal.seconds = ov.u32(at + 0x20);
            goal.skater = static_cast<std::int32_t>(ov.u32(at + 0x24));
            goal.needs = ov.u32(at + 0x28);
        }
    }
    if (at_disc.translated) {
        // the French and German discs set four numbers otherwise: as the USA and European discs have them, so the career is one whatever the disc
        goals.levels[0].goals[2].seconds = goals.levels[0].goals[13].seconds = goals.levels[4].goals[2].seconds = 120;
        goals.levels[4].goals[21].needs = 0;
    }
    if (!ex.ok || !ov.ok || !sane(goals)) {
        why = !ov.ok ? "its goal overlay is not a known release's" : !ex.ok ? "its exe is not a known release's" : "its goal tables are not where a known release has them";
        return {};
    }
    return goals;
}

namespace {

// One walk over the file's fields for writing and reading: `io` takes a word or a text
template <class Io, class G>
void walk(Io& io, G& goals) {
    const auto table = [&](auto& rows) {
        for (auto& row : rows) {
            for (auto& v : row) {
                io.word(v);
            }
        }
    };
    table(goals.score);
    table(goals.combo);
    table(goals.horse);
    table(goals.judges);
    table(goals.bail);
    io.text(goals.free_roam);
    for (auto& level : goals.levels) {
        io.text(level.name);
        io.text(level.world);
        io.word(level.price);
        io.word(level.group);
        io.word(level.gap_low);
        io.word(level.gap_high);
        io.word(level.items);
    }
    for (auto& level : goals.levels) {
        for (auto& goal : level.goals) {
            io.word(goal.type);
            io.word(goal.argument);
            io.text(goal.noun);
            io.word(goal.noun_count);
            io.word(goal.always);
            io.text(goal.hud);
            io.text(goal.name);
            io.word(goal.stat_point);
            io.text(goal.briefing);
            io.word(goal.seconds);
            io.word(goal.skater);
            io.word(goal.needs);
        }
    }
}

constexpr std::size_t kHeaderWords = 4;
constexpr std::size_t kFixedWords = kHeaderWords + kDifficulties * (8 + 3 + 5 + 3 + 2) + 1 + kLevels * 7 + kLevels * kRows * 12;
constexpr std::uint32_t kNoText = 0xffffffffu;

struct Writer {
    std::vector<std::uint8_t> out;
    std::string strings;
    template <class T>
    void word(T value) {
        const auto v = static_cast<std::uint32_t>(value);
        for (int k = 0; k < 4; ++k) {
            out.push_back(static_cast<std::uint8_t>(v >> (8 * k)));
        }
    }
    void text(const std::string& t) {
        if (t.empty()) {
            word(kNoText);
            return;
        }
        word(strings.size());
        strings.append(t.c_str(), t.size() + 1);
    }
};

struct Reader {
    Bytes in;
    std::uint32_t at = kHeaderWords * 4;
    template <class T>
    void word(T& value) {
        value = static_cast<T>(in.u32(at));
        at += 4;
    }
    void text(std::string& t) {
        std::uint32_t offset = 0;
        word(offset);
        if (offset == kNoText) {
            t.clear();
        } else if (offset >= in.data.size()) {
            in.ok = false;
        } else {
            t = in.text(static_cast<std::uint32_t>(kFixedWords * 4) + offset);
        }
    }
};

}  // namespace

std::vector<std::uint8_t> write_goals(const Goals& goals) {
    if (goals.levels.size() != kLevels) {
        return {};
    }
    Writer out;
    out.out = {'O', 'T', 'G', '4'};
    out.word(kVersion);
    out.word(kLevels);
    out.word(kRows);
    walk(out, goals);
    out.out.insert(out.out.end(), out.strings.begin(), out.strings.end());
    return out.out;
}

Goals parse_goals(const std::vector<std::uint8_t>& bytes) {
    Reader in{{bytes, 0}};
    if (bytes.size() < kFixedWords * 4 || std::memcmp(bytes.data(), "OTG4", 4) != 0 || in.in.u32(4) != kVersion || in.in.u32(8) != kLevels ||
        in.in.u32(12) != kRows) {
        return {};
    }
    Goals goals;
    goals.levels.resize(kLevels);
    walk(in, goals);
    return in.in.ok && sane(goals) ? goals : Goals{};
}

std::vector<Powerup> trg_powerups(const std::vector<std::uint8_t>& trg) {
    std::vector<Powerup> out;
    if (trg.size() < 12 || std::memcmp(trg.data(), "_TRG", 4) != 0) {
        return out;
    }
    Bytes in{trg, 0};
    const std::uint32_t count = in.u32(8);
    if (count > (trg.size() - 12) / 4) {
        return out;
    }
    for (std::uint32_t k = 0; k < count; ++k) {
        const std::uint32_t node = in.u32(12 + 4 * k);
        in.ok = node < trg.size();
        if (!in.ok || in.u16(node) != 5 || !in.ok) {
            continue;
        }
        Powerup p;
        p.node = static_cast<std::uint16_t>(k);
        p.kind = static_cast<std::uint16_t>(in.u16(node + 2));
        const std::uint32_t links = in.u16(node + 4);
        for (std::uint32_t n = 0; n < links && in.ok; ++n) {
            p.links.push_back(static_cast<std::uint16_t>(in.u16(node + 6 + 2 * n)));
        }
        const std::uint32_t position = (node + 6 + 2 * links + 3) & ~3u;
        for (std::uint32_t n = 0; n < 3; ++n) {
            p.position[n] = static_cast<std::int32_t>(in.u32(position + 4 * n));
        }
        p.last = static_cast<std::uint16_t>(in.u16(position + 16));
        if (in.ok) {
            out.push_back(std::move(p));
        }
    }
    return out;
}

std::string unmarked(std::string text) {
    std::erase_if(text, [](char c) { return c == '{' || c == '}' || c == '[' || c == ']' || c == '~'; });
    return text;
}

std::vector<std::string> Goal::nouns() const {
    std::vector<std::string> out(1);
    for (const char c : unmarked(noun)) {
        if (c == '|') {
            out.emplace_back();
        } else {
            out.back() += c;
        }
    }
    return out;
}

std::vector<std::uint32_t> trg_gap_triggers(const std::vector<std::uint8_t>& trg, std::uint32_t id) {
    std::vector<std::uint32_t> out;
    if (trg.size() < 12 || std::memcmp(trg.data(), "_TRG", 4) != 0) {
        return out;
    }
    Bytes in{trg, 0};
    const std::uint32_t count = in.u32(8);
    if (count > (trg.size() - 12) / 4) {
        return out;
    }
    for (std::uint32_t k = 0; k < count; ++k) {
        const std::uint32_t node = in.u32(12 + 4 * k);
        const std::uint32_t end = k + 1 < count ? in.u32(12 + 4 * (k + 1)) : static_cast<std::uint32_t>(trg.size());
        in.ok = node < trg.size() && end <= trg.size();
        if (!in.ok || in.u16(node) != 6 || !in.ok) {
            continue;
        }
        const std::uint32_t script = (node + 4 + 2 * in.u16(node + 2) + 3) & ~3u;   // the checksum, then the commands
        for (std::uint32_t at = script + 4; at + 10 <= end && in.ok; at += 2) {
            const std::uint32_t block = (at + 5) & ~3u;   // u32 the trigger that closes it, u16 the gap
            if (in.u16(at) == 0xc9 && in.u16(block + 4) == id && in.ok) {
                out.push_back(in.u32(script));
                break;
            }
        }
    }
    return out;
}

}  // namespace opentony::runtime::thps4
