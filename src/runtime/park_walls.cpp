#include "park_walls.hpp"

#include <cmath>
#include <cstring>

namespace opentony::runtime::park_walls {

namespace {

constexpr std::size_t kHeader = 12;
constexpr std::size_t kObjectBytes = 36;
constexpr std::size_t kPositionAt = 4;     // three i32, in 4096ths
constexpr std::size_t kModelIndexAt = 22;  // u16

std::uint32_t get32(const std::vector<std::uint8_t>& d, std::size_t at) {
    return d[at] | (d[at + 1] << 8) | (d[at + 2] << 16) | (static_cast<std::uint32_t>(d[at + 3]) << 24);
}

void put32(std::vector<std::uint8_t>& d, std::size_t at, std::uint32_t v) {
    for (int k = 0; k < 4; ++k) {
        d[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (8 * k));
    }
}

void append32(std::vector<std::uint8_t>& d, std::uint32_t v) {
    d.resize(d.size() + 4);
    put32(d, d.size() - 4, v);
}

bool fail(std::string* error, const char* why) {
    if (error != nullptr) {
        *error = why;
    }
    return false;
}

struct Placed {
    std::size_t object;
    std::int64_t x, y, z;     // 4096ths
};

}  // namespace

std::optional<std::vector<std::uint8_t>> expand(const std::vector<std::uint8_t>& s, std::int32_t half, std::int32_t new_half, std::string* error) {
    if (s.size() < kHeader || half <= 0 || new_half < half) {
        fail(error, "not a PSX, or the sizes are wrong");
        return std::nullopt;
    }
    const std::uint32_t version = s[0] | (s[1] << 8);
    const std::uint32_t marker = s[2] | (s[3] << 8);
    const std::size_t tag_offset = get32(s, 4);
    const std::size_t objects = get32(s, 8);
    const std::size_t table = kHeader + objects * kObjectBytes;
    if ((version != 3 && version != 4) || marker != 2 || tag_offset > s.size() || table + 4 > s.size()) {
        fail(error, "unsupported PSX header");
        return std::nullopt;
    }
    const std::size_t models = get32(s, table);
    const std::size_t offsets_end = table + 4 + 4 * models;
    if (models == 0 || models > 0x400 || offsets_end > s.size()) {
        fail(error, "bad model table");
        return std::nullopt;
    }
    std::vector<std::size_t> offsets(models);
    for (std::size_t m = 0; m < models; ++m) {
        offsets[m] = get32(s, table + 4 + 4 * m);
        if (offsets[m] < offsets_end || offsets[m] >= tag_offset || (m > 0 && offsets[m] <= offsets[m - 1])) {
            fail(error, "bad model offsets");
            return std::nullopt;
        }
    }
    // the tags to their 0xffffffff end; then the model names (one u32 a model) and the rest of the file
    std::size_t at = tag_offset;
    for (;;) {
        if (at + 4 > s.size()) {
            fail(error, "tags run past the end");
            return std::nullopt;
        }
        if (get32(s, at) == 0xffffffffu) {
            at += 4;
            break;
        }
        if (at + 8 > s.size()) {
            fail(error, "tags run past the end");
            return std::nullopt;
        }
        at += 8 + get32(s, at + 4);
    }
    const std::size_t post = at;
    if (post + 4 * models > s.size()) {
        fail(error, "no model names");
        return std::nullopt;
    }
    for (std::size_t o = 0; o < objects; ++o) {
        const std::size_t base = kHeader + o * kObjectBytes;
        if (static_cast<std::size_t>(s[base + kModelIndexAt] | (s[base + kModelIndexAt + 1] << 8)) >= models) {
            fail(error, "an object names no model");
            return std::nullopt;
        }
    }

    // the copies
    const std::int32_t n = static_cast<std::int32_t>(std::ceil(static_cast<double>(new_half) / half - 1e-9));
    std::vector<std::int64_t> centre(static_cast<std::size_t>(n));
    for (std::int32_t i = 0; i < n; ++i) {
        centre[static_cast<std::size_t>(i)] =
            n == 1 ? 0 : std::llround(-static_cast<double>(new_half) + half + i * (2.0 * new_half - 2.0 * half) / (n - 1));
    }
    const bool overlap = static_cast<std::int64_t>(n) * 2 * half > 2LL * new_half;
    const std::int64_t edge = (static_cast<std::int64_t>(half) * 9) / 10;
    std::vector<Placed> placed;
    for (std::size_t o = 0; o < objects; ++o) {
        const std::size_t base = kHeader + o * kObjectBytes;
        const std::int64_t x = static_cast<std::int32_t>(get32(s, base + kPositionAt));
        const std::int64_t y = static_cast<std::int32_t>(get32(s, base + kPositionAt + 4));
        const std::int64_t z = static_cast<std::int32_t>(get32(s, base + kPositionAt + 8));
        const int sx = x >= edge * 4096 ? 1 : (x <= -edge * 4096 ? -1 : 0);
        const int sz = z >= edge * 4096 ? 1 : (z <= -edge * 4096 ? -1 : 0);
        for (std::int32_t i = 0; i < n; ++i) {
            if ((sx < 0 && i != 0) || (sx > 0 && i != n - 1)) {
                continue;
            }
            for (std::int32_t j = 0; j < n; ++j) {
                if ((sz < 0 && j != 0) || (sz > 0 && j != n - 1)) {
                    continue;
                }
                Placed p{o, x + centre[static_cast<std::size_t>(i)] * 4096, y, z + centre[static_cast<std::size_t>(j)] * 4096};
                if (overlap) {
                    if (sx != 0 && sz == 0) {
                        p.x += sx * 2 * j * 4096;          // copies along an x edge differ in j
                    } else if (sz != 0 && sx == 0) {
                        p.z += sz * 2 * i * 4096;
                    } else if (sx == 0 && sz == 0) {
                        p.y -= 2 * (i * n + j) * 4096;     // up (y is down)
                    }
                }
                placed.push_back(p);
            }
        }
    }

    // the file: header, objects, model table, the bytes between the table and the first model, a model per object, the tags, the names, the rest
    std::vector<std::uint8_t> out(kHeader);
    std::memcpy(out.data(), s.data(), 4);
    put32(out, 8, static_cast<std::uint32_t>(placed.size()));
    for (std::size_t k = 0; k < placed.size(); ++k) {
        const std::size_t base = kHeader + placed[k].object * kObjectBytes;
        const std::size_t start = out.size();
        out.insert(out.end(), s.begin() + static_cast<std::ptrdiff_t>(base), s.begin() + static_cast<std::ptrdiff_t>(base + kObjectBytes));
        put32(out, start + kPositionAt, static_cast<std::uint32_t>(placed[k].x));
        put32(out, start + kPositionAt + 4, static_cast<std::uint32_t>(placed[k].y));
        put32(out, start + kPositionAt + 8, static_cast<std::uint32_t>(placed[k].z));
        out[start + kModelIndexAt] = static_cast<std::uint8_t>(k);
        out[start + kModelIndexAt + 1] = static_cast<std::uint8_t>(k >> 8);
    }
    append32(out, static_cast<std::uint32_t>(placed.size()));
    const std::size_t new_offsets = out.size();
    out.resize(out.size() + 4 * placed.size());
    out.insert(out.end(), s.begin() + static_cast<std::ptrdiff_t>(offsets_end), s.begin() + static_cast<std::ptrdiff_t>(offsets[0]));
    for (std::size_t k = 0; k < placed.size(); ++k) {
        const std::size_t m = s[kHeader + placed[k].object * kObjectBytes + kModelIndexAt] | (s[kHeader + placed[k].object * kObjectBytes + kModelIndexAt + 1] << 8);
        const std::size_t end = m + 1 < models ? offsets[m + 1] : tag_offset;
        put32(out, new_offsets + 4 * k, static_cast<std::uint32_t>(out.size()));
        out.insert(out.end(), s.begin() + static_cast<std::ptrdiff_t>(offsets[m]), s.begin() + static_cast<std::ptrdiff_t>(end));
    }
    put32(out, 4, static_cast<std::uint32_t>(out.size()));
    out.insert(out.end(), s.begin() + static_cast<std::ptrdiff_t>(tag_offset), s.begin() + static_cast<std::ptrdiff_t>(post));
    for (const Placed& p : placed) {
        const std::size_t m = s[kHeader + p.object * kObjectBytes + kModelIndexAt] | (s[kHeader + p.object * kObjectBytes + kModelIndexAt + 1] << 8);
        append32(out, get32(s, post + 4 * m));
    }
    out.insert(out.end(), s.begin() + static_cast<std::ptrdiff_t>(post + 4 * models), s.end());
    return out;
}

}  // namespace opentony::runtime::park_walls
