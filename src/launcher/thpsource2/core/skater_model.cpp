#include "skater_model.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>

#include "deck_library.hpp"
#include "runtime/new_skaters.hpp"
#include "runtime/style_models.hpp"
#include "runtime/wide_face.hpp"

namespace fs = std::filesystem;

namespace thpsource2 {

namespace {

// THPS2's models by skater row and style (THawk2.exe's skater table, 0x0053a3b8, 0x170 a row); none for the created skaters
constexpr std::array<std::array<const char*, 4>, 20> kOwnModels{{
    {"hawk2", "hawk2b", "secret4", nullptr},
    {"burnq2", "burnq2b", nullptr, nullptr},
    {"cab", "cab2b", nullptr, nullptr},
    {"campb2", "campb2b", nullptr, nullptr},
    {"glif2", "glif2b", nullptr, nullptr},
    {"koston", "koston2b", nullptr, nullptr},
    {"lasek2", "lasek2b", nullptr, nullptr},
    {"mullen", "mullen2b", nullptr, nullptr},
    {"muska2", "muska2b", nullptr, nullptr},
    {"rynld2", "rynld2b", nullptr, nullptr},
    {"rowley2", "rowley2b", nullptr, nullptr},
    {"steam2", "steam2b", nullptr, nullptr},
    {"thomas2", "thomas2b", nullptr, nullptr},
    {}, {}, {}, {},
    {"secret1", "secret1b", nullptr, nullptr},
    {"secret2", "secret2b", nullptr, nullptr},
    {"secret3", "secret3b", "secret3c", "secret3d"},
}};

fs::path model_in(const fs::path& folder, const std::string& model) {
    std::string upper = model;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    std::error_code error;
    for (const std::string& name : {model + ".psx", upper + ".PSX"}) {
        if (fs::is_regular_file(folder / name, error)) {
            return folder / name;
        }
    }
    return {};
}

// Reads past the end give 0 and set `bad`
struct Bytes {
    const std::vector<std::uint8_t>& b;
    bool bad = false;
    std::uint32_t u8(std::size_t at) {
        if (at >= b.size()) {
            bad = true;
            return 0;
        }
        return b[at];
    }
    std::uint32_t u16(std::size_t at) { return u8(at) | u8(at + 1) << 8; }
    std::uint32_t u32(std::size_t at) { return u16(at) | u16(at + 2) << 16; }
    int s16(std::size_t at) { return static_cast<std::int16_t>(u16(at)); }
    int s32(std::size_t at) { return static_cast<std::int32_t>(u32(at)); }
};

struct Point {
    float x = 0, y = 0, z = 0;
};
struct Texture {
    int width = 0, height = 0;
    std::vector<std::uint16_t> pixels;
};
struct Corner {
    Point at;
    float u = 0, v = 0;
};
struct Triangle {
    std::array<Corner, 3> corners;
    std::uint32_t texture = 0;
    bool repeats = false;   // the texture goes on past its edges
};

namespace wide = opentony::runtime::wide_face;
constexpr std::uint32_t kMaxParts = 64, kMaxTextures = 256;
constexpr std::uint16_t kSeeThrough = 0x7c1f;   // the textures' magenta

bool read_textures(Bytes& f, std::uint32_t parts, std::map<std::uint32_t, Texture>& out) {
    std::size_t at = f.u32(4);
    for (std::uint32_t tag = f.u32(at); tag != 0xffffffff; tag = f.u32(at)) {   // the tags, each with its size, up to -1
        at += 8 + static_cast<std::size_t>(f.u32(at + 4));
        if (f.bad) {
            return false;
        }
    }
    at += 4 + 4 * static_cast<std::size_t>(parts);   // the models' names
    at += 4 + 4 * static_cast<std::size_t>(f.u32(at));   // the textures' names
    std::map<std::uint32_t, std::size_t> palettes[2];
    for (int k = 0; k < 2; ++k) {
        const std::size_t size = k == 0 ? 36 : 516;   // a name and 16 or 256 colours
        const std::uint32_t count = f.u32(at);
        at += 4;
        if (f.bad || count > kMaxTextures) {
            return false;
        }
        for (std::uint32_t p = 0; p < count; ++p, at += size) {
            palettes[k][f.u32(at)] = at + 4;
        }
    }
    const std::uint32_t count = f.u32(at);
    if (f.bad || count > kMaxTextures) {
        return false;
    }
    for (std::uint32_t t = 0; t < count; ++t) {
        const std::size_t head = f.u32(at + 4 + 4 * static_cast<std::size_t>(t));
        const std::uint32_t colours = f.u32(head + 4), palette = f.u32(head + 8), name = f.u32(head + 12);
        const int width = static_cast<int>(f.u16(head + 16)), height = static_cast<int>(f.u16(head + 18));
        if (f.bad || width == 0 || height == 0 || width > 256 || height > 256 || (colours != 16 && colours != 256)) {
            return false;
        }
        const auto& set = palettes[colours == 16 ? 0 : 1];
        const auto found = set.find(palette);
        if (found == set.end()) {
            return false;
        }
        Texture& texture = out[name];   // (faces name a texture by its name's place, not by its own)
        texture = {width, height, std::vector<std::uint16_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height))};
        const int row = colours == 16 ? ((width + 3) & ~3) / 2 : (width + 1) & ~1;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const std::size_t from = head + 20 + static_cast<std::size_t>(y * row + (colours == 16 ? x / 2 : x));
                const std::uint32_t byte = f.u8(from);
                const std::uint32_t index = colours == 256 ? byte : (x & 1) != 0 ? byte >> 4 : byte & 15;
                texture.pixels[static_cast<std::size_t>(y * width + x)] = static_cast<std::uint16_t>(f.u16(found->second + 2 * index) & 0x7fff);
            }
        }
        if (f.bad) {
            return false;
        }
    }
    return true;
}

