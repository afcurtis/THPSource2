// The trophy card's picture (plans trophies.md T7): a dark rounded panel with a thin edge in the grade's colour, the cup, and three lines of text, drawn once at the size it is shown at.
// Portable; the letters come from the caller (standalone_trophy_card.cpp: the system's font; trophy_card_test.cpp: boxes). Any thread.
#pragma once

#include "trophy_cards.hpp"

#include "../../launcher/trophy_art.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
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

struct Picture {
    int width = 0, height = 0;
    int margin = 0;                    // of its shadow, each side: the panel is inside it
    std::vector<std::uint8_t> rgba;    // the alpha multiplied in, top row first
};

// In units of a 480 line picture
inline constexpr float kPanelHeight = 50.0f, kNarrowest = 170.0f, kWidest = 290.0f, kClock = 55.0f, kShadow = 7.0f, kTextFrom = 53.0f, kTextTo = 13.0f;

// The widest a card may be (in its own units) in a picture so wide, `hud` the HUD's size and `side` its distance from the edge: on 4:3 a long name would reach the game's clock,
// kClock each side of the middle
inline float widest(float picture, float side, float hud) { return std::clamp((picture * 0.5f - side) / hud - kClock, kNarrowest, kWidest); }

// `letters`: float width(text, pixels, heading) and draw(canvas, x, baseline, text, pixels, heading, colour, spacing); `scale`: pixels a unit
template <typename Letters>
Picture card_picture(const Card& card, float scale, float most, const Letters& letters) {
    const std::string head = card.head(), title = card.title(), foot = card.foot();
    const float head_px = 8.2f * scale, foot_px = 9.5f * scale, spacing = 0.9f * scale;
    float title_px = 14.5f * scale;
    const float room = (most - kTextFrom - kTextTo) * scale;
    if (const float wide = letters.width(title, title_px, true); wide > room) {
        title_px *= room / wide;
    }
    const float text = std::max({letters.width(head, head_px, true) + spacing * static_cast<float>(head.size()), letters.width(title, title_px, true), letters.width(foot, foot_px, false)});
    const float width = std::clamp(text + (kTextFrom + kTextTo) * scale, kNarrowest * scale, most * scale), height = kPanelHeight * scale;

    Picture out;
    out.margin = static_cast<int>(std::ceil(kShadow * scale));
    Canvas canvas(static_cast<int>(std::lround(width)) + 2 * out.margin, static_cast<int>(std::lround(height)) + 2 * out.margin);
    const float left = static_cast<float>(out.margin), top = static_cast<float>(out.margin);
    const art::Colour grade = art::colour(card.grade());
    const art::Colour dark = art::detail::rgb(17, 19, 25);
    const float w = static_cast<float>(canvas.width - 2 * out.margin), h = static_cast<float>(canvas.height - 2 * out.margin);
    const float round = 7.0f * scale, edge = std::max(1.2f * scale, 1.0f);
    for (int y = 0; y < canvas.height; ++y) {
        for (int x = 0; x < canvas.width; ++x) {
            const art::detail::P p{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
            const float d = art::detail::box(p, left + w * 0.5f, top + h * 0.5f, w * 0.5f, h * 0.5f, round);
            if (d > 0.0f) {
                const float nearness = std::clamp(1.0f - d / (kShadow * scale), 0.0f, 1.0f);
                canvas.paint(x, y, {}, 0.38f * nearness * nearness);
            }
            // the panel, a little of the grade's colour behind the cup, and the edge
            const float inside = std::clamp(0.5f - d, 0.0f, 1.0f);
            const float glow = 0.20f * std::clamp(1.0f - std::hypot(p.x - left - 27.0f * scale, p.y - top - 25.0f * scale) / (46.0f * scale), 0.0f, 1.0f);
            canvas.paint(x, y, art::detail::mix(dark, grade, glow), 0.93f * inside);
            canvas.paint(x, y, grade, 0.95f * inside * std::clamp(d + edge + 0.5f, 0.0f, 1.0f));
        }
    }
    const int size = static_cast<int>(std::lround(40.0f * scale));
    const art::Picture cup = card.several == 0 ? art::cup(static_cast<std::size_t>(card.trophy), size) : art::cup(card.grade(), std::nullopt, size);
    const int cup_x = out.margin + static_cast<int>(std::lround(7.0f * scale)), cup_y = out.margin + static_cast<int>(std::lround(5.0f * scale));
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const std::uint8_t* c = cup.at(x, y);
            canvas.paint(cup_x + x, cup_y + y, art::detail::rgb(c[0], c[1], c[2]), static_cast<float>(c[3]) / 255.0f);
        }
    }
    const float x = left + kTextFrom * scale;
    letters.draw(canvas, x, top + 14.6f * scale, head, head_px, true, art::detail::rgb(172, 178, 190), spacing);
    letters.draw(canvas, x, top + 30.0f * scale, title, title_px, true, art::detail::rgb(245, 246, 250), 0.0f);
    letters.draw(canvas, x, top + 42.4f * scale, foot, foot_px, false, card.several == 0 ? grade : art::detail::rgb(200, 204, 214), 0.0f);

    out.width = canvas.width;
    out.height = canvas.height;
    out.rgba.resize(canvas.rgba.size());
    std::transform(canvas.rgba.begin(), canvas.rgba.end(), out.rgba.begin(), [](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); });
    return out;
}

}  // namespace opentony::kitdll::trophycards
