// Part of opentony_launcher_core_test: THPS1's Dreamcast .PSX files converted (core/psx6_convert.hpp), on a made-up file; every .PSX of the player's unpacked ALL.PKR (none may have the
// flag of runtime/wide_face.hpp); and, when OPENTONY_PSX6 is "IN|OUT", every version 6 file of the folder IN into OUT/files and OUT/textures (a mod's files and an OT_TEXTURE_PACK)
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "hal/texture_key_hash.h"
#include "png.hpp"
#include "psx6_convert.hpp"
#include "pvr.hpp"
#include "runtime/style_models.hpp"
#include "runtime/trick_list.hpp"
#include "runtime/wide_face.hpp"
#include "skater_figure.hpp"

using namespace thpsource2;
namespace fs = std::filesystem;
namespace wide = opentony::runtime::wide_face;

namespace {

int g_failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            ++g_failures;                                                                \
        }                                                                                \
    } while (0)

using Bytes = std::vector<std::uint8_t>;

void put(Bytes& out, std::uint32_t v, int bytes) {
    for (int k = 0; k < bytes; ++k) {
        out.push_back(static_cast<std::uint8_t>(v >> (8 * k)));
    }
}
std::uint32_t get(const Bytes& b, std::size_t at, int bytes) {
    std::uint32_t v = 0;
    for (int k = 0; k < bytes; ++k) {
        v |= static_cast<std::uint32_t>(b.at(at + static_cast<std::size_t>(k))) << (8 * k);
    }
    return v;
}
void set32(Bytes& b, std::size_t at, std::uint32_t v) {
    for (std::size_t k = 0; k < 4; ++k) {
        b.at(at + k) = static_cast<std::uint8_t>(v >> (8 * k));
    }
}

Bytes read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Face {
    std::uint32_t flags;
    std::uint32_t texture;
    std::uint16_t uv[8];   // u0..u3, v0..v3
};

struct Made {
    Bytes file;
    std::size_t record_table = 0, tag = 0, model_table = 0;
};

// Two objects of two models: the second has an untextured face, a tiled quad and a triangle; a wibble list on object 1 moves the first `moved` faces of its model
Made make(const std::vector<Bytes>& textures, std::uint32_t moved, const std::vector<Face>& faces) {
    Made out;
    Bytes& b = out.file;
    put(b, 0x00020006, 4);
    put(b, 0, 4);
    put(b, 2, 4);
    for (std::uint32_t object = 0; object < 2; ++object) {
        const std::size_t at = b.size();
        b.resize(at + 36, 0x11);
        b[at + 0x16] = static_cast<std::uint8_t>(object);
        b[at + 0x17] = 0;
    }
    out.model_table = b.size();
    put(b, 2, 4);
    b.resize(b.size() + 8);
    for (std::uint32_t model = 0; model < 2; ++model) {
        set32(b, out.model_table + 4 + 4 * model, static_cast<std::uint32_t>(b.size()));
        put(b, 8, 2);
        put(b, 4, 2);
        put(b, 1, 2);
        put(b, model == 0 ? 0 : static_cast<std::uint32_t>(faces.size()), 2);
        b.resize(b.size() + 0x14 + 5 * 8, static_cast<std::uint8_t>(0x20 + model));
        for (const Face& f : model == 0 ? std::vector<Face>{} : faces) {
            put(b, f.flags, 2);
            put(b, (f.flags & 1) == 0 ? 0x10 : (f.flags & 0x20) != 0 ? 0x28 : 0x24, 2);
            put(b, 0x03020100, 4);
            put(b, 0x44332211, 4);
            put(b, 0x00050000, 4);
            if ((f.flags & 1) != 0) {
                put(b, f.texture, 4);
                for (const std::uint16_t c : f.uv) {
                    put(b, c, 2);
                }
                if ((f.flags & 0x20) != 0) {
                    put(b, 0, 4);
                }
            }
        }
    }
    set32(b, 4, static_cast<std::uint32_t>(b.size()));
    out.tag = b.size();
    put(b, 6, 4);
    put(b, 16 + 16 * moved + 4, 4);
    put(b, 12 + 36, 4);
    put(b, 0x00100020, 4);
    put(b, 1, 4);
    put(b, moved, 4);
    b.resize(b.size() + 16 * moved, 0);
    put(b, 0, 4);
    put(b, 0xffffffff, 4);
    put(b, 0xaaaa0000, 4);   // the models' names
    put(b, 0xaaaa0001, 4);
    put(b, static_cast<std::uint32_t>(textures.size()), 4);
    for (std::uint32_t t = 0; t < textures.size(); ++t) {
        put(b, 0xbbbb0000 + t, 4);
    }
    put(b, 0, 4);
    put(b, 0, 4);
    put(b, static_cast<std::uint32_t>(textures.size()), 4);
    out.record_table = b.size();
    b.resize(b.size() + 4 * textures.size());
    for (std::uint32_t t = 0; t < textures.size(); ++t) {
        set32(b, out.record_table + 4 * t, static_cast<std::uint32_t>(b.size()));
        put(b, t, 4);
        put(b, 65536, 4);
        put(b, 0, 4);
        put(b, t, 4);
        b.insert(b.end(), textures[t].begin(), textures[t].end());   // from the width on
    }
    return out;
}

