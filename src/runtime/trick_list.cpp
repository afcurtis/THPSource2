#include "trick_list.hpp"

#include "trick_database.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>

namespace opentony::runtime::trick_list {
namespace {

struct Damaged final : std::runtime_error {
    using std::runtime_error::runtime_error;
};

std::uint32_t u8_at(std::span<const std::uint8_t> file, std::size_t at) {
    if (at >= file.size()) {
        throw Damaged(std::format("it ends before {:#x}", at));
    }
    return file[at];
}
std::uint32_t u16_at(std::span<const std::uint8_t> file, std::size_t at) { return u8_at(file, at) | (u8_at(file, at + 1) << 8); }
std::int32_t s16_at(std::span<const std::uint8_t> file, std::size_t at) { return static_cast<std::int16_t>(u16_at(file, at)); }
std::uint32_t u32_at(std::span<const std::uint8_t> file, std::size_t at) { return u16_at(file, at) | (u16_at(file, at + 2) << 16); }

void put16(Bytes& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}
void put32(Bytes& out, std::uint32_t value) {
    put16(out, value & 0xffff);
    put16(out, value >> 16);
}
void set16(Bytes& out, std::size_t at, std::uint32_t value) {
    out[at] = static_cast<std::uint8_t>(value);
    out[at + 1] = static_cast<std::uint8_t>(value >> 8);
}
void set32(Bytes& out, std::size_t at, std::uint32_t value) {
    set16(out, at, value & 0xffff);
    set16(out, at + 2, value >> 16);
}

// ---- animations ---------------------------------------------------------------------------------------------------------------------------------------------

constexpr std::uint32_t kAnimationTag = 0x2c;
constexpr std::size_t kMostAnimations = 0x200;   // PsxSpool::build_animation_tables' table

// One packed channel of `count` frames at `at` (0x004305f0 Animation_DecompressStream); `at` moves on to the next
void read_channel(std::span<const std::uint8_t> data, std::size_t& at, int count, std::vector<std::int16_t>& out) {
    const std::uint32_t control = u8_at(data, at++);
    const int codec = static_cast<int>(control & 0xf), step = static_cast<int>(control >> 4) + 1;
    out.clear();
    if (codec >= 14) {
        const std::int16_t value = codec == 15 ? std::int16_t{0} : static_cast<std::int16_t>(s16_at(data, at));
        at += codec == 15 ? 0 : 2;
        out.assign(static_cast<std::size_t>(count), value);
        return;
    }
    std::int32_t from = s16_at(data, at);
    at += 2;
    out.push_back(static_cast<std::int16_t>(from));
    std::uint32_t bit = 0;
    while (static_cast<int>(out.size()) < count) {
        const int length = std::min(step, count - static_cast<int>(out.size()));
        std::int32_t delta = 0;
        if (codec == 0) {
            delta = s16_at(data, at) - from;
            at += 2;
        } else {
            const int width = codec + 1;
            for (int k = 0; k < width; ++k, ++bit) {
                delta = delta * 2 + static_cast<std::int32_t>((u8_at(data, at + bit / 8) >> (7 - bit % 8)) & 1);
            }
            delta -= delta >> (width - 1) != 0 ? 1 << width : 0;
        }
        const auto reached = static_cast<std::int16_t>(from + delta);
        for (int k = 1; k < length; ++k) {
            from = static_cast<std::int16_t>(from + delta / length);
            out.push_back(static_cast<std::int16_t>(from));
        }
        out.push_back(reached);
        from = reached;
    }
    at += (bit + 7) / 8;
}

std::vector<Frame> read_frames(std::span<const std::uint8_t> data, int count, std::size_t& used) {
    std::vector<Frame> frames(static_cast<std::size_t>(count));
    std::vector<std::int16_t> channel;
    used = 0;
    for (std::size_t part = 0; part < kParts; ++part) {
        for (std::size_t c = 0; c < 6; ++c) {
            read_channel(data, used, count, channel);
            for (std::size_t f = 0; f < frames.size(); ++f) {
                frames[f][part][c] = channel[f];
            }
        }
    }
    return frames;
}

struct Table {
    std::size_t tag = 0;       // the tag's offset; its payload is at +8
    std::size_t size = 0;
    std::size_t count = 0;
};
Table find_table(std::span<const std::uint8_t> file) {
    for (std::size_t at = u32_at(file, 4), k = 0; k < 64; ++k) {
        const std::uint32_t type = u32_at(file, at);
        if (type == 0xffffffff) {
            break;
        }
        const std::size_t size = u32_at(file, at + 4);
        if (size > file.size() || at + 8 + size > file.size()) {
            throw Damaged("a part of it is longer than the file");
        }
        if (type == kAnimationTag) {
            const std::size_t count = u32_at(file, at + 8);
            if (count == 0 || count >= kMostAnimations || 4 + count * 8 > size || (size & 3) != 0) {
                throw Damaged("its table of animations does not fit");
            }
            return {at, size, count};
        }
        at += 8 + size;
    }
    throw Damaged("it has no animations");
}

Bank bank_of(std::span<const std::uint8_t> file) {
    const Table table = find_table(file);
    const std::span<const std::uint8_t> payload = file.subspan(table.tag + 8, table.size);
    Bank bank;
    std::size_t expected = 4 + table.count * 8;
    for (std::size_t k = 0; k < table.count; ++k) {
        const std::size_t from = u32_at(payload, 4 + k * 8);
        const std::size_t to = k + 1 < table.count ? u32_at(payload, 4 + (k + 1) * 8) : table.size;
        const std::uint32_t frames = u32_at(payload, 8 + k * 8);
        if (from != expected || to <= from || to > table.size || frames == 0 || frames > 255) {
            throw Damaged(std::format("animation {:#x} does not fit", k));
        }
        std::size_t used = 0;
        (void)read_frames(payload.subspan(from, to - from), static_cast<int>(frames), used);
        bank.animations.push_back({static_cast<int>(frames), Bytes(payload.begin() + static_cast<std::ptrdiff_t>(from), payload.begin() + static_cast<std::ptrdiff_t>(from + used))});
        expected = to;
    }
    return bank;
}

// ---- scripts ------------------------------------------------------------------------------------------------------------------------------------------------

// Where a command's branch targets are (offsets from the file's start; SkaterKit::trick_script_execute)
std::vector<std::size_t> target_words(std::span<const std::uint8_t> file, std::size_t at) {
    switch (file[at]) {
    case 0x12: case 0x15: case 0x19: case 0x24: case 0x25: case 0x26: case 0x27: case 0x28: case 0x2a: case 0x2f: case 0x34: case 0x3a: case 0x3d: case 0x41: case 0x43:
    case 0x4b: case 0x4e: case 0x53:
        return {at + 1};
    case 0x47: case 0x48:
        return {at + 3};
    case 0x4c:
        return {at + 2};
    case 0x39: {
        const std::int32_t count = s16_at(file, at + 1);
        if (count < 1 || count > 64) {
            throw Damaged(std::format("the choice at {:#x} has {} ways", at, count));
        }
        std::vector<std::size_t> out;
        for (std::int32_t k = 0; k < count; ++k) {
            out.push_back(at + 3 + 2 * static_cast<std::size_t>(k));
        }
        return out;
    }
    default:
        return {};
    }
}
constexpr std::uint8_t kJump = 0x15, kEnd = 0x07, kFacing = 0x27;
bool ends(std::uint8_t op) { return op == kEnd || op == kJump || op == 0x39 || op == 0x3e; }
bool waits(std::uint8_t op) { return op == 0x0d || op == 0x10 || op == 0x11 || op == 0x16 || op == 0x1a || op == 0x2c; }   // the ones that can leave the frame

std::size_t checked_size(std::span<const std::uint8_t> file, std::size_t at) {
    if (at >= file.size()) {
        throw Damaged("a script leaves the file");
    }
    (void)target_words(file, at);   // (0x39's count is checked there: its size is made of it)
    std::vector<std::string> notes;
    std::size_t next = 0;
    try {
        next = trick_command_size(file, at, &notes);
    } catch (const TrickDatabaseFault&) {
        throw Damaged("a script leaves the file");
    }
    if (!notes.empty() || next <= at || next > file.size()) {
        throw Damaged(std::format("no command at {:#x}", at));
    }
    // the operands the interpreter uses as an index
    const auto word = [&](std::size_t k) { return s16_at(file, at + 1 + 2 * k); };
    const std::uint8_t op = file[at];
    if ((op == 0x2b && (word(0) < 0 || word(0) > 2)) || (op == 0x1b && word(0) != 1 && word(0) != -1) || (op == 0x45 && (word(1) < 0 || word(1) > 1 || word(2) < 0 || word(2) > 255)) ||
        ((op == 0x36 || op == 0x37 || op == 0x38) && (word(0) < 0 || word(0) >= 0x200)) ||
        (op == 0x4f && (word(0) < 0 || word(0) >= 0x200 || word(1) < 0 || word(1) >= 0x200 || word(2) < 0 || word(2) >= 0x200 || word(3) < 0 || word(3) >= 0x200))) {
        throw Damaged(std::format("the command at {:#x} has a number out of range", at));
    }
    return next - at;
}

// Every command a script can reach, by its place, with its size
using Flow = std::map<std::size_t, std::size_t>;
Flow flow_of(std::span<const std::uint8_t> file, std::size_t start) {
    Flow flow;
    std::set<std::pair<std::size_t, bool>> seen;                  // and whether inside a Gosub (0x3d): one level, and 0x3e only there
    std::vector<std::pair<std::size_t, bool>> todo{{start, false}};
    while (!todo.empty()) {
        const auto [at, inside] = todo.back();
        todo.pop_back();
        if (!seen.emplace(at, inside).second) {
            continue;
        }
        if (seen.size() > 4000) {
            throw Damaged("a script does not end");
        }
        const std::size_t size = checked_size(file, at);
        flow[at] = size;
        const std::uint8_t op = file[at];
        if ((op == 0x3e && !inside) || (op == 0x3d && inside)) {
            throw Damaged(std::format("the Gosub at {:#x} does not fit", at));
        }
        for (const std::size_t word : target_words(file, at)) {
            const std::uint32_t target = trick_image_merged(file) ? u16_at(file, word) : static_cast<std::uint32_t>(s16_at(file, word));
            if (target == 0 || target >= file.size()) {
                throw Damaged(std::format("the branch at {:#x} leaves the file", at));
            }
            todo.emplace_back(target, op == 0x3d || (inside && op != 0x19 && op != 0x2a));
        }
        if (!ends(op)) {
            todo.emplace_back(at + size, inside);
        }
    }
    // a loop with no command that waits for a frame would hold the game. 0x27 asks which way the skater faces the rail, which stays the same until a wait: the FS and
    // BS halves of a grind point at each other through it, so it is followed one way at a time
    for (const bool taken : {false, true}) {
        std::map<std::size_t, int> state;   // 1 open, 2 done
        const std::function<void(std::size_t)> visit = [&](std::size_t at) {
            int& mark = state[at];
            if (mark == 2 || waits(file[at])) {
                return;
            }
            if (mark == 1) {
                throw Damaged(std::format("the script at {:#x} loops for ever", start));
            }
            mark = 1;
            const bool facing = file[at] == kFacing;
            if (!facing || taken) {
                for (const std::size_t word : target_words(file, at)) {
                    visit(u16_at(file, word));
                }
            }
            if (!ends(file[at]) && !(facing && taken)) {
                visit(at + flow.at(at));
            }
            mark = 2;
        };
        for (const auto& [at, size] : flow) {
            visit(at);
        }
    }
    return flow;
}

struct Changes {
    std::function<int(int)> animation;
    std::string name;   // "" keeps the script's
    int points = 0;     // 0 keeps them
    std::vector<Extra::Number> numbers = {};   // (0x01 is `animation`'s)
};

// Copies the script at `start` of `file`, with everything it reaches, to the end of `out`: its own part first and in its order, as the walks to its first 0x07
// need it (TrickDatabase_ParseRecord, SkaterKit::parse_stream), then the parts it branches to. Answers where it is.
std::size_t copy_script(std::span<const std::uint8_t> file, std::size_t start, const Changes& changes, Bytes& out) {
    const Flow flow = flow_of(file, start);
    std::vector<std::size_t> order;
    for (auto at = flow.find(start); at != flow.end(); ++at) {
        order.push_back(at->first);
    }
    for (auto at = flow.begin(); at->first != start; ++at) {
        order.push_back(at->first);
    }
    const std::size_t base = out.size();
    std::map<std::size_t, std::size_t> placed;
    std::vector<std::pair<std::size_t, std::size_t>> branches;   // the word's place in `out`, its target in `file`
    int first_points = 0;
    for (std::size_t k = 0; k < order.size(); ++k) {
        const std::size_t at = order[k], size = flow.at(at);
        placed[at] = out.size();
        const std::uint8_t op = file[at];
        const std::size_t to = out.size();
        if (op == 0x0b || op == 0x50) {   // a name: the discs' padding taken off, or another in its place
            std::string text(file.begin() + static_cast<std::ptrdiff_t>(at + 1), file.begin() + static_cast<std::ptrdiff_t>(at + size - 1));
            const bool braces = !text.empty() && text.front() == '{' && text.back() == '}';
            if (braces) {
                text = text.substr(1, text.size() - 2);
            }
            while (!text.empty() && text.back() == ' ') {
                text.pop_back();
            }
            if (!changes.name.empty()) {
                text = changes.name;
            }
            if (text.empty() || text.size() + 2 >= kTrickNameCapacity || std::any_of(text.begin(), text.end(), [](char c) { return c < ' ' || c > '~' || c == '{' || c == '}'; })) {
                throw Damaged(std::format("the name at {:#x} is none", at));
            }
            out.push_back(op);
            text = braces ? "{" + text + "}" : text;
            out.insert(out.end(), text.begin(), text.end());
            out.push_back(0);
        } else {
            out.insert(out.end(), file.begin() + static_cast<std::ptrdiff_t>(at), file.begin() + static_cast<std::ptrdiff_t>(at + size));
            if (op == 0x01) {
                set16(out, to + 1, static_cast<std::uint32_t>(changes.animation(s16_at(file, at + 1))));
            }
            for (const Extra::Number& number : changes.numbers) {
                if (op != 0x01 && op == number.command && s16_at(file, at + 1) == number.was) {
                    set16(out, to + 1, static_cast<std::uint32_t>(number.now));
                }
            }
            if (op == 0x0a && changes.points > 0) {
                const std::int32_t was = s16_at(file, at + 1);
                first_points = first_points == 0 ? was : first_points;
                set16(out, to + 1, static_cast<std::uint32_t>(first_points > 0 ? std::clamp(was * changes.points / first_points, 0, 0x7fff) : changes.points));
            }
            for (const std::size_t word : target_words(file, at)) {
                branches.emplace_back(to + word - at, u16_at(file, word));
            }
        }
        if (!ends(op) && (k + 1 == order.size() || order[k + 1] != at + size)) {   // what follows is somewhere else
            out.push_back(kJump);
            branches.emplace_back(out.size(), at + size);
            put16(out, 0);
        }
    }
    out.push_back(kEnd);
    for (const auto& [word, target] : branches) {
        set16(out, word, static_cast<std::uint32_t>(placed.at(target)));
    }
    // the added animations must be on the walk that registers them for the level's load
    std::set<int> registered;
    for (std::size_t at = base; out[at] != kEnd; at = trick_command_size(out, at)) {
        if (out[at] == 0x01) {
            registered.insert(s16_at(out, at + 1));
        }
    }
    for (const auto& [at, to] : placed) {
        const bool swapped = file[at] == 0x01 && (s16_at(out, to + 1) >= static_cast<int>(kBaseAnimations) || (!changes.numbers.empty() && s16_at(out, to + 1) != s16_at(file, at + 1)));
        if (swapped && !registered.contains(s16_at(out, to + 1))) {
            throw Damaged(std::format("the script at {:#x} keeps an animation out of the game's sight", start));
        }
    }
    return base;
}

// ---- the list of all tricks (section 5) -----------------------------------------------------------------------------------------------------------------------

struct Row {
    std::vector<std::uint16_t> buttons;
    std::uint16_t source = 0, descriptor = 0;
};
std::vector<Row> read_rows(std::span<const std::uint8_t> file) {
    std::vector<Row> rows;
    std::size_t at = trick_section_offset(file, kSectionAllTricks);
    while (const std::uint32_t count = u16_at(file, at)) {
        if (count > 4 || rows.size() > 4000) {
            throw Damaged("its list of tricks does not fit");
        }
        Row row;
        for (std::uint32_t k = 0; k < count; ++k) {
            row.buttons.push_back(static_cast<std::uint16_t>(u16_at(file, at + 2 + 2 * k)));
        }
        at += 2 + 2 * count;
        row.source = static_cast<std::uint16_t>(u16_at(file, at));
        row.descriptor = static_cast<std::uint16_t>(u16_at(file, at + 2));
        at += 4;
        rows.push_back(std::move(row));
    }
    return rows;
}

std::string lower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ' ') : c; });
    return out;
}

