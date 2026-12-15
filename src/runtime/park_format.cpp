#include "park_format.hpp"

#include <cstring>

namespace opentony::runtime::park_format {

namespace {

void put16(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    put16(out, value & 0xffff);
    put16(out, value >> 16);
}

std::uint32_t get16(const std::uint8_t* at) { return at[0] | (at[1] << 8); }
std::uint32_t get32(const std::uint8_t* at) { return get16(at) | (get16(at + 2) << 16); }

void chunk(std::vector<std::uint8_t>& out, const char (&type)[5], const std::vector<std::uint8_t>& data) {
    const std::size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    put32(out, static_cast<std::uint32_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
    std::uint32_t crc = crc32(out.data() + start, 4);
    crc = crc32(data.data(), data.size(), crc);
    put32(out, crc);
}

bool fail(std::string* error, const char* why) {
    if (error != nullptr) {
        *error = why;
    }
    return false;
}

// how many layers a cell keeps in the file: up to the last that holds a piece or a turn (the reader takes the rest as empty)
std::size_t stored(const Cell& cell) {
    std::size_t n = cell.layers.size();
    while (n > 0 && cell.layers[n - 1].piece == 0xffff && cell.layers[n - 1].turn == 0) {
        --n;
    }
    return n;
}

bool read_grid(const std::uint8_t* data, std::size_t size, Park& park, std::string* error) {
    if (size < 8) {
        return fail(error, "GRID too short");
    }
    park.size_index = data[0];
    park.theme = data[1];
    park.width = static_cast<std::uint16_t>(get16(data + 2));
    park.depth = static_cast<std::uint16_t>(get16(data + 4));
    const std::size_t cells = static_cast<std::size_t>(park.width) * park.depth;
    if (park.width == 0 || park.depth == 0 || cells > kMaxCells) {
        return fail(error, "GRID size out of range");
    }
    park.cells.assign(cells, Cell{});
    std::size_t at = 8;
    for (Cell& cell : park.cells) {
        if (at + 2 > size) {
            return fail(error, "GRID cells cut short");
        }
        cell.used = data[at];
        const std::size_t n = data[at + 1];
        at += 2;
        if (n > kMaxLayersStored) {
            return fail(error, "GRID cell stores too many layers");
        }
        if (at + 3 * n > size) {
            return fail(error, "GRID cells cut short");
        }
        cell.layers.resize(n);
        for (Layer& layer : cell.layers) {
            layer.piece = static_cast<std::uint16_t>(get16(data + at));
            layer.turn = data[at + 2];
            if (layer.turn > 3) {
                return fail(error, "GRID turn out of range");
            }
            at += 3;
        }
    }
    if (at != size) {
        return fail(error, "GRID has bytes after its cells");
    }
    return true;
}

}  // namespace

std::uint32_t crc32(const std::uint8_t* data, std::size_t size, std::uint32_t crc) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) != 0 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            }
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (std::size_t i = 0; i < size; ++i) {
        crc = table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    }
    return ~crc;
}

bool is_park(const std::uint8_t* data, std::size_t size) { return size >= kMagic.size() && std::memcmp(data, kMagic.data(), kMagic.size()) == 0; }

std::vector<std::uint8_t> encode(const Park& park) {
    std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
    put16(out, kVersion);
    put16(out, kKindPark);
    put32(out, 0);

    std::vector<std::uint8_t> grid;
    grid.push_back(park.size_index);
    grid.push_back(park.theme);
    put16(grid, park.width);
    put16(grid, park.depth);
    put16(grid, 0);
    for (const Cell& cell : park.cells) {
        const std::size_t n = stored(cell);
        grid.push_back(cell.used);
        grid.push_back(static_cast<std::uint8_t>(n));
        for (std::size_t k = 0; k < n; ++k) {
            put16(grid, cell.layers[k].piece);
            grid.push_back(cell.layers[k].turn);
        }
    }
    chunk(out, "GRID", grid);

    std::vector<std::uint8_t> gaps;
    put16(gaps, static_cast<std::uint32_t>(park.gaps.size()));
    put16(gaps, kGapBytes);
    for (const auto& record : park.gaps) {
        gaps.insert(gaps.end(), record.begin(), record.end());
    }
    chunk(out, "GAPS", gaps);
    chunk(out, "HISC", std::vector<std::uint8_t>(park.scores.begin(), park.scores.end()));
    chunk(out, "END ", {});
    return out;
}

std::optional<Park> decode(const std::uint8_t* data, std::size_t size, std::string* error) {
    if (!is_park(data, size) || size < kHeaderBytes) {
        fail(error, "not a THPSource2 park");
        return std::nullopt;
    }
    if (get16(data + 8) != kVersion || get16(data + 10) != kKindPark) {
        fail(error, "unknown format version or not a park");
        return std::nullopt;
    }
    Park park;
    bool grid = false;
    std::size_t at = kHeaderBytes;
    for (;;) {
        if (at + 12 > size) {
            fail(error, "chunks run past the end");
            return std::nullopt;
        }
        const std::uint8_t* type = data + at;
        const std::uint32_t length = get32(data + at + 4);
        if (length > size - at - 12) {
            fail(error, "chunk runs past the end");
            return std::nullopt;
        }
        const std::uint8_t* body = data + at + 8;
        if (crc32(body, length, crc32(type, 4)) != get32(body + length)) {
            fail(error, "chunk CRC does not match");
            return std::nullopt;
        }
        at += 12 + length;
        if (std::memcmp(type, "END ", 4) == 0) {
            break;
        }
        if (std::memcmp(type, "GRID", 4) == 0) {
            if (grid || !read_grid(body, length, park, error)) {
                if (grid) {
                    fail(error, "two GRID chunks");
                }
                return std::nullopt;
            }
            grid = true;
        } else if (std::memcmp(type, "GAPS", 4) == 0) {
            if (length < 4 || get16(body + 2) != kGapBytes || length != 4 + get16(body) * kGapBytes) {
                fail(error, "GAPS malformed");
                return std::nullopt;
            }
            park.gaps.resize(get16(body));
            for (std::size_t i = 0; i < park.gaps.size(); ++i) {
                std::memcpy(park.gaps[i].data(), body + 4 + i * kGapBytes, kGapBytes);
            }
        } else if (std::memcmp(type, "HISC", 4) == 0) {
            if (length != kScoreBytes) {
                fail(error, "HISC malformed");
                return std::nullopt;
            }
            std::memcpy(park.scores.data(), body, kScoreBytes);
        } else if (type[0] >= 'A' && type[0] <= 'Z') {
            fail(error, "unknown critical chunk");
            return std::nullopt;
        }
    }
    if (!grid) {
        fail(error, "no GRID chunk");
        return std::nullopt;
    }
    return park;
}

std::size_t image_bytes(std::size_t width, std::size_t depth, std::size_t layers, std::size_t gaps) {
    const std::size_t grid = 8 + width * depth * (2 + 3 * layers);
    return kHeaderBytes + (12 + grid) + (12 + 4 + gaps * kGapBytes) + (12 + kScoreBytes) + 12;
}

}  // namespace opentony::runtime::park_format