Bytes texture(int width, int height, int pixel_format, int data_format, const Bytes& data) {
    Bytes b;
    put(b, static_cast<std::uint32_t>(width), 2);
    put(b, static_cast<std::uint32_t>(height), 2);
    put(b, static_cast<std::uint32_t>(pixel_format), 1);
    put(b, static_cast<std::uint32_t>(data_format), 1);
    put(b, 0, 2);
    put(b, static_cast<std::uint32_t>(data.size() + 8), 4);
    b.insert(b.end(), data.begin(), data.end());
    return b;
}

void test_formats() {
    // a 4 x 4 whose texel (x, y) is the 565 word 16 * y + x, in every order
    const auto expect = [](const pvr::Picture& p) {
        bool ok = p.width == 4 && p.height == 4;
        for (int y = 0; ok && y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                ok = ok && p.at(x, y) == (0xff000000u | pvr::colour(static_cast<std::uint16_t>(16 * y + x), 1));
            }
        }
        return ok;
    };
    // the PowerVR's order written out: down first, then across
    const int order[16][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}, {0, 2}, {0, 3}, {1, 2}, {1, 3}, {2, 0}, {2, 1}, {3, 0}, {3, 1}, {2, 2}, {2, 3}, {3, 2}, {3, 3}};
    Bytes rows, twiddled, chain(12, 0xee), book, vq;
    for (int k = 0; k < 16; ++k) {
        put(rows, static_cast<std::uint32_t>(16 * (k / 4) + k % 4), 2);
        put(twiddled, static_cast<std::uint32_t>(16 * order[k][1] + order[k][0]), 2);
    }
    chain.insert(chain.end(), twiddled.begin(), twiddled.end());
    book = twiddled;   // blocks 0..3 of the 2 x 2 in the same order
    book.resize(2048);
    vq = book;
    for (const int code : {0, 1, 2, 3}) {
        put(vq, static_cast<std::uint32_t>(code), 1);
    }
    Bytes vq_chain = book;
    for (const int code : {9, 9, 0, 1, 2, 3, 7, 7}) {   // 1 x 1, 2 x 2, 4 x 4, padding
        put(vq_chain, static_cast<std::uint32_t>(code), 1);
    }
    pvr::Picture p;
    CHECK(pvr::texels(rows.data(), rows.size(), 4, 4, 1, 9, p) && expect(p));
    CHECK(pvr::texels(twiddled.data(), twiddled.size(), 4, 4, 1, 1, p) && expect(p));
    CHECK(pvr::texels(chain.data(), chain.size(), 4, 4, 1, 2, p) && expect(p));
    CHECK(pvr::texels(vq.data(), vq.size(), 4, 4, 1, 3, p) && expect(p));
    CHECK(pvr::texels(vq_chain.data(), vq_chain.size(), 4, 4, 1, 4, p) && expect(p));
    CHECK(pvr::texels(twiddled.data(), twiddled.size(), 4, 4, 1, 13, p) && expect(p));
    // a twiddled 4 x 2 and 2 x 4: two squares side by side, one over the other
    CHECK(pvr::texels(twiddled.data(), 16, 4, 2, 1, 13, p) && p.at(2, 0) == (0xff000000u | pvr::colour(32, 1)) && p.at(1, 1) == (0xff000000u | pvr::colour(17, 1)));
    CHECK(pvr::texels(twiddled.data(), 16, 2, 4, 1, 13, p) && p.at(0, 2) == (0xff000000u | pvr::colour(32, 1)));
    // too short, and shapes the hardware has not
    CHECK(!pvr::texels(rows.data(), rows.size() - 1, 4, 4, 1, 9, p) && !pvr::texels(twiddled.data(), 31, 4, 4, 1, 1, p));
    CHECK(!pvr::texels(vq.data(), vq.size() - 1, 4, 4, 1, 3, p) && !pvr::texels(rows.data(), 24, 4, 3, 1, 1, p) && !pvr::texels(vq.data(), vq.size(), 4, 2, 1, 3, p));
    CHECK(!pvr::texels(rows.data(), rows.size(), 4, 4, 3, 9, p) && !pvr::texels(rows.data(), rows.size(), 4, 4, 1, 5, p) && !pvr::texels(rows.data(), rows.size(), 0, 4, 1, 9, p));
    // 1555 and 4444 carry alpha
    const Bytes two{0x00, 0x7c, 0x00, 0xfc, 0x00, 0x8f, 0xff, 0x0f};
    CHECK(pvr::texels(two.data(), 4, 2, 1, 0, 9, p) && p.pixels[0] == 0x00ff0000u && p.pixels[1] == 0xffff0000u);
    CHECK(pvr::texels(two.data() + 4, 4, 2, 1, 2, 9, p) && p.pixels[0] == 0x88ff0000u && p.pixels[1] == 0x00ffffffu);
}