// THPS2's number of each animation the THPS3 disc has, 0xff for one of its own; THPS4's first 226 are the same ones. Found by comparing every animation of the
// three banks frame by frame (same length, the same angles and offsets but for the packing's rounding and the board's height)
constexpr std::uint8_t kNone = 0xff;
constexpr std::array<std::uint8_t, 226> kToBase = {
    kNone, 0x01, kNone, kNone, 0x04, kNone, kNone, kNone, kNone, kNone, kNone, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f,
    0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f,
    0x30, 0x31, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, kNone, 0x3f, 0x40, 0x41, 0x42,
    0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x50, 0x51, 0x52, 0x53,
    0x56, 0x57, 0x58, 0x59, 0x5a, 0x5c, 0x5d, kNone, 0x5f, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66,
    0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f, 0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76,
    0x77, 0x78, 0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86,
    0x88, 0x89, 0x8a, 0x8b, 0x8c, 0x8d, kNone, 0x8f, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98,
    0x99, 0x9a, 0x9b, kNone, 0x9d, 0x9e, 0xa0, kNone, 0xa2, 0xa3, 0xa4, kNone, 0xa8, 0xa9, 0xaa, kNone,
    kNone, 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb3, kNone, 0xb6, 0xb7, kNone, 0xb9, 0xba, 0xbb, 0xbc, 0xbd,
    0xbe, 0xbf, kNone, 0xc1, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xcb, 0xcc, 0xcd, 0xce, 0xcf, kNone, kNone,
    kNone, kNone, 0xd4, 0xd5, 0xd6, kNone, 0xd8, kNone, kNone, 0xd9, kNone, kNone, kNone, kNone, kNone, 0xc2,
    kNone, kNone, kNone, 0xac, kNone, kNone, 0xa6, kNone, kNone, 0xb8, kNone, kNone, kNone, kNone, kNone, kNone,
    kNone, kNone,
};

}  // namespace

