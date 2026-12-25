// The game's own letters for the trophy card: INGAME1.FNT, the font of NEW GAP! and the song titles, read as a file and drawn into the card's picture on the processor. The level's
// PANEL.PRE has the copy the game draws; the loose file is the other. A letter whose redrawn or upscaled picture the player has (the texture pack: <key>.png) is drawn from that.
// Portable, any thread. The file: docs/launcher/fonts.md, "A glyph's texture key". Test: trophy_card_test.cpp.
#pragma once

#include "../../hal/texture_key_hash.h"
#include "../../launcher/trophy_art.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace opentony::kitdll::trophycards {

namespace art = opentony::trophies::art;

struct Canvas {
    int width = 0, height = 0;
    std::vector<float> rgba;   // the alpha multiplied in
    Canvas(int w, int h) : width(w), height(h), rgba(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u) {}
    void paint(int x, int y, art::Colour c, float a) {
        if (x < 0 || y < 0 || x >= width || y >= height || a <= 0.0f) {
            return;
        }
        float* at = rgba.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4u;
        a = std::min(a, 1.0f);
        const float over[4] = {c.r * a, c.g * a, c.b * a, a};
        for (int k = 0; k < 4; ++k) {
            at[k] = over[k] + at[k] * (1.0f - a);
        }
    }
};

// A picture of texels drawn over any rectangle of the canvas: larger with blended texels (as the game's letters) or whole ones, smaller as the mean of what a pixel covers
struct Texels {
    int width = 0, height = 0;          // of the array
    std::vector<std::uint8_t> rgba;     // the alpha not multiplied in
};
// `across` x `down` texels of it, from its top left, over (left, top) to (right, bottom); `colour(texel)`: what a texel is painted as
template <typename Paint>
void stamp(Canvas& canvas, const Texels& from, float across, float down, float left, float top, float right, float bottom, bool whole, const Paint& colour) {
    if (right <= left || bottom <= top || across < 1.0f || down < 1.0f) {
        return;
    }
    const float u = across / (right - left), v = down / (bottom - top);   // texels a pixel
    const int n = std::clamp(static_cast<int>(std::ceil(std::max(u, v))), 4, 12);
    const int last_x = static_cast<int>(across) - 1, last_y = static_cast<int>(down) - 1;
    const auto add = [&](int x, int y, float share, float (&sum)[4]) {
        const std::uint8_t* t = from.rgba.data() + (static_cast<std::size_t>(std::clamp(y, 0, last_y)) * static_cast<std::size_t>(from.width) + static_cast<std::size_t>(std::clamp(x, 0, last_x))) * 4u;
        const float a = static_cast<float>(t[3]) / 255.0f * share;
        for (int k = 0; k < 3; ++k) {
            sum[k] += static_cast<float>(t[k]) / 255.0f * a;
        }
        sum[3] += a;
    };
    for (int y = static_cast<int>(std::floor(top)); y < static_cast<int>(std::ceil(bottom)); ++y) {
        for (int x = static_cast<int>(std::floor(left)); x < static_cast<int>(std::ceil(right)); ++x) {
            float sum[4] = {};
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n; ++i) {
                    const float px = static_cast<float>(x) + (static_cast<float>(i) + 0.5f) / static_cast<float>(n), py = static_cast<float>(y) + (static_cast<float>(j) + 0.5f) / static_cast<float>(n);
                    if (px < left || px >= right || py < top || py >= bottom) {
                        continue;
                    }
                    const float tx = (px - left) * u, ty = (py - top) * v;
                    if (whole) {
                        add(static_cast<int>(tx), static_cast<int>(ty), 1.0f, sum);
                        continue;
                    }
                    const float fx = std::floor(tx - 0.5f), fy = std::floor(ty - 0.5f), ax = tx - 0.5f - fx, ay = ty - 0.5f - fy;
                    const int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy);
                    add(x0, y0, (1.0f - ax) * (1.0f - ay), sum);
                    add(x0 + 1, y0, ax * (1.0f - ay), sum);
                    add(x0, y0 + 1, (1.0f - ax) * ay, sum);
                    add(x0 + 1, y0 + 1, ax * ay, sum);
                }
            }
            if (sum[3] > 0.0f) {
                canvas.paint(x, y, colour(art::Colour{sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3]}), sum[3] / static_cast<float>(n * n));
            }
        }
    }
}

struct Glyph {
    int width = 0, rows = 0, base = 0;   // pixels; the row it stands on, from its top
    std::uint64_t key = 0;               // of the texture the game makes of it
    Texels picture;                      // its sides padded up to powers of two, as the texture; larger when it is the player's
    float detail = 1.0f;                 // texels a font pixel
};