void test_convert() {
    Bytes many, soft, glass;
    for (std::uint32_t k = 0; k < 32 * 32; ++k) {   // 1024 colours: more than a palette holds; 0xf81f is the PlayStation's transparent magenta
        put(many, k == 5 ? 0xf81f : k * 61, 2);
    }
    for (std::uint32_t k = 0; k < 16 * 4; ++k) {
        put(soft, k % 16 < 4 ? 0x0fff : k % 16 < 8 ? 0x5f00 : 0xf00f, 2);
        put(glass, 0x7000 | k, 2);
    }
    const std::vector<Bytes> textures{texture(32, 32, 1, 9, many), texture(16, 4, 2, 9, soft), texture(16, 4, 2, 9, glass)};
    const std::vector<Face> faces{{0x1823, 0, {5120 + 100, 5120 + 612, 5120 + 100, 5120 + 612, 1024, 1024, 2048, 2048}},
                                  {0x1000, 0, {}},
                                  {0x1013, 1, {0, 256, 512, 9999, 512, 0, 128, 9999}}};
    const Made made = make(textures, 1, faces);
    psx6::Converted out;
    std::string error;
    CHECK(psx6::is_version6(made.file) && psx6::convert(made.file, out, error) && error.empty());
    const Bytes& b = out.file;
    if (b.empty()) {
        return;
    }
    CHECK(get(b, 0, 4) == 0x00020004 && std::equal(b.begin() + 8, b.begin() + static_cast<std::ptrdiff_t>(made.model_table + 4), made.file.begin() + 8));
    const std::size_t head = 0x1c + 5 * 8, first = get(b, made.model_table + 4, 4), second = get(b, made.model_table + 8, 4);
    CHECK(first == made.model_table + 12 && second == first + head);   // nothing between two models
    CHECK(std::equal(b.begin() + static_cast<std::ptrdiff_t>(first), b.begin() + static_cast<std::ptrdiff_t>(second + head), made.file.begin() + static_cast<std::ptrdiff_t>(first)));
    const std::size_t quad = second + head, plain = quad + wide::kMovedBytes, triangle = plain + 0x10, end = triangle + wide::kBytes;
    CHECK(get(b, quad, 2) == (0x1823u | wide::kFlag) && get(b, quad + 2, 2) == wide::kMovedBytes && get(b, quad + 4, 4) == 0x03020100 && get(b, quad + 8, 4) == 0x44332211);
    CHECK(get(b, quad + 0xc, 4) == 0x00050000 && get(b, quad + 0x10, 4) == 0 && get(b, quad + 0x1c, 4) == 0);
    // ten repeats and two down to the first; the 8-bit ones in texels of the 32 x 32
    CHECK(get(b, quad + wide::kPairs, 4) == 100 && get(b, quad + wide::kPairs + 4, 4) == 612 && get(b, quad + wide::kPairs + 8, 4) == (1024u << 16 | 100));
    CHECK(get(b, quad + 0x14, 4) == 0x00260006 && get(b, quad + 0x18, 4) == 0x40264006);
    CHECK(std::equal(b.begin() + static_cast<std::ptrdiff_t>(quad + wide::kPairs), b.begin() + static_cast<std::ptrdiff_t>(quad + wide::kBase), b.begin() + static_cast<std::ptrdiff_t>(quad + wide::kBase)));
    CHECK(get(b, plain, 4) == 0x00101000);
    CHECK(get(b, triangle, 2) == (0x1013u | wide::kFlag) && get(b, triangle + 2, 2) == wide::kBytes && get(b, triangle + wide::kPairs + 8, 4) == (128u << 16 | 512));
    CHECK(get(b, triangle + 0x18, 2) == (1u << 8 | 15));   // held to the picture's edge
    CHECK(get(b, 4, 4) == end && get(b, end, 4) == 6);
    // tags and names as they were, then no 16-colour palettes, three of 256
    const std::size_t same = 8 + 16 + 16 + 4 + 4 + 8 + 4 + 12;
    CHECK(std::equal(b.begin() + static_cast<std::ptrdiff_t>(end), b.begin() + static_cast<std::ptrdiff_t>(end + same), made.file.begin() + static_cast<std::ptrdiff_t>(made.tag)));
    const std::size_t palettes = end + same + 4;
    CHECK(get(b, palettes - 4, 4) == 0 && get(b, palettes, 4) == 3 && get(b, palettes + 4, 4) == 0xbbbb0000 && get(b, palettes + 4 + 516, 4) == 0xbbbb0001);
    const std::size_t table = palettes + 4 + 3 * 516 + 4;
    CHECK(get(b, table - 4, 4) == 3 && out.pictures.size() == 3);
    for (std::size_t t = 0; t < 3 && out.pictures.size() == 3; ++t) {
        const std::size_t record = get(b, table + 4 * t, 4), colours = palettes + 4 + 516 * t + 4;
        const int width = t == 0 ? 32 : 16, height = t == 0 ? 32 : 4;
        CHECK(record % 4 == 0 && get(b, record, 4) == (t | 1) && get(b, record + 4, 4) == 256 && get(b, record + 8, 4) == 0xbbbb0000 + t && get(b, record + 12, 4) == t);
        CHECK(get(b, record + 16, 4) == static_cast<std::uint32_t>(height << 16 | width));
        // what the game uploads: the palette with magenta made clear and the rest opaque
        Bytes rows;
        std::size_t clear = 0, magenta = 0;
        for (std::size_t k = 0; k < static_cast<std::size_t>(width * height); ++k) {
            const std::uint32_t index = b[record + 20 + k], c = get(b, colours + 2 * index, 2);
            CHECK(index != 0 || c != 0x7c1f);
            clear += c == 0x7c1f;
            put(rows, c == 0x7c1f ? 0 : 0x8000 | (c & 31) << 10 | (c & 0x3e0) | c >> 10, 2);
        }
        for (std::size_t k = 0; k < 256; ++k) {
            magenta += get(b, colours + 2 * k, 2) == 0x7c1f;
        }
        const psx6::TexturePicture& p = out.pictures[t];
        CHECK(p.key == ot_hal_texture_key(width, height, 2, rows.data(), rows.size()) && p.checksum == 0xbbbb0000 + t && p.alpha == (t != 0));
        CHECK(p.picture.width == width && p.picture.height == height && magenta == (t != 0 ? 1u : 0u));
        CHECK(clear == (t == 0 ? 0u : t == 1 ? 32u : 1u));   // the thin glass keeps its texels but one
    }
    if (out.pictures.size() == 3) {
        const std::uint8_t* soft_texel = out.pictures[1].picture.at(5, 2);
        CHECK(soft_texel[0] == 255 && soft_texel[1] == 0 && soft_texel[2] == 0 && soft_texel[3] == 85);
    }

    // cut short anywhere, and every word of it spoilt: refused or converted, never read past its end (the sanitiser build and valgrind look at this one)
    psx6::Converted other;
    for (std::size_t n = 0; n < made.file.size(); n += 7) {
        CHECK(!psx6::convert(Bytes(made.file.begin(), made.file.begin() + static_cast<std::ptrdiff_t>(n)), other, error));
    }
    for (std::size_t at = 0; at + 4 <= made.record_table + 40; at += 4) {
        for (const std::uint32_t value : {0u, 0xffffffffu, 0x7ffffff0u, static_cast<std::uint32_t>(made.file.size())}) {
            Bytes spoilt = made.file;
            set32(spoilt, at, value);
            (void)psx6::convert(spoilt, other, error);
        }
    }
    Bytes older = made.file;
    older[0] = 4;
    CHECK(!psx6::is_version6(older) && !psx6::convert(older, other, error));
}