// Which parts are the skateboard, by their shape (their order and names differ from file to file): the board is long and flat, its wheels lie under it on both sides of
// the middle, where a shoe is on one. THPS1's Muska has both pairs of wheels in one part
std::vector<bool> board_parts(const std::vector<std::vector<Point>>& places) {
    std::vector<std::array<Point, 2>> box;
    for (const auto& part : places) {
        Point low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
        for (const Point& p : part) {
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
        box.push_back({low, high});
    }
    std::vector<bool> out(places.size(), false);
    const auto board = std::find_if(box.begin(), box.end(), [](const auto& b) { return b[1].z - b[0].z > 80.0f && b[1].y - b[0].y < 12.0f; });
    if (board == box.end()) {
        return out;
    }
    for (std::size_t k = 0; k < box.size(); ++k) {
        const auto& [low, high] = box[k];
        out[k] = &box[k] == &*board || (low.y > (*board)[0].y + 4.0f && low.x < -6.0f && high.x > 6.0f);
    }
    return out;
}

bool read_model(const std::vector<std::uint8_t>& file, std::vector<Triangle>& triangles, std::map<std::uint32_t, Texture>& textures) {
    Bytes f{file};
    const std::uint32_t parts = f.u32(8);
    if (f.u16(0) != 4 || f.u16(2) != 2 || parts == 0 || parts > kMaxParts) {
        return false;
    }
    const std::size_t table = 12 + 36 * static_cast<std::size_t>(parts);
    if (f.u32(table) != parts || !read_textures(f, parts, textures)) {   // part k of the skater is model k
        return false;
    }
    // A vertex with flag 1 goes in a list all parts share, in the file's order; one with flag 2 is entry `y` of it. Parts name vertices of later ones: the places first
    std::vector<std::vector<Point>> places(parts);
    std::vector<std::array<std::size_t, 3>> references;
    std::vector<Point> shared;
    for (std::uint32_t k = 0; k < parts; ++k) {
        const std::size_t object = 12 + 36 * static_cast<std::size_t>(k), model = f.u32(table + 4 + 4 * static_cast<std::size_t>(k));
        const Point hangs{static_cast<float>(f.s32(object + 4)) / 4096.0f, static_cast<float>(f.s32(object + 8)) / 4096.0f, static_cast<float>(f.s32(object + 12)) / 4096.0f};
        const std::uint32_t count = f.u16(model + 2);
        if (f.bad) {
            return false;
        }
        for (std::uint32_t v = 0; v < count; ++v) {
            const std::size_t at = model + 28 + 8 * static_cast<std::size_t>(v);
            const std::uint32_t flags = f.u16(at + 6);
            const Point p{hangs.x + static_cast<float>(f.s16(at)) / 16.0f, hangs.y + static_cast<float>(f.s16(at + 2)) / 16.0f, hangs.z + static_cast<float>(f.s16(at + 4)) / 16.0f};
            if ((flags & 2) != 0) {
                references.push_back({k, v, f.u16(at + 2)});
            } else if ((flags & 1) != 0) {
                shared.push_back(p);
            }
            places[k].push_back(p);
        }
        if (f.bad) {
            return false;
        }
    }
    for (const auto& [part, vertex, entry] : references) {
        if (entry >= shared.size()) {
            return false;
        }
        places[part][vertex] = shared[entry];
    }
    const std::vector<bool> board = board_parts(places);
    for (std::uint32_t k = 0; k < parts; ++k) {
        if (board[k]) {
            continue;
        }
        const std::size_t model = f.u32(table + 4 + 4 * static_cast<std::size_t>(k));
        const std::uint32_t faces = f.u16(model + 6);
        std::size_t at = model + 28 + 8 * (places[k].size() + static_cast<std::size_t>(f.u16(model + 4)));   // (past the vertices and the normals)
        for (std::uint32_t n = 0; n < faces; ++n) {
            const std::uint32_t flags = f.u16(at), length = f.u16(at + 2);
            if (f.bad || length < 16) {
                return false;
            }
            if ((flags & 0x80) == 0 && (flags & 3) == 3) {   // seen, and with a texture
                std::array<Corner, 4> corners;
                for (std::size_t c = 0; c < 4; ++c) {
                    const std::uint32_t v = f.u8(at + 4 + c);
                    if (v >= places[k].size()) {
                        return false;
                    }
                    corners[c] = {places[k][v], static_cast<float>(f.u8(at + 20 + 2 * c)), static_cast<float>(f.u8(at + 21 + 2 * c))};
                }
                const std::uint32_t texture = f.u32(at + 16);
                const auto picture = textures.find(texture);
                const bool is_wide = (flags & wide::kFlag) != 0 && length >= wide::kBytes && picture != textures.end();   // a Dreamcast file's
                for (std::size_t c = 0; is_wide && c < 4; ++c) {
                    corners[c].u = static_cast<float>(f.u16(at + wide::kPairs + 4 * c)) * static_cast<float>(picture->second.width) / static_cast<float>(wide::kRepeat);
                    corners[c].v = static_cast<float>(f.u16(at + wide::kPairs + 2 + 4 * c)) * static_cast<float>(picture->second.height) / static_cast<float>(wide::kRepeat);
                }
                const bool repeats = is_wide && (flags & 0x20) != 0;
                triangles.push_back({{corners[0], corners[1], corners[2]}, texture, repeats});
                if ((flags & 0x10) == 0) {   // four corners
                    triangles.push_back({{corners[1], corners[3], corners[2]}, texture, repeats});
                }
            }
            at += length;
        }
    }
    return !f.bad && !triangles.empty();
}

}  // namespace