// A file out of a .PRE's bytes (a count, then per file a NUL-ended name, the size and the bytes, each at a multiple of 4), its name in small letters; empty without it
inline std::vector<std::uint8_t> pack_entry(const std::vector<std::uint8_t>& b, const std::string& wanted) {
    const auto word = [&b](std::size_t at) { return static_cast<std::uint32_t>(b[at] | b[at + 1] << 8 | b[at + 2] << 16) | static_cast<std::uint32_t>(b[at + 3]) << 24; };
    const std::uint32_t count = b.size() >= 4 ? word(0) : 0;
    std::size_t at = 4;
    for (std::uint32_t k = 0; k < count; ++k) {
        std::string name;
        for (; at < b.size() && b[at] != 0; ++at) {
            name += static_cast<char>(b[at] >= 'A' && b[at] <= 'Z' ? b[at] - 'A' + 'a' : b[at]);
        }
        at = (at + 4) & ~std::size_t{3};
        if (at + 4 > b.size()) {
            break;
        }
        const std::size_t size = word(at);
        at += 4;
        if (size > b.size() - at) {
            break;
        }
        if (name == wanted) {
            return {b.begin() + static_cast<std::ptrdiff_t>(at), b.begin() + static_cast<std::ptrdiff_t>(at + size)};
        }
        at = (at + size + 3) & ~std::size_t{3};
    }
    return {};
}

// The game's 2D layer is 512 x 240 on a 640 x 480 picture
inline constexpr float kFontAcross = 1.25f, kFontDown = 2.0f;

class GameFont {
public:
    bool whole_texels = false;   // the HUD's Sharp filter

    // a .FNT's bytes; false when it is not one with the letters and figures
    bool parse(const std::uint8_t* bytes, std::size_t size) {
        glyphs_.clear();
        const auto word = [&](std::size_t at) { return static_cast<std::uint32_t>(bytes[at] | bytes[at + 1] << 8 | bytes[at + 2] << 16) | static_cast<std::uint32_t>(bytes[at + 3]) << 24; };
        const std::uint32_t count = size >= 4 ? word(0) : 0;
        if (count < kLeastGlyphs || count > 255 || size < 4 + 16 * static_cast<std::size_t>(count) + 32) {
            return false;
        }
        const std::size_t palette = 4 + 16 * static_cast<std::size_t>(count);
        std::vector<Glyph> made;
        std::size_t at = palette + 32;
        for (std::uint32_t k = 0; k < count; ++k) {
            const std::size_t record = 4 + 16 * static_cast<std::size_t>(k);
            const std::uint32_t stride = word(record);
            Glyph g;
            g.rows = static_cast<int>(word(record + 4) & 0xff);
            g.base = static_cast<int>(word(record + 8) & 0xff);
            g.width = static_cast<int>(word(record + 12) & 0xff);
            if (stride > 64 || g.rows == 0 || g.width == 0) {
                return false;
            }
            const std::size_t units = static_cast<std::size_t>(g.rows) * stride;
            if (units * 2 > size - at) {
                return false;
            }
            const int drawn = std::min(g.width, static_cast<int>(stride) * 4);
            const auto padded = [](int n) { int p = 1; while (p < n) { p *= 2; } return p; };
            g.picture.width = padded(drawn);
            g.picture.height = padded(g.rows);
            const std::size_t texels = static_cast<std::size_t>(g.picture.width) * static_cast<std::size_t>(g.picture.height);
            g.picture.rgba.assign(texels * 4, 0);
            std::vector<std::uint8_t> texture(texels * 2, 0);   // ARGB1555, for its key
            for (int y = 0; y < g.rows; ++y) {
                for (int x = 0; x < drawn; ++x) {
                    const std::uint8_t pair = bytes[at + static_cast<std::size_t>(y) * stride * 2 + static_cast<std::size_t>(x / 2)];
                    const std::size_t entry = palette + 2 * static_cast<std::size_t>((x & 1) != 0 ? pair >> 4 : pair & 15);
                    const int psx = bytes[entry] | bytes[entry + 1] << 8;
                    if (psx == 0) {
                        continue;
                    }
                    const int r = psx & 31, green = psx >> 5 & 31, b = psx >> 10 & 31, argb = 0x8000 | r << 10 | green << 5 | b;
                    const std::size_t to = static_cast<std::size_t>(y) * static_cast<std::size_t>(g.picture.width) + static_cast<std::size_t>(x);
                    texture[to * 2] = static_cast<std::uint8_t>(argb);
                    texture[to * 2 + 1] = static_cast<std::uint8_t>(argb >> 8);
                    const int channels[3] = {r, green, b};
                    for (std::size_t c = 0; c < 3; ++c) {
                        g.picture.rgba[to * 4 + c] = static_cast<std::uint8_t>(channels[c] << 3 | channels[c] >> 2);
                    }
                    g.picture.rgba[to * 4 + 3] = 255;
                }
            }
            g.key = ot_hal_texture_key(g.picture.width, g.picture.height, 2 /* ARGB1555 */, texture.data(), texture.size());
            g.width = drawn;
            made.push_back(std::move(g));
            at = std::min(at + units * 2 + (units & 1) * 2, size);
        }
        glyphs_ = std::move(made);
        return true;
    }
    [[nodiscard]] bool ready() const { return !glyphs_.empty(); }
    [[nodiscard]] const std::vector<Glyph>& glyphs() const { return glyphs_; }