bool lower_psx(const fs::path& path) {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".psx";
}

// Every face's flags of a version 4 file; false when it does not hold together
bool each_face(const Bytes& b, const std::function<void(std::uint32_t)>& visit) {
    const auto has = [&](std::size_t at, std::size_t n) { return at <= b.size() && n <= b.size() - at; };
    if (!has(0, 12) || b[0] != 4 || get(b, 8, 4) > b.size() / 36) {
        return false;
    }
    const std::size_t table = 12 + std::size_t{36} * get(b, 8, 4);
    if (!has(table, 4) || !has(table + 4, std::size_t{4} * get(b, table, 4))) {
        return false;
    }
    for (std::size_t m = 0; m < get(b, table, 4); ++m) {
        const std::size_t model = get(b, table + 4 + 4 * m, 4);
        if (!has(model, 0x1c)) {
            return false;
        }
        std::size_t face = model + 0x1c + 8 * (std::size_t{get(b, model + 2, 2)} + get(b, model + 4, 2));
        for (std::uint32_t n = get(b, model + 6, 2); n != 0; --n) {
            if (!has(face, 4) || get(b, face + 2, 2) == 0) {
                return false;
            }
            visit(get(b, face, 2));
            face += get(b, face + 2, 2);
        }
    }
    return true;
}

void test_all_pkr(const char* tricks) {
    std::error_code ec;
    if (tricks == nullptr || !fs::exists(tricks, ec)) {
        std::printf("psx6: no unpacked ALL.PKR, its .PSX files not looked at\n");
        return;
    }
    std::size_t files = 0, faces = 0, marked = 0;
    for (const auto& entry : fs::recursive_directory_iterator(fs::path(tricks).parent_path())) {
        if (entry.is_regular_file() && lower_psx(entry.path())) {
            ++files;
            CHECK(each_face(read(entry.path()), [&](std::uint32_t flags) {
                ++faces;
                marked += (flags & wide::kFlag) != 0;
            }));
        }
    }
    std::printf("psx6: %zu .PSX files of ALL.PKR, %zu faces, %zu with the wide flag\n", files, faces, marked);
    CHECK(files > 200 && marked == 0);
}

