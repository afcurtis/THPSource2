// What the launcher's music player is drawn with (plans LauncherMusic.md M3; docs/launcher/home.md "Music"): a compact disc, a brushed metal front and a dot-matrix display, all from ImGui's
// shapes, no pictures. Our own design: no brand's logo, player or disc. The sizes come in pixels, already scaled.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

#include "imgui.h"
#include "level_bars.hpp"

namespace thpsource2::deck {

inline constexpr float kPi = 3.14159265f;

inline ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) { return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }

// A ring from `r0` to `r1` with a colour for each angle (radians) and place between its edges (0..1), smooth between them. Both edges fade out over a pixel, as ImGui's own shapes do
template <typename Colour>
void ring(ImDrawList* draw, ImVec2 c, float r0, float r1, int around, int across, Colour colour) {
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    const float fade = std::min(0.5f, (r1 - r0) * 0.25f);
    const int rows = across + 3;   // the places across, with a clear one outside each edge
    draw->PrimReserve(around * (rows - 1) * 6, (around + 1) * rows);
    const unsigned int first = draw->_VtxCurrentIdx;
    for (int a = 0; a <= around; ++a) {
        const float angle = 2.0f * kPi * static_cast<float>(a) / static_cast<float>(around), x = std::cos(angle), y = std::sin(angle);
        for (int k = 0; k < rows; ++k) {
            const bool clear = k == 0 || k == rows - 1;
            const float t = static_cast<float>(std::clamp(k - 1, 0, across)) / static_cast<float>(across);
            const float r = k == 0 ? r0 - fade : k == rows - 1 ? r1 + fade : r0 + fade + (r1 - r0 - 2.0f * fade) * t;
            ImVec4 shade = colour(angle, t);
            shade.w *= clear ? 0.0f : 1.0f;
            draw->PrimWriteVtx(ImVec2(c.x + x * r, c.y + y * r), uv, ImGui::ColorConvertFloat4ToU32(shade));
        }
    }
    for (int a = 0; a < around; ++a) {
        for (int k = 0; k + 1 < rows; ++k) {
            const unsigned int at = first + static_cast<unsigned int>(a * rows + k), over = at + static_cast<unsigned int>(rows);
            for (const unsigned int v : {at, at + 1, over + 1, at, over + 1, over}) {
                draw->PrimWriteIdx(static_cast<ImDrawIdx>(v));
            }
        }
    }
}

// Straight pieces enough for a circle of radius `r` pixels to look round: none is a twentieth of a pixel off it
inline int round_pieces(float r) { return std::clamp(static_cast<int>(std::ceil(kPi / std::acos(1.0f - std::min(0.05f / std::max(r, 1.0f), 0.5f)))), 48, 512); }

// The next UTF-8 character's bytes at `at`
inline std::size_t character(const std::string& text, std::size_t at) {
    std::size_t end = at + 1;
    while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0u) == 0x80u) {
        ++end;
    }
    return end - at;
}

// `text` on a circle of radius `r` (its letters' middle), its centre at `angle`, read from outside; at most `arc` radians long: smaller letters first, then cut
inline void round_text(ImDrawList* draw, ImVec2 c, float r, float angle, float arc, float size, const std::string& text, ImU32 ink) {
    ImFont* font = ImGui::GetFont();
    const auto length = [&](const std::string& s, float at_size) { return font->CalcTextSizeA(at_size, FLT_MAX, 0.0f, s.c_str()).x; };
    const float room = arc * r;
    std::string shown = text;
    size = std::clamp(size * room / std::max(1.0f, length(shown, size)), size * 0.65f, size);
    while (!shown.empty() && length(shown, size) > room) {
        while (!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xc0u) == 0x80u) {
            shown.pop_back();
        }
        if (!shown.empty()) {
            shown.pop_back();
        }
    }
    const ImVec2 base(std::floor(c.x), std::floor(c.y));   // each letter is laid at the centre, inside the clip rectangle (ImGui leaves out one that is not), then turned to its place
    float along = -length(shown, size) * 0.5f;
    for (std::size_t at = 0; at < shown.size();) {
        const std::size_t bytes = character(shown, at);
        const char* begin = shown.c_str() + at;
        const float wide = font->CalcTextSizeA(size, FLT_MAX, 0.0f, begin, begin + bytes).x;
        const float turn = angle + (along + wide * 0.5f) / r + kPi * 0.5f, cosine = std::cos(turn), sine = std::sin(turn);
        const int from = draw->VtxBuffer.Size;
        draw->AddText(font, size, base, ink, begin, begin + bytes);
        for (int v = from; v < draw->VtxBuffer.Size; ++v) {
            ImVec2& p = draw->VtxBuffer[v].pos;
            const float x = p.x - base.x - wide * 0.5f, y = p.y - base.y - size * 0.5f - r;
            p = ImVec2(c.x + x * cosine - y * sine, c.y + x * sine + y * cosine);
        }
        along += wide;
        at += bytes;
    }
}

