#include "host_options.hpp"
#include "auto_views.hpp"
#include "level_gen.hpp"
#include "park_extended.hpp"

#include <cstdio>
#include <cstring>

namespace opentony::runtime::levelgen {

using namespace opentony::runtime::autoviews;

namespace {
constexpr std::uint32_t kMagicOld = 0x4e24;
constexpr std::uint32_t kMagicCurrent = 0x4e25;
constexpr std::uint32_t kMsgBadFile = 0x0052ad38;
constexpr std::uint32_t kMsgCurrentVersion = 0x0052ad20;
constexpr std::uint32_t kMsgFileVersion = 0x0052ad04;
constexpr std::uint32_t kMsgOutdated = 0x0052acb8;
constexpr std::uint32_t kMsgMustSave = 0x0052ac7c;
constexpr std::uint32_t kTrailingEnd = 0x0056a23c;
constexpr std::uint32_t kAaa = 0x00414141;           // "AAA" and its terminator
}  // namespace

// ---- THPSource2's park format (park_format.hpp), the extended editor's only --------------------------------------------------

// A gap item from its 0x24-byte record as a current retail .prk keeps it (parse_buffer's loop, read from the host's bytes)
void LevelGen::item_from_record(const std::uint8_t* d, std::uint32_t item) {
    std::uint32_t low = d[6] | (d[7] << 8);
    std::uint32_t high = d[8] | (d[9] << 8);
    for (std::uint32_t end = 0; end < 2; ++end) {
        set_byte_at(m_, item + end, d[end]);
        set_byte_at(m_, item + 2 + end, d[2 + end]);
        set_byte_at(m_, item + 4 + end, d[4 + end]);
        set_byte_at(m_, item + 8 + end, low & 0xf);
        low >>= 4;
        set_byte_at(m_, item + 0xa + end, low & 0xf);
        low >>= 4;
        set_byte_at(m_, item + 6 + end, high & 3);
        high >>= 2;
    }
    set_byte_at(m_, item + 0xc, high);
    set_word_at(m_, item + 0x28, d[10]);
    const auto* name = reinterpret_cast<const char*>(d + 11);
    put_string(item + 0xd, std::string(name, strnlen(name, park_format::kGapBytes - 11)));
}

// ...and back (serialize_buffer's loop, into the host's bytes; the name is cut to fit the record)
void LevelGen::item_to_record(std::uint32_t item, std::uint8_t* d) {
    std::memset(d, 0, park_format::kGapBytes);
    std::uint32_t low = 0;
    std::uint32_t high = 0;
    for (std::uint32_t end = 0; end < 2; ++end) {
        d[end] = static_cast<std::uint8_t>(byte_at(m_, item + end));
        d[2 + end] = static_cast<std::uint8_t>(byte_at(m_, item + 2 + end));
        d[4 + end] = static_cast<std::uint8_t>(byte_at(m_, item + 4 + end));
        const std::uint32_t pair = ((byte_at(m_, item + 0xa + end) & 0xfu) << 4) + (byte_at(m_, item + 8 + end) & 0xfu);
        low |= pair << (8 * end);
        high |= static_cast<std::uint32_t>(byte_at(m_, item + 6 + end) & 3) << (2 * end);
    }
    high |= static_cast<std::uint32_t>(byte_at(m_, item + 0xc)) << 4;
    d[6] = static_cast<std::uint8_t>(low);
    d[7] = static_cast<std::uint8_t>(low >> 8);
    d[8] = static_cast<std::uint8_t>(high);
    d[9] = static_cast<std::uint8_t>(high >> 8);
    d[10] = static_cast<std::uint8_t>(byte_at(m_, item + 0x28));
    // (a name may be longer than the record keeps, as some of the disc's parks have: read as bytes, not as a string that must end)
    const std::vector<std::uint8_t> name = m_.bytes(item + 0xd, park_format::kGapBytes - 12);
    std::memcpy(d + 11, name.data(), strnlen(reinterpret_cast<const char*>(name.data()), name.size()));
}

// An item nothing uses, under the name a new one starts with
void LevelGen::free_item(std::uint32_t index) {
    const std::uint32_t item = global_word(m_, kItems) + index * kItemBytes;
    set_byte_at(m_, item + 0xc, 0x80);
    put_string(item + 0xd, "Gap " + std::to_string(index + 1));
    set_word_at(m_, item + 0x28, 0);
}

// The park in THPSource2's format at `buffer` into the cells, the items and the score table; false (and the reason logged) when the file is damaged or holds
// what this editor cannot: then nothing has been written.
bool LevelGen::parse_park_file(std::uint32_t buffer, std::uint32_t out) {
    const auto read = [&](std::size_t at, std::uint8_t* to, std::size_t n) {
        const std::vector<std::uint8_t> bytes = m_.bytes(buffer + static_cast<std::uint32_t>(at), n);
        std::memcpy(to, bytes.data(), n);
    };
    const std::size_t length = park_format::file_length(read, park_extended::image_bytes());
    std::string error = "no END chunk within the buffer";
    std::optional<park_format::Park> park;
    if (length != 0) {
        const std::vector<std::uint8_t> bytes = m_.bytes(buffer, length);
        park = park_format::decode(bytes.data(), bytes.size(), &error);
    }
    const park_extended::CellLayout layout = park_extended::cell_layout();
    if (park) {
        if (park->size_index >= park_extended::size_count() || std::pair<std::uint32_t, std::uint32_t>(park->width, park->depth) != park_extended::grid_size(m_, park->size_index)) {
            error = "park size not offered";
            park.reset();
        } else if (park->gaps.size() > park_extended::item_records()) {
            error = "more gaps than the editor keeps";
            park.reset();
        } else {
            for (const park_format::Cell& cell : park->cells) {
                bool fits = cell.used <= layout.layers;
                for (std::size_t k = layout.layers; k < cell.layers.size(); ++k) {
                    fits = fits && cell.layers[k].piece == 0xffff;
                }
                if (!fits) {
                    error = "a cell stacks more layers than the editor keeps";
                    park.reset();
                    break;
                }
            }
        }
    }
    if (!park) {
        std::fprintf(stderr, "park: not loaded: %s\n", error.c_str());
        return false;
    }
    set_word_at(m_, out, park->size_index);
    set_word_at(m_, out + 4, park->theme);
    std::uint32_t cell = word_at(m_, global_word(m_, kRows));
    for (const park_format::Cell& source : park->cells) {
        for (std::uint32_t k = 0; k < layout.layers; ++k) {
            const park_format::Layer layer = k < source.layers.size() ? source.layers[k] : park_format::Layer{};
            set_half_at(m_, cell + 2 * k, layer.piece == 0xffff ? 0xffffu : static_cast<std::uint32_t>(g_.piece_translate(layer.piece)));
            set_byte_at(m_, cell + layout.turns + k, layer.turn);
        }
        set_byte_at(m_, cell + layout.used, source.used);
        cell += layout.stride;
    }
    for (std::uint32_t i = 0; i < park_extended::item_records(); ++i) {
        const std::uint32_t item = global_word(m_, kItems) + i * kItemBytes;
        if (i < park->gaps.size()) {
            item_from_record(park->gaps[i].data(), item);
        } else {
            free_item(i);
        }
    }
    for (std::uint32_t j = 0; j < 8; ++j) {
        const std::uint8_t* record = park->scores.data() + 8 * j;
        const bool initials = record[0] != 0 && record[1] != 0 && record[2] != 0 && record[3] == 0;
        set_word_at(m_, kTrailing + 8 * j, initials ? (record[0] | (record[1] << 8) | (record[2] << 16)) : kAaa);
        set_word_at(m_, kTrailing + 8 * j + 4, initials ? (record[4] | (record[5] << 8) | (record[6] << 16) | (static_cast<std::uint32_t>(record[7]) << 24)) : 0);
    }
    return true;
}

// The cells, items and score table in THPSource2's format, into a new buffer (rounded to 128 bytes, as the save layer wants); its address goes to `out`
std::uint32_t LevelGen::serialize_park_file(std::uint32_t out) {
    const park_extended::CellLayout layout = park_extended::cell_layout();
    park_format::Park park;
    park.size_index = static_cast<std::uint8_t>(global_word(m_, kVersion));
    park.theme = static_cast<std::uint8_t>(global_word(m_, kTheme));
    park.width = static_cast<std::uint16_t>(global_int(m_, kGridW));
    park.depth = static_cast<std::uint16_t>(global_int(m_, kGridD));
    park.cells.resize(static_cast<std::size_t>(park.width) * park.depth);
    std::uint32_t cell = word_at(m_, global_word(m_, kRows));
    for (park_format::Cell& target : park.cells) {
        target.used = static_cast<std::uint8_t>(byte_at(m_, cell + layout.used));
        target.layers.resize(layout.layers);
        for (std::uint32_t k = 0; k < layout.layers; ++k) {
            const std::uint32_t reference = half_at(m_, cell + 2 * k);
            target.layers[k].piece = reference == 0xffff ? 0xffff : static_cast<std::uint16_t>(g_.piece_list_index(static_cast<std::uint32_t>(short_at(m_, cell + 2 * k))));
            target.layers[k].turn = static_cast<std::uint8_t>(byte_at(m_, cell + layout.turns + k) & 3);
        }
        cell += layout.stride;
    }
    // (a park that uses no more than retail's ten is written with ten, which the versions before 1.3 read too)
    std::uint32_t items = park_extended::item_records();
    while (items > park_extended::kRetailItems && (byte_at(m_, global_word(m_, kItems) + (items - 1) * kItemBytes + 0xc) & 0x80) != 0) {
        --items;
    }
    park.gaps.resize(items);
    for (std::uint32_t i = 0; i < items; ++i) {
        const std::uint32_t item = global_word(m_, kItems) + i * kItemBytes;
        if (byte_at(m_, item + 0xc) == 0x81) {
            set_byte_at(m_, item + 0xc, 0x80);
        }
        item_to_record(item, park.gaps[i].data());
    }
    for (std::uint32_t j = 0; j < 8; ++j) {
        for (std::uint32_t b = 0; b < 8; ++b) {
            park.scores[8 * j + b] = static_cast<std::uint8_t>(byte_at(m_, kTrailing + 8 * j + b));
        }
    }
    const std::vector<std::uint8_t> bytes = park_format::encode(park);
    const std::uint32_t size = (static_cast<std::uint32_t>(bytes.size()) + 0x7f) & 0xffffff80u;
    s_.note("alloc", {size, 1, 1, 0});
    const std::uint32_t buffer = static_cast<std::uint32_t>(s_.value("alloc"));
    set_word_at(m_, out, buffer);
    m_.write(buffer, bytes);
    m_.fill(buffer + static_cast<std::uint32_t>(bytes.size()), 0, size - bytes.size());
    return size;
}

// 0x0043c050: a PRK buffer into the generator's cells and item records. The header is the magic (0x4e25 current, 0x4e24 older), the park version (which gives the size) and
// the theme; then eight bytes per cell, ten items of 0x24 bytes, and eight records of the trailing table. The older file keeps the item byte one earlier and its marker
// byte whole; its trailing table is taken as it is. A trailing record whose text is not three characters long is replaced by "AAA".
void LevelGen::parse_buffer(std::uint32_t buffer, std::uint32_t out) {
    if (park_extended::on()) {
        const std::vector<std::uint8_t> head = m_.bytes(buffer, park_format::kMagic.size());
        if (park_format::is_park(head.data(), head.size())) {
            if (!parse_park_file(buffer, out)) {
                // (the load put the file over the cells: the park is emptied rather than left as the file's bytes)
                init_statics(1);
                log(kMsgBadFile);
                set_word_at(m_, out, global_word(m_, kVersion));
                set_word_at(m_, out + 4, global_word(m_, kTheme));
                s_.check(false, kMsgVersion);
            }
            return;
        }
    }
    const std::uint32_t base = word_at(m_, global_word(m_, kRows));
    const std::uint32_t magic = word_at(m_, buffer);
    if (s_.live() && host_options().retail_fixes && ((magic != kMagicOld && magic != kMagicCurrent) || word_at(m_, buffer + 4) >= 5)) {
        // retail_fixes: not a park, or a size retail's table of five does not have (retail reads past the table): the park is emptied, not left as the file's bytes
        init_statics(1);
        log(kMsgBadFile);
        set_word_at(m_, out, global_word(m_, kVersion));
        set_word_at(m_, out + 4, global_word(m_, kTheme));
        return;
    }
    if (magic != kMagicOld && magic != kMagicCurrent) {
        log(kMsgBadFile);
        log(kMsgCurrentVersion);
        log(kMsgFileVersion);
        set_word_at(m_, out + 4, global_word(m_, kTheme));
        s_.check(false, kMsgVersion);
        return;
    }
    const bool older = magic == kMagicOld;
    if (older) {
        log(kMsgOutdated);
        log(kMsgMustSave);
        log(kMsgCurrentVersion);
        log(kMsgFileVersion);
    }
    const std::uint32_t version = word_at(m_, buffer + 4);
    set_word_at(m_, out, version);
    set_word_at(m_, out + 4, word_at(m_, buffer + 8));
    std::uint32_t disk = buffer + 12;
    const park_extended::CellLayout layout = park_extended::cell_layout();
    const std::int32_t cells = static_cast<std::int32_t>(word_at(m_, kVersionTable + version * 8 + 4) * word_at(m_, kVersionTable + version * 8));
    for (std::int32_t c = 0; c < cells; ++c) {
        const std::uint32_t cell = park_extended::cell_at(base, static_cast<std::uint32_t>(c));
        std::uint32_t packed = half_at(m_, disk + 6);
        set_byte_at(m_, cell + layout.used, packed & 7);
        packed >>= 3;
        for (std::uint32_t k = 5; k < layout.layers; ++k) {       // (the file has five layers a cell)
            set_half_at(m_, cell + 2 * k, 0xffff);
            set_byte_at(m_, cell + layout.turns + k, 0);
        }
        for (std::uint32_t k = 0; k < 5; ++k) {
            const std::uint32_t reference = byte_at(m_, disk + k);
            if (reference == 0xff) {
                set_half_at(m_, cell + 2 * k, 0xffff);
            } else {
                set_half_at(m_, cell + 2 * k, static_cast<std::uint32_t>(g_.piece_translate(reference)));
            }
            set_byte_at(m_, cell + layout.turns + k, packed & 3);
            packed = (packed & 0xffff) >> 2;
        }
        disk += 8;
    }
    for (std::uint32_t i = park_extended::kRetailItems; i < park_extended::item_records(); ++i) {       // (the file has ten)
        free_item(i);
    }
    for (std::uint32_t offset = 0; offset < park_extended::kRetailItems * kItemBytes; offset += kItemBytes) {
        const std::uint32_t item = global_word(m_, kItems) + offset;
        std::uint32_t low = half_at(m_, disk + 6);
        std::uint32_t high = older ? byte_at(m_, disk + 8) : half_at(m_, disk + 8);
        for (std::uint32_t end = 0; end < 2; ++end) {
            set_byte_at(m_, item + end, byte_at(m_, disk + end));
            set_byte_at(m_, item + 2 + end, byte_at(m_, disk + 2 + end));
            set_byte_at(m_, item + 4 + end, byte_at(m_, disk + 4 + end));
            set_byte_at(m_, item + 8 + end, low & 0xf);
            low = (low & 0xffff) >> 4;
            set_byte_at(m_, item + 0xa + end, low & 0xf);
            low = (low & 0xffff) >> 4;
            set_byte_at(m_, item + 6 + end, high & 3);
            high = older ? (high & 0xff) >> 2 : (high & 0xffff) >> 2;
        }
        set_byte_at(m_, item + 0xc, high);
        set_word_at(m_, item + 0x28, byte_at(m_, disk + (older ? 9 : 10)));
        put_string(item + 0xd, m_.cstring(disk + (older ? 10 : 11)));
        disk += 0x24;
    }
    for (std::uint32_t at = kTrailing; at < kTrailingEnd; at += 8) {
        if (!older) {
            std::uint32_t length = 0;
            while (byte_at(m_, disk + length) != 0) {
                ++length;
            }
            if (length != 3) {
                set_word_at(m_, disk, kAaa);
                set_word_at(m_, disk + 4, 0);
            }
        }
        set_word_at(m_, at, word_at(m_, disk));
        set_word_at(m_, at + 4, word_at(m_, disk + 4));
        disk += 8;
    }
}

// 0x0043c480: the generator's cells and items into a new PRK buffer (current format, 0x4e25); the buffer's address is stored at `out`, its size is returned. A cell's
// pieces are written as their position in the list of listed pieces (0xff: none); an item still carrying the disabled marker 0x81 is written as free (0x80).
std::uint32_t LevelGen::serialize_buffer(std::uint32_t out) {
    if (park_extended::on()) {
        return serialize_park_file(out);
    }
    std::uint32_t cells = static_cast<std::uint32_t>(global_int(m_, kGridD) * global_int(m_, kGridW));
    const std::uint32_t base = word_at(m_, global_word(m_, kRows));
    const std::uint32_t size = (cells * 8 + 0x22f) & 0xffffff80;
    s_.note("alloc", {size, 1, 1, 0});
    const std::uint32_t buffer = static_cast<std::uint32_t>(s_.value("alloc"));
    set_word_at(m_, out, buffer);
    set_word_at(m_, buffer, kMagicCurrent);
    set_word_at(m_, buffer + 4, global_word(m_, kVersion));
    set_word_at(m_, buffer + 8, global_word(m_, kTheme));
    std::uint32_t disk = buffer + 12;
    std::uint32_t cell = base;
    for (; static_cast<std::int32_t>(cells) > 0; --cells) {
        std::uint32_t packed = 0;
        for (std::uint32_t k = 0; k < 5; ++k) {
            const std::uint32_t reference = half_at(m_, cell + 2 * k);
            if (reference == 0xffff) {
                set_byte_at(m_, disk + k, 0xff);
            } else {
                set_byte_at(m_, disk + k, g_.piece_list_index(static_cast<std::uint32_t>(short_at(m_, cell + 2 * k))));
            }
            packed |= static_cast<std::uint32_t>(byte_at(m_, cell + 0xa + k)) << (2 * k);
        }
        set_half_at(m_, disk + 6, (packed << 3) | byte_at(m_, cell + 0xf));
        cell += 0x10;
        disk += 8;
    }
    for (std::uint32_t offset = 0; offset < park_extended::kRetailItems * kItemBytes; offset += kItemBytes) {
        if (byte_at(m_, global_word(m_, kItems) + offset + 0xc) == 0x81) {
            set_byte_at(m_, global_word(m_, kItems) + offset + 0xc, 0x80);
        }
        const std::uint32_t item = global_word(m_, kItems) + offset;
        std::uint32_t low = 0;
        std::uint32_t high = 0;
        for (std::uint32_t end = 0; end < 2; ++end) {
            set_byte_at(m_, disk + end, byte_at(m_, item + end));
            set_byte_at(m_, disk + 2 + end, byte_at(m_, item + 2 + end));
            set_byte_at(m_, disk + 4 + end, byte_at(m_, item + 4 + end));
            const std::uint32_t pair = ((byte_at(m_, item + 0xa + end) & 0xfu) << 4) + (byte_at(m_, item + 8 + end) & 0xfu);
            low |= pair << (8 * end);
            high |= static_cast<std::uint32_t>(byte_at(m_, item + 6 + end) & 3) << (2 * end);
        }
        set_half_at(m_, disk + 6, low);
        set_half_at(m_, disk + 8, high | (static_cast<std::uint32_t>(byte_at(m_, item + 0xc)) << 4));
        set_byte_at(m_, disk + 0xa, byte_at(m_, item + 0x28));
        put_string(disk + 0xb, m_.cstring(item + 0xd));
        disk += 0x24;
    }
    for (std::uint32_t at = kTrailing; at < kTrailingEnd; at += 8) {
        set_word_at(m_, disk, word_at(m_, at));
        set_word_at(m_, disk + 4, word_at(m_, at + 4));
        disk += 8;
    }
    return size;
}

// 0x0043c6b0: after a park is loaded under a theme, every piece reference of every cell is turned from its position in the list of listed pieces into the library slot of
// that theme (the list index first, then the theme's piece tables are set up and the references are translated).
void LevelGen::translate_references(std::uint32_t theme) {
    const std::int32_t cells = global_int(m_, kGridD) * global_int(m_, kGridW);
    const park_extended::CellLayout layout = park_extended::cell_layout();
    std::uint32_t cell = word_at(m_, global_word(m_, kRows));
    for (std::int32_t c = 0; c < cells; ++c, cell += layout.stride) {
        for (std::uint32_t k = 0; k < byte_at(m_, cell + layout.used); ++k) {
            const std::uint32_t at = cell + 2 * k;
            if (half_at(m_, at) != 0xffff) {
                set_half_at(m_, at, g_.piece_list_index(static_cast<std::uint32_t>(short_at(m_, at))));
            }
        }
    }
    g_.pieces_setup(theme);
    cell = word_at(m_, global_word(m_, kRows));
    for (std::int32_t c = 0; c < cells; ++c, cell += layout.stride) {
        for (std::uint32_t k = 0; k < byte_at(m_, cell + layout.used); ++k) {
            const std::uint32_t at = cell + 2 * k;
            if (half_at(m_, at) != 0xffff) {
                set_half_at(m_, at, static_cast<std::uint32_t>(g_.piece_translate(static_cast<std::uint32_t>(short_at(m_, at)))));
            }
        }
    }
}

}  // namespace opentony::runtime::levelgen