void convert_folder(const std::string& pair) {
    const std::size_t bar = pair.find('|');
    CHECK(bar != std::string::npos);
    const fs::path from = pair.substr(0, bar), to = pair.substr(std::min(bar + 1, pair.size()));
    fs::create_directories(to / "files");
    fs::create_directories(to / "textures");
    std::map<std::uint64_t, png::Image> seen;
    std::map<std::uint64_t, bool> tiled;
    std::size_t files = 0, before = 0, after = 0, collisions = 0;
    for (const auto& entry : fs::directory_iterator(from)) {
        const Bytes file = lower_psx(entry.path()) ? read(entry.path()) : Bytes{};
        if (!psx6::is_version6(file)) {
            continue;
        }
        psx6::Converted out;
        std::string error;
        const bool ok = psx6::convert(file, out, error);
        CHECK(ok);
        if (!ok) {
            std::printf("  %s: %s\n", entry.path().filename().string().c_str(), error.c_str());
            continue;
        }
        CHECK(each_face(out.file, [](std::uint32_t) {}));
        ++files;
        before += file.size();
        after += out.file.size();
        std::string name = entry.path().filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::ofstream(to / "files" / name, std::ios::binary).write(reinterpret_cast<const char*>(out.file.data()), static_cast<std::streamsize>(out.file.size()));
        for (const psx6::TexturePicture& p : out.pictures) {
            const auto [at, fresh] = seen.try_emplace(p.key, p.picture);
            tiled[p.key] = tiled[p.key] || p.tiled;
            if (!fresh) {
                if (at->second.rgba != p.picture.rgba) {
                    ++collisions;
                    std::printf("  %s: texture %08x has another's key %016llx\n", name.c_str(), p.checksum, static_cast<unsigned long long>(p.key));
                }
                continue;
            }
            char key[24];
            std::snprintf(key, sizeof key, "%016llx.png", static_cast<unsigned long long>(p.key));
            CHECK(png::write(to / "textures" / key, p.picture, p.alpha, error));
        }
    }
    std::ofstream list(to / "tiled.tsv");   // for scripts/texture_classes.py --disc
    for (const auto& [key, repeats] : tiled) {
        char line[32];
        std::snprintf(line, sizeof line, "%016llx\t%d\n", static_cast<unsigned long long>(key), repeats ? 1 : 0);
        list << line;
    }
    std::printf("psx6: %zu files, %zu bytes made %zu, %zu pictures, %zu keys with two pictures\n", files, before, after, seen.size(), collisions);
    CHECK(files != 0);
}

}  // namespace

// a made-up version 6 file of two textures, for the made-up discs of dreamcast_disc_test.cpp; another `seed`, another first texture
std::vector<std::uint8_t> made_psx6(std::uint32_t seed) {
    Bytes solid, glass;
    for (std::uint32_t k = 0; k < 16 * 4; ++k) {
        put(solid, k * 61 + seed, 2);
        put(glass, 0x7000 | k, 2);
    }
    return make({texture(16, 4, 1, 9, solid), texture(16, 4, 2, 9, glass)}, 1, {{0x1003, 0, {0, 512, 0, 512, 0, 0, 512, 512}}, {0x1003, 1, {0, 512, 0, 512, 0, 0, 512, 512}}}).file;
}