// The disc, `turn` radians round. `album` and `below` are printed on its label; a small one (the header's) has a mark instead, to see it turn by
inline void disc(ImDrawList* draw, ImVec2 c, float r, float turn, const std::string& album, const std::string& below, bool small) {
    static constexpr ImVec4 kLabels[] = {{0.75f, 0.29f, 0.11f, 1.0f}, {0.11f, 0.33f, 0.56f, 1.0f}, {0.13f, 0.43f, 0.29f, 1.0f},
                                         {0.45f, 0.19f, 0.47f, 1.0f}, {0.62f, 0.13f, 0.20f, 1.0f}, {0.16f, 0.18f, 0.23f, 1.0f}};
    unsigned int hash = 2166136261u;
    for (const char ch : album) {
        hash = (hash ^ static_cast<unsigned char>(ch)) * 16777619u;
    }
    const ImVec4 label = kLabels[hash % std::size(kLabels)];
    const int around = round_pieces(r);
    // the light stays where it is as the disc turns, but for a small sway: two bright fans across from each other, the colours on both sides of them
    const float light = -0.95f + 0.10f * std::sin(turn);
    ring(draw, c, r * 0.30f, r, around, small ? 2 : 6, [&](float angle, float t) {
        const float off = std::remainder(angle - light, kPi);   // from the nearer fan's middle
        const float shine = std::exp(-off * off * 14.0f), colours = std::exp(-(std::fabs(off) - 0.62f) * (std::fabs(off) - 0.62f) * 9.0f);
        float red = 0.0f, green = 0.0f, blue = 0.0f;
        const float hue = std::fabs(off) * 0.95f - 0.18f + t * 0.42f;
        ImGui::ColorConvertHSVtoRGB(hue - std::floor(hue), 0.62f, 1.0f, red, green, blue);
        const float grey = 0.60f + 0.10f * t;
        const ImVec4 silver = mix(ImVec4(grey, grey, grey * 1.04f, 1.0f), ImVec4(1.0f, 1.0f, 1.0f, 1.0f), shine * 0.92f);
        return mix(silver, ImVec4(red, green, blue, 1.0f), colours * 0.62f);
    });
    const float line = std::max(1.0f, r * 0.012f);
    draw->AddCircle(c, r - line * 0.5f, IM_COL32(120, 124, 134, 255), around, line);   // (its outer edge is the disc's: both fade over the same pixel)
    draw->AddCircleFilled(c, r * 0.64f, ImGui::ColorConvertFloat4ToU32(label), around);
    ring(draw, c, r * 0.30f, r * 0.64f, around, 1, [&](float angle, float) {   // the same light on the print, fainter
        const float off = std::remainder(angle - light, kPi);
        return ImVec4(1.0f, 1.0f, 1.0f, 0.22f * std::exp(-off * off * 9.0f));
    });
    const ImU32 ink = IM_COL32(255, 255, 255, 235);
    if (small) {
        const float x = std::cos(turn), y = std::sin(turn);
        for (const float side : {-1.0f, 1.0f}) {
            draw->AddLine(ImVec2(c.x + x * r * 0.36f * side, c.y + y * r * 0.36f * side), ImVec2(c.x + x * r * 0.58f * side, c.y + y * r * 0.58f * side), ink, std::max(1.5f, r * 0.14f));
        }
    } else {
        draw->AddCircle(c, r * 0.61f, IM_COL32(255, 255, 255, 90), around, line);
        round_text(draw, c, r * 0.485f, turn - kPi * 0.5f, 3.3f, r * 0.17f, album, ink);
        round_text(draw, c, r * 0.485f, turn + kPi * 0.5f, 1.9f, r * 0.115f, below, IM_COL32(255, 255, 255, 190));
        for (const float side : {0.0f, kPi}) {   // a dot between the two at each side
            const float at = turn + side + 0.36f * (side == 0.0f ? 1.0f : -1.0f);
            draw->AddCircleFilled(ImVec2(c.x + std::cos(at) * r * 0.485f, c.y + std::sin(at) * r * 0.485f), r * 0.018f, ink, 12);
        }
    }
    draw->AddCircleFilled(c, r * 0.30f, IM_COL32(196, 200, 208, 255), around);   // the clear middle, and the hole on its spindle
    draw->AddCircle(c, r * 0.30f, IM_COL32(110, 114, 124, 255), around, line);
    if (!small) {
        draw->AddCircle(c, r * 0.235f, IM_COL32(150, 154, 164, 255), around, line);
        draw->AddCircle(c, r * 0.22f, IM_COL32(236, 238, 242, 255), around, line);
    }
    draw->AddCircleFilled(c, r * 0.12f, IM_COL32(40, 42, 48, 255), around);
    draw->AddCircleFilled(ImVec2(c.x - r * 0.02f, c.y - r * 0.02f), r * 0.075f, IM_COL32(126, 130, 140, 255), around);
}

