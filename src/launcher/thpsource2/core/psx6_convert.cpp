#include "psx6_convert.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

#include "hal/texture_key_hash.h"
#include "pvr.hpp"
#include "runtime/wide_face.hpp"

namespace thpsource2::psx6 {

namespace {

namespace wide = opentony::runtime::wide_face;
using Bytes = std::vector<std::uint8_t>;

constexpr std::uint32_t kFormatArgb1555 = 2;     // OT_HAL_PIXEL_ARGB1555 (src/hal/video.h): the surfaces TextureKit makes
constexpr std::size_t kObjectBytes = 36;
constexpr std::size_t kMaxFile = 64u << 20;      // the largest of the disc is 5 MB
constexpr std::uint32_t kMaxTextures = 1000;     // PsxEnvKit's own limit (kMaxChecksums)
constexpr std::uint32_t kEnd = 0xffffffff;
constexpr std::uint16_t kMagenta = 0x7c1f;       // the palette entry RenderKit::palette_create makes the transparent one
constexpr std::size_t kRawFace = 0x14;           // a face without a texture's part ends at +0x10, a textured one's coordinates start here

struct Reader {
    const Bytes& b;
    bool ok = true;

    [[nodiscard]] bool has(std::size_t at, std::size_t n) const { return at <= b.size() && n <= b.size() - at; }
    std::uint32_t u16(std::size_t at) {
        if (!has(at, 2)) {
            ok = false;
            return 0;
        }
        return static_cast<std::uint32_t>(b[at] | b[at + 1] << 8);
    }
    std::uint32_t u32(std::size_t at) { return u16(at) | u16(at + 2) << 16; }
};

struct Writer {
    Bytes b;