// a made-up version 6 skater: 19 parts of one square each, hung where the disc's skaters' are, in an order of their own; Muska's kind has a boombox (part 3) and one part for the wheels
std::vector<std::uint8_t> made_skater6(bool boombox) {
    struct At {
        int x, y, z;
    };
    std::vector<At> places{{0, -82, 2}, {-12, 18, 0}, {-13, -29, 0}, {0, -101, 7}, {0, -114, 9}, {-24, -72, 7}, {-25, -107, 8}, {-22, -144, 6}, {24, -72, 7}, {24, -107, 8},
                           {21, -144, 6}, {12, 18, 0}, {12, -29, 0}, {12, -74, -6}, {-12, -74, -6}, {0, -154, 5}, {0, 21, 0}, {-1, 21, 33}, {-1, 21, -30}};
    if (boombox) {
        places.pop_back();
        places.insert(places.begin() + 3, {-23, -66, -8});
    }
    Bytes b, texels;
    put(b, 0x00020006, 4);
    put(b, 0, 4);
    put(b, 19, 4);
    for (std::uint32_t k = 0; k < 19; ++k) {
        const std::size_t at = b.size();
        b.resize(at + 36, 0);
        set32(b, at + 4, static_cast<std::uint32_t>(places[k].x * 4096));
        set32(b, at + 8, static_cast<std::uint32_t>(places[k].y * 4096));
        set32(b, at + 12, static_cast<std::uint32_t>(places[k].z * 4096));
        b[at + 0x16] = static_cast<std::uint8_t>(k);
    }
    const std::size_t table = b.size();
    put(b, 19, 4);
    b.resize(b.size() + 4 * 19);
    for (std::uint32_t k = 0; k < 19; ++k) {
        set32(b, table + 4 + 4 * k, static_cast<std::uint32_t>(b.size()));
        put(b, 0, 2);
        put(b, 4, 2);
        put(b, 0, 2);
        put(b, 1, 2);
        b.resize(b.size() + 0x14, 0);
        for (const std::uint32_t v : {0u, 160u, 160u << 16, 160u << 16 | 160u}) {   // ten units a side
            put(b, v, 4);
            put(b, 0, 4);
        }
        put(b, 3, 2);
        put(b, 0x24, 2);
        put(b, 0x03020100, 4);
        put(b, 0, 4);
        put(b, 0, 4);
        put(b, 0, 4);
        for (const std::uint32_t c : {0u, 512u, 0u, 512u, 0u, 0u, 512u, 512u}) {
            put(b, c, 2);
        }
    }
    set32(b, 4, static_cast<std::uint32_t>(b.size()));
    put(b, 0xffffffff, 4);
    for (std::uint32_t k = 0; k < 19; ++k) {
        put(b, 0xcccc0000 + k, 4);
    }
    put(b, 1, 4);
    put(b, 0xdddd0000, 4);
    put(b, 0, 4);
    put(b, 0, 4);
    put(b, 1, 4);
    put(b, static_cast<std::uint32_t>(b.size() + 4), 4);
    put(b, 0, 4);
    put(b, 65536, 4);
    put(b, 0, 4);
    put(b, 0, 4);
    for (int k = 0; k < 16 * 4; ++k) {
        put(texels, k % 16 < 8 ? 0xf800 : 0x001f, 2);   // red, then blue
    }
    const Bytes t = texture(16, 4, 1, 9, texels);
    b.insert(b.end(), t.begin(), t.end());
    return b;
}

// The player select's bank, made up: four idles of three frames, everyone standing as his joints are; in the first a right arm goes out at the last frame, the third hangs upside down
Bytes made_idles() {
    namespace styles = opentony::runtime::styles;
    namespace tl = opentony::runtime::trick_list;
    constexpr std::array<std::size_t, 19> kFrom{0, 0, 3, 1, 0, 6, 4, 0, 7, 10, 11, 8, 13, 14, 8, 8, 0, 16, 16};
    Bytes table, streams;
    put(table, 4, 4);
    for (int idle = 0; idle < 4; ++idle) {
        std::vector<tl::Frame> frames(3);
        for (std::size_t f = 0; f < 3; ++f) {
            for (std::size_t bone = 0; bone < 19; ++bone) {
                const styles::Joint& at = styles::kJoints[bone];
                const styles::Joint from = bone == 0 ? styles::Joint{"", 0, 0, 0} : styles::kJoints[kFrom[bone]];
                frames[f][bone] = {0, 0, static_cast<std::int16_t>(idle == 2 ? 2048 : 0), static_cast<std::int16_t>((at.x - from.x) * 16), static_cast<std::int16_t>((at.y - from.y) * 16),
                                   static_cast<std::int16_t>((at.z - from.z) * 16)};
            }
            if (idle == 0 && f == 2) {   // (each bone's angles are its own whole turn: the arm's three go together)
                frames[f][12][2] = frames[f][13][2] = frames[f][14][2] = 1024;
            }
        }
        const tl::Animation packed = tl::encode(frames);
        put(table, static_cast<std::uint32_t>(4 + 4 * 8 + streams.size()), 4);
        put(table, 3, 4);
        streams.insert(streams.end(), packed.data.begin(), packed.data.end());
    }
    streams.resize((streams.size() + 3) & ~std::size_t{3});
    Bytes b;
    put(b, 0, 4);
    put(b, 8, 4);
    put(b, 0x2c, 4);
    put(b, static_cast<std::uint32_t>(table.size() + streams.size()), 4);
    b.insert(b.end(), table.begin(), table.end());
    b.insert(b.end(), streams.begin(), streams.end());
    put(b, 0xffffffff, 4);
    return b;
}