// A brushed metal plate: a line of its own shade for each row of pixels, inside rounded corners
inline void metal(ImDrawList* draw, ImVec2 lo, ImVec2 hi, float rounding, bool light) {
    const ImVec4 top = light ? ImVec4(0.93f, 0.935f, 0.95f, 1.0f) : ImVec4(0.255f, 0.265f, 0.29f, 1.0f), bottom = light ? ImVec4(0.75f, 0.76f, 0.785f, 1.0f) : ImVec4(0.135f, 0.14f, 0.16f, 1.0f);
    lo = ImVec2(std::floor(lo.x), std::floor(lo.y));
    hi = ImVec2(std::floor(hi.x), std::floor(hi.y));
    const int rows = static_cast<int>(hi.y - lo.y);
    std::uint32_t seed = 0x2f6e2b1u;
    float grain = 0.0f;
    for (int k = 0; k < rows; ++k) {
        seed = seed * 1664525u + 1013904223u;
        grain = grain * 0.45f + (static_cast<float>(seed >> 20) / 4096.0f - 0.5f) * (light ? 0.055f : 0.035f);
        const float y = static_cast<float>(k) + 0.5f, from_edge = std::min(y, static_cast<float>(rows) - y);
        const float in = from_edge < rounding ? rounding - std::sqrt(std::max(0.0f, rounding * rounding - (rounding - from_edge) * (rounding - from_edge))) : 0.0f;
        ImVec4 shade = mix(top, bottom, y / static_cast<float>(rows));
        shade = ImVec4(shade.x + grain, shade.y + grain, shade.z + grain, 1.0f);
        const float row = lo.y + static_cast<float>(k);
        draw->AddRectFilled(ImVec2(lo.x + in, row), ImVec2(hi.x - in, row + 1.0f), ImGui::ColorConvertFloat4ToU32(shade));
    }
    draw->AddRect(lo, hi, light ? IM_COL32(140, 146, 158, 255) : IM_COL32(84, 88, 98, 255), rounding);
}

// ---- The display: letters of 5 by 7 dots