    void u8(std::uint32_t v) { b.push_back(static_cast<std::uint8_t>(v)); }
    void u16(std::uint32_t v) {
        u8(v);
        u8(v >> 8);
    }
    void u32(std::uint32_t v) {
        u16(v);
        u16(v >> 16);
    }
    void set32(std::size_t at, std::uint32_t v) {
        for (std::size_t k = 0; k < 4; ++k) {
            b[at + k] = static_cast<std::uint8_t>(v >> (8 * k));
        }
    }
    void copy(const Bytes& from, std::size_t at, std::size_t n) {
        b.insert(b.end(), from.begin() + static_cast<std::ptrdiff_t>(at), from.begin() + static_cast<std::ptrdiff_t>(at + n));
    }
    void align() {
        while (b.size() % 4 != 0) {
            u8(0);
        }
    }
};

struct Indexed {
    std::vector<std::uint16_t> palette;   // 256 of the PlayStation's 15-bit colours (red lowest)
    Bytes texels;
};

std::uint16_t psx_colour(std::uint32_t rgb) {
    const std::uint32_t r = rgb >> 19 & 31, g = rgb >> 11 & 31, b = rgb >> 3 & 31;
    const auto c = static_cast<std::uint16_t>(b << 10 | g << 5 | r);
    return c == kMagenta ? static_cast<std::uint16_t>(kMagenta - 1) : c;
}

// At most 255 colours and one clear entry. The surface has one bit of alpha: a texel is clear below half of the texture's strongest alpha, so a light beam that is thin all over keeps its
// shape. A texture with any alpha gets one clear texel at least, whatever the threshold says: by it the game knows the texture for a see-through one (its descriptor's "no transparent
// pixel" flag), which it then draws at the texture's own alpha without writing depth. The picture from the pack covers that texel.
// The clear entry is not the first: a palette that starts with it is one the game blends by half on top (RenderKit::model_clip_and_bucket).
Indexed reduce(const pvr::Picture& picture, bool alpha) {
    std::uint32_t strongest = 0;
    std::size_t weakest = 0;
    for (std::size_t k = 0; k < picture.pixels.size(); ++k) {
        strongest = std::max(strongest, picture.pixels[k] >> 24);
        weakest = picture.pixels[k] >> 24 < picture.pixels[weakest] >> 24 ? k : weakest;
    }
    const std::uint32_t threshold = std::max(1u, (strongest + 1) / 2);
    const auto clear = [&](std::size_t k) { return alpha && (k == weakest || picture.pixels[k] >> 24 < threshold); };
    std::vector<std::size_t> places;
    std::set<std::uint16_t> colours;
    for (std::size_t k = 0; k < picture.pixels.size(); ++k) {
        if (!clear(k)) {
            places.push_back(k);
            colours.insert(psx_colour(picture.pixels[k]));
        }
    }
    std::vector<std::uint16_t> chosen(places.size());
    if (colours.size() <= 255) {
        for (std::size_t k = 0; k < places.size(); ++k) {
            chosen[k] = psx_colour(picture.pixels[places[k]]);
        }
    } else {
        pvr::Picture solid{static_cast<int>(places.size()), 1, std::vector<std::uint32_t>(places.size())};
        for (std::size_t k = 0; k < places.size(); ++k) {
            solid.pixels[k] = picture.pixels[places[k]] & 0xffffff;
        }
        pvr::reduce_colours(solid, 255);
        for (std::size_t k = 0; k < places.size(); ++k) {
            chosen[k] = psx_colour(solid.pixels[k]);
        }
    }
    Indexed out{std::vector<std::uint16_t>(256, 0), Bytes(picture.pixels.size(), 255)};
    if (alpha) {
        out.palette[255] = kMagenta;
    }
    std::map<std::uint16_t, std::uint8_t> entry;
    for (std::size_t k = 0; k < places.size(); ++k) {
        const auto [at, fresh] = entry.try_emplace(chosen[k], static_cast<std::uint8_t>(entry.size()));
        if (fresh) {
            out.palette[at->second] = chosen[k];
        }
        out.texels[places[k]] = at->second;
    }
    return out;
}

// The key of the 1555 surface the game makes of it (RenderKit::palette_create, TextureKit::upload_indexed_pixels)
std::uint64_t upload_key(const Indexed& indexed, int width, int height) {
    Bytes rows;
    rows.reserve(indexed.texels.size() * 2);
    for (const std::uint8_t index : indexed.texels) {
        const std::uint32_t c = indexed.palette[index];
        const std::uint32_t texel = c == kMagenta ? 0 : 0x8000u | (c & 31) << 10 | (c & 0x3e0) | c >> 10;
        rows.push_back(static_cast<std::uint8_t>(texel));
        rows.push_back(static_cast<std::uint8_t>(texel >> 8));
    }
    return ot_hal_texture_key(width, height, kFormatArgb1555, rows.data(), rows.size());
}

struct Size {
    std::uint32_t width = 0, height = 0;
};

// A textured face in the wide form. Its coordinates are brought down by whole repeats: a tiled face may start 60 repeats in. True when it still repeats the texture
bool write_face(Writer& out, Reader& in, std::size_t face, const Size& size, bool moved) {
    const std::uint32_t flags = in.u16(face);
    const std::size_t corners = (flags & 0x10) != 0 ? 3 : 4;
    std::uint32_t uv[2][4];
    for (std::size_t axis = 0; axis < 2; ++axis) {
        std::uint32_t low = 0xffff;
        for (std::size_t k = 0; k < 4; ++k) {
            uv[axis][k] = in.u16(face + kRawFace + 8 * axis + 2 * k);
            low = k < corners ? std::min(low, uv[axis][k]) : low;
        }
        const std::uint32_t whole = (flags & 0x20) != 0 ? low / wide::kRepeat * wide::kRepeat : 0;
        for (std::size_t k = 0; k < 4; ++k) {
            uv[axis][k] = k < corners ? uv[axis][k] - whole : uv[axis][corners - 1];
        }
    }
    out.u16(flags | wide::kFlag);
    out.u16(moved ? wide::kMovedBytes : wide::kBytes);
    out.copy(in.b, face + 4, kRawFace - 4);
    for (std::size_t k = 0; k < 4; ++k) {
        for (std::size_t axis = 0; axis < 2; ++axis) {
            const std::uint32_t side = axis == 0 ? size.width : size.height;
            out.u8(std::min((flags & 0x20) != 0 ? 255u : side - 1, uv[axis][k] * side / wide::kRepeat));
        }
    }
    out.u32(0);   // the window: PsxEnvKit::finalize_environment fills in the material's
    for (int copies = moved ? 2 : 1; copies != 0; --copies) {
        for (std::size_t k = 0; k < 4; ++k) {
            out.u16(uv[0][k]);
            out.u16(uv[1][k]);
        }
    }
    return *std::max_element(&uv[0][0], &uv[0][0] + 8) > wide::kRepeat;
}

}  // namespace

bool is_version6(const Bytes& file) { return file.size() >= 12 && file[0] == 6 && file[1] == 0 && file[2] == 2 && file[3] == 0; }

bool convert(const Bytes& file, Converted& out, std::string& error) {
    out = {};
    const auto fail = [&](const char* why) {
        error = why;
        return false;
    };
    if (!is_version6(file) || file.size() > kMaxFile) {
        return fail("not a version 6 file");
    }
    Reader in{file};
    const std::size_t tags = in.u32(4), objects = in.u32(8);
    if (objects > file.size() / kObjectBytes) {
        return fail("too many objects");
    }
    const std::size_t model_table = 12 + objects * kObjectBytes;
    const std::size_t models = in.u32(model_table);
    if (!in.ok || models > file.size() / 4 || !in.has(model_table + 4, models * 4)) {
        return fail("too many models");
    }

    // the tags, for the end of them and the wibble lists: a list's faces are the first of its object's model
    std::vector<std::size_t> moved(models, 0);
    std::size_t at = tags;
    while (in.ok && in.u32(at) != kEnd) {
        const std::uint32_t tag = in.u32(at);
        const std::size_t size = in.u32(at + 4), body = at + 8;
        if (!in.ok || size % 4 != 0 || !in.has(body, size)) {
            return fail("a tag runs past the end");
        }
        for (std::size_t list = body; tag == 6;) {
            const std::size_t object = in.u32(list);
            if (object == 0) {
                break;
            }
            const std::size_t count = in.u16(list + 12);
            if (!in.ok || object < 12 || (object - 12) % kObjectBytes != 0 || (object - 12) / kObjectBytes >= objects) {
                return fail("a wibble list names no object");
            }
            const std::size_t model = in.u16(object + 0x16);
            if (model >= models) {
                return fail("an object names no model");
            }
            moved[model] = std::max(moved[model], count);
            list += 16 + count * 16;
            if (list + 4 > body + size) {
                return fail("a wibble list runs past its tag");
            }
        }
        at = body + size;
    }
    if (!in.ok) {
        return fail("the tags run past the end");
    }
    const std::size_t tags_end = at + 4;

    // the trailing tables
    const std::size_t names_at = tags_end + models * 4;
    const std::size_t names = in.u32(names_at);
    if (!in.ok || names > kMaxTextures || !in.has(names_at + 4, names * 4)) {
        return fail("too many textures");
    }
    at = names_at + 4 + names * 4;
    if (in.u32(at) != 0 || in.u32(at + 4) != 0) {
        return fail("a palette in a version 6 file");
    }
    const std::size_t record_table = at + 8;
    const std::size_t records = in.u32(record_table);
    if (!in.ok || records > kMaxTextures || !in.has(record_table + 4, records * 4)) {
        return fail("too many texture records");
    }
    struct Texture {
        std::uint32_t flags = 0, name = 0, checksum = 0;
        int width = 0, height = 0;
        Indexed indexed;
    };
    std::vector<Texture> textures(records);
    std::vector<Size> sizes(names);
    std::vector<bool> tiled(names, false);
    std::unordered_map<std::uint64_t, std::size_t> keys;
    for (std::size_t k = 0; k < records; ++k) {
        const std::size_t record = in.u32(record_table + 4 + 4 * k);
        if (!in.has(record, 28)) {
            return fail("a texture record outside the file");
        }
        Texture& t = textures[k];
        t.flags = in.u32(record);
        t.name = in.u32(record + 12);
        t.width = static_cast<int>(in.u16(record + 16));
        t.height = static_cast<int>(in.u16(record + 18));
        const std::size_t size = in.u32(record + 24);
        if (in.u32(record + 4) != 65536 || t.name >= names || size < 8 || !in.has(record + 28, size - 8)) {
            return fail("a texture record that does not hold together");
        }
        if (t.width < 2 || t.height < 2 || t.width > 256 || t.height > 256) {
            return fail("a texture of a size the game does not take");
        }
        t.checksum = in.u32(names_at + 4 + 4 * t.name);
        pvr::Picture picture;
        if (!pvr::texels(file.data() + record + 28, size - 8, t.width, t.height, file[record + 20], file[record + 21], picture)) {
            return fail("a texture in a format that is not known");
        }
        const bool alpha = std::any_of(picture.pixels.begin(), picture.pixels.end(), [](std::uint32_t c) { return c >> 24 != 255; });
        t.indexed = reduce(picture, alpha);
        sizes[t.name] = {static_cast<std::uint32_t>(t.width), static_cast<std::uint32_t>(t.height)};
        TexturePicture full{upload_key(t.indexed, t.width, t.height), t.checksum, png::Image(t.width, t.height), alpha};
        for (std::size_t p = 0; p < picture.pixels.size(); ++p) {
            const std::uint32_t c = picture.pixels[p];
            const std::uint8_t rgba[4] = {static_cast<std::uint8_t>(c >> 16), static_cast<std::uint8_t>(c >> 8), static_cast<std::uint8_t>(c), static_cast<std::uint8_t>(c >> 24)};
            std::copy(rgba, rgba + 4, full.picture.rgba.begin() + static_cast<std::ptrdiff_t>(4 * p));
        }
        if (keys.try_emplace(full.key, k).second) {
            out.pictures.push_back(std::move(full));
        }
    }

    Writer w;
    w.b.reserve(file.size());
    w.u32(0x00020004);
    w.u32(0);   // the tags' place, below
    w.copy(file, 8, model_table + 4 - 8);
    w.b.resize(w.b.size() + 4 * models);
    for (std::size_t m = 0; m < models; ++m) {   // in the table's order with nothing between them: PsxEnvKit::finalize_environment walks from one to the next
        const std::size_t model = in.u32(model_table + 4 + 4 * m);
        const std::size_t points = in.u16(model + 2), normals = in.u16(model + 4), faces = in.u16(model + 6);
        const std::size_t head = 0x1c + 8 * (points + normals);
        if (!in.ok || !in.has(model, head)) {
            return fail("a model outside the file");
        }
        w.set32(model_table + 4 + 4 * m, static_cast<std::uint32_t>(w.b.size()));
        w.copy(file, model, head);
        std::size_t face = model + head;
        for (std::size_t f = 0; f < faces; ++f) {
            const std::uint32_t flags = in.u16(face);
            const std::size_t length = in.u16(face + 2);
            const bool textured = (flags & 1) != 0;
            if (!in.ok || length < (textured ? 0x24u : 0x10u) || length % 4 != 0 || !in.has(face, length) || (flags & wide::kFlag) != 0) {
                return fail("a face that does not hold together");
            }
            const std::size_t corners = (flags & 0x10) != 0 ? 3 : 4;
            for (std::size_t k = 0; k < corners; ++k) {
                if (file[face + 4 + k] >= points) {
                    return fail("a face names a point its model has not");
                }
            }
            if (textured) {
                const std::uint32_t name = in.u32(face + 0x10);
                if (name >= names) {
                    return fail("a face names no texture");
                }
                const Size size = sizes[name].width != 0 ? sizes[name] : Size{64, 64};   // a texture of another file
                tiled[name] = write_face(w, in, face, size, f < moved[m]) || tiled[name];
            } else {
                w.copy(file, face, length);
            }
            face += length;
        }
    }
    w.align();
    w.set32(4, static_cast<std::uint32_t>(w.b.size()));
    w.copy(file, tags, tags_end - tags);
    w.copy(file, tags_end, names_at + 4 + 4 * names - tags_end);
    w.u32(0);
    std::map<std::uint32_t, const Texture*> palettes;   // one a texture; two records of one texture share it
    for (const Texture& t : textures) {
        palettes.try_emplace(t.checksum, &t);
    }
    w.u32(static_cast<std::uint32_t>(palettes.size()));
    for (const auto& [name, t] : palettes) {
        w.u32(name);
        for (const std::uint16_t c : t->indexed.palette) {
            w.u16(c);
        }
    }
    w.u32(static_cast<std::uint32_t>(records));
    const std::size_t table = w.b.size();
    w.b.resize(table + 4 * records);
    for (std::size_t k = 0; k < records; ++k) {
        const Texture& t = textures[k];
        w.set32(table + 4 * k, static_cast<std::uint32_t>(w.b.size()));
        w.u32(t.flags | 1);   // "tiled": only an assertion reads it (PsxSpool::load_texture_references), about a texture two files share and only one calls tiled
        w.u32(256);
        w.u32(t.checksum);
        w.u32(t.name);
        w.u16(static_cast<std::uint32_t>(t.width));
        w.u16(static_cast<std::uint32_t>(t.height));
        for (std::size_t y = 0; y < static_cast<std::size_t>(t.height); ++y) {
            w.copy(t.indexed.texels, y * static_cast<std::size_t>(t.width), static_cast<std::size_t>(t.width));
            if (t.width % 2 != 0) {
                w.u8(0);
            }
        }
        w.align();
    }
    if (!in.ok) {
        return fail("a table outside the file");
    }
    for (TexturePicture& p : out.pictures) {
        p.tiled = std::any_of(textures.begin(), textures.end(), [&](const Texture& t) { return t.checksum == p.checksum && tiled[t.name]; });
    }
    out.file = std::move(w.b);
    return true;
}

}  // namespace thpsource2::psx6