// The launcher's skater in the player select's idle (core/skater_model.hpp, core/skater_figure.hpp)
void test_idle(const Bytes& file, const std::vector<std::string>& parts) {
    const Bytes idles = made_idles();
    SkaterModel model;
    CHECK(model.load(file) && model.frames() == 1);
    // not his parts, or no idles: as he stood
    std::vector<std::string> odd = parts;
    std::replace(odd.begin(), odd.end(), std::string("head"), std::string("hat"));
    CHECK(!model.pose(odd, idles, 0) && !model.pose({}, idles, 0) && !model.pose(parts, {}, 0) && model.frames() == 1);
    for (std::size_t size = 0; size < idles.size() - 8; size += 7) {
        CHECK(!model.pose(parts, Bytes(idles.begin(), idles.begin() + static_cast<std::ptrdiff_t>(size)), 0));
    }
    CHECK(model.pose(parts, idles, 0) && model.frames() == 3 && !model.hanging());
    // all in one place, as broad as the arm goes: still, then moved, and nobody shifted
    std::array<ModelPicture, 3> shown;
    for (int k = 0; k < 3; ++k) {
        CHECK(model.draw(k, 170, shown[static_cast<std::size_t>(k)]) && shown[static_cast<std::size_t>(k)].width == model.width(170));
    }
    CHECK(shown[0].rgba == shown[1].rgba && shown[0].rgba != shown[2].rgba);
    const auto seen = [](const ModelPicture& p, int from, int to) {
        int n = 0;
        for (int y = 0; y < p.height; ++y) {
            for (int x = from; x < to; ++x) {
                n += p.rgba[static_cast<std::size_t>(y * p.width + x) * 4 + 3] != 0 ? 1 : 0;
            }
        }
        return n;
    };
    CHECK(seen(shown[0], 0, 20) == 0 && seen(shown[2], 0, 20) > 0);   // the hand, out at the left
    CHECK(!model.draw(3, 170, shown[0]) && !model.draw(-1, 170, shown[0]));
    // the figure: the first picture until all are there, then thirty a second, round and round
    const auto same = [&](SkaterModel& out) { out = model; return true; };
    {
        SkaterFigure figure(same, 170);
        figure.wait();
        CHECK(figure.good() && !figure.failed() && figure.picture(0).rgba == shown[0].rgba && figure.frame_at(1000) == 0);
        std::uint64_t now = 1000;
        for (int k = 0; k < 2000 && figure.frame_at(now) == 0; ++k) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            now += 17;
        }
        CHECK(figure.frame_at(now) == 1 && figure.frame_at(now + 34) == 2 && figure.frame_at(now + 67) == 0);
        CHECK(figure.picture(2).rgba == shown[2].rgba);
    }
    {   // rested before he was all drawn, then looked at again: the rest of him still comes
        SkaterFigure figure(same, 400);
        figure.rest();
        for (int k = 0; k < 2000 && figure.busy(); ++k) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(!figure.busy());
        figure.want();
        figure.wait();
        std::uint64_t now = 0;
        for (int k = 0; k < 2000 && figure.frame_at(now) == 0; ++k) {
            if (k == 0) {
                figure.rest();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            now += 17;
        }
        CHECK(figure.good() && figure.frame_at(now) == 1);
    }
    {
        SkaterFigure left(same, 400);   // gone while he is drawn
        CHECK(left.frame_at(0) == 0);
    }
    {
        SkaterFigure none([](SkaterModel&) { return false; }, 170);
        none.wait();
        CHECK(none.failed() && !none.good() && none.frame_at(0) == 0);
    }
    // even: on a 60 Hz screen whose frames come a little early and late, wherever the steps begin between them, two frames a picture; and thirty a second on any screen
    for (int phase = 0; phase < 34; ++phase) {
        EvenLoop loop(30.0);
        std::size_t last = loop.at(0.0, 49);
        (void)loop.at(phase * 0.5, 49);
        int held = 0, uneven = 0;
        for (int k = 1; k <= 1200; ++k) {
            const std::size_t at = loop.at(phase * 0.5 + std::floor(k * 1000.0 / 60.0 + (k * 7 % 5 - 2) * 0.5), 49);
            ++held;
            if (at != last) {
                uneven += k > 120 && (held != 2 || at != (last + 1) % 49) ? 1 : 0;
                held = 0;
                last = at;
            }
        }
        CHECK(uneven == 0);
    }
    for (const double hz : {24.0, 59.94, 75.0, 120.0, 144.0, 165.0, 240.0}) {
        EvenLoop loop(30.0);
        std::size_t at = 0;
        for (int k = 0; k <= static_cast<int>(hz * 20.0); ++k) {
            at = loop.at(k * 1000.0 / hz, 100000);
        }
        CHECK(at >= 597 && at <= 603);
    }
    SkaterModel hangs;
    CHECK(hangs.load(file) && hangs.pose(parts, idles, 19) && hangs.hanging() && hangs.width(170) > 0);
}