// ' ' to '_', five columns each, the top dot the lowest bit; small letters are shown as capitals
inline constexpr std::uint8_t kDots[64][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5f, 0x00, 0x00}, {0x00, 0x07, 0x00, 0x07, 0x00}, {0x14, 0x7f, 0x14, 0x7f, 0x14}, {0x24, 0x2a, 0x7f, 0x2a, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62},
    {0x36, 0x49, 0x55, 0x22, 0x50}, {0x00, 0x05, 0x03, 0x00, 0x00}, {0x00, 0x1c, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1c, 0x00}, {0x14, 0x08, 0x3e, 0x08, 0x14}, {0x08, 0x08, 0x3e, 0x08, 0x08},
    {0x00, 0x50, 0x30, 0x00, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x60, 0x60, 0x00, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02}, {0x3e, 0x51, 0x49, 0x45, 0x3e}, {0x00, 0x42, 0x7f, 0x40, 0x00},
    {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4b, 0x31}, {0x18, 0x14, 0x12, 0x7f, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3c, 0x4a, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03},
    {0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1e}, {0x00, 0x36, 0x36, 0x00, 0x00}, {0x00, 0x56, 0x36, 0x00, 0x00}, {0x08, 0x14, 0x22, 0x41, 0x00}, {0x14, 0x14, 0x14, 0x14, 0x14},
    {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06}, {0x32, 0x49, 0x79, 0x41, 0x3e}, {0x7e, 0x11, 0x11, 0x11, 0x7e}, {0x7f, 0x49, 0x49, 0x49, 0x36}, {0x3e, 0x41, 0x41, 0x41, 0x22},
    {0x7f, 0x41, 0x41, 0x22, 0x1c}, {0x7f, 0x49, 0x49, 0x49, 0x41}, {0x7f, 0x09, 0x09, 0x09, 0x01}, {0x3e, 0x41, 0x49, 0x49, 0x7a}, {0x7f, 0x08, 0x08, 0x08, 0x7f}, {0x00, 0x41, 0x7f, 0x41, 0x00},
    {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41}, {0x7f, 0x40, 0x40, 0x40, 0x40}, {0x7f, 0x02, 0x0c, 0x02, 0x7f}, {0x7f, 0x04, 0x08, 0x10, 0x7f}, {0x3e, 0x41, 0x41, 0x41, 0x3e},
    {0x7f, 0x09, 0x09, 0x09, 0x06}, {0x3e, 0x41, 0x51, 0x21, 0x5e}, {0x7f, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7f, 0x01, 0x01}, {0x3f, 0x40, 0x40, 0x40, 0x3f},
    {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f}, {0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}, {0x00, 0x7f, 0x41, 0x41, 0x00},
    {0x02, 0x04, 0x08, 0x10, 0x20}, {0x00, 0x41, 0x41, 0x7f, 0x00}, {0x04, 0x02, 0x01, 0x02, 0x04}, {0x40, 0x40, 0x40, 0x40, 0x40}};

inline bool dots_have(const std::string& text) {   // else the display writes it in the launcher's font (a pack's title may be in any alphabet)
    return std::all_of(text.begin(), text.end(), [](char ch) { return ch >= ' ' && ch <= 'z'; });
}
inline float dots_width(const std::string& text, float dot) { return text.empty() ? 0.0f : (static_cast<float>(text.size()) * 6.0f - 1.0f) * dot; }

// At `at`, a dot's pitch `dot`; only whole columns between `left` and `right`, as a real display scrolls
inline void dots(ImDrawList* draw, ImVec2 at, float dot, const std::string& text, ImU32 ink, float left, float right) {
    const float lit = dot - (dot >= 3.0f ? std::max(1.0f, std::floor(dot * 0.25f)) : 0.0f);
    for (std::size_t k = 0; k < text.size(); ++k) {
        const char ch = text[k] >= 'a' && text[k] <= 'z' ? static_cast<char>(text[k] - 32) : text[k];
        if (ch < ' ' || ch > '_') {
            continue;
        }
        for (int column = 0; column < 5; ++column) {
            const float x = at.x + (static_cast<float>(k) * 6.0f + static_cast<float>(column)) * dot;
            if (x < left - 0.01f || x + dot > right + 0.01f) {
                continue;
            }
            for (int row = 0; row < 7; ++row) {
                if ((kDots[ch - ' '][column] >> row & 1) != 0) {
                    const float y = at.y + static_cast<float>(row) * dot;
                    draw->AddRectFilled(ImVec2(x, y), ImVec2(x + lit, y + lit), ink);
                }
            }
        }
    }
}

// How far a text `width` long has moved in `room` after `seconds`: still when it fits, else it waits, then goes round (the next one `gap` behind it)
inline float scrolled(float width, float room, float gap, float speed, double seconds) {
    if (width <= room) {
        return 0.0f;
    }
    constexpr double kWait = 2.0;
    const double round = (width + gap) / speed;
    return static_cast<float>(std::max(0.0, std::fmod(seconds, kWait + round) - kWait) * speed);
}