bool read_bank(std::span<const std::uint8_t> file, Bank& bank, std::string& error) {
    try {
        bank = bank_of(file);
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

Bytes append_animations(std::span<const std::uint8_t> file, const std::vector<Animation>& added) {
    try {
        const Table table = find_table(file);
        const std::size_t payload = table.tag + 8, pairs = payload + 4, data = pairs + table.count * 8, end = payload + table.size;
        const std::uint32_t moved = static_cast<std::uint32_t>(added.size() * 8);
        Bytes out(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(payload));
        put32(out, static_cast<std::uint32_t>(table.count + added.size()));
        for (std::size_t k = 0; k < table.count; ++k) {
            put32(out, u32_at(file, pairs + k * 8) + moved);
            put32(out, u32_at(file, pairs + k * 8 + 4));
        }
        std::size_t next = table.size + moved;
        for (const Animation& a : added) {
            put32(out, static_cast<std::uint32_t>(next));
            put32(out, static_cast<std::uint32_t>(a.frames));
            next += a.data.size();
        }
        out.insert(out.end(), file.begin() + static_cast<std::ptrdiff_t>(data), file.begin() + static_cast<std::ptrdiff_t>(end));
        for (const Animation& a : added) {
            out.insert(out.end(), a.data.begin(), a.data.end());
        }
        while (((out.size() - payload) & 3) != 0) {
            out.push_back(0);
        }
        set32(out, table.tag + 4, static_cast<std::uint32_t>(out.size() - payload));
        out.insert(out.end(), file.begin() + static_cast<std::ptrdiff_t>(end), file.end());
        return out;
    } catch (const std::exception&) {
        return {};
    }
}

std::vector<Frame> decode(const Animation& animation) {
    try {
        std::size_t used = 0;
        return animation.frames > 0 && animation.frames <= 255 ? read_frames(animation.data, animation.frames, used) : std::vector<Frame>{};
    } catch (const std::exception&) {
        return {};
    }
}

Animation encode(const std::vector<Frame>& frames) {
    Animation out{static_cast<int>(frames.size()), {}};
    for (std::size_t part = 0; part < kParts && !frames.empty(); ++part) {
        for (std::size_t c = 0; c < 6; ++c) {
            const auto value = [&](std::size_t f) { return frames[f][part][c]; };
            int width = 1;   // the bits the widest step takes
            for (std::size_t f = 1; f < frames.size(); ++f) {
                const std::int32_t delta = value(f) - value(f - 1);
                while (delta < -(1 << (width - 1)) || delta >= 1 << (width - 1)) {
                    ++width;
                }
            }
            const bool still = std::all_of(frames.begin(), frames.end(), [&](const Frame& f) { return f[part][c] == value(0); });
            const auto first = static_cast<std::uint16_t>(value(0));
            if (still) {
                out.data.push_back(first == 0 ? 0x0f : 0x0e);
                if (first != 0) {
                    put16(out.data, first);
                }
                continue;
            }
            width = std::max(width, 2);
            const bool packed = width <= 14;
            out.data.push_back(static_cast<std::uint8_t>(packed ? width - 1 : 0));
            put16(out.data, first);
            std::uint32_t bits = 0;
            for (std::size_t f = 1; f < frames.size(); ++f) {
                if (!packed) {
                    put16(out.data, static_cast<std::uint16_t>(value(f)));
                    continue;
                }
                const std::int32_t delta = value(f) - value(f - 1);
                for (int b = width - 1; b >= 0; --b, ++bits) {
                    if (bits % 8 == 0) {
                        out.data.push_back(0);
                    }
                    out.data.back() |= static_cast<std::uint8_t>(((static_cast<std::uint32_t>(delta) >> b) & 1) << (7 - bits % 8));
                }
            }
        }
    }
    return out;
}

int Merged::animation(int game, int number) const {
    if (base_animation(number) >= 0) {
        return base_animation(number);
    }
    for (const auto& [from, own, merged] : animations) {
        if (own == number && (from == game || number < static_cast<int>(kToBase.size()))) {
            return merged;
        }
    }
    return -1;
}

int base_animation(int number) noexcept {
    return number >= 0 && number < static_cast<int>(kToBase.size()) && kToBase[static_cast<std::size_t>(number)] != kNone ? kToBase[static_cast<std::size_t>(number)] : -1;
}

std::string merged_name(std::string_view name) {
    std::string out = lower(name);
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    // the same script and animation as THPS2's, under another name
    static constexpr std::array<std::array<std::string_view, 2>, 3> kRenamed = {
        {{"the big hitter ii", "the big hitter"}, {"the fandangle ii", "the fandangle"}, {"1 foot 1 whl. nose man.", "one foot nose man."}}};
    for (const auto& [theirs, ours] : kRenamed) {
        if (out == theirs) {
            return std::string(ours);
        }
    }
    return out;
}

std::vector<std::vector<Binding>> key_streams(const Bytes& tricks, std::size_t characters) {
    try {
        Bytes copy = tricks;
        const TrickDatabase names = TrickDatabase::build(copy);
        const std::size_t table = trick_section_offset(tricks, 0);
        std::vector<std::vector<Binding>> out;
        for (std::size_t c = 0; c < characters; ++c) {
            std::size_t at = u16_at(tricks, table + 2 * c);
            std::vector<Binding> stream;
            while (const std::uint32_t count = u16_at(tricks, at)) {
                if (count > 4 || stream.size() > 100) {
                    throw Damaged("its key streams do not fit");
                }
                Binding binding;
                for (std::uint32_t k = 0; k < count; ++k) {
                    binding.buttons.push_back(static_cast<std::uint16_t>(u16_at(tricks, at + 2 + 2 * k)));
                }
                at += 2 + 2 * count;
                const std::uint32_t source = u16_at(tricks, at);
                binding.special = (u16_at(tricks, at + 2) & kTrickFlagSpecial) != 0;
                at += 4;
                const auto record = std::find_if(names.records().begin(), names.records().end(), [&](const TrickRecord& r) { return r.source == source; });
                if (record != names.records().end()) {   // (a revert is in the list too: the caller's combinations have none for it)
                    binding.trick = merged_name(record->name);
                    stream.push_back(std::move(binding));
                }
            }
            out.push_back(std::move(stream));
        }
        return out;
    } catch (const std::exception&) {
        return {};
    }
}

std::vector<Source> read_sources(const std::function<Bytes(const std::string&)>& read) {
    std::vector<Source> out;
    for (const int game : {3, 4}) {
        const std::string folder = "THPS" + std::to_string(game) + "/tricks/";
        Source source{game, read(folder + "tricks.bin"), read(folder + "sk2anim.psx")};
        if (!source.tricks.empty() && !source.bank.empty()) {
            out.push_back(std::move(source));
        }
    }
    return out;
}

namespace {

// A pivot without THPS4's: the pose THPS2 holds the manual (the nose manual) in, all of it turned round the way and in the frames THPS4's own is, a little slower at both ends
Animation made_pivot(const Bank& bank, bool nose) {
    const std::vector<Frame> held = decode(bank.animations[nose ? 0x29 : 0x28]);
    if (held.empty()) {
        return {};
    }
    const int frames = nose ? 13 : 15, turn = nose ? 1866 : -2555;
    std::vector<Frame> out(static_cast<std::size_t>(frames), held.back());
    for (int f = 0; f < frames; ++f) {
        const double t = static_cast<double>(f) / (frames - 1);
        const int by = static_cast<int>(std::lround(turn * t * t * (3 - 2 * t)));
        for (auto& part : out[static_cast<std::size_t>(f)]) {
            const int yaw = (part[1] + by) & 0xfff;
            part[1] = static_cast<std::int16_t>(yaw >= 0x800 ? yaw - 0x1000 : yaw);
        }
        auto& pelvis = out[static_cast<std::size_t>(f)][0];   // its place goes round too; the others' are counted from it
        const double sine = std::sin(by * std::numbers::pi / 2048), cosine = std::cos(by * std::numbers::pi / 2048), x = pelvis[3], z = pelvis[5];
        pelvis[3] = static_cast<std::int16_t>(std::lround(cosine * x + sine * z));
        pelvis[5] = static_cast<std::int16_t>(std::lround(cosine * z - sine * x));
    }
    return encode(out);
}

}  // namespace

Merged merge(const Bytes& base_tricks, const Bytes& base_bank, const std::vector<Source>& sources, const std::vector<Extra>& extras, std::string& error) {
    error.clear();
    const auto say = [&](const std::string& line) { error += (error.empty() ? "" : "; ") + line; };
    Merged out;
    Bank bank;
    std::vector<Row> rows;
    std::vector<TrickRecord> records;
    try {
        if (base_tricks.size() != kTricksImageSize || trick_image_merged(base_tricks)) {
            throw Damaged("it is not the PC game's");
        }
        Bytes copy = base_tricks;
        records = TrickDatabase::build(copy).records();
        rows = read_rows(base_tricks);
        bank = bank_of(base_bank);
        if (bank.animations.size() != kBaseAnimations) {
            throw Damaged("its animations are not the PC game's");
        }
    } catch (const std::exception& e) {
        say(std::string("THPS2's own: ") + e.what());
        return out;
    }
    std::set<std::string> names;
    for (const TrickRecord& r : records) {
        names.insert(r.name);
    }
    struct Work {
        Bytes image;                    // the base, the header, the scripts
        std::vector<Row> rows;          // the added tricks'
        std::vector<Added> added;
        std::vector<Animation> animations;
        std::vector<std::array<int, 3>> numbers;
    } work;
    work.image = base_tricks;
    put32(work.image, kMergedMagic);
    put32(work.image, 0);   // the size, at the end
    const auto add_rows = [](const std::vector<Row>& from, std::uint16_t source, std::size_t to, Work& w) {
        std::set<std::pair<std::uint16_t, std::uint16_t>> kept;   // a row a combination there; the database needs each kind once
        for (const Row& row : from) {
            if (row.source == source && kept.emplace(row.buttons.back(), row.descriptor).second) {
                w.rows.push_back({row.buttons, static_cast<std::uint16_t>(to), row.descriptor});
            }
        }
    };
    const auto room = [&](const Work& w) {
        if (w.image.size() > 0xe000 || records.size() + w.added.size() > kMergedTrickCapacity) {
            throw Damaged("there is no room for its tricks");
        }
    };
    for (const Source& source : sources) {
        Work next = work;   // all of a source or nothing
        std::set<std::string> now = names;
        try {
            Bytes copy = source.tricks;
            const TrickDatabase theirs = TrickDatabase::build(copy);
            const std::vector<Row> their_rows = read_rows(source.tricks);
            const Bank their_bank = bank_of(source.bank);
            if (their_bank.animations.size() < kToBase.size()) {
                throw Damaged("it has too few animations");
            }
            for (std::size_t k = 0; k < kToBase.size(); ++k) {   // the table above holds for this bank
                if (kToBase[k] != kNone && their_bank.animations[k].frames != bank.animations[kToBase[k]].frames) {
                    throw Damaged(std::format("animation {:#x} is not the one I know", k));
                }
            }
            const auto bring = [&](int number) {
                if (number < 0 || number >= static_cast<int>(their_bank.animations.size())) {
                    throw Damaged(std::format("there is no animation {}", number));
                }
                if (const int ours = base_animation(number); ours >= 0) {
                    return ours;
                }
                for (const auto& [game, own, merged] : next.numbers) {
                    if (own == number && (game == source.game || number < static_cast<int>(kToBase.size()))) {
                        return merged;
                    }
                }
                const int merged = static_cast<int>(kBaseAnimations + next.animations.size());
                next.animations.push_back(their_bank.animations[static_cast<std::size_t>(number)]);
                next.numbers.push_back({source.game, number, merged});
                return merged;
            };
            for (const TrickRecord& trick : theirs.records()) {
                const std::string name = merged_name(trick.name);
                // a sequence ending in the shoulder buttons (16, 17) is the revert: a move, not a trick to put on a button (MOVES.md)
                const bool buttons = std::any_of(their_rows.begin(), their_rows.end(), [&](const Row& row) { return row.source == trick.source && row.buttons.back() <= 12; });
                if (!buttons || now.contains(name)) {
                    continue;
                }
                const std::size_t at = copy_script(source.tricks, trick.source, {bring, "", 0, {}}, next.image);
                add_rows(their_rows, trick.source, at, next);
                next.added.push_back({name, source.game});
                now.insert(name);
                room(next);
            }
            for (const auto& [game, number] : kMoveAnimations) {
                if (game == source.game) {
                    (void)bring(number);
                }
            }
        } catch (const std::exception& e) {
            say(std::format("THPS{}'s tricks: {}", source.game, e.what()));
            continue;
        }
        work = std::move(next);
        names = std::move(now);
        out.games.push_back(source.game);
    }
    for (const Extra& extra : extras) {
        if (names.contains(lower(extra.name)) || std::any_of(extra.also.begin(), extra.also.end(), [&](const std::string& other) { return names.contains(other); })) {
            continue;
        }
        Work next = work;
        try {
            const std::string name = lower(extra.name);
            const auto model = std::find_if(records.begin(), records.end(), [&](const TrickRecord& r) { return r.name == lower(extra.model); });
            if (model == records.end()) {
                throw Damaged("no trick to model it on");
            }
            const auto swap = [&](int number) {
                for (const auto& [ours, instead] : extra.swap) {
                    if (ours == number) {
                        if (decode(instead).empty()) {
                            throw Damaged("its animation cannot be read");
                        }
                        for (std::size_t k = 0; k < next.animations.size(); ++k) {
                            if (next.animations[k] == instead) {
                                return static_cast<int>(kBaseAnimations + k);
                            }
                        }
                        next.animations.push_back(instead);
                        return static_cast<int>(kBaseAnimations + next.animations.size() - 1);
                    }
                }
                for (const Extra::Number& other : extra.numbers) {
                    if (other.command == 0x01 && other.was == number) {
                        return other.now;
                    }
                }
                return number;
            };
            const std::size_t at = copy_script(base_tricks, model->source, {swap, extra.name, extra.points, extra.numbers}, next.image);
            add_rows(rows, model->source, at, next);
            next.added.push_back({name, extra.game});
            room(next);
        } catch (const std::exception& e) {
            say(std::format("{}: {}", extra.name, e.what()));
            continue;
        }
        names.insert(lower(extra.name));
        work = std::move(next);
    }
    if (work.added.empty()) {
        return out;
    }
    for (const auto& [game, number] : kMoveAnimations) {   // the disc is not there
        if (std::none_of(work.numbers.begin(), work.numbers.end(), [&](const auto& n) { return n[0] == game && n[1] == number; })) {
            if (Animation made = made_pivot(bank, number == kMoveAnimations[0][1]); made.frames != 0) {
                work.numbers.push_back({game, number, static_cast<int>(kBaseAnimations + work.animations.size())});
                work.animations.push_back(std::move(made));
            }
        }
    }
    try {
        const std::size_t table = work.image.size();
        rows.insert(rows.end(), work.rows.begin(), work.rows.end());
        for (const Row& row : rows) {
            put16(work.image, static_cast<std::uint32_t>(row.buttons.size()));
            for (const std::uint16_t button : row.buttons) {
                put16(work.image, button);
            }
            put16(work.image, row.source);
            put16(work.image, row.descriptor);
        }
        put32(work.image, 0);
        if (work.image.size() > 0xffff) {
            throw Damaged("it is too large");
        }
        set16(work.image, 2 * static_cast<std::size_t>(kSectionAllTricks), static_cast<std::uint32_t>(table));
        set32(work.image, kTricksImageSize + 4, static_cast<std::uint32_t>(work.image.size()));
        Bytes copy = work.image;   // read as the game will
        const TrickDatabase whole = TrickDatabase::build(copy);
        bool same = whole.count() == records.size() + work.added.size() && std::equal(records.begin(), records.end(), whole.records().begin());
        for (std::size_t k = 0; same && k < work.added.size(); ++k) {
            same = whole.record(static_cast<int>(records.size() + k)).name == work.added[k].name;
        }
        Bank read;
        Bytes file = append_animations(base_bank, work.animations);
        std::string why;
        if (!same || !read_bank(file, read, why) || read.animations.size() != kBaseAnimations + work.animations.size()) {
            throw Damaged("it does not read back " + why);
        }
        out.tricks = std::move(work.image);
        out.bank = std::move(file);
    } catch (const std::exception& e) {
        say(std::string("the merged list: ") + e.what());
        return {};
    }
    out.base_count = records.size();
    out.added = std::move(work.added);
    out.animations = std::move(work.numbers);
    out.hash = 2166136261u;
    for (const Bytes* bytes : {&out.tricks, &out.bank}) {
        for (const std::uint8_t b : *bytes) {
            out.hash = (out.hash ^ b) * 16777619u;
        }
    }
    return out;
}

}  // namespace opentony::runtime::trick_list