int test_skaters() {
    namespace styles = opentony::runtime::styles;
    const std::vector<std::string> expected{"pelvis", "right_shoe", "right_shin", "stomach", "chest", "right_hand", "right_forearm", "right_bicep", "left_hand", "left_forearm",
                                            "left_bicep", "left_shoe", "left_shin", "left_thigh", "right_thigh", "head", "board", "back_wheel", "front_wheel"};
    for (const bool boombox : {false, true}) {
        psx6::Converted made;
        std::string error;
        CHECK(psx6::convert(made_skater6(boombox), made, error));
        const Bytes before = made.file;
        std::vector<std::string> names = expected, parts;
        if (boombox) {
            names.pop_back();
            names.insert(names.begin() + 3, "right_hand");
        }
        CHECK(styles::fit_dreamcast(made.file, parts) && parts == names);
        test_idle(made.file, parts);
        const std::size_t board = get(before, 12 + 19 * 36 + 4 + 4 * (boombox ? 17 : 16), 4) + 28 + 4 * 8;   // its one face: the picture turned upside down
        int changed = 0;
        for (std::size_t c = 0; c < 4; ++c) {
            CHECK(get(made.file, board + wide::kPairs + 4 * c, 2) == get(before, board + wide::kPairs + 4 * c, 2));
            CHECK(get(made.file, board + wide::kPairs + 2 + 4 * c, 2) == 512 - get(before, board + wide::kPairs + 2 + 4 * c, 2));
        }
        for (std::size_t k = 0; k < before.size(); ++k) {
            changed += made.file[k] != before[k] && (k < board || k >= board + wide::kBytes) ? 1 : 0;
        }
        if (!boombox) {
            CHECK(changed == 0);
        } else {   // its points hang from the hand now, where they were
            const std::size_t box = 12 + 3 * 36 + 4, hand = 12 + 6 * 36 + 4, model = get(made.file, 12 + 19 * 36 + 4 + 4 * 3, 4);
            CHECK(std::equal(made.file.begin() + static_cast<std::ptrdiff_t>(box), made.file.begin() + static_cast<std::ptrdiff_t>(box) + 12, made.file.begin() + static_cast<std::ptrdiff_t>(hand)));
            CHECK(get(made.file, model + 28, 2) == 16 && get(made.file, model + 30, 2) == 6 * 16 && get(made.file, model + 32, 2) == (0x10000 - 15 * 16));
        }
        {   // raise_dreamcast: a skater of the usual height is left alone; a tall one's head and arms move by what their joints are off against the chest, his legs do not
            Bytes tall = made.file;
            styles::raise_dreamcast(tall, parts);
            CHECK(tall == made.file);
            const auto part = [&](const char* name) { return static_cast<std::size_t>(std::find(parts.begin(), parts.end(), name) - parts.begin()); };
            const auto points = [&](const Bytes& from, const char* name) { return get(from, 12 + 19 * 36 + 4 + 4 * part(name), 4) + 28; };
            const auto joint = [&](const char* name, int x, int y, int z) {
                const std::size_t at = 12 + 36 * part(name) + 4;
                set32(tall, at, x * 4096);
                set32(tall, at + 4, y * 4096);
                set32(tall, at + 8, z * 4096);
            };
            joint("chest", 0, -118, 7);
            joint("left_bicep", 18, -149, 1);
            joint("head", 0, -164, -1);
            const Bytes stood = tall;
            styles::raise_dreamcast(tall, parts);
            const auto moved = [&](const char* name, std::size_t axis) {
                const std::size_t at = points(tall, name) + 2 * axis;
                return static_cast<int>(static_cast<std::int16_t>(get(tall, at, 2) - get(stood, at, 2)));
            };
            CHECK(moved("head", 0) == 0 && moved("head", 1) == -5 * 16 && moved("head", 2) == -8 * 16);
            CHECK(moved("left_bicep", 0) == -5 * 16 && moved("left_bicep", 1) == -6 * 16 && moved("left_bicep", 2) == -10 * 16);
            CHECK(moved("chest", 1) == 0 && moved("left_thigh", 1) == 0);
        }
        ModelPicture picture;   // the 16-bit coordinates: both halves of the texture show
        CHECK(draw_skater_model(made.file, 170, picture));
        int red = 0, blue = 0;
        for (std::size_t p = 0; p + 3 < picture.rgba.size(); p += 4) {
            red += picture.rgba[p] > 150 && picture.rgba[p + 2] < 50 ? 1 : 0;
            blue += picture.rgba[p + 2] > 150 && picture.rgba[p] < 50 ? 1 : 0;
        }
        CHECK(red > 200 && blue > 200);
        Bytes odd = before;   // a part too many on the left, a file cut short: refused and unchanged
        set32(odd, 12 + 4, 12 * 4096);
        const Bytes kept = odd;
        CHECK(!styles::fit_dreamcast(odd, parts) && odd == kept && parts == names);
        for (const std::size_t size : {std::size_t{0}, std::size_t{11}, std::size_t{700}}) {
            Bytes cut(before.begin(), before.begin() + static_cast<std::ptrdiff_t>(size));
            CHECK(!styles::fit_dreamcast(cut, parts));
        }
    }
    return g_failures;
}

int test_psx6(const char* tricks) {
    test_skaters();
    test_formats();
    test_convert();
    test_all_pkr(tricks);
    if (const char* folders = std::getenv("OPENTONY_PSX6"); folders != nullptr && *folders != '\0') {
        convert_folder(folders);
    }
    return g_failures;
}