fs::path skater_model_file(const fs::path& data, const fs::path& imported, int skater, int look, const std::string& ref, bool dreamcast) {
    namespace styles = opentony::runtime::styles;
    const auto others = skater_styles(data, imported, skater);
    const styles::Entry* worn = opentony::runtime::new_skaters::is_new(skater) && !others.empty() ? others.front() : nullptr;
    for (const auto* e : others) {
        if (ref == styles::format(styles::ref_of(*e))) {
            worn = e;
        }
    }
    if (worn != nullptr) {
        if (const fs::path folder = imported / "THPS1" / "skaters"; dreamcast && worn->game == 1 && !model_in(folder, worn->model).empty()) {
            return model_in(folder, worn->model);
        }
        return model_in(worn->game == 1 ? data : imported / ("THPS" + std::to_string(worn->game)) / "skaters", worn->model);
    }
    if (skater < 0 || skater >= static_cast<int>(kOwnModels.size()) || look < 0 || look >= 4) {
        return {};
    }
    const char* own = kOwnModels[static_cast<std::size_t>(skater)][static_cast<std::size_t>(look)];
    return own != nullptr ? model_in(data, own) : fs::path();
}

bool draw_skater_model(const std::vector<std::uint8_t>& file, int height, ModelPicture& out) {
    constexpr int kFine = 3;            // drawn at three times the size, then averaged
    constexpr float kTurn = 0.4363f;    // 25 degrees: the face and a little of the side
    std::vector<Triangle> triangles;
    std::map<std::uint32_t, Texture> textures;
    if (height < 8 || height > 2048 || !read_model(file, triangles, textures)) {
        return false;
    }
    const float cosine = std::cos(kTurn), sine = std::sin(kTurn);
    Point low{1e9f, 1e9f, 0}, high{-1e9f, -1e9f, 0};
    for (Triangle& t : triangles) {
        for (Corner& c : t.corners) {
            c.at = {c.at.x * cosine + c.at.z * sine, c.at.y, c.at.z * cosine - c.at.x * sine};
            low = {std::min(low.x, c.at.x), std::min(low.y, c.at.y), 0};
            high = {std::max(high.x, c.at.x), std::max(high.y, c.at.y), 0};
        }
    }
    const float tall = high.y - low.y, broad = high.x - low.x;
    if (tall < 1.0f || broad > tall * 2.0f) {
        return false;
    }
    const float scale = static_cast<float>(height * kFine) / tall;
    const int width = std::max(1, static_cast<int>(std::ceil(broad * scale / kFine)));
    const int w = width * kFine, h = height * kFine;
    const std::size_t size = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<float> depth(size, 1e9f);
    std::vector<std::array<std::uint8_t, 4>> fine(size, std::array<std::uint8_t, 4>{});
    for (Triangle& t : triangles) {
        const auto found = textures.find(t.texture);
        if (found == textures.end()) {
            continue;
        }
        const Texture& texture = found->second;
        // turned to the viewer: brightest, side on: darker
        const Point a = t.corners[0].at, b = t.corners[1].at, c = t.corners[2].at;
        const Point e{b.x - a.x, b.y - a.y, b.z - a.z}, g{c.x - a.x, c.y - a.y, c.z - a.z};
        const Point normal{e.y * g.z - e.z * g.y, e.z * g.x - e.x * g.z, e.x * g.y - e.y * g.x};
        const float length = std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
        const float light = 0.8f + 0.3f * (length > 0.0f ? std::abs(normal.z) / length : 0.0f);
        std::array<float, 3> x{}, y{};
        for (std::size_t k = 0; k < 3; ++k) {
            x[k] = (t.corners[k].at.x - low.x) * scale;
            y[k] = (t.corners[k].at.y - low.y) * scale;
        }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (std::abs(area) < 1e-6f) {
            continue;
        }
        const int x0 = std::max(0, static_cast<int>(*std::min_element(x.begin(), x.end()))), x1 = std::min(w - 1, static_cast<int>(*std::max_element(x.begin(), x.end())) + 1);
        const int y0 = std::max(0, static_cast<int>(*std::min_element(y.begin(), y.end()))), y1 = std::min(h - 1, static_cast<int>(*std::max_element(y.begin(), y.end())) + 1);
        for (int py = y0; py <= y1; ++py) {
            for (int px = x0; px <= x1; ++px) {
                const float fx = static_cast<float>(px) + 0.5f - x[0], fy = static_cast<float>(py) + 0.5f - y[0];
                const float s = (fx * (y[2] - y[0]) - (x[2] - x[0]) * fy) / area, r = ((x[1] - x[0]) * fy - fx * (y[1] - y[0])) / area, q = 1.0f - s - r;
                if (s < 0.0f || r < 0.0f || q < 0.0f) {
                    continue;
                }
                const std::size_t k = static_cast<std::size_t>(py) * static_cast<std::size_t>(w) + static_cast<std::size_t>(px);
                const float z = q * a.z + s * b.z + r * c.z;
                if (z >= depth[k]) {
                    continue;
                }
                const auto texel = [&](float at, int size) { return t.repeats ? (static_cast<int>(std::floor(at)) % size + size) % size : std::clamp(static_cast<int>(at), 0, size - 1); };
                const int u = texel(q * t.corners[0].u + s * t.corners[1].u + r * t.corners[2].u, texture.width);
                const int v = texel(q * t.corners[0].v + s * t.corners[1].v + r * t.corners[2].v, texture.height);
                const std::uint16_t colour = texture.pixels[static_cast<std::size_t>(v * texture.width + u)];
                if (colour == kSeeThrough) {
                    continue;
                }
                depth[k] = z;
                const auto level = [&](int shift) { return static_cast<std::uint8_t>(std::min(255.0f, static_cast<float>(colour >> shift & 31) * 255.0f / 31.0f * light)); };
                fine[k] = {level(0), level(5), level(10), 255};
            }
        }
    }
    out = {width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4)};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            std::array<int, 3> sum{};
            int seen = 0;
            for (int k = 0; k < kFine * kFine; ++k) {
                const auto& p = fine[static_cast<std::size_t>(y * kFine + k / kFine) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x * kFine + k % kFine)];
                if (p[3] != 0) {
                    ++seen;
                    for (std::size_t c = 0; c < 3; ++c) {
                        sum[c] += p[c];
                    }
                }
            }
            if (seen != 0) {
                std::uint8_t* to = &out.rgba[static_cast<std::size_t>(y * width + x) * 4];
                for (std::size_t c = 0; c < 3; ++c) {
                    to[c] = static_cast<std::uint8_t>(sum[c] / seen);
                }
                to[3] = static_cast<std::uint8_t>(seen * 255 / (kFine * kFine));
            }
        }
    }
    return true;
}

}  // namespace thpsource2