inline constexpr ImU32 kInk = IM_COL32(120, 226, 255, 255), kInkDim = IM_COL32(86, 164, 196, 255);

inline void glass(ImDrawList* draw, ImVec2 lo, ImVec2 hi, float rounding) {
    draw->AddRectFilled(ImVec2(lo.x - 2.0f, lo.y - 2.0f), ImVec2(hi.x + 2.0f, hi.y + 2.0f), IM_COL32(10, 12, 16, 255), rounding + 2.0f);
    draw->AddRectFilled(lo, hi, IM_COL32(9, 30, 48, 255), rounding);
    draw->AddRectFilledMultiColor(ImVec2(lo.x + rounding, lo.y + 1.0f), ImVec2(hi.x - rounding, (lo.y + hi.y) * 0.5f), IM_COL32(60, 120, 150, 46), IM_COL32(60, 120, 150, 46), IM_COL32(60, 120, 150, 0),
                                  IM_COL32(60, 120, 150, 0));
}

inline void bars(ImDrawList* draw, ImVec2 lo, ImVec2 hi, const LevelBars& levels, float dot) {
    const float pitch = std::floor((hi.x - lo.x) / static_cast<float>(LevelBars::kBands)), step = std::max(2.0f, dot * 1.5f), gap = std::max(1.0f, std::floor(step * 0.34f));
    const int rows = std::max(1, static_cast<int>((hi.y - lo.y) / step));
    for (std::size_t k = 0; k < LevelBars::kBands; ++k) {
        const float x = lo.x + static_cast<float>(k) * pitch;
        const int lit = static_cast<int>(std::lround(levels.levels()[k] * static_cast<float>(rows))), peak = static_cast<int>(std::lround(levels.peaks()[k] * static_cast<float>(rows)));
        for (int row = 0; row < rows; ++row) {
            const float y = hi.y - static_cast<float>(row + 1) * step;
            const ImU32 ink = row < lit ? (row >= rows * 4 / 5 ? IM_COL32(255, 176, 84, 255) : kInk) : row + 1 == peak ? kInkDim : row == 0 ? IM_COL32(86, 164, 196, 110) : IM_COL32(86, 164, 196, 26);
            draw->AddRectFilled(ImVec2(x, y), ImVec2(x + pitch - gap, y + step - gap), ink);
        }
    }
}

// ---- The buttons' signs, `h` the button's height

enum class Sign { Play, Pause, Previous, Next };
inline void sign(ImDrawList* draw, ImVec2 c, float h, Sign which, ImU32 ink) {
    const float a = h * 0.17f;
    if (which == Sign::Pause) {
        for (const float side : {-1.0f, 1.0f}) {
            draw->AddRectFilled(ImVec2(c.x + side * a * 0.62f - a * 0.32f, c.y - a), ImVec2(c.x + side * a * 0.62f + a * 0.32f, c.y + a), ink);
        }
    } else if (which == Sign::Play) {
        draw->AddTriangleFilled(ImVec2(c.x - a * 0.7f, c.y - a * 1.1f), ImVec2(c.x + a * 1.15f, c.y), ImVec2(c.x - a * 0.7f, c.y + a * 1.1f), ink);
    } else {
        const float way = which == Sign::Next ? 1.0f : -1.0f;
        for (const float at : {-1.15f, -0.1f}) {
            ImVec2 p[3] = {ImVec2(c.x + way * a * at, c.y - a * 0.9f), ImVec2(c.x + way * a * (at + 1.05f), c.y), ImVec2(c.x + way * a * at, c.y + a * 0.9f)};
            if (way < 0.0f) {   // clockwise, for the smooth edges
                std::swap(p[1], p[2]);
            }
            draw->AddTriangleFilled(p[0], p[1], p[2], ink);
        }
        const float x = c.x + way * a * 1.1f;
        draw->AddRectFilled(ImVec2(x - a * 0.16f, c.y - a * 0.9f), ImVec2(x + a * 0.16f, c.y + a * 0.9f), ink);
    }
}

}  // namespace thpsource2::deck