    // the player's pictures: `find(key, texels)` true with one. Not the texture's shape, or smaller: the game's own stays, as in the game
    template <typename Find>
    int replace(const Find& find) {
        int replaced = 0;
        for (Glyph& g : glyphs_) {
            Texels t;
            if (find(g.key, t) && t.width >= g.picture.width && t.height >= g.picture.height && static_cast<std::int64_t>(t.width) * g.picture.height == static_cast<std::int64_t>(t.height) * g.picture.width &&
                t.rgba.size() == static_cast<std::size_t>(t.width) * static_cast<std::size_t>(t.height) * 4u) {
                g.detail *= static_cast<float>(t.width) / static_cast<float>(g.picture.width);
                g.picture = std::move(t);
                ++replaced;
            }
        }
        return replaced;
    }

    // how wide a line is and the line drawn; `size` as the game's messages have it (1: a font pixel is a layer pixel), `unit` pixels a 480th of the picture
    [[nodiscard]] float width(const std::string& text, float size, float unit) const {
        return walk(text, [](const Glyph&, float) {}) * size * kFontAcross * unit;
    }
    // each letter with its shadow, two font pixels right and down, as the game's
    void draw(Canvas& canvas, float left, float baseline, const std::string& text, float size, float unit, art::Colour colour) const {
        const float across = size * kFontAcross * unit, down = size * kFontDown * unit, line = std::round(baseline);
        for (const bool shadow : {true, false}) {
            const float off = shadow ? 2.0f : 0.0f;
            walk(text, [&](const Glyph& g, float along) {
                const float x = left + (along + off) * across, y = line + (off - static_cast<float>(g.base)) * down;
                stamp(canvas, g.picture, static_cast<float>(g.width) * g.detail, static_cast<float>(g.rows) * g.detail, x, y, x + static_cast<float>(g.width) * across, y + static_cast<float>(g.rows) * down,
                      whole_texels, [&](art::Colour t) {
                          return shadow ? art::Colour{} : art::Colour{std::min(t.r * colour.r * kLight, 1.0f), std::min(t.g * colour.g * kLight, 1.0f), std::min(t.b * colour.b * kLight, 1.0f)};
                      });
            });
        }
    }

private:
    static constexpr std::uint32_t kLeastGlyphs = 0x2e;   // the letters, the figures and ? ! : . , - % + ' #
    static constexpr float kLight = 1.4f;                 // the messages' letters are 1: a little lighter on the panel, their metal still seen
    static constexpr float kSpacing = 2.0f;               // Mess_LoadFont's
    std::vector<Glyph> glyphs_;

    // FontTools::glyph_index (mapping 0) of UTF-8; -1: a space
    [[nodiscard]] int glyph_of(const std::string& text, std::size_t& at) const {
        const auto c = static_cast<unsigned char>(text[at++]);
        if (c >= 'A' && c <= 'Z') {
            return c - 'A';
        }
        if (c >= 'a' && c <= 'z') {
            return c - 'a';
        }
        if (c >= '0' && c <= '9') {
            return c - '0' + 26;
        }
        if (c >= 0xc0) {
            const unsigned char next = at < text.size() ? static_cast<unsigned char>(text[at]) : 0;
            while (at < text.size() && (static_cast<unsigned char>(text[at]) & 0xc0) == 0x80) {
                ++at;
            }
            constexpr std::size_t kEAcute = 0x33;
            return c == 0xc3 && (next == 0xa9 || next == 0x89) ? (kEAcute < glyphs_.size() ? static_cast<int>(kEAcute) : 'E' - 'A') : -1;
        }
        static const std::string kMarks = "?!:.,-%+'#";
        const std::size_t mark = kMarks.find(static_cast<char>(c));
        return mark != std::string::npos ? 0x24 + static_cast<int>(mark) : -1;
    }
    template <typename Each>
    float walk(const std::string& text, const Each& each) const {   // in font pixels
        float x = 0.0f;
        for (std::size_t at = 0; at < text.size() && !glyphs_.empty();) {
            if (const int glyph = glyph_of(text, at); glyph >= 0) {
                const Glyph& g = glyphs_[static_cast<std::size_t>(glyph)];
                each(g, x);
                x += static_cast<float>(g.width) + kSpacing;
            } else {
                x += static_cast<float>(glyphs_[0].width) * 0.75f;
            }
        }
        return x;
    }
};

}  // namespace opentony::kitdll::trophycards
